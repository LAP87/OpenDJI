/*
 * test_fm_atan2_lut.c — host accuracy check for the divide-free phase LUT.
 *
 * The discriminator's inputs are products of *consecutive* int8 I/Q samples,
 * i.e. a rotating phasor: dot = A^2 cos(dphi), cross = A^2 sin(dphi). Random
 * independent int8 quadruples are not representative (they make dot ~ 0 half
 * the time), so the main test uses phasors at several amplitudes and reports
 * the error per amplitude. A random-quadruple stress case is printed too.
 *
 * Build:
 *   cc -O2 -Isdr sdr/fm_atan2_lut.c sdr/test_fm_atan2_lut.c -lm -o /tmp/test_fm_atan2_lut
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "fm_atan2_lut.h"

/* Copy of sdr/pigeon_iq_tx.c fast_atan2_s8, for the A/B comparison. */
static int8_t ref_fast_atan2_s8(int32_t y, int32_t x)
{
    uint32_t ax = (uint32_t)(x < 0 ? -x : x);
    uint32_t ay = (uint32_t)(y < 0 ? -y : y);
    uint32_t r, ang;
    if ((ax | ay) == 0U) return 0;
    if (ay <= ax) {
        r = (ay << 8) / ax;
        ang = (r * (10350U - ((r * 2150U) >> 8))) >> 16;
    } else {
        r = (ax << 8) / ay;
        ang = 64U - ((r * (10350U - ((r * 2150U) >> 8))) >> 16);
    }
    if (x < 0) ang = 127U - ang;
    if (ang > 127U) ang = 127U;
    return (int8_t)(y < 0 ? -(int32_t)ang : (int32_t)ang);
}

static uint32_t rng_state = 0x12345678u;
static uint32_t rnd(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
static double rnd01(void) { return (double)(rnd() >> 8) / 16777216.0; }
static int8_t rnd_i8(void) { return (int8_t)(rnd() & 0xFFu); }
static int32_t clamp_i8(double v)
{
    long r = lround(v);
    if (r > 127) r = 127;
    if (r < -127) r = -127;
    return (int32_t)r;
}

int main(void)
{
    static int8_t lut[FM_ATAN2_LUT_BYTES];
    const long n = 1000000L;

    printf("bits=%d dim=%d bytes=%d\n", FM_ATAN2_LUT_BITS,
           FM_ATAN2_LUT_DIM, FM_ATAN2_LUT_BYTES);

    fm_atan2_lut_init(lut);

    /* Realistic phasors: consecutive samples of an A*exp(j*phi) signal. */
    printf("\nphasor domain, %ld pairs per amplitude:\n", n);
    printf("  A    LUT max/mean (LSB)   fast_s8 max/mean (LSB)\n");
    for (int A = 8; A <= 120; A += 16) {
        int max_lut = 0, max_ref = 0;
        double sum_lut = 0.0, sum_ref = 0.0;
        for (long i = 0; i < n; i++) {
            double phi = rnd01() * 2.0 * M_PI;
            double dphi = (rnd01() - 0.5) * 1.0;      /* +-0.5 rad */
            int32_t i0 = clamp_i8(A * cos(phi));
            int32_t q0 = clamp_i8(A * sin(phi));
            int32_t i1 = clamp_i8(A * cos(phi + dphi));
            int32_t q1 = clamp_i8(A * sin(phi + dphi));
            int32_t cross = i0 * q1 - q0 * i1;
            int32_t dot   = i0 * i1 + q0 * q1;
            int want = (int)lround(atan2((double)cross, (double)dot) * (127.0 / M_PI));
            int got = fm_atan2_lut_s8(cross, dot, lut);
            int ref = ref_fast_atan2_s8(cross, dot);
            int d_lut = abs(got - want);
            int d_ref = abs(ref - want);
            if (d_lut > max_lut) max_lut = d_lut;
            if (d_ref > max_ref) max_ref = d_ref;
            sum_lut += d_lut;
            sum_ref += d_ref;
        }
        printf("  %3d    %2d / %.2f            %2d / %.2f\n",
               A, max_lut, sum_lut / (double)n, max_ref, sum_ref / (double)n);
    }

    /* Stress: independent int8 quadruples (dot can be near zero). */
    {
        int max_lut = 0, over2 = 0;
        double sum = 0.0;
        for (long i = 0; i < n; i++) {
            int32_t i0 = rnd_i8(), q0 = rnd_i8(), i1 = rnd_i8(), q1 = rnd_i8();
            int32_t cross = i0 * q1 - q0 * i1;
            int32_t dot   = i0 * i1 + q0 * q1;
            int want = (int)lround(atan2((double)cross, (double)dot) * (127.0 / M_PI));
            int got = fm_atan2_lut_s8(cross, dot, lut);
            int d = abs(got - want);
            if (d > max_lut) max_lut = d;
            if (d > 2) over2++;
            sum += d;
        }
        printf("\nstress (random int8 quadruples): max %d LSB, mean %.2f, >2 LSB %ld/%ld\n",
               max_lut, sum / (double)n, (long)over2, n);
    }

    /* Out-of-domain clamping: must not index outside the table. */
    {
        int32_t big = 1000000;
        int a = fm_atan2_lut_s8(big, big, lut);
        int b = fm_atan2_lut_s8(-big, big, lut);
        int c = fm_atan2_lut_s8(big, -big, lut);
        int d = fm_atan2_lut_s8(0, 0, lut);
        printf("\nclamp: (1e6,1e6)=%d  (-1e6,1e6)=%d  (1e6,-1e6)=%d  (0,0)=%d\n",
               a, b, c, d);
        /* Out-of-domain inputs are defensive only; allow +-1 LSB from the
         * pre-shift rounding. In-domain values never take this path. */
        if (abs(a - 32) > 1 || abs(b + 32) > 1 || abs(c - 95) > 1 || d != 0) {
            printf("FAIL: clamp/quadrant values unexpected\n");
            return 1;
        }
    }

    printf("\nOK\n");
    return 0;
}
