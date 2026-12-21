/*
 * dvr_au.h — Pure freestanding field-sanitization and SAR helpers for analog DVR.
 *
 * Original code (MIT). Designed per findings/sdr/analog-dvr-design.md §4/§6.
 * Uses only <stdint.h> so it builds in freestanding C (-ffreestanding -nostdlib).
 */
#ifndef ODJI_DVR_AU_H
#define ODJI_DVR_AU_H

#include <stdint.h>

typedef enum {
    ODJI_DVR_STD_UNKNOWN = 0,
    ODJI_DVR_STD_NTSC    = 1,
    ODJI_DVR_STD_PAL     = 2
} odji_dvr_std_t;

typedef struct {
    uint16_t num;
    uint16_t den;
} odji_dvr_sar_t;

typedef struct {
    uint64_t recorded;
    uint64_t skipped;
    uint32_t last_frame_id;
    int      has_last;
} odji_dvr_san_t;

static inline uint32_t odji_dvr_expected_rows(odji_dvr_std_t std)
{
    if (std == ODJI_DVR_STD_NTSC) return 240u;
    if (std == ODJI_DVR_STD_PAL)  return 288u;
    return 0u;
}

static inline void odji_dvr_san_init(odji_dvr_san_t *s)
{
    if (!s) return;
    s->recorded = 0u;
    s->skipped = 0u;
    s->last_frame_id = 0u;
    s->has_last = 0;
}

/*
 * Decide whether a completed field should be recorded.
 * Accepts iff std is NTSC/PAL, rows_last_field >= expected active rows,
 * and (when a prior field was accepted) frame_id != last_frame_id.
 */
static inline int odji_dvr_san_accept(odji_dvr_san_t *s, odji_dvr_std_t std,
                                      uint32_t rows_last_field,
                                      uint32_t frame_id)
{
    if (!s) return 0;
    uint32_t expected = odji_dvr_expected_rows(std);
    if (expected == 0u || rows_last_field < expected) {
        s->skipped++;
        return 0;
    }
    if (s->has_last && frame_id == s->last_frame_id) {
        s->skipped++;
        return 0;
    }
    s->has_last = 1;
    s->last_frame_id = frame_id;
    s->recorded++;
    return 1;
}

/*
 * Reduced sample aspect ratio (SAR = displayDAR / gridDAR) for the
 * 640 x expected_rows active field grid:
 *   NTSC 640x240 (gridDAR 8:3):  4:3 -> 1:2, 16:9 -> 2:3
 *   PAL  640x288 (gridDAR 20:9): 4:3 -> 3:5, 16:9 -> 4:5
 *   Unknown -> 1:1
 */
static inline odji_dvr_sar_t odji_dvr_sar(odji_dvr_std_t std, int dar_16_9)
{
    odji_dvr_sar_t sar = { 1u, 1u };
    if (std == ODJI_DVR_STD_NTSC) {
        sar.num = dar_16_9 ? 2u : 1u;
        sar.den = dar_16_9 ? 3u : 2u;
    } else if (std == ODJI_DVR_STD_PAL) {
        sar.num = dar_16_9 ? 4u : 3u;
        sar.den = 5u;
    }
    return sar;
}

#endif /* ODJI_DVR_AU_H */
