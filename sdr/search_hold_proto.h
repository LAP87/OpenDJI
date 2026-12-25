#ifndef ODJI_SEARCH_HOLD_PROTO_H
#define ODJI_SEARCH_HOLD_PROTO_H

#include <stdint.h>

#if defined(TARGET_N3_1000)
/* Verified N3 fw 01.00.1000 (build 32056) L1C2/DTCM addresses; the L1C2 is a
 * G3 1400-derived build with relocated DTCM objects.  Stock/patch words match
 * the G3 za530_pro layout and were confirmed from the live plaintext/live DTCM
 * (2026-12-23). */
#define ODJI_G3_HOLD_BRANCH_ADDR   0x7302a6ecu
#define ODJI_G3_HOLD_BRANCH_STOCK  0xe027e146u
#define ODJI_G3_HOLD_BRANCH_PATCH  0xe11ae11bu

#define ODJI_G3_ANT_CLAMP_ADDR     0x7302f904u
#define ODJI_G3_ANT_CLAMP_STOCK    0xfe1ff7fbu
#define ODJI_G3_ANT_CLAMP_PATCH    0xbf004608u

#define ODJI_G3_GAIN_TABLE_COUNT   5u
#define ODJI_G3_GAIN_TABLE_BASE    0x71276d58u
#define ODJI_G3_GAIN_TABLE_STRIDE  0x13cu
#define ODJI_G3_GAIN_STOCK_A       0x0aec1900u

#define ODJI_G3_DC_WORD_COUNT      8u
#define ODJI_G3_DC_WORD_BASE       0x7120e4d4u
#define ODJI_G3_DC_WORD_STRIDE     0x1cu
#define ODJI_G3_DC_STOCK           0x01000100u
#define ODJI_G3_DC_SLOW            0x00000100u

#define ODJI_G3_RX_PWR_REG         0x52041018u
#define ODJI_G3_RX_ACTIVE_THRESH   0x00001000u
#else
/* Verified Sparrow2 G3 za530_pro (fw 01.00.1400 & 01.00.1600) L1C2/DTCM addresses */
#define ODJI_G3_HOLD_BRANCH_ADDR   0x7302a690u
#define ODJI_G3_HOLD_BRANCH_STOCK  0xe027e146u
#define ODJI_G3_HOLD_BRANCH_PATCH  0xe11ae11bu

#define ODJI_G3_ANT_CLAMP_ADDR     0x7302f8a8u
#define ODJI_G3_ANT_CLAMP_STOCK    0xfe1ff7fbu
#define ODJI_G3_ANT_CLAMP_PATCH    0xbf004608u

#define ODJI_G3_GAIN_TABLE_COUNT   5u
#define ODJI_G3_GAIN_TABLE_BASE    0x71277468u
#define ODJI_G3_GAIN_TABLE_STRIDE  0x13cu
#define ODJI_G3_GAIN_STOCK_A       0x0aec1900u

#define ODJI_G3_DC_WORD_COUNT      8u
#define ODJI_G3_DC_WORD_BASE       0x7120ebd4u
#define ODJI_G3_DC_WORD_STRIDE     0x1cu
#define ODJI_G3_DC_STOCK           0x01000100u
#define ODJI_G3_DC_SLOW            0x00000100u

#define ODJI_G3_RX_PWR_REG         0x52041018u
#define ODJI_G3_RX_ACTIVE_THRESH   0x00001000u
#endif

#define ODJI_ERR_UNSUPPORTED_LAYOUT 0xe0000005u

/* Validate that both L1C2 words match either stock or OpenDJI-patched G3 za530_pro values. */
static inline int odji_hold_words_valid(uint32_t branch_w, uint32_t clamp_w)
{
    int b_ok = (branch_w == ODJI_G3_HOLD_BRANCH_STOCK) || (branch_w == ODJI_G3_HOLD_BRANCH_PATCH);
    int c_ok = (clamp_w == ODJI_G3_ANT_CLAMP_STOCK) || (clamp_w == ODJI_G3_ANT_CLAMP_PATCH);
    return b_ok && c_ok;
}

static inline int odji_hold_is_active(uint32_t branch_w, uint32_t clamp_w)
{
    return (branch_w == ODJI_G3_HOLD_BRANCH_PATCH) && (clamp_w == ODJI_G3_ANT_CLAMP_PATCH);
}

/* Validate that all 5 per-band gain-control tables hold the expected stock word +0. */
static inline int odji_gain_tables_stock_valid(const uint32_t word_a[ODJI_G3_GAIN_TABLE_COUNT])
{
    for (uint32_t i = 0u; i < ODJI_G3_GAIN_TABLE_COUNT; i++) {
        if (word_a[i] != ODJI_G3_GAIN_STOCK_A) return 0;
    }
    return 1;
}

/* Validate that all 8 DC-correction words are in expected stock or slow-tracking state. */
static inline int odji_dc_words_valid(const uint32_t dc[ODJI_G3_DC_WORD_COUNT])
{
    for (uint32_t i = 0u; i < ODJI_G3_DC_WORD_COUNT; i++) {
        if (dc[i] != ODJI_G3_DC_STOCK && dc[i] != ODJI_G3_DC_SLOW) return 0;
    }
    return 1;
}

static inline int odji_gain_db_valid(uint32_t gain_db)
{
    return gain_db <= 63u ? 1 : 0;
}

static inline uint32_t odji_gain_pack_a(uint32_t orig_a, uint8_t gain_db)
{
    return (orig_a & 0x0000ffffu) | ((uint32_t)gain_db << 16) | ((uint32_t)gain_db << 24);
}

static inline uint32_t odji_gain_pack_b(uint32_t orig_b, uint8_t gain_db)
{
    return (orig_b & 0xffffff00u) | (uint32_t)gain_db;
}

#endif /* ODJI_SEARCH_HOLD_PROTO_H */
