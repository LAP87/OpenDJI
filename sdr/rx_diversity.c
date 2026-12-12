/*
 * rx_diversity.c — clipping-aware two-lane selection (see rx_diversity.h).
 *
 * Integer-only and freestanding: no libm, no libc, no allocation, no globals.
 * The only arithmetic is add/subtract/compare and 32-bit division by the block
 * count, which the Cortex-M7 implements in hardware (no libgcc helper).
 */
#include "rx_diversity.h"

static int32_t div_abs32(int32_t v)
{
    return v < 0 ? -v : v;
}

static uint32_t div_clamp_u32(uint32_t v, uint32_t lo, uint32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void odji_div_cfg_default(odji_div_cfg_t *cfg)
{
    if (!cfg) return;
    cfg->block_size        = ODJI_DIV_DEFAULT_BLOCK;
    cfg->clip_threshold    = ODJI_DIV_DEFAULT_CLIP;
    cfg->silence_floor     = ODJI_DIV_DEFAULT_SILENCE;
    cfg->hysteresis_blocks = ODJI_DIV_DEFAULT_HYSTERESIS;
    cfg->improve_shift     = ODJI_DIV_DEFAULT_IMPROVE_SHIFT;
    cfg->preferred_lane    = ODJI_DIV_DEFAULT_PREFERRED;
}

void odji_div_init(odji_div_state_t *st, const odji_div_cfg_t *cfg)
{
    if (!st) return;
    if (cfg) st->cfg = *cfg;
    else     odji_div_cfg_default(&st->cfg);

    st->cfg.block_size = div_clamp_u32(st->cfg.block_size, 1u, ODJI_DIV_MAX_BLOCK);
    if (st->cfg.clip_threshold < 1)      st->cfg.clip_threshold = 1;
    if (st->cfg.clip_threshold > 32767)  st->cfg.clip_threshold = 32767;
    st->cfg.silence_floor = div_clamp_u32(st->cfg.silence_floor, 1u, 65535u);
    if (st->cfg.hysteresis_blocks == 0u) st->cfg.hysteresis_blocks = 1u;
    if (st->cfg.improve_shift > 8u)      st->cfg.improve_shift = 8u;
    st->cfg.preferred_lane = (st->cfg.preferred_lane == 1) ? 1 : 0;

    st->lane           = st->cfg.preferred_lane;
    st->pending_lane   = st->lane;
    st->pending_blocks = 0u;
    st->blocks         = 0u;
    st->blocks_lane[0] = st->blocks_lane[1] = 0u;
    st->switches       = 0u;
    st->clips[0] = st->clips[1] = 0u;
    st->silent_blocks[0] = st->silent_blocks[1] = 0u;
}

void odji_div_measure(const odji_div_cfg_t *cfg, const int16_t *lanes,
                      uint32_t count, odji_div_block_t *out)
{
    uint32_t sum[ODJI_DIV_LANES];
    uint32_t clips[ODJI_DIV_LANES];
    int32_t  thr;

    if (!out) return;
    out->count = count;
    out->clips[0] = out->clips[1] = 0u;
    out->mean_abs[0] = out->mean_abs[1] = 0u;
    if (!cfg || !lanes || count == 0u) return;

    thr = cfg->clip_threshold;
    sum[0] = sum[1] = 0u;
    clips[0] = clips[1] = 0u;
    for (uint32_t k = 0; k < count; k++) {
        for (int lane = 0; lane < ODJI_DIV_LANES; lane++) {
            int32_t i = lanes[4u * k + 2u * (uint32_t)lane + 0u];
            int32_t q = lanes[4u * k + 2u * (uint32_t)lane + 1u];
            int32_t ai = div_abs32(i);
            int32_t aq = div_abs32(q);
            sum[lane] += (uint32_t)(ai + aq);
            if (ai >= thr || aq >= thr) clips[lane]++;
        }
    }
    out->clips[0]    = clips[0];
    out->clips[1]    = clips[1];
    out->mean_abs[0] = sum[0] / count;
    out->mean_abs[1] = sum[1] / count;
}

int odji_div_lane_usable(const odji_div_cfg_t *cfg, const odji_div_block_t *blk,
                         int lane)
{
    if (!cfg || !blk || lane < 0 || lane >= ODJI_DIV_LANES) return 0;
    if (blk->count == 0u) return 0;
    return blk->mean_abs[lane] >= cfg->silence_floor;
}

int odji_div_decide(odji_div_state_t *st, const odji_div_block_t *blk)
{
    int target, u0, u1;

    if (!st || !blk || blk->count == 0u) return st ? st->lane : 0;

    st->blocks++;
    for (int lane = 0; lane < ODJI_DIV_LANES; lane++) {
        st->clips[lane] += blk->clips[lane];
        if (!odji_div_lane_usable(&st->cfg, blk, lane))
            st->silent_blocks[lane]++;
    }

    u0 = odji_div_lane_usable(&st->cfg, blk, 0);
    u1 = odji_div_lane_usable(&st->cfg, blk, 1);

    if (u0 && u1) {
        uint32_t c0 = blk->clips[0];
        uint32_t c1 = blk->clips[1];
        /* Only a *meaningful* advantage moves the selection.  Equal clipping
         * (both lanes at the rail) leaves the preferred lane in place. */
        if ((c1 << st->cfg.improve_shift) < c0)      target = 1;
        else if ((c0 << st->cfg.improve_shift) < c1) target = 0;
        else                                         target = st->cfg.preferred_lane;
    } else if (u1) {
        target = 1;                 /* lane 0 is dead: never stay on it */
    } else if (u0) {
        target = 0;                 /* lane 1 is dead: never switch to it */
    } else {
        target = st->lane;          /* both dead: hold the current behaviour */
    }

    if (target == st->lane) {
        st->pending_lane   = st->lane;
        st->pending_blocks = 0u;
    } else if (target == st->pending_lane) {
        if (st->pending_blocks != 0xffffffffu) st->pending_blocks++;
    } else {
        st->pending_lane   = target;
        st->pending_blocks = 1u;
    }

    if (st->pending_blocks >= st->cfg.hysteresis_blocks) {
        st->lane           = st->pending_lane;
        st->switches++;
        st->pending_lane   = st->lane;
        st->pending_blocks = 0u;
    }
    st->blocks_lane[st->lane]++;
    return st->lane;
}

int odji_div_block(odji_div_state_t *st, const int16_t *lanes, uint32_t count)
{
    odji_div_block_t blk;

    if (!st || !lanes || count == 0u) return st ? st->lane : 0;
    odji_div_measure(&st->cfg, lanes, count, &blk);
    return odji_div_decide(st, &blk);
}

void odji_div_copy(const int16_t *lanes, uint32_t count, int lane,
                   const int32_t *dc, int16_t *out)
{
    int32_t di = 0, dq = 0;

    if (!lanes || !out || count == 0u) return;
    if (lane < 0 || lane >= ODJI_DIV_LANES) lane = 0;
    if (dc) {
        di = dc[2 * lane + 0];
        dq = dc[2 * lane + 1];
    }
    for (uint32_t k = 0; k < count; k++) {
        int32_t i = (int32_t)lanes[4u * k + 2u * (uint32_t)lane + 0u] - di;
        int32_t q = (int32_t)lanes[4u * k + 2u * (uint32_t)lane + 1u] - dq;
        if (i >  32767) i =  32767; else if (i < -32768) i = -32768;
        if (q >  32767) q =  32767; else if (q < -32768) q = -32768;
        out[2u * k + 0u] = (int16_t)i;
        out[2u * k + 1u] = (int16_t)q;
    }
}

int odji_div_process(odji_div_state_t *st, const int16_t *lanes, uint32_t count,
                     const int32_t *dc, int16_t *out)
{
    uint32_t base = 0u;

    if (!st || !lanes || !out || count == 0u) return st ? st->lane : 0;
    while (base < count) {
        uint32_t n = count - base;
        int lane;
        if (n > st->cfg.block_size) n = st->cfg.block_size;
        lane = odji_div_block(st, lanes + 4u * base, n);
        odji_div_copy(lanes + 4u * base, n, lane, dc, out + 2u * base);
        base += n;
    }
    return st->lane;
}
