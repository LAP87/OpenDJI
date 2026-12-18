# G2 Pigeon CEVA-X DSP images — disassembly, segmentation and control-flow inventory

**Status:** STATIC (offline static analysis, 2026-12-17; SDK re-check 2026-12-18). Decoder/segmentation/CFG
inventory, **not** a full decompilation. Outputs live in the bench scratch tree
(`zv900/gap_run/`; binaries and full listings are not committed).

Tooling: external AGPL-3.0 SDK
[`E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm`](https://github.com/E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm)
(`cevax`/`cevadis.py`); no Ghidra processor exists for CEVA-X.

---

## 1. Images

| Image | Core | Size (B) | 16-bit cells | 16-B lines | Load base in `cp.img` | SHA-256 |
|---|---|---:|---:|---:|---:|---|
| `cp_X164.bin` | X1643 | 995,808 | 497,904 | 62,238 | `0x12804000` | `b08e0adb…9dd628` |
| `cp_X450.bin` | XC4500_0 | 827,584 | 413,792 | 51,724 | `0x12A04000` | `d032e6cc…e90d6b` |
| `cp_X451.bin` | XC4500_1 | 477,344 | 238,672 | 29,834 | `0x12C04000` | `2af384be…ee51f7` |

## 2. Base/address decision

`cevax.disassemble` takes memory-order 16-bit cells, reverses each 16-byte line
into execution order and emits logical addresses `base + 2*i`. Canonical
listings use **`base = 0`**; branch/call targets outside the image are
canonicalised by `raw & 0x3FFFF` (18-bit program address). Using the chunk load
bases as `--base` shifts relative branches and drops valid target-start
resolution to roughly 52–66 %. Evidence: `out/ceva/p6_base_compare.*` and
`p6_base_cli_samples.txt`.

| Targets | Base 0 raw in-image / valid start | Base 0 + `& 0x3FFFF` in-image / valid start | Load base raw in-range / valid start |
|---|---:|---:|---:|
| X164 (10,527) | 69.59 % / 69.46 % | 100 % / **98.86 %** | 66.46 % / 66.35 % |
| X450 (5,068) | 86.94 % / 83.01 % | 100 % / **95.19 %** | 52.05 % / 51.70 % |
| X451 (3,215) | 89.52 % / 82.80 % | 100 % / **92.22 %** | 52.44 % / 51.57 % |

## 3. Decoder baseline and code/data segmentation

Baseline `base=0, show_nops=True` (SDK recognizes raw `0x0000` as
`SC.adds r0,#0,r0`, so zero/fill lines are separated):

| Image | Entries | Unknown `.cells` | `nop` | Raw zero cells | Zero false `SC.adds` | Non-zero recognized entries |
|---|---:|---:|---:|---:|---:|---:|
| X164 | 475,442 | 248,928 | 18,965 | 157,516 | 157,488 | 69,026 |
| X450 | 393,725 | 89,865 | 15,048 | 271,291 | 268,184 | 35,676 |
| X451 | 226,008 | 46,552 | 4,523 | 161,742 | 159,676 | 19,780 |

Line classes (16-byte lines):

| Class | X164 | X450 | X451 |
|---|---:|---:|---:|
| `code` | 29,613 | 14,569 | 7,540 |
| `code_unknown` | 8,927 | 2,121 | 1,076 |
| `data` (+ `data_header`) | 2,977 | 1,532 | 1,559 |
| `padding` (zero/nop/fill) | 19,727 | 33,239 | 19,378 |
| `string` | 948 | 217 | 235 |
| `vector_table` | 45 | 45 | 45 |

Unknown cells in likely code (`code + code_unknown`):

| Image | Unknown code cells / likely-code cells | Fraction |
|---|---:|---:|
| X164 | 227,499 / 308,320 | **73.79 %** |
| X450 | 78,669 / 133,520 | **58.92 %** |
| X451 | 38,994 / 68,928 | **56.57 %** |

Unknown cells include data/constants, raw fill and multi-cell unsupported
encodings; counts are an upper-level encoding-coverage measure, not a count of
unknown instructions.

## 4. Control-flow / function candidates

| Metric | X164 | X450 | X451 |
|---|---:|---:|---:|
| CF instructions | 11,901 | 5,449 | 3,528 |
| Call sites | 3,530 | 2,342 | 1,443 |
| Branch sites | 6,997 | 2,726 | 1,772 |
| Strong function candidates (unique call/vector targets) | 862 (811 valid start) | 397 (336) | 334 (273) |
| All candidate target addresses | 5,413 | 2,467 | 1,539 |

This is a candidate map derived from decoded branches/calls/vector table, not a
reconstructed CFG; unknown multi-cell instructions desynchronise the decoder.

## 5. Image comparisons and encoding gaps

- **X450 vs X451** share the `{1,0x1000}` header and a 40-byte prefix (first diff
  `0x28`), 474 same-offset identical non-zero 16-B lines (449 in first `0x3000`),
  unique non-zero line Jaccard 0.0319 — separate instances, not identical builds.
- **X164 vs X450/X451** share only the 8-byte header/32-byte prefix; Jaccard
  0.0015/0.0019 — a distinct build/ISA variant.
- Top unknown code words: X164 `0xCDEC`, `0x8793`, `0x9790`, `0x3BFE`, `0x3BFF`;
  X450 `0xC72A`, `0x3BFF`, `0xB3C8`; X451 `0x8720`, `0xCDEC`, `0xF800`.
  Unsupported forms include `0xF8xx` 4-cell instructions, `0x38xx`
  extension-like cells, and 6 unidentified X164 vector-table stubs.
- Closing these gaps requires extending the external AGPL SDK/upstream work or a
  licensed CEVA toolchain. TRACE32 is a no-go: it requires a license for
  disassembly/analysis (unlicensed use is browse-only), see
  [`tooling.md`](tooling.md) §8.

## 6. Reproduction / evidence paths (bench machine)

All under `$GAP=<bench-scratch>/zv900/gap_run`:

- Report: `out/p6_report.md`
- Full listings: `listings/ceva/p6_{X164,X450,X451}_base0_full.lst` (~53.3 MiB)
- Stats/segmentation/CFG: `out/ceva/p6_{stats,segments_mask,cf,functions,call_edges,callgraph,unknown_cells,unknown_words_top_code}.*`
- Script/log: `scripts/ceva/p6_analyze.py`, `logs/p6_analyze.log`

## 7. Inactive-slot `pigeon_wm169_unit` variant (2026-12-18)

The inactive slot (`10.00.79.45`) carries a distinct older `pigeon_wm169_unit`
CP image; its three CEVA-X chunks differ from the active-slot images (see
[`../firmware/zv900-pigeon-variants.md`](../firmware/zv900-pigeon-variants.md)).
The same external SDK and `p6_analyze.py` pipeline (copy
`gap_run/scripts/ceva/p7_slot1_wm169_unit_analyze.py`) was run on the three
inactive-slot chunks (`base=0`):

| Image | Core | Size (B) | Cells | Unknown `.cells` | `nop` | Line classes `code`/`code_unknown`/`data`/`padding_zero` | CF / calls / branches |
|---|---|---:|---:|---:|---:|---|---|
| `cp_X164.bin` (slot1) | X1643 | 985,376 | 492,688 | 244,840 | 18,721 | 29,189 / 8,846 / 2,901 / 18,398 | 11,712 / 3,448 / 6,899 |
| `cp_X450.bin` (slot1) | XC4500_0 | 824,256 | 412,128 | 89,068 | 14,949 | 14,420 / 2,096 / 1,395 / 33,202 | 5,346 / 2,280 / 2,694 |
| `cp_X451.bin` (slot1) | XC4500_1 | 477,184 | 238,592 | 46,445 | 4,524 | 7,542 / 1,064 / 1,479 / 19,374 | 3,533 / 1,449 / 1,771 |

Class-cell counts give recognized/unknown cells inside `code + code_unknown`
lines of 234,613/69,667 (X164), 115,968/16,160 (X450) and 60,677/8,171 (X451).
`X450` vs `X451` again share the `{1,0x1000}` header and a 40-byte prefix
(first diff `0x28`), with 474 identical non-zero 16-byte lines at the same
offsets; this is the same two-instance relationship as the active variant.
Full listings and CSV/JSON maps:
`gap_run/listings/ceva_slot1_wm169_unit/p6_{X164,X450,X451}_base0_full.lst` and
`gap_run/out/ceva_slot1_wm169_unit/` (23.4 + 20.3 + 11.8 MiB listings). No
Ghidra processor exists for these chunks; this remains a disassembly/CFG
inventory, not C decompilation.

## 8. All 14 unique Pigeon X-image sets decoded (2026-12-18)

The 14 unique X164/X450/X451 sets across the active AP vendor tree (13 unique
`cp.img` variants; `pigeon_wm169` is `pigeon`) plus the inactive-slot older
`pigeon_wm169_unit` set were all run through the same external-SDK decoder,
segmentation and CF/candidate pipeline. Entries / unknown `.cells` per image:

| Variant set | X164 | X450 | X451 |
|---|---:|---:|---:|
| active `pigeon` (= `pigeon_wm169`) | 475,442 / 248,928 | 393,725 / 89,865 | 226,008 / 46,552 |
| slot1 `pigeon_wm169_unit` (old) | 470,598 / 244,840 | 392,373 / 89,068 | 225,908 / 46,445 |
| `pigeon_universal` | 468,542 / 244,580 | 392,388 / 89,071 | 225,897 / 46,409 |
| `pigeon_wa140` | 481,650 / 253,981 | 443,915 / 90,772 | 228,193 / 47,127 |
| `pigeon_wa233` | 480,148 / 253,577 | 443,915 / 90,772 | 228,193 / 47,127 |
| `pigeon_wa520` | 480,891 / 252,714 | 443,925 / 90,770 | 228,196 / 47,148 |
| `pigeon_wm150_unit` | 471,187 / 246,331 | 394,266 / 89,133 | 227,075 / 46,403 |
| `pigeon_wm162` | 463,940 / 241,259 | 393,521 / 89,787 | 225,844 / 46,371 |
| active `pigeon_wm169_unit` | 475,854 / 249,036 | 437,597 / 90,200 | 226,083 / 46,611 |
| `pigeon_wm170` | 475,442 / 248,928 | 393,725 / 89,865 | 226,008 / 46,552 |
| `pigeon_wm260` | 463,940 / 241,259 | 393,521 / 89,787 | 225,844 / 46,371 |
| `pigeon_wm2605` | 463,940 / 241,259 | 393,521 / 89,787 | 225,844 / 46,371 |
| `pigeon_wm261` | 463,940 / 241,259 | 393,521 / 89,787 | 225,844 / 46,371 |
| `pigeon_za530` | 481,082 / 252,805 | 443,925 / 90,769 | 228,196 / 47,147 |

Outputs: `gap_run/out/ceva_variants/<variant>/` (stats, segments, CF, function
candidates, call edges/graphs and compare JSON), full listings under
`gap_run/listings/ceva_variants/<variant>/` (`p6_X*_base0_full.lst`), aggregate
summary `gap_run/out/ceva_variants_summary.{tsv,json}`, runner
`gap_run/scripts/ceva/p8_all_variants_analyze.py`. The active `pigeon` set is
`out/ceva/` and the slot1 old `wm169_unit` set is
`out/ceva_slot1_wm169_unit/` (section 7). Identical decoder counts for several
variants (e.g. `wm162`/`wm260`/`wm2605`/`wm261`) reflect identical code-line
statistics, not identical image hashes. These remain decoder/segmentation
inventories, not C decompilation; no Ghidra processor exists for CEVA-X.

## 9. Explicit blocked coverage — CEVA-X decoder gaps and encrypted containers (2026-12-18)

No complete CEVA-X decompiler exists in this environment; the following limits
are recorded as **blocked coverage**, not as closed decompilation:

### 9.1 DSP unknown cells / decoder gaps

The external SDK at the 2026-12-15 snapshot had 54 operand/instruction forms plus
85 exact fixed encodings; the 2026-12-16 upstream update (`71dff17`) has **58 forms
and 79 fixed encodings** (`data/ceva-x-forms.csv`, `data/ceva-x-fixed-encodings.csv`),
adding general CPM input/output forms and G3 compatibility notes. Every other
cell decodes as `.cells XXXX`. Across all 14 unique Pigeon X-image sets
(42 images, 14 × X164/X450/X451), baseline decoding leaves:

| Metric | X164 (active) | X450 (active) | X451 (active) | Slot1 old `wm169_unit` X164/X450/X451 | All 14 sets (42 images) |
|---|---:|---:|---:|---|---:|
| Total cells | 497,904 | 413,792 | 238,672 | 492,688 / 412,128 / 238,592 | 16,316,000 |
| Unknown `.cells` (all groups) | 248,928 | 89,865 | 46,552 | 244,840 / 89,068 / 46,445 | 5,373,194 |
| Likely-code group unknown / group cells | 227,499 / 308,320 (73.79 %) | 78,669 / 133,520 (58.92 %) | 38,994 / 68,928 (56.57 %) | 224,660 / 304,280 (73.83 %); 77,891 / 132,128 (58.95 %); 38,897 / 68,848 (56.50 %) | 4,819,881 / 7,138,320 (67.5 %) |

Per-variant totals and top unknown code words:
`gap_run/out/ceva_variants_summary.tsv`,
`gap_run/out/ceva/p6_unknown_summary.json`,
`gap_run/out/ceva_variants/*/p6_unknown_summary.json` (top code word examples:
X164 `0xCDEC` 2,704, `0x8793` 2,667, `0x9790` 2,453, `0x3BFE` 2,429,
`0x3BFF` 2,402; X450 `0xC72A` 1,668, `0x3BFF` 1,265, `0xB3C8` 1,196;
X451 `0x8720` 499, `0xCDEC` 485, `0xF800` 478). Prefix buckets in the active
images include `unknown_f8xx_cells`, `unknown_after_f8xx_prefix_cells`,
`unknown_extension_like_38xx_cells` and `unknown_branchish_9Axx_DAxx_cells`
(e.g. X164: 3,804 / 7,306 / 12,993 / 883). These counts are an **upper bound**
on missing instructions: they include multi-cell payload cells of unsupported
forms, embedded data/constants in dense code spans, and fill patterns; unknown
runs range from single cells to >100 cells (`unknown_run_length_histogram`).
They cannot be labelled as instructions or decompiled without authoritative
bit layouts for the missing forms. The external SDK deliberately documents
missing vector forms and some `0x3Dxx`/`F4xx`/`FBxx`/`SQ.trap3` areas
([`isa.md`](isa.md) §4, [`tooling.md`](tooling.md) §7); no Ghidra SLEIGH
processor exists; TRACE32 requires a license for analysis/disassembly
([`tooling.md`](tooling.md) §8). Closing this requires an authoritative CEVA-X
bit-level specification or upstream SDK extension, neither available here.

### 9.1a Upstream SDK re-check (2026-12-16 commit `71dff17`, 2026-12-18)

The upstream repository was renamed to `Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm` and updated
with PR #3 (58 forms, 79 fixed encodings, G3/Sparrow2 compatibility docs, vector/CPM
latency notes, simulator checks). Re-running the disassembler on the active G2 images
with this snapshot changed only the two XC4500 images slightly: X164 unknown cells
stay **248,928**; X450 drops **89,865 → 89,827** (−38 cells); X451 drops
**46,552 → 46,476** (−76 cells). All newly decoded cells are general
`SC.in/out{dw,cpm}` forms (e.g. `SC.in{dw,cpm} (r1),g1`, `SC.out{dw,cpm} r0,(r1)`).
The 14-set aggregate remains ~5.37 M unknown cells, so the blocked-coverage conclusion
below is unchanged; the updated SDK does not close the missing `F8xx`/`38xx`/vector
forms.

### 9.2 Encrypted / opaque containers

| Container | Size / hash | Status |
|---|---|---|
| `mmcblk0boot0`, `mmcblk0boot1` | 4 MiB each | `PRAK`/`TBIE` sealed LK; no public key |
| `p7` `scp`, `p8` `scp_2` | 16 MiB each | `PRAK`/`TBIE` sealed; no public key |
| `p9` `tos`, `p10` `tos_2` | 16 MiB each | `PRAK`/`TBIE` sealed; no public key |
| `p11` `normal`, `p12` `normal_2` | 32 MiB each | `PRAK`/`TBIE` sealed; no public key (AP kernel/rootfs slot images) |
| AP `/vendor/ta/09db16c0-873b-4fed-b87ea5d2b86293a2.ta` | 203,296 B, `84d83db5…` | `PRAK`/`TBIE`/`TZTA`; none of six public keys verifies `plain_cksum` |
| AP `/vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` | 263,296 B, `aaf3b6dd…` | `PRAK`/`TBIE`/`TZTA`; none of six public keys verifies `plain_cksum` |
| Pigeon rootfs `vendor/ta/e91c9402-…ta` | 175,328 B, `9791c4af…` | **Different** Pigeon TA container; already unwrapped to `TZTA_embedded.elf` and indexed (532 functions, 0 empty) |

The `.ta` payloads and sealed partitions remain opaque; their bytes are not
recoverable with the public key tables, so they are explicit blocked
coverage. The Ghidra residual hashes are fully closed (0 empty hashes in the
840-program index; all 14 recovered functions are documented in
[`../reversing/residual-functions.md`](../reversing/residual-functions.md)).

Related: [`tooling.md`](tooling.md), [`n3-live-verification.md`](n3-live-verification.md),
[`../sdr/pigeon-zv900-architecture.md`](../sdr/pigeon-zv900-architecture.md).
