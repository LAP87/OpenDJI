/*
 * pigeon_sdr_daemon.c — High-speed USB 3.0 bulk Pigeon (ZV900 / Goggles 2)
 * 5.8 GHz Analog FPV SDR receiver + NTSC/PAL FM-CVBS demodulator + 640x360 ARGB
 * SHM publisher.
 *
 * Claims Pigeon's free USB 3.0 SuperSpeed bulk interface 10 (ep_in 0x8b,
 * /dev/usb-ffs/bulk10 on Pigeon), reads raw 15.36 MSPS IQ8 streams at full
 * 30.72 MB/s with zero ADB framing overhead, demodulates live NTSC video via
 * fm_cvbs_demod.c, and publishes locked 640x360 ARGB frames into
 * /data/local/tmp/odji/sdr-canvas.shm for mod_sdr_view.so.
 *
 * Build (freestanding static ARM64):
 *   clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -mtune=cortex-a55 -O3 \
 *     -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static \
 *     -fuse-ld=lld -Wl,--build-id=none -Wl,-z,noseparate-code -Wl,-z,max-page-size=4096 \
 *     -Isdr -o sdr/pigeon_sdr_daemon sdr/pigeon_sdr_daemon.c sdr/fm_cvbs_demod.c
 *
 * Usage on Goggles 2:
 *   /data/local/tmp/pigeon_sdr_daemon /dev/bus/usb/002/0XX [freq_mhz] [halves]
 */

#include <stdint.h>
#include <stddef.h>
#include "fm_cvbs_demod.h"
#include "canvas_shm.h"

typedef uint8_t  u8;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t  i64;

/* Linux aarch64 syscalls */
#define SYS_ioctl         29
#define SYS_ftruncate     46
#define SYS_openat        56
#define SYS_close         57
#define SYS_write         64
#define SYS_exit_group    94
#define SYS_clock_gettime 113
#define SYS_munmap        215
#define SYS_mmap          222

#define AT_FDCWD (-100)
#define O_RDWR   2
#define O_CREAT  0100
#define PROT_RW  3
#define MAP_SHARED 1
#define CLOCK_MONOTONIC 1

/* usbfs ioctl numbers (aarch64) */
#define USBDEVFS_BULK             0xc0185502UL
#define USBDEVFS_CLAIMINTERFACE   0x8004550fUL
#define USBDEVFS_RELEASEINTERFACE 0x80045510UL

struct usbdevfs_bulktransfer {
    u32 ep;
    u32 len;
    u32 timeout;
    u32 _pad;
    void *data;
};

struct timespec { i64 tv_sec; i64 tv_nsec; };

#define PIGEON_BULK_IFACE 10U   /* f10 -> ffs.bulk10 */
#define PIGEON_BULK_EP_IN 0x8bU /* Bulk IN 1024 B SuperSpeed */
#define USB_CHUNK         7680U /* 3 * 7,680 = 23,040 B = 1.5 ms FM_S8 */

static inline i64 sc1(i64 n, i64 a0) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8) : "memory");
    return x0;
}

static inline i64 sc2(i64 n, i64 a0, i64 a1) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1) : "memory");
    return x0;
}

static inline i64 sc3(i64 n, i64 a0, i64 a1, i64 a2) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
    return x0;
}

static inline i64 sc4(i64 n, i64 a0, i64 a1, i64 a2, i64 a3) {
    register i64 x8 __asm__("x8") = n;
    register i64 x0 __asm__("x0") = a0;
    register i64 x1 __asm__("x1") = a1;
    register i64 x2 __asm__("x2") = a2;
    register i64 x3 __asm__("x3") = a3;
    __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3) : "memory");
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

void *memset(void *s, int c, size_t n) {
    u8 *p = (u8 *)s;
    while (n--) *p++ = (u8)c;
    return s;
}

void *memcpy(void *dst, const void *src, size_t n) {
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n--) *d++ = *s++;
    return dst;
}

static u64 xstrlen(const char *s) { u64 n = 0; while (s[n]) n++; return n; }
static void log_str(const char *s) { sc3(SYS_write, 2, (i64)s, (i64)xstrlen(s)); }

static void log_u32(u32 v) {
    char b[12], tmp[12];
    int i = 0, t = 0;
    if (v == 0) { b[i++] = '0'; }
    else {
        while (v > 0) { tmp[t++] = (char)('0' + (v % 10U)); v /= 10U; }
        while (t > 0) b[i++] = tmp[--t];
    }
    sc3(SYS_write, 2, (i64)b, i);
}

static u32 parse_u32(const char *s) {
    u32 v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10U + (u32)(*s++ - '0');
    return v;
}

static i64 usb_bulk_in(int fd, void *buf, u32 len, u32 timeout_ms) {
    struct usbdevfs_bulktransfer bt;
    bt.ep = PIGEON_BULK_EP_IN;
    bt.len = len;
    bt.timeout = timeout_ms;
    bt._pad = 0;
    bt.data = buf;
    return sc3(SYS_ioctl, fd, (i64)USBDEVFS_BULK, (i64)&bt);
}

static fm_cvbs_demod_t g_demod;
static u32 g_canvas_px[ODJI_CANVAS_PIXELS];
static u8  g_burst_buf[64U * 46080U];

int c_main(int argc, char **argv) {
    if (argc < 2) {
        log_str("usage: pigeon_sdr_daemon <usb_devnode> [freq_mhz] [halves]\n");
        return 1;
    }
    const char *usb_path = argv[1];
    u32 freq_mhz = (argc >= 3) ? parse_u32(argv[2]) : 5806U;
    u32 halves   = (argc >= 4) ? parse_u32(argv[3]) : 24U;
    if (halves < 8U || halves > 64U) halves = 24U;
    u32 burst_bytes = halves * 23040U; /* 1 byte/sample FM_S8 */

    /* 1. Open and mmap 640x360 ARGB SHM canvas for mod_sdr_view.so */
    int shm_fd = (int)sc4(SYS_openat, AT_FDCWD, (i64)"/data/local/tmp/odji/sdr-canvas.shm",
                          O_RDWR | O_CREAT, 0666);
    if (shm_fd < 0) { log_str("open sdr-canvas.shm failed\n"); return 2; }
    sc2(SYS_ftruncate, shm_fd, (i64)sizeof(odji_canvas_shm_t));
    i64 shm_map = sc6(SYS_mmap, 0, (i64)sizeof(odji_canvas_shm_t),
                      PROT_RW, MAP_SHARED, shm_fd, 0);
    if (shm_map < 0 && shm_map > -4096) { log_str("mmap sdr-canvas.shm failed\n"); return 3; }
    volatile odji_canvas_shm_t *shm = (volatile odji_canvas_shm_t *)shm_map;

    /* 2. Init NTSC FM-CVBS demodulator (15.36 MSPS, color enabled, fast_atan2f) */
    fm_cvbs_init(&g_demod, 15360000U, 1);
    fm_cvbs_set_std(&g_demod, CVBS_STD_NTSC);

    /* 3. Claim USB 3.0 SuperSpeed bulk interface 10 (ep_in 0x8b) */
    int ufd = (int)sc4(SYS_openat, AT_FDCWD, (i64)usb_path, O_RDWR, 0);
    if (ufd < 0) { log_str("open usb devnode failed\n"); return 4; }
    u32 iface = PIGEON_BULK_IFACE;
    if (sc3(SYS_ioctl, ufd, (i64)USBDEVFS_CLAIMINTERFACE, (i64)&iface) < 0) {
        log_str("claim interface 10 failed\n");
        sc1(SYS_close, ufd);
        return 5;
    }

    log_str("[pigeon_sdr] USB 3.0 bulk10 (ep 0x8b) live, streaming 15.36 MSPS IQ8 -> sdr-canvas.shm ...\n");

    u64 total_bytes = 0;
    u32 seq = 1U;
    u32 pub_frames = 0;
    u32 last_completed = 0;
    u32 last_pub_sec = 0;

    struct timespec t_last = {0, 0};
    sc2(SYS_clock_gettime, CLOCK_MONOTONIC, (i64)&t_last);

    for (;;) {
        /* 1. Drain one full contiguous burst at full USB 3.0 speed so Pigeon
         *    can immediately start capturing the next burst in parallel! */
        u32 got = 0;
        while (got < burst_bytes) {
            u32 want = burst_bytes - got;
            if (want > USB_CHUNK) want = USB_CHUNK;
            i64 n = usb_bulk_in(ufd, g_burst_buf + got, want, 2000U);
            if (n < 0) {
                if (n == -110) continue;
                log_str("[pigeon_sdr] bulk10 recv error, exiting\n");
                goto out;
            }
            if (n == 0) continue;
            got += (u32)n;
            total_bytes += (u64)n;
        }

        /* 2. Demodulate the contiguous FM_S8 burst (skips atan2 on E3T!) */
        fm_cvbs_reset_line(&g_demod);
        seq += 2U;
        u32 off = 0;
        while (off < burst_bytes) {
            u32 chunk = burst_bytes - off;
            if (chunk > 32768U) chunk = 32768U;
            fm_cvbs_push_phase_i8(&g_demod, (const int8_t *)(g_burst_buf + off), chunk, seq++);
            off += chunk;

            if (g_demod.frames_completed != last_completed) {
                last_completed = g_demod.frames_completed;
                if (g_demod.hsync_locked && g_demod.rows_last_field >= 180U) {
                    fm_cvbs_blit_640x360(&g_demod, g_canvas_px, ODJI_CANVAS_W);
                    odji_canvas_shm_publish(shm, 1U /* ANALOG */, freq_mhz,
                                            (odji_i32)g_demod.est_snr_db, 0U,
                                            g_demod.color_locked ? 100U : 80U,
                                            g_canvas_px);
                    pub_frames++;
                }
            }
        }

        struct timespec t_now = {0, 0};
        sc2(SYS_clock_gettime, CLOCK_MONOTONIC, (i64)&t_now);
        if (t_now.tv_sec > t_last.tv_sec) {
            u32 fps = pub_frames - last_pub_sec;
            last_pub_sec = pub_frames;
            t_last = t_now;
            log_str("[pigeon_sdr] fps="); log_u32(fps);
            log_str(" total="); log_u32(pub_frames);
            log_str(" color="); log_u32((u32)g_demod.color_locked);
            log_str(" rows="); log_u32(g_demod.rows_last_field);
            log_str(" MB="); log_u32((u32)(total_bytes >> 20));
            log_str("\n");
        }
    }
out:

    sc3(SYS_ioctl, ufd, (i64)USBDEVFS_RELEASEINTERFACE, (i64)&iface);
    sc1(SYS_close, ufd);
    sc2(SYS_munmap, shm_map, (i64)sizeof(odji_canvas_shm_t));
    sc1(SYS_close, shm_fd);
    return 0;
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "ldr x0, [sp]\n"
        "add x1, sp, #8\n"
        "bl  c_main\n"
        "mov x8, #94\n"
        "svc #0\n"
    );
}
