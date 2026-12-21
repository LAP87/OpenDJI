# G3 CEVA-X DSP boundary-width v2 and B3C8 operand fields (2026-12-20)

**Evidence:** STATIC (offline record-aware parsing of the ten primary G3
`dsp_BLLK` type-1 code segments plus the three new 1600 payloads in §4; no
device access). This is the follow-up to
[`g3-motif-encodings.md`](g3-motif-encodings.md): it refines the `bits15:14=11`
boundary rule, absorbs extension cells into their owner instructions, solves
the B3C8 second-cell register partition, and reports the resulting primary
traversal upper bound. Local scripts/results are preserved at
`/home/lenny/.opendji-safe/g3-dsp-2026-12-20/motif-encodings-v2/`.

**Heuristic warning:** only SDK-recognized lengths and the 1-cell/2-cell
(`top2<=1`/`top2==2`) widths are SDK-verified. The `bits15:14=11` rule below
(especially the plain 2-cell default) is a boundary heuristic, not proof of
every instruction width; primary-v2 figures are an upper bound and do not
replace the SDK-baseline/width-aware tables in
[`g3-segmentation.md`](g3-segmentation.md).

## 1. Refined boundary-width parser (ten variants)

Rule implemented in the local `g3parse_v2.py` / `analyze_boundary_v2.py`
(originals untouched):

1. SDK-recognized (`cevax.decode`) instruction length is always used verbatim.
2. `0x3Dxx` = 1-cell packet header; its body cells are parsed as ordinary
   instructions (header grammar from `g3-motif-encodings.md`).
3. Unknown `top2<=1` = 1 cell; unknown `top2==2` = 2 cells.
4. Unknown `F8xx`/`F9xx` = 4 cells.
5. Remaining unknown `top2==3`: **3 cells** if the third cell is extension-like
   (`0x38xx`–`0x3Bxx` or `0x3Exx`–`0x3Fxx`), otherwise **2 cells**.

### Validation

| Metric | Result |
|---|---:|
| Coalesced type-1 segments / cells | 20 / 845,744 |
| Parsed entries (rec / ctrl / unk1 / unk2 / unk3 / unk4) | 443,761 (162,656 / 15,469 / 49,908 / 172,880 / 36,167 / 6,681) |
| Exact tiling of every segment | **10/10 variants**, 845,744/845,744 cells |
| Truncation / edge notes | **0** |
| `0x3Dxx` headers landing on parsed body end | **15,469/15,469** |
| `0x3Dxx` crossing-code matches / header overruns | **15,469/15,469** / 0 |
| Boundary-recognized starts also recognized by linear sweep | **162,346/162,656 (99.81%)** |
| Boundary-recognized starts not in linear recognized starts | 310; all 310 lie inside linear-recognized multi-cell entries |
| Linear-recognized starts (203,934) inside boundary unknown spans | **41,588** (spurious decodes on operands) |

Top2=3 decisions: F8/F9 4-cell n=6,681 (chosen `lin_hit` 2,159); ext-like
3-cell n=36,167 (chosen `lin_hit` 12,749; alternative 2-cell `lin_hit` **0**);
plain-2 default n=85,354 (chosen `lin_hit` 10,150; alt3 15,776 is inflated
because 15,768 alt3 landings hit an existing boundary start/operand). Plain=2
is the unproven heuristic part. Boundary-aligned recognized top2=3 by length:
4,112 2-cell / 644 3-cell / 39,124 4-cell; unknown top2=3: 85,354 2-cell /
36,167 3-cell / 6,681 4-cell.

### Extension absorption

40,870 raw extension-like cells: 1,922 boundary starts, 37,442 operands inside
unknown entries (36,167 as 3-cell third cells + 1,275 other), 1,506 operands
inside SDK-recognized entries; **37,414 standalone linear `.cells` starts are
absorbed into unknown owners**. 224/285 extension-like values are
extension-only (no boundary start), e.g. `3BFE` 4,162, `3BFF` 2,825, `3800`
2,773, `3BFD` 1,876, `3BFB` 1,473, `381F` 1,148, `3820` 820. Full value table:
[`data/g3-dsp-boundary-v2-extension-absorption.csv`](data/g3-dsp-boundary-v2-extension-absorption.csv).

### Unknown-run effect (ten variants)

| Metric | Linear `.cells` | Boundary v2 unknown entries |
|---|---:|---:|
| Total runs | 112,427 | **86,768 (-22.8%)** |
| Length-1 runs | 31,203 | 39,409 |
| Multi-entry runs | 81,224 | 47,359 |
| Unknown run cells | 502,554 | 530,893 (+5.6%) |
| Max run length | 1,790 | 3,900 (1,720 entries) |

Boundary run cells rise because 43,814 cells that the linear 1-cell stepping
mis-recognized as SDK instructions lie inside boundary unknown spans, while
15,469 `3Dxx` header cells become solved `ctrl`. Of the current linear top-150
rows, 15 are extension-like-only (3,316 occurrences); 12 vanish completely and
`3BFC`/`3801`/`3802` collapse. In total 98/150 linear top rows vanish under
boundary run patterns (short/single-cell patterns merge into full unknown
instructions); 51 linear patterns remain and 99 boundary rows are new.
Boundary top patterns: `8737 E01E` 1,381, `3C81` 1,144, `873A 49E6` 936,
`F800 0000 F800 0004` 620, `8FEA 0100` 482, `C9D2 0000 3820` 320, `0801` 212,
`CFEA 0100` 208, `BFF5 8600 8737 E01E` 204, `873A 69E6` 204. Full tables:
[`data/g3-dsp-boundary-v2-unknown-runs.csv`](data/g3-dsp-boundary-v2-unknown-runs.csv),
[`data/g3-dsp-boundary-v2-linear-top150-compare.csv`](data/g3-dsp-boundary-v2-linear-top150-compare.csv),
[`data/g3-dsp-boundary-v2-per-variant.csv`](data/g3-dsp-boundary-v2-per-variant.csv).

### Conflict caveats

Ten of the 13 extension-like values with boundary starts are dual-role (also
used as 3-cell third cells), affecting 10,752 absorbed decisions: `3801`
(50 standalone vs 5,077 absorbed), `3BFC` 40/2,346, `3E01` 790/984, `3802`
20/1,315, `3E03` 290/450, `3E02` 224/440, `3E04` 358/60, `3E05` 60/60, `38F0`
10/10, `3E06` 10/10. Thus the extension-like range can over-absorb a genuine
following instruction after an unknown 2-cell top2=3 instruction. Changing
plain top2=3 widths to 3 cells breaks `3Dxx` header alignment (1,533 vs 1,569
headers in `1400`); making ext-like cells 2-cell fragments 37k operands into
standalone unknown entries. The current grouping is best-supported but
individual boundaries remain heuristic.

## 2. B3C8 second-cell register partition (4,152 occurrences)

All 4,152 parsed B3C8 starts across ten variants (2,941 in 7 unique main-code
hashes; 345 distinct second cells) use a **2+4+2+3+5 = 16-bit field
partition**:

| Cell bits | Field | Status |
|---|---|---|
| 15:14 | `src_bank` 0..3 (X1622 a/b/c/d bank) | external X1622 hint; all four banks observed (a 2,810, c 904, b 354, d 84) |
| 13:10 | `src_index` 0..15 | external X1622 hint; index 12 never observed (0/4,152) |
| 9:8 | `regB` class (r/g/modu/s) | **high confidence G3 empirical** |
| 7:5 | `regB` index low 3 bits: `regB_code=(bits9:8<<3)\|bits7:5` | **high confidence G3 empirical** |
| 4:0 | `regA` 5-bit VU register code | **high confidence G3 empirical** |

Both `regA` and `regB` take 23 distinct codes each, all valid G3 `VU_REGS`
codes (r0–7, g1–7, s0–3; regA also has modu0/1/3+`sp`, regB has modu0–3 without
`sp`).

**Positive evidence:** a preceding `SC.mov aX,VUreg` at parsed entry prev-2
matches the encoded operands: all ten variants 1,833 rows -> regA match 947
(51.7%), regB 752 (41.0%), **either 1,699 (92.7%)**, both 0; shuffle expected
309.1, z 90.6. Unique main-code subset 1,304 rows -> either 1,210 (92.8%),
z 80.3. Where prev-2 low5 matched the regB index, bits9:8 matched the setup
class 534/546 (97.8%). Sibling contrast: B3C9/B3CB/B3C0 match setup low5
96.6%/94.8%/94.5% with regB 0%/3.5%/0%, so B3C8 specifically carries two VU
register operands. Negative results: no literal correlation (0/748 low8
matches); no predicate field (all 16 bits allocated). `LS1.st{b}` mnemonic and
`a0h..d15h` source names remain external X1622 hints only. Model:
[`data/g3-dsp-b3c8-second-cell-model-v2.csv`](data/g3-dsp-b3c8-second-cell-model-v2.csv).

## 3. Primary traversal v2 delta (heuristic upper bound)

Applying the refined boundary parser and consuming all unknown spans as
width-resolved instructions changes the traversal from SDK/width-aware
barriers to complete paths:

| Metric | Original (§3, width-aware) | v2 boundary heuristic |
|---|---:|---:|
| `wv` complete / partial / entry-undecodable / other | 198 / 2,532 / 721 / 50 | **3,451 / 0 / 0 / 50** |
| `wv` decoded instructions / opaque cells | 11,584 / 8,853 | 165,326 / 522,882 |
| `wr` complete / partial / undecodable / other | 823 / 2,552 / 76 / 50 | 3,451 / 0 / 0 / 50 |
| `wr` decoded instructions | 48,084 | 165,326 |
| `wr` resync steps / skipped cells | 9,165 / 18,201 | 0 / 0 |
| `wr` calls / returns | 5,594 / 1,241 | 17,460 / 3,491 |

`wv == wr` under v2 (no barriers remain); the 50 non-complete entries are the
50 vector self-branch/loop primaries (`no_return_unconditional_flow`). This is
a large upper bound driven by heuristic wide-width consumption, **not** proof
of exact function bodies; SDK-baseline 93 entry-undecodable / width-aware 74
entry-undecodable figures in `g3-segmentation.md` remain the verified-width
reference. Per-variant delta table:
[`data/g3-dsp-primary-v2-delta.csv`](data/g3-dsp-primary-v2-delta.csv).

## 4. G3 `01.00.16.00` new DSP payloads (added 2026-12-20)

The same boundary-v2 parser and primary-v2 traversal were run offline on the
three new 1600 DSP record containers (`universal`, `wa030`, `wa530`); their
metrics are kept separate from the ten-variant totals above and from the
original `data/g3-dsp-boundary-v2-per-variant.csv` / `g3-dsp-primary-v2-delta.csv`
tables. **Heuristic caveat unchanged:** only SDK-recognized lengths and verified
`top2<=2` widths are SDK-grounded; the `top2=11` rule remains a heuristic and
these primary counts are upper bounds, not verified function bodies.

| Payload | Code cells | Boundary entries (rec / 3Dxx ctrl / unk) | Exact tiling / edge notes | 3Dxx headers body-end / crossing | Linear unknown runs / cells | Boundary unknown runs / entries / cells | Newly absorbed ext cells |
|---|---:|---|---:|---|---:|---:|---:|
| `universal` | 87,184 | 45,758 (16,454 / 1,694 / 27,610) | 2/2 segments ✓ / 0 | 1,694/1,694 ✓ / 1,694/1,694 ✓ | 11,590 / 51,979 | 8,951 / 27,610 / 54,884 | 3,833 |
| `wa030` | 87,184 | 45,758 (16,454 / 1,694 / 27,610) | 2/2 segments ✓ / 0 | 1,694/1,694 ✓ / 1,694/1,694 ✓ | 11,590 / 51,979 | 8,951 / 27,610 / 54,884 | 3,833 |
| `wa530` | 87,056 | 45,682 (16,434 / 1,685 / 27,563) | 2/2 segments ✓ / 0 | 1,685/1,685 ✓ / 1,685/1,685 ✓ | 11,565 / 51,892 | 8,932 / 27,563 / 54,794 | 3,829 |

| Payload | In-code primaries / vector stubs | Targeted rec / unk | Bit-14 resolved / undecodable | `wv` = `wr` complete/partial/undecodable/other | Decoded insns | Opaque insns / cells | `wr` calls / returns |
|---|---:|---|---:|---|---:|---:|---:|
| `universal` | 364 / 5 | 257 / 107 | 11 / 96 | 359 / 0 / 0 / 5 | 17,242 | 28,973 / 55,937 | 1,941 / 362 |
| `wa030` | 364 / 5 | 257 / 107 | 11 / 96 | 359 / 0 / 0 / 5 | 17,242 | 28,973 / 55,937 | 1,941 / 362 |
| `wa530` | 363 / 5 | 255 / 108 | 11 / 97 | 358 / 0 / 0 / 5 | 17,278 | 29,126 / 56,205 | 1,951 / 361 |

- `universal` and `wa030` are the same main code/loader and differ by one
  type-2 data byte at logical `0x549C`; their identical analysis rows are
  expected. `wa530` has distinct main code and one fewer in-code primary.
- These primary figures use the in-code primary definition (out-of-code primary
  candidates excluded, matching the `361` G3 `1400` baseline). The wider
  record-analysis `primary_call_or_vector` field also counts 28/28/28
  out-of-code primary candidates (392 / 392 / 391), as tabulated in
  `g3-dsp-1600-record-analysis.csv`.
- The 5 `other` bodies per variant are the 5 self-branch vector stubs
  (`no_return_unconditional_flow`); the width rule has 0 violations on
  14,736/14,736/14,707 one-cell and 1,408/1,408/1,408 two-cell SDK entries.
- Data:
  [`data/g3-dsp-1600-boundary-v2.csv`](data/g3-dsp-1600-boundary-v2.csv),
  [`data/g3-dsp-1600-primary-v2.csv`](data/g3-dsp-1600-primary-v2.csv); loader
  hash correction and variant relation are also recorded in
  [`../firmware/zv902-1600-radio.md`](../firmware/zv902-1600-radio.md) §3 and
  [`g3-segmentation.md`](g3-segmentation.md) §7.
