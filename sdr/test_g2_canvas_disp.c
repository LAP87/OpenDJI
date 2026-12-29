/*
 * test_g2_canvas_disp.c - host test of the static-scene row placement check
 * used by g2_canvas_mon (g2_canvas_disp.h).
 *
 * Build:  gcc -O2 -Wall -Wextra test_g2_canvas_disp.c -lm -o t && ./t
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "g2_canvas_disp.h"

static unsigned g_rng = 0x13579bdfu;
static unsigned rnd(void)
{
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}
/* Roughly Gaussian, sigma ~ 1. */
static double noise1(void)
{
    double s = 0.0;
    for (int i = 0; i < 6; i++) s += (double)(rnd() & 0xffffu) / 65535.0;
    return (s - 3.0) * 1.41421356;
}

static int g_scene[2][G2D_H + 160][G2D_BINS];

static void build_scenes(void)
{
    for (int v = 0; v < 2; v++) {
        for (int y = 0; y < G2D_H + 160; y++) {
            for (int b = 0; b < G2D_BINS; b++) {
                double a = 128.0 + 45.0 * sin(0.21 * y + 0.9 * b + 1.7 * v) +
                           30.0 * sin(0.047 * y * (1.0 + 0.11 * b) + v) +
                           22.0 * (((y * 7 + b * 13 + v * 5) % 23) / 22.0 - 0.5);
                if (a < 8.0) a = 8.0;
                if (a > 247.0) a = 247.0;
                g_scene[v][y][b] = (int)a;
            }
        }
    }
}

/* Source row shown at canvas row y; rows >= G2D_H + 80 never occur. */
typedef int (*rowmap_t)(int y);

static int g_map_from, g_map_shift, g_map_until;
static int map_identity(int y) { return y; }
static int map_suffix(int y)
{
    /* Rows from g_map_from on show the source g_map_shift rows further down;
     * past g_map_until the hole fill put the right rows back. */
    if (y >= g_map_from && y < g_map_until) return y + g_map_shift;
    return y;
}

static void feed(g2_disp_t *st, g2_disp_res_t *res, int scene, rowmap_t map, int bob,
                 double sigma, double gain_off, int garbage_from, int garbage_to)
{
    for (int y = 0; y < G2D_H; y++) {
        unsigned sums[G2D_BINS];
        int sy = map(y) + bob + 80;
        if (sy < 0) sy = 0;
        if (sy >= G2D_H + 160) sy = G2D_H + 159;
        for (int b = 0; b < G2D_BINS; b++) {
            double v = (scene < 0) ? 120.0 : (double)g_scene[scene][sy][b];
            if (y >= garbage_from && y < garbage_to) v = (double)(rnd() % 220u) + 16.0;
            v += gain_off + sigma * noise1();
            if (v < 0.0) v = 0.0;
            if (v > 255.0) v = 255.0;
            sums[b] = (unsigned)(v * G2D_BIN_PX + 0.5);
        }
        g2_disp_row(st, (unsigned)y, sums);
    }
    g2_disp_frame(st, res);
}

static int g_fail;
#define CHECK(cond, ...) do { \
    if (!(cond)) { printf("  FAIL: " __VA_ARGS__); printf("\n"); g_fail++; } \
} while (0)

int main(void)
{
    static g2_disp_t st;
    g2_disp_res_t r;
    build_scenes();

    printf("TEST 1: static scene with field bob and noise: no verdicts\n");
    g2_disp_reset(&st);
    int flagged = 0, primed = 0;
    unsigned valid_min = 99;
    for (int i = 0; i < 600; i++) {
        feed(&st, &r, 0, map_identity, i & 1, 4.0, 0.0, -1, -1);
        if (!r.primed) continue;
        primed++;
        flagged += (r.disp_blocks || r.corrupt_blocks) ? 1 : 0;
        if (r.valid_blocks < valid_min) valid_min = r.valid_blocks;
    }
    printf("  primed frames=%d flagged=%d valid_blocks(min)=%u of %d\n", primed, flagged,
           valid_min, G2D_NBLK);
    CHECK(primed == 600 - G2D_PRIME, "primed frames %d", primed);
    CHECK(flagged == 0, "%d clean frames flagged", flagged);
    CHECK(valid_min >= 10, "only %u blocks carry vertical detail", valid_min);

    printf("TEST 2: suffix drawn 31 field rows (46 canvas rows) too high\n");
    g_map_from = 120; g_map_shift = 46; g_map_until = G2D_H - 46;
    feed(&st, &r, 0, map_suffix, 0, 4.0, 0.0, -1, -1);
    printf("  disp_blocks=%u corrupt_blocks=%u first_row=%u shift=%d\n", r.disp_blocks,
           r.corrupt_blocks, r.first_row, r.shift);
    CHECK(r.disp_blocks >= 6, "displaced blocks %u", r.disp_blocks);
    CHECK(r.shift >= 45 && r.shift <= 47, "shift %d", r.shift);
    CHECK(r.first_row == 120, "first row %u", r.first_row);

    printf("TEST 3: the next clean frame is clean (reference not polluted)\n");
    feed(&st, &r, 0, map_identity, 1, 4.0, 0.0, -1, -1);
    CHECK(r.primed && !r.disp_blocks && !r.corrupt_blocks, "disp=%u corrupt=%u",
          r.disp_blocks, r.corrupt_blocks);

    printf("TEST 4: suffix three field rows (5 canvas rows) too high\n");
    g_map_from = 96; g_map_shift = 5; g_map_until = G2D_H;
    feed(&st, &r, 0, map_suffix, 0, 4.0, 0.0, -1, -1);
    printf("  disp_blocks=%u corrupt_blocks=%u first_row=%u shift=%d\n", r.disp_blocks,
           r.corrupt_blocks, r.first_row, r.shift);
    CHECK(r.disp_blocks >= 6, "displaced blocks %u", r.disp_blocks);
    CHECK(r.shift >= 4 && r.shift <= 6, "shift %d", r.shift);

    printf("TEST 5: suffix 20 field rows (30 canvas rows) too low\n");
    g_map_from = 144; g_map_shift = -30; g_map_until = G2D_H;
    feed(&st, &r, 0, map_suffix, 1, 4.0, 0.0, -1, -1);
    printf("  disp_blocks=%u corrupt_blocks=%u first_row=%u shift=%d\n", r.disp_blocks,
           r.corrupt_blocks, r.first_row, r.shift);
    CHECK(r.disp_blocks >= 6, "displaced blocks %u", r.disp_blocks);
    CHECK(r.shift >= -31 && r.shift <= -29, "shift %d", r.shift);

    printf("TEST 6: 72 garbage rows are corrupt, not displaced\n");
    feed(&st, &r, 0, map_identity, 0, 4.0, 0.0, 192, 264);
    printf("  disp_blocks=%u corrupt_blocks=%u\n", r.disp_blocks, r.corrupt_blocks);
    CHECK(r.corrupt_blocks >= 3 && r.disp_blocks == 0, "disp=%u corrupt=%u", r.disp_blocks,
          r.corrupt_blocks);

    printf("TEST 7: slow brightness drift is followed\n");
    flagged = 0;
    for (int i = 0; i < 400; i++) {
        feed(&st, &r, 0, map_identity, i & 1, 4.0, (double)i * 0.05, -1, -1);
        flagged += (r.disp_blocks || r.corrupt_blocks) ? 1 : 0;
    }
    printf("  flagged=%d of 400\n", flagged);
    CHECK(flagged == 0, "%d frames flagged during the drift", flagged);

    printf("TEST 8: the scene changes: flagged, then re-primed once\n");
    flagged = 0;
    int late_flagged = 0;
    const unsigned reprimes0 = st.reprimes;
    for (int i = 0; i < 160; i++) {
        feed(&st, &r, 1, map_identity, i & 1, 4.0, 20.0, -1, -1);
        const int f = (r.disp_blocks || r.corrupt_blocks) ? 1 : 0;
        flagged += f;
        if (i >= G2D_REPRIME + G2D_PRIME) late_flagged += f;
    }
    printf("  flagged=%d reprimes=%u late_flagged=%d\n", flagged, st.reprimes - reprimes0,
           late_flagged);
    CHECK(flagged == G2D_REPRIME, "flagged %d", flagged);
    CHECK(st.reprimes - reprimes0 == 1u, "reprimes %u", st.reprimes - reprimes0);
    CHECK(late_flagged == 0, "%d frames flagged after the re-prime", late_flagged);

    printf("TEST 9: a flat scene has no valid block and gives no verdict\n");
    g2_disp_reset(&st);
    flagged = 0;
    unsigned valid_max = 0;
    for (int i = 0; i < 120; i++) {
        feed(&st, &r, -1, map_identity, 0, 4.0, 0.0, -1, -1);
        flagged += (r.disp_blocks || r.corrupt_blocks) ? 1 : 0;
        if (r.primed && r.valid_blocks > valid_max) valid_max = r.valid_blocks;
    }
    printf("  flagged=%d valid_blocks(max)=%u\n", flagged, valid_max);
    CHECK(flagged == 0 && valid_max == 0, "flagged=%d valid=%u", flagged, valid_max);

    printf("TEST 10: heavier noise (sigma 9 per bin): no verdicts\n");
    g2_disp_reset(&st);
    flagged = 0;
    for (int i = 0; i < 1200; i++) {
        feed(&st, &r, 0, map_identity, i & 1, 9.0, 0.0, -1, -1);
        flagged += (r.disp_blocks || r.corrupt_blocks) ? 1 : 0;
    }
    g_map_from = 120; g_map_shift = 46; g_map_until = G2D_H - 46;
    feed(&st, &r, 0, map_suffix, 0, 9.0, 0.0, -1, -1);
    printf("  flagged=%d of 1200; displaced frame: disp_blocks=%u shift=%d\n", flagged,
           r.disp_blocks, r.shift);
    CHECK(flagged == 0, "%d noisy frames flagged", flagged);
    CHECK(r.disp_blocks >= 5 && r.shift >= 45 && r.shift <= 47, "disp=%u shift=%d",
          r.disp_blocks, r.shift);

    printf(g_fail ? "FAILED (%d)\n" : "ALL PASSED\n", g_fail);
    return g_fail ? 1 : 0;
}
