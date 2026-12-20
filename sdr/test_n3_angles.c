/* Compare both sides of every rounding boundary over all possible
 * magnitudes of a four-lane IQ8 differential product. */
#include <math.h>
#include <stdio.h>
#include "fusion_phase.h"

static int check(int x, int y)
{
    int want = (int)lrint(atan2(y, x)*127/M_PI);
    if (fusion_angle(x,y) == want) return 0;
    fprintf(stderr, "dot=%d cross=%d got=%d want=%d\n", x,y,fusion_angle(x,y),want);
    return 1;
}

int main(void)
{
    if (check(0,0) || check(0,1) || check(0,-1) || check(-1,0)) return 1;
    for (int k = 0; k < 63; ++k) {
        double angle = (k+.5)*M_PI/127;
        int steep = angle > M_PI/4;
        double slope = steep ? 1/tan(angle) : tan(angle);
        for (int hi = 1; hi <= 131072; ++hi) {
            int low = (int)(hi*slope);
            for (int lo = low; lo <= low+1; ++lo) {
                int x = steep ? lo : hi, y = steep ? hi : lo;
                if (check(x,y) || check(-x,y) || check(x,-y) || check(-x,-y)) return 1;
            }
        }
    }
    puts("IQ8x4 angular boundaries PASS");
    return 0;
}
