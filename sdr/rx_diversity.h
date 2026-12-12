/*
 * rx_diversity.h — clipping-aware two-lane selection for the ODJI RX path.
 *
 * The dump engine packs at most two RXDFE chains into the 64-bit DMA word
 * pair (see findings/sdr/rxdfe-and-iq-streaming.md: each complex sample is
 * 8 bytes, word 0 = ANT2, word 1 = ANT3).  A single capture therefore cannot
 * offer more than two lanes.  This module decides, once per block of samples,
 * which of the two lanes to feed to the FM discriminator.
 *
 * Lane layout (identical to analog_routes.c odji_div_choose()):
 *
 *     lanes[4*k + 0] = lane 0 I
 *     lanes[4*k + 1] = lane 0 Q
 *     lanes[4*k + 2] = lane 1 I
 *     lanes[4*k + 3] = lane 1 Q
 *
 * Why clipping, not power: an FM discriminator is amplitude independent, so a
 * strong-but-clipped lane still has the correct angle at low level but a wrong
 * (compressed) angle at the rail.  When one lane is driven into its ADC rail,
 * a weaker synchronized lane that is still inside its range carries the same
 * angle with usable amplitude.  Picking the stronger lane (the existing
 * per-frame DIV path) cannot help: both lanes can be strong while only one is
 * clipped, and a clipped lane still reports high power.
 *
 * Integer-only, freestanding, no libm and no libgcc helpers, so the same file
 * can be compiled for the Cortex-M7 later.  No allocation, no globals.
 *
 * Selection rules (per block):
 *   - a lane is *usable* when its mean(|I|+|Q|) is at or above silence_floor;
 *   - exactly one usable lane  -> that lane (a dead lane is never selected);
 *   - no usable lane          -> keep the current lane;
 *   - both usable             -> the lane with a *meaningful* clip advantage,
 *                                else the preferred lane (default lane 0).
 * "Meaningful" means fewer than 1/(1<<improve_shift) of the other lane's
 * clipped samples, so equal clipping (both lanes saturated) does not switch.
 * A switch only happens after hysteresis_blocks consecutive blocks agree, so
 * a single anomalous block cannot move the selection.
 *
 * This is selection diversity, not combining: it needs a second lane that is
 * synchronized to the same capture and has usable SNR.  Real lanes differ in
 * delay, phase and noise; see findings/sdr/clip-diversity.md for the limits.
 */
#ifndef ODJI_RX_DIVERSITY_H
#define ODJI_RX_DIVERSITY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ODJI_DIV_LANES       2
#define ODJI_DIV_MAX_BLOCK   1024u

/* Defaults for the 12-bit RXDFE samples the dump engine delivers in int16.
 * A saturated chain shows up as rms_x10 ~ 15000 in s2_sdr_daemon.c (rms ~ 1500,
 * peak ~ 2100), i.e. the rail is ~2047, not 32767.  The threshold sits just
 * below it so a sample counts as clipped when it is within 0.3 % of the rail. */
#define ODJI_DIV_DEFAULT_BLOCK      256u
#define ODJI_DIV_DEFAULT_CLIP       2040
#define ODJI_DIV_DEFAULT_SILENCE    4u
#define ODJI_DIV_DEFAULT_HYSTERESIS 2u
#define ODJI_DIV_DEFAULT_IMPROVE_SHIFT 2u
#define ODJI_DIV_DEFAULT_PREFERRED  0

typedef struct {
    uint32_t block_size;        /* samples per decision block (1..MAX) */
    int32_t  clip_threshold;    /* |I| or |Q| >= this counts as clipped */
    uint32_t silence_floor;     /* mean(|I|+|Q|) below this is a silent lane */
    uint32_t hysteresis_blocks; /* consecutive agreeing blocks before switching */
    uint32_t improve_shift;     /* candidate needs < current / (1<<shift) clips */
    int      preferred_lane;    /* lane used when neither has an advantage */
} odji_div_cfg_t;

/* Per-block measurements.  Exposed so the daemon can report the clipped
 * fractions and so the host tests can check the detector directly. */
typedef struct {
    uint32_t count;                       /* samples measured in this block */
    uint32_t clips[ODJI_DIV_LANES];       /* samples with |I| or |Q| at the rail */
    uint32_t mean_abs[ODJI_DIV_LANES];    /* mean(|I|+|Q|), integer */
} odji_div_block_t;

typedef struct {
    odji_div_cfg_t cfg;
    int      lane;              /* lane currently selected */
    int      pending_lane;      /* lane a switch is building towards */
    uint32_t pending_blocks;    /* consecutive blocks voting for pending_lane */
    uint64_t blocks;            /* blocks processed */
    uint64_t blocks_lane[ODJI_DIV_LANES]; /* blocks actually copied per lane */
    uint64_t switches;          /* lane changes actually made */
    uint64_t clips[ODJI_DIV_LANES];      /* cumulative clipped samples */
    uint64_t silent_blocks[ODJI_DIV_LANES];
} odji_div_state_t;

/* Fill cfg with the defaults above.  Safe on a NULL pointer (no-op). */
void odji_div_cfg_default(odji_div_cfg_t *cfg);

/* Initialise state.  cfg == NULL selects the defaults.  Out-of-range fields
 * are clamped (block_size 1..ODJI_DIV_MAX_BLOCK, hysteresis >= 1, shift <= 8,
 * preferred_lane 0/1) so callers cannot produce undefined behaviour. */
void odji_div_init(odji_div_state_t *st, const odji_div_cfg_t *cfg);

/* Measure one contiguous block of `count` 2x2 samples.  count may be smaller
 * than block_size (the trailing partial block); it must be >= 1. */
void odji_div_measure(const odji_div_cfg_t *cfg, const int16_t *lanes,
                      uint32_t count, odji_div_block_t *out);

/* True when the lane carries signal rather than a dead/zero stream. */
int odji_div_lane_usable(const odji_div_cfg_t *cfg, const odji_div_block_t *blk,
                         int lane);

/* Apply the selection rules + hysteresis to one measured block and return the
 * lane to use.  This is the state machine the daemon drives. */
int odji_div_decide(odji_div_state_t *st, const odji_div_block_t *blk);

/* Measure + decide in one call. */
int odji_div_block(odji_div_state_t *st, const int16_t *lanes, uint32_t count);

/* Copy one lane to interleaved [I,Q] output.  dc may be NULL or point at four
 * int32 values {lane0 I, lane0 Q, lane1 I, lane1 Q} subtracted before the
 * int16 clamp.  Removing each lane's own DC keeps a switch from injecting a
 * DC step into the discriminator. */
void odji_div_copy(const int16_t *lanes, uint32_t count, int lane,
                   const int32_t *dc, int16_t *out);

/* Block loop used by the daemon: measure, decide and copy every block of
 * cfg.block_size samples (the last one may be short).  Returns the lane that
 * is selected after the final block. */
int odji_div_process(odji_div_state_t *st, const int16_t *lanes, uint32_t count,
                     const int32_t *dc, int16_t *out);

#ifdef __cplusplus
}
#endif

#endif /* ODJI_RX_DIVERSITY_H */
