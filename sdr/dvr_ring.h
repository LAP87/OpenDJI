/*
 * dvr_ring.h — Pure freestanding field-buffer ring policy for analog DVR.
 *
 * Original code (MIT). Designed per findings/sdr/analog-dvr-design.md §6:
 * drop-oldest policy so the recorder never stalls the FM-CVBS demod loop.
 * Uses only <stdint.h> so it builds in freestanding C (-ffreestanding -nostdlib).
 */
#ifndef ODJI_DVR_RING_H
#define ODJI_DVR_RING_H

#include <stdint.h>

#define ODJI_DVR_RING_MAX 8u

typedef struct {
    uint32_t cap;
    uint32_t head;
    uint32_t tail;
    uint32_t count;
    uint64_t puts;
    uint64_t takes;
    uint64_t drops;
} odji_dvr_ring_t;

static inline void odji_dvr_ring_reset(odji_dvr_ring_t *r)
{
    if (!r) return;
    r->head = 0u;
    r->tail = 0u;
    r->count = 0u;
    r->puts = 0u;
    r->takes = 0u;
    r->drops = 0u;
}

static inline void odji_dvr_ring_init(odji_dvr_ring_t *r, uint32_t cap)
{
    if (!r) return;
    if (cap < 1u) cap = 1u;
    if (cap > ODJI_DVR_RING_MAX) cap = ODJI_DVR_RING_MAX;
    r->cap = cap;
    odji_dvr_ring_reset(r);
}

/*
 * Reserve the next write slot [0..cap-1].
 * When the ring is full, drops the oldest entry (advancing head and
 * incrementing drops) so the producer never blocks. Returns -1 if r is NULL
 * or uninitialized (cap == 0).
 */
static inline int odji_dvr_ring_put(odji_dvr_ring_t *r)
{
    if (!r || r->cap == 0u) return -1;
    if (r->count == r->cap) {
        r->head = (r->head + 1u) % r->cap;
        r->drops++;
    } else {
        r->count++;
    }
    uint32_t slot = r->tail;
    r->tail = (r->tail + 1u) % r->cap;
    r->puts++;
    return (int)slot;
}

/*
 * Pop the oldest unread slot [0..cap-1], or return -1 if empty or invalid.
 */
static inline int odji_dvr_ring_take(odji_dvr_ring_t *r)
{
    if (!r || r->cap == 0u || r->count == 0u) return -1;
    uint32_t slot = r->head;
    r->head = (r->head + 1u) % r->cap;
    r->count--;
    r->takes++;
    return (int)slot;
}

static inline uint32_t odji_dvr_ring_depth(const odji_dvr_ring_t *r)
{
    return r ? r->count : 0u;
}

#endif /* ODJI_DVR_RING_H */
