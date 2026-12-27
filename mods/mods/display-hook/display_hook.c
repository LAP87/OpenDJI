/*
 * mod_display_hook — pass-through interposition of the N3 display push
 * (original MIT code).
 *
 * E420Z's hook_overlay.so exports duss_hal_display_push_frame and forwards to
 * the real function via dlsym(RTLD_NEXT). Their PC→goggles notes say the
 * extra_blending sink can stall in the fork child without that interposition.
 * This mod provides the same documented behaviour with our own code: it never
 * suppresses a frame, it only counts and forwards.
 *
 * Load it with LD_PRELOAD *before* pc_display.so (or via install_mods.py,
 * which preloads INTERPOSING_MODS).
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/mman.h>

#include "../../api.h"

#define DH_STATE "/data/local/tmp/odji/display-hook.state"
#define DH_LOG   "/data/local/tmp/odji/display-hook.log"
/* Dedicated flag for hiding GRAP0 behind VIDEO0 NV12.  The older
 * g2-fullscreen flag is still used by mod_sdr_view's GRAP0 pre-push path and
 * must not hide GRAP0 when sdr-view is the active route. */
#define DH_FULLSCREEN_FLAG "/data/local/tmp/odji/g2-grap0-transparent"
#define DH_PLANE_GRAP0 5

typedef int (*dh_push_fn)(void *, int, void *);

/* Exact duss_hal_display_plane_blending_set config (24 bytes, packed). */
typedef struct __attribute__((packed)) {
    uint8_t  enable;
    uint8_t  glb_alpha_en;
    uint8_t  pre_blend;
    uint8_t  _pad0;
    uint32_t glb_alpha_val;
    uint8_t  alg;
    uint8_t  order;
    uint8_t  _pad1[2];
    uint32_t pos;
    int32_t  hoffset;
    int32_t  voffset;
} dh_disp_blend_t;
_Static_assert(sizeof(dh_disp_blend_t) == 24, "disp_blend_t must be 24 bytes");

typedef int (*dh_blending_set_fn)(void *, int8_t, const dh_disp_blend_t *);

static dh_push_fn g_real;
static volatile unsigned long g_pushes;
static void (*g_pre_push)(void);
static void *g_last_handle;
static int g_last_plane;
static void *g_last_buf;
static volatile int g_have_args;
static volatile int g_hold_ui;
static volatile int g_run;
static pthread_mutex_t g_push_mtx = PTHREAD_MUTEX_INITIALIZER;

static dh_blending_set_fn g_blending_set;
static int g_fullscreen_applied;
static void *g_fullscreen_handle;
static void *g_blend_failed_handle;
static int g_blending_missing_logged;
static unsigned g_blend_retry_ticks;
#ifdef ODJI_DISPLAY_HOOK_TEST
static int g_test_fullscreen;
#endif

static void dh_log(const char *fmt, ...)
{
#ifdef ODJI_DISPLAY_HOOK_TEST
    (void)fmt;
#else
    va_list ap;
    FILE *f = fopen(DH_LOG, "a");
    if (!f) return;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
#endif
}

static int dh_fullscreen_flag_present(void)
{
#ifdef ODJI_DISPLAY_HOOK_TEST
    return g_test_fullscreen;
#else
    return access(DH_FULLSCREEN_FLAG, F_OK) == 0;
#endif
}

static dh_blending_set_fn dh_resolve_blending(void)
{
    if (g_blending_set) return g_blending_set;
#ifdef ODJI_DISPLAY_HOOK_TEST
    return NULL;
#else
    void *p = dlsym(RTLD_DEFAULT, "duss_hal_display_plane_blending_set");
    if (!p) p = dlsym(RTLD_NEXT, "duss_hal_display_plane_blending_set");
    if (!p) {
        void *h = dlopen("libduml_hal.so", RTLD_LAZY | RTLD_NOLOAD);
        if (h) p = dlsym(h, "duss_hal_display_plane_blending_set");
    }
    if (p) g_blending_set = (dh_blending_set_fn)p;
    return g_blending_set;
#endif
}

/* Called with g_push_mtx held.  Mode 1: when the fullscreen flag is present,
 * hide GRAP0 completely so VIDEO0 (plane 4) shows through; when it is absent,
 * leave the stock GRAP0 blending untouched (and restore it after a hide). */
static void dh_fullscreen_sync_locked(void *handle, int flag_present)
{
    if (!handle) return;
    if (flag_present) {
        if (g_fullscreen_applied && g_fullscreen_handle == handle) return;
        if (!g_blending_set) {
            int try_now = (g_blend_retry_ticks % 60u) == 0u;
            g_blend_retry_ticks++;
            if (!try_now) return;
            (void)dh_resolve_blending();
            if (!g_blending_set) {
                if (!g_blending_missing_logged) {
                    dh_log("fullscreen: duss_hal_display_plane_blending_set "
                           "missing; keeping stock GRAP0 fallback");
                    g_blending_missing_logged = 1;
                }
                return;
            }
            g_blending_missing_logged = 0;
        }
        dh_disp_blend_t b;
        memset(&b, 0, sizeof b);
        b.enable = 1;
        b.glb_alpha_en = 1;
        b.glb_alpha_val = 0;
        b.alg = 0;
        b.order = 2;
        b.pos = 0;
        b.hoffset = 0;
        b.voffset = 0;
        int rc = g_blending_set(handle, (int8_t)DH_PLANE_GRAP0, &b);
        if (rc == 0) {
            g_fullscreen_handle = handle;
            g_fullscreen_applied = 1;
            g_blend_failed_handle = NULL;
            dh_log("fullscreen: GRAP0 transparent handle=%p rc=0", handle);
        } else if (g_blend_failed_handle != handle) {
            dh_log("fullscreen: GRAP0 blending_set failed rc=%d handle=%p",
                   rc, handle);
            g_blend_failed_handle = handle;
        }
        return;
    }
    if (!g_fullscreen_applied) return;
    dh_blending_set_fn blend = dh_resolve_blending();
    if (blend && g_fullscreen_handle) {
        dh_disp_blend_t b;
        memset(&b, 0, sizeof b);
        b.enable = 1;
        b.glb_alpha_en = 0;   /* stock GRAP0: per-pixel alpha */
        b.glb_alpha_val = 255;
        b.alg = 0;
        b.order = 2;
        b.pos = 0;
        b.hoffset = 0;
        b.voffset = 0;
        int rc = blend(g_fullscreen_handle, (int8_t)DH_PLANE_GRAP0, &b);
        dh_log("fullscreen: restored stock GRAP0 blend rc=%d handle=%p",
               rc, g_fullscreen_handle);
    }
    g_fullscreen_applied = 0;
    g_fullscreen_handle = NULL;
    g_blend_failed_handle = NULL;
}

/* The overlay panel registers here so it can redraw the window immediately
 * before the real push (E420Z's paint/n3menu design), which removes the
 * compositor-overwrite flicker. */
__attribute__((visibility("default")))
void odji_display_hook_set_pre_push(void (*cb)(void))
{
    pthread_mutex_lock(&g_push_mtx);
    g_pre_push = cb;
    pthread_mutex_unlock(&g_push_mtx);
}

/* Park the stock UI compositor thread after startup while a fullscreen mod
 * (e.g. Goggles 2 GRAP0 analog takeover) owns the framebuffer exclusively. */
__attribute__((visibility("default")))
void odji_display_hook_set_hold_ui(int on)
{
    g_hold_ui = on;
}

/* Pure helper for the host test: forward one call and count it. */
int dh_forward(dh_push_fn real, void *h, int plane, void *buf,
               volatile unsigned long *count)
{
    if (count) (*count)++;
    if (!real) return 0;
    return real(h, plane, buf);
}

/* Exported interposition. Default visibility is required because the build
 * uses -fvisibility=hidden. */
__attribute__((visibility("default")))
int duss_hal_display_push_frame(void *display_handle, int plane_id,
                                void *frame_buf)
{
    pthread_mutex_lock(&g_push_mtx);
    g_last_handle = display_handle;
    g_last_plane = plane_id;
    g_last_buf = frame_buf;
    g_have_args = 1;
    dh_fullscreen_sync_locked(display_handle, dh_fullscreen_flag_present());
    if (g_pre_push) g_pre_push();
    int rc = dh_forward(g_real, display_handle, plane_id, frame_buf, &g_pushes);
    pthread_mutex_unlock(&g_push_mtx);
    if (g_real && rc == 0) odji_health_frame();
#ifndef ODJI_DISPLAY_HOOK_TEST
    while (g_hold_ui && g_run) {
        usleep(20000);
    }
#endif
    return rc;
}

/* The last pushed buffer belongs to whichever screen produced it.  When the
 * user opens the DVR/gallery player and then leaves it, that dmabuf can be
 * unmapped while odji_display_hook_repush() still holds the pointer.  Pushing
 * a freed frame crashes the display engine, so verify the page is mapped
 * before re-presenting it.  mincore() is a cheap syscall and returns ENOMEM
 * for an unmapped range. */
int dh_addr_is_mapped(const void *p)
{
    if (!p) return 0;
    long pg = sysconf(_SC_PAGESIZE);
    if (pg <= 0) return 1;   /* cannot verify: keep the old behaviour */
    unsigned long base = (unsigned long)p & ~((unsigned long)pg - 1UL);
    unsigned char vec = 0;
    return mincore((void *)base, (size_t)pg, &vec) == 0;
}

/* Re-present the last frame after the overlay blitted into its buffer. The
 * stock UI can be static and stop pushing; this asks the display engine to
 * push the same buffer again so the window becomes visible. */
__attribute__((visibility("default")))
int odji_display_hook_repush(void)
{
    pthread_mutex_lock(&g_push_mtx);
    if (!g_have_args || !g_real) {
        pthread_mutex_unlock(&g_push_mtx);
        return -1;
    }
    if (!dh_addr_is_mapped(g_last_buf)) {
        g_have_args = 0;   /* stale screen buffer: wait for a fresh push */
        pthread_mutex_unlock(&g_push_mtx);
        return -1;
    }
    dh_fullscreen_sync_locked(g_last_handle, dh_fullscreen_flag_present());
    int rc = dh_forward(g_real, g_last_handle, g_last_plane, g_last_buf, &g_pushes);
    pthread_mutex_unlock(&g_push_mtx);
    if (rc == 0) odji_health_frame();
    return rc;
}

/* Re-present under the same mutex after running g_pre_push() synchronously so
 * fullscreen GRAP0 redraws and g_real cannot race with stock UI pushes. */
__attribute__((visibility("default")))
int odji_display_hook_repush_with_pre(void)
{
    pthread_mutex_lock(&g_push_mtx);
    if (!g_have_args || !g_real) {
        pthread_mutex_unlock(&g_push_mtx);
        return -1;
    }
    if (!dh_addr_is_mapped(g_last_buf)) {
        g_have_args = 0;
        pthread_mutex_unlock(&g_push_mtx);
        return -1;
    }
    dh_fullscreen_sync_locked(g_last_handle, dh_fullscreen_flag_present());
    if (g_pre_push) g_pre_push();
    int rc = dh_forward(g_real, g_last_handle, g_last_plane, g_last_buf, &g_pushes);
    pthread_mutex_unlock(&g_push_mtx);
    if (rc == 0) odji_health_frame();
    return rc;
}

/* Embedded Wizard (libewrte_gfx_soft) calls EwBspDisplayCommitBuffer after it
 * renders each frame into the GRAP0 dmabuf.  Even with the compositor push
 * thread parked (g_hold_ui), the EW renderer keeps repainting the stock UI
 * (home wallpaper + "Connection failed" dialog) into the same buffer.  Park
 * the EW render thread here as well while hold_ui is active. */
typedef void (*dh_ew_commit_fn)(void *);

__attribute__((visibility("default")))
void EwBspDisplayCommitBuffer(void *buf)
{
    static dh_ew_commit_fn real;
    static int logged;
    void *saved = buf;
    if (!real) {
        void *h = dlopen("libewplatform_unity.so", RTLD_LAZY | RTLD_NOLOAD);
        if (h) real = (dh_ew_commit_fn)dlsym(h, "EwBspDisplayCommitBuffer");
        if (!real) real = (dh_ew_commit_fn)dlsym(RTLD_NEXT, "EwBspDisplayCommitBuffer");
        if (!logged) {
            FILE *f = fopen(DH_LOG, "a");
            if (f) { fprintf(f, "EwBspDisplayCommitBuffer real=%p\n", (void *)real); fclose(f); }
            logged = 1;
        }
    }
    if (real && (dh_ew_commit_fn)real != (dh_ew_commit_fn)EwBspDisplayCommitBuffer) real(saved);
#ifndef ODJI_DISPLAY_HOOK_TEST
    while (g_hold_ui && g_run) {
        usleep(20000);
    }
#endif
}

/* Expose the captured display HAL instance handle and a direct plane push
 * helper so companion mods (e.g. G2 Route C VIDEO0 plane 4) can acquire and
 * drive a separate hardware plane without disturbing GRAP0 state. */
__attribute__((visibility("default")))
void *odji_display_hook_get_handle(void)
{
    return g_have_args ? g_last_handle : NULL;
}

/* Plane id of the last stock push (e.g. GRAP0), so a companion mod can push
 * its own allocated frame to the same plane without touching the stock buffer
 * that the UI keeps rendering into. */
__attribute__((visibility("default")))
int odji_display_hook_get_plane(void)
{
    return g_have_args ? g_last_plane : -1;
}

__attribute__((visibility("default")))
int odji_display_hook_push_direct(int plane_id, void *frame_buf)
{
    if (!g_have_args || !g_real || !frame_buf) return -1;
    pthread_mutex_lock(&g_push_mtx);
    dh_fullscreen_sync_locked(g_last_handle, dh_fullscreen_flag_present());
    int rc = dh_forward(g_real, g_last_handle, plane_id, frame_buf, &g_pushes);
    pthread_mutex_unlock(&g_push_mtx);
    if (rc == 0) odji_health_frame();
    return rc;
}

#ifndef ODJI_DISPLAY_HOOK_TEST
static int dh_is_ui(void)
{
    char comm[32] = {0};
    FILE *f = fopen("/proc/self/comm", "r");
    if (!f) return 0;
    if (!fgets(comm, sizeof comm, f)) comm[0] = '\0';
    fclose(f);
    return strstr(comm, "dji_glasses") != NULL;
}

static void dh_write_state(void)
{
    FILE *f = fopen(DH_STATE, "w");
    if (!f) return;
    fprintf(f, "pushes=%lu real=%p\n", g_pushes, (void *)g_real);
    fclose(f);
}

static pthread_t g_thread;

static void *dh_worker(void *arg)
{
    (void)arg;
    for (int i = 0; i < 150 && g_run && !g_real; i++) {
        g_real = (dh_push_fn)dlsym(RTLD_NEXT, "duss_hal_display_push_frame");
        if (g_real) {
            dh_log("real push_frame=%p", (void *)g_real);
            break;
        }
        usleep(200 * 1000);
    }
    if (!g_real) dh_log("real push_frame not found via RTLD_NEXT");
    while (g_run) {
        dh_write_state();
        usleep(1000 * 1000);
    }
    return NULL;
}

static int dh_start(void)
{
    if (g_run) return 0;
    g_run = 1;
    if (!g_real)
        g_real = (dh_push_fn)dlsym(RTLD_NEXT, "duss_hal_display_push_frame");
    dh_log("init: ui=%d real=%p", dh_is_ui(), (void *)g_real);
    if (pthread_create(&g_thread, NULL, dh_worker, NULL) != 0) {
        dh_log("pthread_create failed");
        g_run = 0;
        return 1;
    }
    return 0;
}

static void dh_stop(void)
{
    if (!g_run) return;
    g_run = 0;
    pthread_join(g_thread, NULL);
}

static int mod_init(void) { return dh_start(); }
static void mod_exit(void) { dh_stop(); }

static int mod_register_menu(const char *label, odji_menu_cb cb, void *ud)
{
    (void)cb;
    (void)ud;
    dh_log("menu register requested (%s)", label ? label : "?");
    return 0;
}

static const odji_mod_t MOD = {
    .name = "display-hook",
    .version = "0.1.0",
    .api_version = ODJI_MOD_API_VERSION,
    .init = mod_init,
    .exit = mod_exit,
    .register_menu = mod_register_menu,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &MOD;
}

__attribute__((constructor)) static void dh_ctor(void)
{
    /* Resolve early; the worker retries if libdisp_eng.so is not mapped yet. */
    g_real = (dh_push_fn)dlsym(RTLD_NEXT, "duss_hal_display_push_frame");
    if (dh_is_ui()) dh_log("loaded: real=%p", (void *)g_real);
    const char *a = getenv("ODJI_DISPLAY_AUTOSTART");
    if (a && a[0] == '1') dh_start();
}

ODJI_MOD_API_EXPORT int natartos_mod_init(void *(*loader_dlsym)(void *,
                                                               const char *))
{
    (void)loader_dlsym;
    return dh_start();
}

#endif /* !ODJI_DISPLAY_HOOK_TEST */
