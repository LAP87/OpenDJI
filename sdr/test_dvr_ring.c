/*
 * test_dvr_ring.c — host tests for the freestanding Analog DVR ring buffer.
 */
#include <stdio.h>
#include <stdint.h>

#include "dvr_ring.h"

static int g_fails = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        g_fails++; \
    } \
} while (0)

int main(void)
{
    odji_dvr_ring_t r;
    uint32_t slot = 99;
    int dropped = 99;

    /* Invalid capacities clamp to default (4). */
    odji_dvr_ring_init(&r, 0u);
    CHECK(r.cap == 4u, "cap 0 clamps to 4");
    odji_dvr_ring_init(&r, 3u);
    CHECK(r.cap == 4u, "non-pow2 cap 3 clamps to 4");
    odji_dvr_ring_init(&r, 32u);
    CHECK(r.cap == 4u, "cap > 16 clamps to 4");

    /* Valid power-of-two capacity 8 accepted. */
    odji_dvr_ring_init(&r, 8u);
    CHECK(r.cap == 8u && r.mask == 7u, "cap 8 accepted");

    /* Default N=4 drop-oldest behavior. */
    odji_dvr_ring_init(&r, 4u);
    CHECK(odji_dvr_ring_empty(&r), "initially empty");
    CHECK(!odji_dvr_ring_take(&r, &slot), "empty take returns 0");
    CHECK(!odji_dvr_ring_peek(&r, &slot), "empty peek returns 0");

    for (uint32_t i = 0; i < 4u; i++) {
        CHECK(odji_dvr_ring_put(&r, &slot, &dropped), "put succeeds");
        CHECK(slot == i, "fill slot index matches");
        CHECK(dropped == 0, "no drop while filling");
    }
    CHECK(odji_dvr_ring_full(&r), "full at 4");
    CHECK(odji_dvr_ring_count(&r) == 4u, "count == 4");
    CHECK(r.high_water == 4u, "high_water == 4");

    /* 5th put must drop slot 0 and reuse slot 0. */
    CHECK(odji_dvr_ring_put(&r, &slot, &dropped), "overflow put succeeds");
    CHECK(slot == 0u, "5th put reuses slot 0");
    CHECK(dropped == 1, "5th put reports drop");
    CHECK(r.dropped == 1u, "dropped counter == 1");
    CHECK(r.count == 4u, "count stays 4 after drop-oldest");

    /* Peek must see slot 1 without consuming. */
    CHECK(odji_dvr_ring_peek(&r, &slot) && slot == 1u, "peek sees slot 1");
    CHECK(odji_dvr_ring_count(&r) == 4u, "peek does not consume");

    /* FIFO drain yields 1, 2, 3, 0. */
    const uint32_t want[4] = { 1u, 2u, 3u, 0u };
    for (int i = 0; i < 4; i++) {
        CHECK(odji_dvr_ring_take(&r, &slot), "take succeeds");
        CHECK(slot == want[i], "FIFO order after drop-oldest");
    }
    CHECK(odji_dvr_ring_empty(&r), "empty after drain");
    CHECK(r.enqueued == 5u && r.dequeued == 4u && r.dropped == 1u, "counters match");

    /* Wrap-around stress over 1200 put/take cycles. */
    odji_dvr_field_meta_t slots[4];
    odji_dvr_ring_init(&r, 4u);
    uint32_t next_seq = 1u;
    uint32_t last_seen = 0u;
    for (int i = 0; i < 1200; i++) {
        CHECK(odji_dvr_ring_put(&r, &slot, &dropped), "stress put");
        slots[slot].field_seq = next_seq++;
        slots[slot].pts_us = (uint64_t)slots[slot].field_seq * 16683u;
        slots[slot].width = 640u;
        slots[slot].height = 240u;
        slots[slot].rows_valid = 240u;
        slots[slot].std = 1u;
        slots[slot].parity = (uint8_t)(i & 1);
        if ((i % 3) != 0) {
            CHECK(odji_dvr_ring_take(&r, &slot), "stress take");
            CHECK(slots[slot].field_seq > last_seen, "strictly monotonic seq");
            last_seen = slots[slot].field_seq;
        }
    }
    CHECK(r.high_water == 4u, "high_water capped at 4");
    CHECK(r.dropped > 0u, "stress drops exercised");

    /* Reset preserving vs clearing counters. */
    uint64_t saved_enq = r.enqueued;
    odji_dvr_ring_reset(&r, 0);
    CHECK(odji_dvr_ring_empty(&r) && r.enqueued == saved_enq, "soft reset keeps counters");
    odji_dvr_ring_reset(&r, 1);
    CHECK(odji_dvr_ring_empty(&r) && r.enqueued == 0u && r.dropped == 0u, "hard reset clears counters");

    if (g_fails) {
        fprintf(stderr, "test_dvr_ring: %d FAILURE(S)\n", g_fails);
        return 1;
    }
    printf("dvr_ring host test: ALL PASS\n");
    return 0;
}
