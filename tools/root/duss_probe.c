/*
 * duss_probe.c — Freestanding AArch64 raw DUSS message-bus probe for DJI N3
 * (ZV300/e3t). Sends one "Logic"-framed datagram to a daemon's abstract unix
 * datagram socket @/duss/mb/0x<peer> and prints any reply datagrams.
 *
 * Wire format (reversed from libduml_frwk.so, see findings):
 *   mb_local_channel_create @ 0x11ccb0  socket(AF_UNIX,SOCK_DGRAM)+bind
 *   mb_local_channel_send   @ 0x11d430  sendto(..., MSG_DONTWAIT, @/duss/mb/0x<peer>)
 *   mb_pack_message_logic   @ 0x125b70  24-byte LE header + payload
 *   mb_parse_message_logic  @ 0x126040  magic 0xDEAD1221 check
 *
 * Header (24 bytes LE): magic u32=0xDEAD1221, target_machine u16=0,
 *   target_host u16, source_host u16, source_machine u16=0, seq_id u16,
 *   attr u16, msg_id u32=(cmd_set<<16)|cmd_id, payload_len u16, reserved u16=0.
 * Socket name: "/duss/mb/0x%x" abstract (sun_path[0]=0), addrlen=strlen+3.
 *
 * Build (same pattern as tools/root/tee_probe.c):
 *   clang --target=aarch64-linux-gnueabihf -O2 -Wall \
 *     -fno-stack-protector -nostdlib -nostdinc -fno-builtin \
 *     -static -fuse-ld=lld -Wl,--build-id=none -o duss_probe duss_probe.c
 *
 * Usage:
 *   duss_probe <peer_hex> <src_hex> <cmd_set_hex> <cmd_id_hex> <payload_hex|-> [seq_hex] [attr_hex]
 * Example (probe dji_sec 0x1c04, cmd_set 0, cmd_id 0x36 = sec_comm dispatcher, empty payload):
 *   duss_probe 1c04 9999 0 36 -
 * Example (sec_comm subcmd 6 network, inner len 4):
 *   duss_probe 1c04 9999 0 36 0600040000000000
 *
 * NOTE (live 2026-12-19, N3 fw 0900): direct sendto from the adb root shell
 * (u:r:su:s0) is denied with EACCES by sepolicy — there is no
 * (allow su ... (unix_dgram_socket (sendto))) rule in plat_sepolicy.cil.
 * The probe only works from a domain allowed to send to DJI daemon sockets,
 * or indirectly via the DUML 00/89 msg_send shell path (see
 * findings/root-and-security/n3-duss-raw-framing.md section 6).
 * WARNING: sec_comm subcmd 3 (antirollback_write), 5 (rpmb_clear) and 6 (license_auth)
 * are state-changing — never send those. Subcmd 4 = network/cert ops (read-only
 * selectors: 0x00 check_cert, 0x01 cert_md5, 0x02 cert_path; 0x10 RSA sign and
 * 0x20 device secret are sensitive). Numbering verified 2026-12-19 (jump table
 * @ 0x12143 + GOT/PLT) — see findings/root-and-security/n3-duss-raw-framing.md.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef long long i64;

#define SYS_write     64
#define SYS_exit      93
#define SYS_nanosleep 101
#define SYS_ppoll     73
#define SYS_socket    198
#define SYS_bind      200
#define SYS_sendto    206
#define SYS_recvfrom  207

#define AF_UNIX 1
#define SOCK_DGRAM 2
#define MSG_DONTWAIT 0x40
#define POLLIN 0x0001

static inline i64 sys1(i64 n, i64 a0) {
    register i64 x8 asm("x8") = n;
    register i64 x0 asm("x0") = a0;
    asm volatile("svc 0" : "+r"(x0) : "r"(x8) : "memory", "cc");
    return x0;
}
static inline i64 sys3(i64 n, i64 a0, i64 a1, i64 a2) {
    register i64 x8 asm("x8") = n;
    register i64 x0 asm("x0") = a0;
    register i64 x1 asm("x1") = a1;
    register i64 x2 asm("x2") = a2;
    asm volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory", "cc");
    return x0;
}
static inline i64 sys6(i64 n, i64 a0, i64 a1, i64 a2, i64 a3, i64 a4, i64 a5) {
    register i64 x8 asm("x8") = n;
    register i64 x0 asm("x0") = a0;
    register i64 x1 asm("x1") = a1;
    register i64 x2 asm("x2") = a2;
    register i64 x3 asm("x3") = a3;
    register i64 x4 asm("x4") = a4;
    register i64 x5 asm("x5") = a5;
    asm volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
    return x0;
}

static void putstr(const char *s) {
    i64 n = 0;
    while (s[n]) n++;
    sys3(SYS_write, 1, (i64)s, n);
}
static void putch(char c) { sys3(SYS_write, 1, (i64)&c, 1); }
static void puthex64(u64 v, int digits) {
    const char *h = "0123456789abcdef";
    char buf[16];
    int i;
    for (i = 0; i < digits; i++) {
        buf[digits - 1 - i] = h[(v >> (4 * i)) & 0xf];
    }
    sys3(SYS_write, 1, (i64)buf, digits);
}
static void puthexbuf(const u8 *p, int n) {
    int i;
    for (i = 0; i < n; i++) puthex64(p[i], 2);
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static u32 parse_hex(const char *s) {
    u32 v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (*s) {
        int d = hexval(*s++);
        if (d < 0) break;
        v = (v << 4) | (u32)d;
    }
    return v;
}
static int parse_hexbuf(const char *s, u8 *out, int max) {
    int n = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (s[0] && s[1] && n < max) {
        int hi = hexval(s[0]), lo = hexval(s[1]);
        if (hi < 0 || lo < 0) break;
        out[n++] = (u8)((hi << 4) | lo);
        s += 2;
    }
    return n;
}

struct sockaddr_un {
    u16 family;
    u8 path[108];
};

/* build abstract name "/duss/mb/0x<x>" into sa->path+1; returns addrlen */
static int make_addr(struct sockaddr_un *sa, u32 host) {
    static const char prefix[] = "/duss/mb/0x";
    int i, n = 0;
    sa->family = AF_UNIX;
    sa->path[0] = 0;
    for (i = 0; prefix[i]; i++) sa->path[1 + n++] = (u8)prefix[i];
    /* hex without leading zeros, at least 1 digit */
    {
        char tmp[8];
        int d = 0, started = 0;
        int shift;
        for (shift = 28; shift >= 0; shift -= 4) {
            int nib = (host >> shift) & 0xf;
            if (nib || started || shift == 0) {
                tmp[d++] = "0123456789abcdef"[nib];
                started = 1;
            }
        }
        for (i = 0; i < d; i++) sa->path[1 + n++] = (u8)tmp[i];
    }
    return n + 3; /* family(2) + nul(1) + name */
}

struct pollfd { int fd; short events; short revents; };
struct timespec { i64 sec; i64 nsec; };

/* Entry: capture the INITIAL stack pointer before any compiler prologue. */
__asm__(".global _start\n"
        "_start:\n"
        "mov x0, sp\n"
        "b duss_main\n");

void duss_main(u64 *initial_sp) {
    i64 argc = (i64)initial_sp[0];
    char **argv = (char **)&initial_sp[1];

    if (argc < 6) {
        putstr("usage: duss_probe <peer> <src> <cmd_set> <cmd_id> <payload_hex|-> [seq] [attr]\n");
        sys1(SYS_exit, 1);
    }

    u32 peer = parse_hex(argv[1]);
    u32 src = parse_hex(argv[2]);
    u32 cmd_set = parse_hex(argv[3]);
    u32 cmd_id = parse_hex(argv[4]);
    u32 seq = argc > 6 ? parse_hex(argv[6]) : 0;
    u32 attr = argc > 7 ? parse_hex(argv[7]) : 0;

    u8 payload[1024];
    int paylen = 0;
    if (argv[5][0] != '-') paylen = parse_hexbuf(argv[5], payload, 1024);

    i64 fd = sys3(SYS_socket, AF_UNIX, SOCK_DGRAM, 0);
    if (fd < 0) { putstr("socket rc="); puthex64((u64)-fd, 4); putch('\n'); sys1(SYS_exit, 1); }

    struct sockaddr_un sa;
    int alen = make_addr(&sa, src);
    i64 rc = sys3(SYS_bind, fd, (i64)&sa, alen);
    putstr("bind src=0x"); puthex64(src, 4); putstr(" rc="); puthex64((u64)(rc < 0 ? -rc : rc), 4); putch('\n');
    if (rc < 0) sys1(SYS_exit, 1);

    /* build Logic header + payload */
    u8 buf[1100];
    u32 msg_id = (cmd_set << 16) | cmd_id;
    buf[0] = 0x21; buf[1] = 0x12; buf[2] = 0xad; buf[3] = 0xde; /* 0xDEAD1221 LE */
    buf[4] = 0; buf[5] = 0;             /* target_machine */
    buf[6] = (u8)(peer & 0xff); buf[7] = (u8)(peer >> 8);   /* target_host */
    buf[8] = (u8)(src & 0xff); buf[9] = (u8)(src >> 8);     /* source_host */
    buf[10] = 0; buf[11] = 0;           /* source_machine */
    buf[12] = (u8)(seq & 0xff); buf[13] = (u8)(seq >> 8);   /* seq_id */
    buf[14] = (u8)(attr & 0xff); buf[15] = (u8)(attr >> 8); /* attr */
    buf[16] = (u8)(msg_id & 0xff); buf[17] = (u8)((msg_id >> 8) & 0xff);
    buf[18] = (u8)((msg_id >> 16) & 0xff); buf[19] = (u8)((msg_id >> 24) & 0xff);
    buf[20] = (u8)(paylen & 0xff); buf[21] = (u8)(paylen >> 8); /* payload_len */
    buf[22] = 0; buf[23] = 0;           /* reserved */
    int i;
    for (i = 0; i < paylen; i++) buf[24 + i] = payload[i];

    struct sockaddr_un dst;
    int dalen = make_addr(&dst, peer);
    i64 src_rc = sys6(SYS_sendto, fd, (i64)buf, 24 + paylen, MSG_DONTWAIT, (i64)&dst, dalen);
    putstr("sendto peer=0x"); puthex64(peer, 4);
    putstr(" msg_id=0x"); puthex64(msg_id, 8);
    putstr(" len="); puthex64(24 + paylen, 4);
    putstr(" rc="); puthex64((u64)(src_rc < 0 ? -src_rc : src_rc), 8); putch('\n');

    /* wait up to 3s for reply datagrams */
    int round;
    for (round = 0; round < 3; round++) {
        struct pollfd pfd;
        struct timespec ts;
        pfd.fd = (int)fd; pfd.events = POLLIN; pfd.revents = 0;
        ts.sec = 1; ts.nsec = 0;
        i64 prc = sys6(SYS_ppoll, (i64)&pfd, 1, (i64)&ts, 0, 0, 0);
        if (prc <= 0) break;
        u8 rbuf[2048];
        i64 rlen = sys6(SYS_recvfrom, fd, (i64)rbuf, 2048, MSG_DONTWAIT, 0, 0);
        if (rlen <= 0) break;
        putstr("reply len="); puthex64((u64)rlen, 4); putstr(" : ");
        puthexbuf(rbuf, (int)rlen > 64 ? 64 : (int)rlen);
        if (rlen > 64) putstr("...");
        putch('\n');
    }
    putstr("done\n");
    sys1(SYS_exit, 0);
}
