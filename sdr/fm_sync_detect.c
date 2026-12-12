/*
 * fm_sync_detect.c — see fm_sync_detect.h.
 *
 * Freestanding: no libm, no allocation, integer only, so the same file compiles
 * for the Cortex-M7 hook and for the host test.
 */

#include "fm_sync_detect.h"

/* Envelope attack/release, in 1/256 units of the current span.  The sync tip is
 * tracked fast (a faded/noisy line must not raise the slice) and peak white
 * slowly, which is what the demod does too. */
#define ENV_ATTACK_NUM   8
#define ENV_ATTACK_DEN   256
#define ENV_RELEASE_NUM  1
#define ENV_RELEASE_DEN  4096

void fm_sync_detect_init(fm_sync_det_t *s, uint32_t sample_rate_hz, int invert)
{
    if (sample_rate_hz == 0u) sample_rate_hz = 15360000u;
    s->sample_rate_hz = sample_rate_hz;
    s->invert         = invert ? 1 : 0;
    /* 13.5 us broad pulse.  sample_rate_hz / 74074 is exactly fs * 13.5 us and
     * stays inside 32 bits for any rate the DFE can produce. */
    s->vsync_samples  = (int32_t)(sample_rate_hz / 74074u) + 1;
    /* 10 ms: shorter than a PAL (20 ms) or NTSC (16.68 ms) field, longer than the
     * 6 broad pulses that make up one vertical interval, so a single field fires
     * the detector exactly once. */
    s->cooldown_samples = (int32_t)(sample_rate_hz / 100u);
    s->sync_level     = 0;
    s->white_level    = 0;
    s->slice          = 0;
    s->level_init     = 0u;
    s->in_sync        = 0;
    s->sync_run       = 0;
    s->count          = 0u;
    s->last_vsync     = 0u;
    s->last_vsync_len = 0u;
    s->cooldown       = 0u;
    s->vsyncs         = 0u;
}

static void fm_sync_env(fm_sync_det_t *s, int32_t v)
{
    if (s->level_init < 256u) {
        /* First ~256 samples: take the extremes directly so the slice exists
         * before the first pulse arrives. */
        if (s->level_init == 0u) {
            s->sync_level  = v;
            s->white_level = v;
        } else {
            if (v < s->sync_level)  s->sync_level  = v;
            if (v > s->white_level) s->white_level = v;
        }
        s->level_init++;
    } else {
        int32_t span = s->white_level - s->sync_level;
        if (span < 8) span = 8;
        if (v < s->sync_level) {
            s->sync_level += ((v - s->sync_level) * ENV_ATTACK_NUM) / ENV_ATTACK_DEN;
        } else {
            s->sync_level += ((v - s->sync_level) * ENV_RELEASE_NUM) / ENV_RELEASE_DEN;
        }
        if (v > s->white_level) {
            s->white_level += ((v - s->white_level) * ENV_ATTACK_NUM) / ENV_ATTACK_DEN;
        } else {
            s->white_level += ((v - s->white_level) * ENV_RELEASE_NUM) / ENV_RELEASE_DEN;
        }
    }
    int32_t span = s->white_level - s->sync_level;
    if (span < 8) span = 8;
    s->slice = s->sync_level + (span * (int32_t)FM_SYNC_SLICE_FRAC_NUM) /
                                   (int32_t)FM_SYNC_SLICE_FRAC_DEN;
}

int fm_sync_detect_feed(fm_sync_det_t *s, const int8_t *phase, uint32_t n)
{
    int found = 0;
    for (uint32_t i = 0; i < n; i++) {
        int32_t v = (int32_t)phase[i];
        if (s->invert) v = -v;
        fm_sync_env(s, v);

        if (s->cooldown > 0u) s->cooldown--;

        if (v < s->slice) {
            if (!s->in_sync) {
                s->in_sync  = 1;
                s->sync_run = 0;
            }
            s->sync_run++;
            if (s->cooldown == 0u && s->sync_run >= s->vsync_samples) {
                /* Leading edge of the broad pulse: the field start.  Report it
                 * once per vertical interval, then hold off. */
                s->last_vsync     = s->count - (uint32_t)s->sync_run + 1u;
                s->last_vsync_len = (uint32_t)s->sync_run;
                s->cooldown       = (uint32_t)s->cooldown_samples;
                s->vsyncs++;
                found++;
            }
        } else {
            s->in_sync  = 0;
            s->sync_run = 0;
        }
        s->count++;
    }
    return found;
}
