/*
 * test_fm_sync_detect.c — host test for the shared V-sync detector and the
 * ring-window arithmetic used by the field-aligned capture.
 *
 * Everything here is synthetic: a phase-code stream generated from the same
 * 625i/525i line structure the FM-CVBS test suite uses (broad pulses in the
 * vertical interval, 4.7 us H-sync, 52 us active video).  No hardware.
 *
 * What it proves:
 *   1. every V-sync in the stream is found, and the reported index is the field
 *      start to within a few microseconds;
 *   2. consecutive V-syncs are spaced by the field period to within a couple of
 *      samples, i.e. the detector does not drift;
 *   3. chunking the feed arbitrarily changes nothing;
 *   4. the ring window arithmetic selects exactly the bytes it claims, including
 *      across the wrap, and reports "not ready" until they are all produced;
 *   5. two captures taken at different absolute times but sliced at the same
 *      offset from a detected V-sync start on the same field row — the property
 *      the bench test has to demonstrate on the device.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fm_sync_detect.h"

static int failures;

#define CHECK(cond, ...)                                                        \
    do {                                                                        \
        if (!(cond)) {                                                          \
            fprintf(stderr, "FAIL: ");                                          \
            fprintf(stderr, __VA_ARGS__);                                       \
            fprintf(stderr, "\n");                                              \
            failures++;                                                         \
        }                                                                       \
    } while (0)

/* ------------------------------------------------------------------------- */
/* Synthetic CVBS -> phase-code generator.                                    */

typedef struct {
    double fs;
    double line_dur;
    double field_lines;      /* 312.5 PAL / 262.5 NTSC */
    int    pal;
    int    first_active;
    double act_start_us;
    double act_end_us;
} gen_t;

static void gen_init(gen_t *g, double fs, int pal)
{
    g->fs = fs;
    g->pal = pal;
    g->line_dur = pal ? (1.0 / 15625.0) : (1.0 / 15734.2657);
    g->field_lines = pal ? 312.5 : 262.5;
    g->first_active = pal ? 23 : 20;
    g->act_start_us = pal ? 10.5 : 9.6;
    g->act_end_us = pal ? 62.5 : 62.0;
}

/* Composite level for absolute sample index s, in [0,1]. */
static double gen_cvbs(const gen_t *g, uint32_t s)
{
    const double t = (double)s / g->fs;
    const double line_f = t / g->line_dur;
    const double field_f = t / (g->field_lines * g->line_dur);
    const int line = (int)(line_f - floor(field_f) * g->field_lines);
    const double t_us = (line_f - floor(line_f)) * g->line_dur * 1e6;

    if (line < 3) {
        /* Vertical sync: two broad pulses per line (27.1 us low, 4.5 us high). */
        double half = (t_us < 31.778) ? t_us : (t_us - 31.778);
        return (half < 27.1) ? 0.0 : 0.286;
    }
    if (line < 6) {
        double half = (t_us < 31.778) ? t_us : (t_us - 31.778);
        return (half < 2.3) ? 0.0 : 0.286;
    }
    if (t_us < 4.7) return 0.0;                       /* H-sync */
    if (t_us >= g->act_start_us && t_us < g->act_end_us) {
        /* A 4-row band pattern is enough: the detector only cares about sync. */
        int row = line - g->first_active;
        if (row < 0) row = 0;
        return 0.286 + 0.714 * (0.25 + 0.5 * ((row / 4) & 1));
    }
    return 0.286;                                     /* blanking / burst */
}

/* Phase code: 127 codes == pi radians, so a full 0..1 composite swing maps to
 * -127..+127 like the AP's FM-S8 discriminator. */
static int8_t gen_phase(const gen_t *g, uint32_t s)
{
    double cvbs = gen_cvbs(g, s);
    int v = (int)lrint((cvbs - 0.5) * 254.0);
    if (v > 127) v = 127;
    if (v < -128) v = -128;
    return (int8_t)v;
}

/* Field row carried by absolute sample s, or -1 while in the vertical interval. */
static int gen_row(const gen_t *g, uint32_t s)
{
    const double t = (double)s / g->fs;
    const double field_f = t / (g->field_lines * g->line_dur);
    const int line = (int)((t / g->line_dur) - floor(field_f) * g->field_lines);
    int row = line - g->first_active;
    return row;
}

/* ------------------------------------------------------------------------- */

static int8_t *make_stream(const gen_t *g, uint32_t n)
{
    int8_t *p = (int8_t *)malloc(n);
    if (!p) { fprintf(stderr, "OOM\n"); exit(2); }
    for (uint32_t i = 0; i < n; i++) p[i] = gen_phase(g, i);
    return p;
}

/* Collect every V-sync index from a stream fed in `chunk`-sized pieces. */
static int collect_vsyncs(const int8_t *p, uint32_t n, uint32_t chunk, uint32_t fs,
                          int invert, uint32_t *out, int max_out)
{
    fm_sync_det_t d;
    fm_sync_detect_init(&d, fs, invert);
    int nv = 0;
    uint32_t off = 0;
    while (off < n) {
        uint32_t c = (n - off < chunk) ? (n - off) : chunk;
        int prev = (int)d.vsyncs;
        fm_sync_detect_feed(&d, p + off, c);
        if ((int)d.vsyncs != prev && nv < max_out) out[nv++] = d.last_vsync;
        off += c;
    }
    return nv;
}

static void test_detect(int pal, double fs, const char *label)
{
    gen_t g;
    gen_init(&g, fs, pal);
    const double field_dur = g.field_lines * g.line_dur;
    const uint32_t n = (uint32_t)(field_dur * fs * 12.0);   /* 12 fields */
    int8_t *p = make_stream(&g, n);

    static uint32_t vs[64];
    int nv = collect_vsyncs(p, n, 4096, (uint32_t)fs, 0, vs, 64);
    int expect = (int)(12.0 - 0.5);   /* the last field edge may be past the end */
    CHECK(nv >= expect - 1 && nv <= expect + 1,
          "%s: found %d V-syncs, expected about %d", label, nv, expect);

    /* The first broad pulse of the field starts at field line 0, sample 0 of the
     * field.  Allow 4 us for the slice crossing plus the envelope settling. */
    const double tol = 4e-6 * fs;
    double worst_edge = 0.0;
    double worst_gap = 0.0;
    for (int i = 0; i < nv; i++) {
        double truth = floor((double)vs[i] / (field_dur * fs) + 0.5) * field_dur * fs;
        double edge = fabs((double)vs[i] - truth);
        if (edge > worst_edge) worst_edge = edge;
        if (i > 0) {
            double gap = (double)(vs[i] - vs[i - 1]);
            double gerr = fabs(gap - field_dur * fs);
            if (gerr > worst_gap) worst_gap = gerr;
        }
    }
    CHECK(worst_edge <= tol, "%s: worst edge error %.0f samples (%.1f us), tol %.0f",
          label, worst_edge, worst_edge / fs * 1e6, tol);
    /* Spacing must be exact to a sample or two: a drifting field clock is the
     * failure the half-line model exists to prevent. */
    CHECK(worst_gap <= 2.0, "%s: worst field-period error %.0f samples", label, worst_gap);

    /* Chunk invariance: same indices for 1, 7, 983 and 65536-sample feeds. */
    static uint32_t other[64];
    const uint32_t chunks[] = { 1u, 7u, 983u, 65536u };
    for (unsigned c = 0; c < sizeof(chunks) / sizeof(chunks[0]); c++) {
        int nv2 = collect_vsyncs(p, n, chunks[c], (uint32_t)fs, 0, other, 64);
        int same = (nv2 == nv) && (memcmp(vs, other, (size_t)nv * sizeof(uint32_t)) == 0);
        CHECK(same, "%s: chunk %u changes the V-sync indices (%d vs %d)",
              label, chunks[c], nv2, nv);
    }

    printf("%s @ %.0f MSPS: %d V-syncs, worst edge %.1f us, worst period error %.0f samples, "
           "chunk-invariant\n", label, fs / 1e6, nv, worst_edge / fs * 1e6, worst_gap);
    free(p);
}

/* Two captures at different absolute times, sliced at the same offset from a
 * detected V-sync, must start on the same field row. */
static void test_alignment(int pal, double fs, const char *label)
{
    gen_t g;
    gen_init(&g, fs, pal);
    const double field_dur = g.field_lines * g.line_dur;
    const uint32_t field_n = (uint32_t)(field_dur * fs);
    const uint32_t cap_n = (uint32_t)(0.008 * fs);      /* 8 ms capture */
    const uint32_t offset = (uint32_t)(0.002 * fs);     /* 2 ms after the edge */
    const uint32_t starts[4] = { 0u, field_n-12345u, field_n-40000u, field_n-70000u };
    int rows[4] = {0};
    int nfound = 0;

    for (unsigned c = 0; c < 4; c++) {
        int8_t *p = make_stream(&g, starts[c] + cap_n);
        static uint32_t vs[8];
        int nv = collect_vsyncs(p + starts[c], cap_n, 4096, (uint32_t)fs, 0, vs, 8);
        free(p);
        CHECK(nv == (c != 0), "%s: unexpected edge count %d at %u", label, nv, starts[c]);
        if (nv == 0) continue;
        uint32_t target = starts[c] + vs[0] + offset;
        if (target >= starts[c] + cap_n) continue;       /* window past the end */
        rows[nfound++] = gen_row(&g, target);
        CHECK(rows[nfound - 1] >= 0 && rows[nfound - 1] < (pal ? 288 : 240),
              "%s: aligned window starts on row %d (outside the active field)",
              label, rows[nfound - 1]);
    }
    CHECK(nfound >= 3, "%s: only %d captures produced an aligned window", label, nfound);
    for (int i = 1; i < nfound; i++) {
        CHECK(rows[i] == rows[0],
              "%s: aligned windows start on different rows (%d vs %d)", label, rows[i], rows[0]);
    }
    /* Without the alignment the same captures start wherever the clock happens to
     * be, which is the whole point of the exercise. */
    int unaligned_distinct = 0;
    {
        int prev = -1;
        for (unsigned c = 0; c < 4; c++) {
            int r = gen_row(&g, starts[c]);
            if (r >= 0 && prev >= 0 && r != prev) unaligned_distinct++;
            prev = r;
        }
    }
    CHECK(unaligned_distinct > 0,
          "%s: the test offsets happen to be field-aligned, the check is vacuous", label);
    printf("%s alignment: %d captures all start on row %d (unaligned rows differ)\n",
           label, nfound, rows[0]);
}

/* Ring arithmetic: a producer writing 8 B/sample and a consumer slicing a window
 * at (vsync + offset) must read exactly the samples the producer wrote there,
 * including across the wrap, and must report "not ready" until they exist. */
static void test_ring(void)
{
    enum { RING = 4096u };               /* bytes: 512 samples */
    static uint8_t ring[RING];
    static uint8_t out[256];
    const uint32_t wr0 = 1000u;          /* producer position when the V-sync is seen */
    const int32_t  offsets[] = { 0, 3, 64, 200, -5 };
    const uint32_t win = 64u;
    int ok = 1;

    /* Fill the whole ring with the stream byte pattern (position mod 251 so a
     * wrap is detectable and the values are not symmetric). */
    for (uint32_t i = 0; i < RING; i++) ring[i] = (uint8_t)((i * 7u + 3u) % 251u);

    for (unsigned k = 0; k < sizeof(offsets) / sizeof(offsets[0]); k++) {
        const uint32_t target = fm_sync_ring_target(wr0, offsets[k], RING);
        /* Copy the window out the way the hook streams it: at most two segments. */
        uint32_t done = 0;
        while (done < win) {
            uint32_t at = (target + done) % RING;
            uint32_t seg = RING - at;
            if (seg > win - done) seg = win - done;
            memcpy(out + done, ring + at, seg);
            done += seg;
        }
        /* Byte b of the window is stream position (wr0 + offset*8 + b). */
        for (uint32_t b = 0; b < win; b++) {
            uint32_t stream_pos = (uint32_t)((int64_t)wr0 + (int64_t)offsets[k] * 8 + (int64_t)b);
            if (out[b] != ring[stream_pos % RING]) { ok = 0; }
        }
        /* Readiness must be exactly "all `win` bytes produced and none lapped". */
        for (uint32_t extra = 0; extra < RING; extra += 8u) {
            uint32_t wr = (wr0 + extra) % RING;
            int ready = fm_sync_ring_ready(target, wr, win, RING);
            uint32_t ahead = fm_sync_ring_ahead(target, wr, RING);
            int should = (ahead >= win) && ((RING - ahead) > win);
            if (ready != should) ok = 0;
        }
    }
    CHECK(ok, "ring arithmetic: readiness or byte identity mismatch");
    printf("ring window arithmetic: %u-byte windows byte-exact across the wrap, "
           "readiness monotonic\n", win);
}

static void test_snapshot(void)
{
    enum { N = 8192, oldest = N - 5100 };
    static uint32_t iq[2*N];
    uint32_t start = 0;
    CHECK(fm_sync_window(iq, N, 0, 0, 512, 0, &start) == 1, "flat IQ");
    double phase = 0;
    for (unsigned i = 0; i < N; ++i) {
        /* An H pulse during acquisition, then a broad pulse spanning wrap. */
        phase += (i % 980 < 70 || (i >= 5000 && i < 5416)) ? -1.0 : 0.5;
        uint16_t a = (int16_t)lrint(12000*cos(phase));
        uint16_t b = (int16_t)lrint(12000*sin(phase));
        iq[2*((oldest+i)%N)+1] = a | ((uint32_t)b << 16);
    }
    CHECK(fm_sync_window(iq,N,oldest,1,512,-20,&start)==0 && start==N-120,
          "wrapped negative offset: %u", start);
    CHECK(fm_sync_window(iq,N,oldest,1,512,200,&start)==0 && start==100,
          "wrapped positive offset: %u", start);
    CHECK(fm_sync_window(iq,N,oldest,1,512,-5001,&start)==3, "before snapshot");
    CHECK(fm_sync_window(iq,N,oldest,1,512,3000,&start)==3, "past snapshot");
}

int main(void)
{
    test_snapshot();
    test_detect(1, 15360000.0, "PAL");
    test_detect(0, 15360000.0, "NTSC");
    test_detect(1, 7680000.0, "PAL bw3");
    test_alignment(1, 15360000.0, "PAL");
    test_alignment(0, 15360000.0, "NTSC");
    test_ring();

    if (failures == 0) {
        printf("fm_sync_detect host test: ALL PASS\n");
        return 0;
    }
    fprintf(stderr, "fm_sync_detect host test: %d FAILURES\n", failures);
    return 1;
}
