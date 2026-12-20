# Sparrow2 mask-ROM analysis — raw Ghidra output

Source material behind [Sparrow2 report](../../../sdr/sparrow2-maskrom-and-bootrom.md).

- [`FINDINGS.md`](FINDINGS.md) — the analysis write-up as produced
- `findings.txt` — every string/literal reference with the surrounding decompiled C
- `callees.txt` — decompiled key/AES/efuse callees
- `functions.csv` — function list with addresses and sizes (414 functions)
- `decompiled/` — one file per function (`0x<addr>_FUN_<addr>.c`); **all 414**
  function bodies were exported 2026-12-20 from the read-only `g3_1400__lk_BLLK`
  Ghidra project and every normalized body hash matches the 414-row LK index CSV
  (0 failures, 0 empty bodies).

Target: `g3-lk.bin`, flat binary at base `0x61100000`, `ARM:LE:32:v7`
(Cortex-M7, Thumb-2), Ghidra 12.2 headless.

Older `ddd-*` bootloader LK exports (2026-12-20): all seven existing
`ddd-0029`/`0100`/`0200`/`0300`/`0900`/`1000`/`1300` bootloader LK projects were
also exported from their read-only Ghidra projects — **2,885/2,885 bodies**,
0 empty/failures, every normalized hash matching its `p5_variants` index CSV
(per-project rows in [`older-ddd-summary.csv`](older-ddd-summary.csv)). The
bodies are preserved outside the repository at
`/home/lenny/.opendji-safe/g3-gap-2026-12-20/lk-bodies/older-ddd/`. They form
three distinct release sets (`0029`=`0100`=`0200` 410 functions; `0300` 413;
`0900`=`1000`=`1300` 414); union 1,113 unique bodies, only 7 shared by all seven.
