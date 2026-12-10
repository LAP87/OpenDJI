/* Host test for search_hold_proto.h — G3 za530_pro search-hold and gain-table guards. */
#include <stdio.h>
#include "search_hold_proto.h"

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

int main(void)
{
    /* G3 za530_pro stock and patched states */
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_STOCK) == 1,
          "za530 stock valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "za530 stock not active");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_PATCH, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "za530 patched valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_PATCH, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "za530 patched active");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "za530 transitional clamp-only valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_PATCH) == 0,
          "za530 transitional clamp-only not active");

    /* N3 fw 0900, G3 wm1695, and half-corrupted layouts must be refused */
    CHECK(odji_hold_words_valid(0x21062001u, 0x71aaf204u) == 0, "N3 0900 rejected");
    CHECK(odji_hold_words_valid(0x00000000u, 0x00000000u) == 0, "G3 wm1695 zeros rejected");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, 0x00000000u) == 0, "bad clamp rejected");
    CHECK(odji_hold_words_valid(0xdeadbeefu, ODJI_G3_ANT_CLAMP_STOCK) == 0, "bad branch rejected");

    /* Gain-control tables validation and bit-field packing */
    uint32_t good_a[ODJI_G3_GAIN_TABLE_COUNT] = {
        ODJI_G3_GAIN_STOCK_A, ODJI_G3_GAIN_STOCK_A, ODJI_G3_GAIN_STOCK_A,
        ODJI_G3_GAIN_STOCK_A, ODJI_G3_GAIN_STOCK_A
    };
    uint32_t wm_a[ODJI_G3_GAIN_TABLE_COUNT] = { 0u, 1u, 0u, 0u, 0u };
    CHECK(odji_gain_tables_stock_valid(good_a) == 1, "5 stock gain tables valid");
    CHECK(odji_gain_tables_stock_valid(wm_a) == 0, "wm1695 gain tables rejected");

    CHECK(odji_gain_pack_a(0x0aec1900u, 0x2cu) == 0x2c2c1900u, "pack_a 44 dB");
    CHECK(odji_gain_pack_a(0x0aec1900u, 0x14u) == 0x14141900u, "pack_a 20 dB");
    CHECK(odji_gain_pack_b(0x06121e2du, 0x2cu) == 0x06121e2cu, "pack_b std 44 dB");
    CHECK(odji_gain_pack_b(0x06121e28u, 0x2cu) == 0x06121e2cu, "pack_b tbl4 44 dB preserves top24");

    /* DC-correction words and dB range validation */
    uint32_t dc_stock[ODJI_G3_DC_WORD_COUNT] = {
        ODJI_G3_DC_STOCK, ODJI_G3_DC_STOCK, ODJI_G3_DC_STOCK, ODJI_G3_DC_STOCK,
        ODJI_G3_DC_STOCK, ODJI_G3_DC_STOCK, ODJI_G3_DC_STOCK, ODJI_G3_DC_STOCK
    };
    uint32_t dc_slow[ODJI_G3_DC_WORD_COUNT] = {
        ODJI_G3_DC_SLOW, ODJI_G3_DC_SLOW, ODJI_G3_DC_SLOW, ODJI_G3_DC_SLOW,
        ODJI_G3_DC_SLOW, ODJI_G3_DC_SLOW, ODJI_G3_DC_SLOW, ODJI_G3_DC_SLOW
    };
    uint32_t dc_bad[ODJI_G3_DC_WORD_COUNT] = { 0u };
    CHECK(odji_dc_words_valid(dc_stock) == 1, "DC stock valid");
    CHECK(odji_dc_words_valid(dc_slow) == 1, "DC slow valid");
    CHECK(odji_dc_words_valid(dc_bad) == 0, "DC zeros rejected");

    CHECK(odji_gain_db_valid(0u) == 1, "0 dB (stock) valid");
    CHECK(odji_gain_db_valid(63u) == 1, "63 dB valid");
    CHECK(odji_gain_db_valid(64u) == 0, "64 dB rejected");

    if (fails) { printf("search_hold host test: %d FAIL\n", fails); return 1; }
    printf("search_hold host test: ALL PASS\n");
    return 0;
}
