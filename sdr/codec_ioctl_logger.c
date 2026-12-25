/*
 * codec_ioctl_logger.c — LD_PRELOAD ioctl logger for the N3 H.264 test/bench.
 *
 * Original code (MIT).  Device-independent: build as a host or Android shared
 * library.  It never writes device nodes or eMMC; only logs ioctl calls to the
 * path in ODJI_IOCTL_LOG (default /tmp/odji_ioctl.log, tmpfs on N3).
 *
 * Build (host test):
 *   gcc -O2 -Wall -Wextra -shared -fPIC -I sdr sdr/codec_ioctl_logger.c -ldl \
 *       -o /tmp/libodji_ioctl_logger.so
 * Build (N3 Android arm64, e.g. NDK r27c):
 *   $NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/clang \
 *     --target=aarch64-linux-android28 --sysroot=$NDK/.../sysroot \
 *     -O2 -Wall -Wextra -shared -fPIC -I sdr sdr/codec_ioctl_logger.c -ldl \
 *     -o /tmp/libodji_ioctl_logger.so
 *
 * Run:
 *   LD_PRELOAD=/tmp/libodji_ioctl_logger.so ODJI_IOCTL_LOG=/tmp/odji_ioctl.log \
 *     /system/bin/e3t_h264_testenc ...
 *
 * Log format (one line per ioctl, ASCII key=value):
 *   odji_ioctl v=1 ts_ns=... pid=... tid=... fd=... path=/dev/... \
 *     req=0x... arg=0x... ret=... pre=<hex|-> post=<hex|-> \
 *     inner_pre=<hex|-> inner_post=<hex|->
 * pre/post are snapshots before/after the real ioctl for known ABI sizes;
 * inner_* is the 24-byte ION GET_PA buffer behind ION_IOC_CUSTOM.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "codec_abi.h"

#if defined(__ANDROID__)
#define ODJI_IOCTL_DECL int ioctl(int fd, int request, ...)
#else
#define ODJI_IOCTL_DECL int ioctl(int fd, unsigned long request, ...)
#endif

#if defined(__ANDROID__)
typedef int (*odji_ioctl_fn)(int, int, ...);
#else
typedef int (*odji_ioctl_fn)(int, unsigned long, ...);
#endif
static odji_ioctl_fn g_real_ioctl;
static __thread int g_in_hook;

static int raw_ioctl(int fd, uint32_t req, void *arg)
{
#ifdef SYS_ioctl
    return (int)syscall(SYS_ioctl, fd, (unsigned long)req, arg);
#elif defined(__NR_ioctl)
    return (int)syscall(__NR_ioctl, fd, (unsigned long)req, arg);
#else
    (void)fd; (void)req; (void)arg;
    errno = ENOSYS;
    return -1;
#endif
}

static int call_real_ioctl(int fd, uint32_t req, void *arg)
{
    if (!g_real_ioctl)
        *(void **)&g_real_ioctl = dlsym(RTLD_NEXT, "ioctl");
    if (!g_real_ioctl)
        return raw_ioctl(fd, req, arg);
#if defined(__ANDROID__)
    return g_real_ioctl(fd, (int)req, arg);
#else
    return g_real_ioctl(fd, (unsigned long)req, arg);
#endif
}

static size_t hex_write(char *dst, size_t cap, const unsigned char *buf, size_t n)
{
    static const char digits[] = "0123456789abcdef";
    if (cap < 3) return 0;
    if (n == 0) {
        dst[0] = '-';
        dst[1] = '\0';
        return 1;
    }
    size_t o = 0;
    for (size_t i = 0; i < n && o + 2 < cap; i++) {
        dst[o++] = digits[buf[i] >> 4];
        dst[o++] = digits[buf[i] & 15];
    }
    dst[o] = '\0';
    return o;
}

static int log_enabled(void)
{
    static int checked;
    static int enabled;
    if (!checked) {
        const char *p = getenv("ODJI_IOCTL_LOG");
        enabled = !(p && p[0] == '\0');
        if (getenv("ODJI_IOCTL_DISABLE") && getenv("ODJI_IOCTL_DISABLE")[0] != '\0' &&
            getenv("ODJI_IOCTL_DISABLE")[0] != '0')
            enabled = 0;
        checked = 1;
    }
    return enabled;
}

ODJI_IOCTL_DECL
{
    va_list ap;
    va_start(ap, request);
    void *arg = va_arg(ap, void *);
    va_end(ap);

    uint32_t req = (uint32_t)request;

    if (g_in_hook)
        return call_real_ioctl(fd, req, arg);

    g_in_hook = 1;

    uint32_t snap = odji_ioctl_snapshot_size(req);
    unsigned char pre[ODJI_IOCTL_SNAPSHOT_MAX];
    unsigned char post[ODJI_IOCTL_SNAPSHOT_MAX];
    unsigned char inner_pre[24], inner_post[24];
    size_t got = 0;

    if (arg && snap > 0 && snap <= sizeof(pre)) {
        memcpy(pre, arg, snap);
        got = snap;
    }

    /* Snapshot the ION GET_PA inner buffer before the syscall, like `pre`. */
    uint32_t inner_got = 0;
    void *inner_ptr = NULL;
    if (req == ODJI_ION_IOCTL_CUSTOM && arg && got >= sizeof(odji_ion_custom_data_t)) {
        odji_ion_custom_data_t outer;
        memcpy(&outer, pre, sizeof(outer));
        if (outer.cmd == ODJI_ION_CUSTOM_GET_PA && outer.arg != 0) {
            inner_ptr = (void *)(uintptr_t)outer.arg;
            memcpy(inner_pre, inner_ptr, sizeof(inner_pre));
            inner_got = (uint32_t)sizeof(inner_pre);
        }
    }

    int ret = call_real_ioctl(fd, req, arg);
    int saved_errno = errno;

    if (arg && got > 0)
        memcpy(post, arg, got);
    if (inner_got > 0)
        memcpy(inner_post, inner_ptr, sizeof(inner_post));

    if (log_enabled()) {
        char path[128] = "-";
        char fdp[48];
        snprintf(fdp, sizeof(fdp), "/proc/self/fd/%d", fd);
        ssize_t pl = readlink(fdp, path, sizeof(path) - 1);
        if (pl > 0) path[pl] = '\0';

        char pre_hex[ODJI_IOCTL_SNAPSHOT_MAX * 2 + 4];
        char post_hex[ODJI_IOCTL_SNAPSHOT_MAX * 2 + 4];
        char inner_pre_hex[64], inner_post_hex[64];
        hex_write(pre_hex, sizeof(pre_hex), pre, got);
        hex_write(post_hex, sizeof(post_hex), post, got);
        hex_write(inner_pre_hex, sizeof(inner_pre_hex), inner_pre, inner_got);
        hex_write(inner_post_hex, sizeof(inner_post_hex), inner_post, inner_got);

        const char *logpath = getenv("ODJI_IOCTL_LOG");
        if (!logpath || !logpath[0]) logpath = "/tmp/odji_ioctl.log";

        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        unsigned long long ts_ns = (unsigned long long)ts.tv_sec * 1000000000ULL +
                                   (unsigned long long)ts.tv_nsec;
        long tid = 0;
#ifdef SYS_gettid
        tid = syscall(SYS_gettid);
#elif defined(__NR_gettid)
        tid = syscall(__NR_gettid);
#endif
        char line[4096];
        int n = snprintf(line, sizeof(line),
                         "odji_ioctl v=1 ts_ns=%llu pid=%ld tid=%ld fd=%d path=%s "
                         "req=0x%08x arg=0x%llx ret=%d pre=%s post=%s inner_pre=%s inner_post=%s\n",
                         ts_ns, (long)getpid(), tid, fd, path, req,
                         (unsigned long long)(uintptr_t)arg, ret,
                         pre_hex, post_hex, inner_pre_hex, inner_post_hex);
        if (n > 0) {
            if ((size_t)n >= sizeof(line)) n = (int)sizeof(line) - 1;
            int lfd = open(logpath, O_WRONLY | O_CREAT | O_APPEND, 0600);
            if (lfd >= 0) {
                ssize_t ignored = write(lfd, line, (size_t)n);
                (void)ignored;
                close(lfd);
            }
        }
    }

    errno = saved_errno;
    g_in_hook = 0;
    return ret;
}
