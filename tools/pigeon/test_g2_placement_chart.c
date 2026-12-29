/* Host fixture. Read unfiltered 1920x1080 grayscale scanlines from stdin. */
#include <assert.h>
#include <stdio.h>
#include "../../sdr/g2_canvas_disp.h"

static int image[G2D_H][G2D_BINS];
static g2_disp_t state;

static void downsample(void)
{
    for (int y = 0; y < G2D_H; ++y) {
        int sums[G2D_BINS] = {0};
        for (int i = 0; i < 3; ++i) {
            unsigned char row[1920];
            assert(fread(row, 1, sizeof(row), stdin) == sizeof(row));
            for (int x = 0; x < 1920; ++x)
                sums[x / (3 * G2D_BIN_PX)] += row[x];
        }
        for (int b = 0; b < G2D_BINS; ++b)
            image[y][b] = sums[b] / (9 * G2D_BIN_PX);
    }
    assert(getchar() == EOF);
}

static g2_disp_res_t feed(int bob, int shift)
{
    static unsigned rng = 34681;
    for (int y = 0; y < G2D_H; ++y) {
        unsigned sums[G2D_BINS];
        /* Displace only the middle nine 24-row blocks. */
        int sy = y + bob + ((y >= 72 && y < 288) ? shift : 0);
        if (sy >= G2D_H) sy = G2D_H - 1;
        int lo = sy ? sy - 1 : sy;
        int hi = sy + 1 < G2D_H ? sy + 1 : sy;
        for (int b = 0; b < G2D_BINS; ++b) {
            int blurred = (image[lo][b] + 2 * image[sy][b] + image[hi][b]) / 4;
            rng = 1664525u * rng + 1013904223u;
            int noise = (int)(rng >> 28) - 8;
            sums[b] = (unsigned)(blurred + noise) * G2D_BIN_PX;
        }
        g2_disp_row(&state, y, sums);
    }
    g2_disp_res_t r;
    g2_disp_frame(&state, &r);
    return r;
}

int main(void)
{
    downsample();
    g2_disp_reset(&state);
    for (int i = 0; i < G2D_PRIME + 300; ++i) {
        g2_disp_res_t r = feed(i & 1, 0);
        if (i < G2D_PRIME) continue;
        assert(r.primed && r.valid_blocks == G2D_NBLK);
        assert(!r.disp_blocks && !r.corrupt_blocks);
    }
    const int shifts[] = {35, -35, 46, -46};
    for (int i = 0; i < 4; ++i) {
        g2_disp_res_t r = feed(i & 1, shifts[i]);
        assert(r.disp_blocks == 9 && r.first_row == 72 && !r.corrupt_blocks);
        assert(r.shift >= shifts[i] - 1 && r.shift <= shifts[i] + 1);
    }
    return 0;
}
