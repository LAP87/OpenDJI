# Sparrow2 CEVA-X DSP — ISA, Tooling and Live Image

The DSP inside DJI's S2 radio chip (`dsp` / `BLLK` image) is a **CEVA-X family VLIW DSP**.
This category records its instruction set, vector units, memory/DMA/interrupts, pitfalls,
assembler/disassembler/simulator behaviour, and the live N3 image checks.

Source: `E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm` (commit `71dff17`, 2026-12-16, AGPL-3.0). The author states
the core, memory map and CPM DMA interface are present on N3 and verified on G3, including a
G3 cold-boot loader sequence and G3-silicon latency measurements.
Our own verification: live N3 `01.00.0900` `dsp.img` pull and decrypted `BLLK` checksum,
plus offline disassembly of the live N3 and G3 `dsp` images (G3 `1400` live matches the
G3 `1600` plaintext byte-for-byte; G3 variants also decode with the same ISA).

Status key: ✅ live-verified on our hardware · ⚠️ third-party / static / partial · ❌ disproven.

---

## Documents

| Document | Summary | Status |
|---|---|---|
| [`core.md`](core.md) | Memories, program/data DMA (CPM registers, speeds, wait loop), core registers, power/IO traps, interrupts and GIC-400 vector table | ⚠️ third-party device |
| [`isa.md`](isa.md) | Execution model (16-bit cells, line reversal, packets, units, registers), instruction reference with encodings/effects, fixed system encodings, unknown areas | ⚠️ device + encoding |
| [`pitfalls.md`](pitfalls.md) | Store saturation, hidden predicates, no-interlock latency table, hardware-loop rules, packet boundary traps, power/IO and speed | ⚠️ device |
| [`vector.md`](vector.md) | Two vector units (`vi`/`vo`), setup prologue, loads/stores/arithmetic/complex multiply, `vps0` shift table, vector latencies | ⚠️ device |
| [`tooling.md`](tooling.md) | Source syntax, line/pack layouts, CLI, encoder coverage, Python API, simulator semantics and coverage | ⚠️ third-party |
| [`examples.md`](examples.md) | All 35 device-verified example programs, grouped by property, with their checks | ⚠️ device |
| [`n3-live-verification.md`](n3-live-verification.md) | Our live N3 `dsp.img` pull, container/plaintext hashes, N3↔G3 image comparison, record-aware disassembly/call/function recount and what was not executed | ✅ live (read-only) |
| [`g3-verification.md`](g3-verification.md) | Offline G3 `1400`/`1600` and variant `dsp_BLLK` disassembly with SDK commit `71dff17`: record-container format, hashes, type-1 code coverage tables, vector-table checks, G3 silicon latency/cold-boot notes | ⚠️ static (offline) + EXTERNAL device notes |
| [`g3-segmentation.md`](g3-segmentation.md) | Record-aware G3 DSP container parsing, type-1 code segment segmentation, control-transfer/function-candidate maps, primary-function classification and unknown-pattern/bit-14/width-aware boundary analysis for ten primary G3 `dsp_BLLK` images, three new G3 `01.00.16.00` payloads (§7: `universal`/`wa030`/`wa530`) plus historical container sweep (2026-12-20 corrected); per-variant table in [`data/g3-dsp-variants.csv`](data/g3-dsp-variants.csv), 1600 table in [`data/g3-dsp-1600-record-analysis.csv`](data/g3-dsp-1600-record-analysis.csv) | ⚠️ static (offline) |
| [`g3-motif-encodings.md`](g3-motif-encodings.md) | G3 motif/control analysis: solved `0x3Dxx` packet-header grammar, `F4xx`–`FBxx` reclassification, validated `8FEA` operand layout, `8737`/`873A` structural fields, `B3C8`/`3C81` candidates, `4C0B` negative result and top2=11 extension-cell analysis | ⚠️ static (offline); X1622 hints EXTERNAL |
| [`g3-dsp-boundary-v2.md`](g3-dsp-boundary-v2.md) | Refined top2=11 boundary rule and extension absorption (10/10 exact tiling; unknown runs -22.8%), B3C8 second-cell register partition (16-bit fields, 92.7% setup-match), heuristic v2 primary traversal upper bound, and §4 three new 1600 payloads (exact tiling 3/3; heuristic CFG upper bounds) | ⚠️ static (offline); wide widths heuristic |

Data tables:

| File | Contents |
|---|---|
| [`data/ceva-x-instructions.csv`](data/ceva-x-instructions.csv) | Condensed instruction reference: syntax, cells, encoding formula, effect, evidence |
| [`data/ceva-x-forms.csv`](data/ceva-x-forms.csv) | Every encoder form/variant with bit fields, cells, predicates and signed/same rules |
| [`data/ceva-x-fixed-encodings.csv`](data/ceva-x-fixed-encodings.csv) | All 79 exact one-off encodings verified on device |
| [`data/ceva-x-latencies.csv`](data/ceva-x-latencies.csv) | Scalar and vector producer→consumer distances and early-read values |
| [`data/ceva-x-vps0.csv`](data/ceva-x-vps0.csv) | `vps0` → `VA.vmpyxp` right-shift table (0..16) |
| [`data/ceva-x-core-regs.csv`](data/ceva-x-core-regs.csv) | CPM core registers, reset values, busy bits and DMA controls |
| [`data/ceva-x-examples.csv`](data/ceva-x-examples.csv) | The 35 example files with area, layout, property and headline result |
| [`data/g3-dsp-variants.csv`](data/g3-dsp-variants.csv) | Ten primary G3 `dsp_BLLK` record-container and type-1 code segmentation summaries: record counts, segment bytes, code coverage, control flow, loader metrics and primary candidates |
| [`data/g3-dsp-1600-record-analysis.csv`](data/g3-dsp-1600-record-analysis.csv) | All 11 unique G3 `01.00.16.00` DSP record-container summaries (8 existing + 3 new `universal`/`wa030`/`wa530`: 66 records = 44 type-1 / 21 type-2, 2/6 segments), with per-variant main/loader SHA-256; see [`../firmware/zv902-1600-radio.md`](../firmware/zv902-1600-radio.md) and `g3-segmentation.md` §7 |
| [`data/g3-dsp-1600-boundary-v2.csv`](data/g3-dsp-1600-boundary-v2.csv) | Three new G3 1600 DSP payloads (`universal`/`wa030`/`wa530`) under the boundary-width v2 parser: exact tiling, 3Dxx header checks, unknown-run/extension-absorption metrics |
| [`data/g3-dsp-1600-primary-v2.csv`](data/g3-dsp-1600-primary-v2.csv) | Three new G3 1600 DSP payloads primary-v2 summary: in-code primaries, targeted decode, bit-14 fallback, width rule, heuristic `wv`/`wr` traversal upper bound |
| [`data/n3-dsp-record-analysis.csv`](data/n3-dsp-record-analysis.csv) | Live N3 `01.00.0900` DSP record-container recount (64 records, 84,736 code cells, 20,265 recognized / 50,426 unknown, in-code primary entries); closes the earlier N3 follow-up |
| [`data/g3-dsp-primary-summary.csv`](data/g3-dsp-primary-summary.csv) | Ten-variant record-aware primary-function classification, targeted entry decode, bit-14 fallback, lead-width validation, width-aware/resync traversal metrics and call-graph window metrics |
| [`data/g3-dsp-primary-overlap.csv`](data/g3-dsp-primary-overlap.csv) | Pairwise in-code primary-candidate address-set overlap across the ten G3 DSP images |
| [`data/g3-dsp-primary-functions.csv.gz`](data/g3-dsp-primary-functions.csv.gz) | Per-primary-function rows for all ten variants (3,501 rows; entry decode, bit-14, width-aware/resync boundary and call-graph metrics) |
| [`data/g3-dsp-unknown-runs.csv`](data/g3-dsp-unknown-runs.csv) | Top 150 repeated record-aware linear-sweep unknown `.cells` run patterns with verified-width classes and EXTERNAL X1622 TRACE32 family hints (hints only; X1622 differs from G3) |
| [`data/g3-dsp-historical-summary.csv`](data/g3-dsp-historical-summary.csv) | Nine additional historical G3-layout `dsp_BLLK` containers from `ddd-*`: container/code/width/traversal metrics (each matches a covered main-code twin; 1-byte type-2 diffs) |
| [`data/g3-dsp-historical-variants.csv`](data/g3-dsp-historical-variants.csv) | Relationship/diff map of the 9 historical G3 `dsp_BLLK` containers to covered variants (matching main code, exact 1-byte type-2 offset, primary-set identity) |
| [`data/g3-dsp-motif-summary.csv`](data/g3-dsp-motif-summary.csv) | Parsed-start counts, lengths, second-cell variety and top values for the recovered G3 motifs (`8737`, `873A`, `C73A`, `8FEA`, `CFEA`, `B3C8`, `3C81`) |
| [`data/g3-dsp-3dxx-value-summary.csv`](data/g3-dsp-3dxx-value-summary.csv) | All 55 observed `0x3Dxx` packet header values with body size, crossing code and 15,469/15,469 verification counts |
| [`data/g3-dsp-8fea-second-cell-model.csv`](data/g3-dsp-8fea-second-cell-model.csv) | Validated `8FEA` second-cell operand model (112 values: sub-op, accumulator, immediate, low byte) |
| [`data/g3-dsp-f4fb-range-summary.csv`](data/g3-dsp-f4fb-range-summary.csv) | Per-variant `F4xx`–`FBxx` start/length breakdown retiring the X1622 packet-control label |
| [`data/g3-dsp-wide-top2-3-summary.csv`](data/g3-dsp-wide-top2-3-summary.csv) | Per-variant `bits15:14=11` recognized/unknown width split and extension-cell counts |
| [`data/g3-dsp-4c0b-contexts.csv`](data/g3-dsp-4c0b-contexts.csv) | All 54 raw `4C0B` occurrences with owning instruction (0 parsed starts) |
| [`data/g3-dsp-boundary-v2-per-variant.csv`](data/g3-dsp-boundary-v2-per-variant.csv) | Refined boundary parser per-variant tiling, header checks and top2=11 decision statistics |
| [`data/g3-dsp-boundary-v2-extension-absorption.csv`](data/g3-dsp-boundary-v2-extension-absorption.csv) | All 285 extension-like cell values with standalone/operand/absorption counts |
| [`data/g3-dsp-boundary-v2-unknown-runs.csv`](data/g3-dsp-boundary-v2-unknown-runs.csv) | Top 150 boundary-parsed unknown-run patterns after extension absorption |
| [`data/g3-dsp-boundary-v2-linear-top150-compare.csv`](data/g3-dsp-boundary-v2-linear-top150-compare.csv) | Mapping of the linear top-150 unknown runs to boundary-v2 runs |
| [`data/g3-dsp-b3c8-second-cell-model-v2.csv`](data/g3-dsp-b3c8-second-cell-model-v2.csv) | B3C8 second-cell model (345 values): solved src/regA/regB field partition and evidence flags |
| [`data/g3-dsp-primary-v2-delta.csv`](data/g3-dsp-primary-v2-delta.csv) | Per-variant primary traversal delta under the heuristic boundary-v2 parser (upper bound) |

---

## Core identity

| Item | Value |
|---|---|
| CPU | CEVA-X family VLIW DSP (scalar + two vector units) |
| Version register | `SC.mov version,rN` reads `0x4500131F` |
| Location | S2 radio chip, DSP image `dsp` / `BLLK` |
| Image container | `IM*H` v2, `PRAK` auth, `TBIE` encryption, one `BLLK` chunk |
| Plaintext `BLLK` payload | DJI CEVA record container: 32-byte headers, type-1 program-memory segments (main `0x0` + loader `0x73340000`), type-2 data-space segments, type-0 terminator |
| Program memory | `0x00000`–`0x3FFFF` byte addresses; data memory `0x00000`–`0x7FFFF` (512 KiB) |
| External bus | reached via data DMA, not directly |
| DMA | program DMA (`cpm 0x08/0x0C/0x10`) and data DMA (`cpm 0x1C/0x20/0x24`) |
| Interrupts | vector table at P 0, IRQ at P `0x80`, `SQ.trap3` at P `0x2C0`; GIC-400 at `0x50080000` |

The stock firmware program ends near `0x290E0` in the source's G3-generation build; the
space above is unused there (source claim; our disassembly of the live N3 `0900` image
shows code/constants across the whole `0x3BC40` payload, see
[`n3-live-verification.md`](n3-live-verification.md)).

## Relation to existing OpenDJI findings

- [`../sdr/sparrow2-firmware-map.md`](../sdr/sparrow2-firmware-map.md) §3.6 previously
  described the DSP as "custom VLIW-ish ISA (ISA not yet identified)". This category
  identifies it as CEVA-X and supplies the instruction set and tooling reference.
- [`../sdr/sparrow2-architecture.md`](../sdr/sparrow2-architecture.md) and
  [`../root-and-security/crypto-and-containers.md`](../root-and-security/crypto-and-containers.md)
  cover the `IM*H` `PRAK`/`TBIE` container; the live N3 `dsp.img` pull in
  [`n3-live-verification.md`](n3-live-verification.md) matches that format.
- [`../sdr/pigeon-zv900-architecture.md`](../sdr/pigeon-zv900-architecture.md) documents
  the G2 Pigeon DSP images `X164`/`X450`/`X451`. Our offline check shows the Pigeon `X164`
  image decodes with the same ISA vocabulary and the same reset-stub style (see the
  verification page); the G2 loader/memory map is different and was not tested live.
- [`../firmware/zv900-ghidra-pass.md`](../firmware/zv900-ghidra-pass.md) records that
  Ghidra has no processor for the DSP images. This ISA reference gives the encoding layer
  needed to build one.

## What is and is not available

**Available from this knowledge:**

- Decode/encode instructions from raw 16-bit cells in execution or memory order.
- Understand the scalar/systolic pipeline latencies, hardware loops, packet rules and
  vector arithmetic well enough to read stock DSP code and write candidate routines.
- Parse and verify the live N3 `dsp.img` container, chunk checksum and plaintext payload.

**Not available yet:**

- A loader path to put code into the DSP and start it. The SDK states this is out of scope,
  and our existing finding says the internal DSP is inside a boot-verified `TBIE`
  container with no path to run our own code ([`../FINDINGS_LOG.md`](../FINDINGS_LOG.md)).
- Complete coverage of every opcode; unknown cells print as `.cells XXXX`. See
  [`tooling.md`](tooling.md) for the exact encoder coverage.

## Reference tree and licence

[Upstream SDK by E420Z](https://github.com/E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm).
The tree is **AGPL-3.0**. OpenDJI is MIT; do not copy the reference Python into this tree.
The facts, encodings and tables in this category are documentation extracted independently;
the reference tree remains the runnable assembler/disassembler/simulator.

Quick commands in the reference tree:

```sh
python cevasm.py examples/10_sum.s --list
python cevasm.py examples/10_sum.s -o /tmp/sum.bin
python cevadis.py /tmp/sum.bin
python tests/test_sdk.py
```
