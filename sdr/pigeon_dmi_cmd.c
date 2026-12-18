/*
 * pigeon_dmi_cmd.c — Freestanding ARM tool (ARMv7 and AArch64) to send a raw
 * 0xFEEDFACE AP->CP frame to /dev/dmi_msg_local_cmd and dump the CP reply.
 *
 * The frame is the Pigeon's/Sparrow's local AP->CP command channel:
 *   [0xFEEDFACE][hdr u16: set<<14 | (1+plen)][cmd_id][payload...]
 * The CP replies on the same fd; heartbeats and other traffic may interleave.
 *
 * Build (32-bit, Pigeon die / ARMv7):
 *   clang --target=armv7a-linux-gnueabihf -O2 -Wall \
 *     -fno-stack-protector -nostdlib -nostdinc -fno-builtin \
 *     -static -fuse-ld=lld -Wl,--build-id=none \
 *     -o pigeon_dmi_cmd pigeon_dmi_cmd.c
 *
 * Build (64-bit, E3T host AP / AArch64 — the N3's / G2 host's dmi):
 *   clang --target=aarch64-linux-gnueabihf -O2 -Wall \
 *     -fno-stack-protector -nostdlib -nostdinc -fno-builtin \
 *     -static -fuse-ld=lld -Wl,--build-id=none \
 *     -o dmi_cmd64 pigeon_dmi_cmd.c
 *
 * Usage (either arch):
 *   dmi_cmd <set> <cmd_id_hex> [payload_hex]
 *
 * Examples:
 *   # SDR_AP_CMD_REQ_SDR_RT_STATUS (set 3, id 0x0d, empty payload)
 *   dmi_cmd 3 0d
 *   # SDR_AP_CMD_SDR_DEBUG_READ (set 3, id 0x06, addr=0xFFFC1000, src=0, type=4)
 *   dmi_cmd 3 06 0010fcff0004
 */

#define STR2(x) #x
#define STR(x) STR2(x)

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int i32;
typedef long i64;

/* Linux syscall numbers — ARM EABI (armv7) vs asm-generic (aarch64) */
#if defined(__aarch64__)
#define SYS_read        63
#define SYS_write       64
#define SYS_open        56   /* openat(AT_FDCWD, path, flags, mode) */
#define SYS_close       57
#define SYS_poll        73   /* ppoll */
#define SYS_exit_group  94
#define AT_FDCWD        (-100)
#define EXIT_NR         94
#else
#define SYS_read        3
#define SYS_write       4
#define SYS_open        5
#define SYS_close       6
#define SYS_poll        168
#define SYS_exit_group  248
#define EXIT_NR         248
#endif

#define O_RDWR      2
#define O_NONBLOCK  04000
#define POLLIN      1

struct pollfd {
    int fd;
    short events;
    short revents;
};

#if defined(__aarch64__)

static inline i64 sc3(i64 n, i64 a0, i64 a1, i64 a2) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
    return x0;
}

#if defined(__aarch64__)
static inline i64 sc5(i64 n, i64 a0, i64 a1, i64 a2, i64 a3, i64 a4) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    register i64 x3 __asm__("x3") = a3;
    register i64 x4 __asm__("x4") = a4;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory");
    return x0;
}
#endif

#else /* armv7 */

static inline i32 sc3(i32 n, i32 a0, i32 a1, i32 a2) {
    register i32 r7 __asm__("r7") = n;
    register i32 r0 __asm__("r0") = a0;
    register i32 r1 __asm__("r1") = a1;
    register i32 r2 __asm__("r2") = a2;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2) : "memory");
    return r0;
}

#define SC3_t i32

#endif

#ifndef SC3_t
#define SC3_t i64
#endif

static u32 xstrlen(const char *s) {
    u32 n = 0;
    while (s[n]) n++;
    return n;
}

static void out_str(const char *s) {
    sc3(SYS_write, 1, (i64)s, (i64)xstrlen(s));
}

static void out_hex_byte(u8 b) {
    static const char h[] = "0123456789abcdef";
    char buf[2];
    buf[0] = h[b >> 4];
    buf[1] = h[b & 0xf];
    sc3(SYS_write, 1, (i64)buf, 2);
}

static void out_dec(i64 v) {
    char buf[24];
    int p = 23;
    int neg = 0;
    if (v < 0) { neg = 1; v = -v; }
    if (v == 0) buf[p--] = '0';
    while (v > 0) { buf[p--] = (char)('0' + (v % 10)); v /= 10; }
    if (neg) buf[p--] = '-';
    sc3(SYS_write, 1, (i64)(buf + p + 1), 23 - p);
}

static int hex_nib(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static u8 tx_buf[1024];
static u8 rx_buf[4096];

int c_main(int argc, char **argv) {
    if (argc < 3) {
        out_str("usage: dmi_cmd <set> <cmd_id_hex> [payload_hex] [device]\n");
        return 1;
    }

    u32 cmd_set = (u32)(argv[1][0] - '0') & 3U;
    int h0 = hex_nib(argv[2][0]);
    int h1 = argv[2][1] ? hex_nib(argv[2][1]) : -1;
    u8 cmd_id = (h1 >= 0) ? (u8)((h0 << 4) | h1) : (u8)h0;

    u32 plen = 0;
    if (argc >= 4) {
        const char *p = argv[3];
        while (p[0] && p[1] && plen < sizeof(tx_buf) - 16) {
            int a = hex_nib(p[0]), b = hex_nib(p[1]);
            if (a < 0 || b < 0) break;
            tx_buf[7 + plen] = (u8)((a << 4) | b);
            plen++;
            p += 2;
        }
    }

    /* 0xFEEDFACE frame */
    tx_buf[0] = 0xCE;
    tx_buf[1] = 0xFA;
    tx_buf[2] = 0xED;
    tx_buf[3] = 0xFE;
    u16 hdr = (u16)((cmd_set << 14) | ((1U + plen) & 0x3FFU));
    tx_buf[4] = (u8)(hdr & 0xFFU);
    tx_buf[5] = (u8)(hdr >> 8);
    tx_buf[6] = cmd_id;

    #if defined(__aarch64__)
    const char *dev = argc >= 5 ? argv[4] : "/dev/dmi_msg_local_cmd";
    i64 fd = sc3(SYS_open, (i64)AT_FDCWD, (i64)dev, O_RDWR | O_NONBLOCK);
#else
    const char *dev = argc >= 5 ? argv[4] : "/dev/dmi_msg_local_cmd";
    i64 fd = sc3(SYS_open, (i64)dev, O_RDWR | O_NONBLOCK, 0);
#endif
    if (fd < 0) {
        out_str("open "); out_str(dev); out_str(" failed: ");
        out_dec(fd);
        out_str("\n");
        return 2;
    }

    /* Drain any stale queued messages */
    for (int i = 0; i < 8; i++) {
        i64 dr = sc3(SYS_read, fd, (i64)rx_buf, sizeof(rx_buf));
        if (dr <= 0) break;
    }

    i64 wr = sc3(SYS_write, fd, (i64)tx_buf, (i64)(7 + plen));
    out_str("TX ("); out_dec(wr); out_str(" B): ");
    for (u32 i = 0; i < 7 + plen; i++) out_hex_byte(tx_buf[i]);
    out_str("\n");

    /* Poll up to ~1.8 s for replies (may get heartbeat + our reply) */
    for (int tries = 0; tries < 6; tries++) {
        struct pollfd pfd;
        pfd.fd = (int)fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        #if defined(__aarch64__)
        i64 pr = sc5(SYS_poll, (i64)&pfd, 1, 300, 0, 0);
#else
        i64 pr = sc3(SYS_poll, (i64)&pfd, 1, 300);
#endif
        if (pr <= 0) continue;
        i64 rd = sc3(SYS_read, fd, (i64)rx_buf, sizeof(rx_buf));
        if (rd > 0) {
            out_str("RX ("); out_dec(rd); out_str(" B): ");
            u32 show = (u64)rd > 128 ? 128 : (u32)rd;
            for (u32 i = 0; i < show; i++) out_hex_byte(rx_buf[i]);
            out_str("\n");
        }
    }

    sc3(SYS_close, fd, 0, 0);
    return 0;
}

#if defined(__aarch64__)

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr x0, [sp]\n"        /* argc */
        "add x1, sp, #8\n"      /* argv */
        "bl c_main\n"
        "mov x8, #" STR(EXIT_NR) "\n" /* exit_group */
        "svc #0\n"
    );
}

#else /* armv7 */

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr r0, [sp]\n"
        "add r1, sp, #4\n"
        "bl c_main\n"
        "mov r7, #" STR(EXIT_NR) "\n"
        "svc #0\n"
    );
}

#endif
