/*
 * pigeon_kmod_probe.c — Live probe for sdr/pigeon_kmod (pigeon_analog_dma.ko).
 *
 * Freestanding ARMv7 Pigeon AP0 tool, strictly receive-only.  Queries the
 * /dev/analog_iq geometry, optionally switches 15.36/30.72 MSPS geometry,
 * enables slot-follow and measures raw IQ read throughput / duplicate hashes;
 * optionally dumps slots and checks /dev/analog_fm read throughput.
 *
 * Usage on Pigeon:
 *   pigeon_kmod_probe [slots=32] [set15|set30] [nofollow] [dump=/tmp/iq.bin] [nofm]
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int i32;

#define SYS_read 3
#define SYS_write 4
#define SYS_open 5
#define SYS_close 6
#define SYS_ioctl 54
#define SYS_sched_yield 158
#define SYS_mmap2 192
#define SYS_clock_gettime 263

#define O_RDONLY 0
#define O_RDWR 2
#define O_CREAT 0100
#define O_TRUNC 01000
#define O_WRONLY 1
#define CLOCK_MONOTONIC 1
#define EAGAIN_NEG 11

#define IOC_GET_SLOT_BYTES 0x5006U
#define IOC_GET_SLOT_COUNT 0x5007U
#define IOC_GET_RAW_RATE   0x5008U
#define IOC_GET_SLOT_NS    0x5009U
#define IOC_GET_FM_RATE    0x500AU
#define IOC_GET_RING_BYTES 0x500BU
#define IOC_SET_15M        0x5002U
#define IOC_SET_30M        0x5001U
#define IOC_FOLLOW_SLOTS   0x500CU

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

static void out_str(const char *s) {
    u32 n = 0;
    while (s[n]) n++;
    sc3(SYS_write, 1, (i32)s, (i32)n);
}
static void out_u32(u32 v) {
    char b[12];
    int p = 11;
    if (v == 0U) { b[p--] = '0'; }
    while (v) { b[p--] = (char)('0' + (v % 10U)); v /= 10U; }
    sc3(SYS_write, 1, (i32)(b + p + 1), 11 - p);
}
static void out_i32(i32 v) {
    if (v < 0) { out_str("-"); out_u32((u32)(-v)); }
    else out_u32((u32)v);
}
static void out_hex32(u32 v) {
    static const char h[] = "0123456789abcdef";
    char b[11];
    b[0] = '0'; b[1] = 'x';
    for (int i = 0; i < 8; i++) b[2 + i] = h[(v >> (28 - 4 * i)) & 15U];
    b[10] = 0;
    out_str(b);
}
static int streq(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}
static int starts_with(const char *a, const char *b) {
    while (*b) { if (*a++ != *b++) return 0; }
    return 1;
}
static u32 parse_u32(const char *s) {
    u32 v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10U + (u32)(*s++ - '0');
    return v;
}
static u32 now_us(void) {
    struct timespec t = {0, 0};
    sc2(SYS_clock_gettime, CLOCK_MONOTONIC, (i32)&t);
    return (u32)t.tv_sec * 1000000U + (u32)(t.tv_nsec / 1000);
}

static u8 iq_buf[122880] __attribute__((aligned(64)));
static u8 fm_buf[20480] __attribute__((aligned(64)));

static long ioc(i32 fd, u32 cmd, u32 arg) {
    return (long)sc3(SYS_ioctl, fd, (i32)cmd, (i32)arg);
}

static void print_geom(const char *tag, i32 fd) {
    i32 sb = (i32)ioc(fd, IOC_GET_SLOT_BYTES, 0);
    i32 sc = (i32)ioc(fd, IOC_GET_SLOT_COUNT, 0);
    i32 raw = (i32)ioc(fd, IOC_GET_RAW_RATE, 0);
    i32 ns = (i32)ioc(fd, IOC_GET_SLOT_NS, 0);
    i32 fm = (i32)ioc(fd, IOC_GET_FM_RATE, 0);
    i32 ring = (i32)ioc(fd, IOC_GET_RING_BYTES, 0);
    out_str(tag);
    out_str(" slot_bytes="); out_i32(sb);
    out_str(" slot_count="); out_i32(sc);
    out_str(" raw_rate_hz="); out_i32(raw);
    out_str(" slot_ns="); out_i32(ns);
    out_str(" fm_rate_hz="); out_i32(fm);
    out_str(" ring_bytes="); out_i32(ring);
    out_str("\n");
}

static u32 slot_hash(const u8 *p, u32 len) {
    u32 h = 2166136261U;
    for (u32 i = 0; i + 4U <= len; i += 4U) {
        u32 v = (u32)p[i] | ((u32)p[i + 1] << 8) |
                ((u32)p[i + 2] << 16) | ((u32)p[i + 3] << 24);
        h ^= v;
        h *= 16777619U;
    }
    return h;
}

int c_main(int argc, char **argv) {
    u32 want_slots = 32U;
    int set_mode = 0; /* 0 none, 15, 30 */
    u32 set_sb = 0U, set_sc = 0U;
    int nofollow = 0;
    int want_fm = 1;
    const char *dump_path = 0;
    for (int i = 1; i < argc; i++) {
        if (streq(argv[i], "set15")) set_mode = 15;
        else if (streq(argv[i], "set30")) set_mode = 30;
        else if (streq(argv[i], "nofollow")) nofollow = 1;
        else if (streq(argv[i], "nofm")) want_fm = 0;
        else if (starts_with(argv[i], "dump=")) dump_path = argv[i] + 5;
        else if (starts_with(argv[i], "geom=")) {
            const char *q = argv[i] + 5;
            u32 sb = 0, sc = 0;
            while (*q >= '0' && *q <= '9') sb = sb * 10U + (u32)(*q++ - '0');
            if (*q == 'x' || *q == 'X' || *q == ',') q++;
            while (*q >= '0' && *q <= '9') sc = sc * 10U + (u32)(*q++ - '0');
            if (sb && sc) { set_sb = sb; set_sc = sc; }
        }
        else if (argv[i][0] >= '0' && argv[i][0] <= '9') {
            want_slots = parse_u32(argv[i]);
            if (want_slots == 0U) want_slots = 1U;
        }
    }

    i32 fd = sc3(SYS_open, (i32)"/dev/analog_iq", O_RDWR, 0);
    if (fd < 0) {
        out_str("open /dev/analog_iq failed: "); out_i32(fd); out_str("\n");
        return 2;
    }
    print_geom("IQ_GEOM", fd);
    if (set_mode == 15) {
        out_str("SET_15M rc="); out_i32((i32)ioc(fd, IOC_SET_15M, 0)); out_str("\n");
    } else if (set_mode == 30) {
        out_str("SET_30M rc="); out_i32((i32)ioc(fd, IOC_SET_30M, 0)); out_str("\n");
    } else if (set_sb && set_sc) {
        out_str("SET_SB rc="); out_i32((i32)ioc(fd, 0x5003U, set_sb));
        out_str(" SET_SC rc="); out_i32((i32)ioc(fd, 0x5004U, set_sc)); out_str("\n");
    }
    if (set_mode || set_sb || set_sc) print_geom("IQ_GEOM_AFTER", fd);

    i32 slot_bytes = (i32)ioc(fd, IOC_GET_SLOT_BYTES, 0);
    if (slot_bytes <= 0 || slot_bytes > (i32)sizeof(iq_buf)) {
        out_str("bad slot_bytes="); out_i32(slot_bytes); out_str("\n");
        sc1(SYS_close, fd);
        return 3;
    }
    int follow = 0;
    if (!nofollow) {
        long rc = ioc(fd, IOC_FOLLOW_SLOTS, 0);
        out_str("FOLLOW rc="); out_i32((i32)rc); out_str("\n");
        follow = rc >= 0;
    }

    i32 dfd = -1;
    if (dump_path) {
        dfd = sc3(SYS_open, (i32)dump_path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        out_str("DUMP fd="); out_i32(dfd); out_str(" path="); out_str(dump_path); out_str("\n");
    }

    u32 got = 0U, eagain = 0U, dup_hash = 0U, prev_hash = 0U;
    u32 bytes = 0U;
    u32 first_word = 0U;
    u32 t0 = now_us();
    while (got < want_slots) {
        i32 rc = sc3(SYS_read, fd, (i32)iq_buf, slot_bytes);
        if (rc == -EAGAIN_NEG) {
            eagain++;
            if (eagain > 200000U) break;
            sc1(SYS_sched_yield, 0);
            continue;
        }
        if (rc <= 0) {
            out_str("READ_ERR rc="); out_i32(rc); out_str("\n");
            break;
        }
        u32 h = slot_hash(iq_buf, (u32)rc);
        if (got > 0U && h == prev_hash) dup_hash++;
        prev_hash = h;
        first_word = (u32)iq_buf[0] | ((u32)iq_buf[1] << 8) |
                     ((u32)iq_buf[2] << 16) | ((u32)iq_buf[3] << 24);
        if (dfd >= 0) sc3(SYS_write, dfd, (i32)iq_buf, rc);
        bytes += (u32)rc;
        got++;
    }
    u32 elapsed = now_us() - t0;
    if (elapsed == 0U) elapsed = 1U;
    u32 mbps_x100 = (bytes * 100U) / elapsed;
    out_str("IQ_READ follow="); out_i32(follow);
    out_str(" slots="); out_u32(got);
    out_str(" bytes="); out_u32(bytes);
    out_str(" elapsed_us="); out_u32(elapsed);
    out_str(" mbps_x100="); out_u32(mbps_x100);
    out_str(" eagain="); out_u32(eagain);
    out_str(" dup_hash="); out_u32(dup_hash);
    out_str(" last_first_word="); out_hex32(first_word);
    out_str("\n");
    if (dfd >= 0) sc1(SYS_close, dfd);

    if (want_fm) {
        i32 ffd = sc3(SYS_open, (i32)"/dev/analog_fm", O_RDONLY, 0);
        if (ffd < 0) {
            out_str("open /dev/analog_fm failed: "); out_i32(ffd); out_str("\n");
        } else {
            u32 fbytes = 0U;
            u32 frc = 0U, feagain = 0U, fchunks = 0U;
            u32 ft0 = now_us();
            while (fchunks < 8U) {
                i32 rc = sc3(SYS_read, ffd, (i32)fm_buf, (i32)sizeof(fm_buf));
                if (rc == -EAGAIN_NEG) {
                    feagain++;
                    if (feagain > 50U) break;
                    sc1(SYS_sched_yield, 0);
                    continue;
                }
                if (rc <= 0) { frc = (u32)(-rc); break; }
                fbytes += (u32)rc;
                fchunks++;
            }
            u32 felapsed = now_us() - ft0;
            if (felapsed == 0U) felapsed = 1U;
            out_str("FM_READ chunks="); out_u32(fchunks);
            out_str(" bytes="); out_u32((u32)fbytes);
            out_str(" elapsed_us="); out_u32(felapsed);
            out_str(" mbps_x100="); out_u32((fbytes * 100U) / felapsed);
            out_str(" err="); out_u32(frc);
            out_str(" eagain="); out_u32(feagain);
            out_str("\n");
            sc1(SYS_close, ffd);
        }
    }
    sc1(SYS_close, fd);
    return got ? 0 : 4;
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
