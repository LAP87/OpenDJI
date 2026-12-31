#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ODJI_G2_VIDEO0_TEST
#include "g2_video0.c"

static int clamp_ref(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint8_t g2v_y_bt709_scalar_ref(int r, int g, int b)
{
    return (uint8_t)clamp_ref(16 + ((47 * r + 157 * g + 16 * b + 128) >> 8), 16, 235);
}

static void g2v_uv_bt709_scalar_ref(int sr, int sg, int sb, uint8_t *cb, uint8_t *cr)
{
    *cb = (uint8_t)clamp_ref((131584 - 26 * sr - 86 * sg + 112 * sb) >> 10, 16, 240);
    *cr = (uint8_t)clamp_ref((131584 + 112 * sr - 102 * sg - 10 * sb) >> 10, 16, 240);
}

static uint32_t *alloc_src(void)
{
    uint32_t *src = calloc(ODJI_CANVAS_W * ODJI_CANVAS_H, sizeof(uint32_t));
    assert(src);
    return src;
}

static uint8_t *alloc_frame(uint32_t stride)
{
    size_t bytes = (size_t)stride * (G2V_OUT_H + G2V_OUT_H / 2u);
    uint8_t *p = malloc(bytes);
    assert(p);
    memset(p, 0xA5, bytes);
    return p;
}

static void test_argb_legacy(void)
{
    uint32_t *src = alloc_src();
    uint32_t *dst = calloc(G2V_OUT_W * G2V_OUT_H, sizeof(uint32_t));
    assert(dst);

    /* Place distinct pixels at corners and center (alpha=0 -> 0xFF forced) */
    src[0] = 0x00112233u;
    src[ODJI_CANVAS_W - 1] = 0x00445566u;
    src[(ODJI_CANVAS_H - 1) * ODJI_CANVAS_W + (ODJI_CANVAS_W - 1)] = 0x00AABBCCu;

    g2v_scale_3x_argb(dst, src);

    for (int dy = 0; dy < 3; dy++)
        for (int dx = 0; dx < 3; dx++)
            assert(dst[dy * G2V_OUT_W + dx] == 0xFF112233u);
    for (int dy = 0; dy < 3; dy++)
        for (int dx = 0; dx < 3; dx++)
            assert(dst[dy * G2V_OUT_W + (G2V_OUT_W - 3 + dx)] == 0xFF445566u);
    for (int dy = 0; dy < 3; dy++)
        for (int dx = 0; dx < 3; dx++)
            assert(dst[(G2V_OUT_H - 3 + dy) * G2V_OUT_W + (G2V_OUT_W - 3 + dx)] == 0xFFAABBCCu);

    free(src);
    free(dst);
}

static void fill_src_rows(uint32_t *src);

static void test_argb_rows(void)
{
    uint32_t *src = alloc_src();
    fill_src_rows(src);

    /* Full row range matches the legacy contiguous ARGB scaler exactly. */
    uint32_t *full = calloc((size_t)G2V_OUT_W * G2V_OUT_H, sizeof(uint32_t));
    uint32_t *part = malloc((size_t)G2V_OUT_W * G2V_OUT_H * sizeof(uint32_t));
    assert(full && part);
    memset(part, 0xA5, (size_t)G2V_OUT_W * G2V_OUT_H * sizeof(uint32_t));
    g2v_scale_3x_argb(full, src);
    g2v_scale_3x_argb_rows((uint8_t *)part, G2V_OUT_W, src, 0u, ODJI_CANVAS_H);
    assert(memcmp(full, part, (size_t)G2V_OUT_W * G2V_OUT_H * sizeof(uint32_t)) == 0);

    /* Arbitrary row range with padded stride: only the 3x rows of the range
     * and only the 1920 active pixels per row may change. */
    const uint32_t stride = 2048u;
    size_t words = (size_t)stride * G2V_OUT_H;
    uint32_t *pad = malloc(words * sizeof(uint32_t));
    assert(pad);
    memset(pad, 0xA5, words * sizeof(uint32_t));
    const uint32_t in0 = 47u, in1 = 169u;
    g2v_scale_3x_argb_rows((uint8_t *)pad, stride, src, in0, in1);
    for (uint32_t row = 0; row < G2V_OUT_H; row++) {
        const uint32_t *got = pad + (size_t)row * stride;
        const uint32_t active = row >= in0 * 3u && row < in1 * 3u;
        for (uint32_t x = 0; x < stride; x++) {
            uint32_t want = 0xA5A5A5A5u;
            if (active && x < G2V_OUT_W)
                want = full[(size_t)row * G2V_OUT_W + x];
            assert(got[x] == want);
        }
    }

    /* Empty/clamped ranges leave everything untouched. */
    memset(pad, 0x5A, words * sizeof(uint32_t));
    g2v_scale_3x_argb_rows((uint8_t *)pad, stride, src, 100u, 100u);
    g2v_scale_3x_argb_rows((uint8_t *)pad, stride, src, 360u, 400u);
    for (size_t i = 0; i < words; i++) assert(pad[i] == 0x5A5A5A5Au);

    free(pad);
    free(part);
    free(full);
    free(src);
}

static void test_half_black_guard(void)
{
    static odji_canvas_shm_t snap;
    const uint32_t bright = 0x00E0E0E0u;
    const uint32_t dark = 0x00000000u;
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) snap.pixels[i] = bright;
    /* Left half picture, right half black -> reject as transient half-black. */
    for (uint32_t y = 0; y < ODJI_CANVAS_H; y++)
        for (uint32_t x = 320; x < ODJI_CANVAS_W; x++)
            snap.pixels[y * ODJI_CANVAS_W + x] = dark;
    assert(g2v_field_half_black(&snap) == 1);

    /* Both halves dark is a real black scene, not a half-black field. */
    for (uint32_t y = 0; y < ODJI_CANVAS_H; y++)
        for (uint32_t x = 0; x < 320; x++)
            snap.pixels[y * ODJI_CANVAS_W + x] = dark;
    assert(g2v_field_half_black(&snap) == 0);

    /* Both halves bright is normal picture. */
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) snap.pixels[i] = bright;
    assert(g2v_field_half_black(&snap) == 0);

    /* Right half only ~80% black (below 90%) must not trigger. */
    for (uint32_t y = 4; y < ODJI_CANVAS_H; y += 4)
        for (uint32_t x = 324; x < 636; x += 8)
            if (((y / 4) % 5) != 0)
                snap.pixels[y * ODJI_CANVAS_W + x] = dark;
    assert(g2v_field_half_black(&snap) == 0);

    /* Left half mostly dark (<45% non-black) while right is black is not a
     * partial right-half decode; accept as scene content. */
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) snap.pixels[i] = dark;
    for (uint32_t y = 4; y < ODJI_CANVAS_H; y += 4)
        for (uint32_t x = 4; x < 316; x += 8)
            if ((y % 16) == 4)
                snap.pixels[y * ODJI_CANVAS_W + x] = bright;
    for (uint32_t y = 0; y < ODJI_CANVAS_H; y++)
        for (uint32_t x = 320; x < ODJI_CANVAS_W; x++)
            snap.pixels[y * ODJI_CANVAS_W + x] = dark;
    assert(g2v_field_half_black(&snap) == 0);
}

static void test_blend_cfg(void)
{
    assert(sizeof(g2v_disp_blend_t) == 24);
    g2v_disp_blend_t b = g2v_video0_blend_cfg();
    assert(b.enable == 1 && b.glb_alpha_en == 1 && b.glb_alpha_val == 255);
    assert(b.pre_blend == 0 && b.alg == 0 && b.order == 0 && b.pos == 0);
    assert(b.hoffset == 0 && b.voffset == 0);
}

static void expect_uniform(uint32_t color, uint8_t exp_y, uint8_t exp_cb, uint8_t exp_cr)
{
    uint32_t *src = alloc_src();
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) src[i] = color;
    const uint32_t stride = 1920u;
    uint8_t *frame = alloc_frame(stride);
    uint8_t *y = frame;
    uint8_t *uv = frame + (size_t)stride * G2V_OUT_H;

    g2v_scale_3x_nv12(y, uv, stride, stride, src);

    for (uint32_t row = 0; row < G2V_OUT_H; row++) {
        const uint8_t *r = y + (size_t)row * stride;
        for (uint32_t x = 0; x < G2V_OUT_W; x++) assert(r[x] == exp_y);
    }
    for (uint32_t row = 0; row < G2V_OUT_H / 2u; row++) {
        const uint8_t *r = uv + (size_t)row * stride;
        for (uint32_t x = 0; x < G2V_OUT_W / 2u; x++) {
            assert(r[2u * x] == exp_cb);
            assert(r[2u * x + 1u] == exp_cr);
        }
    }
    free(frame);
    free(src);
}

static void test_nv12_uniform_and_range(void)
{
    /* BT.709 limited range: black, white, primaries and range clamp. */
    expect_uniform(0x00000000u, 16, 128, 128);
    expect_uniform(0x00FFFFFFu, 235, 128, 128);
    expect_uniform(0x00FF0000u, 63, 102, 240);   /* red */
    expect_uniform(0x0000FF00u, 172, 42, 26);    /* green */
    expect_uniform(0x000000FFu, 32, 240, 118);   /* blue */

    /* Padded stride: active 1920 bytes written, padding stays untouched. */
    uint32_t *src = alloc_src();
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) src[i] = 0x00FFFFFFu;
    const uint32_t stride = 2048u;
    uint8_t *frame = alloc_frame(stride);
    uint8_t *y = frame;
    uint8_t *uv = frame + (size_t)stride * G2V_OUT_H;
    g2v_scale_3x_nv12(y, uv, stride, stride, src);
    for (uint32_t row = 0; row < G2V_OUT_H; row++) {
        const uint8_t *r = y + (size_t)row * stride;
        for (uint32_t x = 0; x < G2V_OUT_W; x++) assert(r[x] == 235);
        for (uint32_t x = G2V_OUT_W; x < stride; x++) assert(r[x] == 0xA5);
    }
    for (uint32_t row = 0; row < G2V_OUT_H / 2u; row++) {
        const uint8_t *r = uv + (size_t)row * stride;
        for (uint32_t x = 0; x < G2V_OUT_W; x++) assert(r[x] == 128);
        for (uint32_t x = G2V_OUT_W; x < stride; x++) assert(r[x] == 0xA5);
    }
    free(frame);

    /* Colour sweep: every Y in [16,235], Cb/Cr in [16,240]. */
    uint32_t rng = 0x12345678u;
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) {
        rng = rng * 1664525u + 1013904223u;
        src[i] = rng & 0x00FFFFFFu;
    }
    frame = alloc_frame(stride);
    y = frame;
    uv = frame + (size_t)stride * G2V_OUT_H;
    g2v_scale_3x_nv12(y, uv, stride, stride, src);
    for (uint32_t row = 0; row < G2V_OUT_H; row++) {
        const uint8_t *r = y + (size_t)row * stride;
        for (uint32_t x = 0; x < G2V_OUT_W; x++)
            assert(r[x] >= 16 && r[x] <= 235);
    }
    for (uint32_t row = 0; row < G2V_OUT_H / 2u; row++) {
        const uint8_t *r = uv + (size_t)row * stride;
        for (uint32_t x = 0; x < G2V_OUT_W; x++)
            assert(r[x] >= 16 && r[x] <= 240);
    }
    free(frame);
    free(src);
}

static void test_nv12_geometry(void)
{
    uint32_t *src = alloc_src();
    const uint32_t stride = 1920u;
    uint8_t *frame = alloc_frame(stride);
    uint8_t *y = frame;
    uint8_t *uv = frame + (size_t)stride * G2V_OUT_H;

    /* Luma 3x3 mapping at three corners and centre. */
    src[0] = 0x00FF0000u;                                   /* red, Y=63 */
    src[ODJI_CANVAS_W - 1] = 0x0000FF00u;                   /* green, Y=172 */
    src[(ODJI_CANVAS_H - 1) * ODJI_CANVAS_W + ODJI_CANVAS_W - 1] = 0x000000FFu; /* blue, Y=32 */
    src[180u * ODJI_CANVAS_W + 320u] = 0x00FFFFFFu;         /* white, Y=235 */
    g2v_scale_3x_nv12(y, uv, stride, stride, src);

    for (uint32_t rr = 0; rr < 3; rr++)
        for (uint32_t cc = 0; cc < 3; cc++) {
            assert(y[rr * stride + cc] == 63);
            assert(y[rr * stride + (G2V_OUT_W - 3u) + cc] == 172);
            assert(y[(G2V_OUT_H - 3u + rr) * stride + (G2V_OUT_W - 3u) + cc] == 32);
            assert(y[(540u + rr) * stride + 960u + cc] == 235);
        }

    /* Chroma 2x2 input block -> 3x3 output chroma samples. */
    for (uint32_t rr = 0; rr < 3; rr++) {
        const uint8_t *r = uv + (size_t)rr * stride;
        for (uint32_t k = 0; k < 3; k++) {
            assert(r[2u * k] == 122 && r[2u * k + 1u] == 156);
        }
        const uint8_t *rc = uv + (size_t)(270u + rr) * stride;
        for (uint32_t k = 0; k < 3; k++) {
            assert(rc[960u + 2u * k] == 128);       /* centre block: white+3black */
            assert(rc[960u + 2u * k + 1u] == 128);
        }
        const uint8_t *rb = uv + (size_t)((G2V_OUT_H / 2u - 3u) + rr) * stride;
        for (uint32_t k = 0; k < 3; k++) {
            assert(rb[2u * (960u - 3u + k)] == 156);
            assert(rb[2u * (960u - 3u + k) + 1u] == 126);
        }
    }
    (void)uv;

    /* Isolated 2x2 input block at input (2,2)-(3,3) -> output chroma rows
     * 3..5, chroma columns 3..5 (bytes 6..11), blue U=240,V=118. */
    free(frame);
    free(src);
    src = alloc_src();
    frame = alloc_frame(stride);
    y = frame;
    uv = frame + (size_t)stride * G2V_OUT_H;
    for (uint32_t dy = 0; dy < 2; dy++)
        for (uint32_t dx = 0; dx < 2; dx++)
            src[(2u + dy) * ODJI_CANVAS_W + 2u + dx] = 0x000000FFu;
    g2v_scale_3x_nv12(y, uv, stride, stride, src);

    for (uint32_t rr = 0; rr < 3; rr++) {
        const uint8_t *r3 = uv + (size_t)(3u + rr) * stride;
        for (uint32_t k = 0; k < 3; k++) {
            assert(r3[6u + 2u * k] == 240);
            assert(r3[6u + 2u * k + 1u] == 118);
        }
        const uint8_t *r2 = uv + (size_t)(2u) * stride;
        const uint8_t *r6 = uv + (size_t)(6u) * stride;
        for (uint32_t b = 6; b < 12; b++) {
            assert(r2[b] == 128);
            assert(r6[b] == 128);
        }
        const uint8_t *r3p = uv + (size_t)(3u + rr) * stride;
        for (uint32_t b = 0; b < 6; b++) assert(r3p[b] == 128);
        for (uint32_t b = 12; b < 18; b++) assert(r3p[b] == 128);
    }

    /* Every canvas row maps to three output rows and every 2-row block maps
     * to three chroma rows (covers NTSC 240 and PAL 288 rows already resampled
     * into the 360-row canvas). */
    free(frame);
    free(src);
    src = alloc_src();
    frame = alloc_frame(stride);
    y = frame;
    uv = frame + (size_t)stride * G2V_OUT_H;
    for (uint32_t row = 0; row < ODJI_CANVAS_H; row++) {
        uint32_t r = (row * 7u) & 0xffu;
        uint32_t g = (row * 13u + 40u) & 0xffu;
        uint32_t b = (row * 29u + 90u) & 0xffu;
        uint32_t px = (r << 16) | (g << 8) | b;
        for (uint32_t x = 0; x < ODJI_CANVAS_W; x++)
            src[row * ODJI_CANVAS_W + x] = px;
    }
    g2v_scale_3x_nv12(y, uv, stride, stride, src);
    for (uint32_t row = 0; row < ODJI_CANVAS_H; row++) {
        uint32_t r = (row * 7u) & 0xffu;
        uint32_t g = (row * 13u + 40u) & 0xffu;
        uint32_t b = (row * 29u + 90u) & 0xffu;
        uint8_t ey = g2v_y_bt709_scalar_ref(r, g, b);
        for (uint32_t sy = 0; sy < 3; sy++) {
            const uint8_t *rr = y + (size_t)(row * 3u + sy) * stride;
            for (uint32_t x = 0; x < G2V_OUT_W; x++) assert(rr[x] == ey);
        }
    }
    for (uint32_t block = 0; block < ODJI_CANVAS_H / 2u; block++) {
        uint32_t row0 = block * 2u;
        uint32_t row1 = row0 + 1u;
        int r = 2 * (int)((row0 * 7u) & 0xffu) + 2 * (int)((row1 * 7u) & 0xffu);
        int g = 2 * (int)((row0 * 13u + 40u) & 0xffu) +
                2 * (int)((row1 * 13u + 40u) & 0xffu);
        int b = 2 * (int)((row0 * 29u + 90u) & 0xffu) +
                2 * (int)((row1 * 29u + 90u) & 0xffu);
        uint8_t eu, ev;
        g2v_uv_bt709_scalar_ref(r, g, b, &eu, &ev);
        for (uint32_t sy = 0; sy < 3; sy++) {
            const uint8_t *rr = uv + (size_t)(block * 3u + sy) * stride;
            for (uint32_t x = 0; x < G2V_OUT_W; x += 2) {
                assert(rr[x] == eu && rr[x + 1u] == ev);
            }
        }
    }
    free(frame);
    free(src);
}

static void fill_src_rows(uint32_t *src)
{
    for (uint32_t row = 0; row < ODJI_CANVAS_H; row++) {
        uint32_t r = (row * 11u + 3u) & 0xffu;
        uint32_t g = (row * 23u + 7u) & 0xffu;
        uint32_t b = (row * 41u + 13u) & 0xffu;
        for (uint32_t x = 0; x < ODJI_CANVAS_W; x++)
            src[row * ODJI_CANVAS_W + x] =
                ((r + x) & 0xffu) << 16 | (((g + x * 3u) & 0xffu) << 8) |
                ((b + x * 7u) & 0xffu);
    }
}

static void expect_rows_match_full(const uint32_t *src, uint32_t in0, uint32_t in1,
                                   uint32_t stride)
{
    uint32_t *full = alloc_src();
    uint8_t *full_frame = alloc_frame(1920u);
    g2v_scale_3x_nv12(full_frame, full_frame + (size_t)1920u * G2V_OUT_H,
                      1920u, 1920u, src);
    uint8_t *part = alloc_frame(stride);
    memset(part, 0xA5, (size_t)stride * (G2V_OUT_H + G2V_OUT_H / 2u));
    /* Fill chroma plane sentinel with a different pattern so UV writes are visible. */
    uint8_t *py = part;
    uint8_t *puv = part + (size_t)stride * G2V_OUT_H;
    uint8_t *fy = full_frame;
    uint8_t *fuv = full_frame + (size_t)1920u * G2V_OUT_H;
    g2v_scale_3x_nv12_rows(py, puv, stride, stride, src, in0, in1);

    uint32_t r0 = in0 & ~1u;
    uint32_t r1 = (in1 == 0u || in1 <= in0) ? 0u : ((in1 + 1u) & ~1u);
    if (r0 >= ODJI_CANVAS_H) r0 = ODJI_CANVAS_H;
    if (r1 > ODJI_CANVAS_H) r1 = ODJI_CANVAS_H;
    uint32_t y0 = 3u * r0, y1 = 3u * r1;
    uint32_t c0 = 3u * (r0 / 2u), c1 = 3u * (r1 / 2u);
    for (uint32_t row = 0; row < G2V_OUT_H; row++) {
        for (uint32_t x = 0; x < stride; x++) {
            uint8_t got = py[(size_t)row * stride + x];
            uint8_t want = (row >= y0 && row < y1 && x < 1920u)
                               ? fy[(size_t)row * 1920u + x] : 0xA5u;
            assert(got == want);
        }
    }
    for (uint32_t row = 0; row < G2V_OUT_H / 2u; row++) {
        for (uint32_t x = 0; x < stride; x++) {
            uint8_t got = puv[(size_t)row * stride + x];
            uint8_t want = (row >= c0 && row < c1 && x < 1920u)
                               ? fuv[(size_t)row * 1920u + x] : 0xA5u;
            assert(got == want);
        }
    }
    free(part);
    free(full_frame);
    free(full);
}

static void test_nv12_rows(void)
{
    uint32_t *src = alloc_src();
    fill_src_rows(src);
    expect_rows_match_full(src, 0u, ODJI_CANVAS_H, 1920u);
    expect_rows_match_full(src, 47u, 169u, 1920u);   /* odd -> even expansion */
    expect_rows_match_full(src, 0u, 1u, 1920u);      /* top pair */
    expect_rows_match_full(src, 359u, 360u, 2048u);  /* bottom pair, padded */
    expect_rows_match_full(src, 180u, 226u, 2048u);  /* mid band, padded */
    /* Empty/clamped ranges must leave every byte untouched. */
    uint8_t *frame = alloc_frame(1920u);
    memset(frame, 0x5A, (size_t)1920u * (G2V_OUT_H + G2V_OUT_H / 2u));
    g2v_scale_3x_nv12_rows(frame, frame + (size_t)1920u * G2V_OUT_H,
                           1920u, 1920u, src, 100u, 100u);
    g2v_scale_3x_nv12_rows(frame, frame + (size_t)1920u * G2V_OUT_H,
                           1920u, 1920u, src, 360u, 400u);
    for (size_t i = 0; i < (size_t)1920u * (G2V_OUT_H + G2V_OUT_H / 2u); i++)
        assert(frame[i] == 0x5A);
    free(frame);
    free(src);
}

#if defined(__aarch64__)
/* Compare every byte, including row padding and the end guards. Exercise
 * all 8^4 combinations of RGB cube corners in a 2x2 cell, then random data. */
static void test_wide_nv12(uint32_t ys, uint32_t us)
{
    uint32_t *src = alloc_src();
    uint32_t rng = 0x63287abc;
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) {
        rng = rng * 1664525u + 1013904223u;
        src[i] = rng;
    }
    for (uint32_t n = 0; n < 4096; n++) {
        uint32_t i = (n / 320) * 2 * ODJI_CANVAS_W + (n % 320) * 2;
        for (unsigned k = 0; k < 4; k++) {
            uint32_t rgb = n >> (3 * k);
            src[i + (k & 1) + (k >> 1) * ODJI_CANVAS_W] =
                ((rgb & 1) ? 0xff0000u : 0) | ((rgb & 2) ? 0xff00u : 0) |
                ((rgb & 4) ? 0xffu : 0);
        }
    }
    size_t off = ys * G2V_OUT_H + 64u;
    size_t size = off + us * (G2V_OUT_H / 2u) + 64u;
    uint8_t *old = malloc(size), *wide = malloc(size);
    assert(old && wide);
    memset(old, 0xA5, size);
    memset(wide, 0xA5, size);
    g2v_scale_3x_nv12(old, old + off, ys, us, src);
    g2v_scale_wide(wide, wide + off, ys, us, src);
    assert(memcmp(old, wide, size) == 0);
    free(wide);
    free(old);
    free(src);
}

static void test_wide_nv12_rows(uint32_t ys, uint32_t us)
{
    uint32_t *src = alloc_src();
    uint32_t rng = 0x91e10da5u;
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) {
        rng = rng * 1664525u + 1013904223u;
        src[i] = rng;
    }
    size_t off = ys * G2V_OUT_H + 64u;
    size_t size = off + us * (G2V_OUT_H / 2u) + 64u;
    uint8_t *old = malloc(size), *wide = malloc(size);
    assert(old && wide);
    const uint32_t ranges[][2] = {
        {0u, ODJI_CANVAS_H}, {47u, 169u}, {0u, 1u}, {359u, 360u},
        {180u, 226u}, {24u, 72u}, {288u, 360u}, {100u, 100u},
        {360u, 400u}
    };
    for (size_t ri = 0; ri < sizeof ranges / sizeof ranges[0]; ri++) {
        uint32_t r0 = ranges[ri][0], r1 = ranges[ri][1];
        memset(old, 0xA5, size);
        memset(wide, 0xA5, size);
        g2v_scale_3x_nv12_rows(old, old + off, ys, us, src, r0, r1);
        g2v_scale_wide_rows(wide, wide + off, ys, us, src, r0, r1);
        assert(memcmp(old, wide, size) == 0);
    }
    free(wide);
    free(old);
    free(src);
}
#endif

static void test_merge_and_ledger(void)
{
    static uint32_t shadow[ODJI_CANVAS_PIXELS];
    static uint32_t stage[ODJI_CANVAS_STRIP_MAX_ROWS * ODJI_CANVAS_W];
    uint64_t pair[G2V_PAIR_ROWS];
    for (uint32_t i = 0; i < ODJI_CANVAS_PIXELS; i++) shadow[i] = 0xff111111u;
    for (uint32_t i = 0; i < ODJI_CANVAS_STRIP_MAX_ROWS * ODJI_CANVAS_W; i++)
        stage[i] = 0xff222222u;
    for (uint32_t k = 0; k < G2V_PAIR_ROWS; k++) pair[k] = 1u;
    uint64_t gen = 1u;
    odji_canvas_strip_band_t d;
    memset(&d, 0, sizeof d);
    d.row0 = 45u;
    d.row1 = 90u;
    /* Cover bits 1, 2 and 10..20 and 44. */
    d.coverage[0] = (1u << 1) | (1u << 2) | 0x001ffc00u | (1u << 12);
    /* bit 20 is in coverage[0] via 0x001ffc00; set bit 44 in coverage[1]. */
    d.coverage[1] = (1u << (44u - 32u));
    int copied = g2v_merge_strip_band(shadow, pair, &gen, &d, stage);
    assert(copied == 14);
    assert(gen == 2u);
    for (uint32_t y = 0; y < ODJI_CANVAS_H; y++) {
        uint32_t bit = (y >= d.row0 && y < d.row1) ? (y - d.row0) : 999u;
        int covered = (bit < 128u) &&
            (d.coverage[bit >> 5] & (1u << (bit & 31u)));
        uint32_t want = covered ? 0xff222222u : 0xff111111u;
        for (uint32_t x = 0; x < ODJI_CANVAS_W; x += 97)
            assert(shadow[y * ODJI_CANVAS_W + x] == want);
        if (y >= 44u && y < 90u) {
            /* rows 44..45 map to pair 22; 46..89 to pairs 23..44 */
            uint32_t pidx = y >> 1;
            if (covered) assert(pair[pidx] == 2u);
        }
    }
    /* Pair 22 starts on uncovered row 45; pair 24 starts on uncovered row 48. */
    assert(pair[22] == 1u);
    assert(pair[23] == 2u);
    assert(pair[24] == 1u);
    /* Invalid descriptors are rejected. */
    assert(g2v_merge_strip_band(shadow, pair, &gen, &d, stage) >= 0); /* repeat allowed */
    d.row0 = d.row1 = 10u;
    assert(g2v_merge_strip_band(shadow, pair, &gen, &d, stage) == -1);
    d.row0 = 300u; d.row1 = 400u;
    assert(g2v_merge_strip_band(shadow, pair, &gen, &d, stage) == -1);
    d.row0 = 0u; d.row1 = ODJI_CANVAS_STRIP_MAX_ROWS + 1u;
    assert(g2v_merge_strip_band(shadow, pair, &gen, &d, stage) == -1);

    /* Ledger dirty-run catch-up across two buffers. */
    uint64_t master[G2V_PAIR_ROWS], b0[G2V_PAIR_ROWS], b1[G2V_PAIR_ROWS];
    for (uint32_t k = 0; k < G2V_PAIR_ROWS; k++)
        master[k] = b0[k] = b1[k] = 5u;
    master[10] = master[11] = master[12] = 9u;
    master[100] = 9u;
    master[179] = 9u;
    uint32_t k0 = 0, k1 = 0;
    assert(g2v_ledger_next_dirty(b0, master, 0, &k0, &k1) == 1);
    assert(k0 == 10 && k1 == 13);
    assert(g2v_ledger_next_dirty(b0, master, k1, &k0, &k1) == 1);
    assert(k0 == 100 && k1 == 101);
    assert(g2v_ledger_next_dirty(b0, master, k1, &k0, &k1) == 1);
    assert(k0 == 179 && k1 == 180);
    assert(g2v_ledger_next_dirty(b0, master, k1, &k0, &k1) == 0);
    /* Catch b0 up; b1 still catches up independently. */
    memcpy(b0, master, sizeof b0);
    assert(g2v_ledger_next_dirty(b0, master, 0, &k0, &k1) == 0);
    assert(g2v_ledger_next_dirty(b1, master, 0, &k0, &k1) == 1);
    assert(k0 == 10 && k1 == 13);
}

static void test_panel_pacing_helpers(void)
{
    /* G2 native timing is 237.6 MHz / (2135 x 1112) = 100.079 Hz -> 9992 us. */
    assert(g2v_period_est_us(0) == 9992u);
    assert(g2v_period_est_us(7000) == 9992u);
    assert(g2v_period_est_us(9992) == 9992u);
    assert(g2v_period_est_us(30000) == 9992u);
    uint64_t last = 1000000ULL;
    uint32_t period = 9992u, lead = 2000u, guard = 1000u;
    /* Commit window is [last+period-guard-lead, last+period-guard). */
    uint64_t deadline = last + period - guard;
    assert(!g2v_pace_ready(last + 1000ULL, last, period, lead, guard));
    assert(!g2v_pace_ready(deadline - lead - 1ULL, last, period, lead, guard));
    assert(g2v_pace_ready(deadline - lead, last, period, lead, guard));
    assert(g2v_pace_ready(deadline - 1ULL, last, period, lead, guard));
    assert(!g2v_pace_ready(deadline, last, period, lead, guard));
    assert(!g2v_pace_ready(last + period - 1ULL, last, period, lead, guard));
    assert(!g2v_pace_ready(last + period, last, period, lead, guard));
    /* No timing data or stale callback falls back to immediate push. */
    assert(g2v_pace_ready(123ULL, 0ULL, period, lead, guard));
    assert(g2v_pace_ready(last + 200000ULL, last, period, lead, guard));
    assert(g2v_pace_ready(last + 1000ULL, last, period, 0u, guard));
    /* Lead+guard longer than period clamps lead to fit before the deadline. */
    uint32_t big_lead = period;
    uint32_t half = period / 2u;
    uint64_t start = last + period - guard - (half - guard);
    assert(g2v_pace_ready(start, last, period, big_lead, guard));
    assert(!g2v_pace_ready(start - 1ULL, last, period, big_lead, guard));
}

static void test_period_tracking(void)
{
    /* First plausible interval seeds the average; implausible ones never do. */
    assert(g2v_period_track(0u, 0u, 3000u) == 0u);
    assert(g2v_period_track(0u, 0u, 40000u) == 0u);
    uint32_t q = g2v_period_track(0u, 0u, 9992u);
    assert((q >> 4) == 9992u);
    /* Jitter is averaged, not followed. */
    uint32_t prev = 9992u;
    for (int i = 0; i < 64; i++) {
        uint32_t dt = (i & 1) ? 10042u : 9942u;
        q = g2v_period_track(q, prev, dt);
        prev = dt;
    }
    assert((q >> 4) > 9960u && (q >> 4) < 10024u);
    /* One missed callback (a doubled interval) leaves the average alone. */
    uint32_t before = q;
    q = g2v_period_track(q, prev, 19984u);
    assert(q == before);
    q = g2v_period_track(q, 19984u, 9992u);
    assert((q >> 4) > 9960u && (q >> 4) < 10024u);
    /* A panel-mode change is followed on the second matching interval.  The
     * lifetime mean used before needed about as long as the earlier runtime. */
    q = g2v_period_track(q, 9992u, 16685u);
    assert((q >> 4) < 10024u);
    q = g2v_period_track(q, 16685u, 16687u);
    assert((q >> 4) == 16687u);
    prev = 16687u;
    for (int i = 0; i < 32; i++) {
        q = g2v_period_track(q, prev, 16685u);
        prev = 16685u;
    }
    assert((q >> 4) >= 16684u && (q >> 4) <= 16686u);
    /* ... and back again. */
    q = g2v_period_track(q, 16685u, 9992u);
    q = g2v_period_track(q, 9992u, 9993u);
    assert((q >> 4) == 9993u);
    assert(g2v_period_est_us(q >> 4) == 9993u);

    /* Wait from a push to the vsync that shows it. */
    assert(g2v_latch_wait_us(0u, 0u, 500u) == 0u);
    assert(g2v_latch_wait_us(1000u, 16685u, 500u) == 15685u);
    assert(g2v_latch_wait_us(16184u, 16685u, 500u) == 501u);
    /* Inside the last 500 us the frame misses this vsync. */
    assert(g2v_latch_wait_us(16185u, 16685u, 500u) == 500u + 16685u);
    assert(g2v_latch_wait_us(16684u, 16685u, 500u) == 1u + 16685u);
    /* A stale callback time folds back into one period. */
    assert(g2v_latch_wait_us(16685u + 1000u, 16685u, 500u) == 15685u);
}

int main(void)
{
    test_argb_legacy();
    test_argb_rows();
    test_half_black_guard();
    test_blend_cfg();
    test_nv12_uniform_and_range();
    test_nv12_geometry();
    test_nv12_rows();
#if defined(__aarch64__)
    test_wide_nv12(1920u, 1920u);
    test_wide_nv12(2048u, 2048u);
    test_wide_nv12(2048u, 2304u);
    test_wide_nv12_rows(1920u, 1920u);
    test_wide_nv12_rows(2048u, 2048u);
    test_wide_nv12_rows(2048u, 2304u);
    puts("test_g2_video0: wide NEON full-frame/row-range NV12 byte comparison PASS");
#endif
    test_merge_and_ledger();
    test_panel_pacing_helpers();
    test_period_tracking();
    printf("test_g2_video0: PASS (ARGB legacy/row-range scaler + half-black "
           "guard + NV12 helper geometry/range + row-range strips + ledgers + "
           "pacing)\n");
    return 0;
}
