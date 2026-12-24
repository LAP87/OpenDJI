/*
 * fm_atan2_lut.c — build the divide-free, scale-invariant phase table.
 *
 * Entry (iy, ix) is round(atan2(iy, ix) / pi * 127), clamped to [-127, 127].
 * The lookup normalises its inputs to this grid (see fm_atan2_lut.h), so the
 * table is evaluated once at startup. The atan2 used here is a degree-11 odd
 * series after a pi/4 reduction: < 5e-7 rad error, no libm, no run-time
 * floating point in the discriminator.
 */
#include "fm_atan2_lut.h"

#define FM_PI   3.14159265358979323846f
#define FM_PI_4 0.78539816339744830962f

static float fm_absf(float v) { return v < 0.0f ? -v : v; }

/* atan(t) for t in [0, 1]; pi/4 reduction keeps |u| <= 0.4142. */
static float fm_atan_unit(float t)
{
    int reduced = 0;
    if (t > 0.41421356f) {
        t = (t - 1.0f) / (t + 1.0f);       /* now in [-0.4142, 0] */
        reduced = 1;
    }
    {
        float t2 = t * t;
        float p = t * (1.0f + t2 * (-1.0f / 3.0f + t2 * (1.0f / 5.0f +
                  t2 * (-1.0f / 7.0f + t2 * (1.0f / 9.0f +
                  t2 * (-1.0f / 11.0f))))));
        return reduced ? (FM_PI_4 + p) : p;
    }
}

static float fm_atan2f(float y, float x)
{
    float ax, ay, a;
    if (x == 0.0f && y == 0.0f) return 0.0f;
    ax = fm_absf(x);
    ay = fm_absf(y);
    if (ay <= ax) a = fm_atan_unit(ay / ax);
    else          a = FM_PI * 0.5f - fm_atan_unit(ax / ay);
    if (x < 0.0f) a = FM_PI - a;
    if (y < 0.0f) a = -a;
    return a;
}

static int8_t fm_phase_s8(float a)
{
    float v = a * (127.0f / FM_PI);
    int iv = (int)(v + (v >= 0.0f ? 0.5f : -0.5f));
    if (iv > 127) iv = 127;
    if (iv < -127) iv = -127;
    return (int8_t)iv;
}

void fm_atan2_lut_init(int8_t *lut)
{
    int iy, ix;
    if (lut == 0) return;
    for (iy = -FM_ATAN2_LUT_N; iy <= FM_ATAN2_LUT_N; iy++) {
        for (ix = -FM_ATAN2_LUT_N; ix <= FM_ATAN2_LUT_N; ix++) {
            lut[(unsigned)(iy + FM_ATAN2_LUT_N) * FM_ATAN2_LUT_DIM
                + (unsigned)(ix + FM_ATAN2_LUT_N)] =
                fm_phase_s8(fm_atan2f((float)iy, (float)ix));
        }
    }
}
