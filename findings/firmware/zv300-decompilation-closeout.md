# Goggles N3 (ZV300) `01.00.0900` — decompilation coverage closeout

**Date:** 2026-12-17  
**Baseline:** `ZV300 01.00.0900` build `29024`; cross-check `fw-1000` (`01.00.1000`)  
**Evidence labels:** STATIC (offline Ghidra/container analysis) · LIVE (read-only/volatile device tests) · EXTERNAL (public keys/tooling reports) · SUPERSEDED (raw P6 baseline)  
**Companion documents:** [workplan](zv300-decompilation-workplan.md) · [gap inventory](zv300-decompilation-gaps.md)  
**Merged index tag (new, baseline untouched):** [`findings/reversing/index/zv300-0900-plus.csv.gz`](../reversing/index/zv300-0900-plus.csv.gz)

## 1. Result in one table

| Metric | Value |
|---|---:|
| Programs in merged index | **646** |
| Function rows in merged index | **506,559** |
| Non-empty normalized body hashes | **506,558** (all 64-hex SHA-256) |
| Documented empty-hash rows | **1** — non-code `.rodata` false positive in `usr/bin/busybox` (`out/p9_allowed_failures.tsv`) |
| Residual allowed failures recovered after initial closeout | **14/15** (+ `fw-1000` extra recovered separately) |
| New programs beyond old `zv300-0900` 587-binary baseline | **60** |
| CEVA-X DSP type-1 code cells classified (7 variants) | **592,688** (1,037,600 raw container cells) |
| Plaintext Sparrow2 radio chunks recovered/verified | **48/48** sizes/SHA-256 and **48/48** `plain_cksum` verified (35/35 containers) via clean kickoff-skip capture (2026-12-18) |
| Non-ELF / data paths classified in manifest | **1,454 manifest rows** (1,612/1,612 paths) |

The old tag `zv300-0900.csv.gz` was not modified. The new tag adds the 16 legacy-only
AP ELF:er, the nested x86-64 busybox, retry results for the canonical failures, the
crash kernel `Image_k2`, the production kernel, live rootfs `/init` and
`/sbin/init_part`, the two raw MCU firmwares, all recoverable Sparrow2 radio images
(including the N3 radio LK), and the `fw-1000` OTA updater. CEVA-X DSP coverage is
reported separately as corrected record-container listings/CFG/masks (Ghidra has no CEVA-X processor).

**Post-closeout deep dives (2026-12-17):** see
[`zv300-post-closeout-deep-dives.md`](zv300-post-closeout-deep-dives.md) for residual
function recovery, the Sparrow2 checksum analysis, live OP-TEE TA/keyrepo/key-search
testing, and the corrected CEVA-X record-container analysis. A 2026-12-20 LIVE
evaluation of the SELinux-permissive SD-card OS is in
[`n3-sd-os-selinux-permissive.md`](n3-sd-os-selinux-permissive.md): it exposes more
AP-side proc/debugfs/files but does not reduce the external blockers below.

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
- **P1a retry:** all 11 canonical failed functions and the `fw-1000` extra have now
  been recovered. The first retry recovered `libew_gls.so` `0x60ffc00` and
  `media-launch-1.0` `0x128be0`; the post-closeout residual pass recovered the
  remaining 9 canonical P1 functions (`gps.default.so`, `libLLVM_android.so` ×2,
  `libduml_fastrtps.so` ×2, `omx_playertest`, `sh`, `simpleperf`,
  `unicore_fw_load`) plus the `fw-1000` `libapp_util.so` extra, using
  `analysis`-off/`stackvars`-off decompiler profiles and targeted no-analysis imports.
- **P1b legacy 16:** 14 ARM32 + 2 small AArch64 ELF:er indexed in `index/p1_legacy/`
  — **18,081 rows**; `iotop` recovered in the 64-hex re-export and `busybox`
  `FUN_001292ec` recovered in the residual pass; **0 code failures** in the final
  index.
- **P1c nested ramdisk:** 580/580 `ramdisk_k2.img` entries classified; ARM32
  `bin/busybox` matches `root/xbin/busybox`; unique x86-64 `usr/bin/busybox` indexed
  (**2,929 rows**). Its sole remaining empty row `0x004d2065` is a false positive in
  `.rodata` (file offset `0xd2065`, ASCII `"root login%s"`), not code.
- QA: `out/p1_report.md`, `out/p1/qa_p1.txt`, `out/p_residual_failures_report.md` —
  `errors=0`; final merged index has 0 P1 code failures (1 documented non-code
  false-positive row).

### P2 — Crash kernel and ramdisk
- `root/bin/Image_k2` imported as raw AArch64 at `0xffffffc010080000`:
  `index/p2_raw/Image_k2.csv` — **17,232 rows, 0 empty hashes**.
- `ramdisk_k2.img`: 580/580 entries classified with hashes/symlink targets.
- Evidence: `out/p2_report.md`.

### P3 — AP boot chain, production kernel, rootfs and AP-SCP
- Live read-only `/dev/fmem` dump of the production kernel: 29,839,360 B, SHA-256
  `f4d5fb7034a3098978cb05f72668cb3d1e87e75060dc811f93b2d9cbc4180e6e`; imported raw
  AArch64 at `0xffffffc010080000`: **32,146 rows, 0 empty hashes** (the
  `ffffffc010790ecc` block-structure collapse failure was recovered in the residual
  pass with `currentaction|decompile|analysis|off`).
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
- `gnssmodem.bin` (base `0x50000`): **626 rows, 0 empty hashes** (`0x55084` recovered
  in residual pass with `stackvars`-off + `maxBadData=100000`).
- `wcnmodem.bin` (base `0x100000`): **3,823 rows, 0 empty hashes** (`0x10ab14`
  recovered likewise).
- **External blocker:** `ss_dsp0/1.fw` (`IM*H dspimage/DIMG`) and `djita.ta` /
  `teeta.ta` (`IM*H TZTA`) require the N3-generation TBIE key. **320 unique candidate
  keys / 1,280 tests** produced 0 `plain_cksum` passes; live TA tests verified only
  signed-only containers and returned `0xffff000a`/zeroed output for encrypted
  targets; no keyrepo image exists on the unit and expanded local/public search found
  no keyrepo pack or newer key. Evidence: `out/p4_report.md`, `out/p4/blockers.tsv`,
  `out/tbie_keysearch_report.md`, `out/keysearch2_report.md`,
  `out/live_tbie_report.md`.

### P5 — Sparrow2 N3 radio: all variants, cores and LK
- **P5a:** 7 variant sets catalogued (35 core containers + `bootarea.img`) with hashes
  and chunk metadata (`in/radio_containers.tsv`). SDRH data parsed in P7.
- **P5b:** 48/48 plaintext chunks recovered for all 7 variants via volatile LK RAM
  staging (plus archived live `za530_lite`); unit restored to stock radio `2ca3:1020`;
  no flash/NVM/OTP writes. `out/p5_plaintext_manifest.tsv`: all 48 files exist, sizes
  match container chunk sizes, SHA-256 re-verified (`out/p5_qa.json`).
  Deduplication: 41 non-DSP chunks = 34 unique payloads (7 aliases: shared `scp_BLM0`
  and `za530_pro` CP2/L1C2 equal to `za530_lite`); 7 unique DSPs.
- **P5c:** all 42 ARM index CSVs (`index/p5_radio/`; **36 unique payloads** + 6 alias copies, including N3 LK): **41,609 rows on unique payloads** plus **415-row N3 radio LK** (`za530_lite__lk_BLLK.bin`, base `0x61100000`). Clean CP2 (`za530_lite`, `za530_pro`, `wa020`, `wa520`, `wa521`, `wa530`) and SCP (`za530_lite__scp_blm0`, `wa520__scp_BLM0`) chunks were re-indexed with Ghidra (`out/p5_clean_reindex_report.md`, `index/p5_radio_clean/`); `wa530__cp_CP2` `FUN_733d11f4` keeps the identical residual-retry body hash so the merged index has **0 P5 empty hashes**.
- **P5 checksum resolution (2026-12-18):** the earlier 22/35-container (29/48-chunk) mismatch analysis (`out/p5_checksum_deep_report.md`) is **SUPERSEDED**. LK dispatches per-core kickoff through a `tbb` table at `0x6110bcc8..0x6110bcd2` after decrypting staged chunks; setting `0x6110bcc8` (CP), `0x6110bcc9` (AP), `0x6110bccf` (L1C), `0x6110bcd2` (SCP) to `0x57` via the LK console skips core kickoff while `Verify success` still runs. Clean captures make **35/35 containers and 48/48 chunks match `plain_cksum`** (`out/p5_clean_capture_report.md`, `out/p5_plaintext_manifest_clean.tsv`, `out/p5_checksum_clean_verify.tsv`); old runtime-modified live dumps remain preserved under `plaintext/p5/`. QA `out/p5_qa.json`: `csv_files=42`, `aliases_ok=true`, `radio_lk_indexed=true`, `all_ok=true`.
- **P5d external hardware blocker:** BootROM `2ca3:0040` is download-only (`enuflag`
  acknowledged, read commands `R r M m X x` gave no response); mask-ROM is unreachable
  via LK/console without SWD/JTAG or an in-silicon read primitive. Evidence:
  `out/p5_report.md` P5d, `findings/sdr/sparrow2-maskrom-and-bootrom.md`.

### P6 — CEVA-X DSPs (all 7 variants)
- All 7 variant DSP plaintexts verified against container `plain_cksum`/BLLK size.
  The post-closeout deep dives corrected the container model: each `dsp_BLLK` is a
  typed 32-byte record container (type 1 code, type 2 data, type 0 terminator), not
  flat program memory. Corrected true type-1 code totals: **592,688 code cells**,
  **495,052 entries**, SDK baseline **142,441 recognized entries / 240,077 cells** and
  **352,611 unknown `.cells` (59.50 %)**, 37,403 NOP, 21,440 raw zero cells. A
  previously missed identical external type-1 record at **`0x73340000` (`0x520`, 656
  cells)** is present in every variant. Deep-dive #2 promotes conservative slot-aligned
  extensions to **146,845 recognized instruction entries / 248,127 cells** and
  classifies 11,007 `0x3Dxx` packet-header metadata cells, leaving **333,554 `.cells`**
  (-19,057 / -5.41 % vs SDK unknown); 0 parcel-alignment violations, 0 vector-check
  failures, mid-entry refs unchanged at 83 total. Raw P6 totals (1,037,600 cells /
  447,479 unknown) and prior extended totals are superseded.
- `za530_pro` differs from `za530_lite` by 1 byte at `0x2DD9C`; `wa520` vs `wa521` by
  1 byte at `0x2C17C`.
- Tooling: E420Z SDK primary path (`tests/test_sdk.py` → `simulated 10 examples / OK`,
  commit `4f6afae`); **TRACE32 blocked** by Lauterbach portal Keycloak login and a
  separately licensed CEVA-X Front-End, with no local archive.
- Evidence: `out/p6_deep2_report.md`, `out/p6_retry2/`, `out/p6_deep_report.md`,
  `out/p6_retry/`, `out/p6_report.md`, `listings/cevax_retry2/`,
  `findings/dsp/tooling.md` §8.

### P8 — Frida / dynamic
- Explicitly out of scope for static closure; no N3 Frida scripts, agents, traces or
  hit-lists exist. Dynamic N3 work used `LD_PRELOAD`, `s2_ap_hook`, DUML/blackbox, LK
  console and read-only probes. Evidence: `out/p8_report.md`.

### P9 — Merge, QA and publication
- `scripts/p9_finalize.py` merged baseline (`index/baseline_sha256.csv`, rehashed from
  canonical `decomp.c`), P1 retry/legacy/nested, P2, P3 kernel/rootfs, P4, P5 radio,
  residual retry (`index/p_residual_retry/`), clean P5 CP2/SCP reindex (`index/p5_radio_clean/`) and `fw-1000` OTA `update-binary` into
  `index/zv300-0900-plus.csv.gz`.
- QA: **647 programs, 506,559 rows, 506,558 non-empty 64-hex hashes, 1 empty-hash
  row** — the `usr/bin/busybox` `.rodata` false positive, explicitly labeled
  `FALSE_POSITIVE_NON_CODE` in `out/p9_allowed_failures.tsv`; `out/p9_summary.json`,
  `out/p9_report.md`, `out/p9_qa.json` (`qa_ok=true`).
- Hash convention: every non-empty row in the merged tag is a 64-hex SHA-256 of the
  normalized decompiled body (comments removed, whitespace collapsed); legacy/nested
  projects were re-exported to the same convention and all retry/residual bodies were
  hashed with it.
- The old `findings/reversing/index/zv300-0900.csv.gz` is untouched; the new tag in
  `findings/reversing/index/zv300-0900-plus.csv.gz` is from this final QA'd merge.
- Docs updated: `zv300-decompilation-gaps.md`, `zv300-decompilation-workplan.md`,
  `decompilation-map.md`, `zv300-firmware-matrix.md`,
  `zv300-post-closeout-deep-dives.md`, `reversing/README.md`, `dsp/tooling.md`,
  `findings/README.md`.

## 3. Documented allowed failures in the merged index (1)

| Program | Rows | Status / reason |
|---|---:|---|
| `usr/bin/busybox` (x86-64 nested) | 1 | **`FALSE_POSITIVE_NON_CODE`**: `0x004d2065` lies in `.rodata` at file offset `0xd2065` (ASCII `"root login%s"`); Ghidra's function is a decode of string bytes, not executable code |

The previous 14 allowed code failures (11 canonical P1 retries, legacy `busybox`,
production kernel, `gnssmodem`, `wcnmodem`, `wa530__cp_CP2`) were recovered in the
post-closeout residual pass, and the `fw-1000` extra `libapp_util.so` `0x36f440` was
also recovered separately outside the N3 `01.00.0900` index. Evidence:
`out/p_residual_failures_report.md`, `out/p_residual/qa.json`,
`out/p9_allowed_failures.tsv`.

## 4. External blockers (never claimed as decompiled)

1. **AP boot chain inner-layer encryption:** `boot0/1` (`BLLK`/`BLFA`/`M7FW`),
   `normal(/2)` (`KERN`/`KN01..KN16`/`LRFS`/`LDTB`; production kernel and live rootfs
   were recovered separately via read-only device dump), `tos(/2)` (`LATF`/`TZOS`), AP
   `scp(/2)` (`BLM0`). No plaintext route found; hashes recorded in `out/p3_report.md`.
2. **N3-generation TBIE key:** `ss_dsp0/1.fw` and `djita.ta`/`teeta.ta`; 320
   unique candidates / 1,280 tests failed `plain_cksum`, expanded local/public search
   found no keyrepo image or newer key, and live TA verification returned only zeroed
   output / `0xffff000a` for encrypted containers (`out/p4/blockers.tsv`,
   `out/tbie_keysearch_report.md`, `out/keysearch2_report.md`, `out/live_tbie_report.md`).
3. **Sparrow2 BootROM/mask-ROM:** `2ca3:0040` download-only, mask-ROM unreachable;
   requires SWD/JTAG or equivalent hardware primitive (`findings/sdr/sparrow2-maskrom-and-bootrom.md`).
4. **CEVA-X tooling:** TRACE32 blocked by Lauterbach portal login and licensed CEVA-X
   Front-End; E420Z SDK used for full listings/CFG/masks; conservative extensions leave
   333,554 `.cells` explicit (`findings/dsp/tooling.md`).
5. **Frida/dynamic:** out of scope by workplan; zero N3 Frida artifacts.

## 5. Safety and repository hygiene

- Device-gated work was read-only or volatile RAM only: no flash/OTP/efuse/RPMB
  writes, no TX/PA/TXDFE activation, no persistent `/system`/`/vendor` modification.
- Radio was restored to stock `2ca3:1020`; live probe files were removed from device
  scratch after pulling. Live TA probing verified signed-only `.fw.sig` files but did
  not extract keys or decrypt TBIE targets; direct `cmd1` `fw_util_load` on
  `ss_dsp0.fw` caused OPTEE panics/device resets, and reading TZASC-protected
  `0x3ba00000` caused a reset — both are documented and should not be repeated
  without the stock DSP/preparation path.
- No vendor binaries, decrypted firmware or keys were copied into git; only text
  reports, the function index tag and updated documentation are in the repo.
- Baseline `findings/reversing/index/zv300-0900.csv.gz` was not overwritten; the closeout
  index is published as `zv300-0900-plus.csv.gz`.
