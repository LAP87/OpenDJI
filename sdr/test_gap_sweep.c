/*
 * test_gap_sweep.c - position sweep of the bounded sample-deletion repair in
 * fm_cvbs_demod.c (analog.cmd "gaprepair on|off").
 *
 * TEST25 in test_fm_cvbs.c deletes 30,720 samples at three hand-picked
 * positions in the upper picture of a simplified 262-line source.  This tool
 * deletes one run of samples at *every* position of a field (and of both field
 * parities for an interlaced source), for both deletion lengths the G2 path
 * produces (30,720 = 2.000 ms RXDFE pause, 23,040 = 1.500 ms dropped half),
 * and scores what the demodulator would hand to the display:
 *
 *   - which source fields are published (pigeon_sdr_daemon demod_should_publish
 *     rule, goodhold off) and which are lost;
 *   - for every published field, whether each output row shows the source row
 *     it should (fresh), an older field's row at the right place (stale, the
 *     intended history fill), a source row at the wrong place (displaced), or
 *     an undecodable blend (smear).
 *
 * Every source row carries a barcode with its own row number and field number,
 * so the score does not depend on picture statistics or on a PSNR threshold.
 *
 * The source is synthetic.  It models RS-170A / CCIR vertical intervals
 * (pre-equalising, broad and post-equalising pulses at half-line rate,
 * half-line field offset) because the repair logic keys on sub-line H-sync
 * phase; it does not model the Pigeon front end, AGC states or multipath.
 * Results are HOST evidence about the demodulator logic only.
 *
 * Build:  gcc -O3 -fopenmp -Wall -Wextra test_gap_sweep.c fm_cvbs_demod.c -lm
 * Usage:  see usage() / --help.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fm_cvbs_demod.h"
#include "fm_s8_ap.h"

#define TWO_PI 6.28318530717958647692
#define FS 15360000u
#define W CVBS_OUT_W

/* ------------------------------------------------------------------ source */

typedef struct {
    const char *name;
    double line_hz;
    int hl_per_field;           /* half-lines per field */
    int n_pre, n_broad, n_post; /* half-line pulses of the vertical interval */
    double fsc;
    int pal;
    int vbi_lines;              /* full blank lines before the first picture row */
    int rows;                   /* picture rows carried per field */
    cvbs_std_t std;
} src_std_t;

static const src_std_t g_stds[] = {
    /* 525/59.94 interlaced, RS-170A: 6+6+6 half-line pulses, 262.5-line fields */
    { "ntsc-i", 15734.2657, 525, 6, 6, 6, 3579545.45, 0, 11, 243, CVBS_STD_NTSC },
    /* "240p": 262-line non-interlaced fields with the full 9-line interval */
    { "ntsc-p", 15734.2657, 524, 6, 6, 6, 3579545.45, 0, 11, 243, CVBS_STD_NTSC },
    /* test_fm_cvbs.c synthesize_fm_iq_vary geometry: 3 broad lines, 3
     * equalising lines, no pre-equalising pulses, picture from line 20 */
    { "ntsc-simple", 15734.2657, 524, 0, 6, 6, 3579545.45, 0, 14, 242, CVBS_STD_NTSC },
    /* 625/50 interlaced: 5+5+5 half-line pulses, 312.5-line fields */
    { "pal-i", 15625.0, 625, 5, 5, 5, 4433618.75, 1, 17, 288, CVBS_STD_PAL },
};

static uint32_t g_rng = 0x2468ace1u;
static inline float rand_uniform(void)
{
    uint32_t x = g_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g_rng = x;
    return (float)(x & 0x00ffffffu) / (float)0x01000000u;
}
static float rand_gauss(void)
{
    float u1 = rand_uniform(), u2 = rand_uniform();
    if (u1 < 1e-6f) u1 = 1e-6f;
    return sqrtf(-2.0f * logf(u1)) * cosf((float)TWO_PI * u2);
}

/* 16 cells of 40 output pixels: white guard, black guard, 9 bits source row,
 * 4 bits field number, even parity. */
static inline int barcode_bit(int cell, int row, int fld)
{
    if (cell == 0) return 1;
    if (cell == 1) return 0;
    if (cell >= 2 && cell <= 10) return (row >> (10 - cell)) & 1;
    if (cell >= 11 && cell <= 14) return (fld >> (14 - cell)) & 1;
    int p = 0;
    for (int b = 0; b < 9; b++) p ^= (row >> b) & 1;
    for (int b = 0; b < 4; b++) p ^= (fld >> b) & 1;
    return p;
}

/* First sample index of field k (its first vertical-interval half-line). */
static uint32_t field_start(const src_std_t *st, int k)
{
    double hl = (double)k * (double)st->hl_per_field;
    return (uint32_t)(hl / (2.0 * st->line_hz) * (double)FS + 0.5);
}

/* FM-modulate `n_fields` of composite video to FM-S8 phase bytes (the format
 * pigeon_iq_tx sends in --phase-i8 mode). */
static int8_t *synth_phase(const src_std_t *st, int n_fields, float snr_db,
                           uint32_t *out_n)
{
    const double half_us = 1e6 / (2.0 * st->line_hz);
    const uint32_t total = field_start(st, n_fields) + 4096u;
    int8_t *ph = (int8_t *)malloc(total);
    if (!ph) return NULL;
    const double amp = 9000.0;
    const double sigma = amp / pow(10.0, (double)snr_db / 20.0) * 0.70710678;
    const int p1 = st->n_pre, p2 = p1 + st->n_broad, p3 = p2 + st->n_post;
    const double eq_us = st->pal ? 2.35 : 2.3;
    const double broad_us = half_us - 4.7;
    double phase = 0.0;
    int16_t pi = 0, pq = 0;
    for (uint32_t s = 0; s < total; s++) {
        double hl = (double)s / (double)FS * 2.0 * st->line_hz;
        uint32_t hidx = (uint32_t)hl;
        double th_us = (hl - (double)hidx) * half_us;
        int k = (int)(hidx / (uint32_t)st->hl_per_field);
        int r = (int)(hidx % (uint32_t)st->hl_per_field);
        int g = (int)(hidx & 1u);          /* 0: a line starts on this half-line */
        double cvbs = 0.286;
        if (r < p1 || (r >= p2 && r < p3)) {
            cvbs = (th_us < eq_us) ? 0.0 : 0.286;
        } else if (r < p2) {
            cvbs = (th_us < broad_us) ? 0.0 : 0.286;
        } else {
            int r0 = r - g;                /* half-line on which this line began */
            if (r0 >= p3) {
                double t_us = th_us + (g ? half_us : 0.0);
                int r_first = p3 + ((((uint32_t)k * (uint32_t)st->hl_per_field + (uint32_t)p3) & 1u) ? 1 : 0);
                int j = (r0 - r_first) / 2;
                int row = j - st->vbi_lines;
                if (t_us < 4.7) {
                    cvbs = 0.0;
                } else if (t_us >= 5.3 && t_us < 7.8) {
                    double pb = TWO_PI * st->fsc * (t_us * 1e-6);
                    if (st->pal) pb += TWO_PI * ((j & 1) ? 45.0 : -45.0) / 360.0;
                    cvbs = 0.286 - 0.143 * cos(pb);
                } else if (t_us >= 9.6 && t_us < 62.0 && row >= 0 && row < st->rows) {
                    int px = (int)(((t_us - 9.6) / 52.4) * 640.0);
                    if (px < 0) px = 0;
                    if (px > 639) px = 639;
                    double Y = barcode_bit(px / 40, row, k & 15) ? 0.85 : 0.15;
                    cvbs = 0.286 + 0.714 * Y;
                }
            }
        }
        double inst = (cvbs - 0.5) * 2.0 * 4000000.0;
        phase += TWO_PI * inst / (double)FS;
        if (phase > TWO_PI) phase -= TWO_PI;
        if (phase < -TWO_PI) phase += TWO_PI;
        double si = amp * cos(phase) + sigma * (double)rand_gauss();
        double sq = amp * sin(phase) + sigma * (double)rand_gauss();
        int16_t ci = (int16_t)(si > 32767.0 ? 32767.0 : si < -32768.0 ? -32768.0 : si);
        int16_t cq = (int16_t)(sq > 32767.0 ? 32767.0 : sq < -32768.0 ? -32768.0 : sq);
        ph[s] = s ? odji_fm_s8_phase(pi, pq, ci, cq) : 0;
        pi = ci;
        pq = cq;
    }
    *out_n = total;
    return ph;
}

/* --------------------------------------------------------------- scoring */

typedef struct {
    int16_t lines, rows, interp, blank, ge, ghold;
    int8_t locked, pub;
    uint32_t hash;      /* picture and counters of this field (--hash) */
    int16_t fid;        /* majority source field (mod 16) of the fresh rows, -1 none */
    int16_t fresh, stale, displaced, smear;
    int16_t max_delta;  /* largest |source row - expected row| among displaced rows */
} fld_t;

#define MAX_FLD 40
typedef struct { fld_t f[MAX_FLD]; int n; } run_t;

/* Reference row map measured on the clean stream: source row shown at output
 * row y for each source field parity; -1 where the clean picture has no
 * decodable barcode (vertical-interval rows). */
static int16_t g_ref[2][CVBS_OUT_H_MAX];
static int g_ref_h;
static int g_want_hash;

static inline uint32_t mix32(uint32_t h, uint32_t v)
{
    h ^= v;
    h *= 0x9e3779b1u;
    return h ^ (h >> 15);
}

static int decode_row(const uint32_t *row, int *src_row, int *fid)
{
    int bits[16];
    int lum[16];
    for (int c = 0; c < 16; c++) {
        int sum = 0;
        for (int x = c * 40 + 12; x < c * 40 + 28; x++) {
            uint32_t p = row[x];
            sum += (int)((77u * ((p >> 16) & 0xffu) + 150u * ((p >> 8) & 0xffu) +
                          29u * (p & 0xffu)) >> 8);
        }
        lum[c] = sum / 16;
    }
    if (lum[0] - lum[1] < 70) return 0;
    int thr = (lum[0] + lum[1]) / 2;
    for (int c = 0; c < 16; c++) {
        /* A cell that sits near the slice level is a blend of two rows. */
        if (lum[c] > thr - 22 && lum[c] < thr + 22) return 0;
        bits[c] = lum[c] > thr;
    }
    int r = 0, f = 0, p = 0;
    for (int c = 2; c <= 10; c++) { r = (r << 1) | bits[c]; p ^= bits[c]; }
    for (int c = 11; c <= 14; c++) { f = (f << 1) | bits[c]; p ^= bits[c]; }
    if (p != bits[15]) return 0;
    *src_row = r;
    *fid = f;
    return 1;
}

/* Publication rule of pigeon_sdr_daemon.c demod_should_publish() with
 * "goodhold off" and the default "rows 180" (the live configuration). */
static int should_publish(const fm_cvbs_demod_t *d)
{
    if (!d->hsync_locked || d->rows_last_field < 180) return 0;
    int pal = (d->detected_std == CVBS_STD_PAL);
    int sl = pal ? 312 : 262;
    int out_h = pal ? 288 : 240;
    if (d->lines_last_field < sl - 6 || d->lines_last_field > sl + 6) return 0;
#ifdef CVBS_GAP_SUSPECT_MAX
    /* Gate of the tree under test: the confirmed-jump repair marks fields
     * whose placement is unknown and the daemon refuses them. */
    if (d->gap_events_last > 1u) return 0;
#endif
#ifdef ODJI_HAVE_GAP_REPAIR_API
    if (d->gap_events_last == 1u) {
        int covered = (int)d->rows_last_field + (int)d->rows_interp + (int)d->rows_blank;
        if (d->rows_last_field < out_h - 44) return 0;
        if (d->rows_interp > 40u) return 0;
        if (covered < out_h - 4) return 0;
    } else
#endif
    if (d->rows_last_field < out_h - 4) {
        return 0;
    }
    return 1;
}

static void score_field(const fm_cvbs_demod_t *d, fld_t *r, int learn_ref)
{
    memset(r, 0, sizeof(*r));
    r->lines = (int16_t)d->lines_last_field;
    r->rows = (int16_t)d->rows_last_field;
    r->interp = (int16_t)d->rows_interp;
    r->blank = (int16_t)d->rows_blank;
#ifdef ODJI_HAVE_GAP_REPAIR_API
    r->ge = (int16_t)d->gap_events_last;
    r->ghold = (int16_t)d->rows_gap_held;
#endif
    r->locked = (int8_t)d->hsync_locked;
    r->pub = (int8_t)should_publish(d);
    const int h = d->out_h > 0 ? d->out_h : 240;
    if (g_want_hash) {
        uint32_t hh = 0x811c9dc5u;
        hh = mix32(hh, (uint32_t)d->lines_last_field);
        hh = mix32(hh, (uint32_t)d->rows_last_field);
        hh = mix32(hh, (uint32_t)d->rows_interp);
        hh = mix32(hh, (uint32_t)d->rows_blank);
        hh = mix32(hh, (uint32_t)d->hsync_locked);
        hh = mix32(hh, (uint32_t)d->field_parity);
        for (int i = 0; i < h * W; i++) hh = mix32(hh, d->fb[i]);
        r->hash = hh;
    }
    /* 64-byte alignment: Bionic rejects a static executable whose TLS
     * segment is aligned to less (the AArch64 build runs under qemu). */
    static _Thread_local _Alignas(64) int16_t srow[CVBS_OUT_H_MAX];
    static _Thread_local _Alignas(64) int16_t sfid[CVBS_OUT_H_MAX];
    int votes[16] = { 0 };
    for (int y = 0; y < h; y++) {
        int sr = 0, sf = 0;
        if (decode_row(&d->fb[y * W], &sr, &sf)) {
            srow[y] = (int16_t)sr;
            sfid[y] = (int16_t)sf;
            votes[sf]++;
        } else {
            srow[y] = -1;
            sfid[y] = -1;
        }
    }
    int best = -1, bestv = 0;
    for (int f = 0; f < 16; f++) if (votes[f] > bestv) { bestv = votes[f]; best = f; }
    r->fid = (int16_t)best;
    if (learn_ref) {
        if (best >= 0) {
            g_ref_h = h;
            for (int y = 0; y < h; y++)
                if (sfid[y] == best) g_ref[best & 1][y] = srow[y];
        }
        return;
    }
    if (best < 0) return;
    for (int y = 0; y < h; y++) {
        if (srow[y] < 0) {
            if (g_ref[best & 1][y] >= 0) r->smear++;
            continue;
        }
        int want = g_ref[sfid[y] & 1][y];
        if (want < 0) continue;
        if (srow[y] == want) {
            if (sfid[y] == best) r->fresh++; else r->stale++;
        } else {
            int dlt = srow[y] - want;
            if (dlt < 0) dlt = -dlt;
            r->displaced++;
            if (dlt > r->max_delta) r->max_delta = (int16_t)dlt;
        }
    }
}

/* The NEON build queues pixel rows (and, with ODJI_CVBS_WORKER, hands them to
 * a second thread).  Demodulator state may only be copied when that queue is
 * empty; the daemon never copies it, so this is test hygiene only.  The
 * framebuffer is read exactly where the daemon reads it: when a call returns
 * a completed field, with no extra flush. */
#ifdef ODJI_CVBS_NEON
#define SETTLE(d) fm_cvbs_flush_fb(d)
#else
#define SETTLE(d) ((void)(d))
#endif

/* Feed exactly as raw_demod_entry() does: <= 46,080-byte calls that stop at a
 * field boundary, contiguous sequence numbers, no announced gap. */
static void feed(fm_cvbs_demod_t *d, const int8_t *ph, uint32_t n, uint32_t *seq,
                 run_t *run, int learn_ref)
{
    uint32_t off = 0;
    while (off < n) {
        uint32_t c = n - off, used = 0;
        if (c > 46080u) c = 46080u;
        int f = fm_cvbs_push_phase_i8_until_field(d, ph + off, c, (*seq)++, &used);
        if (used == 0u) break;
        off += used;
        if (f > 0 && run && run->n < MAX_FLD)
            score_field(d, &run->f[run->n++], learn_ref);
    }
}

static void demod_setup(fm_cvbs_demod_t *d, uint32_t *hist, const src_std_t *st,
                        int repair, int force_std)
{
    /* The live launcher line: --ntsc --phase-i8 --pq sharp --deemph off
     * --despiker off, temporal off, hold off (history buffer attached). */
    fm_cvbs_init(d, FS, 1);
    fm_cvbs_set_std(d, force_std ? st->std : CVBS_STD_AUTO);
    fm_cvbs_set_pq_mode(d, CVBS_PQ_SHARP);
    fm_cvbs_set_deemph(d, CVBS_DEEMPH_OFF);
    fm_cvbs_set_despiker(d, CVBS_DESPIKER_OFF);
    fm_cvbs_temporal_attach(d, hist, 0);
#ifdef ODJI_HAVE_GAP_REPAIR_API
    fm_cvbs_set_gap_repair(d, repair);
#else
    (void)repair;
#endif
}

/* ------------------------------------------------------------------ sweep */

/* Worst consequence of one deletion, in rising severity:
 *   ok        every source field published, every row in place
 *   smear     ... but a published field carries >= 4 undecodable (blended) rows
 *   shift1    ... but a published field is one row off over >= 3 rows
 *   drop1     one source field not published (the pre-repair behaviour)
 *   drop>=2   two or more source fields not published
 *   displaced a published field shows >= 3 rows two or more rows off */
typedef enum { O_OK = 0, O_SMEAR, O_SHIFT1, O_DROP1, O_DROPN, O_DISPLACED, O_N } outcome_t;
static const char *const g_oname[O_N] = { "ok", "smear", "shift1", "drop1", "drop>=2", "displaced" };
static const char g_ochar[O_N] = { '.', 's', '1', 'x', 'X', 'D' };

typedef struct {
    uint32_t hash;      /* all fields of the run, in order (--hash) */
    int missing;        /* reference fields that were not published */
    int extra;          /* published fields beyond the reference set */
    int displaced_f;    /* published fields with >= 3 rows two or more rows off */
    int shift1_f;       /* published fields with >= 3 rows exactly one row off */
    int smear_f;        /* published fields with >= 4 smear rows beyond clean */
    int max_delta, max_displaced, max_smear;
    int ge1, ge2;       /* fields flagged with one / several gap events */
    outcome_t out;
} res_t;

static void classify(const run_t *clean, const run_t *run, res_t *res)
{
    memset(res, 0, sizeof(*res));
    int want[16] = { 0 }, got[16] = { 0 };
    for (int i = 0; i < clean->n; i++)
        if (clean->f[i].pub && clean->f[i].fid >= 0) want[clean->f[i].fid]++;
    res->hash = 0x811c9dc5u;
    for (int i = 0; i < run->n; i++) res->hash = mix32(res->hash, run->f[i].hash);
    res->hash = mix32(res->hash, (uint32_t)run->n);
    for (int i = 0; i < run->n; i++) {
        const fld_t *f = &run->f[i];
        if (f->ge == 1) res->ge1++;
        if (f->ge > 1) res->ge2++;
        if (!f->pub) continue;
        if (f->fid >= 0) got[f->fid]++;
        if (f->displaced >= 3 && f->max_delta >= 2) res->displaced_f++;
        if (f->displaced >= 3 && f->max_delta == 1) res->shift1_f++;
        if (f->smear >= 4) res->smear_f++;
        if (f->max_delta > res->max_delta) res->max_delta = f->max_delta;
        if (f->displaced > res->max_displaced) res->max_displaced = f->displaced;
        if (f->smear > res->max_smear) res->max_smear = f->smear;
    }
    for (int f = 0; f < 16; f++) {
        if (want[f] > got[f]) res->missing += want[f] - got[f];
        if (got[f] > want[f]) res->extra += got[f] - want[f];
    }
    if (res->displaced_f) res->out = O_DISPLACED;
    else if (res->missing >= 2) res->out = O_DROPN;
    else if (res->missing == 1) res->out = O_DROP1;
    else if (res->shift1_f) res->out = O_SHIFT1;
    else if (res->smear_f) res->out = O_SMEAR;
    else res->out = O_OK;
}

static void print_run(const char *tag, const run_t *run)
{
    printf("  %s:\n", tag);
    for (int i = 0; i < run->n; i++) {
        const fld_t *f = &run->f[i];
        printf("    #%02d fid=%2d lines=%3d rows=%3d interp=%2d blank=%2d ge=%d ghold=%2d "
               "lock=%d pub=%d fresh=%3d stale=%3d displaced=%3d(max %d) smear=%3d\n",
               i, f->fid, f->lines, f->rows, f->interp, f->blank, f->ge, f->ghold,
               f->locked, f->pub, f->fresh, f->stale, f->displaced, f->max_delta, f->smear);
    }
}

static void usage(void)
{
    puts("usage: test_gap_sweep [--std ntsc-i|ntsc-p|ntsc-simple|pal-i] [--snr dB]\n"
         "         [--gap samples[,samples...]] [--step lines] [--repair 0|1|both]\n"
         "         [--auto-std] [--csv path] [--show line[,line...]] [--noise-only fields]\n"
         "         [--false-edge] [--false-lines N] [--kill-sync] [--second S@L]\n"
         "         [--ppm N] [--stream MS] [--mix K] [--hash] [--strict]\n"
         "         [--min-ok PCT] [--min-shown FPS] [--shard k/n] [--quiet]\n"
         "  --ppm N     source line rate N ppm above nominal (the ESP32-C5 bench\n"
         "              source measured about +116 ppm against the G2 sample clock)\n"
         "  --stream MS with --noise-only: delete 30,720 samples every MS ms of\n"
         "              the stream (the live pause cadence is about 164 ms)\n"
         "  --mix K     ... and make every K-th deletion 23,040 samples instead\n"
         "  --shard     test only every n-th position, starting at the k-th (for\n"
         "              running several single-threaded processes side by side)\n"
         "  --step      distance between tested deletion start positions, in lines\n"
         "  --show      print the per-field record for deletions starting at these\n"
         "              line offsets from the first field's start\n"
         "  --noise-only  no deletion: count gap events and publications on a clean\n"
         "              stream of N fields\n"
         "  --false-edge  no deletion: insert one 72-sample sync-level pulse at\n"
         "              each line phase and count the consequences\n"
         "  --false-lines N  ... on N consecutive lines at the same phase (picture\n"
         "              content that reaches the sync level)\n"
         "  --kill-sync   ... and remove the real H-sync between two such pulses\n"
         "              (the one case in which the edges look like a deletion)\n"
         "  --second S@L  a second deletion of S samples, L lines after the first\n"
         "  --hash        print a hash of every field's picture and counters, to\n"
         "              compare two builds bit for bit\n"
         "  --strict      exit 1 unless every position with the repair on is \"ok\"\n"
         "              (default: exit 1 only on a displaced publication)\n"
         "  --min-ok PCT  exit 1 if, with the repair on, anything is shown out of\n"
         "              place (displaced, one row off or smeared) or fewer than\n"
         "              PCT percent of the positions are \"ok\"; the rest may only\n"
         "              be fields that were not shown\n"
         "  --min-shown FPS  with --stream: exit 1 if fewer source fields per\n"
         "              second are shown, or any is shown out of place");
}

int main(int argc, char **argv)
{
    const src_std_t *st = &g_stds[0];
    float snr = 28.0f;
    uint32_t gaps[8] = { 30720u, 23040u };
    int n_gaps = 2;
    double step = 0.125;
    int rep_lo = 0, rep_hi = 1;
    int force_std = 1, quiet = 0, noise_fields = 0, false_edge = 0;
    const char *csv = NULL;
    double show[16];
    int n_show = 0;
    int shard_k = 0, shard_n = 1;
    int false_lines = 1, kill_sync = 0, strict = 0;
    double min_ok = -1.0, min_shown = -1.0;
    uint32_t second_n = 0u;
    double second_after = 0.0;
    double ppm = 0.0;
    double stream_ms = 0.0;
    int stream_mix = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--std") && i + 1 < argc) {
            const char *v = argv[++i];
            st = NULL;
            for (unsigned k = 0; k < sizeof(g_stds) / sizeof(g_stds[0]); k++)
                if (!strcmp(v, g_stds[k].name)) st = &g_stds[k];
            if (!st) { usage(); return 2; }
        } else if (!strcmp(a, "--snr") && i + 1 < argc) {
            snr = (float)atof(argv[++i]);
        } else if (!strcmp(a, "--gap") && i + 1 < argc) {
            char *p = argv[++i];
            n_gaps = 0;
            while (*p && n_gaps < 8) {
                gaps[n_gaps++] = (uint32_t)strtoul(p, &p, 10);
                if (*p == ',') p++;
            }
        } else if (!strcmp(a, "--step") && i + 1 < argc) {
            step = atof(argv[++i]);
        } else if (!strcmp(a, "--repair") && i + 1 < argc) {
            const char *v = argv[++i];
            if (!strcmp(v, "0")) { rep_lo = rep_hi = 0; }
            else if (!strcmp(v, "1")) { rep_lo = rep_hi = 1; }
        } else if (!strcmp(a, "--auto-std")) {
            force_std = 0;
        } else if (!strcmp(a, "--csv") && i + 1 < argc) {
            csv = argv[++i];
        } else if (!strcmp(a, "--show") && i + 1 < argc) {
            char *p = argv[++i];
            while (*p && n_show < 16) {
                show[n_show++] = strtod(p, &p);
                if (*p == ',') p++;
            }
        } else if (!strcmp(a, "--noise-only") && i + 1 < argc) {
            noise_fields = atoi(argv[++i]);
        } else if (!strcmp(a, "--false-edge")) {
            false_edge = 1;
        } else if (!strcmp(a, "--false-lines") && i + 1 < argc) {
            false_lines = atoi(argv[++i]);
            if (false_lines < 1 || false_lines > 64) { usage(); return 2; }
        } else if (!strcmp(a, "--kill-sync")) {
            kill_sync = 1;
        } else if (!strcmp(a, "--second") && i + 1 < argc) {
            char *p = argv[++i];
            second_n = (uint32_t)strtoul(p, &p, 10);
            if (*p != '@') { usage(); return 2; }
            second_after = strtod(p + 1, NULL);
        } else if (!strcmp(a, "--ppm") && i + 1 < argc) {
            ppm = atof(argv[++i]);
        } else if (!strcmp(a, "--stream") && i + 1 < argc) {
            stream_ms = atof(argv[++i]);
        } else if (!strcmp(a, "--mix") && i + 1 < argc) {
            stream_mix = atoi(argv[++i]);
        } else if (!strcmp(a, "--hash")) {
            g_want_hash = 1;
        } else if (!strcmp(a, "--strict")) {
            strict = 1;
        } else if (!strcmp(a, "--min-ok") && i + 1 < argc) {
            min_ok = atof(argv[++i]);
        } else if (!strcmp(a, "--min-shown") && i + 1 < argc) {
            min_shown = atof(argv[++i]);
        } else if (!strcmp(a, "--shard") && i + 1 < argc) {
            if (sscanf(argv[++i], "%d/%d", &shard_k, &shard_n) != 2 || shard_n < 1 ||
                shard_k < 0 || shard_k >= shard_n) { usage(); return 2; }
        } else if (!strcmp(a, "--quiet")) {
            quiet = 1;
        } else {
            usage();
            return !strcmp(a, "--help") ? 0 : 2;
        }
    }
    if (step <= 0.0) step = 0.125;
    /* A camera's line rate is a crystal away from nominal, and so is the
     * receiver's sample clock.  The deletion lengths are fixed in samples,
     * so their residue in lines, which the repair keys on, moves with it. */
    static src_std_t st_ppm;
    if (ppm != 0.0) {
        st_ppm = *st;
        st_ppm.line_hz *= 1.0 + ppm * 1e-6;
        st = &st_ppm;
    }
#ifdef ODJI_CVBS_WORKER
    if (!cvbs_start_worker()) { fprintf(stderr, "pixel worker did not start\n"); return 1; }
#endif

    const double line = (double)FS / st->line_hz;
    const int interlaced = (st->hl_per_field & 1);
    /* Warm-up: fm_eff_line_samples() switches from the nominal to the measured
     * line length after 4096 line intervals (~16 fields). */
    const int warm = 20;
    const int eval_fields = 12;
    const int sweep_fields = interlaced ? 2 : 1;
    const int n_fields = noise_fields > 0 ? warm + noise_fields + 2 : warm + eval_fields + 2;

    uint32_t n = 0;
    int8_t *ph = synth_phase(st, n_fields, snr, &n);
    if (!ph) return 1;

    static uint32_t hist0[2 * CVBS_OUT_H_MAX * W];
    static fm_cvbs_demod_t d0, snap[2];
    static uint32_t hsnap[2][2 * CVBS_OUT_H_MAX * W];
    uint32_t seq_snap[2] = { 1u, 1u };
    const uint32_t s0 = field_start(st, warm - 2) + (uint32_t)(40.0 * line);
    const uint32_t s_end = field_start(st, warm + eval_fields) + (uint32_t)(40.0 * line);
    static run_t clean[2];
    int rc_noise = 0;

    for (int rep = rep_lo; rep <= rep_hi; rep++) {
        uint32_t seq = 1u;
        demod_setup(&d0, hist0, st, rep, force_std);
        feed(&d0, ph, s0, &seq, NULL, 0);
        SETTLE(&d0);
        memcpy(&snap[rep], &d0, sizeof(d0));
        memcpy(hsnap[rep], hist0, sizeof(hist0));
        seq_snap[rep] = seq;
        /* Clean reference from the same snapshot. */
        if (rep == rep_lo) {
            memset(g_ref, 0xff, sizeof(g_ref));
            run_t learn = { .n = 0 };
            feed(&d0, ph + s0, (noise_fields > 0 ? n - 4096u : s_end) - s0, &seq, &learn, 1);
            SETTLE(&d0);
            memcpy(&d0, &snap[rep], sizeof(d0));
            memcpy(hist0, hsnap[rep], sizeof(hist0));
            seq = seq_snap[rep];
        }
        clean[rep].n = 0;
        if (noise_fields > 0) {
            /* Long clean stream: count false gap events and lost publications. */
            int pub = 0, tot = 0, ge1 = 0, ge2 = 0, disp = 0, shift1 = 0, smear = 0;
            int n_del = 0, dup = 0, last_fid = -1;
            uint32_t nh = 0x811c9dc5u;
            uint32_t off = s0;
            /* --stream: the live impairment, one deletion every stream_ms of
             * the stream.  164 ms is 9.83 fields, so the deletions walk
             * through every position of the field. */
            const uint32_t del_period = stream_ms > 0.0 ? (uint32_t)(stream_ms * 1e-3 * FS) : 0u;
            uint32_t next_del = del_period ? s0 + del_period / 2u : 0xffffffffu;
            while (off < n - 4096u) {
                run_t part = { .n = 0 };
                uint32_t c = n - 4096u - off;
                int del_now = 0;
                if (c > 2000000u) c = 2000000u;
                if (del_period && next_del >= off && next_del - off <= c) {
                    c = next_del - off;
                    del_now = 1;
                }
                feed(&d0, ph + off, c, &seq, &part, 0);
                off += c;
                if (del_now) {
                    const uint32_t g = (stream_mix > 0 && (n_del % stream_mix) == stream_mix - 1)
                                           ? 23040u : 30720u;
                    if (off + g < n - 4096u) off += g;
                    n_del++;
                    next_del = off + del_period;
                }
                for (int i = 0; i < part.n; i++) {
                    tot++;
                    nh = mix32(nh, part.f[i].hash);
                    pub += part.f[i].pub;
                    if (part.f[i].pub) {
                        /* the same source field shown twice is not a new picture */
                        if (part.f[i].fid >= 0 && part.f[i].fid == last_fid) dup++;
                        last_fid = part.f[i].fid;
                    }
                    ge1 += part.f[i].ge == 1;
                    ge2 += part.f[i].ge > 1;
                    int d2 = part.f[i].pub && part.f[i].displaced >= 3 && part.f[i].max_delta >= 2;
                    int d1 = part.f[i].pub && part.f[i].displaced >= 3 && part.f[i].max_delta == 1;
                    disp += d2;
                    shift1 += d1;
                    smear += part.f[i].pub && part.f[i].smear >= 4;
                    if (!quiet && (d1 || d2 || part.f[i].ge || !part.f[i].pub))
                        printf("    field %d: fid=%d lines=%d rows=%d blank=%d ge=%d pub=%d fresh=%d "
                               "stale=%d displaced=%d(max %d) smear=%d\n", tot, part.f[i].fid,
                               part.f[i].lines, part.f[i].rows, part.f[i].blank, part.f[i].ge,
                               part.f[i].pub, part.f[i].fresh, part.f[i].stale,
                               part.f[i].displaced, part.f[i].max_delta, part.f[i].smear);
                }
            }
            printf("noise-only %s snr=%.0f dB repair=%d: fields=%d published=%d (%.2f%%) "
                   "gap_events=1:%d >1:%d published: displaced=%d shift1=%d smear=%d",
                   st->name, snr, rep, tot, pub, tot ? 100.0 * pub / tot : 0.0,
                   ge1, ge2, disp, shift1, smear);
            if (g_want_hash) printf(" hash=%08x", nh);
            printf("\n");
            if (del_period) {
                /* Source fields in the span, and what reached the display. */
                const double fld = (double)st->hl_per_field / (2.0 * st->line_hz) * (double)FS;
                const int src = (int)(((double)(n - 4096u - s0)) / fld);
                const double sec = (double)(n - 4096u - s0) / (double)FS;
                printf("  stream: %d deletions (one per %.0f ms%s), %d source fields in %.2f s: "
                       "shown %d = %.2f per s, not shown %d, shown twice %d, out of place %d "
                       "(two or more rows %d, one row %d, smeared %d)\n",
                       n_del, stream_ms, stream_mix > 0 ? ", some 23,040" : "", src, sec,
                       pub - dup, (double)(pub - dup) / sec, src - (pub - dup), dup,
                       disp + shift1 + smear, disp, shift1, smear);
#ifdef CVBS_GAP_SUSPECT_MAX
                printf("  repair: cand=%u confirmed=%u cross=%u late=%u ambiguous=%u unverified=%u "
                       "fuse=%u suspend_left=%u", d0.gap_stat_cand, d0.gap_stat_confirmed,
                       d0.gap_stat_cross, d0.gap_stat_late, d0.gap_stat_ambig,
                       d0.gap_stat_unverified, d0.gap_stat_fuse, (unsigned)d0.gap_suspend);
#ifdef FM_GAP_LEN_TOL
                printf(" len_held=%u", d0.gap_stat_len);
#endif
#ifdef FM_GAP_ROOM_MIN
                printf(" line_avg=%.2f line_field=%.2f room_2ms=%d room_1p5ms=%d noroom=%u",
                       (double)d0.line_avg_x100 / 100.0, (double)fm_cvbs_field_line_samples(&d0),
                       fm_cvbs_gap_room(&d0, 1), fm_cvbs_gap_room(&d0, 0),
                       (unsigned)d0.gap_noroom);
                /* the daemon's gap_dev_1p5ms / gap_dev_2ms status keys */
                for (int c = 0; c < 2; c++)
                    printf(" dev_%s=%u,%d,%d,%d", c ? "2ms" : "1p5ms", d0.gap_dev_n[c],
                           d0.gap_dev_n[c] ? d0.gap_dev_sum[c] / (int)d0.gap_dev_n[c] : 0,
                           d0.gap_dev_n[c] ? d0.gap_dev_min[c] : 0,
                           d0.gap_dev_n[c] ? d0.gap_dev_max[c] : 0);
#endif
                printf("\n");
#endif
                if (rep == 1 && disp) rc_noise = 1;
                if (rep == 1 && min_shown >= 0.0 &&
                    (shift1 || smear || (double)(pub - dup) / sec < min_shown)) rc_noise = 1;
            }
            continue;
        }
        feed(&d0, ph + s0, s_end - s0, &seq, &clean[rep], 0);
        SETTLE(&d0);
        int cpub = 0;
        for (int i = 0; i < clean[rep].n; i++) cpub += clean[rep].f[i].pub;
        if (!quiet) {
            printf("%s snr=%.0f dB repair=%d: clean stream %d fields, %d published, "
                   "rows/field=%d lines=%d\n", st->name, snr, rep, clean[rep].n, cpub,
                   clean[rep].n ? clean[rep].f[clean[rep].n - 1].rows : 0,
                   clean[rep].n ? clean[rep].f[clean[rep].n - 1].lines : 0);
            if (n_show) print_run("clean", &clean[rep]);
        }
    }
    if (noise_fields > 0) { free(ph); return rc_noise; }

    FILE *fc = csv ? fopen(csv, "w") : NULL;
    if (fc) fprintf(fc, "std,snr,repair,gap,pos_lines,outcome,missing,extra,displaced_fields,"
                        "smear_fields,max_delta,max_displaced,max_smear,ge1,ge2\n");

    const uint32_t f0 = field_start(st, warm);
    const double sweep_lines = (double)sweep_fields * (double)st->hl_per_field / 2.0;
    const int n_pos = (int)(sweep_lines / step);
    int rc = 0;

    if (false_edge) {
        /* A sync-level pulse (72 samples = one H-sync width) inside a picture
         * line, on one line or on several consecutive lines at the same phase;
         * the stream is otherwise intact, so nothing should be lost.  With
         * --kill-sync the real H-sync between two pulses is flattened to the
         * blanking level: two off-grid edges one line apart with no on-grid
         * edge between them is exactly what a deletion looks like, so fields
         * may be lost there, but none may be published out of place. */
        printf("false-edge %s snr=%.0f dB: 72-sample sync-level pulse at line 100 + phase"
               ", %d line(s)%s\n", st->name, snr, false_lines,
               kill_sync ? ", H-sync between them removed" : "");
        for (int rep = rep_lo; rep <= rep_hi; rep++) {
            int lost = 0, disp = 0, runs = 0;
            unsigned unver = 0u, fuse = 0u;
            char bar[64];
            int nb = 0;
            for (double phs = 0.10; phs < 0.96; phs += 0.02) {
                int8_t *mod = (int8_t *)malloc(s_end - s0);
                if (!mod) return 1;
                memcpy(mod, ph + s0, s_end - s0);
                for (int k = 0; k < false_lines; k++) {
                    uint32_t pos = f0 + (uint32_t)((100.0 + (double)k + phs) * line);
                    memset(mod + (pos - s0), -70, 72);
                    if (kill_sync && k + 1 < false_lines) {
                        /* H-sync of line 101 + k, with a few samples of margin */
                        uint32_t hs = f0 + (uint32_t)((101.0 + (double)k) * line);
                        memset(mod + (hs - s0) - 4u, -28, 84);
                    }
                }
                static fm_cvbs_demod_t d;
                static uint32_t hist[2 * CVBS_OUT_H_MAX * W];
                memcpy(&d, &snap[rep], sizeof(d));
                memcpy(hist, hsnap[rep], sizeof(hist));
                d.tf_prev = hist;
                uint32_t seq = seq_snap[rep];
                run_t run = { .n = 0 };
                feed(&d, mod, s_end - s0, &seq, &run, 0);
                SETTLE(&d);
                free(mod);
                res_t res;
                classify(&clean[rep], &run, &res);
                runs++;
                lost += res.missing;
                disp += res.displaced_f;
#ifdef CVBS_GAP_SUSPECT_MAX
                unver += d.gap_stat_unverified - snap[rep].gap_stat_unverified;
                fuse += d.gap_stat_fuse - snap[rep].gap_stat_fuse;
#endif
                if (nb < 60) bar[nb++] = g_ochar[res.out];
            }
            bar[nb] = 0;
            printf("  repair=%d: %d phases 0.10..0.94, fields lost=%d, published displaced=%d, "
                   "unverified=%u, fuse=%u\n    [%s]\n", rep, runs, lost, disp, unver, fuse, bar);
            if (rep == 1 && disp) rc = 1;
        }
        free(ph);
        return rc;
    }

    for (int gi = 0; gi < n_gaps; gi++) {
        const uint32_t gap = gaps[gi];
        for (int rep = rep_lo; rep <= rep_hi; rep++) {
            res_t *all = (res_t *)calloc((size_t)n_pos, sizeof(res_t));
            if (!all) return 1;
#pragma omp parallel
            {
                fm_cvbs_demod_t *d = (fm_cvbs_demod_t *)malloc(sizeof(*d));
                uint32_t *hist = (uint32_t *)malloc(sizeof(hist0));
#pragma omp for schedule(dynamic, 8)
                for (int p = 0; p < n_pos; p++) {
                    if (p % shard_n != shard_k) { all[p].out = O_N; continue; }
                    uint32_t pos = f0 + (uint32_t)((double)p * step * line);
                    memcpy(d, &snap[rep], sizeof(*d));
                    memcpy(hist, hsnap[rep], sizeof(hist0));
                    d->tf_prev = hist;
                    uint32_t seq = seq_snap[rep];
                    run_t run = { .n = 0 };
                    feed(d, ph + s0, pos - s0, &seq, &run, 0);
                    uint32_t at = pos + gap;
                    if (second_n) {
                        uint32_t keep = (uint32_t)(second_after * line);
                        if (at + keep + second_n < s_end) {
                            feed(d, ph + at, keep, &seq, &run, 0);
                            at += keep + second_n;
                        }
                    }
                    feed(d, ph + at, s_end - at, &seq, &run, 0);
                    SETTLE(d);
                    classify(&clean[rep], &run, &all[p]);
                    for (int k = 0; k < n_show; k++) {
                        if (fabs(show[k] - (double)p * step) < step * 0.5) {
#pragma omp critical
                            {
                                printf("gap=%u repair=%d at line %.3f -> %s\n", gap, rep,
                                       (double)p * step, g_oname[all[p].out]);
                                print_run("fields", &run);
                            }
                        }
                    }
                }
                free(d);
                free(hist);
            }
            /* Summary by region of the deletion start, in lines from the start
             * of the field's vertical interval. */
            int tot[O_N] = { 0 };
            int worst_delta = 0, worst_missing = 0, extra = 0, n_tested = 0;
            uint64_t sweep_hash = 0u;
            for (int p = 0; p < n_pos; p++) {
                if (all[p].out == O_N) continue;   /* another shard's position */
                n_tested++;
                sweep_hash += (uint64_t)all[p].hash * (uint64_t)(2 * p + 1);
                tot[all[p].out]++;
                if (all[p].max_delta > worst_delta) worst_delta = all[p].max_delta;
                if (all[p].missing > worst_missing) worst_missing = all[p].missing;
                extra += all[p].extra;
                if (fc) fprintf(fc, "%s,%.0f,%d,%u,%.4f,%s,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                                st->name, snr, rep, gap, (double)p * step,
                                g_oname[all[p].out], all[p].missing, all[p].extra,
                                all[p].displaced_f, all[p].smear_f, all[p].max_delta,
                                all[p].max_displaced, all[p].max_smear, all[p].ge1, all[p].ge2);
            }
            printf("\n%s snr=%.0f dB gap=%u samples (%.3f ms, %.2f lines) repair=%d: %d positions "
                   "(step %.3f line)\n", st->name, snr, gap, 1000.0 * gap / FS,
                   (double)gap / line, rep, n_tested, step);
            printf("  outcome:");
            for (int o = 0; o < O_N; o++)
                printf(" %s=%d (%.1f%%)", g_oname[o], tot[o],
                       n_tested ? 100.0 * tot[o] / n_tested : 0.0);
            printf("\n  worst: fields lost in one event=%d, displacement=%d rows, "
                   "extra publications=%d\n", worst_missing, worst_delta, extra);
            if (second_n)
                printf("  second deletion: %u samples, %.2f lines after the first\n",
                       second_n, second_after);
            if (g_want_hash) printf("  hash=%016llx\n", (unsigned long long)sweep_hash);
            if (!quiet) {
                const double bin = 10.0;
                printf("  by start line (bins of %.0f lines; '.'=ok s=smear 1=shift1 x=drop1 "
                       "X=drop>=2 D=displaced; worst outcome per 1/4 bin):\n", bin);
                for (double b = 0.0; b < sweep_lines; b += bin) {
                    int c[O_N] = { 0 }, nn = 0;
                    char cells[5] = "    ";
                    for (int q = 0; q < 4; q++) {
                        int cq[O_N] = { 0 }, nq = 0;
                        for (int p = 0; p < n_pos; p++) {
                            double l = (double)p * step;
                            if (all[p].out == O_N) continue;
                            if (l >= b + q * bin / 4.0 && l < b + (q + 1) * bin / 4.0) {
                                cq[all[p].out]++;
                                c[all[p].out]++;
                                nq++;
                                nn++;
                            }
                        }
                        if (!nq) continue;
                        /* Worst outcome present in the quarter bin wins. */
                        for (int o = O_N - 1; o >= 0; o--)
                            if (cq[o]) { cells[q] = g_ochar[o]; break; }
                    }
                    if (!nn) continue;
                    if (c[O_OK] == nn) continue;
                    printf("    %6.1f-%6.1f [%s] ok=%3d smear=%3d shift1=%3d drop1=%3d drop>=2=%3d "
                           "displaced=%3d\n", b, b + bin, cells, c[O_OK], c[O_SMEAR],
                           c[O_SHIFT1], c[O_DROP1], c[O_DROPN], c[O_DISPLACED]);
                }
            }
            if (rep == 1 && tot[O_DISPLACED]) rc = 1;
            if (rep == 1 && strict && tot[O_OK] != n_tested) rc = 1;
            if (rep == 1 && min_ok >= 0.0 &&
                (tot[O_SMEAR] || tot[O_SHIFT1] ||
                 100.0 * (double)tot[O_OK] < min_ok * (double)n_tested)) rc = 1;
            /* Displacement histogram of the published-but-wrong fields. */
            if (tot[O_DISPLACED]) {
                int h[5] = { 0 };
                for (int p = 0; p < n_pos; p++) {
                    if (all[p].out != O_DISPLACED) continue;
                    int m = all[p].max_delta;
                    h[m < 8 ? 0 : m < 20 ? 1 : m < 28 ? 2 : m < 40 ? 3 : 4]++;
                }
                printf("  displaced by rows: 2-7=%d 8-19=%d 20-27=%d 28-39=%d >=40=%d\n",
                       h[0], h[1], h[2], h[3], h[4]);
            }
            free(all);
        }
    }
    if (fc) fclose(fc);
    free(ph);
    return rc;
}
