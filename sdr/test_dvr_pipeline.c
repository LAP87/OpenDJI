/*
 * test_dvr_pipeline.c — host tests for CVBS torn-line guard, quality/aspect
 * helpers, and end-to-end field tap into dvr_au + dvr_ring.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dvr_au.h"
#include "dvr_ring.h"
#include "fm_cvbs_demod.h"

static int g_fails = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        g_fails++; \
    } \
} while (0)

static void fill_ntsc_line(fm_cvbs_demod_t *d, int len, float luma_ire,
                           float burst_amp, float chroma_amp)
{
    const float fs = (float)d->sample_rate_hz;
    const float us = fs * 1e-6f;
    const float w_sc = 2.0f * 3.14159265358979f * 3579545.0f / fs;
    if (len > 2048) len = 2048;
    for (int i = 0; i < len; i++) {
        float t_us = (float)i / us;
        float v;
        if (t_us < 4.7f) {
            v = -0.286f; /* sync tip */
        } else if (t_us < 9.4f) {
            v = 0.0f; /* blanking */
            if (t_us >= 5.3f && t_us < 7.8f && burst_amp > 0.0f) {
                v += burst_amp * sinf(w_sc * (float)i);
            }
        } else {
            v = luma_ire;
            if (chroma_amp > 0.0f) {
                v += chroma_amp * cosf(w_sc * (float)i);
            }
        }
        d->line_buf[i] = v;
    }
    d->line_len = len;
}

static double row_mae(const uint32_t *a, const uint32_t *b)
{
    double sum = 0.0;
    for (int x = 0; x < CVBS_OUT_W; x++) {
        int ar = (int)((a[x] >> 16) & 0xff), br = (int)((b[x] >> 16) & 0xff);
        int ag = (int)((a[x] >> 8) & 0xff),  bg = (int)((b[x] >> 8) & 0xff);
        int ab = (int)(a[x] & 0xff),         bb = (int)(b[x] & 0xff);
        sum += fabs((double)(ar - br)) + fabs((double)(ag - bg)) + fabs((double)(ab - bb));
    }
    return sum / (3.0 * CVBS_OUT_W);
}

static void test_torn_line_guard(void)
{
    fm_cvbs_demod_t d;
    fm_cvbs_init(&d, 15360000u, 0);
    fm_cvbs_set_std(&d, CVBS_STD_NTSC);
    d.hsync_locked = 1;
    d.line_unplaced = 0;
    d.sync_level = -0.286f;
    d.white_level = 0.714f;
    d.sync_height_avg = 0.286f;
    d.level_init = 200.0f;

    /* Run 1: guard OFF — truncated row 120 renders directly and leaves corrupted pixels. */
    fm_cvbs_set_torn_line_guard(&d, 0);
    for (int y = 118; y <= 122; y++) {
        d.cur_line = d.first_active + y;
        if (y == 120) {
            fill_ntsc_line(&d, 300, 0.05f, 0.0f, 0.0f); /* truncated + dark torn row */
        } else {
            fill_ntsc_line(&d, 976, 0.65f, 0.0f, 0.0f);
        }
        fm_cvbs_decode_line_test(&d);
    }
    CHECK(d.torn_lines_dropped == 0u, "guard off drops nothing");
    CHECK(d.row_written[120] == 1u, "guard off writes torn row");
    double err_off = row_mae(&d.fb[120 * CVBS_OUT_W], &d.fb[119 * CVBS_OUT_W]);
    CHECK(err_off > 50.0, "guard off leaves visible torn error");

    /* Run 2: guard ON — truncated row 120 is dropped, then interpolated cleanly from neighbors. */
    memset(d.row_written, 0, sizeof(d.row_written));
    memset(d.row_blank, 0, sizeof(d.row_blank));
    d.torn_lines_dropped = 0u;
    fm_cvbs_set_torn_line_guard(&d, 1);
    for (int y = 118; y <= 122; y++) {
        d.cur_line = d.first_active + y;
        if (y == 120) {
            fill_ntsc_line(&d, 300, 0.05f, 0.0f, 0.0f);
        } else {
            fill_ntsc_line(&d, 976, 0.65f, 0.0f, 0.0f);
        }
        fm_cvbs_decode_line_test(&d);
    }
    CHECK(d.torn_lines_dropped == 1u, "guard on drops truncated row");
    CHECK(d.row_written[120] == 0u, "guard on leaves row 120 unwritten");

    /* Also test extreme sync height rejection on row 121 (sync_h ~0.01 vs avg 0.286). */
    d.cur_line = d.first_active + 121;
    fill_ntsc_line(&d, 976, 0.65f, 0.0f, 0.0f);
    for (int i = 0; i < 80; i++) d.line_buf[i] = 0.0f; /* collapse sync tip */
    fm_cvbs_decode_line_test(&d);
    CHECK(d.torn_lines_dropped == 2u, "guard on drops collapsed sync-height row");

    /* Re-render clean row 121, fill rest, then interpolate row 120. */
    d.cur_line = d.first_active + 121;
    fill_ntsc_line(&d, 976, 0.65f, 0.0f, 0.0f);
    fm_cvbs_decode_line_test(&d);
    fm_cvbs_interp_test(&d);
    double err_on = row_mae(&d.fb[120 * CVBS_OUT_W], &d.fb[119 * CVBS_OUT_W]);
    CHECK(err_on < 2.0, "guard on + interpolation matches neighbors");
}

static void test_quality_and_aspect(void)
{
    fm_cvbs_demod_t d;
    fm_cvbs_init(&d, 15360000u, 1);
    fm_cvbs_set_std(&d, CVBS_STD_NTSC);
    d.out_h = 240;
    d.hsync_locked = 1;
    d.line_unplaced = 0;
    d.sync_level = -0.286f;
    d.white_level = 0.714f;
    d.sync_height_avg = 0.286f;
    d.level_init = 200.0f;
    d.est_snr_db = 25.0f;

    /* FAST B/W mode produces pure gray (R == G == B). */
    fm_cvbs_set_quality_mode(&d, 1);
    CHECK(d.enable_color == 0, "FAST B/W clears enable_color");
    d.cur_line = d.first_active + 40;
    fill_ntsc_line(&d, 976, 0.45f, 0.20f, 0.25f);
    fm_cvbs_decode_line_test(&d);
    uint32_t px_bw = d.fb[40 * CVBS_OUT_W + 320];
    CHECK(((px_bw >> 16) & 0xff) == ((px_bw >> 8) & 0xff) &&
          ((px_bw >> 8) & 0xff) == (px_bw & 0xff), "FAST B/W pixel is grayscale");

    /* QUALITY COLOR mode restores color decoding. */
    fm_cvbs_set_quality_mode(&d, 0);
    CHECK(d.enable_color == 1, "QUALITY COLOR sets enable_color");
    for (int i = 0; i < 6; i++) {
        d.cur_line = d.first_active + 40 + i;
        fill_ntsc_line(&d, 976, 0.45f, 0.20f, 0.25f);
        fm_cvbs_decode_line_test(&d);
    }
    int saw_chroma = 0;
    for (int x = 100; x < 540; x++) {
        uint32_t p = d.fb[45 * CVBS_OUT_W + x];
        int r = (int)((p >> 16) & 0xff);
        int g = (int)((p >> 8) & 0xff);
        int b = (int)(p & 0xff);
        if (r != g || g != b) { saw_chroma = 1; break; }
    }
    CHECK(saw_chroma == 1, "QUALITY COLOR produces chroma");

    /* Aspect blit tests: build distinct top/middle/bottom bands. */
    for (int y = 0; y < 240; y++) {
        uint32_t c = (y < 30 || y >= 210) ? 0xffff0000u : 0xff00ff00u;
        for (int x = 0; x < CVBS_OUT_W; x++) d.fb[y * CVBS_OUT_W + x] = c;
    }

    static uint32_t c_ref[640 * 360];
    static uint32_t c_169[640 * 360];
    static uint32_t c_43[640 * 360];
    static uint32_t c_zoom[640 * 360];

    fm_cvbs_blit_640x360(&d, c_ref, 640);
    fm_cvbs_blit_640x360_aspect(&d, c_169, 640, 1);
    CHECK(memcmp(c_ref, c_169, sizeof(c_ref)) == 0, "aspect 16:9 matches default blit");

    fm_cvbs_blit_640x360_aspect(&d, c_43, 640, 0);
    CHECK(c_43[180 * 640 + 0] == 0xff000000u && c_43[180 * 640 + 79] == 0xff000000u,
          "4:3 left pillar black");
    CHECK(c_43[180 * 640 + 560] == 0xff000000u && c_43[180 * 640 + 639] == 0xff000000u,
          "4:3 right pillar black");
    CHECK(c_43[180 * 640 + 320] == 0xff00ff00u, "4:3 center green");

    fm_cvbs_blit_640x360_aspect(&d, c_zoom, 640, 2);
    /* ZOOM crops y=[30..210), so top and bottom red bands are cropped out. */
    CHECK(c_zoom[0 * 640 + 320] == 0xff00ff00u && c_zoom[359 * 640 + 320] == 0xff00ff00u,
          "ZOOM crops red top/bottom bands");
}

static void test_end_to_end_tap(void)
{
    odji_dvr_au_tracker_t tr;
    odji_dvr_ring_t ring;
    odji_dvr_au_tracker_init(&tr);
    odji_dvr_ring_init(&ring, 4u);

    uint32_t slot = 0;
    int dropped = 0;
    uint32_t seq_in_ring[4] = { 0 };

    /* Feed 6 clean fields + 1 dropout/interpolated field (skipped!). */
    for (uint32_t i = 0; i < 7u; i++) {
        uint16_t interp = (i == 2u) ? 1u : 0u;
        uint16_t valid  = (i == 2u) ? 239u : 240u;
        int rec = odji_dvr_au_tracker_step(&tr, 1, i + 1u, (uint8_t)(i & 1u),
                                           240u, valid, 0u, interp, 0u);
        if (rec) {
            CHECK(odji_dvr_ring_put(&ring, &slot, &dropped) == 1, "tap put ok");
            seq_in_ring[slot] = i + 1u;
        }
    }
    CHECK(tr.recorded == 6u, "tap recorded 6 clean fields");
    CHECK(tr.skipped == 1u, "tap skipped 1 interpolated field");
    CHECK(ring.dropped == 2u, "ring dropped 2 oldest fields");
    CHECK(odji_dvr_ring_count(&ring) == 4u, "ring holds last 4");

    /* Oldest surviving seqs must be 4, 5, 6, 7. */
    const uint32_t want[4] = { 4u, 5u, 6u, 7u };
    for (int i = 0; i < 4; i++) {
        CHECK(odji_dvr_ring_take(&ring, &slot) == 1, "tap take ok");
        CHECK(seq_in_ring[slot] == want[i], "tap survives newest 4 fields");
    }
}

int main(void)
{
    test_torn_line_guard();
    test_quality_and_aspect();
    test_end_to_end_tap();
    if (g_fails) {
        fprintf(stderr, "test_dvr_pipeline: %d FAILURE(S)\n", g_fails);
        return 1;
    }
    printf("dvr_pipeline host test: ALL PASS\n");
    return 0;
}
