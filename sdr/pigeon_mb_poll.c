/*
 * pigeon_mb_poll.c — Poll the RTA7 hook mailbox from Pigeon AP0 Linux.
 *
 * Usage on Pigeon:
 *   pigeon_mb_poll [duration_ms=10000] [interval_us=10000]
 *
 * Prints CSV rows: t_us,mb0,seq,sh,pk,timeouts,zero_wait
 * Used by the live bench suite to classify the CP SEARCH AGC cycle
 * (WEAK pk<16 / MID / SAT pk>=3500) without touching the USB stream.
 */
typedef unsigned int u32;
typedef int i32;

#define SYS_write 4
#define SYS_open 5
#define SYS_close 6
#define SYS_nanosleep 162
#define SYS_mmap2 192
#define SYS_clock_gettime 263
#define O_RDWR 2
#define O_SYNC 04010000
#define PROT_RW 3
#define MAP_SHARED 1
#define CLOCK_MONOTONIC 1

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

static char out[65536];
static u32 op;

static void putc_(char c) { if (op < sizeof(out)) out[op++] = c; }
static void out_str(const char *s) { while (*s) putc_(*s++); }
static void out_u32(u32 v) {
    char t[12];
    int k = 0;
    if (v == 0U) { putc_('0'); return; }
    while (v) { t[k++] = (char)('0' + (v % 10U)); v /= 10U; }
    while (k) putc_(t[--k]);
}
static void flush(void) {
    if (op) { sc3(SYS_write, 1, (i32)out, (i32)op); op = 0U; }
}

static u32 now_us(void) {
    struct timespec ts;
    sc2(SYS_clock_gettime, CLOCK_MONOTONIC, (i32)&ts);
    return (u32)ts.tv_sec * 1000000U + (u32)(ts.tv_nsec / 1000);
}

static u32 parse_u32(const char *s) {
    u32 v = 0U;
    while (*s >= '0' && *s <= '9') v = v * 10U + (u32)(*s++ - '0');
    return v;
}

int c_main(int argc, char **argv) {
    u32 dur_ms = argc > 1 ? parse_u32(argv[1]) : 10000U;
    u32 iv_us = argc > 2 ? parse_u32(argv[2]) : 10000U;
    if (dur_ms == 0U) dur_ms = 10000U;
    if (iv_us < 1000U) iv_us = 1000U;

    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) {
        out_str("open /dev/mem failed\n");
        flush();
        return 2;
    }
    i32 m = sc6(SYS_mmap2, 0, 4096, PROT_RW, MAP_SHARED, fd,
                (i32)(0x0F800000U >> 12));
    if (m < 0 && m > -4096) {
        out_str("mmap failed\n");
        flush();
        return 3;
    }
    volatile u32 *mb = (volatile u32 *)(u32)m;
    u32 t0 = now_us();
    u32 dur_us = dur_ms * 1000U;
    u32 next = t0;
    u32 iv_ns = iv_us * 1000U;

    while ((u32)(now_us() - t0) < dur_us) {
        out_u32(now_us() - t0); putc_(',');
        out_u32(mb[0]); putc_(',');
        out_u32(mb[8]); putc_(',');
        out_u32(mb[10]); putc_(',');
        out_u32(mb[11]); putc_(',');
        out_u32(mb[7]); putc_(',');
        out_u32(mb[12]); putc_('\n');
        if (op > sizeof(out) - 128U) flush();
        next += iv_us;
        u32 n = now_us();
        if ((i32)(next - n) > 0) {
            u32 d = next - n;
            struct timespec ts = {(i32)(d / 1000000U), (i32)((d % 1000000U) * 1000U)};
            (void)iv_ns;
            sc2(SYS_nanosleep, (i32)&ts, 0);
        }
    }
    flush();
    sc1(SYS_close, fd);
    return 0;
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
