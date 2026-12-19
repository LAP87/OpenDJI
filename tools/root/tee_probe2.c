/*
 * tee_probe.c — Freestanding AArch64 raw Linux TEE subsystem client for the
 * DJI e3t (ZV300/N3) secure TAs:
 *   TA1 "amt"  e91c9402-64a0-470f-88e7-bf5d3c606b6a (libamt_util.so client)
 *   TA2 "fw"   09db16c0-873b-4fed-b87ea5d2b86293a2 (libfw_util_ca.so client)
 *
 * Talks to /dev/tee0 with the exact ioctl request values used by the device's
 * own /system/lib64/libteec.so (verified by disassembly):
 *   TEE_IOC_VERSION      0x800ca400  (12-byte arg)
 *   TEE_IOC_SHM_ALLOC    0xc010a401  (16-byte arg; vendor kernel returns a
 *                                     MAPPABLE FD as the return value)
 *   TEE_IOC_OPEN_SESSION 0x8010a402  (buf_data -> open_session_arg)
 *   TEE_IOC_INVOKE       0x8010a403  (buf_data -> invoke_arg)
 *   TEE_IOC_CLOSE_SESSION 0x8004a405 (4-byte arg)
 *   TEE_IOC_SHM_REGISTER 0xc018a409  (24-byte arg; EINVAL on this kernel)
 *   TEE_IOC_SHM_REGISTER_FD 0xc018a408 (24-byte arg; for ION/dma-buf fds)
 *
 * The TAs require num_params=4 with unused slots ATTR_NONE; open buf_len=184,
 * invoke buf_len=152. All sessions use clnt_login=0 (LOGIN_PUBLIC).
 *
 * ION (vendor ABI, from on-device libion.so disassembly + live ioctl sweep
 * 2026-12-19):
 *   new-ABI alloc ioctl 0xc0204900 (nr 0, 32-byte arg):
 *     { u64 len; u64 align; u32 heap_mask; u32 flags; u32 handle(out); u32 pad }
 *     (the fd is then derived from the handle via ION_IOC_SHARE 0xc0084904)
 *   nr8/size24 query 0xc0184908 returns u32 2 (heap count / ABI version)
 *   legacy probe ioctl 0xc0044901 (nr 1, 4-byte arg) answers EINVAL (case
 *   exists) — libion treats any non-ENOTTY probe result as "new ABI".
 *
 * Build (same toolchain pattern as sdr/pigeon_dmi_cmd.c):
 *   clang --target=aarch64-linux-gnueabihf -O2 -Wall \
 *     -fno-stack-protector -nostdlib -nostdinc -fno-builtin \
 *     -static -fuse-ld=lld -Wl,--build-id=none \
 *     -o tee_probe tee_probe.c
 *
 * Usage:
 *   tee_probe [ta2]                     print TEE version + shm info only
 *   tee_probe [ta2] <cmd_hex> [spec ...]
 *
 * Param specs (up to 4 params, applied in order; offsets/lengths/cmd in HEX):
 *   v1:AA:BB     VALUE_INPUT   a=0xAA b=0xBB
 *   v2           VALUE_OUTPUT
 *   v3:AA:BB     VALUE_INOUT   a=0xAA b=0xBB
 *   m5:OFF:LEN   MEMREF input        (allocated shm buffer)
 *   m6:OFF:LEN   MEMREF output
 *   m7:OFF:LEN   MEMREF inout
 *   M5:OFF:LEN   MEMREF input        (ION fd-backed shm, see I: spec)
 *   M6:OFF:LEN   MEMREF output       (ION fd-backed)
 *   M7:OFF:LEN   MEMREF inout        (ION fd-backed)
 *   I:PATH:MASK:FLAGS  allocate ION buffer with file PATH content (heap mask
 *                      and register flags in HEX), register the ion fd with
 *                      the TEE; subsequent M5/M6/M7 specs use this shm.
 *                      NOTE: FLAGS is parsed but currently IGNORED — the
 *                      REGISTER_FD call always passes flags=0 and the ION
 *                      alloc flags are hardcoded 0 (as the device's own
 *                      libion/libteec do); only MASK takes effect. If the
 *                      ION path fails, the tool falls back to a plain TEE
 *                      SHM_ALLOC — that fallback is UNTESTED (not
 *                      live-verified on device).
 *   h:OFF:HEX    preload shm at OFF with hex bytes (before invoke)
 *   s:OFF:TEXT   preload shm at OFF with raw text bytes
 *   d:OFF:LEN    hexdump shm region after invoke
 *   D:OFF:LEN    hexdump ION buffer region after invoke
 *
 * Examples (TA1 amt):
 *   tee_probe 3 v2                                  pro_state
 *   tee_probe 23 s:0:firmware.antirollback m5:0:16 m6:16:40 d:10:50
 * Examples (TA2 fw verify — needs the device's ION heap mask, try 1/2/4/8):
 *   tee_probe ta2 2 I:/data/local/tmp/mod.ta:4:3 M7:0:100000 s:0:teeta M5:0:20 v1:1:0 v1:1:0 D:0:40
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int i32;
typedef int s32;
typedef long long i64;

#define SYS_read        63
#define SYS_write       64
#define SYS_openat      56
#define SYS_close       57
#define SYS_lseek       62
#define SYS_ioctl       29
#define SYS_mmap        222
#define SYS_exit_group  94
#define AT_FDCWD        (-100)
#define O_RDWR          2
#define O_RDONLY        0
#define SEEK_SET        0
#define SEEK_END        2

#define STR2(x) #x
#define STR(x) STR2(x)

static inline i64 sc3(i64 n, i64 a0, i64 a1, i64 a2) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
    return x0;
}

static inline i64 sc6(i64 n, i64 a0, i64 a1, i64 a2, i64 a3, i64 a4, i64 a5) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    register i64 x3 __asm__("x3") = a3;
    register i64 x4 __asm__("x4") = a4;
    register i64 x5 __asm__("x5") = a5;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}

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

static void out_hex32(u32 v) {
    out_hex_byte((u8)(v >> 24));
    out_hex_byte((u8)(v >> 16));
    out_hex_byte((u8)(v >> 8));
    out_hex_byte((u8)v);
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

static u32 parse_hex(const char *s) {
    u32 v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (*s) {
        int n = hex_nib(*s);
        if (n < 0) break;
        v = (v << 4) | (u32)n;
        s++;
    }
    return v;
}

/* ---- TEE UAPI (values verified against device libteec.so) ---- */

#define TEE_IOC_VERSION       0x800ca400u
#define TEE_IOC_SHM_ALLOC     0xc010a401u
#define TEE_IOC_OPEN_SESSION  0x8010a402u
#define TEE_IOC_INVOKE        0x8010a403u
#define TEE_IOC_CLOSE_SESSION 0x8004a405u
#define TEE_IOC_SHM_REGISTER  0xc018a409u
#define TEE_IOC_SHM_REGISTER_FD 0xc018a408u

#define ATTR_NONE         0
#define ATTR_VALUE_INPUT  1
#define ATTR_VALUE_OUTPUT 2
#define ATTR_VALUE_INOUT  3
#define ATTR_MEMREF_INPUT  5
#define ATTR_MEMREF_OUTPUT 6
#define ATTR_MEMREF_INOUT  7

/* vendor ION new-ABI alloc (from on-device libion.so: mov w1,#0x4900; movk w1,#0xc020,lsl#16
 * => 0xc0204900 = _IOWR('I', 0, 32B) — verified live by ioctl sweep 2026-12-19:
 * nr0/size32 answers EINVAL for len=0 (case exists), nr1/size32 is ENOTTY.
 * ALLOC returns a u32 HANDLE at arg offset 24; ion_share() then converts
 * handle->fd via 0xc0084904 (_IOWR('I',4,8B) {u32 handle; u32 fd(out)@4}). */
#define ION_IOC_ALLOC     0xc0204900u
#define ION_IOC_SHARE     0xc0084904u
/* nr8/size24 query — returns u32 2 in arg word 0 with zeroed input (live sweep) */
#define ION_IOC_QUERY8    0xc0184908u

struct tee_param {
    u64 attr;
    u64 a;
    u64 b;
    u64 c;
};

struct open_session_arg {
    u8  uuid[16];
    u8  clnt_uuid[16];
    u32 clnt_login;
    u32 cancel_id;
    u32 session;
    u32 ret;
    u32 ret_origin;
    u32 num_params;
    struct tee_param params[4];
};

struct invoke_arg {
    u32 func;
    u32 session;
    u32 cancel_id;
    u32 ret;
    u32 ret_origin;
    u32 num_params;
    struct tee_param params[4];
};

struct buf_data {
    u64 buf_ptr;
    u64 buf_len;
};

/* TA UUIDs, wire format (field-wise byte-swapped in-memory TEEC_UUID) */
static const u8 ta1_uuid_wire[16] = {
    0xe9, 0x1c, 0x94, 0x02, 0x64, 0xa0, 0x47, 0x0f,
    0x88, 0xe7, 0xbf, 0x5d, 0x3c, 0x60, 0x6b, 0x6a
};
static const u8 ta2_uuid_wire[16] = {
    0x09, 0xdb, 0x16, 0xc0, 0x87, 0x3b, 0x4f, 0xed,
    0xb8, 0x7e, 0xa5, 0xd2, 0xb8, 0x62, 0x93, 0xa2
};

#define SHM_SIZE 16384
static u8 shm_buf[SHM_SIZE] __attribute__((aligned(4096)));
static struct open_session_arg open_arg;
static struct invoke_arg invoke_arg_buf;
static struct buf_data io_buf;
static i64 tee_fd_global = -1;

/* ION state (single I: spec supported) */
static i64  ion_fd = -1;
static u8  *ion_buf = 0;
static u64  ion_len = 0;
static s32  ion_shm_id = -1;
static i64  ion_mmap_fd __attribute__((unused)) = -1;   /* fd we mmap'd (ion fd or tee shm fd); write-only diagnostic state, no reader yet */

/* Allocate a TEE shm of `size` bytes, mmap it, return shm id (or -errno).
 * Sets *out_buf / *out_fd. Vendor quirk: SHM_ALLOC returns a mappable fd.
 * UNTESTED (scoped negative): reached only via the I: spec TEE-shm fallback
 * (Path B in c_main); no on-device run has exercised it — the 2026-12-19
 * live sessions on N3 e3t_zv300 (fw 01.00.0900) used the ION-fd Path A
 * only. Treat any output from this path as unconfirmed. */
static s32 tee_shm_alloc_map(u64 size, u8 **out_buf, i64 *out_fd) {
    struct { u64 size; u32 flags; s32 id; } al;
    u64 aligned = (size + 0xfff) & ~0xfffULL;
    al.size = aligned;
    al.flags = 0;
    al.id = 0;
    i64 rc = sc3(SYS_ioctl, tee_fd_global, (i64)TEE_IOC_SHM_ALLOC, (i64)&al);
    if (rc < 0) return (s32)rc;
    i64 m = sc6(SYS_mmap, 0, (i64)aligned, 3 /*PROT_RW*/, 1 /*MAP_SHARED*/, rc, 0);
    if (m < 0) { sc3(SYS_close, rc, 0, 0); return (s32)m; }
    *out_buf = (u8 *)m;
    *out_fd = rc;
    return al.id;
}

static void dump_region(u8 *buf, u64 buflen, u32 off, u32 len, const char *tag) {
    if (off + len > buflen) len = (u32)(buflen - off);
    out_str(tag); out_str("["); out_dec(off); out_str(".."); out_dec(off + len); out_str("): ");
    for (u32 i = 0; i < len; i++) out_hex_byte(buf[off + i]);
    out_str("\n");
}

/* Read entire file into a buffer; returns length or -errno */
static i64 read_file_into(const char *path, u8 *dst, u64 maxlen) {
    i64 fd = sc3(SYS_openat, (i64)AT_FDCWD, (i64)path, O_RDONLY);
    if (fd < 0) return fd;
    u64 total = 0;
    while (total < maxlen) {
        i64 r = sc3(SYS_read, fd, (i64)(dst + total), (i64)(maxlen - total));
        if (r <= 0) break;
        total += (u64)r;
    }
    sc3(SYS_close, fd, 0, 0);
    return (i64)total;
}

/* u64 file size via read loop is wasteful; use lseek-less approach: read in
 * chunks into the ion buffer directly (caller passes maxlen). */

static i64 ion_alloc_fd(u64 len, u32 heap_mask, u32 flags) {
    (void)flags;   /* currently ignored: alloc flags are hardcoded 0 below
                     * (device libion ion_create_with_heap_mask passes 0) */
    i64 ifd = sc3(SYS_openat, (i64)AT_FDCWD, (i64)"/dev/ion", O_RDWR);
    if (ifd < 0) { out_str("open /dev/ion failed: "); out_dec(ifd); out_str("\n"); return ifd; }
    struct {
        u64 len;
        u64 align;
        u32 heap_mask;
        u32 flags;
        u32 handle;   /* out @24 */
        u32 pad;
    } al;
    al.len = len;
    al.align = 0x10;   /* device libfw_util passes align=0x10 */
    al.heap_mask = heap_mask;
    al.flags = 0;      /* device ion_create_with_heap_mask passes flags=0 */
    al.handle = 0;
    al.pad = 0;
    i64 rc = sc3(SYS_ioctl, ifd, (i64)ION_IOC_ALLOC, (i64)&al);
    out_str("ION_ALLOC mask="); out_hex32(heap_mask); out_str(" rc="); out_dec(rc);
    out_str(" handle="); out_dec(al.handle); out_str("\n");
    if (rc < 0) { sc3(SYS_close, ifd, 0, 0); return rc; }
    /* handle -> fd via ION_IOC_SHARE {u32 handle; u32 fd(out)@4} */
    struct { u32 handle; u32 fd; } sh;
    sh.handle = al.handle;
    sh.fd = 0;
    rc = sc3(SYS_ioctl, ifd, (i64)ION_IOC_SHARE, (i64)&sh);
    out_str("ION_SHARE rc="); out_dec(rc); out_str(" fd="); out_dec(sh.fd); out_str("\n");
    sc3(SYS_close, ifd, 0, 0);
    if (rc < 0) return rc;
    if ((i64)(i32)sh.fd < 0) return (i64)(i32)sh.fd;
    return (i64)sh.fd;
}

int c_main(int argc, char **argv) {
    int argi = 1;
    const u8 *ta_uuid = ta1_uuid_wire;
    if (argc > 1 && argv[1][0] == 't' && argv[1][1] == 'a' && argv[1][2] == '2' && argv[1][3] == 0) {
        ta_uuid = ta2_uuid_wire;
        argi = 2;
        out_str("TA2 (fw verify) selected\n");
    }

    /* 1. open /dev/tee0 */
    i64 fd = sc3(SYS_openat, (i64)AT_FDCWD, (i64)"/dev/tee0", O_RDWR);
    tee_fd_global = fd;
    if (fd < 0) {
        out_str("open /dev/tee0 failed: "); out_dec(fd); out_str("\n");
        return 2;
    }
    out_str("tee0 fd="); out_dec(fd); out_str("\n");

    /* 2. version */
    u32 ver[3] = {0, 0, 0};
    i64 rc = sc3(SYS_ioctl, fd, (i64)TEE_IOC_VERSION, (i64)ver);
    out_str("VERSION rc="); out_dec(rc);
    out_str(" impl_id="); out_hex32(ver[0]);
    out_str(" impl_caps="); out_hex32(ver[1]);
    out_str(" gen_caps="); out_hex32(ver[2]);
    out_str("\n");
    if (rc < 0) { sc3(SYS_close, fd, 0, 0); return 3; }

    /* 3. shared memory (best effort — value-only commands don't need it)
     * Vendor kernel quirk: TEE_IOC_SHM_ALLOC returns a mappable FD as its
     * return value; the shm id is written into the arg struct. */
    s32 shm_id = -1;
    u8 *shm = shm_buf;
    {
        struct { u64 size; u32 flags; s32 id; } al;
        al.size = SHM_SIZE;
        al.flags = 0;
        al.id = 0;
        rc = sc3(SYS_ioctl, fd, (i64)TEE_IOC_SHM_ALLOC, (i64)&al);
        out_str("SHM_ALLOC rc(fd)="); out_dec(rc); out_str(" id="); out_dec(al.id); out_str("\n");
        if (rc >= 0) {
            i64 m = sc6(SYS_mmap, 0, SHM_SIZE, 3 /*PROT_RW*/, 1 /*MAP_SHARED*/, rc, 0);
            out_str("mmap(shm_fd,0) rc="); out_dec(m); out_str("\n");
            if (m > 0) { shm = (u8 *)m; shm_id = al.id; }
        }
    }
    if (shm_id < 0) out_str("warning: no shm — memref params will fail\n");

    if (argc <= argi) {
        sc3(SYS_close, fd, 0, 0);
        return 0;
    }

    u32 cmd = parse_hex(argv[argi]);
    argi++;

    /* 4. open session (LOGIN_PUBLIC) — replicate device libteec exactly:
     * num_params = 4 with all-NONE params, buf_len = 56 + 4*32 = 184 */
    for (u32 i = 0; i < 16; i++) {
        open_arg.uuid[i] = ta_uuid[i];
        open_arg.clnt_uuid[i] = 0;
    }
    open_arg.clnt_login = 0;
    open_arg.cancel_id = 0;
    open_arg.session = 0;
    open_arg.ret = 0;
    open_arg.ret_origin = 0;
    open_arg.num_params = 4;
    for (u32 i = 0; i < 4; i++) {
        open_arg.params[i].attr = ATTR_NONE;
        open_arg.params[i].a = 0;
        open_arg.params[i].b = 0;
        open_arg.params[i].c = 0;
    }
    io_buf.buf_ptr = (u64)&open_arg;
    io_buf.buf_len = 56 + 32 * 4;
    rc = sc3(SYS_ioctl, fd, (i64)TEE_IOC_OPEN_SESSION, (i64)&io_buf);
    out_str("OPEN_SESSION rc="); out_dec(rc);
    out_str(" session="); out_dec(open_arg.session);
    out_str(" ret="); out_hex32(open_arg.ret);
    out_str(" origin="); out_hex32(open_arg.ret_origin);
    out_str("\n");
    if (rc < 0 || open_arg.ret != 0) {
        sc3(SYS_close, fd, 0, 0);
        return 7;
    }
    u32 session = open_arg.session;

    /* 5. parse param specs */
    struct tee_param params[4];
    u32 nparams = 0;
    struct { u32 off; u32 len; } dumps[8];
    u32 ndumps = 0;
    struct { u32 off; u32 len; } iondumps[8];
    u32 niondumps = 0;

    for (u32 i = 0; i < SHM_SIZE; i++) shm[i] = 0;

    for (int ai = argi; ai < argc; ai++) {
        const char *sp = argv[ai];
        if (sp[0] == 'v' && sp[2] == ':' && nparams < 4) {
            u32 type = (u32)(sp[1] - '0');
            const char *p = sp + 3;
            u32 a = parse_hex(p);
            while (*p && *p != ':') p++;
            u32 b = (*p == ':') ? parse_hex(p + 1) : 0;
            params[nparams].attr = (type == 1) ? ATTR_VALUE_INPUT : ATTR_VALUE_INOUT;
            params[nparams].a = a;
            params[nparams].b = b;
            params[nparams].c = 0;
            nparams++;
        } else if (sp[0] == 'v' && sp[1] == '2' && sp[2] == 0 && nparams < 4) {
            params[nparams].attr = ATTR_VALUE_OUTPUT;
            params[nparams].a = 0;
            params[nparams].b = 0;
            params[nparams].c = 0;
            nparams++;
        } else if ((sp[0] == 'm' || sp[0] == 'M' || sp[0] == 'b') && sp[2] == ':' && nparams < 4) {
            u32 type = (u32)(sp[1] - '0');
            const char *p = sp + 3;
            u32 off = parse_hex(p);
            while (*p && *p != ':') p++;
            u32 len = (*p == ':') ? parse_hex(p + 1) : 0;
            u64 attr;
            if (sp[0] == 'b') {
                attr = (type == 5) ? 8 : (type == 6) ? 9 : 10; /* UBUF */
                params[nparams].a = (u64)(shm + off);
                params[nparams].c = 0;
            } else {
                attr = (type == 5) ? ATTR_MEMREF_INPUT :
                       (type == 6) ? ATTR_MEMREF_OUTPUT : ATTR_MEMREF_INOUT;
                params[nparams].a = off;
                params[nparams].c = (sp[0] == 'M') ? (u64)(u32)ion_shm_id : (u64)(u32)shm_id;
            }
            params[nparams].attr = attr;
            params[nparams].b = len;
            nparams++;
        } else if (sp[0] == 'I' && sp[1] == ':') {
            /* I:PATH:MASK:FLAGS — ION buffer with file content, fd-registered */
            const char *p = sp + 2;
            const char *path = p;
            while (*p && *p != ':') p++;
            char pathbuf[256];
            u32 pl = 0;
            while (path < p && pl < 255) pathbuf[pl++] = *path++;
            pathbuf[pl] = 0;
            u32 mask = 1, rflags = 1;
            if (*p == ':') {
                p++;
                mask = parse_hex(p);
                while (*p && *p != ':') p++;
                if (*p == ':') {
                    p++;
                    rflags = parse_hex(p);
                }
            }
            (void)rflags;   /* FLAGS parsed but currently IGNORED (see header
                             * note); REGISTER_FD below always passes flags=0 */
            /* size via lseek — do not trash the shm preload buffer */
            i64 ffd = sc3(SYS_openat, (i64)AT_FDCWD, (i64)pathbuf, O_RDONLY);
            if (ffd < 0) { out_str("I: open failed "); out_dec(ffd); out_str("\n"); continue; }
            i64 fsize = sc6(SYS_lseek, ffd, 0, SEEK_END, 0, 0, 0);
            sc6(SYS_lseek, ffd, 0, SEEK_SET, 0, 0, 0);
            sc3(SYS_close, ffd, 0, 0);
            if (fsize <= 0) { out_str("I: bad size "); out_dec(fsize); out_str("\n"); continue; }
            out_str("I: file "); out_str(pathbuf); out_str(" size="); out_dec(fsize); out_str("\n");
            ion_len = (u64)fsize;
            /* Path A: vendor ION heap (what the device's own client uses) */
            ion_fd = ion_alloc_fd((u64)fsize, mask, 0);
            if (ion_fd >= 0) {
                i64 m = sc6(SYS_mmap, 0, (i64)ion_len, 3, 1, ion_fd, 0);
                out_str("I: ion mmap rc="); out_dec(m); out_str("\n");
                if (m >= 0) {
                    ion_buf = (u8 *)m;
                    ion_mmap_fd = ion_fd;
                } else {
                    out_str("I: ion mmap failed (secure heap?) — falling back to TEE shm\n");
                    sc3(SYS_close, ion_fd, 0, 0);
                    ion_fd = -1;
                }
            }
            /* Path B: plain TEE shared memory (TA sees only a shm id).
             * UNTESTED (scoped negative): not live-verified — no on-device
             * run has exercised this fallback (N3 e3t_zv300, fw 01.00.0900,
             * 2026-12-19 sessions used the ION-fd Path A only). Treat any
             * output produced via this path as unconfirmed. */
            if (ion_fd < 0) {
                u8 *tb = 0; i64 tfd = -1;
                s32 tid = tee_shm_alloc_map(ion_len, &tb, &tfd);
                out_str("I: TEE-shm fallback alloc id="); out_dec(tid); out_str("\n");
                if (tid >= 0) {
                    ion_buf = tb;
                    ion_mmap_fd = tfd;
                    ion_shm_id = tid;
                } else {
                    out_str("I: TEE-shm fallback failed\n");
                    continue;
                }
            }
            i64 rd = read_file_into(pathbuf, ion_buf, ion_len);
            out_str("I: read "); out_dec(rd); out_str(" bytes\n");
            out_str("I: pre-invoke head: ");
            for (u32 i = 0; i < 32 && i < ion_len; i++) out_hex_byte(ion_buf[i]);
            out_str("\n");
            /* register with the TEE only for the ion-fd path (TEE shm already
             * has an id). Kernel arg per on-device libteec.so
             * TEEC_RegisterSharedMemoryFileDescriptor: 24-byte struct with
             * ONLY fd@0 set (u64); kernel fills size@8 (from the dma-buf)
             * and id@20. Passing flags/size at 8/16 => EINVAL (live). */
            if (ion_fd >= 0) {
                struct { i64 fd; u64 size; u32 flags; s32 id; } reg;
                reg.fd = ion_fd;
                reg.size = 0;
                reg.flags = 0;
                reg.id = 0;
                rc = sc3(SYS_ioctl, fd, (i64)TEE_IOC_SHM_REGISTER_FD, (i64)&reg);
                out_str("I: REGISTER_FD rc="); out_dec(rc);
                out_str(" size="); out_dec((i64)reg.size);
                out_str(" id="); out_dec(reg.id);
                out_str("\n");
                /* vendor kernel returns a positive value on success
                 * (libteec only treats bit31 as error) */
                if (rc >= 0) ion_shm_id = reg.id;
            }
        } else if (sp[0] == 'h' && sp[1] == ':') {
            const char *p = sp + 2;
            u32 off = parse_hex(p);
            while (*p && *p != ':') p++;
            if (*p == ':') p++;
            u32 n = 0;
            while (p[0] && p[1] && off + n < SHM_SIZE) {
                int a = hex_nib(p[0]), b = hex_nib(p[1]);
                if (a < 0 || b < 0) break;
                shm[off + n] = (u8)((a << 4) | b);
                n++;
                p += 2;
            }
            out_str("preload hex off="); out_dec(off); out_str(" n="); out_dec(n); out_str("\n");
        } else if (sp[0] == 's' && sp[1] == ':') {
            const char *p = sp + 2;
            u32 off = parse_hex(p);
            while (*p && *p != ':') p++;
            if (*p == ':') p++;
            u32 n = 0;
            while (*p && off + n < SHM_SIZE) {
                shm[off + n] = (u8)*p;
                n++;
                p++;
            }
            out_str("preload str off="); out_dec(off); out_str(" n="); out_dec(n); out_str("\n");
        } else if (sp[0] == 'd' && sp[1] == ':') {
            const char *p = sp + 2;
            u32 off = parse_hex(p);
            while (*p && *p != ':') p++;
            u32 len = (*p == ':') ? parse_hex(p + 1) : 0;
            if (ndumps < 8) { dumps[ndumps].off = off; dumps[ndumps].len = len; ndumps++; }
        } else if (sp[0] == 'D' && sp[1] == ':') {
            const char *p = sp + 2;
            u32 off = parse_hex(p);
            while (*p && *p != ':') p++;
            u32 len = (*p == ':') ? parse_hex(p + 1) : 0;
            if (niondumps < 8) { iondumps[niondumps].off = off; iondumps[niondumps].len = len; niondumps++; }
        }
    }
    out_str("nparams="); out_dec(nparams); out_str(" cmd="); out_hex32(cmd); out_str("\n");

    /* 6. invoke — num_params always 4, unused slots ATTR_NONE, buf_len=152 */
    invoke_arg_buf.func = cmd;
    invoke_arg_buf.session = session;
    invoke_arg_buf.cancel_id = 0;
    invoke_arg_buf.ret = 0;
    invoke_arg_buf.ret_origin = 0;
    invoke_arg_buf.num_params = 4;
    for (u32 i = 0; i < 4; i++) {
        if (i < nparams) {
            invoke_arg_buf.params[i] = params[i];
        } else {
            invoke_arg_buf.params[i].attr = ATTR_NONE;
            invoke_arg_buf.params[i].a = 0;
            invoke_arg_buf.params[i].b = 0;
            invoke_arg_buf.params[i].c = 0;
        }
    }
    io_buf.buf_ptr = (u64)&invoke_arg_buf;
    io_buf.buf_len = 24 + 32 * 4;
    rc = sc3(SYS_ioctl, fd, (i64)TEE_IOC_INVOKE, (i64)&io_buf);
    out_str("INVOKE rc="); out_dec(rc);
    out_str(" ret="); out_hex32(invoke_arg_buf.ret);
    out_str(" origin="); out_hex32(invoke_arg_buf.ret_origin);
    out_str("\n");

    /* 7. report value outputs */
    for (u32 i = 0; i < nparams; i++) {
        u64 at = invoke_arg_buf.params[i].attr;
        if (at == ATTR_VALUE_OUTPUT || at == ATTR_VALUE_INOUT) {
            out_str("param"); out_dec(i); out_str(" value.a=");
            out_hex32((u32)invoke_arg_buf.params[i].a);
            out_str(" value.b=");
            out_hex32((u32)invoke_arg_buf.params[i].b);
            out_str("\n");
        }
    }
    for (u32 i = 0; i < ndumps; i++) dump_region(shm, SHM_SIZE, dumps[i].off, dumps[i].len, "shm");
    if (ion_buf) {
        for (u32 i = 0; i < niondumps; i++) dump_region(ion_buf, ion_len, iondumps[i].off, iondumps[i].len, "ion");
    }

    /* 8. close session */
    u32 cs = session;
    rc = sc3(SYS_ioctl, fd, (i64)TEE_IOC_CLOSE_SESSION, (i64)&cs);
    out_str("CLOSE_SESSION rc="); out_dec(rc); out_str("\n");

    sc3(SYS_close, fd, 0, 0);
    return 0;
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr x0, [sp]\n"        /* argc */
        "add x1, sp, #8\n"      /* argv */
        "bl c_main\n"
        "mov x8, #" STR(SYS_exit_group) "\n"
        "svc #0\n"
    );
}
