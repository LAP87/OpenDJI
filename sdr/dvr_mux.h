/*
 * dvr_mux.h — freestanding byte writers for Annex-B NAL framing and minimal
 * ISO-BMFF (MP4) boxes (`ftyp`, `pasp`).
 *
 * Pure helpers (zero malloc, zero libc/stdio, -nostdlib safe).
 * Full host-side MP4 muxing lives in sdr/dvr_mux.py.
 */
#ifndef ODJI_DVR_MUX_H
#define ODJI_DVR_MUX_H

#include <stddef.h>
#include <stdint.h>

static inline void odji_mp4_write_u32_be(uint8_t *dst, uint32_t v)
{
    dst[0] = (uint8_t)((v >> 24) & 0xffu);
    dst[1] = (uint8_t)((v >> 16) & 0xffu);
    dst[2] = (uint8_t)((v >>  8) & 0xffu);
    dst[3] = (uint8_t)(v & 0xffu);
}

/* Write an 8-byte ISO-BMFF box header (size + 4CC).
 * Returns 8 on success, 0 on NULL or insufficient capacity. */
static inline size_t odji_mp4_write_box_hdr(uint8_t *dst, size_t cap,
                                            uint32_t size, const char fourcc[4])
{
    if (!dst || !fourcc || cap < 8u) return 0u;
    odji_mp4_write_u32_be(dst, size);
    dst[4] = (uint8_t)fourcc[0];
    dst[5] = (uint8_t)fourcc[1];
    dst[6] = (uint8_t)fourcc[2];
    dst[7] = (uint8_t)fourcc[3];
    return 8u;
}

/* Write a single H.264 NAL unit with a 4-byte Annex-B start code.
 * Returns total bytes written (4 + nal_len), or 0 on overflow/empty input. */
static inline size_t odji_annexb_write_nal(uint8_t *dst, size_t cap,
                                           const uint8_t *nal, size_t nal_len)
{
    if (!dst || !nal || nal_len == 0u) return 0u;
    if (nal_len > ((size_t)-1) - 4u) return 0u;
    size_t total = 4u + nal_len;
    if (cap < total) return 0u;
    dst[0] = 0u;
    dst[1] = 0u;
    dst[2] = 0u;
    dst[3] = 1u;
    for (size_t i = 0u; i < nal_len; i++) {
        dst[4u + i] = nal[i];
    }
    return total;
}

/* Write a 24-byte ISO-BMFF `ftyp` box: major=isom, minor=512, compat=isom,avc1. */
static inline size_t odji_mp4_write_ftyp(uint8_t *dst, size_t cap)
{
    if (!dst || cap < 24u) return 0u;
    if (odji_mp4_write_box_hdr(dst, cap, 24u, "ftyp") != 8u) return 0u;
    dst[8]  = 'i'; dst[9]  = 's'; dst[10] = 'o'; dst[11] = 'm';
    odji_mp4_write_u32_be(dst + 12u, 512u);
    dst[16] = 'i'; dst[17] = 's'; dst[18] = 'o'; dst[19] = 'm';
    dst[20] = 'a'; dst[21] = 'v'; dst[22] = 'c'; dst[23] = '1';
    return 24u;
}

/* Write a 16-byte ISO-BMFF `pasp` PixelAspectRatioBox.
 * Rejects zero h_spacing or v_spacing. */
static inline size_t odji_mp4_write_pasp(uint8_t *dst, size_t cap,
                                         uint32_t h_spacing, uint32_t v_spacing)
{
    if (!dst || cap < 16u || h_spacing == 0u || v_spacing == 0u) return 0u;
    if (odji_mp4_write_box_hdr(dst, cap, 16u, "pasp") != 8u) return 0u;
    odji_mp4_write_u32_be(dst + 8u, h_spacing);
    odji_mp4_write_u32_be(dst + 12u, v_spacing);
    return 16u;
}

#endif /* ODJI_DVR_MUX_H */
