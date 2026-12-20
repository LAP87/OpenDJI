#ifndef ODJI_FUSION_IQ8_H
#define ODJI_FUSION_IQ8_H
#include "fusion_phase.h"
/* Offline IQ8x4 selection. One block is 250 us at 15.36 MS/s. */
enum { N3_BLOCK = 3840 };
typedef int8_t n3_sample[4][2];

#if defined(__aarch64__)
static inline int32x4_t correlate(int32x4_t acc, int8x16_t a, int8x16_t b)
{
    acc = vpadalq_s16(acc, vmull_s8(vget_low_s8(a), vget_low_s8(b)));
    return vpadalq_s16(acc, vmull_high_s8(a,b));
}

/* One pass over eight IQ8x4 records. Each deinterleaved vector holds
 * IQIQ... for one lane. Correlation is ignored for any clipped lane. */
static inline __attribute__((always_inline)) unsigned
mask_stats(const n3_sample *x, unsigned n, int lanes, int *power, int *clipped,
           int dot[4][4], int cross[4][4])
{
    int32x4_t energy[4] = {0}, re[4][4] = {0}, im[4][4] = {0};
    uint8x16_t peak[4] = {0};
    const int8x16_t sign = {1,-1,1,-1,1,-1,1,-1,1,-1,1,-1,1,-1,1,-1};
    unsigned i = 0;
    for (; i+8 <= n; i += 8) {
        int16x8x4_t pairs = vld4q_s16((const int16_t *)(const void *)(x+i));
        int8x16x4_t r;
        for (int k = 0; k < lanes; ++k) r.val[k] = vreinterpretq_s8_s16(pairs.val[k]);
        for (int l = 0; l < lanes; ++l) {
            int8x16_t b = r.val[l];
            energy[l] = correlate(energy[l], b, b);
            peak[l] = vmaxq_u8(peak[l], vreinterpretq_u8_s8(vabsq_s8(b)));
            int8x16_t rotated = vmulq_s8(vrev16q_s8(b), sign);
            for (int k = 0; k < l; ++k) {
                re[k][l] = correlate(re[k][l], r.val[k], b);
                im[k][l] = correlate(im[k][l], r.val[k], rotated);
            }
        }
    }
    for (int l = 0; l < lanes; ++l) {
        power[l] = vaddvq_s32(energy[l]);
        clipped[l] = vmaxvq_u8(peak[l]) >= 127;
        for (int k = 0; k < l; ++k) {
            dot[k][l] = vaddvq_s32(re[k][l]);
            cross[k][l] = vaddvq_s32(im[k][l]);
        }
    }
    return i;
}
#endif

static unsigned packed_mask(const n3_sample *x, unsigned n, int lanes, int fast)
{
    /* The largest absolute accumulated dot is 3840 * 32768. */
    int power[4] = {0}, clipped[4] = {0};
    unsigned start = 0;
    int dots[4][4] = {0}, crosses[4][4] = {0};
#if defined(__aarch64__)
    if (fast) {
        if (lanes == 4) start = mask_stats(x, n, 4, power, clipped, dots, crosses);
        else start = mask_stats(x, n, 2, power, clipped, dots, crosses);
    }
#else
    (void)fast;
#endif
    unsigned peers[4] = {1,2,4,8}, votes[4] = {1,1,1,1};
    for (int k = 0; k < lanes; ++k)
        for (unsigned i = start; i < n; ++i) {
            int u = x[i][k][0], v = x[i][k][1];
            power[k] += u*u + v*v;
            clipped[k] |= u <= -127 || u >= 127 || v <= -127 || v >= 127;
        }
    /* Conjugate pairs share squared coherence. Evaluate each pair once. */
    unsigned best = 0, count = 0;
    int strongest = 0;
    for (int k = 0; k < lanes; ++k) {
        if (!power[k] || clipped[k]) continue;
        for (int l = k+1; l < lanes; ++l) {
            if (clipped[l] || 2*power[l] < power[k] || power[l] > 2*power[k]) continue;
            int dot = dots[k][l], cross = crosses[k][l];
            for (unsigned i = start; i < n; ++i) {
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

#endif
