/*
 * s2_write_guard.h — pure address predicate shared by the Sparrow2 AP hook and
 * its host tests.  No MMIO, no target conditionals.
 *
 * TXDFE (0x52080000..0x5209ffff) is writable in every default hook build so
 * both TX and RX paths are available.  The CP/TX core release window
 * (0x50013150..0x5001315f) stays refused because releasing the TX core from
 * under a running CP corrupts the die.  See findings/sdr/tx-path.md.
 */
#ifndef ODJI_S2_WRITE_GUARD_H
#define ODJI_S2_WRITE_GUARD_H

#include <stdint.h>

#define ODJI_TXDFE_FIRST          0x52080000u
#define ODJI_TXDFE_LAST           0x5209ffffu
#define ODJI_CP_TX_RELEASE_FIRST  0x50013150u
#define ODJI_CP_TX_RELEASE_END    0x50013160u

static inline int odji_is_write_forbidden(uint32_t addr)
{
    return addr >= ODJI_CP_TX_RELEASE_FIRST && addr < ODJI_CP_TX_RELEASE_END;
}

#endif /* ODJI_S2_WRITE_GUARD_H */
