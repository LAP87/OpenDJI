# Goggles N3 (ZV300) `01.00.0900` — decompilation coverage closeout

**Date:** 2026-12-17  
**Baseline:** `ZV300 01.00.0900` build `29024`; cross-check `fw-1000` (`01.00.1000`)  
**Companion documents:** [workplan](zv300-decompilation-workplan.md) · [gap inventory](zv300-decompilation-gaps.md)  
**Merged index tag (new, baseline untouched):** [`findings/reversing/index/zv300-0900-plus.csv.gz`](../reversing/index/zv300-0900-plus.csv.gz)

## 1. Result in one table

| Metric | Value |
|---|---:|
| Programs in merged index | **646** |
| Function rows in merged index | **506,506** |
| Non-empty normalized body hashes | **506,491** (all 64-hex SHA-256) |
| Documented empty-hash failures | **15** (all in `out/p9_allowed_failures.tsv`) |
| New programs beyond old `zv300-0900` 587-binary baseline | **59** |
| CEVA-X DSP cells classified (7 variants) | **1,037,600** |
| Plaintext Sparrow2 radio chunks recovered/verified | **48/48** |
| Non-ELF / data paths classified in manifest | **1,454 manifest rows** (1,612/1,612 paths) |

The old tag `zv300-0900.csv.gz` was not modified. The new tag adds the 16 legacy-only
AP ELF:er, the nested x86-64 busybox, retry results for the canonical failures, the
crash kernel `Image_k2`, the production kernel, live rootfs `/init` and
`/sbin/init_part`, the two raw MCU firmwares, all recoverable Sparrow2 radio images
(including the N3 radio LK), and the `fw-1000` OTA updater. CEVA-X DSP coverage is
reported separately as decoded listings/CFG/masks (Ghidra has no CEVA-X processor).

Workplan phase status: **P0 ✅ · P1 ✅ · P2 ✅ · P3 ✅ (encrypted AP boot chain blocked) ·
P4 ✅ (encrypted DSP/TAs blocked) · P5 ✅ (BootROM/mask-ROM blocked) · P6 ✅ ·
P7 ✅ · P8 out of scope (no Frida) · P9 ✅**.

## 2. Per-task results and evidence

### P0/P7 — Inventory, manifest, non-ELF accounting
- `in/n3_manifest_final.tsv`: **1,454 artifact rows** (original 1,444 + 10 live-rootfs
  files); 1,612/1,612 walked paths covered, 237 alias rows, 606 regular + 165 symlink
  ELF paths / **603 unique ELF SHA-256**, 840 non-ELF paths, 36 radio containers,
  58 IM*H containers, 36 SDRH files / 134 section records, 580 ramdisk entries.
- Evidence: `out/p0_report.md`, `out/p0_qa_summary.json`, `out/p0_manifest_stats.json`,
  `out/p7_report.md`, `out/p7/sdrh_files.tsv`, `out/p7/sdrh_sections.tsv`,
  `out/p7/sdrh_details.json`.
- SDRH data substructures (`amt.bin`, `pwr.bin` 15×8 KiB tables, `ipc.bin`,
  `cp_nvram.bin`, `rf_nvram.bin`, `share_info.bin`) are parsed as data, not code.

### P1 — AP userland ELF gaps and nested code
- **P1a retry:** 2 of 11 canonical failed functions recovered with saved bodies
  (`libew_gls.so` `0x60ffc00` `DuMenuItemsItemCollection_MenuItemDataByEnum`;
  `media-launch-1.0` `0x128be0` `_GLOBAL__sub_I_MediaParseLaunch.cpp`). 9 remain
  documented disassembly fallbacks; the `fw-1000` `libapp_util.so` extra is documented
  separately. Bodies under `out/p1/bodies/`, disassemblies under `out/p1/disasm/`,
  failure notes in `out/p1/failed_functions.md`.
- **P1b legacy 16:** 14 ARM32 + 2 small AArch64 ELF:er indexed in `index/p1_legacy/`
  — **18,081 rows**, legacy address coverage complete (`out/p1/legacy_provenance.tsv`,
  `out/p1/legacy_names/`). The initial pass had 2 documented failures (`busybox`
  `FUN_001292ec`, `iotop` `FUN_0008faec`); the final 64-hex SHA-256 re-export
  recovered `iotop` `0x8faec`, leaving only `busybox` as an empty-hash fallback in the
  merged index.
- **P1c nested ramdisk:** 580/580 `ramdisk_k2.img` entries classified; ARM32
  `bin/busybox` matches `root/xbin/busybox`; unique x86-64 `usr/bin/busybox` indexed
  (`index/p1_nested/usr_bin_busybox.csv`, **2,929 rows**, 1 documented failure).
- QA: `out/p1_report.md`, `out/p1/qa_p1.txt` — `errors=0`; 13 P1 empty hashes in the
  initial export documented, 12 remain in the final merged index (2 retry recoveries +
  iotop rehash recovery).

### P2 — Crash kernel and ramdisk
- `root/bin/Image_k2` imported as raw AArch64 at `0xffffffc010080000`:
  `index/p2_raw/Image_k2.csv` — **17,232 rows, 0 empty hashes**.
- `ramdisk_k2.img`: 580/580 entries classified with hashes/symlink targets.
- Evidence: `out/p2_report.md`.

### P3 — AP boot chain, production kernel, rootfs and AP-SCP
- Live read-only `/dev/fmem` dump of the production kernel: 29,839,360 B, SHA-256
  `f4d5fb7034a3098978cb05f72668cb3d1e87e75060dc811f93b2d9cbc4180e6e`; imported raw
  AArch64 at `0xffffffc010080000`: **32,146 rows, 1 documented failure**
  (`ffffffc010790ecc`, Ghidra block-structure collapse error).
- Live rootfs files pulled read-only; `/init` (2,246,624 B ELF64) indexed **4,171 rows,
  0 empty**; `/sbin/init_part` (496,640 B ELF64) indexed **1,226 rows, 0 empty**
  (`index/p3_rootfs/`, `out/p3/rootfs_manifest.tsv`).
- Five reserved RAM windows dumped/scan-analyzed; no additional complete code image.
- **External blocker:** AP boot chain inner-layer encrypted with no plaintext route:
  `boot0/1` (`bootloader` BLLK/BLFA + `M7firmware` M7FW), `normal(/2)` production
  boot chain container (KERN/KN01..KN16/LRFS/LDTB — kernel/initramfs separately
  recovered live), `tos(/2)` (`LATF`/`TZOS`), AP `scp(/2)` (`BLM0`). Recorded with
  container/chunk hashes and attempts in `out/p3_report.md`; not claimed as decompiled.

### P4 — SoC vendor MCU, DSP firmware and TAs
- `gnssmodem.bin` (base `0x50000`): **626 rows, 625 ok, 1 documented failure**
  (`0x55084`).
- `wcnmodem.bin` (base `0x100000`): **3,823 rows, 3,822 ok, 1 documented failure**
  (`0x10ab14`).
- **External blocker:** `ss_dsp0/1.fw` (`IM*H dspimage/DIMG`) and `djita.ta` /
  `teeta.ta` (`IM*H TZTA`) require the N3-generation TBIE key; 7/7 tested candidate
  keys failed `plain_cksum`. Evidence: `out/p4_report.md`, `out/p4/blockers.tsv`,
  `out/p4/failed_functions.md`.

### P5 — Sparrow2 N3 radio: all variants, cores and LK
- **P5a:** 7 variant sets catalogued (35 core containers + `bootarea.img`) with hashes
  and chunk metadata (`in/radio_containers.tsv`). SDRH data parsed in P7.
- **P5b:** 48/48 plaintext chunks recovered for all 7 variants via volatile LK RAM
  staging (plus archived live `za530_lite`); unit restored to stock radio `2ca3:1020`;
  no flash/NVM/OTP writes. `out/p5_plaintext_manifest.tsv`: all 48 files exist, sizes
  match container chunk sizes, SHA-256 re-verified (`out/p5_qa.json`).
  Deduplication: 41 non-DSP chunks = 34 unique payloads (7 aliases: shared `scp_BLM0`
  and `za530_pro` CP2/L1C2 equal to `za530_lite`); 7 unique DSPs.
- **P5c:** all 42 ARM images indexed (`index/p5_radio/`; 35 unique payloads + 7 alias
  CSV copies): **41,556 rows on unique payloads** plus **415-row N3 radio LK**
  (`za530_lite__lk_BLLK.bin`, base `0x61100000`, independent of the old G3 surrogate).
  One documented failure: `wa530__cp_CP2.bin` `FUN_733d11f4` (704 B, Ghidra bad
  instruction count). QA `out/p5_qa.json`: `csv_files=42`, `aliases_ok=true`,
  `radio_lk_indexed=true`, `all_ok=true`.
- **P5d external hardware blocker:** BootROM `2ca3:0040` is download-only (`enuflag`
  acknowledged, read commands `R r M m X x` gave no response); mask-ROM is unreachable
  via LK/console without SWD/JTAG or an in-silicon read primitive. Evidence:
  `out/p5_report.md` P5d, `findings/sdr/sparrow2-maskrom-and-bootrom.md`.

### P6 — CEVA-X DSPs (all 7 variants)
- All 7 variant DSP plaintexts verified against container `plain_cksum`/BLLK size and
  classified with the E420Z SDK at base 0 (reset/vector stubs validated per variant):
  **1,037,600 cells** total, **940,025 decoded**, **492,546 recognized**, **447,479
  unknown** = 354,271 (79.17 %) in code lines + 93,208 (20.83 %) in data/padding;
  37,403 NOP, 358,525 raw zero; 13,495 calls, 12,104 branches/loops, 2,207 returns.
- Generic QA/mask checks pass for all variants; 31/33 key checks pass, with the same
  two linear-decoder desync landing checks failing (`0x64A4`/`0x68CA`, not stub/target
  errors). `za530_pro` differs from `za530_lite` by 1 byte at `0x2DD9C`; `wa520` vs
  `wa521` by 1 byte at `0x2C17C`.
- Tooling: E420Z SDK primary path (`tests/test_sdk.py` → `simulated 10 examples / OK`,
  commit `4f6afae`); **TRACE32 blocked** by Lauterbach portal Keycloak login and a
  separately licensed CEVA-X Front-End, with no local archive.
- Evidence: `out/p6_report.md`, `out/p6_variants_qa.json`,
  `out/p6_variants_summary.tsv`, `listings/cevax/<variant>/`, `findings/dsp/tooling.md` §8.

### P8 — Frida / dynamic
- Explicitly out of scope for static closure; no N3 Frida scripts, agents, traces or
  hit-lists exist. Dynamic N3 work used `LD_PRELOAD`, `s2_ap_hook`, DUML/blackbox, LK
  console and read-only probes. Evidence: `out/p8_report.md`.

### P9 — Merge, QA and publication
- `scripts/p9_finalize.py` merged baseline (`index/baseline_sha256.csv`, rehashed from
  canonical `decomp.c`), P1 retry/legacy/nested, P2, P3 kernel/rootfs, P4, P5 radio and
  `fw-1000` OTA `update-binary` into `index/zv300-0900-plus.csv.gz`.
- QA: **646 programs, 506,506 rows, 15 empty-hash rows**, all listed with fallback notes
  in `out/p9_allowed_failures.tsv`; `out/p9_summary.json`, `out/p9_report.md`.
- Hash convention: every non-empty row in the merged tag is a 64-hex SHA-256 of the
  normalized decompiled body (comments removed, whitespace collapsed); the P1
  legacy/nested projects were re-exported to the same convention, and the 2 successful
  P1 retry bodies were rehashed from `out/p1/bodies/*.c`.
- The old `findings/reversing/index/zv300-0900.csv.gz` is untouched; the new tag was
  copied to `findings/reversing/index/zv300-0900-plus.csv.gz` after QA.
- Docs updated: `zv300-decompilation-gaps.md`, `zv300-decompilation-workplan.md`,
  `decompilation-map.md`, `zv300-firmware-matrix.md`, `reversing/README.md`,
  `dsp/tooling.md`, `findings/README.md`.

## 3. Documented allowed failures in the merged index (15)

| Program | Failures | Reason / fallback |
|---|---:|---|
| `libLLVM_android.so` | 2 | retry stalled >983 s; objdump linear disassembly saved |
| `libduml_fastrtps.so` | 2 | decompiler `Overlapping input varnodes`; objdump disassembly saved |
| `gps.default.so`, `unicore_fw_load` | 2 | decompiler `Response buffer size exceeded`; objdump disassembly saved |
| `omx_playertest`, `sh`, `simpleperf` | 3 | retry time-boxed/killed; objdump disassembly saved |
| `busybox` (ARM32 legacy) | 1 | low-level memory-range error; objdump fallback |
| `usr/bin/busybox` (x86-64 nested) | 1 | bad-instruction pcode error |
| `production_kernel_Image.bin` | 1 | Ghidra block-structure collapse error |
| `gnssmodem.bin`, `wcnmodem.bin` | 2 | low-level memory-range error; disassembly documented in P4 |
| `wa530__cp_CP2.bin` | 1 | bad-instruction pcode error at `0x1700c` |

The `fw-1000` extra failure (`libapp_util.so` `0x36f440`) is documented in P1 outside
the N3 `01.00.0900` baseline index. Details and paths are in
`out/p9_allowed_failures.tsv` and `out/p1/failed_functions.md`.

## 4. External blockers (never claimed as decompiled)

1. **AP boot chain inner-layer encryption:** `boot0/1` (`BLLK`/`BLFA`/`M7FW`),
   `normal(/2)` (`KERN`/`KN01..KN16`/`LRFS`/`LDTB`; production kernel and live rootfs
   were recovered separately via read-only device dump), `tos(/2)` (`LATF`/`TZOS`), AP
   `scp(/2)` (`BLM0`). No plaintext route found; hashes recorded in `out/p3_report.md`.
2. **N3-generation TBIE key:** `ss_dsp0/1.fw` and `djita.ta`/`teeta.ta`; 7/7 candidate
   keys failed `plain_cksum` (`out/p4/blockers.tsv`).
3. **Sparrow2 BootROM/mask-ROM:** `2ca3:0040` download-only, mask-ROM unreachable;
   requires SWD/JTAG or equivalent hardware primitive (`findings/sdr/sparrow2-maskrom-and-bootrom.md`).
4. **CEVA-X tooling:** TRACE32 blocked by Lauterbach portal login and licensed CEVA-X
   Front-End; E420Z SDK used for full listings/CFG/masks instead (`findings/dsp/tooling.md`).
5. **Frida/dynamic:** out of scope by workplan; zero N3 Frida artifacts.

## 5. Safety and repository hygiene

- Device-gated work was read-only or volatile RAM only: no flash/OTP/efuse/RPMB
  writes, no TX/PA/TXDFE activation, no persistent `/system`/`/vendor` modification.
- Radio was restored to stock `2ca3:1020`; live probe files were removed from device
  scratch after pulling.
- No vendor binaries, decrypted firmware or keys were copied into git; only text
  reports, the function index tag and updated documentation are in the repo.
- Baseline `findings/reversing/index/zv300-0900.csv.gz` was not overwritten; the closeout
  index is published as `zv300-0900-plus.csv.gz`.
