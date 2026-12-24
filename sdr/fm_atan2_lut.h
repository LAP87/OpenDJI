/*
 * fm_atan2_lut.h — divide-free, scale-invariant int8 FM discriminator LUT.
 *
 * Drop-in replacement for the Cortex-A7 `fast_atan2_s8(y, x)` in
 * `sdr/pigeon_iq_tx.c`: same input domain (two int8 I/Q products), same output
 * scale (int8, +-127 == +-pi). The per-sample `udiv` (__aeabi_uidiv, ~20-40
 * cycles) is replaced by a clz + two shifts + one table load.
 *
 * Why the inputs are normalised: atan2 is scale-invariant, but a fixed-grid
 * LUT is not. A plain `(y >> k, x >> k)` table loses badly at low amplitude
 * (dot < 1<<k collapses to the origin). Instead the larger of |y|,|x| is
 * shifted down to a 6-bit mantissa, and both coordinates are shifted by the
 * same amount:
 *
 *     m = max(|y|, |x|);  e = floor(log2(m));  s = max(e - 5, 0);
 *     iy = y >> s;  ix = x >> s;            both in [-63, 63]
 *     phase = lut[(iy + 63) * 127 + (ix + 63)]
 *
 * That keeps the phase resolution relative (~1/32 rad worst case) at every
 * amplitude, and the 127x127 table (16,129 B) stays in L1.
 *
 * Domain: y = cross, x = dot, each a sum of two products of int8 samples, so
 * |y|, |x| <= 2*127*127 = 32258. Inputs outside that range are clamped.
 *
 * Usage:
 *   static int8_t lut[FM_ATAN2_LUT_BYTES];
 *   fm_atan2_lut_init(lut);
 *   phase = fm_atan2_lut_s8(cross, dot, lut);
 */
#ifndef FM_ATAN2_LUT_H
#define FM_ATAN2_LUT_H

#include <stdint.h>

/* Normalised mantissa bits (5 -> 63x63, 6 -> 127x127, 7 -> 255x255). */
#ifndef FM_ATAN2_LUT_BITS
#define FM_ATAN2_LUT_BITS 6
#endif

#define FM_ATAN2_LUT_MAX_IN 32258

#define FM_ATAN2_LUT_N    ((1 << FM_ATAN2_LUT_BITS) - 1)   /* 63 */
#define FM_ATAN2_LUT_DIM  (2 * FM_ATAN2_LUT_N + 1)         /* 127 */
#define FM_ATAN2_LUT_BYTES (FM_ATAN2_LUT_DIM * FM_ATAN2_LUT_DIM)

/* Fill the table (FM_ATAN2_LUT_BYTES bytes). No libm, no run-time FP. */
void fm_atan2_lut_init(int8_t *lut);

/*
 * Phase of (y, x) in int8 units, +-127 == +-pi.
 * Same convention as fast_atan2_s8() in sdr/pigeon_iq_tx.c.
 */
static inline int fm_atan2_lut_s8(int32_t y, int32_t x, const int8_t *lut)
{
    uint32_t ay = y < 0 ? (uint32_t)(-y) : (uint32_t)y;
    uint32_t ax = x < 0 ? (uint32_t)(-x) : (uint32_t)x;
    uint32_t m  = ay > ax ? ay : ax;
    unsigned e, s;
    int iy, ix;

    if (m == 0u) return 0;
    if (m > (uint32_t)FM_ATAN2_LUT_MAX_IN) {
        /* Clamp the pair into the documented domain (keeps the ratio). */
        unsigned sh = 0;
        while ((m >> sh) > (uint32_t)FM_ATAN2_LUT_MAX_IN) sh++;
        y >>= sh;
        x >>= sh;
        ay = y < 0 ? (uint32_t)(-y) : (uint32_t)y;
        ax = x < 0 ? (uint32_t)(-x) : (uint32_t)x;
        m  = ay > ax ? ay : ax;
    }
    e = 31u - (unsigned)__builtin_clz(m);        /* floor(log2(m)) */
    s = e > (unsigned)(FM_ATAN2_LUT_BITS - 1)
            ? e - (unsigned)(FM_ATAN2_LUT_BITS - 1) : 0u;
    iy = (int)(y >> s);
    ix = (int)(x >> s);
    if (iy < -FM_ATAN2_LUT_N) iy = -FM_ATAN2_LUT_N;
    else if (iy > FM_ATAN2_LUT_N) iy = FM_ATAN2_LUT_N;
    if (ix < -FM_ATAN2_LUT_N) ix = -FM_ATAN2_LUT_N;
    else if (ix > FM_ATAN2_LUT_N) ix = FM_ATAN2_LUT_N;
    return lut[(unsigned)(iy + FM_ATAN2_LUT_N) * FM_ATAN2_LUT_DIM
               + (unsigned)(ix + FM_ATAN2_LUT_N)];
}

#endif /* FM_ATAN2_LUT_H */
