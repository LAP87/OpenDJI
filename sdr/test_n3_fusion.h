#include "fusion_iq8.h"

static void packed_phase(const n3_sample *x, uint32_t n, int lanes, int8_t *phase, int fast)
{
    phase[0] = 0;
    for (uint32_t start = 0; start < n; start += N3_BLOCK) {
        unsigned len = n-start < N3_BLOCK ? n-start : N3_BLOCK;
        unsigned mask = packed_mask(x+start, len, lanes, fast);
        if (fast) {
            unsigned i = start ? start : 1;
            fusion_block((const int8_t *)(x+i-1), start+len-i, mask, phase+i);
            continue;
        }
        for (unsigned i = start ? start : 1; i < start+len; ++i) {
            int dot = 0, cross = 0;
            for (int k = 0; k < lanes; ++k) {
                if (!(mask & (1u << k))) continue;
                dot += x[i-1][k][0]*x[i][k][0] + x[i-1][k][1]*x[i][k][1];
                cross += x[i-1][k][0]*x[i][k][1] - x[i-1][k][1]*x[i][k][0];
            }
            phase[i] = mask ? (int8_t)lrint(atan2(cross, dot)*254/TWO_PI) : 0;
        }
    }
}

/* Benchmark both front ends on identical interleaved data. Keep allocation,
 * synthesis, validation and reporting outside the CPU time measurements. */
static int bench_fusion(const char *scenario, const int16_t (*x)[4][2], uint32_t n,
                        const int8_t *expected, int lanes, const uint32_t *ref, int fast)
{
    static fm_cvbs_demod_t d;
    n3_sample *packed = malloc(n*sizeof(*packed));
    int8_t *phase = malloc(n);
    if (!packed || !phase) { free(packed); free(phase); return 1; }
    for (uint32_t i = 0; i < n; ++i)
        for (int k = 0; k < 4; ++k)
            for (int j = 0; j < 2; ++j) packed[i][k][j] = x[i][k][j];
    int failed = 0;
    for (int trial = 0; trial <= 5; ++trial) {
        fm_cvbs_init(&d, 15360000, 1);
        fm_cvbs_set_std(&d, CVBS_STD_NTSC);
        clock_t start = clock();
        packed_phase(packed, n, lanes, phase, fast);
        clock_t split = clock();
        fm_cvbs_push_phase_i8(&d, phase, n, 1);
        clock_t end = clock();
        if (memcmp(phase, expected, n) || !d.color_locked || d.frames_completed != 3) {
            failed = 1;
            break;
        }
        if (!trial) continue;
        double us = 1e6*256256.0/(CLOCKS_PER_SEC*(double)n);
        printf("%s,%d,%d,%.3f,%.3f,%.5f,%.6f\n", scenario, lanes, trial,
               (split-start)*us, (end-split)*us, compute_luma_psnr(ref, d.fb),
               compute_chroma_mae(ref, d.fb));
    }
    free(packed);
    free(phase);
    return failed;
}
