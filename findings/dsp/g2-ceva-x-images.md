# G2 Pigeon CEVA-X DSP images — disassembly, segmentation and control-flow inventory

**Status:** ⚠️ offline static analysis (2026-12-17). Decoder/segmentation/CFG
inventory, **not** a full decompilation. Outputs live on the bench machine under
`/home/lenny/.opendji-safe/zv900/gap_run/` (binaries and full listings are not
committed).

Tooling: external AGPL-3.0 SDK
[`E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm`](https://github.com/E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm)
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

All under `$GAP=/home/lenny/.opendji-safe/zv900/gap_run`:

- Report: `out/p6_report.md`
- Full listings: `listings/ceva/p6_{X164,X450,X451}_base0_full.lst` (~53.3 MiB)
- Stats/segmentation/CFG: `out/ceva/p6_{stats,segments_mask,cf,functions,call_edges,callgraph,unknown_cells,unknown_words_top_code}.*`
- Script/log: `scripts/ceva/p6_analyze.py`, `logs/p6_analyze.log`

Related: [`tooling.md`](tooling.md), [`n3-live-verification.md`](n3-live-verification.md),
[`../sdr/pigeon-zv900-architecture.md`](../sdr/pigeon-zv900-architecture.md).
