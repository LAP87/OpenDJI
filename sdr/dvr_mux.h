/*
 * dvr_mux.h — Pure freestanding Annex-B and ISO BMFF box writers for analog DVR.
 *
 * Original code (MIT). Designed per findings/sdr/analog-dvr-design.md §3/§6.
 * Uses only <stddef.h> and <stdint.h> so it builds in freestanding C.
 */
#ifndef ODJI_DVR_MUX_H
#define ODJI_DVR_MUX_H

#include <stddef.h>
#include <stdint.h>

static inline void odji_dvr_put_be32(uint8_t *dst, uint32_t v)
{
    dst[0] = (uint8_t)((v >> 24) & 0xffu);
    dst[1] = (uint8_t)((v >> 16) & 0xffu);
    dst[2] = (uint8_t)((v >> 8)  & 0xffu);
    dst[3] = (uint8_t)(v & 0xffu);
}

/*
 * Write a 4-byte Annex-B start code (00 00 00 01) followed by nal[0..nal_len).
 * Returns total bytes written (4 + nal_len), or 0 on invalid args or overflow.
 */
static inline size_t odji_dvr_write_annexb_nal(uint8_t *dst, size_t cap,
                                               const uint8_t *nal,
                                               size_t nal_len)
{
    if (!dst || !nal || nal_len == 0u) return 0u;
    if (cap < 4u || nal_len > cap - 4u) return 0u;
    dst[0] = 0x00u;
    dst[1] = 0x00u;
    dst[2] = 0x00u;
    dst[3] = 0x01u;
    for (size_t i = 0u; i < nal_len; i++) {
        dst[4u + i] = nal[i];
    }
    return 4u + nal_len;
}

/*
 * Write an 8-byte ISO BMFF box header (big-endian total_size + 4-byte fourcc).
 * Returns 8 on success, or 0 if arguments are invalid or cap < 8.
 */
static inline size_t odji_dvr_write_box_hdr(uint8_t *dst, size_t cap,
                                            uint32_t total_size,
                                            const char fourcc[4])
{
    if (!dst || !fourcc || cap < 8u || total_size < 8u) return 0u;
    odji_dvr_put_be32(dst, total_size);
    dst[4] = (uint8_t)fourcc[0];
    dst[5] = (uint8_t)fourcc[1];
    dst[6] = (uint8_t)fourcc[2];
    dst[7] = (uint8_t)fourcc[3];
    return 8u;
}

/*
 * Write a minimal 20-byte ISO BMFF ftyp box:
 *   size(20) + "ftyp" + major(4) + minor_ver(be32) + compat(4).
 * Returns 20 on success, or 0 on invalid args or cap < 20.
 */
static inline size_t odji_dvr_write_ftyp(uint8_t *dst, size_t cap,
                                         const char major[4],
                                         uint32_t minor_ver,
                                         const char compat[4])
{
    if (!dst || !major || !compat || cap < 20u) return 0u;
    if (odji_dvr_write_box_hdr(dst, cap, 20u, "ftyp") != 8u) return 0u;
    for (size_t i = 0u; i < 4u; i++) dst[8u + i] = (uint8_t)major[i];
    odji_dvr_put_be32(dst + 12u, minor_ver);
    for (size_t i = 0u; i < 4u; i++) dst[16u + i] = (uint8_t)compat[i];
    return 20u;
}

#endif /* ODJI_DVR_MUX_H */
