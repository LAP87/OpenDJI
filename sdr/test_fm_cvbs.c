/*
 * test_fm_cvbs.c — Host testbench & synthetic 5.8 GHz FPV VTX I/Q generator
 * for fm_cvbs_demod.{c,h}.
 *
 * Synthesizes realistic NTSC composite baseband (H-sync, V-sync broad pulses,
 * 3.579545 MHz color burst, SMPTE color bars, grayscale ramp, FPV OSD reticle),
 * FM-modulates it to 15.36 MSPS / 7.68 MSPS signed int16 I/Q with intentional
 * +180 kHz LO frequency offset, +/-35% multipath fading, and AWGN noise, then
 * benchmarks our real-time C demodulator and writes a 4-panel visual proof PPM.
 *
 * Environment:
 *   ODJI_DUMP_IQ16=<path>  write the FM-modulated int16 I/Q (replay / external TX)
 *   ODJI_DUMP_CVBS=<path>  write the composite baseband, int16 (drive any analog TX)
 *   ODJI_DUMP_PHASE=<path> write the FM-S8 phase bytes (AP8 route replay)
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
#include <unistd.h>

#include "fm_cvbs_demod.h"
#include "fm_s8_ap.h"
#include "rx_diversity.h"
#include "canvas_shm.h"
#include "canvas_strip_pub.h"

#define TWO_PI 6.28318530717958647692

/* Existing synthetic fixtures are unfiltered composite sources and assert the
 * historical baseline (no Rec.405-1 de-emphasis, legacy absolute clicker).
 * The live demodulator defaults to DEEMPH_AUTO + DESPIKER_NEIGHBOR, so every
 * legacy fixture opts out explicitly here. */
static void test_demod_init(fm_cvbs_demod_t *d, uint32_t fs, int color)
{
    fm_cvbs_init(d, fs, color);
    fm_cvbs_set_deemph(d, CVBS_DEEMPH_OFF);
    fm_cvbs_set_despiker(d, CVBS_DESPIKER_LEGACY);
}

/* Deterministic xorshift32 PRNG + Box-Muller Gaussian noise */
static uint32_t g_rng = 0x13572468u;

/* Optional composite-baseband dump: the same signal an external TX would radiate.
 * int16, one sample per composite sample, 0.0 composite maps to -32768..32767 range. */
static FILE *g_cvbs_dump = NULL;
static inline void dump_cvbs(double cvbs)
{
    int16_t w = (int16_t)((cvbs - 0.5) * 2.0 * 32767.0);
    fwrite(&w, sizeof(w), 1, g_cvbs_dump);
}
static inline float rand_uniform(void)
{
    uint32_t x = g_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_rng = x;
    return (float)(x & 0x00ffffffu) / (float)0x01000000u;
}

static float rand_gauss(void)
{
    float u1 = rand_uniform();
    float u2 = rand_uniform();
    if (u1 < 1e-6f) u1 = 1e-6f;
    return sqrtf(-2.0f * logf(u1)) * cosf((float)TWO_PI * u2);
}

/* Simple 5x7 uppercase glyphs for synthetic FPV OSD overlay */
static uint8_t glyph_row(char c, int r)
{
    if (r < 0 || r >= 7) return 0;
    switch (c) {
    case 'O': { static const uint8_t g[7]={0x0e,0x11,0x11,0x11,0x11,0x11,0x0e}; return g[r]; }
    case 'D': { static const uint8_t g[7]={0x1e,0x11,0x11,0x11,0x11,0x11,0x1e}; return g[r]; }
    case 'J': { static const uint8_t g[7]={0x07,0x02,0x02,0x02,0x12,0x12,0x0c}; return g[r]; }
    case 'I': { static const uint8_t g[7]={0x0e,0x04,0x04,0x04,0x04,0x04,0x0e}; return g[r]; }
    case 'A': { static const uint8_t g[7]={0x0e,0x11,0x11,0x1f,0x11,0x11,0x11}; return g[r]; }
    case 'N': { static const uint8_t g[7]={0x11,0x19,0x15,0x13,0x11,0x11,0x11}; return g[r]; }
    case 'L': { static const uint8_t g[7]={0x10,0x10,0x10,0x10,0x10,0x10,0x1f}; return g[r]; }
    case 'G': { static const uint8_t g[7]={0x0e,0x11,0x10,0x17,0x11,0x11,0x0e}; return g[r]; }
    case 'R': { static const uint8_t g[7]={0x1e,0x11,0x11,0x1e,0x14,0x12,0x11}; return g[r]; }
    case 'V': { static const uint8_t g[7]={0x11,0x11,0x11,0x11,0x11,0x0a,0x04}; return g[r]; }
    case '1': { static const uint8_t g[7]={0x04,0x0c,0x04,0x04,0x04,0x04,0x0e}; return g[r]; }
    case '5': { static const uint8_t g[7]={0x1f,0x10,0x1e,0x01,0x01,0x11,0x0e}; return g[r]; }
    case '6': { static const uint8_t g[7]={0x0e,0x10,0x1e,0x11,0x11,0x11,0x0e}; return g[r]; }
    case '8': { static const uint8_t g[7]={0x0e,0x11,0x11,0x0e,0x11,0x11,0x0e}; return g[r]; }
    case '.': { static const uint8_t g[7]={0x00,0x00,0x00,0x00,0x00,0x0c,0x0c}; return g[r]; }
    default: return 0;
    }
}

static void draw_osd_text(uint32_t *img, int w, int h, int x0, int y0, const char *s, int scale)
{
    for (int ci = 0; s[ci]; ci++) {
        for (int r = 0; r < 7; r++) {
            uint8_t bits = glyph_row(s[ci], r);
            for (int c = 0; c < 5; c++) {
                if ((bits >> (4 - c)) & 1) {
                    for (int sy = 0; sy < scale; sy++) {
                        for (int sx = 0; sx < scale; sx++) {
                            int px = x0 + ci * 6 * scale + c * scale + sx;
                            int py = y0 + r * scale + sy;
                            if (px >= 1 && px < w - 1 && py >= 1 && py < h - 1) {
                                /* Black drop shadow + crisp white FPV OSD foreground */
                                img[(py + 1) * w + (px + 1)] = 0xff000000u;
                                img[py * w + px] = 0xffffffffu;
                            }
                        }
                    }
                }
            }
        }
    }
}

/* Build 640x240 SMPTE color bars + grayscale ramp + FPV OSD reference image */
static void make_ref_image(uint32_t *img)
{
    static const uint32_t bars[8] = {
        0xffebebeb, /* 92% White */
        0xffebeb10, /* Yellow */
        0xff10ebeb, /* Cyan */
        0xff10eb10, /* Green */
        0xffeb10eb, /* Magenta */
        0xffeb1010, /* Red */
        0xff1010eb, /* Blue */
        0xff101010  /* Black */
    };

    for (int y = 0; y < 240; y++) {
        for (int x = 0; x < 640; x++) {
            uint32_t c;
            if (y < 148) {
                c = bars[(x * 8) / 640];
            } else if (y < 192) {
                int g = (x * 255) / 639;
                c = 0xff000000u | ((uint32_t)g << 16) | ((uint32_t)g << 8) | (uint32_t)g;
            } else {
                /* Dark HUD band with checkerboard patch */
                int blk = ((x / 16) ^ (y / 8)) & 1;
                c = (x > 460 && x < 620 && y > 198 && y < 232)
                        ? (blk ? 0xffe0e0e0u : 0xff202020u)
                        : 0xff182028u;
            }
            img[y * 640 + x] = c;
        }
    }

    /* Center FPV artificial horizon & crosshair */
    for (int x = 240; x <= 400; x++) {
        if (x < 306 || x > 334) {
            img[120 * 640 + x] = 0xffffffffu;
            img[121 * 640 + x] = 0xff000000u;
        }
    }
    for (int y = 104; y <= 136; y++) {
        if (y < 115 || y > 125) {
            img[y * 640 + 320] = 0xffffffffu;
            img[y * 640 + 321] = 0xff000000u;
        }
    }
    draw_osd_text(img, 640, 240, 24, 206, "ODJI ANALOG R1 5658", 2);
    draw_osd_text(img, 640, 240, 320, 206, "15.8V", 2);
}

/* Synthesize `n_fields` of FM-modulated NTSC or PAL I/Q (int16 interleaved).
 * burst_scale attenuates the whole subcarrier band (burst + active chroma), modelling
 * a radio chain that rolls off it.  interlaced alternates 262.5-line fields and a
 * one-line source offset.  pal selects 625i/50 with a swinging burst. */
static int16_t *synthesize_fm_iq_std(const uint32_t *ref_img, uint32_t fs,
                                     int n_fields, float snr_db, float lo_off_hz,
                                     float dev_hz, int fading, float burst_scale,
                                     int interlaced, int pal, uint32_t *out_count)
{
    const double line_dur = pal ? (1.0 / 15625.0) : (1.0 / 15734.2657);
    const double fsc      = pal ? 4433618.75 : 3579545.45;
    const int lines_per_field = pal ? 312 : 262;
    const double field_lines = pal ? 312.5 : (interlaced ? 262.5 : 262.0);
    const int active_h = pal ? 288 : 240;
    const double first_active = pal ? 23.0 : 20.0;
    const double act_start = pal ? 10.5 : 9.6;
    const double act_end   = pal ? 62.5 : 62.0;
    const double act_dur   = act_end - act_start;
    const uint32_t total_samples =
        (uint32_t)((double)n_fields * field_lines * line_dur * fs) + 2048u;

    int16_t *iq = (int16_t *)malloc((size_t)total_samples * 2u * sizeof(int16_t));
    if (!iq) return NULL;

    /* Signal amplitude ~ 9000 (comfortable headroom in int16), noise sigma from SNR */
    const double sig_amp = 9000.0;
    const double noise_sigma = sig_amp / pow(10.0, (double)snr_db / 20.0) * 0.70710678;

    double phase = 0.0;
    uint32_t n = 0;

    for (int fld = 0; fld < n_fields; fld++) {
        double base = (double)fld * field_lines;
        for (int line = 0; line < lines_per_field; line++) {
            double t0 = (base + (double)line) * line_dur;
            double t1 = (base + (double)line +
                         (((interlaced || pal) && line == lines_per_field - 1) ? 1.5 : 1.0)) * line_dur;
            uint32_t s0 = (uint32_t)(t0 * fs);
            uint32_t s1 = (uint32_t)(t1 * fs);
            if (s1 > total_samples) s1 = total_samples;

            int active_y = (int)((double)line - first_active +
                                 ((interlaced && (fld & 1)) ? 1 : 0));
            int odd_line = (line & 1);

            for (uint32_t s = s0; s < s1; s++) {
                double t_abs = (double)s / (double)fs;
                double t_us  = (t_abs - t0) * 1e6;
                double cvbs  = 0.286; /* blanking = 0.286 (40 IRE above sync tip) */

                if (line < 3) {
                    /* Vertical sync broad pulses (27.3 us low, 4.5 us high, twice per line) */
                    double half = t_us < 31.778 ? t_us : (t_us - 31.778);
                    cvbs = (half < 27.1) ? 0.0 : 0.286;
                } else if (line < 6) {
                    /* Equalizing pulses */
                    double half = t_us < 31.778 ? t_us : (t_us - 31.778);
                    cvbs = (half < 2.3) ? 0.0 : 0.286;
                } else {
                    if (t_us < 4.7) {
                        cvbs = 0.0; /* H-sync tip */
                    } else if (t_us >= 5.3 && t_us < 7.8) {
                        /* NTSC burst at 180 deg; PAL swings the burst +-45 deg per line */
                        double ph_b = TWO_PI * fsc * (t_us * 1e-6);
                        if (pal) ph_b += TWO_PI * (odd_line ? 45.0 : -45.0) / 360.0;
                        cvbs = 0.286 - 0.143 * burst_scale * cos(ph_b);
                    } else if (t_us >= act_start && t_us < act_end &&
                               active_y >= 0 && active_y < active_h) {
                        int px = (int)(((t_us - act_start) / act_dur) * 640.0);
                        if (px < 0) px = 0;
                        if (px >= 640) px = 639;
                        uint32_t argb = ref_img[active_y * 640 + px];
                        double r = ((argb >> 16) & 0xff) / 255.0;
                        double g = ((argb >>  8) & 0xff) / 255.0;
                        double b = ((argb >>  0) & 0xff) / 255.0;
                        double Y =  0.299 * r + 0.587 * g + 0.114 * b;
                        double U = -0.14713 * r - 0.28886 * g + 0.436 * b;
                        double V =  0.615 * r - 0.51499 * g - 0.10001 * b;
                        double ph_c = TWO_PI * fsc * (t_us * 1e-6);
                        /* PAL flips V on the same lines where the burst swings. */
                        double chroma = (pal && odd_line)
                                            ? (U * cos(ph_c) + V * sin(ph_c))
                                            : (U * cos(ph_c) - V * sin(ph_c));
                        cvbs = 0.286 + 0.714 * (Y + burst_scale * chroma);
                    }
                }

                if (g_cvbs_dump) dump_cvbs(cvbs);

                /* Map composite [0.0 .. 1.0] -> FM deviation [-dev_hz .. +dev_hz] + LO offset */
                double inst_freq = (double)lo_off_hz + (cvbs - 0.5) * 2.0 * (double)dev_hz;
                phase += TWO_PI * inst_freq / (double)fs;
                if (phase > TWO_PI)  phase -= TWO_PI;
                if (phase < -TWO_PI) phase += TWO_PI;

                /* Optional multipath envelope fading (+/-35% @ 190 Hz) */
                double amp = sig_amp;
                if (fading) {
                    amp *= (1.0 + 0.35 * sin(TWO_PI * 190.0 * t_abs));
                }

                double si = amp * cos(phase) + noise_sigma * (double)rand_gauss();
                double sq = amp * sin(phase) + noise_sigma * (double)rand_gauss();
                if (si >  32767.0) si =  32767.0;
                if (si < -32768.0) si = -32768.0;
                if (sq >  32767.0) sq =  32767.0;
                if (sq < -32768.0) sq = -32768.0;
                iq[2u * s]     = (int16_t)si;
                iq[2u * s + 1] = (int16_t)sq;
                n = s + 1;
            }
        }
    }

    *out_count = n;
    return iq;
}

static int16_t *synthesize_ntsc_fm_iq_opt(const uint32_t *ref_img, uint32_t fs,
                                          int n_fields, float snr_db, float lo_off_hz,
                                          float dev_hz, int fading, float burst_scale,
                                          int interlaced, uint32_t *out_count)
{
    return synthesize_fm_iq_std(ref_img, fs, n_fields, snr_db, lo_off_hz, dev_hz,
                                fading, burst_scale, interlaced, 0, out_count);
}

static int16_t *synthesize_pal_fm_iq(const uint32_t *ref_img, uint32_t fs,
                                     int n_fields, float snr_db, float lo_off_hz,
                                     float dev_hz, int fading, uint32_t *out_count)
{
    return synthesize_fm_iq_std(ref_img, fs, n_fields, snr_db, lo_off_hz, dev_hz,
                                fading, 1.0f, 0, 1, out_count);
}

static int16_t *synthesize_ntsc_fm_iq(const uint32_t *ref_img, uint32_t fs,
                                      int n_fields, float snr_db, float lo_off_hz,
                                      float dev_hz, int fading, uint32_t *out_count)
{
    return synthesize_ntsc_fm_iq_opt(ref_img, fs, n_fields, snr_db, lo_off_hz,
                                     dev_hz, fading, 1.0f, 0, out_count);
}

/* Synthetic moving vertical bars + moving horizontal marker + per-field top
 * stripe.  Used by the rolling-strip publication test so consecutive fields
 * differ spatially and no field can silently reuse another field's rows. */
static int16_t *synthesize_fm_iq_vary(int n_fields, int pal, float snr_db,
                                      uint32_t *out_count)
{
    const uint32_t fs = 15360000u;
    const double line_dur = pal ? (1.0 / 15625.0) : (1.0 / 15734.2657);
    const double fsc = pal ? 4433618.75 : 3579545.45;
    const int lines_per_field = pal ? 312 : 262;
    const double field_lines = pal ? 312.5 : 262.0;
    const int active_h = pal ? 288 : 240;
    const double first_active = pal ? 23.0 : 20.0;
    const double act_start = pal ? 10.5 : 9.6;
    const double act_end = pal ? 62.5 : 62.0;
    const double act_dur = act_end - act_start;
    const uint32_t total_samples =
        (uint32_t)((double)n_fields * field_lines * line_dur * fs) + 2048u;
    int16_t *iq = (int16_t *)malloc((size_t)total_samples * 2u * sizeof(int16_t));
    if (!iq) return NULL;
    const double sig_amp = 9000.0;
    const double noise_sigma = sig_amp / pow(10.0, (double)snr_db / 20.0) * 0.70710678;
    static const double bars[8] = { 0.06, 0.20, 0.34, 0.48, 0.62, 0.76, 0.90, 0.14 };
    double phase = 0.0;
    uint32_t n = 0;
    for (int fld = 0; fld < n_fields; fld++) {
        double base = (double)fld * field_lines;
        for (int line = 0; line < lines_per_field; line++) {
            double t0 = (base + (double)line) * line_dur;
            double t1 = (base + (double)line +
                         ((pal && line == lines_per_field - 1) ? 1.5 : 1.0)) * line_dur;
            uint32_t s0 = (uint32_t)(t0 * fs);
            uint32_t s1 = (uint32_t)(t1 * fs);
            if (s1 > total_samples) s1 = total_samples;
            int active_y = (int)((double)line - first_active);
            int odd_line = (line & 1);
            for (uint32_t sp = s0; sp < s1; sp++) {
                double t_abs = (double)sp / (double)fs;
                double t_us = (t_abs - t0) * 1e6;
                double cvbs = 0.286;
                if (line < 3) {
                    double half = t_us < 31.778 ? t_us : (t_us - 31.778);
                    cvbs = (half < 27.1) ? 0.0 : 0.286;
                } else if (line < 6) {
                    double half = t_us < 31.778 ? t_us : (t_us - 31.778);
                    cvbs = (half < 2.3) ? 0.0 : 0.286;
                } else if (t_us < 4.7) {
                    cvbs = 0.0;
                } else if (t_us >= 5.3 && t_us < 7.8) {
                    double ph_b = TWO_PI * fsc * (t_us * 1e-6);
                    if (pal) ph_b += TWO_PI * (odd_line ? 45.0 : -45.0) / 360.0;
                    cvbs = 0.286 - 0.143 * cos(ph_b);
                } else if (t_us >= act_start && t_us < act_end &&
                           active_y >= 0 && active_y < active_h) {
                    int px = (int)(((t_us - act_start) / act_dur) * 640.0);
                    if (px < 0) px = 0;
                    if (px >= 640) px = 639;
                    double Y = bars[((px + fld * 67) / 80) % 8];
                    if (active_y < 12)
                        Y = 0.08 + 0.10 * (double)(fld % 8);
                    if (active_y == 20 + (fld % 4) * 45)
                        Y = 0.98;
                    cvbs = 0.286 + 0.714 * Y;
                }
                double inst_freq = (cvbs - 0.5) * 2.0 * 4000000.0;
                phase += TWO_PI * inst_freq / (double)fs;
                if (phase > TWO_PI) phase -= TWO_PI;
                if (phase < -TWO_PI) phase += TWO_PI;
                double si = sig_amp * cos(phase) + noise_sigma * (double)rand_gauss();
                double sq = sig_amp * sin(phase) + noise_sigma * (double)rand_gauss();
                if (si > 32767.0) si = 32767.0;
                if (si < -32768.0) si = -32768.0;
                if (sq > 32767.0) sq = 32767.0;
                if (sq < -32768.0) sq = -32768.0;
                iq[2u * sp] = (int16_t)si;
                iq[2u * sp + 1u] = (int16_t)sq;
                n = sp + 1;
            }
        }
    }
    *out_count = n;
    return iq;
}

/* Convert synthetic int16 I/Q to AP FM-S8 phase bytes (127 codes == pi). */
static int8_t *iq_to_fm_s8(const int16_t *iq, uint32_t n)
{
    int8_t *ph = (int8_t *)malloc(n ? n : 1u);
    if (!ph || n == 0) return ph;
    int16_t pi = iq[0], pq = iq[1];
    ph[0] = 0;
    for (uint32_t k = 1; k < n; k++) {
        int16_t ci = iq[2u * k], cq = iq[2u * k + 1u];
        ph[k] = odji_fm_s8_phase(pi, pq, ci, cq);
        pi = ci;
        pq = cq;
    }
    return ph;
}

/* Convert synthetic int16 I/Q to int8 I/Q (HOST8 route). */
static int8_t *iq16_to_i8(const int16_t *iq, uint32_t n, int shift)
{
    int8_t *out = (int8_t *)malloc(n ? 2u * n : 1u);
    if (!out || n == 0) return out;
    for (uint32_t k = 0; k < 2u * n; k++) {
        int32_t v = (int32_t)iq[k] >> shift;
        if (v > 127) v = 127;
        if (v < -128) v = -128;
        out[k] = (int8_t)v;
    }
    return out;
}

static double compute_luma_psnr_h(const uint32_t *ref, const uint32_t *got, int h)
{
    double mse = 0.0;
    int cnt = 0;
    /* Evaluate inner crop [10..h-10] x [20..620] to exclude 1-2 px edge blanking */
    for (int y = 10; y < h - 10; y++) {
        for (int x = 20; x < 620; x++) {
            uint32_t a = ref[y * 640 + x];
            uint32_t b = got[y * 640 + x];
            double ya = 0.299 * ((a >> 16) & 0xff) + 0.587 * ((a >> 8) & 0xff) + 0.114 * (a & 0xff);
            double yb = 0.299 * ((b >> 16) & 0xff) + 0.587 * ((b >> 8) & 0xff) + 0.114 * (b & 0xff);
            double d = ya - yb;
            mse += d * d;
            cnt++;
        }
    }
    mse /= (double)cnt;
    if (mse < 1e-6) return 99.0;
    return 10.0 * log10((255.0 * 255.0) / mse);
}

static double compute_luma_psnr(const uint32_t *ref, const uint32_t *got)
{
    return compute_luma_psnr_h(ref, got, 240);
}

static void pixel_uv(uint32_t c, double *u, double *v)
{
    double r = ((c >> 16) & 0xff) / 255.0;
    double g = ((c >>  8) & 0xff) / 255.0;
    double b = ( c        & 0xff) / 255.0;
    *u = -0.14713 * r - 0.28886 * g + 0.436 * b;
    *v =  0.61500 * r - 0.51499 * g - 0.10001 * b;
}

/* Mean |dU| + |dV| over the colour-bar area: how far the decoded chroma is from the reference. */
static double compute_chroma_mae(const uint32_t *ref, const uint32_t *got)
{
    double acc = 0.0;
    int cnt = 0;
    for (int y = 10; y < 140; y += 2) {
        for (int x = 20; x < 620; x += 3) {
            double ur, vr, ug, vg;
            pixel_uv(ref[y * 640 + x], &ur, &vr);
            pixel_uv(got[y * 640 + x], &ug, &vg);
            acc += fabs(ur - ug) + fabs(vr - vg);
            cnt++;
        }
    }
    return cnt ? acc / (double)cnt : 0.0;
}

/* Mean |U| + |V|: near zero means a grey (colour-killed) picture. */
static double compute_chroma_energy(const uint32_t *img)
{
    double acc = 0.0;
    int cnt = 0;
    for (int y = 10; y < 140; y += 2) {
        for (int x = 20; x < 620; x += 3) {
            double u, v;
            pixel_uv(img[y * 640 + x], &u, &v);
            acc += fabs(u) + fabs(v);
            cnt++;
        }
    }
    return cnt ? acc / (double)cnt : 0.0;
}

static void save_quad_ppm(const char *path,
                          const uint32_t *p00, const uint32_t *p01,
                          const uint32_t *p10, const uint32_t *p11)
{
    const int W = 1280, H = 480;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    uint8_t row[1280 * 3];
    for (int y = 0; y < H; y++) {
        const uint32_t *left  = (y < 240) ? &p00[y * 640] : &p10[(y - 240) * 640];
        const uint32_t *right = (y < 240) ? &p01[y * 640] : &p11[(y - 240) * 640];
        for (int x = 0; x < 640; x++) {
            uint32_t c0 = left[x];
            uint32_t c1 = right[x];
            row[x * 3 + 0] = (c0 >> 16) & 0xff;
            row[x * 3 + 1] = (c0 >>  8) & 0xff;
            row[x * 3 + 2] = (c0 >>  0) & 0xff;
            row[(x + 640) * 3 + 0] = (c1 >> 16) & 0xff;
            row[(x + 640) * 3 + 1] = (c1 >>  8) & 0xff;
            row[(x + 640) * 3 + 2] = (c1 >>  0) & 0xff;
        }
        fwrite(row, 1, sizeof(row), f);
    }
    fclose(f);
}

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec * 1e-6;
}

/* Degradation sweep: the published "where does colour let go, where does luma
 * hold" curve.  Runs NTSC 15.36 MSPS at 30..0 dB in 1 dB steps and writes one
 * CSV row per point.  Enabled by ODJI_SWEEP_CSV=<path>; no hardware needed. */
static int run_sweep(const char *csv_path)
{
    static uint32_t ref[640 * 240];
    make_ref_image(ref);
    FILE *f = fopen(csv_path, "w");
    if (!f) return 1;
    fprintf(f, "snr_db,psnr_luma,chroma_mae,color_locked,chroma_gain,est_snr_db,chroma_stage,hsync\n");
    for (int snr = 30; snr >= 0; snr--) {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref, 15360000u, 3, (float)snr, 0.0f,
                                            4000000.0f, 0, &nsamp);
        if (!iq) break;
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        fm_cvbs_process_i16(&d, iq, nsamp);
        double psnr = compute_luma_psnr(ref, d.fb);
        double mae = compute_chroma_mae(ref, d.fb);
        fprintf(f, "%d,%.2f,%.3f,%d,%.2f,%.1f,%d,%u\n",
                snr, psnr, mae, d.color_locked, d.chroma_gain,
                d.est_snr_db, d.chroma_stage, d.hsync_count);
        free(iq);
    }
    fclose(f);
    printf("sweep written: %s (NTSC 15.36 MSPS, 30..0 dB, no fading)\n", csv_path);
    return 0;
}

/* Offline only: inject a level step before a model 12-bit converter. A second
 * coherent lane sees the same step with 24 dB attenuation and 90° phase shift.
 * Pick phase differences, not IQ words, so lane swaps don't add phase jumps. */
static int16_t adc12(double x)
{
    return x >= 2047 ? 2047 : x <= -2048 ? -2048 : (int16_t)lrint(x);
}

/* Per-lane DC of a 2x2 frame, matching what the daemon removes before the
 * demodulator so a lane switch cannot inject a DC step. */
static void frame_dc(const int16_t *lanes, uint32_t n, int32_t dc[4])
{
    int64_t s[4] = {0, 0, 0, 0};
    for (uint32_t k = 0; k < n; k++)
        for (int w = 0; w < 4; w++)
            s[w] += lanes[4u * k + (uint32_t)w];
    for (int w = 0; w < 4; w++)
        dc[w] = (int32_t)(s[w] / (int64_t)n);
}

static unsigned count_clips_i16(const int16_t *iq, uint32_t n)
{
    unsigned c = 0;
    for (uint32_t k = 0; k < n; k++)
        if (iq[2u * k] >= 2047 || iq[2u * k] <= -2048 ||
            iq[2u * k + 1u] >= 2047 || iq[2u * k + 1u] <= -2048)
            c++;
    return c;
}

static unsigned count_lane_clips(const int16_t *lanes, uint32_t n, int lane)
{
    unsigned c = 0;
    for (uint32_t k = 0; k < n; k++) {
        int16_t i = lanes[4u * k + 2u * (uint32_t)lane + 0u];
        int16_t q = lanes[4u * k + 2u * (uint32_t)lane + 1u];
        if (i >= 2047 || i <= -2048 || q >= 2047 || q <= -2048) c++;
    }
    return c;
}

static int run_transients(void)
{
    enum { FS = 15360000, BLOCK = 256 };
    enum { CLEAN, SINGLE, NORMALIZED, DIVERSITY, SILENT, BOTH_CLIP };
    static uint32_t ref[640 * 288];
    static fm_cvbs_demod_t d, clean;
    static const int durations[] = { 0, 200, 2000, 10000 };
    static const char *names[] = { "single", "normalized", "diversity", "silent_backup", "both_clip" };
    int failures = 0;
    make_ref_image(ref);
    for (int y = 240; y < 288; ++y)
        memcpy(ref + 640*y, ref + 640*(y-240), 640*sizeof(*ref));
    puts("standard,step_db,us,mode,primary_clips,selected_clips,backup_blocks,hsync_delta,affected_rows,psnr_db");
    for (int pal = 0; pal <= 1; ++pal) {
        int h = pal ? 288 : 240;
        uint32_t n;
        g_rng = 0x13572468u;
        int16_t *iq = synthesize_fm_iq_std(ref, FS, 3, 30, 0, 4000000, 0, 1, 0, pal, &n);
        int8_t *phase = malloc(n);
        if (!iq || !phase) { free(iq); free(phase); return 1; }
        /* Inject into the active region of the last field, after acquisition. */
        uint32_t begin = n - (pal ? 307200u : 255768u) + FS / 250;
        for (unsigned t = 0; t < sizeof(durations)/sizeof(*durations); ++t) {
            uint32_t end = begin + (uint64_t)FS * durations[t] / 1000000u;
            int single_rows = 0;
            for (int mode = t ? SINGLE : CLEAN; mode <= BOTH_CLIP; ++mode) {
                unsigned primary = 0, selected = 0, backup = 0;
                int16_t prev[2][2] = {{0}};
                for (uint32_t base = 0; base < n; base += BLOCK) {
                    unsigned clips[2] = {0};
                    unsigned active[2] = {0};
                    int8_t ph[2][BLOCK];
                    unsigned count = n - base < BLOCK ? n - base : BLOCK;
                    for (unsigned k = 0; k < count; ++k) {
                        uint32_t i = base + k;
                        double gain = (i >= begin && i < end ? 31.6227766 : 1.0) / 12.0;
                        double a = iq[2*i] * gain, b = iq[2*i+1] * gain;
                        for (int lane = 0; lane < 2; ++lane) {
                            double attenuation = mode == SILENT ? 0 : mode == BOTH_CLIP ? 1 : 1.0/16;
                            int16_t x = adc12(lane ? -b * attenuation : a);
                            int16_t y = adc12(lane ?  a * attenuation : b);
                            active[lane] += abs(x) + abs(y) >= 16;
                            clips[lane] += x == -2048 || x == 2047 || y == -2048 || y == 2047;
                            if (mode == NORMALIZED && !lane && (x || y)) {
                                double scale = 8192.0 / hypot(x,y);
                                x = (int16_t)lrint(x * scale);
                                y = (int16_t)lrint(y * scale);
                            }
                            ph[lane][k] = odji_fm_s8_phase(prev[lane][0], prev[lane][1], x, y);
                            prev[lane][0] = x;
                            prev[lane][1] = y;
                        }
                    }
                    int pick = mode >= DIVERSITY && active[1] > count/2 && clips[0] > clips[1];
                    primary += clips[0];
                    selected += clips[pick];
                    backup += pick;
                    memcpy(phase + base, ph[pick], count);
                }
                test_demod_init(&d, FS, 1);
                fm_cvbs_set_std(&d, pal ? CVBS_STD_PAL : CVBS_STD_NTSC);
                fm_cvbs_process_phase_i8(&d, phase, n);
                if (mode == CLEAN) { clean = d; continue; }
                int affected = 0;
                for (int y = 0; y < h; ++y) {
                    int sum = 0;
                    for (int x = 20; x < 620; ++x) {
                        int at = y*640+x;
                        uint32_t a = d.fb[at], b = clean.fb[at];
                        int dr = (int)((a >> 16) & 255) - (int)((b >> 16) & 255);
                        int dg = (int)((a >> 8) & 255) - (int)((b >> 8) & 255);
                        int db = (int)(a & 255) - (int)(b & 255);
                        sum += abs(77*dr + 150*dg + 29*db);
                    }
                    if (sum > 600*8*256) ++affected;
                }
                double psnr = compute_luma_psnr_h(ref, d.fb, h);
                printf("%s,%d,%d,%s,%u,%u,%u,%d,%d,%.2f\n", pal ? "PAL" : "NTSC",
                       t ? 30 : 0, durations[t], names[mode-SINGLE], primary, selected,
                       backup, (int)d.hsync_count-(int)clean.hsync_count, affected, psnr);
                if (!t && (primary || backup || (mode != NORMALIZED && affected))) failures++;
                if (mode == SINGLE) single_rows = affected;
                if (mode == SILENT || mode == BOTH_CLIP) {
                    if (backup || affected != single_rows || selected != primary) failures++;
                }
                if (t && mode == DIVERSITY && affected >= single_rows) failures++;
                if (t && (!primary || (mode == DIVERSITY && (!backup || selected)))) failures++;
                if (!isfinite(psnr) || (mode == DIVERSITY && psnr < 20)) failures++;
            }
        }
        free(phase);
        free(iq);
    }
    return failures != 0;
}

/* Sparse replay. Only truth[] selects RF samples; the receiver sees differences
 * of (possibly inaccurate) absolute stamps, never the injected errors. */
enum { RX_FS = 15360000, RX_WIN = RX_FS / 250, RX_N = 14 };
enum timing_mode { RESET_LINE, EXACT, NOMINAL, JITTER8, JITTER100, SLOW, FAST, NMODES };

static int64_t rx_stamp(enum timing_mode mode, int i, uint32_t start, int ms)
{
    static const int jitter[] = { 0, 5, -7, 8, -2, -8, 3, 1, -4, 7, 0, -6, 2, -1 };
    double t = start;
    if (mode == NOMINAL) return i * ms * (RX_FS / 1000);
    if (mode == SLOW || mode == FAST) t *= mode == SLOW ? 0.9999 : 1.0001;
    if (mode == JITTER8 || mode == JITTER100)
        t += jitter[i] * (mode == JITTER8 ? 1.0 : 12.5) * RX_FS / 1e6;
    return llround(t);
}

static int run_timing(void)
{
    static const char *names[] = {
        "reset", "exact", "nominal", "jit8us", "jit100us", "-100ppm", "+100ppm"
    };
    static uint32_t ref[640 * 288], image[640 * 288];
    static fm_cvbs_demod_t d;
    int failures = 0;
    for (int y = 0; y < 288; y++)
        for (int x = 0; x < 640; x++) {
            unsigned g = 30 + y * 89 % 201 + ((x / 40) & 1) * 20;
            ref[y * 640 + x] = 0xff000000u | g * 0x010101u;
        }

    puts("synthetic std cadence_ms mode PSNR_dB rows height mean_age_ms max_age_ms");
    for (int pal = 1; pal >= 0; pal--) {
        int h = pal ? 288 : 240;
        uint32_t n;
        g_rng = 0x13572468u;
        int16_t *iq = synthesize_fm_iq_std(ref, RX_FS, pal ? 40 : 48, 30, 0,
                                           4000000, 1, 1, !pal, pal, &n);
        if (!iq) return 1;
        for (int schedule = 0; schedule < 3; schedule++) {
            int ms = schedule == 0 ? 60 : 61;
            uint32_t truth[RX_N] = {0};
            for (int i = 1; i < RX_N; i++) {
                int dt = schedule == 2 ? (i & 1 ? 60 : 62) : ms;
                truth[i] = truth[i-1] + dt * (RX_FS / 1000);
            }
            if (truth[RX_N-1] + RX_WIN > n) {
                free(iq);
                return 1;
            }
            double score[NMODES], max_age[NMODES];
            int rows[NMODES] = {0};
            for (int mode = 0; mode < NMODES; mode++) {
                test_demod_init(&d, RX_FS, 1);
                fm_cvbs_set_std(&d, pal ? CVBS_STD_PAL : CVBS_STD_NTSC);
                memset(image, 0, sizeof(image));
                int last[288] = {0}; /* 1-based window, zero = unseen */
                int64_t end = 0;
                for (int i = 0; i < RX_N; i++) {
                    int64_t stamp = rx_stamp(mode, i, truth[i], ms);
                    if (i && mode != RESET_LINE) {
                        int64_t gap = stamp - end;
                        if (gap <= 0 || gap > UINT32_MAX) {
                            free(iq);
                            return 1;
                        }
                        fm_cvbs_set_gap(&d, (uint32_t)gap);
                    }
                    end = stamp + RX_WIN;
                    /* Scope the interpolation/coverage maps to this push.
                     * A boundary can move fresh writes to row_prev. */
                    memset(d.row_written, 0, sizeof(d.row_written));
                    memset(d.row_prev, 0, sizeof(d.row_prev));
                    uint32_t seq = 1 + i * (mode == RESET_LINE ? 2 : 1);
                    fm_cvbs_push_i16(&d, iq + 2u * truth[i], RX_WIN, seq);
                    for (int y = 0; y < h; y++) {
                        if (!d.row_written[y] && !d.row_prev[y]) continue;
                        last[y] = i + 1;
                        memcpy(image + y * 640, d.fb + y * 640, 640 * sizeof(*image));
                    }
                }
                double sum = 0, oldest = 0;
                for (int y = 0; y < h; y++) {
                    if (!last[y]) continue;
                    double age = (truth[RX_N-1] - truth[last[y]-1]) * 1000.0 / RX_FS;
                    sum += age;
                    if (age > oldest) oldest = age;
                    rows[mode]++;
                }
                score[mode] = compute_luma_psnr_h(ref, image, h);
                max_age[mode] = oldest;
                printf("SIM %s %s %s %.2f %d %d %.1f %.1f\n", pal ? "PAL" : "NTSC",
                       schedule == 2 ? "60/62" : ms == 60 ? "60" : "61", names[mode],
                       score[mode], rows[mode], h, rows[mode] ? sum / rows[mode] : NAN,
                       rows[mode] ? oldest : NAN);
                if (!rows[mode] || !isfinite(score[mode])) failures++;
            }
            if (schedule != 2 && (score[EXACT] != score[NOMINAL] ||
                                  rows[EXACT] != rows[NOMINAL])) failures++;
            /* Repeated PAL phase should refresh the same narrow stripe.
             * With a walking phase the composite must include older rows. */
            if (pal && !schedule && (rows[EXACT] >= 80 || max_age[EXACT] != 0)) failures++;
            if (schedule == 1 && (rows[EXACT] < 220 || max_age[EXACT] < 600 ||
                score[EXACT] < score[RESET_LINE] + 3 ||
                score[EXACT] < score[JITTER100] + 1)) failures++;
        }
        free(iq);
    }
    if (failures) fprintf(stderr, "FAIL timing: %d checks\n", failures);
    return failures != 0;
}

/* Offline measurement for the daemon-side selector.  The two lanes are built
 * exactly as in run_transients(), but instead of selecting phase differences
 * per block (the old experiment) the IQ words go through rx_diversity.c — the
 * same state machine the daemon links — and the demodulator runs on the lane
 * it selects.  The row-damage metric is the one from run_transients(). */
static int run_diversity(void)
{
    enum { FS = 15360000, BLOCK = 256 };
    enum { SINGLE, DIVERSITY };
    static uint32_t ref[640 * 288];
    static fm_cvbs_demod_t d, clean;
    static const int durations[] = { 0, 200, 2000, 10000 };
    static const char *names[] = { "single", "diversity" };
    int failures = 0;

    make_ref_image(ref);
    for (int y = 240; y < 288; ++y)
        memcpy(ref + 640*y, ref + 640*(y-240), 640*sizeof(*ref));
    puts("standard,step_db,us,mode,primary_clips,selected_clips,backup_blocks,switches,hsync_delta,affected_rows,psnr_db");
    for (int pal = 0; pal <= 1; ++pal) {
        int h = pal ? 288 : 240;
        uint32_t n;
        g_rng = 0x13572468u;
        int16_t *iq = synthesize_fm_iq_std(ref, FS, 3, 30, 0, 4000000, 0, 1, 0, pal, &n);
        int16_t *lanes = malloc((size_t)n * 4u * sizeof(int16_t));
        int16_t *sel = malloc((size_t)n * 2u * sizeof(int16_t));
        int16_t *ref_iq = malloc((size_t)n * 2u * sizeof(int16_t));
        if (!iq || !lanes || !sel || !ref_iq) {
            free(iq); free(lanes); free(sel); free(ref_iq);
            return 1;
        }

        /* Clean reference: the same 12-bit scaling with no overload. */
        for (uint32_t i = 0; i < n; i++) {
            ref_iq[2u * i]     = adc12(iq[2u * i]     / 12.0);
            ref_iq[2u * i + 1] = adc12(iq[2u * i + 1] / 12.0);
        }
        test_demod_init(&clean, FS, 1);
        fm_cvbs_set_std(&clean, pal ? CVBS_STD_PAL : CVBS_STD_NTSC);
        fm_cvbs_process_i16(&clean, ref_iq, n);

        /* Inject into the active region of the last field, after acquisition. */
        uint32_t begin = n - (pal ? 307200u : 255768u) + FS / 250;
        for (unsigned t = 0; t < sizeof(durations)/sizeof(*durations); ++t) {
            uint32_t end = begin + (uint64_t)FS * durations[t] / 1000000u;
            int32_t dc[4];
            for (uint32_t i = 0; i < n; i++) {
                double gain = (i >= begin && i < end ? 31.6227766 : 1.0) / 12.0;
                double a = iq[2u * i] * gain, b = iq[2u * i + 1u] * gain;
                lanes[4u * i + 0u] = adc12(a);
                lanes[4u * i + 1u] = adc12(b);
                lanes[4u * i + 2u] = adc12(-b / 16.0);
                lanes[4u * i + 3u] = adc12( a / 16.0);
            }
            frame_dc(lanes, n, dc);
            for (int mode = SINGLE; mode <= DIVERSITY; ++mode) {
                unsigned primary = count_lane_clips(lanes, n, 0);
                unsigned selected, backup_blocks = 0;
                uint64_t switches = 0;
                if (mode == SINGLE) {
                    odji_div_copy(lanes, n, 0, dc, sel);
                } else {
                    odji_div_cfg_t cfg;
                    odji_div_state_t st;
                    odji_div_cfg_default(&cfg);
                    cfg.block_size        = BLOCK;
                    cfg.clip_threshold    = 2047;   /* model 12-bit rail */
                    cfg.silence_floor     = 4u;
                    cfg.hysteresis_blocks = 2u;
                    odji_div_init(&st, &cfg);
                    (void)odji_div_process(&st, lanes, n, dc, sel);
                    backup_blocks = (unsigned)st.blocks_lane[1];
                    switches = st.switches;
                }
                selected = count_clips_i16(sel, n);

                test_demod_init(&d, FS, 1);
                fm_cvbs_set_std(&d, pal ? CVBS_STD_PAL : CVBS_STD_NTSC);
                fm_cvbs_process_i16(&d, sel, n);

                int affected = 0;
                for (int y = 0; y < h; ++y) {
                    int sum = 0;
                    for (int x = 20; x < 620; ++x) {
                        int at = y*640+x;
                        uint32_t a = d.fb[at], b = clean.fb[at];
                        int dr = (int)((a >> 16) & 255) - (int)((b >> 16) & 255);
                        int dg = (int)((a >> 8) & 255) - (int)((b >> 8) & 255);
                        int db = (int)(a & 255) - (int)(b & 255);
                        sum += abs(77*dr + 150*dg + 29*db);
                    }
                    if (sum > 600*8*256) ++affected;
                }
                double psnr = compute_luma_psnr_h(ref, d.fb, h);
                printf("%s,%d,%d,%s,%u,%u,%u,%llu,%d,%d,%.2f\n",
                       pal ? "PAL" : "NTSC", t ? 30 : 0, durations[t],
                       names[mode], primary, selected, backup_blocks,
                       (unsigned long long)switches,
                       (int)d.hsync_count - (int)clean.hsync_count,
                       affected, psnr);
                if (!t && (primary || backup_blocks || affected || switches)) failures++;
                if (!isfinite(psnr) || psnr < 20.0) failures++;
            }
        }
        free(iq); free(lanes); free(sel); free(ref_iq);
    }
    return failures != 0;
}

/* Host model only. Rank by the number of coherent neighbours,
 * then power. A loud delayed reflection must not win on power alone. */
static unsigned quad_mask(const int16_t (*x)[4][2], uint32_t start, uint32_t end,
                          const double power[4], const unsigned clips[4])
{
    unsigned best = 0, count = 0;
    double strongest = 0;
    for (int k = 0; k < 4; ++k) {
        if (clips[k] || power[k] == 0) continue;
        unsigned mask = 1u << k, votes = 1;
        for (int l = 0; l < 4; ++l) {
            if (l == k || clips[l] || power[l] < power[k]*0.5 || power[l] > power[k]*2) continue;
            double dot = 0, cross = 0;
            for (uint32_t i = start; i < end; i++) {
                dot += x[i][k][0]*x[i][l][0] + x[i][k][1]*x[i][l][1];
                cross += x[i][k][0]*x[i][l][1] - x[i][k][1]*x[i][l][0];
            }
            double rho2 = (dot*dot + cross*cross)/(power[k]*power[l]);
            if (rho2 >= 0.64 && rho2 < 0.999999) {
                mask |= 1u << l;
                votes++;
            }
        }
        if (votes > count || (votes == count && power[k] > strongest)) {
            count = votes;
            strongest = power[k];
            best = mask;
        }
    }
    return best;
}

/* Compare identical, synchronous lanes. The oracle uses the known channel
 * and equal noise variance. It is an upper reference, never a live mode. */
static int run_n3_pairs(int quad)
{
    enum { FS = 15360000, BLOCK = 3840, LANES = 4 };
    enum { ANT2, ANT3, AUTO, SIGN, QUADRANT, DIFFERENTIAL, GUARDED, MRC2, MRC4, QUAD };
    const char *names[] = {"ant2","ant3","auto_power","sign","quadrant",
                           "diff2","guarded","oracle2","oracle4","guard4"};
    const char *cases[] = {"balanced","fade2","clip2","delayed3","two_silent"};
    static uint32_t ref[640*240];
    static fm_cvbs_demod_t d;
    uint32_t n;
    make_ref_image(ref);
    int16_t *src = synthesize_ntsc_fm_iq(ref, FS, 4, 80, 0, 4000000, 0, &n);
    int16_t (*x)[LANES][2] = malloc(n * sizeof(*x));
    int8_t *phase = malloc(n);
    if (!src || !x || !phase) { free(src); free(x); free(phase); return 1; }
    puts("scenario,method,fields,hsync,vsync,color,psnr_db,chroma_mae");
    int failures = 0;
    for (int test = 0; test < (quad ? 5 : 4); ++test) {
        const double theta[] = {0, 1.65, -1.2, 2.4};
        double a[LANES], b[LANES];
        for (int k = 0; k < LANES; ++k) {
            double gain = k == 0 && test == 1 ? 0.12 : 1;
            a[k] = gain*cos(theta[k]);
            b[k] = gain*sin(theta[k]);
        }
        g_rng = 1234567;
        for (uint32_t i = 0; i < n; ++i) {
            for (int k = 0; k < LANES; ++k) {
                uint32_t j = test == 3 && k == 1 && i >= 3 ? i-3 : i;
                double u = src[2*j]/12., v = src[2*j+1]/12.;
                double scale = test == 2 && !k && i > n*3/4 ? 25 : 1;
                x[i][k][0] = adc12(scale*(a[k]*u - b[k]*v + 150*rand_gauss()));
                x[i][k][1] = adc12(scale*(b[k]*u + a[k]*v + 150*rand_gauss()));
                if (quad) {
                    for (int q = 0; q < 2; ++q)
                        x[i][k][q] = test == 4 && k >= 2 ? 0 : x[i][k][q] / 16;
                }
            }
        }
        for (int mode = quad ? DIFFERENTIAL : ANT2; mode <= (quad ? QUAD : MRC4); ++mode) {
            if (quad && (mode == MRC2 || mode == MRC4)) continue;
            phase[0] = 0;
            int pick = 0;
            for (uint32_t start = 0; start < n; start += BLOCK) {
                uint32_t end = start+BLOCK < n ? start+BLOCK : n;
                double re = 0, im = 0, power[4] = {0};
                unsigned clips[4] = {0};
                for (uint32_t i = start; i < end; i++) {
                    for (int k = 0; k < 4; ++k) {
                        double u = x[i][k][0], v = x[i][k][1];
                        power[k] += u*u + v*v;
                        clips[k] += fabs(u) >= (quad ? 127 : 2047) || fabs(v) >= (quad ? 127 : 2047);
                    }
                    re += x[i][0][0]*x[i][1][0] + x[i][0][1]*x[i][1][1];
                    im += x[i][0][1]*x[i][1][0] - x[i][0][0]*x[i][1][1];
                }
                if (power[1-pick] > 1.25*power[pick]) pick = 1-pick;
                int use = mode;
                unsigned mask = 3;
                if (mode == QUAD) {
                    use = DIFFERENTIAL;
                    mask = quad_mask(x, start, end, power, clips);
                    if (test == 4 && mask != 3) failures++;
                }
                if (mode == AUTO) use = pick;
                if (mode == GUARDED) {
                    use = DIFFERENTIAL;
                    if (clips[0] != clips[1]) use = clips[0] > clips[1];
                    else if (re*re + im*im < 0.25*power[0]*power[1] ||
                             power[pick] > 2*power[1-pick]) use = pick;
                }
                if (mode == QUADRANT && fabs(im) > fabs(re)) {
                    re = 0; im = im < 0 ? -1 : 1;
                } else { re = re < 0 ? -1 : 1; im = 0; }
                /* Apply the same decision to both samples at a block seam. */
                for (uint32_t i = start ? start : 1; i < end; ++i) {
                    double dot = 0, cross = 0, prev_i = 0, prev_q = 0;
                    for (uint32_t j = i-1; j <= i; j++) {
                        double u = 0, v = 0;
                        if (use == DIFFERENTIAL) {
                            if (j != i) continue;
                            for (int k = 0; k < 4; ++k) {
                                if (!(mask & (1u << k))) continue;
                                dot += x[i-1][k][0]*x[i][k][0] + x[i-1][k][1]*x[i][k][1];
                                cross += x[i-1][k][0]*x[i][k][1] - x[i-1][k][1]*x[i][k][0];
                            }
                            break;
                        } else if (use <= ANT3) {
                            u = x[j][use][0]; v = x[j][use][1];
                        } else if (use == SIGN || use == QUADRANT) {
                            u = x[j][0][0] + re*x[j][1][0] - im*x[j][1][1];
                            v = x[j][0][1] + im*x[j][1][0] + re*x[j][1][1];
                        } else {
                            for (int k = 0; k < (use == MRC2 ? 2 : 4); ++k) {
                                u += a[k]*x[j][k][0] + b[k]*x[j][k][1];
                                v += a[k]*x[j][k][1] - b[k]*x[j][k][0];
                            }
                        }
                        if (j < i) { prev_i = u; prev_q = v; }
                        else { dot = prev_i*u + prev_q*v; cross = prev_i*v - prev_q*u; }
                    }
                    phase[i] = mask ? (int8_t)lrint(atan2(cross, dot)*254/TWO_PI) : 0;
                }
            }
            test_demod_init(&d, FS, 1);
            fm_cvbs_set_std(&d, CVBS_STD_NTSC);
            fm_cvbs_push_phase_i8(&d, phase, n, 1);
            double psnr = compute_luma_psnr(ref, d.fb);
            printf("%s,%s,%u,%u,%u,%d,%.2f,%.4f\n", cases[test], names[mode],
                   d.frames_completed, d.hsync_count, d.vsync_count, d.color_locked,
                   psnr, compute_chroma_mae(ref, d.fb));
            if ((mode == QUAD || mode == GUARDED || (test == 0 && mode >= MRC2)) && (!d.color_locked || d.frames_completed < 2 || !isfinite(psnr) || psnr < 18))
                failures++;
        }
    }
    free(src); free(x); free(phase);
    return failures != 0;
}

#ifdef ODJI_FM_CVBS_TEST
/* N3-01F/G. Input here is signed AP8 phase, never a radio command.
 * Keep fixture generation independent of the legacy test RNG sequence. */
static int run_n3_sync(void)
{
    enum { FS = 15360000, W = CVBS_OUT_W };
    static fm_cvbs_demod_t d, clean;
    static uint32_t pattern[288 * W];
    int failures = 0;
#define REQUIRE(expr) do { if (!(expr)) { \
    fprintf(stderr, "FAIL N3 sync line %d: %s\n", __LINE__, #expr); failures++; \
} } while (0)

    /* Two different kinds of black: a decoded black scene and a blanked
     * line. Neither is a hole. 40 interior rows can be rebuilt, 41 hold. */
    test_demod_init(&d, FS, 0);
    memset(d.row_written, 1, 240);
    memset(d.row_written, 0, 5);
    memset(d.row_written + 12, 0, 40);
    memset(d.row_written + 60, 0, 41);
    d.row_blank[110] = 1;
    for (int x = 0; x < W; x++) {
        d.fb[11*W+x] = 0xffff0000;
        d.fb[52*W+x] = 0xff0000ff;
        d.fb[110*W+x] = d.fb[111*W+x] = 0xff000000;
        d.fb[80*W+x] = 0xff338811;
    }
    fm_cvbs_finish_test(&d);
    REQUIRE(d.rows_interp == 40 && d.rows_held == 46 && d.rows_blank == 1);
    REQUIRE(d.rows_last_field == 153 && d.height_last == 240);
    REQUIRE(!d.row_prev[25] && !d.row_prev[80] && !d.row_prev[110] && d.row_prev[111]);
    REQUIRE(d.black_rows == 2 && d.black_bands == 1);
    REQUIRE(d.fb[25*W] != 0 && d.fb[80*W] == 0xff338811);
    fm_cvbs_finish_test(&d);
    REQUIRE(d.rows_held == 240 && !d.rows_last_field && !d.rows_interp && !d.rows_blank);

    /* A collapsed global envelope and a dark notch at the VBI probe.
     * With only the collapsed span, this mid-grey step clips to white. */
    test_demod_init(&d, FS, 0);
    d.cur_line = d.first_active;
    d.hsync_locked = 1;
    d.sync_level = -1;
    d.white_level = -0.5f;
    d.line_len = 976;
    for (int i = 0; i < d.line_len; i++)
        d.line_buf[i] = i < 72 ? -1.0f : i < 145 ? -0.428f : 0.286f;
    for (int i = 495; i < 516; i++) d.line_buf[i] = -0.83f;
    fm_cvbs_decode_line_test(&d);
    int grey = d.fb[100] & 255;
    REQUIRE(grey >= 115 && grey <= 140 && !d.vbi_blanked);
    for (int i = 495; i < 516; i++) d.line_buf[i] = -1.0f;
    fm_cvbs_decode_line_test(&d);
    REQUIRE(d.vbi_blanked == 1 && d.row_blank[0]);

    make_ref_image(pattern);
    memcpy(pattern + 240*W, pattern, 48*W*sizeof(*pattern));
    for (int pal = 0; pal <= 1; ++pal) {
        const char *name = pal ? "PAL" : "NTSC";
        const uint32_t period = pal ? 307200 : 256256;
        const double line = pal ? 983.04 : 976.213333;
        const int h = pal ? 288 : 240;
        uint32_t n;
        int16_t *iq = synthesize_fm_iq_std(pattern, FS, 8, 30, 180000, 4000000,
                                           1, 1, 1, pal, &n);
        if (!iq) return 1;
        int8_t *ph = iq_to_fm_s8(iq, n);
        free(iq);
        if (!ph || n < 7*period) return 1;
        const uint32_t cut = 2*period + (uint32_t)(97.4*line);
        const uint32_t stop = 5*period + 600;
        test_demod_init(&clean, FS, 1);
        fm_cvbs_push_phase_i8(&clean, ph, stop, 1);
        REQUIRE(clean.frames_completed == 5 && clean.vsync_count == 6);
        REQUIRE(clean.hsync_locked && clean.color_locked && clean.out_h == h);

        /* Gaps start mid-line and include a whole missing V interval.
         * Stop on the same source field and compare actual luma pixels. */
        const uint32_t gaps[] = {1, 211, 490, 978, 4096, 16384, 39000,
                                 61440, 180000, period+1234};
        double worst = 100;
        for (int known = 0; known <= 1; ++known) {
            for (unsigned i = 0; i < sizeof(gaps)/sizeof(*gaps); ++i) {
                uint32_t resume = cut + gaps[i];
                test_demod_init(&d, FS, 1);
                fm_cvbs_push_phase_i8(&d, ph, cut, 1);
                if (known) fm_cvbs_set_gap(&d, gaps[i]);
                fm_cvbs_push_phase_i8(&d, ph+resume, stop-resume, known ? 2 : 3);
                double psnr = compute_luma_psnr_h(clean.fb, d.fb, h);
                if (psnr < worst) worst = psnr;
                if (psnr < 30 || !d.color_locked || !d.hsync_locked ||
                    d.out_h != h || d.rows_last_field < h-4 ||
                    d.rows_last_field + d.rows_blank + d.rows_interp + d.rows_held != h) {
                    fprintf(stderr, "FAIL %s known=%d gap=%u psnr=%.2f rows=%u H=%d C=%d\n",
                            name, known, gaps[i], psnr, d.rows_last_field, d.hsync_locked, d.color_locked);
                    failures++;
                }
            }
        }

        /* Remove only the burst from two fields. A colour fade must
         * leave line timing intact and must not poison the next burst. */
        int8_t *bad = malloc(n);
        if (!bad) return 1;
        memcpy(bad, ph, n);
        for (int field = 2; field < 4; ++field)
            for (int y = 6; y < (pal ? 312 : 262); ++y)
                memset(bad + field*period + (uint32_t)(y*line) + 77, -25, 50);
        test_demod_init(&d, FS, 1);
        fm_cvbs_push_phase_i8(&d, bad, cut, 1);
        REQUIRE(!d.color_locked && d.hsync_locked);
        fm_cvbs_push_phase_i8(&d, bad+cut, stop-cut, 2);
        REQUIRE(d.color_locked && d.vsync_count == clean.vsync_count);
        REQUIRE(compute_luma_psnr_h(clean.fb, d.fb, h) > 30);

        /* Insert a short false H edge and a broad false V pulse after the
         * ordinary 180-line cooldown. Neither may shift the next field. */
        memcpy(bad, ph, n);
        memset(bad + 2*period + (uint32_t)(90.4*line), -70, 72);
        memset(bad + 2*period + (uint32_t)(220.4*line), -70, 350);
        test_demod_init(&d, FS, 1);
        fm_cvbs_push_phase_i8(&d, bad, 3*period-10, 1);
        REQUIRE(d.frames_completed == 2 && d.vsync_count == 3 && d.rejected_vsync > 0);
        fm_cvbs_push_phase_i8(&d, bad+3*period-10, stop-(3*period-10), 2);
        REQUIRE(d.vsync_count == clean.vsync_count && d.frames_completed == clean.frames_completed);
        REQUIRE(d.last_vsync_pos == clean.last_vsync_pos && d.color_locked);
        REQUIRE(d.hsync_count == clean.hsync_count);
        REQUIRE(compute_luma_psnr_h(clean.fb, d.fb, h) > 30);

        /* A flat input outlasting one flywheel wrap cannot generate pictures.
         * Check both loss and the return of colour after signal recovery. */
        memset(bad + cut, 40, 2*period);
        test_demod_init(&d, FS, 1);
        fm_cvbs_push_phase_i8(&d, bad, cut, 1);
        REQUIRE(d.color_locked);
        uint32_t before = d.frames_completed;
        fm_cvbs_push_phase_i8(&d, bad+cut, 2*period, 2);
        REQUIRE(!d.hsync_locked && !d.color_locked && d.reacquired_levels && d.free_wraps);
        REQUIRE(d.frames_completed == before);
        fm_cvbs_push_phase_i8(&d, ph+cut+2*period, 7*period+600-cut-2*period, 3);
        REQUIRE(d.color_locked && d.hsync_locked && d.out_h == h);
        REQUIRE(d.rows_last_field >= h-4 && d.last_vsync_pos >= 7*period);
        printf("N3 %s: 20 gaps, worst recovered PSNR %.2f dB, recovered rows %u/%d\n",
               name, worst, d.rows_last_field, h);
        free(bad);
        free(ph);
    }
#undef REQUIRE
    return failures != 0;
}

/* Measure the configured shelf response through the actual per-sample filter
 * hook (steady-state sine RMS ratio after the pole settles). */
static double test_dsp_deemph_gain_db(fm_cvbs_demod_t *d, double f_hz)
{
    const int settle = 512;
    const int win = 8192;
    fm_cvbs_set_deemph(d, d->deemph_mode);   /* reset state */
    const double w = TWO_PI * f_hz / (double)d->sample_rate_hz;
    double in2 = 0.0, out2 = 0.0;
    for (int i = 0; i < settle + win; i++) {
        double x = 0.5 * sin(w * (double)i);
        float y = fm_cvbs_deemph_sample_test(d, (float)x);
        if (i >= settle) {
            in2 += x * x;
            out2 += (double)y * (double)y;
        }
    }
    if (!(in2 > 0.0) || !(out2 > 0.0)) return -999.0;
    return 10.0 * log10(out2 / in2);
}

static double test_dsp_deemph_dc_db(fm_cvbs_demod_t *d)
{
    fm_cvbs_set_deemph(d, d->deemph_mode);   /* reset state */
    float y = 0.0f;
    for (int i = 0; i < 4096; i++) y = fm_cvbs_deemph_sample_test(d, 1.0f);
    if (!(y > 0.0f)) return -999.0;
    return 20.0 * log10((double)y);
}

static int test_dsp_deemph_impulse(fm_cvbs_demod_t *d)
{
    int ok = 1;
    double sum = 0.0, maxabs = 0.0;
    float y = 0.0f;

    fm_cvbs_set_deemph(d, d->deemph_mode);   /* reset state */
    for (int i = 0; i < 4096; i++) {
        float x = (i == 0) ? 1.0f : 0.0f;
        y = fm_cvbs_deemph_sample_test(d, x);
        if (!isfinite(y)) ok = 0;
        if (fabs((double)y) > maxabs) maxabs = fabs((double)y);
        sum += (double)y;
    }
    /* 1st-order shelf: unit DC gain, bounded impulse, decaying tail. */
    if (fabs(sum - 1.0) > 0.01 || maxabs > 1.0 || fabs((double)y) > 1e-4) ok = 0;

    /* Large alternating input stays finite and clamped (shelf stability). */
    fm_cvbs_set_deemph(d, d->deemph_mode);
    for (int i = 0; i < 512; i++) {
        float x = (i & 1) ? 100.0f : -100.0f;
        y = fm_cvbs_deemph_sample_test(d, x);
        if (!isfinite(y) || fabs((double)y) > 8.0001) ok = 0;
    }

    /* Reset on mode change / reset_line / set_gap / std change / PQ mode. */
    fm_cvbs_set_deemph(d, d->deemph_mode);
    y = fm_cvbs_deemph_sample_test(d, 0.0f);
    if (fabs((double)y) > 1e-7) ok = 0;

    for (int i = 0; i < 64; i++) fm_cvbs_deemph_sample_test(d, 1.0f);
    fm_cvbs_reset_line(d);
    y = fm_cvbs_deemph_sample_test(d, 0.0f);
    if (fabs((double)y) > 1e-7) ok = 0;

    for (int i = 0; i < 64; i++) fm_cvbs_deemph_sample_test(d, 1.0f);
    fm_cvbs_set_gap(d, 4096u);
    y = fm_cvbs_deemph_sample_test(d, 0.0f);
    if (fabs((double)y) > 1e-7) ok = 0;

    for (int i = 0; i < 64; i++) fm_cvbs_deemph_sample_test(d, 1.0f);
    fm_cvbs_set_pq_mode(d, CVBS_PQ_AUTO);
    y = fm_cvbs_deemph_sample_test(d, 0.0f);
    if (fabs((double)y) > 1e-7) ok = 0;

    for (int i = 0; i < 64; i++) fm_cvbs_deemph_sample_test(d, 1.0f);
    cvbs_std_t other = (d->detected_std == CVBS_STD_PAL)
                            ? CVBS_STD_NTSC : CVBS_STD_PAL;
    fm_cvbs_set_std(d, other);
    y = fm_cvbs_deemph_sample_test(d, 0.0f);
    if (fabs((double)y) > 1e-7) ok = 0;

    return ok;
}

static int test_dsp_modes(void)
{
    int ok = 1;
    fm_cvbs_demod_t d;

    /* Default live mode: AUTO follows detected/forced standard. */
    fm_cvbs_init(&d, 15360000u, 1);
    if (d.deemph_mode != CVBS_DEEMPH_AUTO || d.despiker_mode != CVBS_DESPIKER_NEIGHBOR ||
        !d.deemph_active || d.deemph_bypass) ok = 0;
    if (fabs((double)d.deemph_b0 - 0.2624816) > 1e-6) ok = 0;

    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_OFF);
    if (d.deemph_active || fabs((double)fm_cvbs_deemph_sample_test(&d, 0.123f) - 0.123f) > 1e-6)
        ok = 0;

    /* Explicit PAL mode ignores detected NTSC. */
    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_PAL);
    if (!d.deemph_active || fabs((double)d.deemph_b0 - 0.2404119) > 1e-6) ok = 0;

    /* AUTO follows forced/detected standard changes. */
    fm_cvbs_set_std(&d, CVBS_STD_PAL);
    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_AUTO);
    if (fabs((double)d.deemph_b0 - 0.2404119) > 1e-6) ok = 0;
    fm_cvbs_set_std(&d, CVBS_STD_NTSC);
    if (fabs((double)d.deemph_b0 - 0.2624816) > 1e-6) ok = 0;

    fm_cvbs_init(&d, 30720000u, 1);
    fm_cvbs_set_std(&d, CVBS_STD_PAL);
    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_AUTO);
    if (!d.deemph_active || fabs((double)d.deemph_b0 - 0.2217750) > 1e-6) ok = 0;
    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_NTSC);
    if (fabs((double)d.deemph_b0 - 0.2469761) > 1e-6) ok = 0;

    /* Unsupported 7.68 MSPS bypasses cleanly. */
    fm_cvbs_init(&d, 7680000u, 1);
    if (d.deemph_mode != CVBS_DEEMPH_AUTO || d.deemph_active || !d.deemph_bypass)
        ok = 0;
    if (fabs((double)fm_cvbs_deemph_sample_test(&d, 0.5f) - 0.5f) > 1e-6) ok = 0;
    int8_t zero_phase[64];
    memset(zero_phase, 0, sizeof(zero_phase));
    fm_cvbs_process_phase_i8(&d, zero_phase, (uint32_t)sizeof(zero_phase));

    return ok;
}

static int test_dsp_despiker(void)
{
    int ok = 1;
    fm_cvbs_demod_t d;
    fm_cvbs_init(&d, 15360000u, 1);
    if (d.despiker_mode != CVBS_DESPIKER_NEIGHBOR) ok = 0;

    /* Isolated positive and negative impulses among zeros are replaced. */
    float in[16], out[16];
    for (int i = 0; i < 16; i++) in[i] = 0.0f;
    in[4] = 4.0f;
    in[10] = -4.0f;
    int nout = 0;
    for (int i = 0; i < 16; i++) {
        float v = 0.0f;
        if (fm_cvbs_despike_sample_test(&d, in[i], &v)) out[nout++] = v;
    }
    if (nout != 15) ok = 0;
    for (int j = 0; j < nout; j++) {
        if (j == 4 || j == 10) {
            if (fabs(out[j]) > 1e-7f) ok = 0;
        } else if (fabs(out[j]) > 1e-7f) {
            ok = 0;
        }
    }
    if (d.pq_line_clicks != 2u) ok = 0;

    /* Unequal neighbours: replacement is their average, not a hold. */
    float in2[5] = { 0.0f, 1.0f, 4.0f, -1.0f, 0.0f };
    float out2[5];
    int n2 = 0;
    fm_cvbs_reset_line(&d);
    for (int i = 0; i < 5; i++) {
        float v = 0.0f;
        if (fm_cvbs_despike_sample_test(&d, in2[i], &v)) out2[n2++] = v;
    }
    if (n2 != 4 || fabs(out2[1] - 1.0f) > 1e-6f ||
        fabs(out2[2] - 0.0f) > 1e-6f || fabs(out2[3] + 1.0f) > 1e-6f)
        ok = 0;

    /* Monotonic OSD edge (1.5 rad/sample steps > 1.3 rad threshold) is preserved. */
    float in3[8] = { 0.0f, 0.0f, 1.5f, 3.0f, 4.5f, 4.5f, 4.5f, 4.5f };
    float out3[8];
    int n3 = 0;
    fm_cvbs_reset_line(&d);
    for (int i = 0; i < 8; i++) {
        float v = 0.0f;
        if (fm_cvbs_despike_sample_test(&d, in3[i], &v)) out3[n3++] = v;
    }
    if (n3 != 7) ok = 0;
    for (int j = 0; j < n3; j++)
        if (fabs(out3[j] - in3[j]) > 1e-6f) ok = 0;

    /* Gap/reset re-arms the one-sample lookahead buffer. */
    fm_cvbs_reset_line(&d);
    if (d.desp_count != 0) ok = 0;
    float v = 0.0f;
    if (fm_cvbs_despike_sample_test(&d, 0.0f, &v) != 0) ok = 0;
    if (fm_cvbs_despike_sample_test(&d, 0.0f, &v) != 1 || fabs(v) > 1e-7f) ok = 0;

    /* OFF is a strict passthrough. */
    fm_cvbs_set_despiker(&d, CVBS_DESPIKER_OFF);
    if (fm_cvbs_despike_sample_test(&d, 1.25f, &v) != 1 || fabs(v - 1.25f) > 1e-6f)
        ok = 0;

    return ok;
}

static int test_dsp_phase_impulse_filter(void)
{
    int ok = 1;
    int8_t o;

    /* A +60/-60 opposite pair is removed on both sides. */
    o = fm_cvbs_phase_impulse_test(0, 60, -60);   if (o != 0) ok = 0;
    o = fm_cvbs_phase_impulse_test(60, -60, 0);   if (o != 0) ok = 0;

    /* Same-sign monotonic steps and sub-threshold pairs are untouched. */
    o = fm_cvbs_phase_impulse_test(0, 60, 20);    if (o != 60) ok = 0;
    o = fm_cvbs_phase_impulse_test(0, 30, -30);   if (o != 30) ok = 0;
    o = fm_cvbs_phase_impulse_test(3, 3, 3);      if (o != 3) ok = 0;

    /* Overlapping impulses follow the e[n]=(next-cur)/2 spread: [50,-60,50]
     * becomes [-5,50,-5], removing the spike while keeping a lasting step. */
    o = fm_cvbs_phase_impulse_test(0, 50, -60);   if (o != -5) ok = 0;
    o = fm_cvbs_phase_impulse_test(50, -60, 50);  if (o != 50) ok = 0;
    o = fm_cvbs_phase_impulse_test(-60, 50, 0);   if (o != -5) ok = 0;

    /* Mode selection: IMPULSE is accepted; invalid values fall back to NEIGHBOR. */
    fm_cvbs_demod_t d;
    fm_cvbs_init(&d, 15360000u, 1);
    fm_cvbs_set_despiker(&d, CVBS_DESPIKER_IMPULSE);
    if (d.despiker_mode != CVBS_DESPIKER_IMPULSE) ok = 0;
    fm_cvbs_set_despiker(&d, (cvbs_despiker_t)99);
    if (d.despiker_mode != CVBS_DESPIKER_NEIGHBOR) ok = 0;
    return ok;
}

static int test_dsp_impulse_integration(const uint32_t *ref_img)
{
    if (!ref_img) return 0;
    const uint32_t fs = 15360000u;
    const double line = (double)fs / 15734.2657;
    const int n_fields = 5;
    uint32_t nsamp = 0;
    g_rng = 0x13572468u;
    int16_t *iq = synthesize_ntsc_fm_iq(ref_img, fs, n_fields, 28.0f,
                                        180000.0f, 4000000.0f, 1, &nsamp);
    if (!iq) return 1;
    int8_t *clean_ph = iq_to_fm_s8(iq, nsamp);
    free(iq);
    if (!clean_ph) return 1;
    int8_t *bad = malloc(nsamp);
    if (!bad) { free(clean_ph); return 1; }
    memcpy(bad, clean_ph, nsamp);

    /* Inject one-sample phase impulses (+80/-80 delta pair) about every
     * 1500 samples in the active picture part of lines 24..238. */
    uint32_t injected = 0;
    for (uint32_t k = 1; k + 3u < nsamp; k += 1499u) {
        double line_f = (double)k / line;
        int lf = (int)line_f;
        int line_in_field = lf % 262;
        double us_exact = ((double)k - (double)lf * line) / (double)fs * 1e6;
        if (line_in_field >= 24 && line_in_field < 238 &&
            us_exact > 12.0 && us_exact < 58.0) {
            int amp = (injected & 1u) ? -80 : 80;
            bad[k] = (int8_t)(uint8_t)((uint8_t)bad[k] + (uint8_t)amp);
            bad[k + 1u] = (int8_t)(uint8_t)((uint8_t)bad[k + 1u] -
                                             (uint8_t)amp);
            injected++;
        }
    }

    static const cvbs_despiker_t modes[5] = {
        CVBS_DESPIKER_OFF, CVBS_DESPIKER_IMPULSE,
        CVBS_DESPIKER_OFF, CVBS_DESPIKER_NEIGHBOR, CVBS_DESPIKER_IMPULSE
    };
    static uint32_t fb_clean[640 * 240], fb_clean_imp[640 * 240];
    static uint32_t fb_off[640 * 240], fb_nb[640 * 240], fb_imp[640 * 240];
    uint32_t *fbs[5] = { fb_clean, fb_clean_imp, fb_off, fb_nb, fb_imp };
    uint32_t fields[5];
    double ms[5];
    for (int c = 0; c < 5; c++) {
        cvbs_despiker_t mode = modes[c];
        const int8_t *ph = (c < 2) ? clean_ph : bad;
        fm_cvbs_demod_t d;
        fm_cvbs_init(&d, fs, 1);
        fm_cvbs_set_std(&d, CVBS_STD_NTSC);
        fm_cvbs_set_deemph(&d, CVBS_DEEMPH_OFF);
        fm_cvbs_set_despiker(&d, mode);
        fm_cvbs_set_pq_mode(&d, CVBS_PQ_AUTO);
        fm_cvbs_set_vbi_blank(&d, 0);
        double t0 = now_ms();
        fields[c] = (uint32_t)fm_cvbs_process_phase_i8(&d, ph, nsamp);
        ms[c] = now_ms() - t0;
        memcpy(fbs[c], d.fb, (size_t)640 * 240 * sizeof(uint32_t));
    }
    double psnr_clean_imp = compute_luma_psnr(fb_clean, fb_clean_imp);
    double psnr_off = compute_luma_psnr(fb_clean, fb_off);
    double psnr_nb  = compute_luma_psnr(fb_clean, fb_nb);
    double psnr_imp = compute_luma_psnr(fb_clean, fb_imp);
    long bad_px[3] = { 0, 0, 0 };
    const uint32_t *fbs_bad[3] = { fb_off, fb_nb, fb_imp };
    for (int c = 0; c < 3; c++) {
        for (int y = 10; y < 230; y++) {
            for (int x = 20; x < 620; x++) {
                uint32_t a = fb_clean[y * 640 + x];
                uint32_t b = fbs_bad[c][y * 640 + x];
                int la = 77 * (int)((a >> 16) & 255) + 150 * (int)((a >> 8) & 255) +
                         29 * (int)(a & 255);
                int lb = 77 * (int)((b >> 16) & 255) + 150 * (int)((b >> 8) & 255) +
                         29 * (int)(b & 255);
                int d = (la - lb) >> 8;
                if (d < 0) d = -d;
                if (d > 8) bad_px[c]++;
            }
        }
    }
    printf("  phase impulses (%u injected, 28 dB): clean->impulse %.2f dB, "
           "corrupt off %.2f dB, neighbor %.2f dB, impulse %.2f dB; "
           "vis px >8 off=%ld neighbor=%ld impulse=%ld; "
           "off %.2f ms/field, impulse %.2f ms/field\n",
           injected, psnr_clean_imp, psnr_off, psnr_nb, psnr_imp,
           bad_px[0], bad_px[1], bad_px[2],
           ms[2] / n_fields, ms[4] / n_fields);
    int ok = 1;
    if (fields[0] < (uint32_t)(n_fields - 1)) ok = 0;
    if (psnr_clean_imp < 50.0) ok = 0;
    if (!isfinite(psnr_off) || !isfinite(psnr_imp) || psnr_imp <= psnr_off + 0.25)
        ok = 0;
    if (psnr_imp < psnr_nb + 0.5) ok = 0;
    if (bad_px[2] >= bad_px[0] || bad_px[2] >= bad_px[1]) ok = 0;
    free(bad);
    free(clean_ph);
    if (!ok) fprintf(stderr, "FAIL TEST23 phase impulse integration\n");
    return !ok;
}

static int test_dsp_temporal_and_hold(void)
{
    static uint32_t hist[2 * CVBS_OUT_H_MAX * CVBS_OUT_W];
    static uint32_t row[CVBS_OUT_W];
    fm_cvbs_demod_t d;
    int ok = 1;

    fm_cvbs_init(&d, 15360000u, 1);
    fm_cvbs_temporal_attach(&d, hist, 1);
    d.tf_on = 1;
    d.hold_lost_on = 1;
    d.out_h = 240;
    d.field_parity = 0;

    for (int x = 0; x < CVBS_OUT_W; x++)
        row[x] = 0xff646464u; /* luma 100 */
    fm_cvbs_temporal_row_test(&d, row, 10, 0);
    int64_t sum0 = 0;
    for (int x = 0; x < CVBS_OUT_W; x++) {
        if (row[x] != 0xff646464u) ok = 0;
        sum0 += (int64_t)((row[x] >> 16) & 0xffu);
    }

    /* Still line with small noise: temporal mixing must pull it toward the
     * previous frame and reduce variance. */
    for (int x = 0; x < CVBS_OUT_W; x++) {
        int v = 100 + ((x & 1) ? 2 : -2);
        row[x] = 0xff000000u | ((uint32_t)v << 16) | ((uint32_t)v << 8) | (uint32_t)v;
    }
    fm_cvbs_temporal_row_test(&d, row, 10, 0);
    int mixed = 0;
    double var_in = 0.0, var_out = 0.0;
    for (int x = 0; x < CVBS_OUT_W; x++) {
        int in = 100 + ((x & 1) ? 2 : -2);
        int v = (int)((row[x] >> 16) & 0xffu);
        if (v != in) mixed = 1;
        var_in += (in - 100.0) * (in - 100.0);
        var_out += (v - 100.0) * (v - 100.0);
    }
    if (!mixed || !(var_out < var_in * 0.6)) ok = 0;

    /* Moving feature (large local difference) is left untouched. */
    for (int x = 0; x < CVBS_OUT_W; x++) row[x] = 0xffc8c8c8u; /* 200 vs 100 */
    fm_cvbs_temporal_row_test(&d, row, 10, 0);
    for (int x = 0; x < CVBS_OUT_W; x++)
        if (row[x] != 0xffc8c8c8u) ok = 0;

    /* Parity 1 has no history yet: first row is stored verbatim, never mixed
     * with parity 0. */
    for (int x = 0; x < CVBS_OUT_W; x++) row[x] = 0xff1e1e1eu;
    fm_cvbs_temporal_row_test(&d, row, 10, 1);
    for (int x = 0; x < CVBS_OUT_W; x++)
        if (row[x] != 0xff1e1e1eu) ok = 0;

    /* Lost-line hold: two fields of the same parity show the saved line, the
     * third stops holding it. */
    fm_cvbs_demod_t h;
    fm_cvbs_init(&h, 15360000u, 1);
    fm_cvbs_temporal_attach(&h, hist, 1);
    h.out_h = 240;
    h.field_parity = 0;
    for (int x = 0; x < CVBS_OUT_W; x++)
        row[x] = 0xff3c3c3cu;
    fm_cvbs_temporal_row_test(&h, row, 20, 0);
    for (int pass = 0; pass < 3; pass++) {
        memset(h.row_written, 0, sizeof(h.row_written));
        h.row_interp[20] = 0;
        h.fb[20 * CVBS_OUT_W + 5] = 0xff000000u;
        fm_cvbs_interp_test(&h);
        uint32_t got = h.fb[20 * CVBS_OUT_W + 5];
        if (pass < 2) {
            if (got != 0xff3c3c3cu) ok = 0;
        } else if (got != 0xff000000u) {
            ok = 0;
        }
    }
    (void)sum0;
    return ok ? 0 : 1;
}

static int run_dsp_tests(const uint32_t *ref_img)
{
    struct {
        const char *name;
        uint32_t fs;
        cvbs_std_t std;
        cvbs_deemph_t mode;
        double f_chroma;
        double target_db;
    } cases[] = {
        { "NTSC 15.36", 15360000u, CVBS_STD_NTSC, CVBS_DEEMPH_NTSC, 3579545.45, -12.7 },
        { "PAL 15.36",  15360000u, CVBS_STD_PAL,  CVBS_DEEMPH_PAL,  4433618.75, -14.1 },
        { "NTSC 30.72", 30720000u, CVBS_STD_NTSC, CVBS_DEEMPH_NTSC, 3579545.45, -12.7 },
        { "PAL 30.72",  30720000u, CVBS_STD_PAL,  CVBS_DEEMPH_PAL,  4433618.75, -14.1 },
    };
    int failures = 0;

    printf("TEST23 DSP de-emphasis / neighbor despiker:\n");
    for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
        fm_cvbs_demod_t d;
        fm_cvbs_init(&d, cases[c].fs, 1);
        fm_cvbs_set_std(&d, cases[c].std);
        fm_cvbs_set_deemph(&d, cases[c].mode);
        int active_ok = (d.deemph_active && !d.deemph_bypass);
        double dc_db = test_dsp_deemph_dc_db(&d);
        double gain_db = test_dsp_deemph_gain_db(&d, cases[c].f_chroma);
        printf("  %-10s shelf: active=%d DC=%.3f dB @%.2f MHz=%.2f dB (target %.1f dB)\n",
               cases[c].name, active_ok, dc_db, cases[c].f_chroma / 1e6,
               gain_db, cases[c].target_db);
        if (!active_ok || fabs(dc_db) > 0.05 ||
            fabs(gain_db - cases[c].target_db) > 0.60) {
            fprintf(stderr, "FAIL TEST23 deemph %s\n", cases[c].name);
            failures++;
        }

        fm_cvbs_demod_t di;
        fm_cvbs_init(&di, cases[c].fs, 1);
        fm_cvbs_set_std(&di, cases[c].std);
        fm_cvbs_set_deemph(&di, cases[c].mode);
        int imp_ok = test_dsp_deemph_impulse(&di);
        printf("  %-10s impulse/stability/reset: %s\n",
               cases[c].name, imp_ok ? "ok" : "FAIL");
        if (!imp_ok) {
            fprintf(stderr, "FAIL TEST23 impulse %s\n", cases[c].name);
            failures++;
        }
    }

    int modes_ok = test_dsp_modes();
    printf("  de-emphasis mode selection/7.68M bypass: %s\n", modes_ok ? "ok" : "FAIL");
    if (!modes_ok) {
        fprintf(stderr, "FAIL TEST23 deemph modes\n");
        failures++;
    }

    int desp_ok = test_dsp_despiker();
    printf("  neighbor despiker spikes/average/OSD edge/reset: %s\n",
           desp_ok ? "ok" : "FAIL");
    if (!desp_ok) {
        fprintf(stderr, "FAIL TEST23 neighbor despiker\n");
        failures++;
    }

    int impf_ok = test_dsp_phase_impulse_filter();
    printf("  phase impulse pair filter (pairs/monotonic/overlap/mode): %s\n",
           impf_ok ? "ok" : "FAIL");
    if (!impf_ok) {
        fprintf(stderr, "FAIL TEST23 phase impulse filter\n");
        failures++;
    }
    failures += test_dsp_impulse_integration(ref_img);

    /* Integration smoke: live defaults (AUTO + NEIGHBOR) decode a synthetic
     * NTSC fixture without crashing or losing sync.  Colour is not asserted
     * because this unfiltered fixture was not pre-emphasised. */
    if (ref_img) {
        uint32_t nsamp = 0;
        g_rng = 0x13572468u;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 25.0f,
                                            180000.0f, 4000000.0f, 1, &nsamp);
        if (!iq) {
            failures++;
        } else {
            fm_cvbs_demod_t d;
            fm_cvbs_init(&d, 15360000u, 1);
            int fields = fm_cvbs_process_i16(&d, iq, nsamp);
            double psnr = compute_luma_psnr(ref_img, d.fb);
            printf("  live-default integration: fields=%d hsync=%u psnr=%.2f dB\n",
                   fields, d.hsync_count, psnr);
            if (fields < 2 || d.hsync_count < 550 || !isfinite(psnr)) {
                fprintf(stderr, "FAIL TEST23 live-default integration\n");
                failures++;
            }
            free(iq);
        }
    }

    /* Watch-mode capture drops: one ~198-sample gap every 11 lines.  The
     * shortened line must still be concealed into a full fast-path row rather
     * than falling back to the scalar short-line path. */
    if (ref_img) {
        uint32_t nsamp = 0;
        g_rng = 0x13572468u;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 4, 25.0f,
                                            180000.0f, 4000000.0f, 1, &nsamp);
        int8_t *ph = iq ? iq_to_fm_s8(iq, nsamp) : NULL;
        if (!iq || !ph) {
            failures++;
        } else {
            const double line = 15360000.0 / 15734.2657;
            int8_t *dropped = (int8_t *)malloc(nsamp + 1024u);
            uint32_t dn = 0;
            int lines = (int)((double)nsamp / line);
            if (dropped) {
                for (int li = 0; li < lines; li++) {
                    uint32_t a = (uint32_t)llround(li * line);
                    uint32_t b = (uint32_t)llround((li + 1) * line);
                    if (a >= nsamp) break;
                    if (b > nsamp) b = nsamp;
                    uint32_t len = b - a;
                    if ((li % 11) == 10 && len > 300u) len -= 198u;
                    memcpy(dropped + dn, ph + a, len);
                    dn += len;
                }
                uint32_t a = (uint32_t)llround(lines * line);
                if (a < nsamp) {
                    memcpy(dropped + dn, ph + a, nsamp - a);
                    dn += nsamp - a;
                }
                fm_cvbs_demod_t d;
                fm_cvbs_init(&d, 15360000u, 1);
                fm_cvbs_set_deemph(&d, CVBS_DEEMPH_OFF);
                fm_cvbs_set_despiker(&d, CVBS_DESPIKER_OFF);
                fm_cvbs_set_pq_mode(&d, CVBS_PQ_AUTO);
                fm_cvbs_push_phase_i8(&d, dropped, dn, 1);
                double psnr = compute_luma_psnr(ref_img, d.fb);
                printf("  watch 198-sample drops: fields=%u rows=%u lock=%d color=%d psnr=%.2f dB\n",
                       d.frames_completed, d.rows_last_field, d.hsync_locked,
                       d.color_locked, psnr);
                if (d.frames_completed < 3u || d.rows_last_field < 235u ||
                    !d.hsync_locked || psnr < 18.0) {
                    fprintf(stderr, "FAIL TEST23 watch drops\n");
                    failures++;
                }
            } else {
                failures++;
            }
            free(dropped);
            free(ph);
            free(iq);
        }
    }

    {
        int tr = test_dsp_temporal_and_hold();
        printf("TEST24 temporal filter + lost-line hold: %s\n", tr ? "FAIL" : "PASS");
        failures += tr;
    }

    return failures != 0;
}
#endif


/* ---- Rolling-strip publication hook integration test (--strips) ---- */
#define STRIP_TEST_MAX_FIELDS 64
static odji_canvas_shm_ext_t *g_st_ext;
static strip_pub_t g_st_pub;
static uint32_t g_st_now;
static uint32_t g_st_geom[STRIP_TEST_MAX_FIELDS];
static uint8_t  g_st_geom_set[STRIP_TEST_MAX_FIELDS];
static int      g_st_prov_events[STRIP_TEST_MAX_FIELDS];
static int      g_st_covered_rows[STRIP_TEST_MAX_FIELDS];
static uint64_t g_st_hash[STRIP_TEST_MAX_FIELDS];
static uint8_t  g_st_hash_set[STRIP_TEST_MAX_FIELDS];
static uint32_t g_st_last_seen_ev;
static int      g_st_prev_final;
static int      g_st_errors;
static int      g_st_pal_mode;
static uint32_t g_st_test_now(void *ctx) { (void)ctx; return ++g_st_now; }

static void strip_test_hook(void *ctx, fm_cvbs_demod_t *d, int event)
{
    (void)ctx;
    strip_pub_t *p = &g_st_pub;
    if (event == FM_CVBS_PUB_FIELD_START) {
        p->min_rows = 180u;
        strip_pub_set_meta(p, 1u, 5804u, (odji_i32)d->est_snr_db, 0u,
                           d->color_locked ? 100u : 80u, 0x5151u);
        strip_pub_field_start(p, d);
        uint32_t s = p->current_field_id;
        if (s < STRIP_TEST_MAX_FIELDS) {
            g_st_geom[s] = odji_canvas_geometry_pack(p->src_h, p->std, p->parity,
                                                      p->par_vshift, p->pq_mode);
            g_st_geom_set[s] = 1;
            g_st_prov_events[s] = 0;
        }
        g_st_last_seen_ev = p->strip_event_seq;
    } else if (event == FM_CVBS_PUB_ROW_DONE) {
        strip_pub_row(p, d);
        if (p->strip_event_seq != g_st_last_seen_ev) {
            uint32_t s = p->current_field_id;
            if (s < STRIP_TEST_MAX_FIELDS) g_st_prov_events[s]++;
            g_st_last_seen_ev = p->strip_event_seq;
        }
    } else if (event == FM_CVBS_PUB_FIELD_FINAL) {
        p->min_rows = 180u;
        strip_pub_set_meta(p, 1u, 5804u, (odji_i32)d->est_snr_db, 0u,
                           d->color_locked ? 100u : 80u, 0x5151u);
        strip_pub_field_final(p, d);
        uint32_t s = p->current_field_id;
        if (s < STRIP_TEST_MAX_FIELDS && !g_st_geom_set[s]) {
            g_st_geom[s] = odji_canvas_geometry_pack(p->src_h, p->std, p->parity,
                                                      p->par_vshift, p->pq_mode);
            g_st_geom_set[s] = 1;
            g_st_prov_events[s] = 0;
        }
        if ((int)p->frames_final != g_st_prev_final) {
            g_st_prev_final = p->frames_final;
            static odji_canvas_shm_t snap;
            static uint32_t ref[ODJI_CANVAS_PIXELS];
            if (odji_canvas_shm_read(&g_st_ext->base, &snap, 3) != 0) {
                g_st_errors++;
            } else {
                if (snap.hdr.reserved[1] != s) g_st_errors++;
                if (snap.hdr.reserved[3] != p->epoch) g_st_errors++;
                fm_cvbs_blit_fb_640x360(d->fb, p->src_h, p->pq_mode,
                                        p->par_vshift, ref, ODJI_CANVAS_W);
                int cov_rows = 0;
                uint32_t bc = g_st_ext->strips.hdr.band_count;
                for (uint32_t i = 0; i < bc; i++) {
                    odji_canvas_strip_band_t bd;
                    static uint32_t stage[ODJI_CANVAS_STRIP_MAX_ROWS * ODJI_CANVAS_W];
                    if (odji_canvas_strip_read_band(g_st_ext, i, &bd, stage) != 0) {
                        g_st_errors++;
                        continue;
                    }
                    if (bd.row0 >= bd.row1 || bd.row1 > ODJI_CANVAS_H ||
                        bd.row1 - bd.row0 > ODJI_CANVAS_STRIP_MAX_ROWS) {
                        g_st_errors++;
                        continue;
                    }
                    if (bd.epoch != p->epoch) g_st_errors++;
                    if (g_st_pal_mode) {
                        if (!(bd.flags & ODJI_STRIP_FLAG_PAL)) g_st_errors++;
                    } else if (bd.flags & ODJI_STRIP_FLAG_PAL) {
                        g_st_errors++;
                    }
                    if (bd.field_id < STRIP_TEST_MAX_FIELDS &&
                        g_st_geom_set[bd.field_id] &&
                        bd.geometry != g_st_geom[bd.field_id])
                        g_st_errors++;
                    if (bd.field_id != s) continue;
                    for (uint32_t y = bd.row0; y < bd.row1; y++) {
                        uint32_t bit = y - bd.row0;
                        if (!(bd.coverage[bit >> 5] & (1u << (bit & 31u)))) continue;
                        if (memcmp(&snap.pixels[y * ODJI_CANVAS_W],
                                   &ref[y * ODJI_CANVAS_W],
                                   ODJI_CANVAS_W * sizeof(uint32_t)) != 0)
                            g_st_errors++;
                        cov_rows++;
                    }
                }
                if (s < STRIP_TEST_MAX_FIELDS) g_st_covered_rows[s] = cov_rows;
                uint64_t h = 1469598103934665603ULL;
                for (uint32_t y = 0; y < ODJI_CANVAS_H; y += 3)
                    for (uint32_t x = 0; x < ODJI_CANVAS_W; x += 29)
                        h = (h ^ snap.pixels[(size_t)y * ODJI_CANVAS_W + x]) *
                            1099511628211ULL;
                if (s < STRIP_TEST_MAX_FIELDS) {
                    g_st_hash[s] = h;
                    g_st_hash_set[s] = 1;
                }
            }
        }
    } else if (event == FM_CVBS_PUB_ABORT) {
        strip_pub_abort(p);
    }
}

static int run_strip_field_set(int pal, int n_fields, const char *label)
{
    g_st_now = 0;
    g_st_last_seen_ev = 0;
    g_st_prev_final = 0;
    g_st_errors = 0;
    g_st_pal_mode = pal;
    memset(g_st_geom, 0, sizeof g_st_geom);
    memset(g_st_geom_set, 0, sizeof g_st_geom_set);
    memset(g_st_prov_events, 0, sizeof g_st_prov_events);
    memset(g_st_covered_rows, 0, sizeof g_st_covered_rows);
    memset(g_st_hash, 0, sizeof g_st_hash);
    memset(g_st_hash_set, 0, sizeof g_st_hash_set);
    memset(g_st_ext, 0, sizeof(*g_st_ext));
    strip_pub_init(&g_st_pub, g_st_ext, 8u, 180u, 0x5151u, g_st_test_now, 0);

    fm_cvbs_demod_t d;
    fm_cvbs_init(&d, 15360000u, 0);
    fm_cvbs_set_std(&d, pal ? CVBS_STD_PAL : CVBS_STD_NTSC);
    fm_cvbs_set_pq_mode(&d, CVBS_PQ_AUTO);
    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_OFF);
    fm_cvbs_set_despiker(&d, CVBS_DESPIKER_OFF);
    fm_cvbs_set_pub_hook(&d, strip_test_hook, NULL);

    uint32_t nsamp = 0;
    g_rng = pal ? 0x2468ace1u : 0x13572468u;
    int16_t *iq = synthesize_fm_iq_vary(n_fields, pal, 28.0f, &nsamp);
    if (!iq) return 1;
    fm_cvbs_process_i16(&d, iq, nsamp);
    free(iq);

    int prov_fields = 0, max_prov = 0, hash_fields = 0, hash_diffs = 0;
    uint64_t prev_hash = 0;
    int have_prev = 0;
    int min_cov = 1000000;
    for (uint32_t s = 1; s < STRIP_TEST_MAX_FIELDS; s++) {
        if (g_st_prov_events[s] > 0) {
            prov_fields++;
            if (g_st_prov_events[s] > max_prov) max_prov = g_st_prov_events[s];
        }
        if (g_st_hash_set[s]) {
            hash_fields++;
            if (g_st_covered_rows[s] < min_cov) min_cov = g_st_covered_rows[s];
            if (have_prev && g_st_hash[s] != prev_hash) hash_diffs++;
            prev_hash = g_st_hash[s];
            have_prev = 1;
        }
    }
    int ok = (g_st_errors == 0) && (g_st_pub.frames_final >= 2) &&
             (g_st_pub.bands_published >= (uint32_t)(g_st_pub.frames_final * 6u)) &&
             (prov_fields >= 1) && (max_prov >= 4) &&
             (hash_fields >= 2) && (hash_diffs >= 1) && (min_cov >= 200) &&
             !g_st_pub.legacy_dirty;
    printf("  strip %s: fields=%u bands=%u repair=%u prov_fields=%d max_prov=%d "
           "hashes=%d diffs=%d min_cov=%d errors=%d\n",
           label, g_st_pub.frames_final, g_st_pub.bands_published,
           g_st_pub.bands_repair, prov_fields, max_prov, hash_fields,
           hash_diffs, min_cov == 1000000 ? 0 : min_cov, g_st_errors);
    if (!ok) {
        fprintf(stderr, "FAIL strip %s\n", label);
        return 1;
    }
    return 0;
}

/* Streaming chunk test: 3 ms until_field calls leave NEON pixel batches
 * queued across chunks (batching stays enabled) while V-sync drains before
 * finish_rows.  Output must be byte-identical to the regular push path. */
static uint64_t g_chunk_hash[16];
static int      g_chunk_rows[16];
static int      g_chunk_n;

static void chunk_hash_hook(void *ctx, fm_cvbs_demod_t *d, int event)
{
    (void)ctx;
    if (event == FM_CVBS_PUB_FIELD_FINAL) {
        if (g_chunk_n >= 16) return;
        int h = d->out_h > 0 ? d->out_h : 240;
        uint64_t hv = 1469598103934665603ULL;
        const uint32_t *fb = d->fb;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < CVBS_OUT_W; x++) {
                hv = (hv ^ fb[(size_t)y * CVBS_OUT_W + x]) * 1099511628211ULL;
            }
        }
        g_chunk_hash[g_chunk_n] = hv;
        g_chunk_rows[g_chunk_n] = d->rows_last_field;
        g_chunk_n++;
    }
}

static int run_chunk_stream_test(void)
{
    uint32_t nsamp = 0;
    g_rng = 0x13572468u;
    int16_t *iq = synthesize_fm_iq_vary(4, 0, 28.0f, &nsamp);
    if (!iq) return 1;
    int8_t *ph = iq_to_fm_s8(iq, nsamp);
    free(iq);
    if (!ph) return 1;

    uint64_t ref_hash[16];
    int ref_rows[16];
    int ref_n;

    fm_cvbs_demod_t d;
    fm_cvbs_init(&d, 15360000u, 0);
    fm_cvbs_set_std(&d, CVBS_STD_NTSC);
    fm_cvbs_set_pq_mode(&d, CVBS_PQ_AUTO);
    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_OFF);
    fm_cvbs_set_despiker(&d, CVBS_DESPIKER_OFF);
    fm_cvbs_set_pub_hook(&d, chunk_hash_hook, NULL);
    g_chunk_n = 0;
    uint32_t off = 0, seq = 1;
    while (off < nsamp) {
        uint32_t n = nsamp - off;
        if (n > 262144u) n = 262144u;
        fm_cvbs_push_phase_i8(&d, ph + off, n, seq++);
        off += n;
    }
    ref_n = g_chunk_n > 16 ? 16 : g_chunk_n;
    for (int i = 0; i < ref_n; i++) { ref_hash[i] = g_chunk_hash[i]; ref_rows[i] = g_chunk_rows[i]; }

    fm_cvbs_init(&d, 15360000u, 0);
    fm_cvbs_set_std(&d, CVBS_STD_NTSC);
    fm_cvbs_set_pq_mode(&d, CVBS_PQ_AUTO);
    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_OFF);
    fm_cvbs_set_despiker(&d, CVBS_DESPIKER_OFF);
    fm_cvbs_set_pub_hook(&d, chunk_hash_hook, NULL);
    g_chunk_n = 0;
    off = 0; seq = 1;
    while (off < nsamp) {
        uint32_t n = nsamp - off;
        if (n > 46080u) n = 46080u;
        uint32_t used = 0;
        fm_cvbs_push_phase_i8_until_field(&d, ph + off, n, seq++, &used);
        if (used == 0u) break;
        off += used;
    }
    fm_cvbs_flush_fb(&d);
    free(ph);

    int ok = (ref_n >= 2) && (g_chunk_n == ref_n);
    for (int i = 0; ok && i < ref_n; i++)
        if (g_chunk_hash[i] != ref_hash[i] || g_chunk_rows[i] != ref_rows[i]) ok = 0;
    printf("  chunk stream: fields=%d/%d rows=%d hash_match=%d\n",
           g_chunk_n, ref_n, ref_n ? ref_rows[0] : 0, ok);
    if (!ok) {
        fprintf(stderr, "FAIL chunk stream\n");
        return 1;
    }
    return 0;
}

static int run_strip_tests(void)
{
    g_st_ext = (odji_canvas_shm_ext_t *)mmap(NULL, sizeof(*g_st_ext),
                                             PROT_READ | PROT_WRITE,
                                             MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (g_st_ext == MAP_FAILED) {
        fprintf(stderr, "mmap failed for strip test\n");
        return 1;
    }
    int failures = 0;
    failures += run_strip_field_set(0, 6, "NTSC moving bars");
    failures += run_strip_field_set(1, 5, "PAL  moving bars");
    failures += run_chunk_stream_test();
    munmap(g_st_ext, sizeof(*g_st_ext));
    if (failures == 0)
        printf("fm_cvbs rolling-strip hook test: ALL PASS\n");
    return failures ? 1 : 0;
}

/* TEST25: bounded mid-field sample-deletion repair.
 * Delete exactly 30,720 samples (X164 2.000 ms pause) at three different
 * active rows/fractional phases; repaired fields must keep nominal line count,
 * place the post-gap marker within +/-1 row, cover the bounded hole from
 * same-parity history, and never fabricate repair events on clean fields.
 * A two-cut field must be marked ambiguous (fail closed) and gaprepair off must
 * restore the legacy short-field behaviour. */
#define GAP_TEST_MAX_FIELDS 64
typedef struct {
    int lines, rows, interp, held, ge, ghold, black, bright, gapsamp;
} gap_test_rec_t;
static gap_test_rec_t g_gap_rec[GAP_TEST_MAX_FIELDS];
static int g_gap_rec_n;
static uint32_t g_gap_hist[2 * CVBS_OUT_H_MAX * CVBS_OUT_W];

static int gap_test_bright_row(const fm_cvbs_demod_t *d)
{
    int best = -1;
    unsigned bestv = 0;
    for (int y = 0; y < d->out_h; y++) {
        unsigned sum = 0;
        for (int x = 0; x < 640; x += 8)
            sum += (unsigned)((d->fb[y * 640 + x] >> 16) & 0xffu);
        if (sum > bestv) { bestv = sum; best = y; }
    }
    return best;
}

static void gap_test_hook(void *ctx, fm_cvbs_demod_t *d, int event)
{
    (void)ctx;
    if (event != FM_CVBS_PUB_FIELD_FINAL) return;
    if (g_gap_rec_n >= GAP_TEST_MAX_FIELDS) return;
    gap_test_rec_t *r = &g_gap_rec[g_gap_rec_n++];
    r->lines = d->cur_line;
    r->rows = d->rows_last_field;
    r->interp = d->rows_interp;
    r->held = d->rows_held;
    r->ge = d->gap_events_last;
    r->ghold = d->rows_gap_held;
    r->black = d->black_rows;
    r->bright = gap_test_bright_row(d);
    r->gapsamp = (int)d->vsync_gap_samples;
}

static int gap_test_run(const int8_t *ph, uint32_t n, int repair_on,
                        gap_test_rec_t *out, int *out_n)
{
    fm_cvbs_demod_t d;
    fm_cvbs_init(&d, 15360000u, 1);
    fm_cvbs_set_std(&d, CVBS_STD_NTSC);
    fm_cvbs_set_deemph(&d, CVBS_DEEMPH_OFF);
    fm_cvbs_set_despiker(&d, CVBS_DESPIKER_OFF);
    fm_cvbs_set_pq_mode(&d, CVBS_PQ_SHARP);
    fm_cvbs_set_gap_repair(&d, repair_on);
    memset(g_gap_hist, 0, sizeof(g_gap_hist));
    fm_cvbs_temporal_attach(&d, g_gap_hist, 0);
    fm_cvbs_set_pub_hook(&d, gap_test_hook, NULL);
    g_gap_rec_n = 0;
    uint32_t off = 0, seq = 1;
    while (off < n) {
        uint32_t c = n - off;
        if (c > 46080u) c = 46080u;
        fm_cvbs_push_phase_i8(&d, ph + off, c, seq++);
        off += c;
    }
    fm_cvbs_flush_fb(&d);
    int cnt = g_gap_rec_n < GAP_TEST_MAX_FIELDS ? g_gap_rec_n : GAP_TEST_MAX_FIELDS;
    if (out) memcpy(out, g_gap_rec, (size_t)cnt * sizeof(out[0]));
    if (out_n) *out_n = cnt;
    return 0;
}

static int run_gap_repair_tests(void)
{
    const int nfields = 36;
    uint32_t nsamp = 0;
    g_rng = 0x13572468u;
    int16_t *iq = synthesize_fm_iq_vary(nfields, 0, 28.0f, &nsamp);
    if (!iq) return 1;
    int8_t *ph = iq_to_fm_s8(iq, nsamp);
    free(iq);
    if (!ph) return 1;
    const double line = 15360000.0 / 15734.2657;
    const double field_len = 262.0 * line;
    const struct { int fld, line; double frac; } cuts[3] = {
        { 7, 50, 0.30 }, { 19, 70, 0.20 }, { 31, 30, 0.70 }
    };
    uint32_t cpos[3];
    for (int i = 0; i < 3; i++)
        cpos[i] = (uint32_t)((double)cuts[i].fld * field_len +
                             (double)cuts[i].line * line +
                             cuts[i].frac * line);
    if (cpos[0] > cpos[1] || cpos[1] > cpos[2]) { free(ph); return 1; }

    static gap_test_rec_t clean[GAP_TEST_MAX_FIELDS], bad[GAP_TEST_MAX_FIELDS],
                            off[GAP_TEST_MAX_FIELDS];
    int nclean = 0, nbad = 0, noff = 0;
    gap_test_run(ph, nsamp, 1, clean, &nclean);

    uint32_t dlen = nsamp - 3u * 30720u;
    int8_t *del = (int8_t *)malloc(dlen);
    if (!del) { free(ph); return 1; }
    uint32_t out = 0, prev = 0;
    for (int i = 0; i < 3; i++) {
        memcpy(del + out, ph + prev, cpos[i] - prev);
        out += cpos[i] - prev;
        prev = cpos[i] + 30720u;
    }
    memcpy(del + out, ph + prev, nsamp - prev);
    out += nsamp - prev;
    gap_test_run(del, out, 1, bad, &nbad);
    gap_test_run(del, out, 0, off, &noff);

    int ok = (nclean >= 34) && (nbad == nclean) && (noff == nclean);
    int repaired = 0, clean_ge = 0, off_short = 0, off_ge = 0;
    int ambiguous_ok = 0;
    for (int i = 0; i < nclean; i++) {
        if (clean[i].ge != 0) clean_ge++;
        if (i < nbad) {
            if (bad[i].ge == 1) {
                repaired++;
                int covered = bad[i].rows + bad[i].interp + bad[i].held;
                if (bad[i].lines < 256 || bad[i].lines > 268 ||
                    bad[i].rows < 200 || bad[i].interp > 40 ||
                    covered < 236 || bad[i].black > 8 ||
                    bad[i].ghold < 24 ||
                    abs(bad[i].bright - clean[i].bright) > 1) {
                    fprintf(stderr, "FAIL TEST25 repair field %d: lines=%d rows=%d "
                            "interp=%d held=%d ge=%d ghold=%d bright=%d/%d\n",
                            i, bad[i].lines, bad[i].rows, bad[i].interp,
                            bad[i].held, bad[i].ge, bad[i].ghold,
                            bad[i].bright, clean[i].bright);
                    ok = 0;
                }
            } else if (clean[i].rows >= 200 &&
                       (abs(bad[i].bright - clean[i].bright) > 1 ||
                        bad[i].rows < 236)) {
                fprintf(stderr, "FAIL TEST25 unexpected field %d change: lines=%d "
                        "rows=%d ge=%d bright=%d/%d\n", i, bad[i].lines,
                        bad[i].rows, bad[i].ge, bad[i].bright, clean[i].bright);
                ok = 0;
            }
        }
        if (i < noff) {
            if (off[i].ge != 0) off_ge++;
            if (off[i].lines > 100 && off[i].lines < 250) off_short++;
        }
    }
    if (clean_ge != 0) { fprintf(stderr, "FAIL TEST25 clean false repairs=%d\n", clean_ge); ok = 0; }
    if (repaired != 3) { fprintf(stderr, "FAIL TEST25 repaired=%d (want 3)\n", repaired); ok = 0; }
    if (off_short != 3 || off_ge != 0) {
        fprintf(stderr, "FAIL TEST25 off rollback short=%d ge=%d\n", off_short, off_ge);
        ok = 0;
    }

    /* Two deletions in one field must flag ambiguity (gate will fail closed). */
    {
        uint32_t c1 = (uint32_t)(5.0 * field_len + 30.0 * line + 0.2 * line);
        uint32_t c2 = (uint32_t)(5.0 * field_len + 130.0 * line + 0.6 * line);
        uint32_t n2 = nsamp - 2u * 30720u;
        int8_t *dbl = (int8_t *)malloc(n2);
        if (!dbl) { ok = 0; }
        else {
            uint32_t o = 0;
            memcpy(dbl + o, ph, c1); o += c1;
            memcpy(dbl + o, ph + c1 + 30720u, c2 - c1 - 30720u); o += c2 - c1 - 30720u;
            memcpy(dbl + o, ph + c2 + 30720u, nsamp - c2 - 30720u);
            o += nsamp - c2 - 30720u;
            static gap_test_rec_t dblrec[GAP_TEST_MAX_FIELDS];
            int nd = 0;
            gap_test_run(dbl, o, 1, dblrec, &nd);
            ambiguous_ok = 0;
            for (int i = 0; i < nd; i++) if (dblrec[i].ge >= 2) ambiguous_ok++;
            if (ambiguous_ok != 1) {
                fprintf(stderr, "FAIL TEST25 ambiguous fields=%d (want 1)\n", ambiguous_ok);
                ok = 0;
            }
            free(dbl);
        }
    }
    printf("TEST25 mid-field 30720-sample gap repair: clean_ge=%d repaired=%d "
           "off_short=%d off_ge=%d ambiguous=%d -> %s\n",
           clean_ge, repaired, off_short, off_ge, ambiguous_ok, ok ? "PASS" : "FAIL");
    free(del);
    free(ph);
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
#ifdef ODJI_FM_CVBS_TEST
    if (argc == 2 && !strcmp(argv[1], "--n3-sync")) return run_n3_sync();
    if (argc == 2 && !strcmp(argv[1], "--dsp")) return run_dsp_tests(NULL);
#endif
    if (argc == 2 && !strcmp(argv[1], "--n3-pairs")) return run_n3_pairs(0);
    if (argc == 2 && !strcmp(argv[1], "--n3-quad")) return run_n3_pairs(1);
    if (argc == 2 && !strcmp(argv[1], "--transients")) return run_transients();
    if (argc == 2 && !strcmp(argv[1], "--timing")) return run_timing();
    if (argc == 2 && !strcmp(argv[1], "--diversity")) return run_diversity();
    if (argc == 2 && !strcmp(argv[1], "--strips")) return run_strip_tests();
    const char *ppm_out = (argc > 1) ? argv[1] : NULL;
    const char *sweep_csv = getenv("ODJI_SWEEP_CSV");
    if (sweep_csv) return run_sweep(sweep_csv);

    static uint32_t ref_img[640 * 240];
    static uint32_t out_25db[640 * 240];
    static uint32_t out_10db[640 * 240];
    static uint32_t out_768m[640 * 240];
    double mae_norm = 0.0;   /* progressive-baseline chroma error, set by TEST1 */
    make_ref_image(ref_img);

    if (argc == 2 && (!strcmp(argv[1], "--ap8-fixture") ||
                      !strcmp(argv[1], "--ap8-pal") || !strcmp(argv[1], "--ap8-noisy"))) {
        int pal = !strcmp(argv[1], "--ap8-pal"), noisy = !strcmp(argv[1], "--ap8-noisy");
        static uint32_t pattern[640 * 288];
        for (int y = 0; y < 288; ++y)
            memcpy(pattern+y*640, ref_img+(y%240)*640, 640*sizeof(uint32_t));
        uint32_t n;
        int16_t *iq = synthesize_fm_iq_std(pattern, 15360000u, pal || noisy ? 10 : 60,
                                          noisy ? 8 : 25, 180000, 4000000, 1, 1, 1, pal, &n);
        if (!iq) return 1;
        int8_t *phase = iq_to_fm_s8(iq, n);
        int failed = !phase || fwrite(phase, 1, n, stdout) != n;
        free(phase);
        free(iq);
        return failed;
    }

    int failures = 0;

    /* Test 1: 15.36 MSPS, 25 dB SNR, color ON, +180 kHz LO offset, +/-35% fading */
    {
        uint32_t nsamp = 0;
        const char *dump_cvbs_path = getenv("ODJI_DUMP_CVBS");
        if (dump_cvbs_path) g_cvbs_dump = fopen(dump_cvbs_path, "wb");
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 25.0f, 180000.0f, 4000000.0f, 1, &nsamp);
        if (g_cvbs_dump) { fclose(g_cvbs_dump); g_cvbs_dump = NULL; }
        const char *dump_iq = getenv("ODJI_DUMP_IQ16");
        if (dump_iq) {
            FILE *df = fopen(dump_iq, "wb");
            if (df) {
                for (uint32_t k = 0; k < nsamp; k++) {
                    int16_t w[4] = { iq[2u * k], iq[2u * k + 1u], 0, 0 };
                    fwrite(w, sizeof(int16_t), 4, df);
                }
                fclose(df);
            }
        }
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);

        double t0 = now_ms();
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double dt = now_ms() - t0;
        memcpy(out_25db, d.fb, sizeof(out_25db));
        double psnr = compute_luma_psnr(ref_img, out_25db);
        mae_norm = compute_chroma_mae(ref_img, out_25db);
        double ms_per_field = dt / 3.0;

        printf("TEST1 15.36M 25dB COLOR+FADE+180kHz: fields=%d hsync=%u vsync=%u color=%d psnr=%.2fdB chroma_mae=%.3f time=%.2fms/field (%.1f fps)\n",
               fields, d.hsync_count, d.vsync_count, d.color_locked, psnr, mae_norm, ms_per_field, 1000.0 / ms_per_field);
        if (fields < 2 || d.hsync_count < 600 || d.vsync_count < 2 || !d.color_locked || psnr < 22.0) {
            fprintf(stderr, "FAIL TEST1\n");
            failures++;
        }
        free(iq);
    }

    /* Test 2: 15.36 MSPS, 10 dB SNR (snowy long-range FPV) */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 10.0f, -120000.0f, 4000000.0f, 1, &nsamp);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);

        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        memcpy(out_10db, d.fb, sizeof(out_10db));
        double psnr = compute_luma_psnr(ref_img, out_10db);

        printf("TEST2 15.36M 10dB SNOWY FPV:         fields=%d hsync=%u vsync=%u color=%d psnr=%.2fdB\n",
               fields, d.hsync_count, d.vsync_count, d.color_locked, psnr);
        if (fields < 2 || d.hsync_count < 550 || psnr < 14.0) {
            fprintf(stderr, "FAIL TEST2\n");
            failures++;
        }
        free(iq);
    }

    /* Test 3: 7.68 MSPS (bw_code=3, 30.72 MB/s raw 1-ant), 22 dB SNR, luma */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 7680000u, 3, 22.0f, 90000.0f, 2500000.0f, 1, &nsamp);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 7680000u, 0);

        double t0 = now_ms();
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double dt = now_ms() - t0;
        memcpy(out_768m, d.fb, sizeof(out_768m));
        double psnr = compute_luma_psnr(ref_img, out_768m);
        double ms_per_field = dt / 3.0;

        printf("TEST3  7.68M 22dB BW3 LUMA:          fields=%d hsync=%u vsync=%u psnr=%.2fdB time=%.2fms/field (%.1f fps)\n",
               fields, d.hsync_count, d.vsync_count, psnr, ms_per_field, 1000.0 / ms_per_field);
        if (fields < 2 || d.hsync_count < 600 || psnr < 20.0) {
            fprintf(stderr, "FAIL TEST3\n");
            failures++;
        }
        free(iq);
    }

    /* Test 4: AP FM-S8 route — integer phase LUT + E3T baseband pipeline */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 25.0f, 180000.0f, 4000000.0f, 1, &nsamp);
        int8_t *ph = iq_to_fm_s8(iq, nsamp);
        const char *dump_ph = getenv("ODJI_DUMP_PHASE");
        if (dump_ph) {
            FILE *df = fopen(dump_ph, "wb");
            if (df) { fwrite(ph, 1, nsamp, df); fclose(df); }
        }
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);

        double t0 = now_ms();
        int fields = fm_cvbs_process_phase_i8(&d, ph, nsamp);
        double dt = now_ms() - t0;
        double psnr = compute_luma_psnr(ref_img, d.fb);
        double ms_per_field = dt / 3.0;

        printf("TEST4 15.36M AP8 LUT PHASE:          fields=%d hsync=%u vsync=%u color=%d psnr=%.2fdB time=%.2fms/field (%.1f fps)\n",
               fields, d.hsync_count, d.vsync_count, d.color_locked, psnr, ms_per_field, 1000.0 / ms_per_field);
        if (fields < 2 || d.hsync_count < 550 || d.vsync_count < 1 || psnr < 18.0) {
            fprintf(stderr, "FAIL TEST4\n");
            failures++;
        }
        free(ph);
        free(iq);
    }

    /* Test 5: HOST8 route — 7.68 MSPS int8 I/Q + E3T discriminator */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 7680000u, 3, 25.0f, 90000.0f, 2500000.0f, 1, &nsamp);
        int8_t *iq8 = iq16_to_i8(iq, nsamp, 8);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 7680000u, 1);

        double t0 = now_ms();
        int fields = fm_cvbs_process_i8(&d, iq8, nsamp);
        double dt = now_ms() - t0;
        double psnr = compute_luma_psnr(ref_img, d.fb);
        double ms_per_field = dt / 3.0;

        printf("TEST5  7.68M HOST8 INT8 I/Q:         fields=%d hsync=%u vsync=%u color=%d psnr=%.2fdB time=%.2fms/field (%.1f fps)\n",
               fields, d.hsync_count, d.vsync_count, d.color_locked, psnr, ms_per_field, 1000.0 / ms_per_field);
        if (fields < 2 || d.hsync_count < 550 || d.vsync_count < 1 || psnr < 18.0) {
            fprintf(stderr, "FAIL TEST5\n");
            failures++;
        }
        free(iq8);
        free(iq);
    }

    /* Test 6: AP8 split-block continuity — one long buffer vs 4 KiB chunks */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 25.0f, 180000.0f, 4000000.0f, 1, &nsamp);
        int8_t *ph = iq_to_fm_s8(iq, nsamp);
        fm_cvbs_demod_t d_whole, d_split;
        test_demod_init(&d_whole, 15360000u, 1);
        test_demod_init(&d_split, 15360000u, 1);
        int fields_w = fm_cvbs_process_phase_i8(&d_whole, ph, nsamp);
        int fields_s = 0;
        for (uint32_t off = 0; off < nsamp; off += 4096u) {
            uint32_t n = nsamp - off;
            if (n > 4096u) n = 4096u;
            fields_s += fm_cvbs_process_phase_i8(&d_split, ph + off, n);
        }
        double psnr = compute_luma_psnr(ref_img, d_split.fb);
        int same = memcmp(d_whole.fb, d_split.fb, sizeof(d_whole.fb)) == 0;
        printf("TEST6 AP8 SPLIT 4K BLOCKS:           fields=%d/%d same_fb=%d hsync=%u psnr=%.2fdB\n",
               fields_w, fields_s, same, d_split.hsync_count, psnr);
        if (fields_w != fields_s || !same || d_split.hsync_count < 550 || psnr < 18.0) {
            fprintf(stderr, "FAIL TEST6\n");
            failures++;
        }
        free(ph);
        free(iq);
    }

    /* Test 7: weak chroma band — burst + active chroma at 35% (a real radio chain
     * rolls off 3.58 MHz).  The relative killer must still lock and restore saturation. */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq_opt(ref_img, 15360000u, 3, 25.0f, 180000.0f,
                                                4000000.0f, 1, 0.35f, 0, &nsamp);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double psnr = compute_luma_psnr(ref_img, d.fb);
        double mae  = compute_chroma_mae(ref_img, d.fb);
        double eng  = compute_chroma_energy(d.fb);
        printf("TEST7 WEAK BURST 35%%:                fields=%d color=%d psnr=%.2fdB chroma_mae=%.3f (nom %.3f) chroma=%.3f\n",
               fields, d.color_locked, psnr, mae, mae_norm, eng);
        if (fields < 2 || !d.color_locked || psnr < 22.0 || mae > mae_norm * 1.5 + 0.02 || eng < 0.12) {
            fprintf(stderr, "FAIL TEST7\n");
            failures++;
        }
        free(iq);
    }

    /* Test 8: capture gap — 4 ms of samples dropped mid-field, as between two USB
     * windows.  Lines after the gap must be placed from the next V-sync, not at a
     * guessed row.  Compared against the same stream without the reset. */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 25.0f, 180000.0f,
                                            4000000.0f, 1, &nsamp);
        uint32_t cut = (uint32_t)(1.5 * 262.0 * (15360000.0 / 15734.2657));
        uint32_t gap = 15360000u / 250u;          /* 4 ms */
        uint32_t tail = 15360000u / 125u;         /* 8 ms */
        if (cut + gap + tail > nsamp) { gap = 0; tail = 0; }

        fm_cvbs_demod_t d_bad, d_ok;
        test_demod_init(&d_bad, 15360000u, 1);
        test_demod_init(&d_ok, 15360000u, 1);

        fm_cvbs_process_i16(&d_bad, iq, cut);
        fm_cvbs_process_i16(&d_bad, iq + 2u * (cut + gap), tail);

        fm_cvbs_process_i16(&d_ok, iq, cut);
        fm_cvbs_reset_line(&d_ok);
        fm_cvbs_process_i16(&d_ok, iq + 2u * (cut + gap), tail);

        double psnr_bad = compute_luma_psnr(ref_img, d_bad.fb);
        double psnr_ok  = compute_luma_psnr(ref_img, d_ok.fb);
        printf("TEST8 CAPTURE GAP 4ms:               psnr_placed=%.2fdB psnr_unplaced=%.2fdB staged=%d vbi=%u\n",
               psnr_ok, psnr_bad, d_ok.stage_n, d_ok.vbi_blanked);
        if (gap == 0 || psnr_ok < 20.0 || psnr_ok < psnr_bad + 1.0) {
            fprintf(stderr, "FAIL TEST8\n");
            failures++;
        }
        free(iq);
    }

    /* Test 9: interlaced input — 262.5-line fields with a one-line source offset. */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq_opt(ref_img, 15360000u, 4, 25.0f, 180000.0f,
                                                4000000.0f, 1, 1.0f, 1, &nsamp);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double psnr = compute_luma_psnr(ref_img, d.fb);
        double mae  = compute_chroma_mae(ref_img, d.fb);
        printf("TEST9 INTERLACED 262.5:              fields=%d hsync=%u vsync=%u color=%d psnr=%.2fdB chroma_mae=%.3f vbi=%u\n",
               fields, d.hsync_count, d.vsync_count, d.color_locked, psnr, mae, d.vbi_blanked);
        if (fields < 3 || d.hsync_count < 800 || d.vsync_count < 3 || !d.color_locked ||
            psnr < 20.0 || mae > mae_norm * 1.4 + 0.02) {
            fprintf(stderr, "FAIL TEST9\n");
            failures++;
        }
        free(iq);
    }

#ifdef ODJI_FM_CVBS_TEST
    /* Test 10: vertical-interval blanking — a half-line pulse at 32.3 us inside the
     * drawn area must come out black, not as a torn row. */
    {
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 0);
        d.detected_std = CVBS_STD_NTSC;
        d.hsync_locked = 1;
        d.cur_line = 20;                 /* row 0 */
        const float us = 15.36f;         /* samples per us */
        d.line_len = (int)(63.5f * us);
        for (int i = 0; i < d.line_len; i++) {
            float t = (float)i / us;
            float v;
            if (t < 4.7f) v = -1.0f;                 /* H-sync */
            else if (t < 9.4f) v = -0.428f;          /* blanking */
            else v = 0.0f;                           /* active picture */
            d.line_buf[i] = v;
        }
        fm_cvbs_decode_line_test(&d);
        int normal_nonblack = (d.fb[0] != 0xff000000u);

        for (int i = (int)(32.3f * us); i < (int)(33.5f * us); i++) d.line_buf[i] = -1.0f;
        d.cur_line = 20;
        fm_cvbs_decode_line_test(&d);
        int vbi_black = (d.fb[0] == 0xff000000u);

        fm_cvbs_set_vbi_blank(&d, 0);
        for (int i = 0; i < d.line_len; i++) {
            float t = (float)i / us;
            float v;
            if (t < 4.7f) v = -1.0f;
            else if (t < 9.4f) v = -0.428f;
            else v = 0.0f;
            d.line_buf[i] = v;
        }
        d.cur_line = 20;
        fm_cvbs_decode_line_test(&d);
        int vbi_disabled_nonblack = (d.fb[0] != 0xff000000u);
        printf("TEST10 VBI LINE BLANKING:            normal_nonblack=%d vbi_black=%d vbi=%u vbi_off_nonblack=%d\n",
               normal_nonblack, vbi_black, d.vbi_blanked, vbi_disabled_nonblack);
        if (!normal_nonblack || !vbi_black || d.vbi_blanked < 1 || !vbi_disabled_nonblack) {
            fprintf(stderr, "FAIL TEST10\n");
            failures++;
        }
    }
#endif

    /* Test 11: windowed feeding — the daemon hands the demod one capture window at a
     * time and calls fm_cvbs_reset_line() first.  Contiguous windows must decode as
     * well as one long buffer. */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 25.0f, 180000.0f,
                                            4000000.0f, 1, &nsamp);
        fm_cvbs_demod_t d_win;
        test_demod_init(&d_win, 15360000u, 1);
        const uint32_t win = 15360000u / 60u;      /* 16.67 ms */
        for (uint32_t off = 0; off < nsamp; off += win) {
            uint32_t n = nsamp - off;
            if (n > win) n = win;
            fm_cvbs_reset_line(&d_win);
            fm_cvbs_process_i16(&d_win, iq + 2u * off, n);
        }
        double psnr_win  = compute_luma_psnr(ref_img, d_win.fb);
        double psnr_whole = compute_luma_psnr(ref_img, out_25db);
        printf("TEST11 WINDOWED 16.7ms + RESET:      psnr_windowed=%.2fdB psnr_whole=%.2fdB\n",
               psnr_win, psnr_whole);
        if (psnr_win < psnr_whole - 1.5 || psnr_win < 22.0) {
            fprintf(stderr, "FAIL TEST11\n");
            failures++;
        }
        free(iq);
    }

    /* Test 12: PAL 625i/50 with a swinging burst — V must be unswung per line, not
     * demodulated as NTSC (which would give alternating hues). */
    {
        static uint32_t ref_pal[640 * 288];
        for (int y = 0; y < 288; y++)
            for (int x = 0; x < 640; x++)
                ref_pal[y * 640 + x] = ref_img[((y * 240) / 288) * 640 + x];

        uint32_t nsamp = 0;
        /* PAL test image for an external TX / offline decoder:
         *   ODJI_DUMP_PAL_CVBS=<path>  composite baseband, int16 @ 15.36 MSPS
         *   ODJI_DUMP_PAL_IQ16=<path>  FM I/Q as [I,Q,0,0] int16 (same as NTSC dump)
         */
        const char *dump_pal_cvbs = getenv("ODJI_DUMP_PAL_CVBS");
        if (dump_pal_cvbs) g_cvbs_dump = fopen(dump_pal_cvbs, "wb");
        int16_t *iq = synthesize_pal_fm_iq(ref_pal, 15360000u, 4, 25.0f, 120000.0f,
                                           4000000.0f, 1, &nsamp);
        if (g_cvbs_dump) { fclose(g_cvbs_dump); g_cvbs_dump = NULL; }
        const char *dump_pal_iq = getenv("ODJI_DUMP_PAL_IQ16");
        if (dump_pal_iq) {
            FILE *df = fopen(dump_pal_iq, "wb");
            if (df) {
                for (uint32_t k = 0; k < nsamp; k++) {
                    int16_t w[4] = { iq[2u * k], iq[2u * k + 1u], 0, 0 };
                    fwrite(w, sizeof(int16_t), 4, df);
                }
                fclose(df);
            }
        }
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double psnr = compute_luma_psnr_h(ref_pal, d.fb, 288);
        double mae  = compute_chroma_mae(ref_pal, d.fb);
        printf("TEST12 PAL 625i SWINGING BURST:      fields=%d std=%d hsync=%u vsync=%u color=%d psnr=%.2fdB chroma_mae=%.3f\n",
               fields, (int)d.detected_std, d.hsync_count, d.vsync_count, d.color_locked, psnr, mae);
        if (fields < 3 || d.detected_std != CVBS_STD_PAL || d.hsync_count < 900 ||
            d.vsync_count < 3 || !d.color_locked || psnr < 20.0 || mae > 0.25) {
            fprintf(stderr, "FAIL TEST12\n");
            failures++;
        }
        { const char *rp = getenv("ODJI_DUMP_PALREF");
          if (rp) { FILE *f = fopen(rp, "wb"); if (f) { fprintf(f, "P6\n640 288\n255\n");
            for (int y=0;y<288;y++) for(int x=0;x<640;x++){ uint32_t c=ref_pal[y*640+x];
              unsigned char px[3]={(c>>16)&0xff,(c>>8)&0xff,c&0xff}; fwrite(px,1,3,f);} fclose(f);} } }
        { const char *dp = getenv("ODJI_DUMP_PAL");
          if (dp) { FILE *f = fopen(dp, "wb"); if (f) { fprintf(f, "P6\n640 288\n255\n");
            for (int y=0;y<288;y++) for(int x=0;x<640;x++){ uint32_t c=d.fb[y*640+x];
              unsigned char px[3]={(c>>16)&0xff,(c>>8)&0xff,c&0xff}; fwrite(px,1,3,f);} fclose(f);} } }
        free(iq);
    }

    /* Test 13: one scanline of samples lost mid-field.  The picture must stay clean
     * (the PLL re-locks); dropout repair itself is unit-tested in TEST14. */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 25.0f, 180000.0f,
                                            4000000.0f, 1, &nsamp);
        const uint32_t line_s = (uint32_t)(15360000.0 / 15734.2657);
        uint32_t cut = 262u * line_s + 150u * line_s + line_s / 2u;   /* mid-line, field 2 */
        uint32_t drop = line_s;                          /* one line */
        if (cut + drop < nsamp) {
            for (uint32_t k = 0; k < nsamp - cut - drop; k++) {
                iq[2u * (cut + k)]     = iq[2u * (cut + drop + k)];
                iq[2u * (cut + k) + 1] = iq[2u * (cut + drop + k) + 1];
            }
            nsamp -= drop;
        }
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double psnr = compute_luma_psnr(ref_img, d.fb);
        printf("TEST13 ONE-LINE DROPOUT:             fields=%d psnr=%.2fdB interp=%u\n",
               fields, psnr, d.interp_rows);
        if (fields < 2 || psnr < 22.0) {
            fprintf(stderr, "FAIL TEST13\n");
            failures++;
        }
        free(iq);
    }

#ifdef ODJI_FM_CVBS_TEST
    /* Test 14: dropout repair blends a two-row hole from its neighbours and leaves a
     * long hole alone. */
    {
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 0);
        d.out_h = 240;
        for (int i = 0; i < 240; i++) d.row_written[i] = 1;
        d.row_written[50] = 0;
        d.row_written[51] = 0;
        for (int x = 0; x < 640; x++) {
            d.fb[49 * 640 + x] = 0xffff0000u;   /* red above */
            d.fb[52 * 640 + x] = 0xff0000ffu;   /* blue below */
        }
        uint32_t before = d.interp_rows;
        fm_cvbs_interp_test(&d);
        uint32_t r50 = (d.fb[50 * 640 + 320] >> 16) & 0xff;
        uint32_t r51 = (d.fb[51 * 640 + 320] >> 16) & 0xff;
        uint32_t b50 = d.fb[50 * 640 + 320] & 0xff;
        uint32_t b51 = d.fb[51 * 640 + 320] & 0xff;
        int ok = (d.interp_rows == before + 2) &&
                 (r50 > r51) && (b50 < b51) &&
                 (r50 > 0) && (r50 < 255) && (b51 > 0) && (b51 < 255);
        printf("TEST14 DROPOUT REPAIR:               rows=%u row50=(%u,%u) row51=(%u,%u) ok=%d\n",
               d.interp_rows - before, r50, b50, r51, b51, ok);
        if (!ok) {
            fprintf(stderr, "FAIL TEST14\n");
            failures++;
        }
    }
#endif

    /* Test 15: forcing PAL must drive geometry and the LO table before decoding,
     * without waiting for auto-detect. */
    {
        static uint32_t ref_pal[640 * 288];
        for (int y = 0; y < 288; y++)
            for (int x = 0; x < 640; x++)
                ref_pal[y * 640 + x] = ref_img[((y * 240) / 288) * 640 + x];

        uint32_t nsamp = 0;
        int16_t *iq = synthesize_pal_fm_iq(ref_pal, 15360000u, 4, 25.0f, 120000.0f,
                                           4000000.0f, 1, &nsamp);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        fm_cvbs_set_std(&d, CVBS_STD_PAL);
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double psnr = compute_luma_psnr_h(ref_pal, d.fb, 288);
        printf("TEST15 FORCED PAL:                   fields=%d std=%d out_h=%d hsync=%u color=%d psnr=%.2fdB\n",
               fields, (int)d.detected_std, d.out_h, d.hsync_count, d.color_locked, psnr);
        if (fields < 3 || d.detected_std != CVBS_STD_PAL || d.out_h != 288 ||
            d.hsync_count < 900 || !d.color_locked || psnr < 20.0) {
            fprintf(stderr, "FAIL TEST15\n");
            failures++;
        }
        fm_cvbs_set_std(&d, CVBS_STD_AUTO);
        if (d.force_std != CVBS_STD_AUTO) {
            fprintf(stderr, "FAIL TEST15 auto\n");
            failures++;
        }
        free(iq);
    }

    /* Test 16: forcing NTSC on an NTSC source. */
    {
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 25.0f, 0.0f,
                                            4000000.0f, 1, &nsamp);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        fm_cvbs_set_std(&d, CVBS_STD_NTSC);
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double psnr = compute_luma_psnr(ref_img, d.fb);
        printf("TEST16 FORCED NTSC:                  fields=%d std=%d out_h=%d hsync=%u color=%d psnr=%.2fdB\n",
               fields, (int)d.detected_std, d.out_h, d.hsync_count, d.color_locked, psnr);
        if (fields < 2 || d.detected_std != CVBS_STD_NTSC || d.out_h != 240 ||
            d.hsync_count < 600 || psnr < 22.0) {
            fprintf(stderr, "FAIL TEST16\n");
            failures++;
        }
        free(iq);
    }

    /* Test 17: PAL vertical calibration.  A smooth reference cannot see a
     * one-row shift (TEST12 passes at 26.4 dB either way).  Use a step at row
     * 144 plus a single white marker row at 200 and require shift 0. */
    {
        static uint32_t ref_step[640 * 288];
        for (int y = 0; y < 288; y++) {
            int g = (y < 144) ? 40 : 220;
            if (y == 200) g = 255;
            for (int x = 0; x < 640; x++)
                ref_step[y * 640 + x] = 0xff000000u | ((uint32_t)g << 16) |
                                        ((uint32_t)g << 8) | (uint32_t)g;
        }
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_pal_fm_iq(ref_step, 15360000u, 4, 25.0f, 0.0f,
                                           4000000.0f, 1, &nsamp);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        int fields = fm_cvbs_process_i16(&d, iq, nsamp);
        double rowmean[288];
        for (int y = 0; y < 288; y++) {
            double sum = 0.0;
            for (int x = 0; x < 640; x++)
                sum += (double)((d.fb[y * 640 + x] >> 16) & 0xffu);
            rowmean[y] = sum / 640.0;
        }
        int best = 0;
        double bestmse = 1e18;
        for (int sh = -6; sh <= 6; sh++) {
            double mse = 0.0;
            int n = 0;
            for (int y = 10; y < 278; y++) {
                int ry = y + sh;
                if (ry < 0 || ry >= 288) continue;
                double want = (ry < 144) ? 40.0 : (ry == 200 ? 255.0 : 220.0);
                double diff = rowmean[y] - want;
                mse += diff * diff;
                n++;
            }
            mse /= (n ? n : 1);
            if (mse < bestmse) { bestmse = mse; best = sh; }
        }
        printf("TEST17 PAL VERTICAL STEP:            fields=%d std=%d shift=%+d mse=%.1f\n",
               fields, (int)d.detected_std, best, bestmse);
        if (fields < 3 || d.detected_std != CVBS_STD_PAL || best != 0) {
            fprintf(stderr, "FAIL TEST17 vertical shift %+d\n", best);
            failures++;
        }
        free(iq);
    }

    /* Test 18: measured line length separates PAL from NTSC without trusting
     * the configured geometry.  PAL is 983.04 samples/line at 15.36 MSPS and
     * NTSC 976.21; line_avg_x100 must land on 98304 / 97621 (+-40 = 0.04 %). */
    {
        static uint32_t ref_flat[640 * 288];
        for (int y = 0; y < 288; y++)
            for (int x = 0; x < 640; x++)
                ref_flat[y * 640 + x] = 0xff000000u | (uint32_t)(40 + (y & 7) * 20) << 16;
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_pal_fm_iq(ref_flat, 15360000u, 16, 30.0f, 0.0f,
                                           4000000.0f, 1, &nsamp);
        fm_cvbs_demod_t d;
        test_demod_init(&d, 15360000u, 1);
        fm_cvbs_process_i16(&d, iq, nsamp);
        int pal_ok = (d.line_avg_x100 >= 98264u && d.line_avg_x100 <= 98344u);
        printf("TEST18 PAL LINE LENGTH:              lines=%u avg_x100=%u (want 98304) %s\n",
               d.line_n, d.line_avg_x100, pal_ok ? "ok" : "FAIL");
        if (!pal_ok) { fprintf(stderr, "FAIL TEST18 pal line_avg=%u\n", d.line_avg_x100); failures++; }
        free(iq);

        iq = synthesize_ntsc_fm_iq(ref_flat, 15360000u, 18, 30.0f, 0.0f,
                                   4000000.0f, 1, &nsamp);
        test_demod_init(&d, 15360000u, 1);
        fm_cvbs_process_i16(&d, iq, nsamp);
        int ntsc_ok = (d.line_avg_x100 >= 97581u && d.line_avg_x100 <= 97661u);
        printf("TEST19 NTSC LINE LENGTH:             lines=%u avg_x100=%u (want 97621) %s\n",
               d.line_n, d.line_avg_x100, ntsc_ok ? "ok" : "FAIL");
        if (!ntsc_ok) { fprintf(stderr, "FAIL TEST19 ntsc line_avg=%u\n", d.line_avg_x100); failures++; }
        free(iq);
    }

    /* Test 20: gap-tolerant flywheel with a half-line field phase.
     *
     * Device reality (memo §13.2): the daemon captures ~4 ms of signal every
     * ~61 ms, so 4 of every 5 windows contain no V-sync and the ~62 lines they
     * carry cannot be addressed by row.  Keeping the row across the gap is the
     * fix, but a PAL field is 312.5 lines, so a whole-line counter cannot carry
     * the half line and drifts by half a line per field.  The demod now advances
     * a *sample* phase and derives the line from it.
     *
     * The old harness was wrong twice over and its "gap-aware == reset" result
     * was a no-op, not a measurement:
     *   - it fed `iq + off` where `off` counts complex samples, but `iq` is
     *     int16_t* and holds two int16 per sample, so every window started at
     *     half the intended offset and the stream jumped *backwards* by win/2
     *     between windows.  Fixed to `iq + 2u * off`.
     *   - `fm_cvbs_set_gap(n)` only took effect when `seq` broke contiguity, and
     *     the harness kept `seq` monotonic, so both feeds ran the reset path.
     *     Fixed in the demod (a positive gap is itself a discontinuity).
     *   - it scored the last (incomplete) field, so it measured interpolation
     *     and stale rows rather than decoding.
     *
     * Metrics:
     *   1. composite PSNR: every row ever written accumulates into one image
     *      (best over a +-4 row shift, because the generator's first_active is
     *      23 and the demod's is 24).  A feed that never learns the row
     *      contributes almost nothing, so this is the end-to-end number.
     *   2. +-1-line composite: rows are whole lines, so a phase that is half a
     *      line off lands a row one line high or low.  Each row is scored
     *      against the best of its three candidate alignments, which isolates
     *      "correctly placed within the half-line quantisation" from "drifted".
     *      A 2+ line drift falls outside the window and collapses this score.
     *   3. the contiguous control must match the one-shot ceiling, which proves
     *      the chunked intake itself is transparent.
     */
    {
        static uint32_t ref_gap[640 * 288];
        /* Row identity: a per-row pseudo-random luma.  A periodic band pattern
         * (the old 36-row checkerboard, or 4-row bands) makes a row shift
         * ambiguous modulo the period, which shows up as phantom drift; a
         * golden-ratio sequence gives every row a distinct level, so a shift is
         * unambiguous.  A pure vertical ramp is not usable either: the demod
         * clamps black to its own blanking level, so a ramp reference loses
         * ~6 dB to a constant level offset that has nothing to do with
         * placement. */
        for (int y = 0; y < 288; y++)
            for (int x = 0; x < 640; x++) {
                int g = 30 + ((y * 89) % 201) + (((x / 40) & 1) ? 20 : 0);
                ref_gap[y * 640 + x] = 0xff000000u | ((uint32_t)g << 16) |
                                       ((uint32_t)g << 8) | (uint32_t)g;
            }
        uint32_t nsamp = 0;
        int16_t *iq = synthesize_pal_fm_iq(ref_gap, 15360000u, 40, 30.0f, 0.0f,
                                           4000000.0f, 1, &nsamp);
        const uint32_t win = 15360000u / 250u;         /* 4 ms */
        const uint32_t gap = 15360000u / 1000u * 57u;  /* 57 ms missing: not a multiple of the 20 ms field, so the slice drifts */
        enum { M_RESET = 0, M_GAP = 1, M_CONT = 2, M_CHUNK = 3, M_N };
        static const char *names[M_N] = { "RESET", "GAP-AWARE", "CONTINUOUS", "CHUNKED" };
        double comp_psnr[M_N] = {0}, tol_psnr[M_N] = {0}, image[M_N] = {0};
        int    covered[M_N] = {0};
        static uint32_t comp[640 * 288];
        static uint8_t  cover[288];

        for (int mode = 0; mode < M_N; mode++) {
            fm_cvbs_demod_t d;
            test_demod_init(&d, 15360000u, 1);
            fm_cvbs_set_std(&d, CVBS_STD_PAL);
            memset(comp, 0, sizeof(comp));
            memset(cover, 0, sizeof(cover));
            uint32_t off = 0, seq = 1;
            int nwin = 0;

            while (off + win <= nsamp || (mode == M_CHUNK && off < nsamp)) {
                if (mode == M_CONT) {
                    fm_cvbs_push_i16(&d, iq, nsamp, 1);
                    off = nsamp;
                } else if (mode == M_CHUNK) {
                    uint32_t n = nsamp - off < win ? nsamp - off : win;
                    fm_cvbs_push_i16(&d, iq + 2u * off, n, seq++);
                    off += n;
                } else {
                    if (off && mode == M_RESET) ++seq;
                    if (off && mode == M_GAP) fm_cvbs_set_gap(&d, gap);
                    fm_cvbs_push_i16(&d, iq + 2u * off, win, seq++);
                    off += win + gap;
                }
                nwin++;

                /* Composite: every row ever written lands in one image, so the
                 * metric measures placement over the whole run, not the last
                 * field. */
                for (int y = 0; y < 288; y++) {
                    if (!d.row_written[y] && !d.row_prev[y]) continue;
                    memcpy(&comp[y * 640], &d.fb[y * 640], 640 * sizeof(uint32_t));
                    cover[y] = 1;
                }
            }

            /* Best PSNR over a small vertical shift: the generator starts active
             * video at line 23 and the demod at 24, so a constant one-row offset
             * is expected and must not be scored as a placement failure. */
            double best = 0.0;
            for (int sh = -4; sh <= 4; sh++) {
                double se = 0.0;
                int cnt = 0;
                for (int y = 4; y < 284; y++) {
                    int ry = y + sh;
                    if (!cover[y] || ry < 0 || ry >= 288) continue;
                    for (int x = 0; x < 640; x++) {
                        double a = (double)((comp[y * 640 + x] >> 16) & 0xffu);
                        double b = (double)((ref_gap[ry * 640 + x] >> 16) & 0xffu);
                        se += (a - b) * (a - b);
                        cnt++;
                    }
                }
                if (cnt) {
                    double p = 10.0 * log10(255.0 * 255.0 / (se / cnt));
                    if (p > best) best = p;
                }
            }
            comp_psnr[mode] = best;

            /* +-1-line tolerant composite.  Rows are whole lines, so a phase that
             * is half a line off puts a row one line high or low; on a real
             * picture that is invisible (vertical correlation) but against a
             * row-random reference it costs ~16 dB.  Each row is scored against
             * the best of its three candidate alignments, so this measures "is
             * every row within one line of its true place and correctly
             * decoded" rather than punishing the half-line quantisation. */
            double tol = 0.0;
            {
                double se = 0.0;
                int cnt = 0;
                for (int y = 4; y < 284; y++) {
                    if (!cover[y]) continue;
                    double rowbest = 1e30;
                    for (int sh = -1; sh <= 1; sh++) {
                        int ry = y + sh;
                        if (ry < 0 || ry >= 288) continue;
                        double rs = 0.0;
                        for (int x = 0; x < 640; x++) {
                            double a = (double)((comp[y * 640 + x] >> 16) & 0xffu);
                            double b = (double)((ref_gap[ry * 640 + x] >> 16) & 0xffu);
                            rs += (a - b) * (a - b);
                        }
                        if (rs < rowbest) rowbest = rs;
                    }
                    if (rowbest < 1e29) { se += rowbest / 640.0; cnt++; }
                }
                if (cnt) tol = 10.0 * log10(255.0 * 255.0 / (se / cnt));
            }
            for (int y = 0; y < 288; y++) if (cover[y]) covered[mode]++;
            tol_psnr[mode] = tol;
            /* Same crop and no shifts for all modes. Missing rows stay black. */
            image[mode] = compute_luma_psnr_h(ref_gap, comp, 288);
            printf("TEST20 %-10s: windows=%3d fields=%2u covered=%3d image=%5.2f dB covered-only=%5.2f dB "
                   "(+-1 line %5.2f dB)\n",
                   names[mode], nwin, d.frames_completed, covered[mode], image[mode], comp_psnr[mode], tol);
        }

        int ok = 1;
        /* The half-line model is validated by the +-1-line tolerant composite: if
         * the phase drifted by 2+ lines the last rows would fall outside the +-1
         * window and the score would collapse (it is 32.7 dB, the same as the
         * continuous ceiling).  The exact-alignment composite is the stricter,
         * row-random-reference number and only needs to beat the reset feed. */
        if (tol_psnr[M_GAP] < tol_psnr[M_CONT] - 1.0) {
            fprintf(stderr, "FAIL TEST20 gap-aware +-1 composite %.2f dB is %.1f dB below continuous %.2f dB\n",
                    tol_psnr[M_GAP], tol_psnr[M_CONT] - tol_psnr[M_GAP], tol_psnr[M_CONT]);
            ok = 0;
        }
        if (image[M_GAP] < image[M_RESET] + 3.0) {
            fprintf(stderr, "FAIL TEST20 gap-aware image %.2f dB does not beat reset %.2f dB by 3 dB\n",
                    image[M_GAP], image[M_RESET]);
            ok = 0;
        }
        if (covered[M_GAP] < 200) {
            fprintf(stderr, "FAIL TEST20 gap-aware covered only %d rows\n", covered[M_GAP]);
            ok = 0;
        }
        if (fabs(comp_psnr[M_CHUNK] - comp_psnr[M_CONT]) > 1.0) {
            fprintf(stderr, "FAIL TEST20 chunked control %.2f dB != continuous %.2f dB\n",
                    comp_psnr[M_CHUNK], comp_psnr[M_CONT]);
            ok = 0;
        }
        if (!ok) failures++;
        free(iq);
    }

    /* Test 21: D32-R2 discriminator (32-sector quantized phase diff + click
     * suppression, ported from C5VRX) vs the default fast_atan2.  Identical
     * synthetic signals through both modes, plus click-injected variants
     * (random samples rotated 180 deg at ~1e-4 rate) where suppression pays. */
    {
        struct { const char *name; uint32_t fs; float snr; float lo; float dev; int color; unsigned click_div; } cases[] = {
            { "15.36M 25dB color+fade+180k", 15360000u, 25.0f,  180000.0f, 4000000.0f, 1, 0 },
            { "15.36M 10dB snowy",           15360000u, 10.0f, -120000.0f, 4000000.0f, 1, 0 },
            { "15.36M 25dB clicks 1e-4",     15360000u, 25.0f,  180000.0f, 4000000.0f, 1, 10000 },
            { "15.36M 10dB clicks 1e-4",     15360000u, 10.0f, -120000.0f, 4000000.0f, 1, 10000 },
            { "15.36M 25dB clicks 1e-3",     15360000u, 25.0f,  180000.0f, 4000000.0f, 1, 1000 },
            { "15.36M 10dB clicks 1e-3",     15360000u, 10.0f, -120000.0f, 4000000.0f, 1, 1000 },
            { "7.68M 22dB bw3 luma",          7680000u, 22.0f,   90000.0f, 2500000.0f, 0, 0 },
        };
        printf("TEST21 D32-R2 vs atan2 discriminator:\n");
        printf("  %-26s %-5s %8s %6s %6s %9s %6s\n",
               "case", "mode", "psnr_dB", "fields", "hsync", "ms/field", "fps");
        for (unsigned c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
            uint32_t nsamp = 0;
            int16_t *iq = synthesize_ntsc_fm_iq(ref_img, cases[c].fs, 3, cases[c].snr,
                                                cases[c].lo, cases[c].dev, 1, &nsamp);
            if (cases[c].click_div) {
                uint32_t seed = 12345u + c;
                for (uint32_t k = 0; k < nsamp; k++) {
                    seed = seed * 1664525u + 1013904223u;
                    if ((seed >> 8) % cases[c].click_div == 0u) {
                        iq[2u * k]       = (int16_t)-iq[2u * k];
                        iq[2u * k + 1u]  = (int16_t)-iq[2u * k + 1u];
                    }
                }
            }
            double psnr[2], msf[2];
            int fld[2];
            unsigned hs[2];
            for (int mode = 0; mode < 2; mode++) {
                fm_cvbs_demod_t d;
                test_demod_init(&d, cases[c].fs, cases[c].color);
                fm_cvbs_set_pq_mode(&d, CVBS_PQ_SHARP);
                fm_cvbs_set_disc_mode(&d, mode);
                double t0 = now_ms();
                fld[mode] = fm_cvbs_process_i16(&d, iq, nsamp);
                double dt = now_ms() - t0;
                psnr[mode] = compute_luma_psnr(ref_img, d.fb);
                msf[mode]  = dt / 3.0;
                hs[mode]   = d.hsync_count;
            }
            printf("  %-26s %-5s %8.2f %6d %6u %9.2f %6.1f\n",
                   cases[c].name, "atan2", psnr[0], fld[0], hs[0], msf[0], 1000.0 / msf[0]);
            printf("  %-26s %-5s %8.2f %6d %6u %9.2f %6.1f\n",
                   cases[c].name, "d32r2", psnr[1], fld[1], hs[1], msf[1], 1000.0 / msf[1]);
            /* clean signal: D32-R2 must stay within 2 dB of atan2;
             * click signal: suppression must not do worse (normally better). */
            if (!cases[c].click_div && psnr[1] < psnr[0] - 2.0) {
                fprintf(stderr, "FAIL TEST21 %s: d32r2 %.2f vs atan2 %.2f\n",
                        cases[c].name, psnr[1], psnr[0]);
                failures++;
            }
            if (cases[c].click_div && psnr[1] < psnr[0] - 0.5) {
                fprintf(stderr, "FAIL TEST21 %s (clicks): d32r2 %.2f vs atan2 %.2f\n",
                        cases[c].name, psnr[1], psnr[0]);
                failures++;
            }
            free(iq);
        }
    }

    /* Test 22: Analog Picture Quality Engine (AUTO / SHARP / RESCUE) —
     * clean-room MIT checks for:
     *   (1) luma detail recovery on a 2.5 MHz pattern,
     *   (2) zero-phase chroma edge alignment (<= 0.7 px vs luma),
     *   (3) noisy + FM-click PSNR/chroma MAE & RESCUE monochrome,
     *   (4) burst flywheel immunity against 10% corrupted bursts,
     *   (5) steady-black flicker suppression on alternating back-porch bias,
     *   (6) Catmull-Rom cubic + stabilized field-parity blit. */
    {
        int pq_ok = 1;
        printf("TEST22 PICTURE QUALITY ENGINE (AUTO vs SHARP vs RESCUE):\n");

        /* (1) Luma detail sharpness on 2.5 MHz B&W bar pattern */
        static uint32_t ref_2m5[640 * 240];
        for (int y = 0; y < 240; y++) {
            for (int x = 0; x < 640; x++) {
                /* 2.5 MHz over 52.4 us = 131 cycles across 640 px */
                double s = sin(TWO_PI * 131.0 * (double)x / 640.0);
                int g = (int)(128.0 + 100.0 * s);
                ref_2m5[y * 640 + x] = 0xff000000u | ((uint32_t)g << 16) |
                                       ((uint32_t)g << 8) | (uint32_t)g;
            }
        }
        uint32_t ns_2m5 = 0;
        int16_t *iq_2m5 = synthesize_ntsc_fm_iq(ref_2m5, 15360000u, 3, 40.0f, 0.0f,
                                                4000000.0f, 0, &ns_2m5);
        double amp_2m5[2] = {0, 0}, cross_v[2] = {0, 0};
        for (int m = 0; m < 2; m++) {
            fm_cvbs_demod_t d;
            test_demod_init(&d, 15360000u, 1);
            fm_cvbs_set_pq_mode(&d, m ? CVBS_PQ_AUTO : CVBS_PQ_SHARP);
            fm_cvbs_process_i16(&d, iq_2m5, ns_2m5);
            double acc = 0.0, vacc = 0.0;
            for (int x = 100; x < 540; x++) {
                uint32_t c = d.fb[120 * 640 + x];
                double yv = (0.299 * ((c >> 16) & 0xff) +
                             0.587 * ((c >>  8) & 0xff) +
                             0.114 * ( c        & 0xff)) / 255.0;
                double uu, vv;
                pixel_uv(c, &uu, &vv);
                acc += fabs(yv - 0.5);
                vacc += fabs(vv);
            }
            amp_2m5[m] = acc / 440.0;
            cross_v[m] = vacc / 440.0;
        }
        free(iq_2m5);
        printf("  2.5MHz true_Y/cross_V: SHARP=%.3f/%.3f AUTO=%.3f/%.3f (ratio=%.2fx)\n",
               amp_2m5[0], cross_v[0], amp_2m5[1], cross_v[1],
               amp_2m5[0] > 1e-6 ? amp_2m5[1] / amp_2m5[0] : 0.0);
        if (amp_2m5[1] < amp_2m5[0] * 1.5 || cross_v[1] >= cross_v[0] * 0.6) {
            fprintf(stderr, "FAIL TEST22 sharpness ratio / cross_V\n");
            pq_ok = 0;
        }

        /* (2) Zero-phase chroma edge alignment vs luma edge (non-clipping step,
         * 8 phase-staggered edges, 50% crossing point averaged over 16 rows). */
        static uint32_t ref_edge[640 * 240];
        for (int y = 0; y < 240; y++) {
            int x0 = 316 + (y & 7);
            for (int x = 0; x < 640; x++)
                ref_edge[y * 640 + x] = (x < x0) ? 0xff606060u : 0xffd06060u;
        }
        uint32_t ns_ed = 0;
        int16_t *iq_ed = synthesize_ntsc_fm_iq(ref_edge, 15360000u, 3, 40.0f, 0.0f,
                                               4000000.0f, 0, &ns_ed);
        double lag_px[2] = {0, 0};
        for (int m = 0; m < 2; m++) {
            fm_cvbs_demod_t d;
            test_demod_init(&d, 15360000u, 1);
            fm_cvbs_set_pq_mode(&d, m ? CVBS_PQ_AUTO : CVBS_PQ_SHARP);
            fm_cvbs_process_i16(&d, iq_ed, ns_ed);
            double lag_sum = 0.0;
            int lag_cnt = 0;
            for (int y = 112; y < 128; y++) {
                int x0 = 316 + (y & 7);
                double yl = 0.0, yr = 0.0, vl = 0.0, vr = 0.0;
                for (int x = x0 - 30; x < x0 - 15; x++) {
                    uint32_t p = d.fb[y * 640 + x];
                    double u, v;
                    pixel_uv(p, &u, &v);
                    yl += ((p >> 16) & 0xff) * 0.299 + ((p >> 8) & 0xff) * 0.587 + (p & 0xff) * 0.114;
                    vl += v;
                }
                for (int x = x0 + 15; x < x0 + 30; x++) {
                    uint32_t p = d.fb[y * 640 + x];
                    double u, v;
                    pixel_uv(p, &u, &v);
                    yr += ((p >> 16) & 0xff) * 0.299 + ((p >> 8) & 0xff) * 0.587 + (p & 0xff) * 0.114;
                    vr += v;
                }
                double ym = 0.5 * (yl + yr) / 15.0;
                double vm = 0.5 * (vl + vr) / 15.0;
                double ly = (double)x0, lc = (double)x0;
                for (int x = x0 - 20; x < x0 + 20; x++) {
                    uint32_t p0 = d.fb[y * 640 + x], p1 = d.fb[y * 640 + x + 1];
                    double y0 = ((p0 >> 16) & 0xff) * 0.299 + ((p0 >> 8) & 0xff) * 0.587 + (p0 & 0xff) * 0.114;
                    double y1 = ((p1 >> 16) & 0xff) * 0.299 + ((p1 >> 8) & 0xff) * 0.587 + (p1 & 0xff) * 0.114;
                    if (y0 <= ym && y1 >= ym && y1 > y0) {
                        ly = (double)x + (ym - y0) / (y1 - y0);
                        break;
                    }
                }
                for (int x = x0 - 20; x < x0 + 20; x++) {
                    double u0, v0, u1, v1;
                    pixel_uv(d.fb[y * 640 + x], &u0, &v0);
                    pixel_uv(d.fb[y * 640 + x + 1], &u1, &v1);
                    if (v0 <= vm && v1 >= vm && v1 > v0) {
                        lc = (double)x + (vm - v0) / (v1 - v0);
                        break;
                    }
                }
                lag_sum += (lc - ly);
                lag_cnt++;
            }
            lag_px[m] = lag_cnt ? (lag_sum / (double)lag_cnt) : 0.0;
        }
        free(iq_ed);
        printf("  chroma lag vs luma: SHARP=%+.2f px AUTO=%+.2f px\n", lag_px[0], lag_px[1]);
        if (fabs(lag_px[1]) > 0.75 || fabs(lag_px[1]) >= fabs(lag_px[0]) * 0.5) {
            fprintf(stderr, "FAIL TEST22 chroma lag %.2f px\n", lag_px[1]);
            pq_ok = 0;
        }

        /* (3) Noisy (10 dB / 14 dB) + FM clicks (1e-3) + RESCUE mono */
        const float snrs[2] = { 10.0f, 14.0f };
        for (int s = 0; s < 2; s++) {
            uint32_t ns_n = 0;
            int16_t *iq_n = synthesize_ntsc_fm_iq(ref_img, 15360000u, 6, snrs[s], 0.0f,
                                                  4000000.0f, 0, &ns_n);
            uint32_t seed = 0x51A0u + (uint32_t)s * 97u;
            for (uint32_t k = 0; k < ns_n; k++) {
                seed = seed * 1664525u + 1013904223u;
                if ((seed >> 8) % 1000u == 0u) {
                    iq_n[2u * k]     = (int16_t)-iq_n[2u * k];
                    iq_n[2u * k + 1] = (int16_t)-iq_n[2u * k + 1];
                }
            }
            double ps[3], cm[3], ce[3];
            for (int m = 0; m < 3; m++) {
                fm_cvbs_demod_t d;
                test_demod_init(&d, 15360000u, 1);
                fm_cvbs_set_pq_mode(&d, (cvbs_pq_mode_t)m);
                fm_cvbs_process_i16(&d, iq_n, ns_n);
                ps[m] = compute_luma_psnr(ref_img, d.fb);
                cm[m] = compute_chroma_mae(ref_img, d.fb);
                ce[m] = compute_chroma_energy(d.fb);
            }
            free(iq_n);
            printf("  %2.0fdB+clicks: SHARP=%.2f/%.3f AUTO=%.2f/%.3f RESCUE=%.2f(ce=%.4f)\n",
                   snrs[s], ps[0], cm[0], ps[1], cm[1], ps[2], ce[2]);
            if (ps[1] <= ps[0] || cm[1] >= cm[0] || ce[2] >= 0.005 || ps[2] <= ps[0]) {
                fprintf(stderr, "FAIL TEST22 noisy+clicks %.0fdB\n", snrs[s]);
                pq_ok = 0;
            }
        }

        /* (4) Burst flywheel immunity (10% corrupted back-porch burst windows) */
        {
            uint32_t ns_b = 0;
            int16_t *iq_b = synthesize_ntsc_fm_iq(ref_img, 15360000u, 3, 28.0f, 0.0f,
                                                  4000000.0f, 0, &ns_b);
            const uint32_t ls = (uint32_t)(15360000.0 / 15734.2657);
            uint32_t seed = 0xBEEFu;
            for (uint32_t ln = 20; ln * ls + 140 < ns_b; ln++) {
                if ((ln % 10u) == 5u) {
                    uint32_t b0 = ln * ls + (uint32_t)(5.3 * 15.36);
                    uint32_t b1 = ln * ls + (uint32_t)(7.8 * 15.36);
                    for (uint32_t k = b0; k < b1 && k < ns_b; k++) {
                        seed = seed * 1664525u + 1013904223u;
                        double ang = (double)(seed & 0xffffu) * (TWO_PI / 65536.0);
                        iq_b[2u * k]     = (int16_t)(9000.0 * cos(ang));
                        iq_b[2u * k + 1] = (int16_t)(9000.0 * sin(ang));
                    }
                }
            }
            double bmae[2];
            int block[2];
            for (int m = 0; m < 2; m++) {
                fm_cvbs_demod_t d;
                test_demod_init(&d, 15360000u, 1);
                fm_cvbs_set_pq_mode(&d, m ? CVBS_PQ_AUTO : CVBS_PQ_SHARP);
                fm_cvbs_process_i16(&d, iq_b, ns_b);
                bmae[m] = compute_chroma_mae(ref_img, d.fb);
                block[m] = d.color_locked;
            }
            free(iq_b);
            printf("  burst-noise 10%%: SHARP=%.3f(lock=%d) AUTO=%.3f(lock=%d)\n",
                   bmae[0], block[0], bmae[1], block[1]);
            if (!block[1] || bmae[1] >= bmae[0]) {
                fprintf(stderr, "FAIL TEST22 burst flywheel\n");
                pq_ok = 0;
            }

            /* Continuous-subcarrier NTSC (real FPV camera 227.5 cycles/line) + 10% bad bursts */
            {
                const uint32_t fs_c = 15360000u;
                const double line_dur = 1.0 / 15734.2657, fsc = 3579545.45;
                const double sig_amp = 9000.0;
                const double noise_sigma = sig_amp / pow(10.0, 28.0 / 20.0) * 0.70710678;
                const uint32_t tot_c = (uint32_t)(3.0 * 262.0 * line_dur * fs_c) + 2048u;
                int16_t *iq_c = (int16_t *)malloc((size_t)tot_c * 2u * sizeof(int16_t));
                double phase = 0.0;
                uint32_t nc = 0;
                for (int fld = 0; fld < 3; fld++) {
                    for (int line = 0; line < 262; line++) {
                        double t0 = ((double)fld * 262.0 + (double)line) * line_dur;
                        double t1 = ((double)fld * 262.0 + (double)line + 1.0) * line_dur;
                        uint32_t s0 = (uint32_t)(t0 * fs_c), s1 = (uint32_t)(t1 * fs_c);
                        if (s1 > tot_c) s1 = tot_c;
                        int ay = line - 20;
                        for (uint32_t s = s0; s < s1; s++) {
                            double t_abs = (double)s / (double)fs_c;
                            double t_us = (t_abs - t0) * 1e6;
                            double cvbs = 0.286;
                            if (line < 3) {
                                double half = t_us < 31.778 ? t_us : (t_us - 31.778);
                                cvbs = (half < 27.1) ? 0.0 : 0.286;
                            } else if (line < 6) {
                                double half = t_us < 31.778 ? t_us : (t_us - 31.778);
                                cvbs = (half < 2.3) ? 0.0 : 0.286;
                            } else if (t_us < 4.7) {
                                cvbs = 0.0;
                            } else if (t_us >= 5.3 && t_us < 7.8) {
                                cvbs = 0.286 - 0.143 * cos(TWO_PI * fsc * t_abs);
                            } else if (t_us >= 9.6 && t_us < 62.0 && ay >= 0 && ay < 240) {
                                int px = (int)(((t_us - 9.6) / 52.4) * 640.0);
                                if (px < 0) px = 0; else if (px >= 640) px = 639;
                                uint32_t argb = ref_img[ay * 640 + px];
                                double r = ((argb >> 16) & 0xff) / 255.0;
                                double g = ((argb >>  8) & 0xff) / 255.0;
                                double b = ((argb >>  0) & 0xff) / 255.0;
                                double Y = 0.299 * r + 0.587 * g + 0.114 * b;
                                double U = -0.14713 * r - 0.28886 * g + 0.436 * b;
                                double V =  0.615 * r - 0.51499 * g - 0.10001 * b;
                                double ph_c = TWO_PI * fsc * t_abs;
                                cvbs = 0.286 + 0.714 * (Y + U * cos(ph_c) - V * sin(ph_c));
                            }
                            phase += TWO_PI * ((cvbs - 0.5) * 8000000.0) / (double)fs_c;
                            if (phase > TWO_PI) phase -= TWO_PI;
                            if (phase < -TWO_PI) phase += TWO_PI;
                            double si = sig_amp * cos(phase) + noise_sigma * (double)rand_gauss();
                            double sq = sig_amp * sin(phase) + noise_sigma * (double)rand_gauss();
                            if (si > 32767.0) si = 32767.0; else if (si < -32768.0) si = -32768.0;
                            if (sq > 32767.0) sq = 32767.0; else if (sq < -32768.0) sq = -32768.0;
                            iq_c[2u * s] = (int16_t)si;
                            iq_c[2u * s + 1u] = (int16_t)sq;
                            nc = s + 1u;
                        }
                    }
                }
                uint32_t seed_c = 0xCAFEu;
                for (uint32_t ln = 20; ln * ls + 140 < nc; ln++) {
                    if ((ln % 10u) == 5u) {
                        uint32_t b0 = ln * ls + (uint32_t)(5.3 * 15.36);
                        uint32_t b1 = ln * ls + (uint32_t)(7.8 * 15.36);
                        for (uint32_t k = b0; k < b1 && k < nc; k++) {
                            seed_c = seed_c * 1664525u + 1013904223u;
                            double ang = (double)(seed_c & 0xffffu) * (TWO_PI / 65536.0);
                            iq_c[2u * k]     = (int16_t)(9000.0 * cos(ang));
                            iq_c[2u * k + 1] = (int16_t)(9000.0 * sin(ang));
                        }
                    }
                }
                double bmae_c[2] = {0, 0};
                int bf_lk = 0, bf_lf = -1;
                for (int m = 0; m < 2; m++) {
                    fm_cvbs_demod_t d;
                    test_demod_init(&d, fs_c, 1);
                    fm_cvbs_set_pq_mode(&d, m ? CVBS_PQ_AUTO : CVBS_PQ_SHARP);
                    fm_cvbs_process_i16(&d, iq_c, nc);
                    bmae_c[m] = compute_chroma_mae(ref_img, d.fb);
                    if (m == 1) { bf_lk = d.bf_locked; bf_lf = d.bf_line_frame; }
                }
                free(iq_c);
                printf("  burst-noise 10%% (cont-sc): SHARP=%.3f AUTO=%.3f(bf_lock=%d lf=%d)\n",
                       bmae_c[0], bmae_c[1], bf_lk, bf_lf);
                if (!bf_lk || bf_lf != 0 || bmae_c[1] >= bmae_c[0]) {
                    fprintf(stderr, "FAIL TEST22 cont-sc burst flywheel\n");
                    pq_ok = 0;
                }
            }
        }

        /* (5) Steady-black flicker suppression on alternating back-porch bias noise */
        {
            double std_y[2] = {0, 0};
            for (int m = 0; m < 2; m++) {
                fm_cvbs_demod_t d;
                test_demod_init(&d, 15360000u, 0);
                fm_cvbs_set_pq_mode(&d, m ? CVBS_PQ_AUTO : CVBS_PQ_SHARP);
                d.detected_std = CVBS_STD_NTSC;
                d.hsync_locked = 1;
                d.line_has_raw = 1;
                d.line_unplaced = 0;
                const float us = 15.36f;
                d.line_len = (int)(63.5f * us);
                for (int row = 0; row < 120; row++) {
                    float bp_bias = (row & 1) ? 0.12f : -0.04f;
                    for (int i = 0; i < d.line_len; i++) {
                        float t = (float)i / us;
                        float v = (t < 4.7f) ? -1.0f : (t < 9.4f ? (-0.428f + bp_bias) : 0.25f);
                        d.line_buf[i] = v;
                        d.raw_buf[i] = v;
                    }
                    d.cur_line = 20 + row;
                    d.sync_level = -1.0f;
                    d.white_level = 1.0f;
                    fm_cvbs_decode_line_test(&d);
                }
                fm_cvbs_finish_test(&d);
                /* Second field measures steady held reference vs alternating bias */
                for (int row = 0; row < 120; row++) {
                    float bp_bias = (row & 1) ? 0.12f : -0.04f;
                    for (int i = 0; i < d.line_len; i++) {
                        float t = (float)i / us;
                        float v = (t < 4.7f) ? -1.0f : (t < 9.4f ? (-0.428f + bp_bias) : 0.25f);
                        d.line_buf[i] = v;
                        d.raw_buf[i] = v;
                    }
                    d.cur_line = 20 + row;
                    fm_cvbs_decode_line_test(&d);
                }
                double mean = 0.0, var = 0.0;
                for (int row = 10; row < 110; row++)
                    mean += (double)((d.fb[row * 640 + 320] >> 16) & 0xff);
                mean /= 100.0;
                for (int row = 10; row < 110; row++) {
                    double dv = (double)((d.fb[row * 640 + 320] >> 16) & 0xff) - mean;
                    var += dv * dv;
                }
                std_y[m] = sqrt(var / 100.0);
            }
            printf("  steady-black flicker std: SHARP=%.2f AUTO=%.2f\n", std_y[0], std_y[1]);
            if (std_y[1] > std_y[0] * 0.5) {
                fprintf(stderr, "FAIL TEST22 steady-black flicker\n");
                pq_ok = 0;
            }
        }

        /* (6) Catmull-Rom cubic + stabilized field-parity blit */
        {
            static uint32_t out_m1[640 * 360], out_p1[640 * 360];
            fm_cvbs_demod_t d;
            test_demod_init(&d, 15360000u, 0);
            d.out_h = 240;
            for (int y = 0; y < 240; y++) {
                uint32_t g = (uint32_t)((y * 255) / 239);
                uint32_t p = 0xff000000u | (g << 16) | (g << 8) | g;
                for (int x = 0; x < 640; x++) d.fb[y * 640 + x] = p;
            }
            d.par_vshift = -1;
            fm_cvbs_blit_640x360(&d, out_m1, 640);
            d.par_vshift = 1;
            fm_cvbs_blit_640x360(&d, out_p1, 640);
            int max_step = 0, shift_diff = 0;
            for (int y = 10; y < 350; y++) {
                int a = (int)((out_m1[y * 640 + 100] >> 16) & 0xff);
                int b = (int)((out_m1[(y - 1) * 640 + 100] >> 16) & 0xff);
                int c = (int)((out_p1[y * 640 + 100] >> 16) & 0xff);
                if (abs(a - b) > max_step) max_step = abs(a - b);
                shift_diff += abs(c - a);
            }
            printf("  cubic+parity blit: max_step=%d shift_diff=%d\n", max_step, shift_diff);
            if (max_step > 2 || shift_diff == 0) {
                fprintf(stderr, "FAIL TEST22 cubic+parity blit\n");
                pq_ok = 0;
            }
        }

        if (!pq_ok) failures++;
    }

#ifdef ODJI_FM_CVBS_TEST
    failures += run_dsp_tests(ref_img);
#endif
    failures += run_gap_repair_tests();

    if (ppm_out) {
        save_quad_ppm(ppm_out, ref_img, out_25db, out_10db, out_768m);
        printf("Wrote 4-panel visual verification PPM: %s\n", ppm_out);
    }

    if (failures == 0) {
        printf("fm_cvbs_demod host test: ALL PASS\n");
        return 0;
    }
    return 1;
}
