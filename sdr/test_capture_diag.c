/*
 * test_capture_diag.c — host tests for CMD_IQ_CAPTURE response classification.
 * Build: gcc -O2 -Wall -Wextra test_capture_diag.c
 */
#include <stdio.h>
#include <string.h>
#include "capture_diag.h"

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); failures++; } \
} while (0)

int main(void)
{
    struct odji_capture_counts c;
    memset(&c, 0, sizeof(c));

    CHECK(odji_capture_expected_len(0u) == 0x00078000u, "default length");
    CHECK(odji_capture_expected_len(0x0003c000u) == 0x0003c000u, "preserve 2 ms");
    CHECK(odji_capture_expected_len(0x000f0000u) == 0x000f0000u, "preserve 8 ms");
    CHECK(odji_capture_expected_len(0x001e0000u) == 0x001e0000u, "preserve 16 ms");
    CHECK(odji_capture_expected_len(0x00200000u) == 0x001e8000u, "clamp to hook max");
    CHECK(odji_capture_expected_len(0x000f0004u) == 0x000f0000u, "round down to 8-byte pairs");
    CHECK(odji_capture_expected_len(1u) == 0u, "1 byte rounds to zero");
    CHECK(odji_capture_expected_len(7u) == 0u, "7 bytes rounds to zero");

    CHECK(odji_capture_classify(5u, 0x001e0000u, 0u) == ODJI_CAPTURE_EMPTY,
          "empty reply is valid EMPTY");
    CHECK(odji_capture_classify(5u, 0x001e0000u, 8u) == ODJI_CAPTURE_SHORT,
          "8-byte reply is SHORT");
    CHECK(odji_capture_classify(5u, 0x001e0000u, 0x001dfff8u) == ODJI_CAPTURE_SHORT,
          "short-by-8 reply is SHORT");
    CHECK(odji_capture_classify(5u, 0x001e0000u, 0x001e0000u) == ODJI_CAPTURE_OK,
          "exact reply is OK");
    CHECK(odji_capture_classify(5u, 0x001e0000u, 0x001e0008u) == ODJI_CAPTURE_INVALID,
          "overlong reply is invalid");
    CHECK(odji_capture_classify(5u, 0u, 0x00078000u) == ODJI_CAPTURE_OK,
          "a1=0 uses hook default len");
    CHECK(odji_capture_classify(5u, 0x00200000u, 0x001e8000u) == ODJI_CAPTURE_OK,
          "a1>max uses clamped expected len");
    CHECK(odji_capture_classify(5u, 0x000f0004u, 0x000f0000u) == ODJI_CAPTURE_OK,
          "unaligned a1 expected rounded");
    CHECK(odji_capture_classify(5u, 1u, 0u) == ODJI_CAPTURE_INVALID,
          "zero expected length is invalid");
    CHECK(odji_capture_classify(5u, 7u, 0u) == ODJI_CAPTURE_INVALID,
          "sub-8-byte request invalid");

    for (uint32_t cmd = 0u; cmd < 32u; cmd++) {
        if (cmd == 5u) continue;
        CHECK(odji_capture_classify(cmd, 0x001e0000u, 0u) == ODJI_CAPTURE_IGNORED,
              "non-capture command ignored even for empty reply");
        CHECK(odji_capture_classify(cmd, 0x001e0000u, 0x001e0000u) == ODJI_CAPTURE_IGNORED,
              "non-capture command ignored for full reply");
    }

    odji_capture_account(&c, 5u, 0x001e0000u, 0u);
    odji_capture_account(&c, 5u, 0x001e0000u, 0x001dfff8u);
    odji_capture_account(&c, 5u, 0x001e0000u, 0x001e0000u);
    odji_capture_account(&c, 5u, 0x001e0000u, 0x001e0008u);
    odji_capture_account(&c, 5u, 1u, 0u);
    odji_capture_account(&c, 12u, 0x001e0000u, 0u);
    odji_capture_account(&c, 13u, 0x00180000u, 0u);
    odji_capture_account(&c, 15u, 0x000c0000u, 0u);
    odji_capture_account(&c, 20u, 0x00080000u, 0u);
    odji_capture_account((struct odji_capture_counts *)0, 5u, 0x001e0000u, 0u);

    CHECK(c.empty == 1u && c.short_len == 1u && c.ok == 1u, "accounting totals");
    CHECK(c.empty + c.short_len + c.ok == 3u, "invalid/ignored not counted");
    if (failures) {
        printf("capture_diag tests: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("capture_diag tests: all checks passed\n");
    return 0;
}
