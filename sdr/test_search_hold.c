/* Host test for search_hold_proto.h — G3/N3 search-hold and gain/DC guards. */
#include <stdio.h>
#include "search_hold_proto.h"

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); fails++; } } while (0)

int main(void)
{
#if defined(TARGET_N3_0900)
    /* N3 fw 01.00.0900 dual-word search-hold and older L1C2/DTCM layout */
    CHECK(ODJI_G3_HOLD_TWO_WORDS == 1, "N3 0900 is a two-word hold target");
    CHECK(ODJI_G3_HOLD_BRANCH_ADDR == 0x73029d70u, "N3 0900 hold branch 1 addr");
    CHECK(ODJI_G3_HOLD_BRANCH_STOCK == 0x0f01f1bbu, "N3 0900 hold branch 1 stock");
    CHECK(ODJI_G3_HOLD_BRANCH_PATCH == 0xe06fe070u, "N3 0900 hold branch 1 patch");
    CHECK(ODJI_G3_HOLD_BRANCH2_ADDR == 0x73029de4u, "N3 0900 hold branch 2 addr");
    CHECK(ODJI_G3_HOLD_BRANCH2_STOCK == 0x20bae06du, "N3 0900 hold branch 2 stock");
    CHECK(ODJI_G3_HOLD_BRANCH2_PATCH == 0x20bae036u, "N3 0900 hold branch 2 patch");
    CHECK(ODJI_G3_ANT_CLAMP_ADDR == 0x73030650u, "N3 0900 clamp addr");
    CHECK(ODJI_G3_ANT_CLAMP_STOCK == 0xf8c6f7fau, "N3 0900 clamp stock");
    CHECK(ODJI_G3_ANT_CLAMP_PATCH == 0xbf004608u, "N3 0900 clamp patch");
    CHECK(ODJI_G3_GAIN_TABLE_BASE == 0x7127da2cu, "N3 0900 gain table base");
    CHECK(ODJI_G3_GAIN_TABLE_STRIDE == 0x13cu, "N3 0900 gain table stride");
    CHECK(ODJI_G3_DC_WORD_BASE == 0x731d1ba8u, "N3 0900 DC base");

    /* Both branch words and the clamp must be known before any write. */
    CHECK(odji_hold_words_valid3(ODJI_G3_HOLD_BRANCH_STOCK,
                                 ODJI_G3_HOLD_BRANCH2_STOCK,
                                 ODJI_G3_ANT_CLAMP_STOCK) == 1,
          "N3 0900 stock valid");
    CHECK(odji_hold_words_valid3(ODJI_G3_HOLD_BRANCH_PATCH,
                                 ODJI_G3_HOLD_BRANCH2_PATCH,
                                 ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "N3 0900 patched valid");
    CHECK(odji_hold_words_valid3(ODJI_G3_HOLD_BRANCH_STOCK,
                                 ODJI_G3_HOLD_BRANCH2_PATCH,
                                 ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "N3 0900 transitional valid");
    CHECK(odji_hold_words_valid3(0xdeadbeefu,
                                 ODJI_G3_HOLD_BRANCH2_STOCK,
                                 ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "N3 0900 bad branch 1 rejected");
    CHECK(odji_hold_words_valid3(ODJI_G3_HOLD_BRANCH_STOCK,
                                 0xdeadbeefu,
                                 ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "N3 0900 bad branch 2 rejected");
    CHECK(odji_hold_words_valid3(ODJI_G3_HOLD_BRANCH_STOCK,
                                 ODJI_G3_HOLD_BRANCH2_STOCK,
                                 0x00000000u) == 0,
          "N3 0900 bad clamp rejected");
    CHECK(odji_hold_words_valid3(0xe027e146u, 0x20bae06du,
                                 ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "N3 0900 G3 branch word rejected");

    CHECK(odji_hold_is_active3(ODJI_G3_HOLD_BRANCH_STOCK,
                               ODJI_G3_HOLD_BRANCH2_STOCK,
                               ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "N3 0900 stock not active");
    CHECK(odji_hold_is_active3(ODJI_G3_HOLD_BRANCH_PATCH,
                               ODJI_G3_HOLD_BRANCH2_PATCH,
                               ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "N3 0900 patched active");
    CHECK(odji_hold_is_active3(ODJI_G3_HOLD_BRANCH_STOCK,
                               ODJI_G3_HOLD_BRANCH2_PATCH,
                               ODJI_G3_ANT_CLAMP_PATCH) == 0,
          "N3 0900 partial branch not active");
    CHECK(odji_hold_is_active3(ODJI_G3_HOLD_BRANCH_PATCH,
                               ODJI_G3_HOLD_BRANCH2_PATCH,
                               ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "N3 0900 clamp-only not active");
    CHECK(odji_hold_branch_patched3(ODJI_G3_HOLD_BRANCH_PATCH,
                                    ODJI_G3_HOLD_BRANCH2_PATCH) == 1,
          "N3 0900 both branch words patched");
    CHECK(odji_hold_branch_patched3(ODJI_G3_HOLD_BRANCH_PATCH,
                                    ODJI_G3_HOLD_BRANCH2_STOCK) == 0,
          "N3 0900 one branch word not patched");
    /* The single-word compatibility API must not silently accept one word. */
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK,
                                ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "N3 0900 single-word API fails closed");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_PATCH,
                              ODJI_G3_ANT_CLAMP_PATCH) == 0,
          "N3 0900 single-word active fails closed");
#else
#if defined(TARGET_N3_1000)
    /* N3 fw 01.00.1000 relocated L1C2/DTCM layout */
    CHECK(ODJI_G3_HOLD_TWO_WORDS == 0, "N3 1000 is a single-word hold target");
    CHECK(ODJI_G3_HOLD_BRANCH_ADDR == 0x7302a6ecu, "N3 1000 hold branch addr");
    CHECK(ODJI_G3_ANT_CLAMP_ADDR == 0x7302f904u, "N3 1000 clamp addr");
    CHECK(ODJI_G3_GAIN_TABLE_BASE == 0x71276d58u, "N3 1000 gain table base");
    CHECK(ODJI_G3_DC_WORD_BASE == 0x7120e4d4u, "N3 1000 DC base");
#else
    /* G3 za530_pro layout remains the default */
    CHECK(ODJI_G3_HOLD_TWO_WORDS == 0, "G3 is a single-word hold target");
    CHECK(ODJI_G3_HOLD_BRANCH_ADDR == 0x7302a690u, "G3 hold branch addr");
    CHECK(ODJI_G3_ANT_CLAMP_ADDR == 0x7302f8a8u, "G3 clamp addr");
    CHECK(ODJI_G3_GAIN_TABLE_BASE == 0x71277468u, "G3 gain table base");
    CHECK(ODJI_G3_DC_WORD_BASE == 0x7120ebd4u, "G3 DC base");
#endif

    /* G3 za530_pro / N3 1000 stock and patched states */
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_STOCK) == 1,
          "za530 stock valid");
    CHECK(odji_hold_words_valid3(ODJI_G3_HOLD_BRANCH_STOCK, 0u,
                                 ODJI_G3_ANT_CLAMP_STOCK) == 1,
          "za530 word-3 stock valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "za530 stock not active");
    CHECK(odji_hold_is_active3(ODJI_G3_HOLD_BRANCH_STOCK, 0u,
                               ODJI_G3_ANT_CLAMP_STOCK) == 0,
          "za530 word-3 stock not active");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_PATCH, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "za530 patched valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_PATCH, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "za530 patched active");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_PATCH) == 1,
          "za530 transitional clamp-only valid");
    CHECK(odji_hold_is_active(ODJI_G3_HOLD_BRANCH_STOCK, ODJI_G3_ANT_CLAMP_PATCH) == 0,
          "za530 transitional clamp-only not active");
    CHECK(odji_hold_branch_patched3(ODJI_G3_HOLD_BRANCH_PATCH, 0u) == 1,
          "za530 branch patched");
    CHECK(odji_hold_branch_patched3(ODJI_G3_HOLD_BRANCH_STOCK, 0u) == 0,
          "za530 branch stock not patched");

    /* N3 fw 0900, G3 wm1695, and half-corrupted layouts must be refused */
    CHECK(odji_hold_words_valid(0x21062001u, 0x71aaf204u) == 0, "N3 0900 rejected");
    CHECK(odji_hold_words_valid3(0x21062001u, 0x71aaf204u, 0x00000000u) == 0,
          "N3 0900 triple rejected");
    CHECK(odji_hold_words_valid(0x00000000u, 0x00000000u) == 0, "G3 wm1695 zeros rejected");
    CHECK(odji_hold_words_valid(ODJI_G3_HOLD_BRANCH_STOCK, 0x00000000u) == 0, "bad clamp rejected");
    CHECK(odji_hold_words_valid(0xdeadbeefu, ODJI_G3_ANT_CLAMP_STOCK) == 0, "bad branch rejected");
#endif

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
    CHECK(odji_gain_pack_b(0x06121e28u, 0x14u) == 0x06121e14u, "pack_b 20 dB preserves top24");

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
#if defined(TARGET_N3_0900)
    CHECK(ODJI_G3_DC_STOCK == 0x01000100u, "N3 0900 DC stock word guard");
    CHECK(ODJI_G3_DC_SLOW == 0x00000100u, "N3 0900 DC slow word");
#endif

    CHECK(odji_gain_db_valid(0u) == 1, "0 dB (stock) valid");
    CHECK(odji_gain_db_valid(63u) == 1, "63 dB valid");
    CHECK(odji_gain_db_valid(64u) == 0, "64 dB rejected");

    if (fails) { printf("search_hold host test: %d FAIL\n", fails); return 1; }
    printf("search_hold host test: ALL PASS\n");
    return 0;
}
