/* Freestanding AArch64 differential test. Run with sh sdr/test_g2_blit.sh. */
#include "fm_cvbs_demod.h"

/* Original NEON implementation linked under a separate symbol. */
extern __typeof__(fm_cvbs_blit_fb_640x360_rows) reference_rows;

enum { STRIDE = CVBS_OUT_W + 7, SIZE = STRIDE * 360 + 2 };
static uint32_t src[CVBS_OUT_H_MAX * CVBS_OUT_W], ref[SIZE], out[SIZE];

static int compare(int height, int pq, int shift, int stride, int first, int end)
{
    for (int i = 0; i < SIZE; ++i)
        out[i] = ref[i] = 0x12345678u;
    reference_rows(src, height, pq, shift, ref + 1, stride, first, end);
    fm_cvbs_blit_fb_640x360_rows(src, height, pq, shift, out + 1, stride, first, end);
    /* Check every channel, row padding, excluded rows and guard words. */
    for (int i = 0; i < SIZE; ++i)
        if (out[i] != ref[i]) return 0;
    return 1;
}

static int run(void)
{
    uint32_t state = 0x53096ab1u;
    for (int y = 0; y < CVBS_OUT_H_MAX; ++y) {
        for (int x = 0; x < CVBS_OUT_W; ++x) {
            /* The first 16 columns contain every binary four-tap pattern,
             * including overshoot and undershoot. Vary alpha as well. */
            state = 1664525u * state + 1013904223u;
            src[y * CVBS_OUT_W + x] = x < 16 ? 0u - ((x >> (y & 3)) & 1u) : state;
        }
    }
    for (int h = 240; h <= 288; h += 48) {
        for (int pq = CVBS_PQ_SHARP; pq <= CVBS_PQ_RESCUE; ++pq) {
            for (int shift = -1; shift <= 1; ++shift) {
                if (!compare(h, pq, shift, CVBS_OUT_W, 0, 360)) return 1;
                for (int y = 0; y < 360; y += 45)
                    if (!compare(h, pq, shift, STRIDE, y, y + 45)) return 2;
            }
        }
    }
    /* Exercise other cubic phases, including w3 > 0, and clamped bounds. */
    for (int h = 0; h <= CVBS_OUT_H_MAX + 1; ++h)
        if (!compare(h, CVBS_PQ_SHARP, 0, STRIDE, -1, 361)) return 3;
    return 0;
}

void _start(void)
{
    register long status __asm__("x0") = run();
    register long exit_nr __asm__("x8") = 93;
    __asm__ volatile("svc 0" : : "r"(status), "r"(exit_nr) : "memory");
    __builtin_unreachable();
}
