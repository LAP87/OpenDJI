/*
 * pigeon_iq_tx.c — Overlapped L1-LUT on-die FM_S8 discriminator + threaded
 * USB 3.0 bulk10 streamer on Pigeon AP0 (ARMv7 Cortex-A7 @ 800 MHz).
 *
 * Pipeline (bounded stream chunks, default 120 halves = 180 ms, max 600):
 *   1. Arms RTA7 CMD_STREAM (mb[2]=4, 15.36 MSPS) or CMD_STREAM_7M68 (mb[2]=6,
 *      7.68 MSPS 2x-decimated when passed "7m"/"--7m") so RTA7 captures contiguous
 *      1.5 ms IQ8 halves into the 128-slot ring at DDR 0x0F000000 without
 *      tripping the CP heartbeat watchdog.
 *   2. AP0 chases mb[8] (wr_seq) slot-by-slot in real time, burst-copies each
 *      half from uncached /dev/mem via ldmia/stmia, runs a 4-sample/iter direct
 *      64 KiB (u16 IQ8 -> u8 phase) LUT, and queues 92,160 B batches into an
 *      8-slot ring drained by a dedicated SYS_clone USB writer thread targeting
 *      /dev/usb-ffs/bulk10/ep2 (falls back to sync write if clone fails or
 *      --sync-usb is passed).
 *   3. Polls /tmp/pigeon_stop for clean exit and /tmp/pigeon_nf for CMD_SET_NF.
 *
 * Usage on Pigeon:
 *   /tmp/pigeon_iq_tx [halves_per_chunk] [7m] [ch0|ch1|0xADDR] [--sync-usb]
 */

#include "fm_s8_ap.h"

typedef signed char i8;
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int i32;

#define SYS_exit          1
#define SYS_read          3
#define SYS_write         4
#define SYS_open          5
#define SYS_close         6
#define SYS_clone         120
#define SYS_nanosleep     162
#define SYS_mmap2         192
#define SYS_futex         240
#define SYS_exit_group    248
#define SYS_clock_gettime 263

#define O_RDONLY   0
#define O_WRONLY   1
#define O_RDWR     2
#define O_SYNC     04010000
#define PROT_RW    3
#define MAP_SHARED 1
#define CLOCK_MONOTONIC 1

#define CLONE_THREAD_FLAGS 0x00050F00U /* VM|FS|FILES|SIGHAND|THREAD|SYSVSEM */
#define FUTEX_WAIT_PRIVATE 128U
#define FUTEX_WAKE_PRIVATE 129U

#define MB_PHYS         0x0F800000U
#define MB_SIZE         0x00001000U
#define RING_PHYS       0x0F000000U
#define RING_SIZE       0x005A0000U
#define RING_SLOTS      128U
#define HALF_SAMPS_15M  23040U
#define HALF_IQ8_15M    46080U
#define HALF_FMS8_15M   23040U
#define HALF_SAMPS_7M   11520U
#define HALF_IQ8_7M     23040U
#define HALF_FMS8_7M    11520U
#define MB_MAGIC        0x50494732U
#define CMD_STREAM      4U
#define CMD_SET_NF      5U
#define CMD_STREAM_7M68 6U
#define SRC_CH0         0xFAD40000U
#define SRC_CH1         0xFAD9A000U

#define USB_BATCH_BYTES 92160U
#define USB_RING_SLOTS  8U

struct timespec { i32 tv_sec; i32 tv_nsec; };

static inline i32 sc1(i32 n, i32 a0) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7) : "memory");
    return r0;
}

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

static inline i32 sc4(i32 n, i32 a0, i32 a1, i32 a2, i32 a3) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    register i32 r3 __asm__("r3") = a3;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3) : "memory");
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

static int streq(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}

static int starts_with(const char *a, const char *b) {
    while (*b) { if (*a++ != *b++) return 0; }
    return 1;
}

static u32 parse_u32_auto(const char *s) {
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
    u32 v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        for (;;) {
            char c = *s++;
            if (c >= '0' && c <= '9') v = (v << 4) | (u32)(c - '0');
            else if (c >= 'a' && c <= 'f') v = (v << 4) | (u32)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v = (v << 4) | (u32)(c - 'A' + 10);
            else break;
        }
        return v;
    }
    while (*s >= '0' && *s <= '9') v = v * 10U + (u32)(*s++ - '0');
    return v;
}

static u8  g_phase_lut[65536];
static u32 g_iq_cached[HALF_IQ8_15M / 4U];
static i8  g_usb_ring[USB_RING_SLOTS][USB_BATCH_BYTES] __attribute__((aligned(64)));
static u32 g_usb_ring_len[USB_RING_SLOTS];

static u32 g_usb_wr __attribute__((aligned(64)));
static u32 g_usb_rd __attribute__((aligned(64)));
static u32 g_usb_stop;
static u32 g_usb_err;
static u32 g_usb_done;
static u32 g_usb_sleeping;
static u32 g_usb_writer_us;
static i32 g_usb_fd = -1;
static u8  g_usb_stack[16384] __attribute__((aligned(16)));

static void init_phase_lut(void) {
    for (i32 iq = -128; iq < 128; iq++) {
        u32 hi = ((u32)(iq & 0xFF)) << 8;
        u32 ay = (u32)(iq < 0 ? -iq : iq);
        for (i32 ii = -128; ii < 128; ii++) {
            u32 lo = (u32)(ii & 0xFF);
            u32 ax = (u32)(ii < 0 ? -ii : ii);
            u8 ph;
            if ((ax | ay) == 0U) {
                ph = 0U;
            } else {
                u32 a;
                if (ay <= ax) {
                    u32 r = ((ay << 8) + (ax >> 1)) / ax;
                    if (r > 255U) r = 255U;
                    a = odji_atan_q8[r];
                } else {
                    u32 r = ((ax << 8) + (ay >> 1)) / ay;
                    if (r > 255U) r = 255U;
                    a = 64U - odji_atan_q8[r];
                }
                if (ii < 0) a = 128U - a;
                if (iq < 0) a = (256U - a) & 0xFFU;
                ph = (u8)a;
            }
            g_phase_lut[hi | lo] = ph;
        }
    }
}

__attribute__((naked))
static void burst_copy_46k(const u32 *src, u32 *dst) {
    (void)src; (void)dst;
    __asm__ volatile(
        "push {r4-r10, lr}\n"
        "mov  r2, #1440\n"
        "1:\n"
        "ldmia r0!, {r3-r10}\n"
        "stmia r1!, {r3-r10}\n"
        "subs  r2, r2, #1\n"
        "bne   1b\n"
        "pop  {r4-r10, pc}\n"
    );
}

__attribute__((naked))
static void burst_copy_23k(const u32 *src, u32 *dst) {
    (void)src; (void)dst;
    __asm__ volatile(
        "push {r4-r10, lr}\n"
        "mov  r2, #720\n"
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

static inline void futex_wait(u32 *addr, u32 expected) {
    sc4(SYS_futex, (i32)addr, (i32)FUTEX_WAIT_PRIVATE, (i32)expected, 0);
}

static inline void futex_wake(u32 *addr, u32 count) {
    sc4(SYS_futex, (i32)addr, (i32)FUTEX_WAKE_PRIVATE, (i32)count, 0);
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

/* IQ8 magnitude below 30 % of the half's peak component is treated as the
 * clipped FM sync tip.  The Pigeon RXDFE 10 MHz channel filter attenuates the
 * most-negative sync-tip deviation (~5 MHz below blanking), leaving near-zero
 * IQ samples whose atan2 phase is pure noise.  The host FM-S8 demod therefore
 * loses H-sync pulses even though active video and blanking are clean.  When
 * the sample is low-amplitude, extrapolate the absolute phase with a fixed
 * negative phase step (-110 Q8 units, about -2.72 rad/sample) so the host sees
 * a well-formed sync pulse.  The threshold is relative to each half's peak so
 * the hook's per-half auto-shift tier changes do not move it. */
#define SYNC_AMP_NUM  3U
#define SYNC_AMP_DEN  10U
#define SYNC_REF_MIN  16U
#define SYNC_DIFF_Q8  146U  /* (u8)(-110): 146 == -110 phase-diff code */

static inline u32 iq8_abs(u32 b) {
    b &= 0xFFU;
    return (b & 0x80U) ? (256U - b) : b;
}

static inline u32 lut_or_sync(const u8 *lut, u32 iq16, u32 *prev,
                              u32 thr, u32 use_sync) {
    u32 p;
    if (use_sync) {
        u32 ai = iq8_abs(iq16);
        u32 aq = iq8_abs(iq16 >> 8);
        if (ai < thr && aq < thr) p = (*prev + SYNC_DIFF_Q8) & 0xFFU;
        else                       p = lut[iq16];
    } else {
        p = lut[iq16];
    }
    u32 d = (p - *prev) & 0xFFU;
    *prev = p;
    return d;
}

static void convert_half_to_fms8(const u32 *uncached_iq32, i8 *dst_fms8,
                                 u32 half_samps, int is_7m,
                                 u32 *prev_ph,
                                 u32 *copy_us, u32 *lut_us) {
    u32 t0 = now_us();
    if (is_7m) burst_copy_23k(uncached_iq32, g_iq_cached);
    else       burst_copy_46k(uncached_iq32, g_iq_cached);
    u32 t1 = now_us();

    const u32 *iq32 = g_iq_cached;
    u32 *dst32 = (u32 *)dst_fms8;
    const u8 *lut = g_phase_lut;
    u32 prev = *prev_ph;
    u32 n4 = half_samps >> 2;

    u32 ref = 0U;
    u32 nwords = half_samps >> 1;
    for (u32 w = 0U; w < nwords; w += 8U) {
        u32 ww = iq32[w];
        u32 a;
        a = iq8_abs(ww);       if (a > ref) ref = a;
        a = iq8_abs(ww >> 8);  if (a > ref) ref = a;
        a = iq8_abs(ww >> 16); if (a > ref) ref = a;
        a = iq8_abs(ww >> 24); if (a > ref) ref = a;
    }
    u32 use_sync = (ref >= SYNC_REF_MIN) ? 1U : 0U;
    u32 thr = (ref * SYNC_AMP_NUM) / SYNC_AMP_DEN;

    for (u32 i = 0; i < n4; i++) {
        u32 w0 = iq32[i * 2U];
        u32 w1 = iq32[i * 2U + 1U];
        u32 d0 = lut_or_sync(lut, w0 & 0xFFFFU, &prev, thr, use_sync);
        u32 d1 = lut_or_sync(lut, w0 >> 16,    &prev, thr, use_sync);
        u32 d2 = lut_or_sync(lut, w1 & 0xFFFFU, &prev, thr, use_sync);
        u32 d3 = lut_or_sync(lut, w1 >> 16,    &prev, thr, use_sync);
        dst32[i] = d0 | (d1 << 8) | (d2 << 16) | (d3 << 24);
    }
    *prev_ph = prev;
    u32 t2 = now_us();

    *copy_us += (t1 - t0);
    *lut_us  += (t2 - t1);
}

static i32 write_all_usb(i32 ufd, const i8 *buf, u32 total, u32 *usb_us) {
    if (total == 0U) return 0;
    u32 t0 = now_us();
    u32 done = 0U;
    while (done < total) {
        i32 wr = sc3(SYS_write, ufd, (i32)(buf + done), (i32)(total - done));
        if (wr <= 0) return wr;
        done += (u32)wr;
    }
    *usb_us += (now_us() - t0);
    return (i32)done;
}

static __attribute__((used, noreturn)) void usb_writer_entry(void) {
    for (;;) {
        u32 rd = __atomic_load_n(&g_usb_rd, __ATOMIC_RELAXED);
        u32 wr = __atomic_load_n(&g_usb_wr, __ATOMIC_ACQUIRE);
        if (rd == wr) {
            if (__atomic_load_n(&g_usb_stop, __ATOMIC_ACQUIRE)) break;
            __atomic_store_n(&g_usb_sleeping, 1U, __ATOMIC_SEQ_CST);
            wr = __atomic_load_n(&g_usb_wr, __ATOMIC_ACQUIRE);
            if (rd == wr && !__atomic_load_n(&g_usb_stop, __ATOMIC_ACQUIRE)) {
                futex_wait(&g_usb_wr, rd);
            }
            __atomic_store_n(&g_usb_sleeping, 0U, __ATOMIC_RELAXED);
            continue;
        }
        u32 slot = rd & (USB_RING_SLOTS - 1U);
        u32 len = g_usb_ring_len[slot];
        u32 wus = 0U;
        if (write_all_usb(g_usb_fd, g_usb_ring[slot], len, &wus) <= 0) {
            __atomic_store_n(&g_usb_err, 1U, __ATOMIC_RELEASE);
            break;
        }
        __atomic_fetch_add(&g_usb_writer_us, wus, __ATOMIC_RELAXED);
        __atomic_store_n(&g_usb_rd, rd + 1U, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&g_usb_done, 1U, __ATOMIC_RELEASE);
    sc1(SYS_exit, 0);
    __builtin_unreachable();
}

__attribute__((naked))
static i32 spawn_usb_writer(u32 flags, void *stack_top) {
    (void)flags; (void)stack_top;
    __asm__ volatile(
        "mov r7, #120\n"
        "svc #0\n"
        "cmp r0, #0\n"
        "beq usb_writer_entry\n"
        "bx  lr\n"
    );
}

static i32 acquire_usb_slot(int threaded, u32 *slot_out, u32 *wait_us) {
    if (!threaded) {
        *slot_out = 0U;
        return 0;
    }
    if (__atomic_load_n(&g_usb_err, __ATOMIC_ACQUIRE)) return -1;
    u32 wr = __atomic_load_n(&g_usb_wr, __ATOMIC_RELAXED);
    u32 rd = __atomic_load_n(&g_usb_rd, __ATOMIC_ACQUIRE);
    if ((wr - rd) >= USB_RING_SLOTS) {
        u32 t0 = now_us();
        struct timespec ts = {0, 200000};
        while ((wr - rd) >= USB_RING_SLOTS) {
            if (__atomic_load_n(&g_usb_err, __ATOMIC_ACQUIRE)) return -1;
            sc2(SYS_nanosleep, (i32)&ts, 0);
            rd = __atomic_load_n(&g_usb_rd, __ATOMIC_ACQUIRE);
        }
        *wait_us += (now_us() - t0);
    }
    *slot_out = wr & (USB_RING_SLOTS - 1U);
    return 0;
}

static i32 submit_usb_batch(int threaded, i32 ufd, u32 slot, u32 n_halves,
                            u32 half_fms8_b, u32 *usb_us) {
    if (n_halves == 0U) return 0;
    u32 total = n_halves * half_fms8_b;
    if (!threaded) {
        return write_all_usb(ufd, g_usb_ring[0], total, usb_us);
    }
    if (__atomic_load_n(&g_usb_err, __ATOMIC_ACQUIRE)) return -1;
    g_usb_ring_len[slot] = total;
    u32 next_wr = __atomic_load_n(&g_usb_wr, __ATOMIC_RELAXED) + 1U;
    __atomic_store_n(&g_usb_wr, next_wr, __ATOMIC_RELEASE);
    if (__atomic_load_n(&g_usb_sleeping, __ATOMIC_SEQ_CST)) {
        futex_wake(&g_usb_wr, 1U);
    }
    return (i32)total;
}

static void stop_usb_writer(int threaded) {
    if (!threaded) return;
    __atomic_store_n(&g_usb_stop, 1U, __ATOMIC_RELEASE);
    futex_wake(&g_usb_wr, 1U);
    struct timespec ts = {0, 1000000};
    for (int i = 0; i < 200; i++) {
        if (__atomic_load_n(&g_usb_done, __ATOMIC_ACQUIRE)) break;
        sc2(SYS_nanosleep, (i32)&ts, 0);
    }
}

static void maybe_apply_nf(volatile u32 *mb, u32 *cur_nf) {
    i32 nfd = sc3(SYS_open, (i32)"/tmp/pigeon_nf", O_RDONLY, 0);
    if (nfd < 0) return;
    char buf[32];
    i32 n = sc3(SYS_read, nfd, (i32)buf, (i32)(sizeof(buf) - 1U));
    sc1(SYS_close, nfd);
    if (n <= 0) return;
    buf[n] = '\0';
    u32 nf = parse_u32_auto(buf);
    if (nf < 0x08ECU || nf > 0x0ADFU || nf == *cur_nf) return;

    mb[3] = nf;
    mb[4] = 0U;
    mb[5] = 0U;
    __asm__ volatile("dsb sy" ::: "memory");
    mb[2] = CMD_SET_NF;
    __asm__ volatile("dsb sy" ::: "memory");
    struct timespec ts = {0, 1000000};
    int ok = 0;
    for (int i = 0; i < 1000; i++) {
        if (mb[2] == 0U) { ok = 1; break; }
        sc2(SYS_nanosleep, (i32)&ts, 0);
    }
    if (ok) {
        *cur_nf = nf;
        log_str_err("[pigeon_iq_tx] set_nf="); log_u32_err(nf);
        log_str_err(" faults="); log_u32_err(mb[5]);
        log_str_err(" mb9="); log_u32_err(mb[9]);
        log_str_err("\n");
    } else {
        mb[2] = 0U;
        log_str_err("[pigeon_iq_tx] set_nf timeout\n");
    }
}

int c_main(int argc, char **argv) {
    u32 chunk_halves = 120U;
    u32 call_budget = 0U;
    u32 src_addr = SRC_CH0;
    int is_7m = 0;
    int sync_usb = 0;
    for (int i = 1; i < argc; i++) {
        if (streq(argv[i], "7m") || streq(argv[i], "--7m")) {
            is_7m = 1;
        } else if (streq(argv[i], "ch0")) {
            src_addr = SRC_CH0;
        } else if (streq(argv[i], "ch1")) {
            src_addr = SRC_CH1;
        } else if (streq(argv[i], "--sync-usb")) {
            sync_usb = 1;
        } else if (starts_with(argv[i], "budget=")) {
            u32 v = parse_u32_auto(argv[i] + 7);
            if (v <= 64U) call_budget = v;
        } else if (argv[i][0] == '0' && (argv[i][1] == 'x' || argv[i][1] == 'X')) {
            src_addr = parse_u32_auto(argv[i]) & ~3U;
        } else if (argv[i][0] >= '0' && argv[i][0] <= '9') {
            u32 v = parse_u32_auto(argv[i]);
            if (v >= 4U && v <= 600U) chunk_halves = v;
        }
    }

    u32 half_samps   = is_7m ? HALF_SAMPS_7M : HALF_SAMPS_15M;
    u32 half_iq8_b   = is_7m ? HALF_IQ8_7M   : HALF_IQ8_15M;
    u32 half_fms8_b  = is_7m ? HALF_FMS8_7M  : HALF_FMS8_15M;
    u32 batch_halves = is_7m ? 8U : 4U;
    u32 stream_cmd   = is_7m ? CMD_STREAM_7M68 : CMD_STREAM;

    init_phase_lut();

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

    int threaded = 0;
    if (!sync_usb) {
        g_usb_fd = ufd;
        g_usb_wr = 0U;
        g_usb_rd = 0U;
        g_usb_stop = 0U;
        g_usb_err = 0U;
        g_usb_done = 0U;
        g_usb_sleeping = 0U;
        g_usb_writer_us = 0U;
        if (spawn_usb_writer(CLONE_THREAD_FLAGS, g_usb_stack + sizeof(g_usb_stack)) > 0) {
            threaded = 1;
        } else {
            log_str_err("[pigeon_iq_tx] USB writer clone failed, falling back to sync write\n");
        }
    }

    struct timespec poll_ts = {0, 200000};
    u32 cur_nf = 0U, chunks = 0U, sent_halves = 0U, overruns = 0U;
    u32 acc_copy = 0U, acc_lut = 0U, acc_usb = 0U, last_wr_us = 0U;
    u32 prev_ph = 0U; /* persist the FM phase reference across stream chunks */
    u32 win_t0 = now_us();

    for (;;) {
        i32 sfd = sc3(SYS_open, (i32)"/tmp/pigeon_stop", O_RDONLY, 0);
        if (sfd >= 0) {
            sc1(SYS_close, sfd);
            mb[2] = 0U;
            stop_usb_writer(threaded);
            log_str_err("[pigeon_iq_tx] stopped cleanly\n");
            sc1(SYS_close, ufd);
            return 0;
        }
        maybe_apply_nf(mb, &cur_nf);

        mb[8] = 0U;
        mb[5] = 0U;
        mb[6] = 0U;
        mb[7] = 0U;
        mb[12] = 0U;
        mb[20] = 0U;
        mb[25] = call_budget;
        mb[3] = src_addr;
        mb[4] = chunk_halves;
        __asm__ volatile("dsb sy" ::: "memory");
        mb[2] = stream_cmd;
        __asm__ volatile("dsb sy" ::: "memory");

        u32 rd = 0U, batch_n = 0U, usb_slot = 0U;
        if (acquire_usb_slot(threaded, &usb_slot, &acc_usb) < 0) {
            mb[2] = 0U;
            stop_usb_writer(threaded);
            return 0;
        }

        if (chunk_halves <= 64U) {
            /* Contiguous burst mode (<=64 halves < 128 ring slots): wait for RTA7
             * to finish the entire burst first so ovr==0 is guaranteed, and drop
             * empty/off-channel noise bursts (pk < 20) before they hit USB/demod. */
            while (mb[2] == stream_cmd) {
                sc2(SYS_nanosleep, (i32)&poll_ts, 0);
            }
            u32 wr = mb[8];
            if (wr > RING_SLOTS) wr = RING_SLOTS;
            if (wr > 0U) {
                for (rd = 0U; rd < wr; rd++) {
                    const u32 *src = (const u32 *)(ring_map + (i32)(rd * half_iq8_b));
                    convert_half_to_fms8(src, g_usb_ring[usb_slot] + batch_n * half_fms8_b,
                                         half_samps, is_7m, &prev_ph, &acc_copy, &acc_lut);
                    sent_halves++;
                    batch_n++;
                    if (batch_n >= batch_halves) {
                        if (submit_usb_batch(threaded, ufd, usb_slot, batch_n, half_fms8_b, &acc_usb) <= 0) {
                            mb[2] = 0U;
                            stop_usb_writer(threaded);
                            return 0;
                        }
                        batch_n = 0U;
                        if (acquire_usb_slot(threaded, &usb_slot, &acc_usb) < 0) {
                            mb[2] = 0U;
                            stop_usb_writer(threaded);
                            return 0;
                        }
                    }
                }
            }
        } else {
            for (;;) {
                u32 wr = mb[8];
                if (rd < wr) {
                    if ((wr - rd) > 100U) {
                        overruns += (wr - rd) - 4U;
                        rd = wr - 4U;
                        prev_ph = 0U;
                    }
                    u32 slot = rd & (RING_SLOTS - 1U);
                    const u32 *src = (const u32 *)(ring_map + (i32)(slot * half_iq8_b));
                    convert_half_to_fms8(src, g_usb_ring[usb_slot] + batch_n * half_fms8_b,
                                         half_samps, is_7m, &prev_ph, &acc_copy, &acc_lut);
                    rd++;
                    sent_halves++;
                    batch_n++;
                    if (batch_n >= batch_halves) {
                        if (submit_usb_batch(threaded, ufd, usb_slot, batch_n, half_fms8_b, &acc_usb) <= 0) {
                            mb[2] = 0U;
                            stop_usb_writer(threaded);
                            return 0;
                        }
                        batch_n = 0U;
                        if (acquire_usb_slot(threaded, &usb_slot, &acc_usb) < 0) {
                            mb[2] = 0U;
                            stop_usb_writer(threaded);
                            return 0;
                        }
                    }
                    continue;
                }
                if (mb[2] != stream_cmd) {
                    wr = mb[8];
                    if (rd < wr) continue;
                    break;
                }
                sc2(SYS_nanosleep, (i32)&poll_ts, 0);
            }
        }

        if (batch_n > 0U) {
            if (submit_usb_batch(threaded, ufd, usb_slot, batch_n, half_fms8_b, &acc_usb) <= 0) {
                mb[2] = 0U;
                stop_usb_writer(threaded);
                return 0;
            }
        }

        chunks++;
        if (chunks >= 8U) {
            u32 dt_ms = (now_us() - win_t0) / 1000U;
            if (dt_ms == 0U) dt_ms = 1U;
            u32 kbps = (sent_halves * half_fms8_b) / dt_ms;
            log_str_err("[pigeon_iq_tx] halves="); log_u32_err(sent_halves);
            log_str_err(" dt_ms="); log_u32_err(dt_ms);
            log_str_err(" kBps="); log_u32_err(kbps);
            log_str_err(" ovr="); log_u32_err(overruns);
            log_str_err(" sh="); log_u32_err(mb[10]);
            log_str_err(" pk="); log_u32_err(mb[11]);
            log_str_err(" zw="); log_u32_err(mb[12]);
            log_str_err(" copy_ms="); log_u32_err(acc_copy / 1000U);
            log_str_err(" lut_ms="); log_u32_err(acc_lut / 1000U);
            if (threaded) {
                u32 wr_us = __atomic_load_n(&g_usb_writer_us, __ATOMIC_RELAXED);
                log_str_err(" usb_wait_ms="); log_u32_err(acc_usb / 1000U);
                log_str_err(" usb_wr_ms="); log_u32_err((wr_us - last_wr_us) / 1000U);
                last_wr_us = wr_us;
            } else {
                log_str_err(" usb_ms="); log_u32_err(acc_usb / 1000U);
            }
            log_str_err("\n");
            chunks = sent_halves = overruns = acc_copy = acc_lut = acc_usb = 0U;
            win_t0 = now_us();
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
