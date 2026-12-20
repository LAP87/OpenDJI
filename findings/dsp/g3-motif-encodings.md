# G3 CEVA-X DSP motif encodings, `0x3Dxx` packet headers and wide-lead widths (2026-12-20)

**Evidence:** STATIC (offline parsing/decoding of the ten record-aware G3
`dsp_BLLK` type-1 code segments with the G3 CEVA-X SDK; no device access).
**SDK revision:** `E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm` commit `71dff17`.
**External hints:** the public X1622 TRACE32 corpus is cited only as an external
hint; X1622 is a different CEVA-X profile and its encodings disagree with G3 in
several places (e.g. `0x5C10`/`0x5C90` are `LS0.pop lr`/`LS0.push lr` in the G3
SDK, while X1622 lists `LS0.modr`; X1622 maps G3-proven `0x8738` store to
`LS0.ld{b}`). External rows are not adopted as G3 mnemonics.

This is the follow-up to [`g3-segmentation.md`](g3-segmentation.md) §§4–5. It
replaces three earlier assumptions: (1) `0x3Dxx` is a solved G3 packet header,
not an unresolved control word; (2) `F4xx`–`FBxx` is **not** a packet-control
range in G3—`F8xx`/`F9xx` are 4-cell prefix instructions and `F5xx`/`F6xx`/
`F7xx`/`FBxx` are ordinary 2/3-cell instructions; and (3) `4C0B` is never an
instruction start in G3 (operand/extension cell only). The 1-cell/2-cell
lead-width rule itself is unchanged and still has 0 violations on SDK forms.

Data tables: [`data/g3-dsp-motif-summary.csv`](data/g3-dsp-motif-summary.csv),
[`data/g3-dsp-3dxx-value-summary.csv`](data/g3-dsp-3dxx-value-summary.csv),
[`data/g3-dsp-8fea-second-cell-model.csv`](data/g3-dsp-8fea-second-cell-model.csv),
[`data/g3-dsp-f4fb-range-summary.csv`](data/g3-dsp-f4fb-range-summary.csv),
[`data/g3-dsp-wide-top2-3-summary.csv`](data/g3-dsp-wide-top2-3-summary.csv),
[`data/g3-dsp-4c0b-contexts.csv`](data/g3-dsp-4c0b-contexts.csv), and the
reclassified linear-run table
[`data/g3-dsp-unknown-runs.csv`](data/g3-dsp-unknown-runs.csv). The analysis
parser is `analyze_motif_encodings.py` and full occurrence dumps are preserved at
`/home/lenny/.opendji-safe/g3-dsp-2026-12-20/motif-encodings/`.

## 1. Motif summary (ten variants, record-aware type-1)

| Motif / family | Parsed starts (10 variants) | G3 `1400` starts | Width | Result |
|---|---:|---:|---:|---|
| `3Dxx` packet header | 15,469 headers | 1,569 | 1 header + body | Formula solved; 15,469/15,469 land on next parsed start |
| `8737` | 3,291 (`8737 E01E` 2,931) | 340 | 2 cells | Epilogue-like; 2,614/2,931 followed by `LS0.pop lr` |
| `873A` | 3,640 | 370 | 2 cells | Prologue-like; 1,822/3,640 immediately after `LS0.push lr` |
| `C73A` | 1,316 (630 2-cell / 686 3-cell) | 139 | 3/2 cells | Bit-14-set sibling of `873A` |
| `8FEA` | 2,313 | 236 | 2 cells | Operand model recovered and validated on all 2,313 |
| `CFEA` | 3,932 (3,703 2-cell / 229 3-cell) | 409 | ambiguous | Bit-14-set sibling of `8FEA`; relation open |
| `B3C8` | 4,152 | 509 | 2 cells | Candidate register/class fields; mnemonic external hint only |
| `3C81` | 1,674 | 168 | 1 cell | Strongly supported `SQ.modlci lci0-1` |
| `4C0B` | 0 (54 raw occurrences) | 0 (6 raw) | n/a | Operand/extension cell only; not an instruction |
| `F8xx`/`F9xx` | 4,840 in `1400` | 4,840 | 4 cells | Prefix instructions; not packet-control |
| `F5xx`/`F6xx`/`F7xx`/`FBxx` | 1,330 in `1400` | 1,330 | 2/3 cells | Ordinary instructions; not packet-control |

## 2. `0x3Dxx` packet header grammar (solved empirically)

For every parsed `0x3Dxx` header word:

- `low6 = header & 0x3F`;
- body cells `B = 2*(low6 & 7) + ((low6 >> 3) & 7) + 1`;
- total packet bytes `T = 2*(B + 1)` (1 header cell + `B` body cells);
- bits 7:6 are the 32-byte fetch-line crossing code: `00` if
  `(pc % 32) + T < 32`, `10` if `== 32`, `01` if `> 32` (`11` not observed).

Verification: **15,469 / 15,469** headers across the ten variants land exactly on
the predicted next parsed instruction start, and all crossing-code bits match
(`data/g3-dsp-3dxx-value-summary.csv`, 55 header values; body sizes 2..14 cells).
For `g3-1400-live`: 1,567 main + 2 loader headers; 22 raw `3Dxx` cells are
operands inside other instructions. Examples: `3D09` (low6=9) has `B=4` body
cells (`3D09 C9D2 ...` is a header + body, not a 2-cell instruction); `3D08`
has `B=2`; `3D0A` has `B=6`; `3D4B` has `B=8`. Full `1400` header dump is in
the local evidence directory (`g3-dsp-3dxx-g3-1400-live.csv`).

## 3. `F4xx`–`FBxx` reclassification (external packet-control label retired)

For `g3-1400-live` (main + loader): 7,060 raw cells in range, **6,170 parsed
starts** and 890 raw cells are operands/extension cells inside other
instructions. Breakdown (`data/g3-dsp-f4fb-range-summary.csv`):

| Sub-range | Parsed starts | Lengths | Notes |
|---|---:|---|---|
| `F5xx` | 105 | 103 2-cell, 2 3-cell | ordinary instructions |
| `F6xx` | 1,076 | 1,032 2-cell, 44 3-cell | ordinary instructions; e.g. `F6C0`, `F6CF` |
| `F7xx` | 126 | 126 2-cell | ordinary instructions; e.g. `F780` |
| `F8xx` | 4,804 | 4,155 SDK-recognized 4-cell + 649 unknown 4-cell | 4-cell prefix family (`F800`, `F802`, `F806`, `F8FF`, …) |
| `F9xx` | 36 | 36 unknown 4-cell | 4-cell prefix family (e.g. reset `F9CC FCA3 8731 8146`) |
| `FBxx` | 23 | 23 2-cell | ordinary instructions |
| `F4xx`/`FAxx` | 0 | — | absent at starts |

The X1622 "packet-control F4xx–FBxx" label is retired for G3. In
`data/g3-dsp-unknown-runs.csv`, `F800` is reclassified as a 4-cell prefix,
`F6C0` as ordinary 2/3-cell and `F780` as ordinary 2-cell; `3Dxx` rows are
annotated as solved header+body packets.

## 4. `8FEA` operand encoding (validated) and `CFEA`

All 2,313 `8FEA` occurrences use a second cell with:

- bits 13:12 = sub-op: `00` = clear (`clr`, 1,537), `01` = `mov #imm` (666),
  `10` = `clr{rnd}` (0 observed), `11` = `mov{u} #imm` (110);
- bits 11:8 = accumulator `a0..a15`;
- immediate = `((bits15:14) << 8) | bits7:0` (move forms; 82 distinct values
  observed);
- for the clear sub-ops the low byte is `0x00` in all 1,537 occurrences.

The bit split matches the external X1622 `A.L.clr aN` / `A.L.mov #imm,aN` /
`A.L.mov{u} #imm,aN` family rows exactly; since the G3 SDK has no `A.L` unit,
the G3 mnemonic spelling remains an external-family hint while the operand layout
is locally validated (`data/g3-dsp-8fea-second-cell-model.csv`, 112 second-cell
values). `CFEA` is the bit-14-set sibling (`CFEA & ~0x4000 == 8FEA`); it has
3,932 occurrences split by the boundary parser into 3,703 2-cell / 229 3-cell
with extension-like third cells (`CFEA 167F 3BF8`), and its exact relation to the
`8FEA` family remains open.

## 5. `8737` / `873A` structure and candidate operand fields

- `8737` has 3,291 parsed starts (2,931 `8737 E01E`, 19 distinct second cells).
  `8737 E01E` is followed by `LS0.pop lr` in **2,614 / 2,931 (89.2%)** and by
  `LS0.pop lr; SQ.ret` in 2,484; only 80 occur immediately after `LS0.push lr`.
  This is strong structural evidence for an epilogue restore/teardown operation.
- `873A` has 3,640 starts (21 second cells: `49E6` 1,577, `69E6` 358, `21E6` 339,
  …); **1,822 / 3,640** immediately follow `LS0.push lr` (plus 776 `C73A`
  bit-14-set siblings; `C73A` has 1,316 starts, 630 2-cell / 686 3-cell with
  third cells `3801..380E`), consistent with a prologue spill/save setup.
- Second-cell fields align with X1622 rows: `index = (c1 >> 10) & 7`,
  `file = (c1 >> 13) & 3` (X1622 names files `r`/`g`/`modu`/`s`; suffix `l` for
  8737 and `h` for 873A). For 8737, bit 15 splits format Q (`…1E`,
  X1622 `LS0.ld{b,u}` hint) from format P (`…E6/C6`, X1622 `LS0.ld{b}` hint).
  The exact G3 mnemonic/direction/offset fields are **not** proven because X1622
  differs from G3; they remain candidate encodings/hints.

## 6. `B3C8`, `3C81` and the `4C0B` negative result

- **`B3C8`**: 4,152 starts across ten variants (509 in `1400`), 2-cell, 345
  distinct second cells. X1622 alignment gives candidate fields: bits 13:10 =
  source register index, bit 15 = register class (`aN`/`cN` in X1622 naming),
  bits 9:8 + low byte = addressing/predicate/offset fields (unresolved); the
  `LS1.st{b}` mnemonic is an external hint only.
- **`3C81`**: 1,674 starts (168 in `1400`), 1-cell; 1,264/1,674 (75.5%) occur
  within 4 instructions after `SQ.mov aN,lci0` (`0x9E80`) and 900/1,674 (53.8%)
  within 4 instructions before `SQ.bkrep lci0` (`0x9C40`), usually bounded by
  nops. The SDK fixed sibling `3C84` (`SQ.modlci lci0<<1+1`) has zero
  occurrences in G3 type-1 code; X1622 exact `0x3C81 = SQ.modlci lci0-1`
  strongly supports **1-cell `SQ.modlci lci0-1`** (not silicon-executed here).
  Bonus exact 1-cell SQ opcodes match X1622 and G3 loop/return contexts:
  `3C3F/3C5F/3C7F = SQ.ret{ds1/2/4}`, `3CE0 = SQ.bkst`,
  `3CF0 = SQ.bkrest`, `3C1F = SQ.ret`, `3CA0 = SQ.nop`.
- **`4C0B`**: 54 raw occurrences across ten variants (6 in `1400`), **0 parsed
  instruction starts**. Every occurrence is an operand/extension cell owned by
  `E620` (10), `8538` (20), `8638` (20) or 3-cell `C738` (4; e.g.
  `C738 4C0B 3E08`). The X1622 16-bit hit `LS0.st{dw} a10,(r0)` is not a G3
  instruction lead (`data/g3-dsp-4c0b-contexts.csv`).

## 7. `bits15:14=11` widths and extension-only cells

`bits15:14=11` is a mixed class, not a single width:

- SDK-recognized across ten variants: 3,822 2-cell / 644 3-cell / 40,032 4-cell;
  in `g3-1400-live`: 416 2-cell, 65 3-cell, 4,155 4-cell.
- Unknown `top2=11` under the boundary-width parser in `g3-1400-live`:
  8,702 2-cell, 3,869 3-cell (all with a third cell in `0x38xx`–`0x3Bxx` or
  `0x3Exx`–`0x3Fxx`), 685 4-cell (all `F8xx`/`F9xx` prefixes).
- 2-cell `top2=11` includes bit-14-set/parallel forms (`CDCE`, `DE80`,
  `DA80/DAA0`, `F3B4`, `F3D8`, `F3E0`, `F3EC`, `FFF4/FFF5`, `C9E6`, …).
- 3-cell `top2=11` = opcode + operand + extension cell (recognized extensions
  `3808`, `38E0`, `38E4`, `3E00..3E03`; unknown examples `C72C/C728` +
  `3BFA..3BFF/3800`, `CDED D0FF 381F`, `C73A 49E6 3801..380E`,
  `F699 189E 380E`, `C9D2 0001 3808`).
- 4-cell `top2=11` = `F8xx`/`F9xx` prefix family.

Many cells that dominate the linear-sweep unknown-run table are
**extension-only cells**, with zero or near-zero parsed starts in `1400`:
`3BFE` (424 raw / 0 starts), `3BFC` (238/4), `3BFD` (193/0), `3BFF` (374/0),
`3BFA` (83/0), `3BFB` (152/0), `3801` (525/5), `3800` (295/0), `3802`
(135/2), `381F` (124/0), `3808` (89/0), `3820` (82/0). They are operands of
preceding wide instructions, not standalone instructions;
`data/g3-dsp-unknown-runs.csv` marks them `extension_only`, and
`data/g3-dsp-wide-top2-3-summary.csv` gives the per-variant split.

## 8. Follow-up: boundary-width v2 and B3C8 fields (2026-12-20)

A follow-up pass in [`g3-dsp-boundary-v2.md`](g3-dsp-boundary-v2.md) applies a
refined top2=11 boundary rule (SDK lengths exact; `0x3Dxx` header + body;
unknown `top2<=1` 1 cell, `top2==2` 2 cells, `F8xx`/`F9xx` 4 cells, remaining
`top2==3` 3 cells if third cell is extension-like `38xx–3Bxx`/`3Exx–3Fxx` else
2 cells). It tiles all ten segments exactly (845,744 cells, 0 truncation),
re-checks `0x3Dxx` body ends 15,469/15,469, absorbs 37,414 extension cells
into owners, reduces unknown runs 22.8% (112,427 -> 86,768), and solves the
B3C8 second-cell register partition (`src_bank` bits15:14, `src_index`
13:10, `regB` class 9:8 + index 7:5, `regA` 4:0; 92.7% match to preceding
`SC.mov aX,VUreg`). Its heuristic traversal upper bound reaches 3,451
complete primaries (165,326 decoded instructions, 0 barriers) and must not be
read as verified decoding; the plain 2-cell top2=3 default remains unproven.

## 9. Limits and next steps

- The `0x3Dxx` grammar and `8FEA` operand model are locally validated on all
  observed occurrences; `3C81 = SQ.modlci lci0-1` and the `8737`/`873A`
  epilogue/prologue contexts are strongly supported, but no DSP instruction was
  executed on hardware here. `8737`/`873A` direction/offset fields, `B3C8` low
  byte, `CFEA` vs `8FEA` relation and the top2=11 width heuristic remain open.
- Next: refine the top2=11 boundary rule using the extension-cell set and absorb
  extension cells into their owner instructions so unknown-run motif statistics
  are not polluted by `3BFE`/`3801`/etc.; recover `B3C8` low-byte fields from
  cross-variant aligned code; validate `0x3Dxx`/`8FEA`/`8737`/`873A` on a
  G3/N3 hardware or simulator probe before using them as assembler/disassembler
  facts.
