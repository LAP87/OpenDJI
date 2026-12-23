/*
 * g2_disp_ctl.c — Freestanding aarch64 helper for /dev/dji_display on G2 (ZV900).
 *
 * Mirrors the panel power ioctls used by libduml_hal (ioctl_disp_panel_set_power
 * and ioctl_disp_panel_get_power). The G2 uses two panel command IDs:
 *   cmd 11 (0x0b) = seeya_049wd0x
 *   cmd 12 (0x0c) = boe_vx049fhp
 * Instance 0 is VOP 0, the active display.
 *
 * Build:
 *   clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -O2 -Wall \
 *     -fno-stack-protector -nostdlib -nostdinc -fno-builtin \
 *     -static -fuse-ld=lld -Wl,--build-id=none \
 *     -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096 \
 *     -o g2_disp_ctl g2_disp_ctl.c
 *
 * Usage:
 *   g2_disp_ctl get <inst> <cmd>         print panel power (0/1)
 *   g2_disp_ctl set <inst> <cmd> <0|1>   set panel power (real panel power down)
 */
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long u64;
typedef long i64;

#define SYS_openat 56
#define SYS_close 57
#define SYS_write 64
#define SYS_ioctl 29
#define SYS_exit_group 94
#define AT_FDCWD (-100)
#define O_RDWR 2

#define IOCTL_DISP_PANEL_SET_POWER 0xc4204441UL
#define IOCTL_DISP_PANEL_GET_POWER 0xc4204444UL

struct disp_ioctl_arg {
    u8 raw[0x420];
};

static inline i64 sc3(i64 n, i64 a0, i64 a1, i64 a2)
{
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
    return x0;
}

static inline i64 sc4(i64 n, i64 a0, i64 a1, i64 a2, i64 a3)
{
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    register i64 x3 __asm__("x3") = a3;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory");
    return x0;
}

static void out(const char *s)
{
    const char *p = s;
    while (*p) p++;
    sc3(SYS_write, 1, (i64)s, p - s);
}

static void out_num(i64 v)
{
    char b[24];
    int i = 0;
    u64 u;
    if (v < 0) { u = (u64)(-v); } else u = (u64)v;
    if (u == 0) { out("0"); return; }
    while (u) { b[i++] = (char)('0' + (u % 10)); u /= 10; }
    while (i) sc3(SYS_write, 1, (i64)&b[--i], 1);
}

static void out_signed(i64 v)
{
    if (v < 0) out("-");
    out_num(v);
}

static u32 parse_num(const char *s)
{
    u32 v = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
        while (*s) {
            char c = *s++;
            u32 d;
            if (c >= '0' && c <= '9') d = (u32)(c - '0');
            else if (c >= 'a' && c <= 'f') d = (u32)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = (u32)(c - 'A' + 10);
            else break;
            v = (v << 4) | d;
        }
    } else {
        while (*s >= '0' && *s <= '9') v = v * 10 + (u32)(*s++ - '0');
    }
    return v;
}

static int eq(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}

int c_main(int argc, char **argv)
{
    if (argc < 4) {
        out("usage: g2_disp_ctl get|set <inst> <cmd> [val]\n");
        return 2;
    }
    int is_set = eq(argv[1], "set");
    int is_get = eq(argv[1], "get");
    if (!is_set && !is_get) {
        out("usage: g2_disp_ctl get|set <inst> <cmd> [val]\n");
        return 2;
    }
    if (is_set && argc < 5) {
        out("usage: g2_disp_ctl set <inst> <cmd> <val>\n");
        return 2;
    }
    u32 inst = parse_num(argv[2]);
    u32 cmd = parse_num(argv[3]);
    u32 val = is_set ? parse_num(argv[4]) : 0;

    i64 fd = sc4(SYS_openat, AT_FDCWD, (i64)"/dev/dji_display", O_RDWR, 0);
    if (fd < 0) {
        out_signed(fd);
        out("\n");
        return 1;
    }

    struct disp_ioctl_arg arg;
    for (unsigned i = 0; i < sizeof(arg.raw); i++) arg.raw[i] = 0;
    *(u32 *)(arg.raw + 0x00) = inst;
    *(u32 *)(arg.raw + 0x10) = cmd;
    *(u32 *)(arg.raw + 0x18) = val;

    i64 rc = sc3(SYS_ioctl, fd, is_set ? IOCTL_DISP_PANEL_SET_POWER : IOCTL_DISP_PANEL_GET_POWER,
                 (i64)&arg.raw[0]);
    sc3(SYS_close, fd, 0, 0);
    if (rc != 0) {
        out_signed(rc);
        out("\n");
        return 1;
    }
    out_num(is_get ? *(u32 *)(arg.raw + 0x18) : 0);
    out("\n");
    return 0;
}

__attribute__((naked)) void _start(void)
{
    __asm__ volatile(
        "ldr x0, [sp]\n"
        "add x1, sp, #8\n"
        "bl c_main\n"
        "mov x8, #94\n"
        "svc #0\n"
    );
}
