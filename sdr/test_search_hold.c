/* Host test for search_hold_proto.h — G3 search-hold, gain-table and DC guards. */
#include <stdio.h>
#include "search_hold_proto.h"

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

int main(void)
{
    /* Stock and patched L1C2 hold words for the selected target layout. */
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_STOCK) == 1,
          "stock hold words valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "stock hold not active");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_PATCH, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "patched hold words valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_PATCH, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "patched hold active");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "transitional clamp-only valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_PATCH) == 0,
          "transitional clamp-only not active");

    /* N3 fw 0900, G3 wm1695, and half-corrupted layouts must be refused */
    CHECK(odji_hold_words_valid(0x21062001u, 0x71aaf204u) == 0, "N3 0900 rejected");
    CHECK(odji_hold_words_valid(0x00000000u, 0x00000000u) == 0, "G3 wm1695 zeros rejected");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, 0x00000000u) == 0, "bad clamp rejected");
    CHECK(odji_hold_words_valid(0xdeadbeefu, ODJI_G3_ANT_CLAMP_STOCK) == 0, "bad branch rejected");
#if ODJI_G3_1600_NEW_LAYOUT
    CHECK(odji_hold_words_valid(0xe027e146u, 0xfe1ff7fbu) == 0,
          "za530_pro hold words rejected on new layout");
#elif ODJI_G3_WM1695_LAYOUT
    CHECK(ODJI_G3_HOLD_BRANCH_ADDR == 0x731a1522u, "wm1695 hold case2 address");
    CHECK(ODJI_G3_HOLD_BRANCH2_ADDR == 0x731a15bau, "wm1695 hold case3 address");
    CHECK(ODJI_G3_ANT_CLAMP_ADDR == 0x731a7624u, "wm1695 clamp address");
    CHECK(ODJI_G3_HOLD_BRANCH16 == 1, "wm1695 hold branches are 16-bit");
    CHECK(ODJI_G3_GAIN_TABLE_BASE == 0x71282d18u, "wm1695 gain table base");
    CHECK(ODJI_G3_GAIN_TABLE_STRIDE == 0x124u, "wm1695 gain stride");
    CHECK(ODJI_G3_GAIN_EXTRA_WORD == 1, "wm1695 gain extra word");
    CHECK(ODJI_G3_DC_WORD_BASE == 0x733c3b28u, "wm1695 DC base");
    CHECK(ODJI_G3_DC_WORD_COUNT == 16u, "wm1695 DC count");
    CHECK(ODJI_G3_DC_WORD_UNALIGNED == 0, "wm1695 DC is 4-byte aligned");
    CHECK(odji_hold_words_valid(0xe02de140u, 0xfb6af7fdu) == 0,
          "new 1600 hold words rejected on wm1695 layout");
    CHECK(odji_hold_branch2_valid(ODJI_G3_HOLD_BRANCH2_STOCK) == 1,
          "wm1695 branch2 stock valid");
    CHECK(odji_hold_branch2_valid(ODJI_G3_HOLD_BRANCH2_PATCH) == 1,
          "wm1695 branch2 patch valid");
    CHECK(odji_hold_branch2_valid(0x0000u) == 0, "wm1695 bad branch2 rejected");
    CHECK(odji_hold_layout_valid(ODJI_G3_HOLD_BRANCH_STOCK,
                                 ODJI_G3_HOLD_BRANCH2_STOCK,
                                 ODJI_G3_ANT_CLAMP_STOCK) == 1,
          "wm1695 full stock layout valid");
    CHECK(odji_hold_layout_valid(ODJI_G3_HOLD_BRANCH_STOCK,
                                 0x1234u,
                                 ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "wm1695 full layout rejects bad branch2");
    CHECK(odji_hold_is_active_full(ODJI_G3_HOLD_BRANCH_PATCH,
                                   ODJI_G3_HOLD_BRANCH2_PATCH,
                                   ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "wm1695 full patch active");
    CHECK(odji_hold_is_active_full(ODJI_G3_HOLD_BRANCH_PATCH,
                                   ODJI_G3_HOLD_BRANCH2_STOCK,
                                   ODJI_G3_ANT_CLAMP_PATCH) == 0,
          "wm1695 half-patch not active");
#else
    CHECK(odji_hold_words_valid(0xe02de140u, 0xfb6af7fdu) == 0,
          "new 1600 hold words rejected on za530_pro layout");
#endif

    /* Gain-control tables validation and bit-field packing */
    uint32_t good_a[ODJI_G3_GAIN_TABLE_COUNT] = {
        ODJI_G3_GAIN_STOCK_A, ODJI_G3_GAIN_STOCK_A, ODJI_G3_GAIN_STOCK_A,
        ODJI_G3_GAIN_STOCK_A, ODJI_G3_GAIN_STOCK_A
    };
    uint32_t bad_a[ODJI_G3_GAIN_TABLE_COUNT] = { 0u, 1u, 0u, 0u, 0u };
    CHECK(odji_gain_tables_stock_valid(good_a) == 1, "5 stock gain tables valid");
    CHECK(odji_gain_tables_stock_valid(bad_a) == 0, "bad gain tables rejected");

#if ODJI_G3_1600_NEW_LAYOUT
    const uint32_t b_std = 0x2d1e082du, b_alt = 0x281e0828u;
    const uint32_t corrupt_mask = 0x00000001u;
#elif ODJI_G3_WM1695_LAYOUT
    const uint32_t b_std = 0x2d2d2d2du, b_alt = 0x2d2d2d2du;
    const uint32_t corrupt_mask = 0x00000100u;
#else
    const uint32_t b_std = 0x06121e2du, b_alt = 0x06121e28u;
    const uint32_t corrupt_mask = 0x01000000u;
#endif
    uint32_t good_b[ODJI_G3_GAIN_TABLE_COUNT];
    for (uint32_t i = 0u; i < ODJI_G3_GAIN_TABLE_COUNT; i++) {
        good_b[i] = (i == 3u) ? b_alt : b_std;
    }
    CHECK(odji_gain_b_tables_stock_valid(good_b) == 1, "5 stock gain b words valid");
    good_b[2] ^= corrupt_mask;
    CHECK(odji_gain_b_tables_stock_valid(good_b) == 0, "corrupt gain b word rejected");

#if ODJI_G3_WM1695_LAYOUT
    CHECK(odji_gain_extra_stock_valid(0u, 0x2d2d2d2du) == 1, "wm1695 gain extra stock valid");
    CHECK(odji_gain_extra_stock_valid(0u, 0x2c2c2c2cu) == 0, "wm1695 corrupt gain extra rejected");
    CHECK(odji_gain_pack_a(0x2d2d2d2du, 0x2cu) == 0x2c2c2c2cu, "wm1695 pack_a 44 dB");
    CHECK(odji_gain_pack_a(0x2d2d2d2du, 0x14u) == 0x14141414u, "wm1695 pack_a 20 dB");
    CHECK(odji_gain_pack_b(0x2d2d2d2du, 0x2cu) == 0x2c2c2c2cu, "wm1695 pack_b 44 dB");
    CHECK(odji_gain_pack_extra(0x2d2d2d2du, 0x2cu) == 0x2c2c2c2cu, "wm1695 pack_extra 44 dB");
#else
    CHECK(odji_gain_extra_stock_valid(0u, 0u) == 1, "no extra gain word on this layout");
    CHECK(odji_gain_pack_a(0x0aec1900u, 0x2cu) == 0x2c2c1900u, "pack_a 44 dB");
    CHECK(odji_gain_pack_a(0x0aec1900u, 0x14u) == 0x14141900u, "pack_a 20 dB");
#if ODJI_G3_1600_NEW_LAYOUT
    CHECK(odji_gain_pack_b(0x2d1e082du, 0x2cu) == 0x2c1e082du, "new pack_b std 44 dB");
    CHECK(odji_gain_pack_b(0x281e0828u, 0x2cu) == 0x2c1e0828u, "new pack_b tbl4 44 dB");
#else
    CHECK(odji_gain_pack_b(0x06121e2du, 0x2cu) == 0x06121e2cu, "pack_b std 44 dB");
    CHECK(odji_gain_pack_b(0x06121e28u, 0x2cu) == 0x06121e2cu, "pack_b tbl4 44 dB preserves top24");
#endif
#endif

    /* DC-correction words and dB range validation */
    uint32_t dc_stock[ODJI_G3_DC_WORD_COUNT];
    uint32_t dc_slow[ODJI_G3_DC_WORD_COUNT];
    uint32_t dc_bad[ODJI_G3_DC_WORD_COUNT];
    for (uint32_t i = 0u; i < ODJI_G3_DC_WORD_COUNT; i++) {
#if ODJI_G3_1600_NEW_LAYOUT
        dc_stock[i] = (i >= 4u && i < 8u) ? ODJI_G3_DC_STOCK_ALT : ODJI_G3_DC_STOCK;
#else
        dc_stock[i] = ODJI_G3_DC_STOCK;
#endif
        dc_slow[i] = ODJI_G3_DC_SLOW;
        dc_bad[i] = 0u;
    }
    CHECK(odji_dc_words_valid(dc_stock) == 1, "DC stock valid");
    CHECK(odji_dc_words_valid(dc_slow) == 1, "DC slow valid");
    CHECK(odji_dc_words_valid(dc_bad) == 0, "DC zeros rejected");
#if ODJI_G3_1600_NEW_LAYOUT
    dc_stock[4] = ODJI_G3_DC_STOCK;
    CHECK(odji_dc_words_valid(dc_stock) == 0, "new DC alternate stock mismatch rejected");
#elif ODJI_G3_WM1695_LAYOUT
    dc_stock[4] = ODJI_G3_DC_STOCK_ALT;
    CHECK(odji_dc_words_valid(dc_stock) == 1, "wm1695 active DC word accepted");
    dc_stock[4] = ODJI_G3_DC_STOCK;
    CHECK(odji_dc_words_valid(dc_stock) == 1, "wm1695 stock DC word accepted");
    dc_stock[4] = 0x01000102u;
    CHECK(odji_dc_words_valid(dc_stock) == 0, "wm1695 corrupt DC word rejected");
#endif

    CHECK(odji_gain_db_valid(0u) == 1, "0 dB (stock) valid");
    CHECK(odji_gain_db_valid(63u) == 1, "63 dB valid");
    CHECK(odji_gain_db_valid(64u) == 0, "64 dB rejected");

    if (fails) { printf("search_hold host test: %d FAIL\n", fails); return 1; }
    printf("search_hold host test: ALL PASS\n");
    return 0;
}
