# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-20

| Finding | Status | Source |
|---|---|---|
| G3 DSP static segmentation across ten `dsp_BLLK` images: line classes, code-end/data-region split, control-transfer/function-candidate maps (1,972 calls / 353 primary targets for `g3-1400-live`), ten-variant summary table. | ⚠️ Static (offline) | [G3 DSP segmentation](dsp/g3-segmentation.md), [variant table](dsp/data/g3-dsp-variants.csv) |
| G3 DSP primary-function classification and boundary analysis across ten `dsp_BLLK` images: exact-cell targeted entry decode resolves 35/67 mid-linear entries and recognizes 143/353 `g3-1400-live` primary entries; CFG traversal yields 5 complete trivial paths, 133 partial paths stopped by unknown `.cells`, 210 entry-undecodable and 5 vector self-branch loops (294 decoded insns / 178 BB); 1,972 call edges (1,832 to primary, 140 out-of-code), 1,008 heuristic owner→primary edges, 1,250/1,832 call refs target undecodable entries. Three variant pairs share identical primary sets and differ by one data byte. | ⚠️ Static (offline) | [G3 DSP segmentation](dsp/g3-segmentation.md), [primary summary](dsp/data/g3-dsp-primary-summary.csv), [per-function table](dsp/data/g3-dsp-primary-functions.csv.gz) |
| G3 DSP unknown-pattern / decoder-resync analysis: 11,536 distinct linear unknown-run patterns across ten variants (dominant `8737 E01E` 1,547 epilogue-like, `873A 49E6` 796 prologue-like, `3D09 C9D2`/`3D49 C9D2` 794 packet-header-like). Bit-14 parallel-mask fallback resolves 4/353 `g3-1400-live` primary entries (210→206 undecodable, 294→310 insns). Optimistic 1–4-cell resync traversal extends 244/353 `1400` bodies to 79 complete / 201 partial / 68 undecodable (+5 vector loops), 2,876 insns / 389 BB / 250 calls / 104 returns (1,168 steps skipping 2,356 cells); top hubs expand to 20/18/15/1/5 insns. Heuristic upper bound, not verified decoding. | ⚠️ Static (offline) | [G3 DSP segmentation](dsp/g3-segmentation.md), [unknown-run patterns](dsp/data/g3-dsp-unknown-runs.csv), [primary summary](dsp/data/g3-dsp-primary-summary.csv) |
| G3 fw `1400` static closeout index: 859 system/vendor ELF programs + 57 raw ARM radio programs (7 live cores/LK + 43 `zv902-*` variant payloads + 7 older `ddd-*` bootloader LKs; 61,509 rows / 0 empty) + G3 crash kernel `Image_k2` (17,154 rows / 0 fail) + ramdisk x86-64 busybox (2,929 rows) + old vendor `g3_vendor_0029__iriscfg` (59 rows) merged into additive `zv902-1400-plus.csv.gz` (**919 programs, 629,716 rows, 522,374 named, 1 documented non-code `.rodata` empty hash**). All 17 substantive `fw-1400` failures recovered (14 fresh no-analysis imports + LLVM full-project retry + 3 byte-identical N3 hashes); all 3 radio CP2 failures recovered with `GHIDRA_MAX_BADDATA=100000`; live CP2 re-indexed at corrected base `0x733CA000` (54 hashes/names changed); seven older vendor images rebuilt and inventoried (1,339 files). | ⚠️ Static (offline) | [G3 closeout](firmware/zv902-decompilation-closeout.md), [`zv902-1400-plus.csv.gz`](reversing/index/zv902-1400-plus.csv.gz) |
| G3 older-release `g3-matrix` system repair and rebuild: the 2026-12-12/13 disk-full incident left 120 exports truncated/corrupted (`0029` 26, `0100` 34, `0200` 59, `0300` 1); 91 restored from clean same-SHA sibling exports and 29 cleanly re-exported with full Ghidra analysis + `ExportDecomp`. Remaining 138 failed rows (121 older + 17 `fw-1400`) recovered from 88 donor bodies, 42 targeted `ResidualRetry` jobs (including older `libLLVM_android.so` `visit` via full-analysis project and `fw-0200` `libaaa.so` `init_lens_parameters`) and 8 same-SHA sibling bodies. Rebuilt 8-version `g3-matrix/index/*.json` + `matrix.json`: **4,153,305 functions/rows across 6,758 binaries, 0 failed rows** (+4,753 ok vs pre-repair: +3,912 previously missing rows + 841 recovered failures); published plus index content re-verified unchanged. | ⚠️ Static (offline) | [G3 gaps](firmware/zv902-decompilation-gaps.md), [G3 closeout](firmware/zv902-decompilation-closeout.md) |

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| G3 decompilation closure: stale `g3-matrix` JSON indexes regenerated; previously unreadable `secilc`/`logd`/`su` and all 14 ELF32 binaries across eight releases added; two residual ELF32 failures documented; published `fw-1400zv902.csv.gz` omits 20,574 generated-placeholder functions at audit time. | ⚠️ Static | [G3 decompilation gaps](firmware/zv902-decompilation-gaps.md) |
| G3 CEVA-X DSP plaintext images decoded with E420Z SDK commit `71dff17`: G3 `1400` live is byte-identical to G3 `1600`; nine variant images decoded; SDK adds G3-silicon cold-boot, DMA-wait and vector-latency observations. | ⚠️ Static + external device notes | [G3 DSP verification](dsp/g3-verification.md) |

## 2026-12-16

| Finding | Status | Source |
|---|---|---|
| The N3 0900 image and G3 1600 share vector stubs. The G2 X164 spot check also supports CEVA-X. Custom DSP demodulation remains unverified. | ⚠️ Archived image and offline comparisons | [DSP verification](dsp/n3-live-verification.md) |
| A continuous NTSC fixture produced 59 publications. Declaring unknown DMA gaps on identical bytes reduced this to 56. No duplicated field IDs in 18 emulated ARM runs. | ⚠️ Offline | [N3-01F/G](sdr/n3-bench.md) |
| The earlier N3 RAM replay averaged 59.943 fields/s but missed 212 of 1,799 deadlines. Four simultaneous analog inputs remain unconfirmed. | ⚠️ Device replay and stored windows | [Cadence](sdr/n3-analog-cadence.md), [antenna evidence](sdr/antenna-paths-and-combos.md) |
| The G3 scheduling experiment improved several counters without a visible picture gain. | ⚠️ External G3 test | [Receive cycle](sdr/analog-receive-cycle.md) |

## Earlier observations

- [12–15 December 2026](log/2026-12-12-to-15.md)
- [8–11 December 2026](log/2026-12-08-to-11.md)
- [1–7 December and earlier observations 2026](log/2026-12-01-to-07.md)
