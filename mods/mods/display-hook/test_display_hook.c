/* Host test for the display-hook pass-through logic (x86-64, no device). */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define ODJI_DISPLAY_HOOK_TEST 1
#include "display_hook.c"

static int calls;
static void *last_h;
static int last_plane;
static void *last_buf;
static int blend_calls;
static void *blend_h;
static int blend_plane;
static dh_disp_blend_t blend_cfg;

static int fake_push(void *h, int plane, void *buf)
{
    calls++;
    last_h = h;
    last_plane = plane;
    last_buf = buf;
    return 42;
}

static int fake_blend(void *h, int8_t plane, const dh_disp_blend_t *cfg)
{
    blend_calls++;
    blend_h = h;
    blend_plane = plane;
    if (cfg) blend_cfg = *cfg;
    return 0;
}

int main(void)
{
    unsigned long n = 0;
    assert(dh_forward(NULL, (void *)1, 4, (void *)2, &n) == 0);
    assert(n == 1);

    n = 0;
    int r = dh_forward(fake_push, (void *)0xAA, 4, (void *)0xBB, &n);
    assert(r == 42 && n == 1 && calls == 1);
    assert(last_h == (void *)0xAA && last_plane == 4 && last_buf == (void *)0xBB);

    /* the exported interposition forwards through g_real and counts */
    g_real = fake_push;
    g_pushes = 0;
    assert(duss_hal_display_push_frame((void *)0xCC, 5, (void *)0xDD) == 42);
    assert(g_pushes == 1 && last_plane == 5 && last_h == (void *)0xCC);

    /* pre-push callback runs before the real push */
    static int pre_calls;
    void pre(void) { pre_calls++; }
    odji_display_hook_set_pre_push(pre);
    assert(duss_hal_display_push_frame((void *)0xEE, 6, (void *)0xFF) == 42);
    assert(pre_calls == 1 && g_pushes == 2 && last_plane == 6);
    odji_display_hook_set_pre_push(NULL);

    /* repush re-presents the captured arguments through the real function */
    static unsigned char real_buf[64];
    assert(duss_hal_display_push_frame((void *)0xEE, 6, real_buf) == 42);
    calls = 0;
    assert(odji_display_hook_repush() == 42);
    assert(calls == 1 && last_plane == 6 && last_h == (void *)0xEE);

    /* a buffer the media player already unmapped must not be re-pushed */
    assert(dh_addr_is_mapped(real_buf) == 1);
    assert(dh_addr_is_mapped((void *)0x1) == 0);
    assert(dh_addr_is_mapped(NULL) == 0);
    g_last_buf = (void *)0x1;      /* simulate a freed dmabuf */
    g_have_args = 1;
    calls = 0;
    assert(odji_display_hook_repush() == -1);
    assert(calls == 0 && g_have_args == 0);

    /* fullscreen flag: GRAP0 (plane 5) blending set transparent once, then
     * restored to stock per-pixel alpha when the flag disappears. */
    g_real = fake_push;
    g_blending_set = fake_blend;
    g_fullscreen_applied = 0;
    g_fullscreen_handle = NULL;
    g_test_fullscreen = 0;
    blend_calls = 0;
    calls = 0;
    assert(duss_hal_display_push_frame((void *)0x1234, 5, real_buf) == 42);
    assert(blend_calls == 0 && calls == 1); /* stock path untouched */

    g_test_fullscreen = 1;
    assert(duss_hal_display_push_frame((void *)0x1234, 5, real_buf) == 42);
    assert(blend_calls == 1 && calls == 2);
    assert(blend_h == (void *)0x1234 && blend_plane == 5);
    assert(sizeof(blend_cfg) == 24);
    assert(blend_cfg.enable == 1 && blend_cfg.glb_alpha_en == 1);
    assert(blend_cfg.glb_alpha_val == 0 && blend_cfg.alg == 0);
    assert(blend_cfg.order == 2 && blend_cfg.pos == 0);
    assert(blend_cfg.hoffset == 0 && blend_cfg.voffset == 0);

    /* repeated pushes with the same handle are idempotent */
    assert(duss_hal_display_push_frame((void *)0x1234, 4, real_buf) == 42);
    assert(blend_calls == 1 && calls == 3);
    /* push_direct applies a pending fullscreen state (e.g. VIDEO0 pushes) */
    g_fullscreen_applied = 0;
    g_fullscreen_handle = NULL;
    assert(odji_display_hook_push_direct(4, real_buf) == 42);
    assert(blend_calls == 2 && calls == 4);
    assert(blend_h == (void *)0x1234 && blend_plane == 5);

    g_test_fullscreen = 0;
    assert(duss_hal_display_push_frame((void *)0x1234, 5, real_buf) == 42);
    assert(blend_calls == 3 && calls == 5);
    assert(blend_cfg.enable == 1 && blend_cfg.glb_alpha_en == 0);
    assert(blend_cfg.glb_alpha_val == 255 && blend_cfg.order == 2);
    assert(duss_hal_display_push_frame((void *)0x1234, 5, real_buf) == 42);
    assert(blend_calls == 3 && calls == 6);

    g_test_fullscreen = 1;
    g_blending_set = NULL; /* missing symbol: log + keep stock fallback */
    blend_calls = 0;
    g_blend_retry_ticks = 0;
    g_blending_missing_logged = 0;
    assert(duss_hal_display_push_frame((void *)0x5678, 5, real_buf) == 42);
    assert(blend_calls == 0 && calls == 7);
    g_test_fullscreen = 0;
    g_blending_set = NULL;

    printf("test_display_hook: OK\n");
    return 0;
}
