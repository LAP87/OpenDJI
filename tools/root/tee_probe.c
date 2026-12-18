/*
 * tee_probe.c — Freestanding AArch64 raw Linux TEE subsystem client for the
 * DJI e3t (ZV300/N3) secure TA "amt" (UUID e91c9402-64a0-470f-88e7-bf5d3c606b6a,
 * in-memory TEEC_UUID bytes 02 94 1c e9 a0 64 0f 47 88 e7 bf 5d 3c 60 6b 6a @
 * libamt_util.so .rodata 0x2580; wire format = field-wise byte-swapped as
 * done by the device's libteec.so TEEC_OpenSession).
 *
 * Talks to /dev/tee0 with the exact ioctl request values used by the device's
 * own /system/lib64/libteec.so (verified by disassembly):
 *   TEE_IOC_VERSION      0x800ca400  (12-byte arg)
 *   TEE_IOC_SHM_ALLOC    0xc010a401  (16-byte arg)
 *   TEE_IOC_OPEN_SESSION 0x8010a402  (buf_data -> open_session_arg)
 *   TEE_IOC_INVOKE       0x8010a403  (buf_data -> invoke_arg)
 *   TEE_IOC_CLOSE_SESSION 0x8004a405 (4-byte arg)
 *   TEE_IOC_SHM_REGISTER 0xc018a409  (24-byte arg)
 *
 * All sessions use clnt_login = 0 (TEE_IOCTL_LOGIN_PUBLIC), matching every
 * libamt_util.so wrapper (rpmb_key_inject, dji_keyrepo_read_key,
 * amt_get_derive_log_key, dji_upgrade_get/set_unrd, sec_debug_state, ...).
 *
 * Build (same toolchain pattern as sdr/pigeon_dmi_cmd.c):
 *   clang --target=aarch64-linux-gnueabihf -O2 -Wall \
 *     -fno-stack-protector -nostdlib -nostdinc -fno-builtin \
 *     -static -fuse-ld=lld -Wl,--build-id=none \
 *     -o tee_probe tee_probe.c
 *
 * Usage:
 *   tee_probe                         print TEE version + shm info only
 *   tee_probe <cmd_hex> [spec ...]
 *
/* param specs (up to 4 params, applied in order):
 *   v1:AA:BB     TEEC_VALUE_INPUT   a=0xAA b=0xBB
 *   v2           TEEC_VALUE_OUTPUT
 *   v3:AA:BB     TEEC_VALUE_INOUT    a=0xAA b=0xBB
 *   m5:OFF:LEN   MEMREF input        shm offset OFF, length LEN
 *   m6:OFF:LEN   MEMREF output
 *   m7:OFF:LEN   MEMREF inout
 *   b5:OFF:LEN   UBUF input          user addr = shm_buf+OFF, length LEN
 *   b6:OFF:LEN   UBUF output
 *   b7:OFF:LEN   UBUF inout
 *   h:OFF:HEX    preload shm at OFF with hex bytes (before invoke)
 *   s:OFF:TEXT   preload shm at OFF with raw text bytes
 *   d:OFF:LEN    hexdump shm region after invoke
 *
 * Example (read product state, TA cmd 3, one value output):
 *   tee_probe 3 v2
 * Example (read anti-rollback item "firmware.enforce", TA cmd 35):
 *   tee_probe 23 s:0:firmware.enforce m5:0:16 v2 d:0:64
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef int i32;
typedef int s32;
typedef long long i64;

#define SYS_ioctl       29
#define SYS_openat      56
#define SYS_close       57
#define SYS_write       64
#define SYS_mmap        222
#define SYS_exit_group  94
#define AT_FDCWD        (-100)
#define O_RDWR          2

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

#define TEE_GEN_CAP_REG_MEM   (1u << 2)

#define ATTR_NONE        0
#define ATTR_VALUE_INPUT 1
#define ATTR_VALUE_OUTPUT 2
#define ATTR_VALUE_INOUT 3
#define ATTR_MEMREF_INPUT  5
#define ATTR_MEMREF_OUTPUT 6
#define ATTR_MEMREF_INOUT  7
#define ATTR_UBUF_INPUT    8
#define ATTR_UBUF_OUTPUT   9
#define ATTR_UBUF_INOUT    10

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

/* TA UUID, wire format (field-wise byte-swapped in-memory TEEC_UUID) */
static const u8 ta_uuid_wire[16] = {
    0xe9, 0x1c, 0x94, 0x02, 0x64, 0xa0, 0x47, 0x0f,
    0x88, 0xe7, 0xbf, 0x5d, 0x3c, 0x60, 0x6b, 0x6a
};

#define SHM_SIZE 16384
static u8 shm_buf[SHM_SIZE] __attribute__((aligned(4096)));
static struct open_session_arg open_arg;
static struct invoke_arg invoke_arg_buf;
static struct buf_data io_buf;

static void dump_region(u8 *buf, u32 off, u32 len) {
    if (off + len > SHM_SIZE) len = SHM_SIZE - off;
    out_str("shm["); out_dec(off); out_str(".."); out_dec(off + len); out_str("): ");
    for (u32 i = 0; i < len; i++) out_hex_byte(buf[off + i]);
    out_str("\n");
}

int c_main(int argc, char **argv) {
    /* 1. open /dev/tee0 */
    i64 fd = sc3(SYS_openat, (i64)AT_FDCWD, (i64)"/dev/tee0", O_RDWR);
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
     * Vendor kernel quirk (verified against device libteec.so disassembly):
     * TEE_IOC_SHM_ALLOC returns a mappable FILE DESCRIPTOR as its return
     * value (not 0); the shm id is written into the arg struct. mmap that
     * fd at offset 0 to get the shared buffer. */
    s32 shm_id = -1;
    u8 *shm = shm_buf;           /* default: static fallback buffer */
    i64 shm_fd = -1;
    {
        struct { u64 addr; u64 length; u32 flags; s32 id; } reg;
        reg.addr = (u64)shm_buf;
        reg.length = SHM_SIZE;
        reg.flags = 0;
        reg.id = 0;
        rc = sc3(SYS_ioctl, fd, (i64)TEE_IOC_SHM_REGISTER, (i64)&reg);
        out_str("SHM_REGISTER rc="); out_dec(rc); out_str(" id="); out_dec(reg.id); out_str("\n");
        if (rc == 0) {
            shm_id = reg.id;
        } else {
            struct { u64 size; u32 flags; s32 id; } al;
            al.size = SHM_SIZE;
            al.flags = 0;
            al.id = 0;
            rc = sc3(SYS_ioctl, fd, (i64)TEE_IOC_SHM_ALLOC, (i64)&al);
            out_str("SHM_ALLOC rc(fd)="); out_dec(rc); out_str(" id="); out_dec(al.id); out_str("\n");
            if (rc >= 0) {
                shm_fd = rc;
                shm_id = al.id;
                i64 m = sc6(SYS_mmap, 0, SHM_SIZE, 3 /*PROT_RW*/, 1 /*MAP_SHARED*/, shm_fd, 0);
                out_str("mmap(shm_fd,0) rc="); out_dec(m); out_str("\n");
                if (m > 0) shm = (u8 *)m;
                else { shm_id = -1; out_str("warning: shm mmap failed\n"); }
            }
        }
    }
    if (shm_id < 0) out_str("warning: no shm — memref params will fail\n");

    if (argc < 2) {
        sc3(SYS_close, fd, 0, 0);
        return 0;
    }

    u32 cmd = parse_hex(argv[1]);

    /* 4. open session (LOGIN_PUBLIC) — replicate device libteec exactly:
     * num_params = 4 with all-NONE params, buf_len = 56 + 4*32 = 184 */
    for (u32 i = 0; i < 16; i++) {
        open_arg.uuid[i] = ta_uuid_wire[i];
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
    /* preload/dump requests */
    struct { u32 off; u32 len; } dumps[8];
    u32 ndumps = 0;

    for (u32 i = 0; i < SHM_SIZE; i++) shm[i] = 0;

    for (int ai = 2; ai < argc && nparams < 4; ai++) {
        const char *sp = argv[ai];
        if (sp[0] == 'v' && sp[2] == ':') {
            /* v1:AA:BB / v3:AA:BB */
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
        } else if (sp[0] == 'v' && sp[1] == '2' && sp[2] == 0) {
            params[nparams].attr = ATTR_VALUE_OUTPUT;
            params[nparams].a = 0;
            params[nparams].b = 0;
            params[nparams].c = 0;
            nparams++;
        } else if ((sp[0] == 'm' || sp[0] == 'b') && sp[2] == ':') {
            u32 type = (u32)(sp[1] - '0');
            const char *p = sp + 3;
            u32 off = parse_hex(p);
            while (*p && *p != ':') p++;
            u32 len = (*p == ':') ? parse_hex(p + 1) : 0;
            u64 attr;
            if (sp[0] == 'm') {
                attr = (type == 5) ? ATTR_MEMREF_INPUT :
                       (type == 6) ? ATTR_MEMREF_OUTPUT : ATTR_MEMREF_INOUT;
                params[nparams].a = off;
                params[nparams].c = (u64)(u32)shm_id;
            } else {
                /* UBUF: kernel pins the user range itself — no shm needed */
                attr = (type == 5) ? ATTR_UBUF_INPUT :
                       (type == 6) ? ATTR_UBUF_OUTPUT : ATTR_UBUF_INOUT;
                params[nparams].a = (u64)(shm + off);
                params[nparams].c = 0;
            }
            params[nparams].attr = attr;
            params[nparams].b = len;
            nparams++;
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
            if (ndumps < 8) {
                dumps[ndumps].off = off;
                dumps[ndumps].len = len;
                ndumps++;
            }
        }
    }
    out_str("nparams="); out_dec(nparams); out_str(" cmd="); out_hex32(cmd); out_str("\n");

    /* 6. invoke — replicate device libteec: num_params always 4, unused slots
     * ATTR_NONE, buf_len = 24 + 4*32 = 152 */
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
    for (u32 i = 0; i < ndumps; i++) dump_region(shm, dumps[i].off, dumps[i].len);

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
