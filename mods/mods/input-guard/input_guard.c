/*
 * mod_input-guard — suppress stock EW input while the overlay panel is open
 * (original MIT code).
 *
 * The E420Z overlay notes document that kernel EVIOCGRAB is denied on the N3,
 * so input must be suppressed above evdev. The two BSP entry points are
 * exported by libew_gls.so and called through its GOT/PLT:
 *
 *     void EwBspKeyEventProcess  (void *, void *, void *, void *);
 *     void EwBspTouchEventProcess(void *, void *, void *, void *, void *);
 *
 * ABI note (G3 1600 / build 38460, Track 5 audit): the 1600 libew_gls caller
 * passes 5 arguments to EwBspTouchEventProcess and the 1600 implementation
 * uses param_5; the exported interposer/forwarder therefore preserves all 5
 * arguments. On N3 1400 the 4-arg implementation ignores the extra x4 value
 * (AArch64 ignores extra arguments), so the same 5-arg wrapper is safe there.
 * EwBspKeyEventProcess remains 4-arg on both builds.
 *
 * This mod is therefore plain LD_PRELOAD symbol interposition, like
 * mod_sounds/mod_background: while /data/local/tmp/odji/overlay-on exists
 * the exported entry points return without forwarding; otherwise they call
 * the real libew_gls implementation through dlsym(RTLD_NEXT, ...).
 *
 * The earlier inline-hook implementation needed an executable trampoline,
 * and mprotect(RX) on that mapping is denied in the injected su domain on
 * the N3 ("mprotect trampoline failed"). The GOT/PLT route needs no code
 * pages and works in both the su and dji_services domains.
 *
 * The overlay panel reads /dev/input/event0+event3 directly, so it keeps
 * working while the stock UI is muted.
 *
 * License: MIT. No E420Z/natartos code is copied.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdarg.h>

#include "../../api.h"

#define IG_FLAG      "overlay-on"
#define IG_LOG       "input-guard.log"
#define IG_STATE     "input-guard.state"

#define IG_JUMP_LEN 16

/* ------------------------------------------------------------- pure logic */

int ig_should_suppress(int flag_present)
{
    return flag_present ? 1 : 0;
}

/* ldr x16, #8 ; br x16 ; .quad target  — a 16-byte absolute branch.
 * Kept for the host test and older loaders; the live path no longer patches
 * code (see the interposition runtime below). */
void ig_encode_jump(uint8_t out[IG_JUMP_LEN], uint64_t target)
{
    uint32_t insn[2];
    insn[0] = 0x58000050u; /* ldr x16, #8  (literal at PC+8) */
    insn[1] = 0xD61F0200u; /* br  x16 */
    memcpy(out, insn, 8);
    memcpy(out + 8, &target, 8);
}

/* saved original prologue (16 B) followed by a jump back to target+16. */
void ig_build_trampoline(uint8_t out[32], const uint8_t saved[IG_JUMP_LEN],
                         uint64_t resume)
{
    memcpy(out, saved, IG_JUMP_LEN);
    ig_encode_jump(out + IG_JUMP_LEN, resume);
}

/* Copy the original prologue out, then overwrite the target with a jump. */
void ig_patch(uint8_t *code, uint64_t target, uint8_t saved[IG_JUMP_LEN])
{
    memcpy(saved, code, IG_JUMP_LEN);
    ig_encode_jump(code, target);
}

/* Pure forwarding helpers (also exercised by the host test): preserve every
 * argument including the 5th touch argument on 1600. */
typedef void (*ig_key_forward_fn)(void *, void *, void *, void *);
typedef void (*ig_touch_forward_fn)(void *, void *, void *, void *, void *);

void ig_forward_key(ig_key_forward_fn fn, void *a, void *b, void *c, void *d)
{
    if (fn) fn(a, b, c, d);
}

void ig_forward_touch(ig_touch_forward_fn fn, void *a, void *b, void *c,
                      void *d, void *e)
{
    if (fn) fn(a, b, c, d, e);
}

/* ------------------------------------------------------------- runtime ---- */

#if defined(__aarch64__) && !defined(ODJI_INPUT_TEST)

#include <pthread.h>
#include <dlfcn.h>

typedef void (*ew_process_fn)(void *, void *, void *, void *);
typedef void (*ew_touch_fn)(void *, void *, void *, void *, void *);

static volatile int g_run;
static pthread_t g_thread;
static volatile unsigned long g_suppressed;
static volatile unsigned long g_forwarded;
static volatile unsigned long g_key_calls;
static volatile unsigned long g_touch_calls;
static volatile int g_key_missing;
static volatile int g_touch_missing;
static ew_process_fn g_key_real;
static ew_touch_fn g_touch_real;

static void ig_log(const char *fmt, ...)
{
    char path[512];
    va_list ap;
    if (odji_state_path(path, sizeof path, IG_LOG) != 0) return;
    FILE *f = fopen(path, "a");
    if (!f) return;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static int ig_flag_on(void)
{
    char path[512];
    if (odji_state_path(path, sizeof path, IG_FLAG) != 0) return 0;
    return access(path, F_OK) == 0;
}

/* Resolve the next definition (the real libew_gls C function). Lazy because
 * libew_gls may not be mapped yet when this .so is preloaded. */
static ew_process_fn ig_resolve_key(void)
{
    if (!g_key_real) {
        g_key_real = (ew_process_fn)dlsym(RTLD_NEXT, "EwBspKeyEventProcess");
        g_key_missing = g_key_real ? 0 : 1;
    }
    return g_key_real;
}

static ew_touch_fn ig_resolve_touch(void)
{
    if (!g_touch_real) {
        g_touch_real = (ew_touch_fn)dlsym(RTLD_NEXT, "EwBspTouchEventProcess");
        g_touch_missing = g_touch_real ? 0 : 1;
    }
    return g_touch_real;
}

__attribute__((visibility("default")))
void EwBspKeyEventProcess(void *a, void *b, void *c, void *d)
{
    __atomic_add_fetch(&g_key_calls, 1, __ATOMIC_RELAXED);
    if (ig_should_suppress(ig_flag_on())) {
        __atomic_add_fetch(&g_suppressed, 1, __ATOMIC_RELAXED);
        return;
    }
    ew_process_fn f = ig_resolve_key();
    if (!f) return;
    __atomic_add_fetch(&g_forwarded, 1, __ATOMIC_RELAXED);
    ig_forward_key(f, a, b, c, d);
}

__attribute__((visibility("default")))
void EwBspTouchEventProcess(void *a, void *b, void *c, void *d, void *e)
{
    __atomic_add_fetch(&g_touch_calls, 1, __ATOMIC_RELAXED);
    if (ig_should_suppress(ig_flag_on())) {
        __atomic_add_fetch(&g_suppressed, 1, __ATOMIC_RELAXED);
        return;
    }
    ew_touch_fn f = ig_resolve_touch();
    if (!f) return;
    __atomic_add_fetch(&g_forwarded, 1, __ATOMIC_RELAXED);
    ig_forward_touch(f, a, b, c, d, e);
}

/* Export the native E420Z-loader name too, for completeness. */
__attribute__((visibility("default")))
void natartos_EwBspKeyEventProcess(void *a, void *b, void *c, void *d)
{
    EwBspKeyEventProcess(a, b, c, d);
}

static void ig_write_state(void)
{
    char path[512];
    if (odji_state_path(path, sizeof path, IG_STATE) != 0) return;
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "key_calls=%lu touch_calls=%lu suppressed=%lu forwarded=%lu "
               "key_real=%d touch_real=%d flag=%d\n",
            g_key_calls, g_touch_calls, g_suppressed, g_forwarded,
            g_key_missing ? 0 : 1, g_touch_missing ? 0 : 1, ig_flag_on());
    fclose(f);
}

static void *ig_worker(void *arg)
{
    (void)arg;
    for (;;) {
        ig_write_state();
        if (!g_run) break;
        usleep(1000 * 1000);
    }
    return NULL;
}

static int ig_start(void)
{
    if (g_run) return 0;
    g_run = 1;
    ig_log("init: PLT interposition");
    if (pthread_create(&g_thread, NULL, ig_worker, NULL) != 0) {
        ig_log("pthread_create failed");
        g_run = 0;
        return 1;
    }
    return 0;
}

static void ig_stop(void)
{
    if (!g_run) return;
    g_run = 0;
    pthread_join(g_thread, NULL);
    ig_log("exit");
}

static int mod_init(void) { return ig_start(); }
static void mod_exit(void) { ig_stop(); }

static int mod_register_menu(const char *label, odji_menu_cb cb, void *ud)
{
    (void)cb;
    (void)ud;
    ig_log("menu register requested (%s)", label ? label : "?");
    return 0;
}

static const odji_mod_t MOD = {
    .name = "input-guard",
    .version = "0.2.0",
    .api_version = ODJI_MOD_API_VERSION,
    .init = mod_init,
    .exit = mod_exit,
    .register_menu = mod_register_menu,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &MOD;
}

/* LD_PRELOAD constructor: start the state worker even before the loader's
 * odji_mod_entry() is called. The exported entry points above are available
 * to the dynamic linker from the moment this .so is mapped. */
__attribute__((constructor)) static void ig_ctor(void)
{
    ig_start();
}

ODJI_MOD_API_EXPORT int natartos_mod_init(void *(*loader_dlsym)(void *,
                                                               const char *))
{
    (void)loader_dlsym;
    ig_start();
    return 0;
}

#endif /* __aarch64__ && !ODJI_INPUT_TEST */