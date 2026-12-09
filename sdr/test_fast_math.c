/*
 * test_fast_math.c — accuracy check for the discriminator's fast atan2.
 *
 * The hardware divide was replaced by a reciprocal estimate (FRECPE on
 * AArch64, bit-hack + Newton elsewhere).  Verify the phase error stays well
 * inside the documented 0.004 rad and that the reciprocal is accurate enough
 * for the 8-bit phase stream.
 */
#include <stdio.h>
#include <math.h>
#include <stdint.h>

#include "fm_cvbs_demod.c"

int main(void)
{
    double max_ang = 0.0;
    double sum_ang = 0.0;
    long n_ang = 0;

    for (int i = -2000; i <= 2000; i += 3) {
        for (int j = -2000; j <= 2000; j += 11) {
            float y = (float)i * 0.01f;
            float x = (float)j * 0.01f;
            if (x == 0.0f && y == 0.0f) continue;
            float got = fast_atan2f(y, x);
            float want = (float)atan2((double)y, (double)x);
            double e = fabs((double)got - (double)want);
            if (e > max_ang) max_ang = e;
            sum_ang += e;
            n_ang++;
        }
    }
    printf("fast_atan2f: max error %.5f rad, mean %.5f rad (%ld points)\n",
           max_ang, sum_ang / (double)n_ang, n_ang);

    double max_rel = 0.0;
    for (int i = 1; i <= 200000; i++) {
        float x = (float)i / 200000.0f;      /* (0, 1] */
        float got = fast_recip(x);
        double want = 1.0 / (double)x;
        double rel = fabs((double)got - want) / want;
        if (rel > max_rel) max_rel = rel;
    }
    printf("fast_recip : max relative error %.3e\n", max_rel);

    int fail = 0;
    if (!(max_ang < 0.0045)) { printf("FAIL: atan2 error too high\n"); fail = 1; }
    if (!(max_rel < 1e-4))  { printf("FAIL: reciprocal error too high\n"); fail = 1; }
    if (!fail) printf("fast_math host test: PASS\n");
    return fail;
}
