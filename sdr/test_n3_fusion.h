/* Host-only IQ8x4 model. Costs include the selection pass and exact atan2
 * quantizer used by run_n3_pairs. One block is 250 us at 15.36 MS/s. */
enum { N3_BLOCK = 3840 };
typedef int8_t n3_sample[4][2];

static unsigned packed_mask(const n3_sample *x, unsigned n, int lanes)
{
    /* The largest absolute accumulated dot is 3840 * 32768. */
    int power[4] = {0}, clipped[4] = {0};
    unsigned peers[4] = {1,2,4,8}, votes[4] = {1,1,1,1};
    for (int k = 0; k < lanes; ++k)
        for (unsigned i = 0; i < n; ++i) {
            int u = x[i][k][0], v = x[i][k][1];
            power[k] += u*u + v*v;
            clipped[k] |= abs(u) >= 127 || abs(v) >= 127;
        }
    /* Conjugate pairs share squared coherence. Evaluate each pair once. */
    unsigned best = 0, count = 0;
    int strongest = 0;
    for (int k = 0; k < lanes; ++k) {
        if (!power[k] || clipped[k]) continue;
        for (int l = k+1; l < lanes; ++l) {
            if (clipped[l] || 2*power[l] < power[k] || power[l] > 2*power[k]) continue;
            int dot = 0, cross = 0;
            for (unsigned i = 0; i < n; ++i) {
                dot += x[i][k][0]*x[i][l][0] + x[i][k][1]*x[i][l][1];
                cross += x[i][k][0]*x[i][l][1] - x[i][k][1]*x[i][l][0];
            }
            double rho2 = ((double)dot*dot + (double)cross*cross)/((double)power[k]*power[l]);
            if (rho2 >= 0.64 && rho2 < 0.999999) {
                peers[k] |= 1u << l;
                peers[l] |= 1u << k;
                votes[k]++;
                votes[l]++;
            }
        }
        if (votes[k] > count || (votes[k] == count && power[k] > strongest)) {
            count = votes[k];
            strongest = power[k];
            best = peers[k];
        }
    }
    return best;
}

static void packed_phase(const n3_sample *x, uint32_t n, int lanes, int8_t *phase)
{
    phase[0] = 0;
    for (uint32_t start = 0; start < n; start += N3_BLOCK) {
        unsigned len = n-start < N3_BLOCK ? n-start : N3_BLOCK;
        unsigned mask = packed_mask(x+start, len, lanes);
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
                        const int8_t *expected, int lanes, const uint32_t *ref)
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
        packed_phase(packed, n, lanes, phase);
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
