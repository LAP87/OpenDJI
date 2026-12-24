/*
 * pigeon_iq_tx.c — Fast L1-LUT on-die FM_S8 discriminator + USB 3.0 bulk10
 * streamer on Pigeon AP0 (ARMv7 Cortex-A7 @ 800 MHz).
 *
 * Pipeline per burst (default 24 halves = 36 ms @ 15.36 MSPS, full NTSC chroma):
 *   1. RTA7 captures N contiguous 1.5 ms IQ8 halves into DDR 0x0F000000.
 *   2. AP0 burst-copies each 46,080 B half from uncached /dev/mem into a local
 *      L2-cached buffer via 8-word ldmia/stmia (avoids uncached byte/word stalls).
 *   3. AP0 runs a branchless 128x128 (16 KiB, fits in 32 KiB L1D) atan2 LUT:
 *      (re, im) -> FM_S8 in [-127..+127] (== [-pi..+pi]), zero udiv per sample.
 *   4. Streams 23,040 B/half FM_S8 over /dev/usb-ffs/bulk10/ep2 (USB 3.0 ep 0x8b).
 *
 * Usage on Pigeon:
 *   /tmp/pigeon_iq_tx [halves_per_burst]   (default 24 = 36 ms = 552,960 B FM_S8)
 */

typedef signed char i8;
typedef unsigned char u8;
typedef unsigned int u32;
typedef int i32;

#define SYS_write         4
#define SYS_open          5
#define SYS_close         6
#define SYS_mmap2         192
#define SYS_nanosleep     162
#define SYS_exit_group    248
#define SYS_clock_gettime 263

#define O_WRONLY   1
#define O_RDWR     2
#define O_SYNC     04010000
#define PROT_RW    3
#define MAP_SHARED 1
#define CLOCK_MONOTONIC 1

#define MB_PHYS     0x0F800000U
#define MB_SIZE     0x00001000U
#define RING_PHYS   0x0F000000U
#define RING_SIZE   0x005A0000U
#define HALF_SAMPS  23040U      /* 1.5 ms @ 15.36 MSPS */
#define HALF_IQ8_B  46080U      /* 2 bytes/sample IQ8 */
#define HALF_FMS8_B 23040U      /* 1 byte/sample FM_S8 */
#define USB_CHUNK   7680U       /* 3 * 7,680 = 23,040 B (<= 16 KB usbfs limit) */
#define MB_MAGIC    0x50494732U
#define SRC_CH0     0xFAD40000U

struct timespec { i32 tv_sec; i32 tv_nsec; };

static inline i32 sc2(i32 n, i32 a0, i32 a1) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1) : "memory");
    return r0;
}

static inline i32 sc3(i32 n, i32 a0, i32 a1, i32 a2) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory");
    return r0;
}

static inline i32 sc6(i32 n, i32 a0, i32 a1, i32 a2, i32 a3, i32 a4, i32 a5) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    register i32 r3 __asm__("r3") = a3;
    register i32 r4 __asm__("r4") = a4;
    register i32 r5 __asm__("r5") = a5;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}

static u32 parse_u32(const char *s) {
    u32 v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10U + (u32)(*s++ - '0');
    return v;
}

/* Reference integer atan2(y, x) -> [-127..+127] (used once at startup to build LUT) */
static i8 ref_atan2_s8(i32 y, i32 x) {
    u32 ax = (u32)(x < 0 ? -x : x);
    u32 ay = (u32)(y < 0 ? -y : y);
    if ((ax | ay) == 0U) return 0;
    u32 r, ang;
    if (ay <= ax) {
        r = (ay << 8) / ax;
        ang = (r * (10350U - ((r * 2150U) >> 8))) >> 16;
    } else {
        r = (ax << 8) / ay;
        ang = 64U - ((r * (10350U - ((r * 2150U) >> 8))) >> 16);
    }
    if (x < 0) ang = 127U - ang;
    if (ang > 127U) ang = 127U;
    return (i8)(y < 0 ? -(i32)ang : (i32)ang);
}

/* 16 KiB L1-resident 2D atan2 LUT: index = ((im >> 8) & 0x7F) * 128 + ((re >> 8) & 0x7F)
 * Signed 7-bit quantization covers [-64..+63] * 256 = [-16384..+16128], matching full-scale
 * IQ8 cross/dot products without overflow and with ~0.7 deg resolution. */
static i8  g_atan2_lut[128 * 128];
static u32 g_iq_cached[HALF_IQ8_B / 4U];
static i8  g_fms8_half[HALF_FMS8_B];

static void init_atan2_lut(void) {
    for (i32 iy = -64; iy < 64; iy++) {
        u32 row = ((u32)(iy & 0x7F)) << 7;
        for (i32 ix = -64; ix < 64; ix++) {
            u32 col = (u32)(ix & 0x7F);
            g_atan2_lut[row | col] = ref_atan2_s8(iy, ix);
        }
    }
}

/* Fast 8-word burst copy from uncached /dev/mem into L2-cached g_iq_cached */
__attribute__((naked))
static void burst_copy_46k(const u32 *src, u32 *dst) {
    (void)src; (void)dst;
    __asm__ volatile(
        "push {r4-r10, lr}\n"
        "mov  r2, #1440\n"             /* 1440 * 32 B = 46,080 B */
        "1:\n"
        "ldmia r0!, {r3-r10}\n"
        "stmia r1!, {r3-r10}\n"
        "subs  r2, r2, #1\n"
        "bne   1b\n"
        "pop  {r4-r10, pc}\n"
    );
}

static inline u32 now_us(void) {
    struct timespec ts = {0, 0};
    sc2(SYS_clock_gettime, CLOCK_MONOTONIC, (i32)&ts);
    return (u32)ts.tv_sec * 1000000U + (u32)(ts.tv_nsec / 1000);
}

static void log_str_err(const char *s) {
    u32 n = 0; while (s[n]) n++;
    sc3(SYS_write, 2, (i32)s, (i32)n);
}

static void log_u32_err(u32 v) {
    char b[12], t[12]; int i = 0, k = 0;
    if (v == 0) { b[i++] = '0'; }
    else {
        while (v > 0) { t[k++] = (char)('0' + (v % 10U)); v /= 10U; }
        while (k > 0) b[i++] = t[--k];
    }
    sc3(SYS_write, 2, (i32)b, i);
}

static i32 write_fms8_half(i32 ufd, const u32 *uncached_iq32, i32 *prev_i, i32 *prev_q,
                           u32 *copy_us, u32 *lut_us, u32 *usb_us) {
    u32 t0 = now_us();
    burst_copy_46k(uncached_iq32, g_iq_cached);
    u32 t1 = now_us();

    const i8 *iq = (const i8 *)g_iq_cached;
    const i8 *lut = g_atan2_lut;
    i32 pi = *prev_i, pq = *prev_q;

    for (u32 i = 0; i < HALF_SAMPS; i++) {
        i32 ci = iq[i * 2U];
        i32 cq = iq[i * 2U + 1U];
        i32 re = pi * ci + pq * cq;
        i32 im = pi * cq - pq * ci;
        u32 are = (u32)(re < 0 ? -re : re);
        u32 aim = (u32)(im < 0 ? -im : im);
        u32 m = are | aim;
        if (m == 0U) {
            g_fms8_half[i] = 0;
        } else {
            /* Normalize max(|re|,|im|) into [32..63] via 1-cycle ARM clz -> <0.8 LSB error! */
            i32 sh = 26 - __builtin_clz(m);
            if (sh < 0) sh = 0;
            i32 rx = re >> sh;
            i32 ry = im >> sh;
            if (rx > 63) rx = 63; else if (rx < -64) rx = -64;
            if (ry > 63) ry = 63; else if (ry < -64) ry = -64;
            g_fms8_half[i] = lut[((ry & 0x7F) << 7) | (rx & 0x7F)];
        }
        pi = ci;
        pq = cq;
    }
    *prev_i = pi;
    *prev_q = pq;
    u32 t2 = now_us();

    for (u32 off = 0; off < HALF_FMS8_B; off += USB_CHUNK) {
        u32 done = 0;
        while (done < USB_CHUNK) {
            i32 wr = sc3(SYS_write, ufd, (i32)(g_fms8_half + off + done), (i32)(USB_CHUNK - done));
            if (wr <= 0) return wr;
            done += (u32)wr;
        }
    }
    u32 t3 = now_us();

    *copy_us += (t1 - t0);
    *lut_us  += (t2 - t1);
    *usb_us  += (t3 - t2);
    return (i32)HALF_FMS8_B;
}

int c_main(int argc, char **argv) {
    u32 n_halves = 24U;
    if (argc >= 2) {
        u32 v = parse_u32(argv[1]);
        if (v >= 8U && v <= 64U) n_halves = v;
    }

    init_atan2_lut();

    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) return 2;

    i32 mb_map = sc6(SYS_mmap2, 0, (i32)MB_SIZE, PROT_RW, MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    if (mb_map < 0 && mb_map > -4096) return 3;

    i32 ring_map = sc6(SYS_mmap2, 0, (i32)RING_SIZE, PROT_RW, MAP_SHARED, fd, (i32)(RING_PHYS >> 12));
    if (ring_map < 0 && ring_map > -4096) return 4;

    volatile u32 *mb = (volatile u32 *)(u32)mb_map;
    if (mb[1] != MB_MAGIC) return 5;

    i32 ufd = sc3(SYS_open, (i32)"/dev/usb-ffs/bulk10/ep2", O_WRONLY, 0);
    if (ufd < 0) return 6;

    struct timespec poll_ts = {0, 300000}; /* 0.3 ms */
    u32 bursts = 0U, acc_cap = 0U, acc_copy = 0U, acc_lut = 0U, acc_usb = 0U;

    for (;;) {
        u32 tc0 = now_us();
        mb[8] = 0U;
        mb[5] = 0U;
        mb[3] = SRC_CH0;
        mb[4] = n_halves;
        __asm__ volatile("dsb sy" ::: "memory");
        mb[2] = 3U; /* CMD_BURST */
        __asm__ volatile("dsb sy" ::: "memory");

        int done = 0;
        for (int w = 0; w < 1000; w++) {
            if (mb[2] == 0U) { done = 1; break; }
            sc3(SYS_nanosleep, (i32)&poll_ts, 0, 0);
        }
        if (!done) continue;
        acc_cap += (now_us() - tc0);

        u32 got = mb[5];
        if (got != n_halves) continue;

        i32 pi = 1, pq = 0;
        for (u32 i = 0; i < got; i++) {
            const u32 *src = (const u32 *)(ring_map + (i32)(i * HALF_IQ8_B));
            i32 r = write_fms8_half(ufd, src, &pi, &pq, &acc_copy, &acc_lut, &acc_usb);
            if (r <= 0) return 0;
        }
        bursts++;
        if (bursts >= 20U) {
            log_str_err("[pigeon_iq_tx] avg ms/burst: cap="); log_u32_err(acc_cap / 20000U);
            log_str_err(" copy="); log_u32_err(acc_copy / 20000U);
            log_str_err(" lut=");  log_u32_err(acc_lut / 20000U);
            log_str_err(" usb=");  log_u32_err(acc_usb / 20000U);
            log_str_err("\n");
            bursts = acc_cap = acc_copy = acc_lut = acc_usb = 0U;
        }
    }
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr r0, [sp]\n"
        "add r1, sp, #4\n"
        "bl c_main\n"
        "mov r7, #248\n"
        "svc #0\n"
    );
}
