/*
 * test_dvr_e2e.c — Host end-to-end test: synthetic FM-CVBS I/Q ->
 * fm_cvbs_demod_t -> DVR field sanitizer (dvr_au.h) -> drop-oldest ring
 * (dvr_ring.h) -> Annex-B / ftyp framing (dvr_mux.h).
 *
 * Original code (MIT). Exercises the full tap path per
 * findings/sdr/analog-dvr-design.md §6 with zero hardware required.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fm_cvbs_demod.h"
#include "dvr_ring.h"
#include "dvr_au.h"
#include "dvr_mux.h"

#define TWO_PI 6.28318530717958647692
#define TEST_FS 15360000u

static int g_fail;

#define CHECK(cond, msg) do {                                  \
    if (!(cond)) {                                             \
        printf("FAIL: %s (line %d)\n", (msg), __LINE__);       \
        g_fail++;                                              \
    }                                                          \
} while (0)

static odji_dvr_std_t map_std(cvbs_std_t s)
{
    if (s == CVBS_STD_NTSC) return ODJI_DVR_STD_NTSC;
    if (s == CVBS_STD_PAL)  return ODJI_DVR_STD_PAL;
    return ODJI_DVR_STD_UNKNOWN;
}

/* Generate clean FM-modulated CVBS fields (luma ramp + valid V-sync/H-sync). */
static int16_t *synth_clean_fm_iq(uint32_t fs, int n_fields, int pal, uint32_t *out_n)
{
    const double line_dur = pal ? (1.0 / 15625.0) : (1.0 / 15734.2657);
    const int lines_per_field = pal ? 312 : 262;
    const double field_lines = pal ? 312.5 : 262.5;
    const uint32_t total = (uint32_t)((double)n_fields * field_lines * line_dur * fs) + 2048u;

    int16_t *iq = (int16_t *)malloc((size_t)total * 2u * sizeof(int16_t));
    if (!iq) return NULL;

    const double amp = 9000.0;
    const double dev_hz = 4000000.0;
    double phase = 0.0;
    uint32_t n = 0;

    for (int fld = 0; fld < n_fields; fld++) {
        double base = (double)fld * field_lines;
        for (int line = 0; line < lines_per_field; line++) {
            double t0 = (base + (double)line) * line_dur;
            double t1 = (base + (double)line +
                         (line == lines_per_field - 1 ? 1.5 : 1.0)) * line_dur;
            uint32_t s0 = (uint32_t)(t0 * fs);
            uint32_t s1 = (uint32_t)(t1 * fs);
            if (s1 > total) s1 = total;

            for (uint32_t s = s0; s < s1; s++) {
                double t_us = ((double)s / (double)fs - t0) * 1e6;
                double cvbs = 0.286;
                if (line < 3) {
                    double half = t_us < 31.778 ? t_us : (t_us - 31.778);
                    cvbs = (half < 27.1) ? 0.0 : 0.286;
                } else if (line < 6) {
                    double half = t_us < 31.778 ? t_us : (t_us - 31.778);
                    cvbs = (half < 2.3) ? 0.0 : 0.286;
                } else if (t_us < 4.7) {
                    cvbs = 0.0;
                } else if (t_us >= 10.5 && t_us < 62.0) {
                    double frac = (t_us - 10.5) / 51.5;
                    cvbs = 0.286 + 0.714 * frac;
                }
                double freq = (cvbs - 0.5) * dev_hz;
                phase += TWO_PI * freq / (double)fs;
                if (phase > TWO_PI) phase -= TWO_PI;
                if (phase < -TWO_PI) phase += TWO_PI;
                iq[n * 2u]      = (int16_t)(amp * cos(phase));
                iq[n * 2u + 1u] = (int16_t)(amp * sin(phase));
                n++;
            }
        }
    }
    *out_n = n;
    return iq;
}

static void run_standard_test(int pal, const char *label)
{
    uint32_t n_samp = 0;
    int16_t *iq = synth_clean_fm_iq(TEST_FS, 7, pal, &n_samp);
    CHECK(iq != NULL, "allocate synthetic IQ");
    if (!iq) return;

    fm_cvbs_demod_t *d = (fm_cvbs_demod_t *)calloc(1, sizeof(*d));
    CHECK(d != NULL, "allocate demod");
    if (!d) { free(iq); return; }

    fm_cvbs_init(d, TEST_FS, 0);
    d->force_std = pal ? CVBS_STD_PAL : CVBS_STD_NTSC;

    odji_dvr_ring_t ring;
    odji_dvr_san_t san;
    odji_dvr_ring_init(&ring, 2u); /* small ring to exercise drop-oldest */
    odji_dvr_san_init(&san);

    uint32_t prev_fc = d->frames_completed;
    uint32_t chunk = 4096u;
    uint32_t completed_seen = 0u;
    int drained = 0;

    for (uint32_t off = 0u; off < n_samp; off += chunk) {
        uint32_t cnt = (off + chunk <= n_samp) ? chunk : (n_samp - off);
        fm_cvbs_process_i16(d, iq + (size_t)off * 2u, cnt);
        if (d->frames_completed != prev_fc) {
            prev_fc = d->frames_completed;
            completed_seen++;
            odji_dvr_std_t std = map_std(d->detected_std);
            uint32_t rows = d->height_last;
            if (odji_dvr_san_accept(&san, std, rows, prev_fc)) {
                int slot = odji_dvr_ring_put(&ring);
                CHECK(slot >= 0 && slot < 2, "ring slot in bounds");
            }
            /* Deliberately delay draining until 4 fields to force drop-oldest */
            if (san.recorded == 4u && !drained) {
                CHECK(ring.drops >= 2u, "delayed drain triggers drop-oldest");
                while (odji_dvr_ring_take(&ring) >= 0) {}
                drained = 1;
            }
        }
    }

    printf("%s: completed=%u recorded=%llu skipped=%llu puts=%llu drops=%llu std=%d h=%u\n",
           label, completed_seen,
           (unsigned long long)san.recorded, (unsigned long long)san.skipped,
           (unsigned long long)ring.puts, (unsigned long long)ring.drops,
           (int)d->detected_std, (unsigned)d->height_last);

    CHECK(completed_seen >= 5u, "demod produced multiple fields");
    CHECK(san.recorded >= 4u, "sanitizer accepted complete fields");
    CHECK(drained == 1, "ring overflow path exercised");

    /* Exercise synthetic short field and duplicate frame_id rejection */
    uint64_t rec_before = san.recorded;
    uint64_t skip_before = san.skipped;
    odji_dvr_std_t exp_std = pal ? ODJI_DVR_STD_PAL : ODJI_DVR_STD_NTSC;
    uint32_t exp_rows = odji_dvr_expected_rows(exp_std);
    CHECK(odji_dvr_san_accept(&san, exp_std, exp_rows - 1u, prev_fc + 1u) == 0,
          "reject short field");
    CHECK(odji_dvr_san_accept(&san, exp_std, exp_rows, prev_fc) == 0,
          "reject duplicate frame_id");
    CHECK(san.recorded == rec_before && san.skipped == skip_before + 2u,
          "rejection counters match");

    /* Verify SAR and Annex-B / ftyp framing */
    odji_dvr_sar_t sar = odji_dvr_sar(exp_std, 0);
    if (pal) {
        CHECK(sar.num == 3u && sar.den == 5u, "PAL 4:3 SAR = 3:5");
    } else {
        CHECK(sar.num == 1u && sar.den == 2u, "NTSC 4:3 SAR = 1:2");
    }

    uint8_t out[64];
    const uint8_t fake_nal[4] = { 0x65u, 0x88u, 0x84u, 0x01u };
    size_t n1 = odji_dvr_write_ftyp(out, sizeof out, "isom", 512u, "mp41");
    size_t n2 = odji_dvr_write_annexb_nal(out + n1, sizeof out - n1, fake_nal, sizeof fake_nal);
    CHECK(n1 == 20u && n2 == 8u, "ftyp + annexb framing sizes");
    CHECK(out[20] == 0x00u && out[21] == 0x00u && out[22] == 0x00u && out[23] == 0x01u,
          "annexb start code");

    /* Simulate retune gap: reset/declare gap and confirm no crash or spurious record */
    fm_cvbs_set_gap(d, 4096u);
    CHECK(d->frames_completed == prev_fc, "gap does not fabricate field");

    free(d);
    free(iq);
}

int main(void)
{
    run_standard_test(0, "NTSC");
    run_standard_test(1, "PAL");
    if (g_fail) {
        printf("dvr e2e host test: %d FAILED\n", g_fail);
        return 1;
    }
    printf("dvr e2e host test: ALL PASS\n");
    return 0;
}
