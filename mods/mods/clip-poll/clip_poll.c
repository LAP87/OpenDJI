/*
 * mod_clip_poll — DJI's repeated question for the last O4 background clip,
 * answered from memory while ODJI analog is active (N3 fw 0900).
 *
 * Why. In O4 the goggles keep the last seconds of video in the background.
 * While that recorder is idle, RecordManager::bgRecTask (libapp_util.so,
 * RecordManager.cpp) asks the media service for the last background clip,
 * sleeps 1 s and asks again. The service caches nothing:
 * MediaBackgroundRecorderObj::getPlayBackUrl() opendir()s
 * /mnt/media_rw/emulated, and for every *.mov (skipping *.trinf) calls
 * getVideoFileDuriation() -> avformat_open_input + avformat_find_stream_info
 * + avformat_close_input just to read the length. In analog that recorder
 * never starts, so the polling runs for the whole flight, at UI priority.
 *
 * What. media_recorder_get_param is exported by libMediaRecorderClient.so and
 * called from libapp_util.so through its PLT, so a definition in an
 * LD_PRELOADed .so is found first. This mod answers exactly one query —
 * mask 0x10 (the clip path), recorder id 1 (the background recorder) — from
 * the first successful reply while analog is on. Everything else forwards,
 * including DJI's own frame-rate and record-state calls.
 *
 * Query addresses per firmware:
 *   1400/0900 N3: libapp_util RecordManager::bgRecTask @0x19c2f0,
 *     media_recorder_get_param PLT @0x19c558, literal @.rodata 0x1241d0
 *   1600 G3: libapp_util RecordManager::bgRecTask @0x23eefc,
 *     media_recorder_get_param PLT @0x37e8a0, DAT_00316b50 @0x316b50 =
 *     0x0000000100000010 (mask 0x10, recorder id 1)
 *   Both: param[0]=mask 0x10, param[1]=1, handle = RM+0x18;
 *   libMediaRecorderServer.so MediaBackgroundRecorderObj::getParameter
 *     mask bit 4 set -> getPlayBackUrl()
 *     answer = __strcpy_chk(param + 0x54, url, 0x100) (server byte-identical 1400/1600)
 * So the reply is the 8-byte head plus a <=256-byte NUL-terminated string at
 * +0x54; nothing else in the 600-byte media_rec_param is written for 0x10.
 *
 * Safety rules (all four drop the cache, then ask the service):
 *   - not in analog (no analog.conf mode=1), or
 *   - another recorder handle, or
 *   - a pause of more than 10 s in the asking, or
 *   - the kept answer is more than 10 s old (our extra rule, see below), or
 *   - the real call fails (nothing is kept).
 *
 * The absolute-age rule is a deliberate deviation from the upstream fix
 * (tinkerglass PR #139): with only the pause rule, continuous 1 Hz polling
 * refreshes the timer forever, so after an O4 flight records a new background
 * clip the old answer would be served until analog ends. Bounding the age
 * costs one real query per 10 s instead of one per second — still ~90 % of
 * the saving — and bounds the staleness to 10 s.
 *
 * Must be in LD_PRELOAD (a dlopen()ed mod is not in the lookup order of a
 * PLT already bound to libMediaRecorderClient.so).
 *
 * License: MIT. Original code for OpenDJI; no vendor code.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <dlfcn.h>

#include "../../api.h"

#define CP_STATE_DEFAULT "/data/local/tmp/odji"
#define CP_CONF          "analog.conf"
#define CP_LOG           "clip-poll.log"
#define CP_STATE_FILE    "clip-poll.state"

/* media_rec_param layout for the clip query (fw 0900, see the header). */
#define CP_MASK      0x10u      /* media_rec_param.mask: the clip path */
#define CP_RECORDER  1u         /* media_rec_record_id_e: background recorder */
#define CP_HEAD      8u         /* mask + recorder id */
#define CP_PATH_OFF  0x54u      /* MediaBackgroundRecorderObj::getParameter */
#define CP_PATH_LEN  0x100u     /* __strcpy_chk(..., 0x100) */
#define CP_KEEP      (CP_PATH_OFF + CP_PATH_LEN)

#define CP_GAP_MS    10000      /* a pause this long in the asking: ask again */
#define CP_FRESH_MS  10000      /* a kept answer older than this: ask again */

typedef int (*cp_get_fn)(void *, void *);

/* --- the cache, guarded by a seqlock (no pthread: fork- and boot-safe) --- */
static struct {
    volatile uint32_t seq;      /* even = stable, odd = writer active */
    uint32_t known;
    void *handle;
    int64_t asked_ms;           /* when the question was last put to the service */
    int64_t fetched_ms;         /* when the kept answer was produced */
    uint8_t blob[CP_KEEP];      /* head at +0, path at +CP_PATH_OFF */
} K;

/* One writer at a time, without a mutex (a lock held across fork would
 * deadlock the child). A failed lock just drops the update: the next call
 * asks the service again, which is always correct. */
static volatile uint32_t W;

static int cp_lock(void)
{
    uint32_t expect = 0;
    return __atomic_compare_exchange_n(&W, &expect, 1u, 0,
                                       __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}

static void cp_unlock(void) { __atomic_store_n(&W, 0u, __ATOMIC_RELEASE); }


static volatile unsigned long g_hits, g_passes, g_fetches;
static volatile int g_armed;    /* set by init(): the loader calls it only for
                                 * a mod that is enabled (enabled/<so>) */

/* Pure decision: keep the answer for this call? */
int cp_decide(int analog, int known, const void *cached, const void *handle,
              int64_t asked_ms, int64_t fetched_ms, int64_t now_ms)
{
    if (!analog || !known || cached != handle) return 0;
    if (now_ms < asked_ms || now_ms - asked_ms > CP_GAP_MS) return 0;
    if (now_ms < fetched_ms || now_ms - fetched_ms > CP_FRESH_MS) return 0;
    return 1;
}

/* Pure: the "mode" value in an analog.conf body, -1 when absent. */
int cp_parse_mode(const char *text)
{
    const char *p = text;
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        const char *s = p, *e = p + len;
        while (s < e && (*s == ' ' || *s == '\t')) s++;
        if ((size_t)(e - s) > 5 && !strncmp(s, "mode", 4)) {
            const char *q = s + 4;
            while (q < e && (*q == ' ' || *q == '\t')) q++;
            if (q < e && *q == '=') {
                char num[16];
                size_t n = 0;
                q++;
                while (q < e && (*q == ' ' || *q == '\t')) q++;
                while (q < e && *q >= '0' && *q <= '9' && n + 1 < sizeof num)
                    num[n++] = *q++;
                if (n) { num[n] = '\0'; return atoi(num); }
            }
        }
        p = nl ? nl + 1 : NULL;
    }
    return -1;
}

#ifndef ODJI_CLIP_POLL_TEST
static int cp_state_path(char *out, size_t n, const char *name)
{
    return odji_state_path(out, n, name);
}

static void cp_log(const char *fmt, ...)
{
    char path[256];
    if (cp_state_path(path, sizeof path, CP_LOG) != 0) return;
    FILE *f = fopen(path, "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static void cp_write_state(void)
{
    char path[256];
    if (cp_state_path(path, sizeof path, CP_STATE_FILE) != 0) return;
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "hits=%lu fetches=%lu passes=%lu\n",
            g_hits, g_fetches, g_passes);
    fclose(f);
}

/* Is ODJI analog selected? The user intent lives in analog.conf (written by
 * mod_analog_menu). No file, or mode != 1, means pass everything through:
 * the conservative direction, because O4's own recorder may then be live. */
static int cp_analog(void)
{
    char path[256], buf[2048];
    if (cp_state_path(path, sizeof path, CP_CONF) != 0) return 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    ssize_t n = read(fd, buf, sizeof buf - 1);
    close(fd);
    if (n <= 0) return 0;
    buf[n] = '\0';
    return cp_parse_mode(buf) == 1;
}
#else
int cp_analog(void);            /* the host test provides the analog state */
#endif

/* Copy only what the service writes for mask 0x10: the head and the path.
 * Everything else in the caller's media_rec_param is left alone. */
static void cp_capture(const uint8_t *param, uint8_t *dst)
{
    memcpy(dst, param, CP_HEAD);
    memcpy(dst + CP_PATH_OFF, param + CP_PATH_OFF, CP_PATH_LEN);
}

static void cp_apply(const uint8_t *src, uint8_t *param)
{
    memcpy(param, src, CP_HEAD);
    memcpy(param + CP_PATH_OFF, src + CP_PATH_OFF, CP_PATH_LEN);
}

/* Read a consistent snapshot; 1 when one was read, 0 when a writer was active
 * or moved underneath (then treat it as a miss: one extra question). */
static int cp_read(uint32_t *known, void **handle, int64_t *asked,
                   int64_t *fetched, uint8_t *blob)
{
    for (int tries = 0; tries < 4; tries++) {
        uint32_t s1 = __atomic_load_n(&K.seq, __ATOMIC_ACQUIRE);
        if (s1 & 1u) return 0;          /* a writer is active: do not spin */
        *known = K.known;
        *handle = K.handle;
        *asked = K.asked_ms;
        *fetched = K.fetched_ms;
        memcpy(blob, K.blob, CP_KEEP);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&K.seq, __ATOMIC_RELAXED) == s1) return 1;
    }
    return 0;
}

static void cp_begin_write(void)
{
    __atomic_store_n(&K.seq, __atomic_load_n(&K.seq, __ATOMIC_RELAXED) | 1u,
                     __ATOMIC_RELEASE);
    __atomic_thread_fence(__ATOMIC_RELEASE);
}

static void cp_end_write(void)
{
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_store_n(&K.seq, __atomic_load_n(&K.seq, __ATOMIC_RELAXED) + 1u,
                     __ATOMIC_RELEASE);
}

static void cp_store(void *handle, const uint8_t *param, int64_t now)
{
    if (!cp_lock()) return;
    cp_begin_write();
    cp_capture(param, K.blob);
    K.handle = handle;
    K.asked_ms = now;
    K.fetched_ms = now;
    K.known = 1;
    cp_end_write();
    cp_unlock();
}

static void cp_clear(void)
{
    if (!cp_lock()) return;
    cp_begin_write();
    K.known = 0;
    cp_end_write();
    cp_unlock();
}

static void cp_touch(int64_t now)
{
    if (!cp_lock()) return;
    cp_begin_write();
    K.asked_ms = now;
    cp_end_write();
    cp_unlock();
}

/* One media_recorder_get_param call, decided. Exposed for the host test. */
int cp_ask(cp_get_fn real, void *handle, void *param, int64_t now)
{
    uint32_t head[2];
    if (!real || !param) return real ? real(handle, param) : -1;
    memcpy(head, param, sizeof head);
    if (head[0] != CP_MASK || head[1] != CP_RECORDER) {
        g_passes++;
        return real(handle, param);
    }

    const int analog = cp_analog();
    uint32_t known = 0;
    void *cached = NULL;
    int64_t asked = 0, fetched = 0;
    uint8_t blob[CP_KEEP];
    int have = cp_read(&known, &cached, &asked, &fetched, blob);

    if (have && cp_decide(analog, (int)known, cached, handle, asked, fetched, now)) {
        cp_apply(blob, param);
        cp_touch(now);
        g_hits++;
        return 0;
    }
    if (known) cp_clear();      /* stale, another handle, or analog went away */

    const int r = real(handle, param);
    if (r != 0) return r;       /* a failure is never kept */
    if (!analog) return 0;

    cp_store(handle, param, now);
    g_fetches++;
#ifndef ODJI_CLIP_POLL_TEST
    cp_write_state();           /* one small file per 10 s at most: bench aid */
#endif
    return 0;
}

#ifndef ODJI_CLIP_POLL_TEST
/* The interposition. Default visibility: the build uses -fvisibility=hidden. */
__attribute__((visibility("default")))
int media_recorder_get_param(void *handle, void *param)
{
    static cp_get_fn real;      /* resolved once; a plain store is enough here */
    static int warned;
    if (!real) {
        real = (cp_get_fn)dlsym(RTLD_NEXT, "media_recorder_get_param");
        if (!real) {
            if (!warned) {
                warned = 1;
                cp_log("init: media_recorder_get_param not found via RTLD_NEXT; "
                       "every call returns -1");
            }
            return -1;
        }
    }
    /* Preloaded but not enabled: the loader never called init(), so stay a
     * pure pass-through (the enable marker is the opt-in). */
    if (!__atomic_load_n(&g_armed, __ATOMIC_ACQUIRE))
        return real(handle, param);
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return cp_ask(real, handle, param,
                  (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static int mod_init(void)
{
    /* A dlopen()ed-only copy is not in the PLT's lookup order; say so once.
     * The installed names use a dash (mod_clip-poll.so) or an underscore
     * (mod_clip_poll.so, the build artifact). */
    Dl_info di;
    void *first = dlsym(RTLD_DEFAULT, "media_recorder_get_param");
    const char *who = (first && dladdr(first, &di)) ? di.dli_fname : NULL;
    if (who && !strstr(who, "clip_poll") && !strstr(who, "clip-poll"))
        cp_log("init: %s answers media_recorder_get_param first; put this .so "
               "in LD_PRELOAD, not only in the mods dir", who);
    else
        cp_log("init: analog-gated clip answer armed (mask 0x%x, recorder %u)",
               CP_MASK, CP_RECORDER);
    __atomic_store_n(&g_armed, 1, __ATOMIC_RELEASE);
    return 0;
}

static void mod_exit(void)
{
    __atomic_store_n(&g_armed, 0, __ATOMIC_RELEASE);
    cp_write_state();
}

static int mod_register_menu(const char *label, odji_menu_cb cb, void *ud)
{
    (void)cb; (void)ud; (void)label;
    return 0;
}

static const odji_mod_t MOD = {
    .name = "clip-poll",
    .version = "0.1.0",
    .api_version = ODJI_MOD_API_VERSION,
    .init = mod_init,
    .exit = mod_exit,
    .register_menu = mod_register_menu,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void) { return &MOD; }
#endif /* !ODJI_CLIP_POLL_TEST */
