/*
 * iq_wrap.h — circular DMA snapshot helpers for the analog capture path.
 *
 * The RX dump engine writes into a fixed SHARERAM ring; a snapshot can start
 * anywhere inside it.  The old code rotated the whole 1.9 MB buffer (three full
 * copies) to linearise it.  These helpers let the caller treat the snapshot as
 * two contiguous segments in time order instead, so no copy is needed.
 *
 * This is the one-shot CMD_IQ_CAPTURE ring, which still lives at stock's dump
 * destination 0x731d8000 because the analog decoder wants a 16 ms window.  The
 * streaming commands use the quiet 512 KiB at 0x73340000 instead; see the ring
 * placement block in s2_ap_hook.c and findings/sdr/m7-dcache.md §2.
 */
#ifndef ODJI_IQ_WRAP_H
#define ODJI_IQ_WRAP_H

#include <stdint.h>

#define IQ_RING_BASE 0x731d8000u

/* Byte offset of the oldest sample in a snapshot, or 0 when it is already
 * linear.  Mirrors the old unroll_iq_buf() condition. */
static inline uint32_t iq_wrap_offset(uint32_t st_reg, uint32_t nbytes)
{
    if ((st_reg & 1u) == 0u || nbytes < 16u) return 0u;
    if (st_reg <= IQ_RING_BASE) return 0u;
    uint32_t off = (st_reg - IQ_RING_BASE) & ~7u;
    if (off == 0u || off >= nbytes) return 0u;
    return off;
}

/* Split a snapshot into two contiguous, time-ordered segments.  Segment 0 is
 * `raw + wrap_off` and holds `*pairs1`-returned pairs; segment 1 is `raw`.
 * When the snapshot is linear, the first segment is the whole thing and the
 * second is empty. */
static inline uint32_t iq_seg_pairs(uint32_t nbytes, uint32_t wrap_off, uint32_t *pairs1)
{
    uint32_t total = nbytes / 8u;
    if (wrap_off == 0u) { *pairs1 = 0u; return total; }
    uint32_t n0 = (nbytes - wrap_off) / 8u;
    *pairs1 = total - n0;
    return n0;
}

/* int16 word `word` (0..3) of logical complex sample `k`, reading through the
 * wrap.  Only for the small FFT/scope loops; the bulk loops iterate the two
 * contiguous segments directly. */
static inline int16_t iq_s16_at(const uint8_t *raw, uint32_t nbytes,
                                uint32_t wrap_off, uint32_t k, uint32_t word)
{
    uint32_t b = wrap_off + k * 8u + word * 2u;
    if (b >= nbytes) b -= nbytes;
    uint16_t v = (uint16_t)raw[b] | ((uint16_t)raw[b + 1u] << 8);
    return (int16_t)v;
}

#endif /* ODJI_IQ_WRAP_H */
