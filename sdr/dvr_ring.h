/*
 * dvr_ring.h — freestanding field-boundary ring buffer for Analog DVR.
 *
 * Pure state/index helper (zero malloc, zero libc/stdio, -nostdlib safe)
 * matching the pattern of video_state.h.  The demodulator calls
 * odji_dvr_ring_put() at each completed field boundary; a full ring drops the
 * oldest unread field and counts the drop so a slow recorder can never stall
 * the real-time FM-CVBS demod loop.
 */
#ifndef ODJI_DVR_RING_H
#define ODJI_DVR_RING_H

#include <stdint.h>

#define ODJI_DVR_RING_DEFAULT_CAP 4u
#define ODJI_DVR_RING_MIN_CAP     2u
#define ODJI_DVR_RING_MAX_CAP     16u

typedef struct {
    uint32_t field_seq;
    uint64_t pts_us;
    uint16_t width;
    uint16_t height;
    uint16_t rows_valid;
    uint8_t  std;        /* 0 = unknown, 1 = NTSC, 2 = PAL */
    uint8_t  parity;     /* 0 = first field, 1 = second field */
} odji_dvr_field_meta_t;

typedef struct {
    uint32_t cap;
    uint32_t mask;
    uint32_t head;       /* oldest unread slot */
    uint32_t tail;       /* next write slot */
    uint32_t count;      /* unread slots, 0 .. cap */
    uint64_t enqueued;
    uint64_t dequeued;
    uint64_t dropped;
    uint64_t high_water;
} odji_dvr_ring_t;

static inline int odji_dvr_ring_is_pow2(uint32_t v)
{
    return (v != 0u) && ((v & (v - 1u)) == 0u);
}

/* Initialize ring with a power-of-two capacity in [2 .. 16].
 * Invalid capacities clamp to ODJI_DVR_RING_DEFAULT_CAP (4). */
static inline void odji_dvr_ring_init(odji_dvr_ring_t *r, uint32_t cap)
{
    if (!r) return;
    if (cap < ODJI_DVR_RING_MIN_CAP || cap > ODJI_DVR_RING_MAX_CAP ||
        !odji_dvr_ring_is_pow2(cap)) {
        cap = ODJI_DVR_RING_DEFAULT_CAP;
    }
    r->cap = cap;
    r->mask = cap - 1u;
    r->head = 0u;
    r->tail = 0u;
    r->count = 0u;
    r->enqueued = 0u;
    r->dequeued = 0u;
    r->dropped = 0u;
    r->high_water = 0u;
}

static inline uint32_t odji_dvr_ring_count(const odji_dvr_ring_t *r)
{
    return r ? r->count : 0u;
}

static inline int odji_dvr_ring_full(const odji_dvr_ring_t *r)
{
    return r ? (r->count >= r->cap) : 0;
}

static inline int odji_dvr_ring_empty(const odji_dvr_ring_t *r)
{
    return r ? (r->count == 0u) : 1;
}

/* Reserve a slot to write the next completed field.  Never blocks or fails:
 * when full, advances head, increments dropped, sets *out_dropped = 1, and
 * returns the oldest slot index for overwrite.  Returns 1 on success, 0 if r
 * is NULL. */
static inline int odji_dvr_ring_put(odji_dvr_ring_t *r, uint32_t *out_slot,
                                    int *out_dropped)
{
    if (!r || !out_slot) return 0;
    int dropped = 0;
    uint32_t slot = r->tail;
    if (r->count >= r->cap) {
        r->head = (r->head + 1u) & r->mask;
        r->count--;
        r->dropped++;
        dropped = 1;
    }
    r->tail = (slot + 1u) & r->mask;
    r->count++;
    r->enqueued++;
    if ((uint64_t)r->count > r->high_water) {
        r->high_water = (uint64_t)r->count;
    }
    *out_slot = slot;
    if (out_dropped) *out_dropped = dropped;
    return 1;
}

/* Peek at the oldest unread slot index without consuming it.
 * Returns 1 if non-empty, 0 if empty. */
static inline int odji_dvr_ring_peek(const odji_dvr_ring_t *r, uint32_t *out_slot)
{
    if (!r || !out_slot || r->count == 0u) return 0;
    *out_slot = r->head;
    return 1;
}

/* Consume the oldest unread slot index.
 * Returns 1 if a slot was returned, 0 if empty. */
static inline int odji_dvr_ring_take(odji_dvr_ring_t *r, uint32_t *out_slot)
{
    if (!r || !out_slot || r->count == 0u) return 0;
    *out_slot = r->head;
    r->head = (r->head + 1u) & r->mask;
    r->count--;
    r->dequeued++;
    return 1;
}

/* Clear buffered items.  If reset_counters is non-zero, also clears
 * enqueued/dequeued/dropped/high_water telemetry. */
static inline void odji_dvr_ring_reset(odji_dvr_ring_t *r, int reset_counters)
{
    if (!r) return;
    r->head = 0u;
    r->tail = 0u;
    r->count = 0u;
    if (reset_counters) {
        r->enqueued = 0u;
        r->dequeued = 0u;
        r->dropped = 0u;
        r->high_water = 0u;
    }
}

#endif /* ODJI_DVR_RING_H */
