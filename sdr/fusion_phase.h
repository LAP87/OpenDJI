/* IQ8x4 differential FM. Each dot and cross is bounded by 4 * 2 * 128^2.
 * This quantizer is specific to these bounds and the 127/pi phase format. */
#ifndef ODJI_FUSION_PHASE_H
#define ODJI_FUSION_PHASE_H
#include <stdint.h>
#include "fusion_angles.inc"

static inline int8_t fusion_angle(int dot, int cross)
{
    if (!dot) return cross == 0 ? 0 : cross < 0 ? -64 : 64;
    unsigned a = dot < 0 ? -dot : dot, b = cross < 0 ? -cross : cross;
    unsigned steep = b > a, hi = steep ? b : a, lo = steep ? a : b;
    unsigned bin = (lo << 6) / hi;
    unsigned code = (steep ? base1 : base0)[bin];
    uint64_t threshold = (steep ? cut1 : cut0)[code];
    /* A sentinel above unity cannot be crossed. Avoid 2^64 at the bound. */
    if (threshold < (1ULL << 46) && ((uint64_t)lo << 46) >= threshold*hi) ++code;
    if (steep) code = 63-code;
    if (dot < 0) code = 127-code;
    return cross < 0 ? -(int)code : (int)code;
}

#if defined(__aarch64__)
#include <arm_neon.h>
/* Reduce four signed IQ8 lane products per timestamp, widening before
 * summing. The operands are I or Q, laid out as four groups of four. */
static inline int32x4_t sum4_products(int8x16_t a, int8x16_t b)
{
    int32x4_t lo = vpaddlq_s16(vmull_s8(vget_low_s8(a), vget_low_s8(b)));
    int32x4_t hi = vpaddlq_s16(vmull_high_s8(a,b));
    return vpaddq_s32(lo,hi);
}
#endif

/* prev is the preceding record, followed by n records in capture order.
 * Apply the current block's mask to both operands, including at a seam. */
static inline void fusion_block(const int8_t *prev, unsigned n, unsigned mask, int8_t *out)
{
    unsigned i = 0;
#if defined(__aarch64__)
    uint32_t bits = 0;
    for (unsigned k = 0; k < 4; ++k)
        if (mask & (1u<<k)) bits |= 255u << (k*8);
    int8x16_t use = vreinterpretq_s8_u32(vdupq_n_u32(bits));
    for (; i+4 <= n; i += 4) {
        int8x16x2_t a = vld2q_s8(prev+8*i), b = vld2q_s8(prev+8*i+8);
        int8x16_t u = vandq_s8(a.val[0], use), v = vandq_s8(a.val[1], use);
        int32x4_t dot = sum4_products(u,b.val[0]) + sum4_products(v,b.val[1]);
        int32x4_t cross = sum4_products(u,b.val[1]) - sum4_products(v,b.val[0]);
        for (unsigned j = 0; j < 4; ++j) out[i+j] = fusion_angle(dot[j],cross[j]);
    }
#endif
    for (; i < n; ++i) {
        int dot = 0, cross = 0;
        for (unsigned k = 0; k < 4; ++k) {
            if (!(mask & (1u<<k))) continue;
            const int8_t *a = prev + i*8 + 2*k;
            dot += a[0]*a[8] + a[1]*a[9];
            cross += a[0]*a[9] - a[1]*a[8];
        }
        out[i] = fusion_angle(dot,cross);
    }
}
#endif
