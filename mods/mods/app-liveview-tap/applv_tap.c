/*
 * app-liveview-tap — read-only tap of the stock app-liveview H.264 channel.
 *
 * OpenDJI mod (MIT, original clean-room code). Opens
 * OMX.dji.video_reader.avc.mdc on zv900_app_liveview_chn, prepends the
 * vc8000e SPS/PPS (N3 40 bytes or G3 39 bytes, selected from ro.product.name
 * and optionally overridden by a file or in-band parameter sets), and serves
 * Annex-B H.264 on TCP 5571 over RNDIS. Armed by
 * /data/local/tmp/odji/app-liveview-tap-on; removing it stops the tap.
 *
 * The channel/OMX sequence is documented by the E420Z N3 reference tree
 * (MIT): docs/GSTREAM.md, docs/VIDEO-OUT.md, mods/h264/videoout.c. No AGPL
 * code is used or copied.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

#include "../../api.h"
#include "applv_core.h"
#include "applv_omx.h"

#define APPLV_ARM_PATH    "/data/local/tmp/odji/app-liveview-tap-on"
#define APPLV_STAT_PATH   "/data/local/tmp/odji/app-liveview-tap.stat"
#define APPLV_LOG_PATH    "/data/local/tmp/odji/app-liveview-tap.log"
#define APPLV_HEADER_PATH "/data/local/tmp/odji/app-liveview-tap.header"
#define APPLV_LOCK_PATH   "/data/local/tmp/odji/app-liveview-tap.lock"

static volatile int g_run;
static pthread_t g_worker;
static int g_lock_fd = -1;

static volatile int g_running;
static int g_sender_started;
static volatile int g_sender_run;
static pthread_t g_sender_tid;
static int g_listen_fd = -1;
static int g_client_fd = -1;

static applv_omx_t *g_omx;
static applv_omx_api_t g_api;
static int g_api_loaded;

static unsigned char g_ring_storage[APPLV_RING_SIZE];
static applv_ring_t g_ring;
static volatile int g_state_lock;
static int g_need_key;
static uint8_t g_header[APPLV_MAX_HEADER];
static size_t g_header_len;
static applv_profile_t g_profile;
static applv_cfg_extract_t g_cfg;

static volatile unsigned g_frames;
static volatile unsigned long long g_bytes, g_dropped, g_sent;
static volatile unsigned g_nal_sps, g_nal_pps, g_nal_idr, g_nal_slice,
    g_nal_aud;

static inline void cpu_relax(void)
{
#if defined(__aarch64__)
    __asm__ volatile("yield" ::: "memory");
#elif defined(__x86_64__)
    __asm__ volatile("pause" ::: "memory");
#else
    __asm__ volatile("" ::: "memory");
#endif
}

static void spin_lock(void)
{
    while (__sync_lock_test_and_set(&g_state_lock, 1))
        cpu_relax();
}

static void spin_unlock(void)
{
    __sync_lock_release(&g_state_lock);
}

static void logline(const char *fmt, ...)
{
    char b[512];
    va_list ap;
    int n;
    int fd;
    va_start(ap, fmt);
    n = vsnprintf(b, sizeof b - 1, fmt, ap);
    va_end(ap);
    if (n <= 0)
        return;
    if ((size_t)n >= sizeof b - 1)
        n = (int)sizeof b - 2;
    b[n++] = '\n';
    fd = open(APPLV_LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        (void)write(fd, b, (size_t)n);
        close(fd);
    }
}

static void omx_log(void *ud, const char *msg)
{
    (void)ud;
    logline("omx: %s", msg);
}

/* ---- model / header selection ------------------------------------------- */

static void detect_model(char *out, size_t cap)
{
    typedef int (*prop_get_fn)(const char *, char *);
    prop_get_fn pg = NULL;
    char v[128];
    if (!out || !cap)
        return;
    out[0] = 0;
    *(void **)(&pg) = dlsym(RTLD_DEFAULT, "__system_property_get");
    if (pg) {
        memset(v, 0, sizeof v);
        if (pg("ro.product.name", v) > 0) {
            snprintf(out, cap, "%s", v);
            return;
        }
    }
    /* Fallback: parse /system/build.prop without stdio. */
    int fd = open("/system/build.prop", O_RDONLY);
    if (fd >= 0) {
        char buf[16384];
        ssize_t n = read(fd, buf, sizeof buf - 1);
        close(fd);
        if (n > 0) {
            char *p;
            buf[n] = 0;
            p = strstr(buf, "ro.product.name=");
            if (p) {
                char *e;
                p += strlen("ro.product.name=");
                e = strchr(p, '\n');
                if (e)
                    *e = 0;
                snprintf(out, cap, "%s", p);
            }
        }
    }
}

static int read_header_override(uint8_t *out, size_t cap, size_t *len)
{
    int fd = open(APPLV_HEADER_PATH, O_RDONLY);
    ssize_t n;
    applv_nal_summary_t s;
    if (fd < 0)
        return 0;
    n = read(fd, out, cap);
    close(fd);
    if (n <= 0)
        return 0;
    applv_scan_nals(out, (size_t)n, &s);
    if (!s.has_sps || !s.has_pps)
        return 0;
    *len = (size_t)n;
    return 1;
}

static void apply_default_header(void)
{
    uint8_t tmp[APPLV_MAX_HEADER];
    size_t n = 0;
    if (read_header_override(tmp, sizeof tmp, &n)) {
        spin_lock();
        memcpy(g_header, tmp, n);
        g_header_len = n;
        g_profile = APPLV_PROFILE_CUSTOM;
        spin_unlock();
        logline("header override %zu bytes", n);
        return;
    }
    char model[128];
    applv_header_t h;
    applv_profile_t p;
    detect_model(model, sizeof model);
    p = applv_profile_for_model(model, &h);
    spin_lock();
    if (h.data && h.len <= sizeof g_header) {
        memcpy(g_header, h.data, h.len);
        g_header_len = h.len;
    } else {
        g_header_len = 0;
    }
    g_profile = p;
    spin_unlock();
    logline("model=%s profile=%s header=%zu", model[0] ? model : "?",
            h.name ? h.name : "?", h.len);
}

/* ---- stats -------------------------------------------------------------- */

static void put_stat(void)
{
    applv_stats_t s;
    char b[320];
    int n, fd;
    memset(&s, 0, sizeof s);
    s.armed = g_running ? 1 : 0;
    s.client = __atomic_load_n(&g_client_fd, __ATOMIC_ACQUIRE) >= 0 ? 1 : 0;
    s.frames = __atomic_load_n(&g_frames, __ATOMIC_RELAXED);
    s.bytes = __atomic_load_n(&g_bytes, __ATOMIC_RELAXED);
    s.dropped = __atomic_load_n(&g_dropped, __ATOMIC_RELAXED);
    s.sent = __atomic_load_n(&g_sent, __ATOMIC_RELAXED);
    s.nal_sps = __atomic_load_n(&g_nal_sps, __ATOMIC_RELAXED);
    s.nal_pps = __atomic_load_n(&g_nal_pps, __ATOMIC_RELAXED);
    s.nal_idr = __atomic_load_n(&g_nal_idr, __ATOMIC_RELAXED);
    s.nal_slice = __atomic_load_n(&g_nal_slice, __ATOMIC_RELAXED);
    s.nal_aud = __atomic_load_n(&g_nal_aud, __ATOMIC_RELAXED);
    spin_lock();
    s.profile = g_profile;
    spin_unlock();
    n = applv_format_stats(b, sizeof b, &s);
    if (n <= 0)
        return;
    if ((size_t)n >= sizeof b)
        n = (int)sizeof b - 1;
    fd = open(APPLV_STAT_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        (void)write(fd, b, (size_t)n);
        close(fd);
    }
}

/* ---- OMX frame callback ------------------------------------------------- */

static void on_frame(void *ud, const uint8_t *data, size_t len, OMX_U32 flags)
{
    applv_nal_summary_t ns;
    uint8_t cfg[APPLV_MAX_HEADER];
    size_t cfg_len = 0;
    int fd;
    (void)ud;
    (void)flags;
    if (!data || !len)
        return;

    applv_scan_nals(data, len, &ns);
    __atomic_add_fetch(&g_frames, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&g_bytes, (unsigned long long)len, __ATOMIC_RELAXED);
    if (ns.nal_sps)
        __atomic_add_fetch(&g_nal_sps, ns.nal_sps, __ATOMIC_RELAXED);
    if (ns.nal_pps)
        __atomic_add_fetch(&g_nal_pps, ns.nal_pps, __ATOMIC_RELAXED);
    if (ns.nal_idr)
        __atomic_add_fetch(&g_nal_idr, ns.nal_idr, __ATOMIC_RELAXED);
    if (ns.nal_slice)
        __atomic_add_fetch(&g_nal_slice, ns.nal_slice, __ATOMIC_RELAXED);
    if (ns.nal_aud)
        __atomic_add_fetch(&g_nal_aud, ns.nal_aud, __ATOMIC_RELAXED);

    /* Prefer the stream's own SPS/PPS if the reader exposes them. */
    if (applv_cfg_extract_feed(&g_cfg, data, len, cfg, sizeof cfg,
                               &cfg_len)) {
        spin_lock();
        if (cfg_len > 0 && cfg_len <= sizeof g_header) {
            memcpy(g_header, cfg, cfg_len);
            g_header_len = cfg_len;
            g_profile = APPLV_PROFILE_STREAM;
        }
        spin_unlock();
    }

    fd = __atomic_load_n(&g_client_fd, __ATOMIC_ACQUIRE);
    if (fd >= 0) {
        spin_lock();
        if (g_need_key) {
            if (ns.has_idr) {
                int ok = 1;
                if (!ns.has_sps && g_header_len > 0)
                    ok = applv_ring_append(&g_ring, g_header, g_header_len);
                if (ok)
                    ok = applv_ring_append(&g_ring, data, len);
                if (ok) {
                    g_need_key = 0;
                } else {
                    applv_ring_reset(&g_ring);
                    __atomic_add_fetch(&g_dropped, 1, __ATOMIC_RELAXED);
                }
            } else {
                __atomic_add_fetch(&g_dropped, 1, __ATOMIC_RELAXED);
            }
        } else {
            int ok = 1;
            if (ns.has_idr && !ns.has_sps && g_header_len > 0)
                ok = applv_ring_append(&g_ring, g_header, g_header_len);
            if (ok)
                ok = applv_ring_append(&g_ring, data, len);
            if (!ok) {
                applv_ring_reset(&g_ring);
                g_need_key = 1;
                __atomic_add_fetch(&g_dropped, 1, __ATOMIC_RELAXED);
            }
        }
        spin_unlock();
    }
}

/* ---- TCP sender --------------------------------------------------------- */

static void *sender_worker(void *arg)
{
    static uint8_t chunk[65536];
    (void)arg;
    while (__atomic_load_n(&g_sender_run, __ATOMIC_ACQUIRE)) {
        int fd = __atomic_load_n(&g_client_fd, __ATOMIC_ACQUIRE);
        size_t n = 0, off = 0;
        int dead = 0;
        if (fd < 0) {
            usleep(10 * 1000);
            continue;
        }
        spin_lock();
        n = applv_ring_read(&g_ring, chunk, sizeof chunk);
        spin_unlock();
        if (!n) {
            usleep(2 * 1000);
            continue;
        }
        while (off < n) {
            ssize_t w = send(fd, chunk + off, n - off, MSG_NOSIGNAL);
            if (w <= 0) {
                dead = 1;
                break;
            }
            off += (size_t)w;
            __atomic_add_fetch(&g_sent, (unsigned long long)w,
                               __ATOMIC_RELAXED);
        }
        if (dead) {
            int exp = fd;
            logline("client send failed");
            if (__atomic_compare_exchange_n(&g_client_fd, &exp, -1, 0,
                                            __ATOMIC_ACQ_REL,
                                            __ATOMIC_ACQUIRE)) {
                shutdown(fd, SHUT_RDWR);
                close(fd);
            }
        }
    }
    return NULL;
}

/* ---- session ------------------------------------------------------------ */

static int start_session(void)
{
    int s, one = 1, fl;
    struct sockaddr_in sa;

    logline("armed, starting");
    spin_lock();
    applv_ring_reset(&g_ring);
    g_need_key = 0;
    spin_unlock();
    applv_cfg_extract_init(&g_cfg);
    __atomic_store_n(&g_frames, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_bytes, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_dropped, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_sent, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_nal_sps, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_nal_pps, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_nal_idr, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_nal_slice, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&g_nal_aud, 0, __ATOMIC_RELAXED);
    apply_default_header();

    if (!g_api_loaded) {
        if (applv_omx_api_load(&g_api) != 0) {
            logline("omx api load failed: %s", applv_omx_api_error);
            return 0;
        }
        g_api_loaded = 1;
    }
    g_omx = applv_omx_open(&g_api, omx_log, NULL, on_frame, NULL);
    if (!g_omx) {
        logline("omx open failed");
        return 0;
    }

    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        logline("socket failed");
        applv_omx_close(g_omx);
        g_omx = NULL;
        return 0;
    }
    (void)setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons(APPLV_PORT);
    if (bind(s, (struct sockaddr *)&sa, sizeof sa) != 0 ||
        listen(s, 2) != 0) {
        logline("bind/listen %d failed", APPLV_PORT);
        close(s);
        applv_omx_close(g_omx);
        g_omx = NULL;
        return 0;
    }
    fl = fcntl(s, F_GETFL, 0);
    if (fl >= 0)
        (void)fcntl(s, F_SETFL, fl | O_NONBLOCK);
    g_listen_fd = s;

    __atomic_store_n(&g_sender_run, 1, __ATOMIC_RELEASE);
    if (pthread_create(&g_sender_tid, NULL, sender_worker, NULL) != 0) {
        logline("sender thread failed");
        __atomic_store_n(&g_sender_run, 0, __ATOMIC_RELEASE);
        close(s);
        g_listen_fd = -1;
        applv_omx_close(g_omx);
        g_omx = NULL;
        return 0;
    }
    g_sender_started = 1;
    __atomic_store_n(&g_running, 1, __ATOMIC_RELEASE);
    logline("capturing, listening on %d", APPLV_PORT);
    put_stat();
    return 1;
}

static void stop_session(void)
{
    int fd;
    logline("disarmed, stopping");
    __atomic_store_n(&g_sender_run, 0, __ATOMIC_RELEASE);
    fd = __atomic_load_n(&g_client_fd, __ATOMIC_ACQUIRE);
    if (fd >= 0)
        shutdown(fd, SHUT_RDWR);
    if (g_sender_started) {
        pthread_join(g_sender_tid, NULL);
        g_sender_started = 0;
    }
    if (g_listen_fd >= 0) {
        close(g_listen_fd);
        g_listen_fd = -1;
    }
    fd = __atomic_load_n(&g_client_fd, __ATOMIC_ACQUIRE);
    if (fd >= 0) {
        close(fd);
        __atomic_store_n(&g_client_fd, -1, __ATOMIC_RELEASE);
    }
    if (g_omx) {
        applv_omx_close(g_omx);
        g_omx = NULL;
    }
    spin_lock();
    __atomic_store_n(&g_running, 0, __ATOMIC_RELEASE);
    g_need_key = 0;
    applv_ring_reset(&g_ring);
    spin_unlock();
    put_stat();
}

static void accept_client(void)
{
    int fd;
    int nodelay = 1;
    struct timeval tv;
    if (__atomic_load_n(&g_client_fd, __ATOMIC_ACQUIRE) >= 0)
        return;
    fd = accept(g_listen_fd, NULL, NULL);
    if (fd < 0)
        return;
    tv.tv_sec = 1;
    tv.tv_usec = 0;
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    (void)setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof nodelay);
    spin_lock();
    applv_ring_reset(&g_ring);
    g_need_key = 1;
    __atomic_store_n(&g_client_fd, fd, __ATOMIC_RELEASE);
    spin_unlock();
    logline("client connected");
}

static void *worker(void *arg)
{
    int tick = 0;
    (void)arg;
    (void)prctl(PR_SET_NAME, (unsigned long)"odji_applv", 0, 0, 0);
    while (__atomic_load_n(&g_run, __ATOMIC_ACQUIRE)) {
        int armed = access(APPLV_ARM_PATH, F_OK) == 0;
        int running = __atomic_load_n(&g_running, __ATOMIC_ACQUIRE);
        if (!armed && running) {
            stop_session();
        } else if (armed && !running) {
            if (!start_session()) {
                logline("start failed, removing arm marker");
                unlink(APPLV_ARM_PATH);
                usleep(500 * 1000);
                continue;
            }
        }
        if (__atomic_load_n(&g_running, __ATOMIC_ACQUIRE)) {
            accept_client();
            if (++tick >= 5) {
                put_stat();
                tick = 0;
            }
        } else {
            tick = 0;
        }
        usleep(100 * 1000);
    }
    if (__atomic_load_n(&g_running, __ATOMIC_ACQUIRE))
        stop_session();
    return NULL;
}

/* ---- mod entry ---------------------------------------------------------- */

static int is_ui_process(void)
{
    char b[64];
    int fd = open("/proc/self/comm", O_RDONLY);
    ssize_t n;
    if (fd < 0)
        return 0;
    memset(b, 0, sizeof b);
    n = read(fd, b, sizeof b - 1);
    close(fd);
    return n > 0 && strstr(b, "dji_glasses") != NULL;
}

static int acquire_lock(void)
{
    struct flock fl;
    g_lock_fd = open(APPLV_LOCK_PATH, O_CREAT | O_RDWR | O_CLOEXEC, 0666);
    if (g_lock_fd < 0)
        return -1;
    memset(&fl, 0, sizeof fl);
    fl.l_type = F_WRLCK;
    fl.l_whence = SEEK_SET;
    if (fcntl(g_lock_fd, F_SETLK, &fl) != 0) {
        close(g_lock_fd);
        g_lock_fd = -1;
        return -1;
    }
    return 0;
}

static int mod_init(void)
{
    if (!is_ui_process())
        return 1;
    if (acquire_lock() != 0) {
        logline("another instance holds the lock");
        return 1;
    }
    applv_ring_init(&g_ring, g_ring_storage, sizeof g_ring_storage);
    __atomic_store_n(&g_run, 1, __ATOMIC_RELEASE);
    if (pthread_create(&g_worker, NULL, worker, NULL) != 0) {
        logline("worker thread failed");
        __atomic_store_n(&g_run, 0, __ATOMIC_RELEASE);
        if (g_lock_fd >= 0) {
            close(g_lock_fd);
            g_lock_fd = -1;
        }
        return 1;
    }
    logline("mod loaded (arm: touch %s)", APPLV_ARM_PATH);
    return 0;
}

static void mod_exit(void)
{
    if (__atomic_load_n(&g_run, __ATOMIC_ACQUIRE)) {
        __atomic_store_n(&g_run, 0, __ATOMIC_RELEASE);
        pthread_join(g_worker, NULL);
    }
    if (g_lock_fd >= 0) {
        close(g_lock_fd);
        g_lock_fd = -1;
    }
}

static const odji_mod_t MOD = {
    .name = "app-liveview-tap",
    .version = "0.1.0",
    .api_version = ODJI_MOD_API_VERSION,
    .init = mod_init,
    .exit = mod_exit,
    .register_menu = NULL,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &MOD;
}
