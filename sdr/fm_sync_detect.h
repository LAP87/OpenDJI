/*
 * fm_sync_detect.h — freestanding V-sync detector over FM-S8 phase bytes.
 *
 * The AP hook already turns the RXDFE ring into phase-difference bytes (127 codes
 * == pi radians, the `odji_fm_s8_phase` contract).  A vertical sync is the only
 * feature of that stream that is long enough to find without a full decoder: the
 * broad pulse is 27.1 us per half line, i.e. >= 13.5 us of continuous sync at any
 * sample rate.  This detector tracks the phase stream's sync-tip / peak-white
 * envelope and reports the sample index of the leading edge of each broad pulse.
 *
 * It is used in two places and compiled twice:
 *   - on the die, inside s2_ap_hook.c, to place a capture window at a known
 *     offset from a field edge;
 *   - on the host, in test_fm_sync_detect.c, to prove the reported index is the
 *     field start to within a sample and that the window arithmetic is exact.
 *
 * No libm, no allocation, no floating point in the hot path.
 */

#ifndef ODJI_FM_SYNC_DETECT_H
#define ODJI_FM_SYNC_DETECT_H

#include <stdint.h>

/* Thresholds are the same shape as the demod's: slice at 14.5 % of the
 * sync-tip..peak-white span (the 20 IRE midpoint of a 0..100 IRE ramp sits at
 * 0.286, the sync/blanking midpoint at 0.143). */
#define FM_SYNC_SLICE_FRAC_NUM 145u
#define FM_SYNC_SLICE_FRAC_DEN 1000u

typedef struct {
    /* Configuration (set once) */
    uint32_t sample_rate_hz;
    int32_t  vsync_samples;   /* >= 13.5 us: broad-pulse run length */
    int32_t  cooldown_samples;/* ignore V-syncs for this long after one fires */
    int      invert;          /* 1 = sync is the positive extreme */

    /* Envelope tracking (phase codes, signed) */
    int32_t  sync_level;
    int32_t  white_level;
    int32_t  slice;
    uint32_t level_init;

    /* Pulse detection */
    int      in_sync;
    int32_t  sync_run;

    /* Bookkeeping */
    uint32_t count;           /* samples fed so far */
    uint32_t last_vsync;      /* index of the last V-sync leading edge */
    uint32_t last_vsync_len;  /* broad-pulse length in samples */
    uint32_t cooldown;        /* samples left before another V-sync may fire */
    uint32_t vsyncs;          /* total detected */
} fm_sync_det_t;

void fm_sync_detect_init(fm_sync_det_t *s, uint32_t sample_rate_hz, int invert);

/* Feed n phase bytes.  Returns the number of V-sync edges found in this chunk;
 * after each one `last_vsync` holds its index within the whole stream (i.e. the
 * running sample count at the leading edge). */
int fm_sync_detect_feed(fm_sync_det_t *s, const int8_t *phase, uint32_t n);

/* 15.36 MSPS, units of 8-byte pairs. Returns physical start on success (0),
 * 1 for no broad pulse or 3 for a window outside the captured interval. */
int fm_sync_window(const volatile uint32_t *iq, uint32_t pairs, uint32_t oldest,
                   uint32_t lane, uint32_t win, int32_t offset, uint32_t *start);

/* ------------------------------------------------------------------------- */
/* Ring-window arithmetic, shared by the hook and the host test.
 *
 * The dump engine writes into a circular buffer of `ring_len` bytes (8 B per
 * complex sample).  A V-sync is detected at byte offset `p`; a window that must
 * start `offset` samples after it begins at `target`.  The window is only
 * usable once the producer has written past `target + win` and the producer has
 * not yet lapped `target`, i.e. while the window is inside the newest
 * `ring_len` bytes.
 */

/* 8 bytes per complex sample, both antenna words included. */
#define FM_SYNC_BYTES_PER_SAMPLE 8u

/* Where a window that starts `offset` samples after the V-sync at `p` begins.
 * 32-bit only on purpose: the Cortex-M7 hook is built -nostdlib and a 64-bit
 * division would pull in __aeabi_ldivmod.  The caller must bound |offset| to
 * less than 2^24 samples (17 s at 15.36 MSPS). */
static inline uint32_t fm_sync_ring_target(uint32_t p, int32_t offset, uint32_t ring_len)
{
    uint32_t o     = (offset < 0) ? (uint32_t)(-offset) : (uint32_t)offset;
    uint32_t bytes = o * FM_SYNC_BYTES_PER_SAMPLE;
    uint32_t t;
    if (offset >= 0) {
        t = p + bytes;
        if (t >= ring_len) t %= ring_len;
    } else {
        t = (p >= bytes) ? (p - bytes) : (ring_len - ((bytes - p) % ring_len));
        if (t == ring_len) t = 0u;
    }
    return t;
}

/* Distance in bytes from `target` forward to the producer's `wr` pointer. */
static inline uint32_t fm_sync_ring_ahead(uint32_t target, uint32_t wr, uint32_t ring_len)
{
    return (wr >= target) ? (wr - target) : (ring_len - target + wr);
}

/* 1 when [target, target+win) is completely written and not yet lapped.  The
 * caller must also keep win < ring_len. */
static inline int fm_sync_ring_ready(uint32_t target, uint32_t wr, uint32_t win,
                                     uint32_t ring_len)
{
    if (win >= ring_len) return 0;
    const uint32_t ahead = fm_sync_ring_ahead(target, wr, ring_len);
    /* ahead >= win: the window is fully produced.
     * ring_len - ahead > win: the producer has not wrapped onto it yet. */
    return (ahead >= win) && ((ring_len - ahead) > win);
}

#endif /* ODJI_FM_SYNC_DETECT_H */
