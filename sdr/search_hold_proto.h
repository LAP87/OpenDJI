#ifndef ODJI_SEARCH_HOLD_PROTO_H
#define ODJI_SEARCH_HOLD_PROTO_H

#include <stdint.h>

#if defined(TARGET_N3_1000)
/* Verified N3 fw 01.00.1000 (build 32056) L1C2/DTCM addresses; the L1C2 is a
 * G3 1400-derived build with relocated DTCM objects.  Stock/patch words match
 * the G3 za530_pro layout and were confirmed from the live plaintext/live DTCM
 * (2026-12-23). */
#define ODJI_G3_HOLD_TWO_WORDS     0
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
#elif defined(TARGET_N3_0900)
/* Statically derived N3 fw 01.00.0900 (build 29024) L1C2/DTCM layout from the
 * archived L1C2 plaintext (l1c_seg1.bin) and L1C BLLK plaintext (l1c_bllk.bin).
 * The search-hold state machine has two non-contiguous branch words:
 *   - 0x73029d70 is the state-2 entry (`cmp.w fp,#1`, stock 0x0f01f1bb);
 *   - 0x73029de4 is the state-3 stub (`b 0x73029ec2`, stock 0x20bae06d).
 * Both patches redirect to the keep-open path 0x73029e54 (the two halfwords of
 * 0xe06fe070 and the first halfword of 0x20bae036 encode that branch), so both
 * words are validated and written/restored together.  The ANT clamp call is at
 * 0x73030650 and has the same 0xbf004608 mov r0,r1; nop patch as the other
 * targets.  The gain-record layout is the same 2x4x6 table shape (5 hook words
 * at block+0x138) with the block base at AP 0x7127d8f4.  The DC context array
 * is at AP 0x731d1b24 (stride 0x70, 4 records x 0x1c); the hook covers contexts
 * 1-2 record+0x14 at 0x731d1ba8.  The DC stock default is guarded fail-closed
 * here because its byte pattern is not yet proven from the static plaintext. */
#define ODJI_G3_HOLD_TWO_WORDS     1
#define ODJI_G3_HOLD_BRANCH_ADDR   0x73029d70u
#define ODJI_G3_HOLD_BRANCH_STOCK  0x0f01f1bbu
#define ODJI_G3_HOLD_BRANCH_PATCH  0xe06fe070u
#define ODJI_G3_HOLD_BRANCH2_ADDR  0x73029de4u
#define ODJI_G3_HOLD_BRANCH2_STOCK 0x20bae06du
#define ODJI_G3_HOLD_BRANCH2_PATCH 0x20bae036u

#define ODJI_G3_ANT_CLAMP_ADDR     0x73030650u
#define ODJI_G3_ANT_CLAMP_STOCK    0xf8c6f7fau
#define ODJI_G3_ANT_CLAMP_PATCH    0xbf004608u

#define ODJI_G3_GAIN_TABLE_COUNT   5u
#define ODJI_G3_GAIN_TABLE_BASE    0x7127da2cu
#define ODJI_G3_GAIN_TABLE_STRIDE  0x13cu
#define ODJI_G3_GAIN_STOCK_A       0x0aec1900u

#define ODJI_G3_DC_WORD_COUNT      8u
#define ODJI_G3_DC_WORD_BASE       0x731d1ba8u
#define ODJI_G3_DC_WORD_STRIDE     0x1cu
#define ODJI_G3_DC_STOCK           0x01000100u
#define ODJI_G3_DC_SLOW            0x00000100u

#define ODJI_G3_RX_PWR_REG         0x52041018u
#define ODJI_G3_RX_ACTIVE_THRESH   0x00001000u
#else
/* Verified Sparrow2 G3 za530_pro (fw 01.00.1400 & 01.00.1600) L1C2/DTCM addresses */
#define ODJI_G3_HOLD_TWO_WORDS     0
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

/* Validate the branch word(s) and clamp word against stock or OpenDJI-patched
 * values.  N3 0900 uses branch2_w at 0x73029de4; the other targets ignore it. */
static inline int odji_hold_words_valid3(uint32_t branch_w, uint32_t branch2_w,
                                         uint32_t clamp_w)
{
    int b_ok = (branch_w == ODJI_G3_HOLD_BRANCH_STOCK) ||
               (branch_w == ODJI_G3_HOLD_BRANCH_PATCH);
    int c_ok = (clamp_w == ODJI_G3_ANT_CLAMP_STOCK) ||
               (clamp_w == ODJI_G3_ANT_CLAMP_PATCH);
#if ODJI_G3_HOLD_TWO_WORDS
    int b2_ok = (branch2_w == ODJI_G3_HOLD_BRANCH2_STOCK) ||
                (branch2_w == ODJI_G3_HOLD_BRANCH2_PATCH);
#else
    (void)branch2_w;
    int b2_ok = 1;
#endif
    return b_ok && b2_ok && c_ok;
}

static inline int odji_hold_is_active3(uint32_t branch_w, uint32_t branch2_w,
                                       uint32_t clamp_w)
{
#if ODJI_G3_HOLD_TWO_WORDS
    return (branch_w == ODJI_G3_HOLD_BRANCH_PATCH) &&
           (branch2_w == ODJI_G3_HOLD_BRANCH2_PATCH) &&
           (clamp_w == ODJI_G3_ANT_CLAMP_PATCH);
#else
    (void)branch2_w;
    return (branch_w == ODJI_G3_HOLD_BRANCH_PATCH) &&
           (clamp_w == ODJI_G3_ANT_CLAMP_PATCH);
#endif
}

static inline int odji_hold_branch_patched3(uint32_t branch_w,
                                            uint32_t branch2_w)
{
#if ODJI_G3_HOLD_TWO_WORDS
    return (branch_w == ODJI_G3_HOLD_BRANCH_PATCH) &&
           (branch2_w == ODJI_G3_HOLD_BRANCH2_PATCH);
#else
    (void)branch2_w;
    return branch_w == ODJI_G3_HOLD_BRANCH_PATCH;
#endif
}

/* Compatibility helpers for single-word layouts.  The dual-word N3 0900
 * layout requires odji_hold_words_valid3()/odji_hold_is_active3() so a
 * caller cannot accidentally validate only one branch word. */
static inline int odji_hold_words_valid(uint32_t branch_w, uint32_t clamp_w)
{
#if ODJI_G3_HOLD_TWO_WORDS
    (void)branch_w;
    (void)clamp_w;
    return 0;
#else
    return odji_hold_words_valid3(branch_w, 0u, clamp_w);
#endif
}

static inline int odji_hold_is_active(uint32_t branch_w, uint32_t clamp_w)
{
#if ODJI_G3_HOLD_TWO_WORDS
    (void)branch_w;
    (void)clamp_w;
    return 0;
#else
    return odji_hold_is_active3(branch_w, 0u, clamp_w);
#endif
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
