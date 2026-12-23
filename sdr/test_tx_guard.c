/*
 * test_tx_guard.c — host unit test for the shared Sparrow2 write guard.
 * Build: gcc -O2 -Wall -Wextra test_tx_guard.c
 */
#include <stdio.h>
#include <stdint.h>
#include "s2_write_guard.h"

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); failures++; } \
} while (0)

int main(void)
{
    /* Every word in the CP/TX core release window is refused; neighbors pass. */
    CHECK(odji_is_write_forbidden(0x5001314fu) == 0, "below CP/TX release allowed");
    for (uint32_t a = ODJI_CP_TX_RELEASE_FIRST; a < ODJI_CP_TX_RELEASE_END; a += 4u) {
        CHECK(odji_is_write_forbidden(a) == 1, "CP/TX release word refused");
        CHECK(odji_is_write_forbidden(a + 1u) == 1, "CP/TX release byte range refused");
    }
    CHECK(odji_is_write_forbidden(0x5001315fu) == 1, "last release register refused");
    CHECK(odji_is_write_forbidden(ODJI_CP_TX_RELEASE_END) == 0, "first address after release allowed");

    /* TXDFE is writable in every hook target. */
    CHECK(odji_is_write_forbidden(ODJI_TXDFE_FIRST) == 0, "TXDFE base writable");
    CHECK(odji_is_write_forbidden(0x52080014u) == 0, "TXDFE IRQ mask writable");
    CHECK(odji_is_write_forbidden(0x5208001cu) == 0, "TXDFE status writable");
    CHECK(odji_is_write_forbidden(0x52081064u) == 0, "TX DMA trigger writable");
    CHECK(odji_is_write_forbidden(0x52090000u) == 0, "TXDFE upper window writable");
    CHECK(odji_is_write_forbidden(ODJI_TXDFE_LAST) == 0, "TXDFE last byte writable");

    CHECK(odji_is_write_forbidden(0x5207fffcU) == 0, "outside TXDFE allowed");
    CHECK(odji_is_write_forbidden(0x520a0000u) == 0, "above TXDFE allowed");
    CHECK(odji_is_write_forbidden(0xffffffffu) == 0, "high address allowed by this predicate");

    if (failures) {
        printf("tx_guard tests: %d FAILURE(S)\n", failures);
        return 1;
    }
    printf("tx_guard tests: all checks passed\n");
    return 0;
}
