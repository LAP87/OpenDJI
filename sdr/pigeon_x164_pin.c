/*
 * pigeon_x164_pin.c — Freestanding ARMv7 (Pigeon Linux) bench helper that
 * repeatedly writes one or more X164 internal/external words through the
 * RTA7 hook CMD_DBG_WRITE (type-26 CP→X164 debug write), so a candidate AGC
 * state field can be pinned while sampling SEARCH peaks.
 *
 * Strictly receive-only: it only sends the already-verified X164 debug-write
 * path (processor_source=1, data_type=0) and never transmits RF.
 *
 * Build:
 *   clang --target=armv7a-linux-gnueabihf -O2 -Wall \
 *     -fno-stack-protector -nostdlib -nostdinc -fno-builtin \
 *     -static -fuse-ld=lld -Wl,--build-id=none \
 *     -o pigeon_x164_pin pigeon_x164_pin.c
 *
 * Usage on Pigeon:
 *   pigeon_x164_pin <interval_us> <duration_ms> <addr_hex>:<val_hex> [...]
 * Example:
 *   pigeon_x164_pin 10000 4000 7960:1 79a0:1 7d14:1 7d54:1
 */
typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef unsigned long long u64;
typedef int            i32;

#define SYS_write        4
#define SYS_open         5
#define SYS_close        6
#define SYS_nanosleep    162
#define SYS_mmap2        192
#define SYS_clock_gettime 263
#define SYS_exit_group   248

#define O_RDWR       2
#define O_SYNC       04010000
#define PROT_RW      3
#define MAP_SHARED   1
#define CLOCK_MONOTONIC 1

#define MB_PHYS      0x0F800000U
#define MB_MAP_SIZE  0x00010000U
#define CP_STATUS_PHYS_PAGE 0xFFFC1000U
#define CP_STATE_OFF 0x11CU

struct timespec { i32 tv_sec; i32 tv_nsec; };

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

static u32 xstrlen(const char *s) {
    u32 n = 0;
    while (s[n]) n++;
    return n;
}

static void out_str(const char *s) {
    sc3(SYS_write, 1, (i32)s, (i32)xstrlen(s));
}

static void out_dec(i32 v) {
    char buf[16];
    int p = 15;
    int neg = 0;
    if (v < 0) { neg = 1; v = -v; }
    if (v == 0) buf[p--] = '0';
    while (v > 0) { buf[p--] = (char)('0' + (v % 10)); v /= 10; }
    if (neg) buf[p--] = '-';
    sc3(SYS_write, 1, (i32)(buf + p + 1), 15 - p);
}

static int hex_nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int parse_hex(const char *s, u32 *out) {
    u32 v = 0;
    int any = 0;
    while (*s) {
        int d = hex_nib(*s++);
        if (d < 0) return -1;
        v = (v << 4) | (u32)d;
        any = 1;
    }
    if (!any) return -1;
    *out = v;
    return 0;
}

static int parse_dec(const char *s, u32 *out) {
    u32 v = 0;
    int any = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10U + (u32)(*s++ - '0');
        any = 1;
    }
    if (!any || *s != 0) return -1;
    *out = v;
    return 0;
}

static u64 now_us(void) {
    struct timespec t = {0, 0};
    sc3(SYS_clock_gettime, CLOCK_MONOTONIC, (i32)&t, 0);
    return (u64)t.tv_sec * 1000000ULL + (u64)(t.tv_nsec / 1000);
}

static void sleep_us(u32 us) {
    struct timespec ts;
    ts.tv_sec = (i32)(us / 1000000U);
    ts.tv_nsec = (i32)((us % 1000000U) * 1000U);
    sc3(SYS_nanosleep, (i32)&ts, 0, 0);
}

#define MAX_PAIRS 32
static u32 g_addr[MAX_PAIRS];
static u32 g_val[MAX_PAIRS];

int c_main(int argc, char **argv) {
    if (argc < 4) {
        out_str("usage: pigeon_x164_pin <interval_us> <duration_ms> <addr_hex>:<val_hex> [...]\n");
        return 1;
    }
    u32 interval_us = 0, duration_ms = 0;
    if (parse_dec(argv[1], &interval_us) != 0 || parse_dec(argv[2], &duration_ms) != 0) {
        out_str("bad interval/duration\n");
        return 1;
    }
    int np = argc - 3;
    if (np > MAX_PAIRS) np = MAX_PAIRS;
    for (int i = 0; i < np; i++) {
        const char *p = argv[3 + i];
        const char *colon = 0;
        for (const char *q = p; *q; q++) if (*q == ':') { colon = q; break; }
        if (!colon) { out_str("pair needs addr:val\n"); return 1; }
        char ab[16];
        int n = (int)(colon - p);
        if (n <= 0 || n >= (int)sizeof(ab)) { out_str("bad pair\n"); return 1; }
        for (int k = 0; k < n; k++) ab[k] = p[k];
        ab[n] = 0;
        if (parse_hex(ab, &g_addr[i]) != 0 || parse_hex(colon + 1, &g_val[i]) != 0) {
            out_str("bad hex\n");
            return 1;
        }
        g_addr[i] &= ~3U;
    }

    i32 fd = sc3(SYS_open, (i32)"/dev/mem", O_RDWR | O_SYNC, 0);
    if (fd < 0) { out_str("open /dev/mem failed\n"); return 2; }
    i32 map = sc6(SYS_mmap2, 0, (i32)MB_MAP_SIZE, PROT_RW, MAP_SHARED, fd, (i32)(MB_PHYS >> 12));
    i32 stmap = sc6(SYS_mmap2, 0, 4096, PROT_RW, MAP_SHARED, fd, (i32)(CP_STATUS_PHYS_PAGE >> 12));
    sc3(SYS_close, fd, 0, 0);
    if ((map < 0 && map > -4096) || (stmap < 0 && stmap > -4096)) {
        out_str("mmap2 failed\n");
        return 3;
    }
    volatile u32 *mb = (volatile u32 *)(u32)map;
    volatile u32 *pairs = (volatile u32 *)((u32)map + 0x1000U); /* MB_OUT_BASE */
    volatile u32 *cpst = (volatile u32 *)((u32)stmap + CP_STATE_OFF);
    if (mb[1] != 0x50494732U) {
        out_str("RTA7 hook magic missing\n");
        return 4;
    }

    u64 t0 = now_us();
    u64 end = t0 + (u64)duration_ms * 1000ULL;
    u32 rounds = 0, timeouts = 0;
    for (;;) {
        for (int i = 0; i < np; i++) {
            pairs[i * 2] = g_addr[i];
            pairs[i * 2 + 1] = g_val[i];
        }
        __asm__ volatile("dsb sy" ::: "memory");
        mb[3] = (u32)np;
        mb[2] = 17U; /* CMD_X164_BATCH: pairs -> type26 writes */
        __asm__ volatile("dsb sy" ::: "memory");
        u32 spins = 0;
        while (mb[2] != 0U) {
            if (++spins > 40000U) { timeouts++; mb[2] = 0U; break; }
            if ((spins & 63U) == 0U) sleep_us(100);
            __asm__ volatile("dmb sy" ::: "memory");
        }
        rounds++;
        if (now_us() >= end) break;
        if (interval_us) sleep_us(interval_us);
    }
    out_str("PIN rounds="); out_dec((i32)rounds);
    out_str(" words="); out_dec((i32)(rounds * (u32)np));
    out_str(" timeouts="); out_dec((i32)timeouts);
    out_str(" cp_state="); out_dec((i32)*cpst);
    out_str(" dt_ms="); out_dec((i32)((now_us() - t0) / 1000ULL));
    out_str("\n");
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
