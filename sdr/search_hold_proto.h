#ifndef ODJI_SEARCH_HOLD_PROTO_H
#define ODJI_SEARCH_HOLD_PROTO_H

#include <stdint.h>

/* Verified Sparrow2 G3 L1C2/DTCM addresses.
 *
 * G3 fw 01.00.1400 / 1600 za530_pro (default):
 *   hold branch word at 0x7302a690, ANT clamp word at 0x7302f8a8;
 *   gain-control tables at 0x71277468 (stride 0x13c), DC words at 0x7120ebd4
 *   (stride 0x1c, 8 words for 4 antennas x both bandwidths).
 *
 * G3 1600 universal / wa030 (same L1C2 layout):
 *   hold branch word at 0x7303ba04 (tbb cases 2/3 -> keep-window block
 *   0x7303bc34), ANT clamp word at 0x7303f466;
 *   gain-control tables at 0x7121cb68 (stride 0x1b4), DC words at 0x71226e76
 *   (2-byte aligned, stride 0x1c, 16 words for 4 antennas x 4 bandwidths).
 *
 * G3 1600 wa530 (L1C2 shifted -0x3c relative to universal/wa030):
 *   hold branch word at 0x7303b9c8 (keep-window block 0x7303bbf8),
 *   ANT clamp word at 0x7303f3ee; gain/DC table addresses match universal/wa030.
 *
 * All five words/fields were derived from the decrypted L1C2 plaintexts and
 * live-verified on G3 build 38460 (hold/gain/restore).  The 1600 new-variant
 * gain word-b field is the high byte of the aligned word at record+4.
 */
#if defined(TARGET_G3_1600_UNIVERSAL) || defined(TARGET_G3_1600_WA030)
#define ODJI_G3_1600_NEW_LAYOUT     1
#define ODJI_G3_HOLD_BRANCH_ADDR    0x7303ba04u
#define ODJI_G3_HOLD_BRANCH_STOCK   0xe02de140u
#define ODJI_G3_HOLD_BRANCH_PATCH   0xe115e116u
#define ODJI_G3_ANT_CLAMP_ADDR      0x7303f466u
#define ODJI_G3_ANT_CLAMP_STOCK     0xfb6af7fdu
#define ODJI_G3_ANT_CLAMP_PATCH     0xbf004608u
#elif defined(TARGET_G3_1600_WA530)
#define ODJI_G3_1600_NEW_LAYOUT     1
#define ODJI_G3_HOLD_BRANCH_ADDR    0x7303b9c8u
#define ODJI_G3_HOLD_BRANCH_STOCK   0xe02de140u
#define ODJI_G3_HOLD_BRANCH_PATCH   0xe115e116u
#define ODJI_G3_ANT_CLAMP_ADDR      0x7303f3eeu
#define ODJI_G3_ANT_CLAMP_STOCK     0xfb88f7fdu
#define ODJI_G3_ANT_CLAMP_PATCH     0xbf004608u
#else
#define ODJI_G3_1600_NEW_LAYOUT     0
#define ODJI_G3_HOLD_BRANCH_ADDR    0x7302a690u
#define ODJI_G3_HOLD_BRANCH_STOCK   0xe027e146u
#define ODJI_G3_HOLD_BRANCH_PATCH   0xe11ae11bu
#define ODJI_G3_ANT_CLAMP_ADDR      0x7302f8a8u
#define ODJI_G3_ANT_CLAMP_STOCK     0xfe1ff7fbu
#define ODJI_G3_ANT_CLAMP_PATCH     0xbf004608u
#endif

#define ODJI_G3_GAIN_TABLE_COUNT    5u
#define ODJI_G3_GAIN_B_OFF          4u
#define ODJI_G3_GAIN_STOCK_A        0x0aec1900u

#if ODJI_G3_1600_NEW_LAYOUT
#define ODJI_G3_GAIN_TABLE_BASE     0x7121cb68u
#define ODJI_G3_GAIN_TABLE_STRIDE   0x1b4u
#define ODJI_G3_GAIN_B_MASK         0xff000000u
#define ODJI_G3_GAIN_B_SHIFT        24u
#define ODJI_G3_DC_WORD_BASE        0x71226e76u
#define ODJI_G3_DC_WORD_COUNT       16u
#define ODJI_G3_DC_WORD_UNALIGNED   1
#define ODJI_G3_DC_STOCK            0x01000100u
#define ODJI_G3_DC_STOCK_ALT        0x01000001u
#else
#define ODJI_G3_GAIN_TABLE_BASE     0x71277468u
#define ODJI_G3_GAIN_TABLE_STRIDE   0x13cu
#define ODJI_G3_GAIN_B_MASK         0x000000ffu
#define ODJI_G3_GAIN_B_SHIFT        0u
#define ODJI_G3_DC_WORD_BASE        0x7120ebd4u
#define ODJI_G3_DC_WORD_COUNT       8u
#define ODJI_G3_DC_WORD_UNALIGNED   0
#define ODJI_G3_DC_STOCK            0x01000100u
#define ODJI_G3_DC_STOCK_ALT        0x01000100u
#endif

#define ODJI_G3_DC_WORD_STRIDE      0x1cu
#define ODJI_G3_DC_SLOW             0x00000100u

#define ODJI_G3_RX_PWR_REG          0x52041018u
#define ODJI_G3_RX_ACTIVE_THRESH    0x00001000u

#define ODJI_ERR_UNSUPPORTED_LAYOUT 0xe0000005u

/* Validate that both L1C2 words match either stock or OpenDJI-patched values. */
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

/* Validate the aligned word at table+4.  The gain byte g2 lives in the low
 * byte on za530_pro (1400) and in the high byte on the new 1600 variants. */
static inline int odji_gain_b_stock_valid(uint32_t i, uint32_t word_b)
{
#if ODJI_G3_1600_NEW_LAYOUT
    uint32_t fixed = (i == 3u) ? 0x001e0828u : 0x001e082du;
    return (word_b & 0x00ffffffu) == fixed;
#else
    (void)i;
    return (word_b & 0xffffff00u) == 0x06121e00u;
#endif
}

static inline int odji_gain_b_tables_stock_valid(const uint32_t word_b[ODJI_G3_GAIN_TABLE_COUNT])
{
    for (uint32_t i = 0u; i < ODJI_G3_GAIN_TABLE_COUNT; i++) {
        if (!odji_gain_b_stock_valid(i, word_b[i])) return 0;
    }
    return 1;
}

/* Validate the DC-correction control words.  On the new variants the 16
 * records cover 4 antennas x 4 bandwidths; records 4..7 stock value is
 * 0x01000001, the others 0x01000100.  Slow tracking clears the quick bit. */
static inline int odji_dc_words_valid(const uint32_t dc[ODJI_G3_DC_WORD_COUNT])
{
    for (uint32_t i = 0u; i < ODJI_G3_DC_WORD_COUNT; i++) {
#if ODJI_G3_1600_NEW_LAYOUT
        uint32_t stock = (i >= 4u && i < 8u) ? ODJI_G3_DC_STOCK_ALT : ODJI_G3_DC_STOCK;
        if (dc[i] != stock && dc[i] != ODJI_G3_DC_SLOW) return 0;
#else
        if (dc[i] != ODJI_G3_DC_STOCK && dc[i] != ODJI_G3_DC_SLOW) return 0;
#endif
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
    return (orig_b & ~ODJI_G3_GAIN_B_MASK) |
           ((uint32_t)gain_db << ODJI_G3_GAIN_B_SHIFT);
}

#endif /* ODJI_SEARCH_HOLD_PROTO_H */
