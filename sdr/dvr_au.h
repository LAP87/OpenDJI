/*
 * dvr_au.h — freestanding Analog DVR field sanitizer, SAR table, and
 * Annex-B H.264 access-unit validator.
 *
 * Pure helpers (zero malloc, zero libc/stdio, -nostdlib safe).
 * Implements findings/sdr/analog-dvr-design.md sections 3, 4, and 6.
 */
#ifndef ODJI_DVR_AU_H
#define ODJI_DVR_AU_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t num;
    uint32_t den;
} odji_dvr_sar_t;

typedef struct {
    uint64_t recorded;
    uint64_t skipped;
    uint64_t parity_jumps;
    uint64_t seq_gaps;
    uint32_t last_seq;
    uint8_t  last_parity;
    uint8_t  have_prev;
} odji_dvr_au_tracker_t;

typedef struct {
    uint32_t nal_count;
    uint8_t  has_sps;
    uint8_t  has_pps;
    uint8_t  has_idr;
    uint8_t  has_vcl;
    uint8_t  has_bad_fzb;
    uint8_t  valid;
} odji_annexb_au_info_t;

/* Expected active line count per standard: 1 = NTSC (240), 2 = PAL (288). */
static inline uint16_t odji_dvr_expected_rows(int std)
{
    if (std == 1) return 240u;
    if (std == 2) return 288u;
    return 0u;
}

/* Field sanitization rule:
 * Record iff the standard is known, height_last matches the expected active
 * rows, zero rows were interpolated or held from a previous field, at least
 * one row carried picture (not all-blank), and picture + VBI-blank rows cover
 * the entire active field exactly. */
static inline int odji_dvr_should_record_field(int std,
                                               uint16_t height_last,
                                               uint16_t rows_last_field,
                                               uint16_t rows_blank,
                                               uint16_t rows_interp,
                                               uint16_t rows_held)
{
    uint16_t expected = odji_dvr_expected_rows(std);
    if (expected == 0u) return 0;
    if (height_last != expected) return 0;
    if (rows_interp != 0u || rows_held != 0u) return 0;
    if (rows_last_field == 0u) return 0;
    if ((uint32_t)rows_last_field + (uint32_t)rows_blank != (uint32_t)expected) return 0;
    return 1;
}

static inline void odji_dvr_au_tracker_init(odji_dvr_au_tracker_t *t)
{
    if (!t) return;
    t->recorded = 0u;
    t->skipped = 0u;
    t->parity_jumps = 0u;
    t->seq_gaps = 0u;
    t->last_seq = 0u;
    t->last_parity = 0u;
    t->have_prev = 0u;
}

/* Evaluate one completed field and update tracker counters.
 * Returns 1 to record the field, 0 to skip it. */
static inline int odji_dvr_au_tracker_step(odji_dvr_au_tracker_t *t,
                                           int std,
                                           uint32_t field_seq,
                                           uint8_t parity,
                                           uint16_t height_last,
                                           uint16_t rows_last_field,
                                           uint16_t rows_blank,
                                           uint16_t rows_interp,
                                           uint16_t rows_held)
{
    int ok = odji_dvr_should_record_field(std, height_last, rows_last_field,
                                          rows_blank, rows_interp, rows_held);
    if (!t) return ok;
    if (!ok) {
        t->skipped++;
        return 0;
    }
    if (t->have_prev) {
        if (field_seq != t->last_seq + 1u) t->seq_gaps++;
        if ((parity & 1u) == (t->last_parity & 1u)) t->parity_jumps++;
    }
    t->last_seq = field_seq;
    t->last_parity = (uint8_t)(parity & 1u);
    t->have_prev = 1u;
    t->recorded++;
    return 1;
}

/* Sample aspect ratio table: SAR = displayDAR / gridDAR.
 *   NTSC (640x240, gridDAR 8:3):  4:3 -> 1:2, 16:9 -> 2:3, ZOOM -> 1:1
 *   PAL  (640x288, gridDAR 20:9): 4:3 -> 3:5, 16:9 -> 4:5, ZOOM -> 1:1
 * aspect values match analog_menu.c: 0 = 4:3, 1 = 16:9, 2 = ZOOM. */
static inline odji_dvr_sar_t odji_dvr_sar_for(int std, int aspect)
{
    odji_dvr_sar_t sq = { 1u, 1u };
    if (aspect == 2) return sq;
    if (std == 1) {
        if (aspect == 0) return (odji_dvr_sar_t){ 1u, 2u };
        if (aspect == 1) return (odji_dvr_sar_t){ 2u, 3u };
    } else if (std == 2) {
        if (aspect == 0) return (odji_dvr_sar_t){ 3u, 5u };
        if (aspect == 1) return (odji_dvr_sar_t){ 4u, 5u };
    }
    return sq;
}

static inline size_t odji_annexb_sc_len(const uint8_t *buf, size_t len, size_t pos)
{
    if (pos + 3u <= len && buf[pos] == 0u && buf[pos + 1u] == 0u && buf[pos + 2u] == 1u) {
        return 3u;
    }
    if (pos + 4u <= len && buf[pos] == 0u && buf[pos + 1u] == 0u &&
        buf[pos + 2u] == 0u && buf[pos + 3u] == 1u) {
        return 4u;
    }
    return 0u;
}

/* Scan an Annex-B H.264 access unit buffer.
 * Rejects buffers without a leading 3/4-byte start code, empty NAL payloads,
 * forbidden_zero_bit violations, or AUs with no VCL slice NALs (types 1..5). */
static inline int odji_annexb_scan_au(const uint8_t *buf, size_t len,
                                      odji_annexb_au_info_t *out)
{
    if (!out) return 0;
    out->nal_count = 0u;
    out->has_sps = 0u;
    out->has_pps = 0u;
    out->has_idr = 0u;
    out->has_vcl = 0u;
    out->has_bad_fzb = 0u;
    out->valid = 0u;

    if (!buf || len < 4u) return 0;

    size_t sc = odji_annexb_sc_len(buf, len, 0u);
    if (sc == 0u) return 0;

    size_t pos = 0u;
    while (pos < len) {
        size_t cur_sc = odji_annexb_sc_len(buf, len, pos);
        if (cur_sc == 0u) return 0;
        size_t nal_start = pos + cur_sc;
        if (nal_start >= len) {
            /* Trailing start code with no NAL header byte. */
            return 0;
        }
        size_t next = nal_start;
        while (next < len && odji_annexb_sc_len(buf, len, next) == 0u) {
            next++;
        }
        if (next <= nal_start) {
            return 0;
        }
        uint8_t hdr = buf[nal_start];
        if (hdr & 0x80u) {
            out->has_bad_fzb = 1u;
        }
        uint8_t nal_type = hdr & 0x1fu;
        if (nal_type == 7u) out->has_sps = 1u;
        else if (nal_type == 8u) out->has_pps = 1u;
        else if (nal_type == 5u) { out->has_idr = 1u; out->has_vcl = 1u; }
        else if (nal_type >= 1u && nal_type <= 4u) out->has_vcl = 1u;
        out->nal_count++;
        pos = next;
    }

    if (out->nal_count > 0u && out->has_vcl && !out->has_bad_fzb) {
        out->valid = 1u;
    }
    return out->valid ? 1 : 0;
}

static inline int odji_annexb_au_is_keyframe(const odji_annexb_au_info_t *info,
                                             int have_cached_ps)
{
    if (!info || !info->valid || !info->has_idr) return 0;
    return (have_cached_ps || (info->has_sps && info->has_pps)) ? 1 : 0;
}

#endif /* ODJI_DVR_AU_H */
