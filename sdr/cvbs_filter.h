/* Spatial 1:2:1 on ARGB rows. Preserve the center alpha, including empty rows. Source and destination never alias. */
#ifndef ODJI_CVBS_FILTER_H
#define ODJI_CVBS_FILTER_H
#include <stdint.h>
#if defined(__aarch64__) && defined(ODJI_CVBS_NEON)
#include <arm_neon.h>
#endif

static inline unsigned protected_gate(float snr)
{
    return snr >= 20 ? 0 : snr >= 15 ? 24 : 48;
}

static inline void protected_row(const uint32_t *src, uint32_t *dst, unsigned gate)
{
    dst[0] = src[0];
    dst[639] = src[639];
    int x = 1;
#if defined(__aarch64__) && defined(ODJI_CVBS_NEON)
    for (; x+4 < 640; x += 4) {
        uint8x16_t a = vreinterpretq_u8_u32(vld1q_u32(src+x-1));
        uint8x16_t b = vreinterpretq_u8_u32(vld1q_u32(src+x+1));
        uint8x16_t c = vreinterpretq_u8_u32(vld1q_u32(src+x));
        uint8x16_t delta = vmaxq_u8(vabdq_u8(a,c), vabdq_u8(b,c));
        uint32x4_t keep = vtstq_u32(vreinterpretq_u32_u8(vcgtq_u8(delta, vdupq_n_u8(gate))),
                                    vdupq_n_u32(0xffffff));
        /* Widen before rounding. Two rounded averages would bias the result. */
        uint16x8_t lo = vaddq_u16(vaddl_u8(vget_low_u8(a), vget_low_u8(b)),
                                   vshll_n_u8(vget_low_u8(c), 1));
        uint16x8_t hi = vaddq_u16(vaddl_high_u8(a,b), vshll_high_n_u8(c, 1));
        uint8x16_t avg = vcombine_u8(vrshrn_n_u16(lo,2), vrshrn_n_u16(hi,2));
        vst1q_u32(dst+x, vbslq_u32(keep | vdupq_n_u32(0xff000000u), vreinterpretq_u32_u8(c), vreinterpretq_u32_u8(avg)));
    }
#endif
    for (; x < 639; ++x) {
        uint32_t out = src[x] & 0xff000000u;
        for (int shift = 0; shift < 24; shift += 8) {
            int a = (src[x-1] >> shift)&255, b = (src[x+1] >> shift)&255;
            int c = (src[x] >> shift)&255;
            if (a-c > (int)gate || c-a > (int)gate || b-c > (int)gate || c-b > (int)gate) {
                out = src[x];
                break;
            }
            out |= (uint32_t)((a+2*c+b+2)/4) << shift;
        }
        dst[x] = out;
    }
}
#endif
