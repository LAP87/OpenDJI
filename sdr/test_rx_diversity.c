/*
 * test_rx_diversity.c — host tests for the clipping-aware lane selector.
 *
 * Covers the detector, the selection rules, hysteresis, odd block counts and
 * the phase-continuity property the daemon relies on: switching between two
 * coherent lanes must not perturb the FM discriminator angle.
 *
 * Build (also done by sdr/build.sh):
 *   gcc -O2 -Wall -Wextra -I. rx_diversity.c test_rx_diversity.c -o t_div
 */
#include <stdio.h>
#include <string.h>

#include "rx_diversity.h"
#include "fm_s8_ap.h"

static int failures;

static void check(int cond, const char *what)
{
    if (!cond) {
        printf("FAIL %s\n", what);
        failures++;
    } else {
        printf("ok   %s\n", what);
    }
}

/* 2x2 interleaved block: lane 0 = (amp0, amp0/2), lane 1 = (amp1, amp1/2). */
static void fill_flat(int16_t *lanes, uint32_t n, int amp0, int amp1)
{
    for (uint32_t k = 0; k < n; k++) {
        lanes[4u * k + 0u] = (int16_t)amp0;
        lanes[4u * k + 1u] = (int16_t)(amp0 / 2);
        lanes[4u * k + 2u] = (int16_t)amp1;
        lanes[4u * k + 3u] = (int16_t)(amp1 / 2);
    }
}

static int lane_copy_equals(const int16_t *lanes, uint32_t first, uint32_t count,
                            int lane, const int16_t *out)
{
    for (uint32_t k = 0; k < count; k++) {
        if (out[2u * (first + k) + 0u] != lanes[4u * (first + k) + 2u * (uint32_t)lane + 0u])
            return 0;
        if (out[2u * (first + k) + 1u] != lanes[4u * (first + k) + 2u * (uint32_t)lane + 1u])
            return 0;
    }
    return 1;
}

static void cfg_for(odji_div_cfg_t *cfg, uint32_t block, int32_t clip,
                    uint32_t silence, uint32_t hyst)
{
    odji_div_cfg_default(cfg);
    cfg->block_size = block;
    cfg->clip_threshold = clip;
    cfg->silence_floor = silence;
    cfg->hysteresis_blocks = hyst;
}

/* Clean input: no lane clips, so the selection must stay on lane 0. */
static void test_clean_no_switch(void)
{
    enum { BLOCK = 64, NBLK = 10 };
    int16_t lanes[4 * BLOCK * NBLK];
    int16_t out[2 * BLOCK * NBLK];
    odji_div_cfg_t cfg;
    odji_div_state_t st;

    cfg_for(&cfg, BLOCK, 2040, 4u, 2u);
    odji_div_init(&st, &cfg);
    fill_flat(lanes, BLOCK * NBLK, 500, 300);
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, BLOCK * NBLK, NULL, out);

    check(st.switches == 0u, "clean: no switches");
    check(st.lane == 0, "clean: stays on lane 0");
    check(st.clips[0] == 0u && st.clips[1] == 0u, "clean: detector sees no clips");
    check(lane_copy_equals(lanes, 0u, BLOCK * NBLK, 0, out),
          "clean: output is lane 0");
}

/* One lane clips for six blocks; the selection follows and returns. */
static void test_one_lane_clips(void)
{
    enum { BLOCK = 64, NBLK = 12 };
    int16_t lanes[4 * BLOCK * NBLK];
    int16_t out[2 * BLOCK * NBLK];
    odji_div_cfg_t cfg;
    odji_div_state_t st;

    cfg_for(&cfg, BLOCK, 2040, 4u, 2u);
    odji_div_init(&st, &cfg);
    for (uint32_t b = 0; b < NBLK; b++) {
        int a0 = (b >= 2u && b < 8u) ? 2047 : 500;
        fill_flat(lanes + 4u * BLOCK * b, BLOCK, a0, 300);
    }
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, BLOCK * NBLK, NULL, out);

    check(st.switches == 2u, "clip: switches to lane 1 and back (2 switches)");
    check(st.lane == 0, "clip: ends on lane 0");
    check(lane_copy_equals(lanes, 5u * BLOCK, BLOCK, 1, out),
          "clip: output uses lane 1 inside the clipped window");
    check(lane_copy_equals(lanes, 10u * BLOCK, BLOCK, 0, out),
          "clip: output returns to lane 0 after the window");
    check(st.clips[0] > st.clips[1], "clip: cumulative clips favour lane 1");
}

/* Both lanes at the rail: no meaningful advantage, no switch. */
static void test_both_clipped_no_switch(void)
{
    enum { BLOCK = 64, NBLK = 8 };
    int16_t lanes[4 * BLOCK * NBLK];
    int16_t out[2 * BLOCK * NBLK];
    odji_div_cfg_t cfg;
    odji_div_state_t st;

    cfg_for(&cfg, BLOCK, 2040, 4u, 2u);
    odji_div_init(&st, &cfg);
    fill_flat(lanes, BLOCK * NBLK, 2047, 2047);
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, BLOCK * NBLK, NULL, out);

    check(st.switches == 0u, "both clipped: no switch");
    check(st.lane == 0, "both clipped: stays on lane 0");
    check(lane_copy_equals(lanes, 0u, BLOCK * NBLK, 0, out),
          "both clipped: output is lane 0");
}

/* A silent lane is never selected, in either direction. */
static void test_silent_lane(void)
{
    enum { BLOCK = 64, NBLK = 8 };
    int16_t lanes[4 * BLOCK * NBLK];
    int16_t out[2 * BLOCK * NBLK];
    odji_div_cfg_t cfg;
    odji_div_state_t st;

    cfg_for(&cfg, BLOCK, 2040, 4u, 2u);

    /* lane 1 silent while lane 0 clips: stay on lane 0, never pick the dead lane. */
    odji_div_init(&st, &cfg);
    fill_flat(lanes, BLOCK * NBLK, 2047, 0);
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, BLOCK * NBLK, NULL, out);
    check(st.switches == 0u, "silent backup: no switch");
    check(st.lane == 0, "silent backup: lane 1 never chosen");
    check(lane_copy_equals(lanes, 0u, BLOCK * NBLK, 0, out),
          "silent backup: output is the live lane");

    /* lane 0 silent, lane 1 live: the dead lane must not be held. */
    odji_div_init(&st, &cfg);
    fill_flat(lanes, BLOCK * NBLK, 0, 300);
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, BLOCK * NBLK, NULL, out);
    check(st.switches == 1u, "dead primary: switches to lane 1");
    check(st.lane == 1, "dead primary: lane 1 selected");
    check(st.silent_blocks[0] == NBLK, "dead primary: lane 0 counted silent");
}

/* Threshold is inclusive: |I| or |Q| == threshold counts as a clip. */
static void test_threshold_edge(void)
{
    int16_t lanes[4 * 4];
    odji_div_block_t blk;
    odji_div_cfg_t cfg;

    cfg_for(&cfg, 4u, 1000, 4u, 2u);
    memset(lanes, 0, sizeof(lanes));
    lanes[4 * 0 + 0] =  999;   /* just below */
    lanes[4 * 1 + 0] = 1000;   /* at threshold */
    lanes[4 * 2 + 1] = -1000;  /* at threshold, negative rail side */
    lanes[4 * 3 + 1] =  999;
    odji_div_measure(&cfg, lanes, 4u, &blk);
    check(blk.clips[0] == 2u, "threshold: 999 is clean, 1000 is clipped (both signs)");
    check(blk.clips[1] == 0u, "threshold: silent lane has no clips");

    lanes[4 * 0 + 0] = 2047;
    odji_div_measure(&cfg, lanes, 4u, &blk);
    check(blk.clips[0] == 3u, "threshold: 2047 clips");
}

/* A single anomalous block must not move the selection. */
static void test_hysteresis(void)
{
    enum { BLOCK = 64 };
    int16_t lanes[4 * BLOCK * 8];
    int16_t out[2 * BLOCK * 8];
    odji_div_cfg_t cfg;
    odji_div_state_t st;

    /* One clipped block, hysteresis 2: no switch. */
    cfg_for(&cfg, BLOCK, 2040, 4u, 2u);
    odji_div_init(&st, &cfg);
    for (uint32_t b = 0; b < 8u; b++)
        fill_flat(lanes + 4u * BLOCK * b, BLOCK, b == 3u ? 2047 : 500, 300);
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, BLOCK * 8u, NULL, out);
    check(st.switches == 0u, "hysteresis: one block does not switch");
    check(st.pending_blocks == 0u, "hysteresis: pending vote cleared");

    /* Two consecutive clipped blocks, hysteresis 3: still no switch. */
    cfg_for(&cfg, BLOCK, 2040, 4u, 3u);
    odji_div_init(&st, &cfg);
    for (uint32_t b = 0; b < 8u; b++)
        fill_flat(lanes + 4u * BLOCK * b, BLOCK,
                  (b == 3u || b == 4u) ? 2047 : 500, 300);
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, BLOCK * 8u, NULL, out);
    check(st.switches == 0u, "hysteresis: two blocks < three-block threshold");

    /* Three consecutive clipped blocks: switch. */
    odji_div_init(&st, &cfg);
    for (uint32_t b = 0; b < 8u; b++)
        fill_flat(lanes + 4u * BLOCK * b, BLOCK,
                  (b >= 3u && b <= 5u) ? 2047 : 500, 300);
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, BLOCK * 8u, NULL, out);
    check(st.switches == 1u, "hysteresis: three blocks switch");
    check(st.lane == 1, "hysteresis: lane 1 selected");
}

/* A count that is not a multiple of the block size must still be fully copied. */
static void test_odd_block_count(void)
{
    enum { BLOCK = 64, N = BLOCK * 2 + 7 };
    int16_t lanes[4 * N];
    int16_t out[2 * N];
    odji_div_cfg_t cfg;
    odji_div_state_t st;

    cfg_for(&cfg, BLOCK, 2040, 4u, 2u);
    odji_div_init(&st, &cfg);
    fill_flat(lanes, N, 100, 200);
    for (uint32_t k = 0; k < 2u * N; k++) out[k] = (int16_t)0x5a5a;
    (void)odji_div_process(&st, lanes, N, NULL, out);

    int sentinel = 0;
    for (uint32_t k = 0; k < 2u * N; k++)
        if (out[k] == (int16_t)0x5a5a) sentinel = 1;
    check(!sentinel, "odd count: every output sample written");
    check(st.blocks == 3u, "odd count: two full blocks + one partial");
    check(st.switches == 0u, "odd count: no spurious switch");

    /* count smaller than one block: a single partial block. */
    odji_div_init(&st, &cfg);
    memset(out, 0, sizeof(out));
    (void)odji_div_process(&st, lanes, 5u, NULL, out);
    check(st.blocks == 1u, "short count: one partial block");
}

/* Two coherent lanes (lane 1 is exactly lane 0 / 2).  Switching must not add a
 * phase discontinuity: the discriminator sees the same angle at every sample. */
static void test_phase_continuity(void)
{
    enum { BLOCK = 64, NBLK = 16, N = BLOCK * NBLK };
    static int16_t lanes[4 * N];
    static int16_t out[2 * N];
    static int8_t ph_ref[N];
    static int8_t ph_sel[N];
    odji_div_cfg_t cfg;
    odji_div_state_t st;

    cfg_for(&cfg, BLOCK, 2040, 4u, 2u);
    odji_div_init(&st, &cfg);

    /* Deterministic, varying complex signal with |lane 0| = 4000 (at the rail
     * for the detector) and lane 1 = lane 0 / 2 (2000, below it).  Exact
     * halving keeps the discriminator ratio scale-invariant. */
    static const int16_t vec[8][2] = {
        { 4000,     0 }, { 2828,  2828 }, {    0,  4000 }, { -2828,  2828 },
        { -4000,    0 }, { -2828, -2828 }, {    0, -4000 }, {  2828, -2828 }
    };
    for (uint32_t k = 0; k < N; k++) {
        const int16_t *v = vec[(k * 3u) % 8u];
        lanes[4u * k + 0u] = v[0];
        lanes[4u * k + 1u] = v[1];
        lanes[4u * k + 2u] = (int16_t)(v[0] / 2);
        lanes[4u * k + 3u] = (int16_t)(v[1] / 2);
    }

    (void)odji_div_process(&st, lanes, N, NULL, out);
    check(st.switches > 0u, "phase: selector actually switched lanes");

    for (uint32_t k = 1; k < N; k++) {
        ph_ref[k] = odji_fm_s8_phase(lanes[4u * (k - 1u) + 0u],
                                     lanes[4u * (k - 1u) + 1u],
                                     lanes[4u * k + 0u],
                                     lanes[4u * k + 1u]);
        ph_sel[k] = odji_fm_s8_phase(out[2u * (k - 1u) + 0u],
                                     out[2u * (k - 1u) + 1u],
                                     out[2u * k + 0u],
                                     out[2u * k + 1u]);
    }
    int mismatches = 0;
    for (uint32_t k = 1; k < N; k++)
        if (ph_ref[k] != ph_sel[k]) mismatches++;
    check(mismatches == 0, "phase: coherent lane switch adds no phase step");
}

/* Config clamping keeps hostile values safe. */
static void test_config_clamp(void)
{
    odji_div_cfg_t cfg;
    odji_div_state_t st;

    memset(&cfg, 0, sizeof(cfg));
    odji_div_init(&st, &cfg);
    check(st.cfg.block_size == 1u, "cfg: block_size 0 clamps to 1");
    check(st.cfg.clip_threshold == 1, "cfg: clip_threshold 0 clamps to 1");
    check(st.cfg.silence_floor == 1u, "cfg: silence_floor 0 clamps to 1");
    check(st.cfg.hysteresis_blocks == 1u, "cfg: hysteresis 0 clamps to 1");
    check(st.cfg.preferred_lane == 0, "cfg: preferred lane normalised");

    cfg.block_size = 100000u;
    cfg.improve_shift = 99u;
    cfg.preferred_lane = 7;
    odji_div_init(&st, &cfg);
    check(st.cfg.block_size == ODJI_DIV_MAX_BLOCK, "cfg: block_size capped");
    check(st.cfg.improve_shift == 8u, "cfg: improve_shift capped");
    check(st.cfg.preferred_lane == 0, "cfg: preferred lane forced to 0/1");
}

int main(void)
{
    test_clean_no_switch();
    test_one_lane_clips();
    test_both_clipped_no_switch();
    test_silent_lane();
    test_threshold_edge();
    test_hysteresis();
    test_odd_block_count();
    test_phase_continuity();
    test_config_clamp();

    if (failures) {
        printf("rx_diversity: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("rx_diversity: ALL PASS\n");
    return 0;
}
