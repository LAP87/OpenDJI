# Goggles 3 (ZV902) static decompilation closeout — fw 1400 live set, radio variants and residual recovery (2026-12-20)

**Evidence:** STATIC (offline Ghidra 12.2 headless and local artifact exports;
no device access). **Baseline:** `ZV902 01.00.1400` extracted system/vendor
trees plus the live `g3-1400-live` Sparrow2 plaintext set, the decrypted
`zv902-*` radio variant sets, the decrypted `ddd-*` older-release sets, the G3
crash kernel/ramdisk and the older `vendor.img` partitions.

**Merged additive index:**
[`findings/reversing/index/zv902-1400-plus.csv.gz`](../reversing/index/zv902-1400-plus.csv.gz)
— **966 programs, 689,598 rows, 522,548 named symbols, 1 documented empty
hash** (the known non-code `.rodata` false positive in the x86-64 ramdisk
busybox). The older `fw-1400zv902.csv.gz` (845 programs, 509,400 named-only
rows) is left untouched.

## 1. Coverage summary

| Area | Programs | Rows | Empty hashes | Notes |
|---|---:|---:|---:|---|
| System/vendor AArch64 ELF (incl. recovered 32-bit ELFs and `update-binary`) | 859 | 548,065 | 0 | `g3-full/fw-1400zv902` closure tree; 64-hex SHA-256 normalized bodies; all 17 substantive failures recovered by residual retry |
| Sparrow2 live radio ARM cores + LK (`1400`) | 7 | 7,618 | 0 | AP, CP, CP2, L1C, L1C2, SCP, LK; raw Thumb Ghidra imports; CP2 re-indexed at corrected base `0x733CA000` |
| Radio variant cores + older bootloaders (`zv902-*`, `ddd-*`) | 50 | 53,891 | 0 | 43 unique variant payloads across the nine `zv902-*` sets + 7 older `ddd-*` bootloader LKs; 3 CP2 failures recovered with `GHIDRA_MAX_BADDATA=100000` |
| Historical `ddd-*` radio ARM payloads (2026-12-20) | 47 | 59,882 | 0 | 11 `ap_BLLK`, 11 `cp_BLLK`, 7 `cp_CP2`, 11 `l1c_BLLK`, 7 `l1c_L1C2`; all remaining unindexed historical `ddd-*` non-DSP ARM payloads; 1 CP2 residual recovered |
| `Image_k2` (crash kernel) | 1 | 17,154 | 0 | G3-specific raw AArch64 kexec crash kernel at `0xffffffc010080000` |
| `usr/bin/busybox` (ramdisk_k2) | 1 | 2,929 | 1 | x86-64 ELF inside `ramdisk_k2.img` (identical to N3); one non-code `.rodata` false positive |
| `g3_vendor_0029__iriscfg` (older vendor partition) | 1 | 59 | 0 | only vendor ELF in `0029`–`1300` not byte-identical to the 1400 corpus |
| **Total** | **966** | **689,598** | **1** | additive G3 closeout tag |

### System/vendor closure (859 programs, 0 empty hashes)

Hash convention: 64-hex SHA-256 of the normalized decompiled body (comments and
whitespace stripped), matching the N3/G2 closeout convention. The 859
directories contain 548,065 rows. The 17 failed rows from the original
`fw-1400` export were recovered in this pass:

- Fresh no-analysis imports + targeted `ResidualImportPrep.java` /
  `ResidualRetry.java` with the decompiler `analysis` group disabled
  (`GHIDRA_EXTRA_OPTIONS="currentaction|decompile|analysis|off"`,
  `GHIDRA_MAX_BADDATA=100000`) recovered 13 functions:
  `libaaa.so` (`init_lens_parameters`), `libapp_util.so`
  (`_GLOBAL__sub_I_DDSTopicsData.cpp`), `libclang_rt.ubsan_standalone-aarch64-android.so`
  (`parse_type`, `parse_expression`), `libduml_fastrtps.so`
  (`acked_changes_set`), `libew_gls.so`
  (`DuMenuItemsItemCollection_MenuItemDataByEnum`), `libopencv_java3.so`
  (`stereoCalibrate`, `FUN_00d9baf4`), `libsqlite.so` (`sqlite3VdbeExec`),
  `media-launch-1.0` (`_GLOBAL__sub_I_MediaParseLaunch.cpp`),
  `omx_playertest` (`main`), `sh` (`expand`) and `libLLVM_android.so`
  0x0066c3bc (`DAGCombiner::visit`).
- `libLLVM_android.so` 0x00ad5af8 (`InstVisitor::visit`, 44 B jump-table
  dispatcher) timed out from both fresh no-analysis and analysis-off runs, and
  was recovered in 95.7 s from the existing fully analyzed
  `g3-full/projects/fw-1400zv902__libLLVM_android.so` project with
  `GHIDRA_MAX_BADDATA=100000`.
- Three failures were in binaries byte-identical (SHA-256) to the N3 corpus and
  reuse the published N3 recovered body hashes: `busybox` 0x001292ec
  (`40b4ae29…`), `iotop` 0x0008faec (`70d36fc2…`) and `simpleperf` 0x00314834
  (`564d1e52…`).
- All recovered body hashes were independently recomputed from the saved C
  bodies with the shared comment/whitespace normalizer (17/17 match, 0
  mismatches); consolidated rows are saved in
  `/home/lenny/.opendji-safe/g3-gap-2026-12-20/residual/residual_recovered_g3.csv`.

This pass also includes the earlier recovered `secilc` (851 functions), `logd`
(643; two variants), `su` (50; two variants) and all 14 ELF32 binaries across
the eight G3 releases recorded in
[`zv902-decompilation-gaps.md`](zv902-decompilation-gaps.md).

### Radio ARM cores — live `1400` set (7 programs, 7,618 rows, 0 empty hashes)

Ghidra 12.2 headless raw imports (`ARM:LE:32:v7`, Thumb seeded from the vector
table or `TMode=1` for overlays); full per-function normalized-body hashes:

| Program | Source plaintext | Base | Rows | Notes |
|---|---|---:|---:|---|
| `g3_1400__ap_BLLK.bin` | `ap_BLLK.bin` | `0x400` | 1,707 | FreeRTOS AP (Cortex-M7) |
| `g3_1400__cp_BLLK.bin` | `cp_BLLK.bin` | `0x0` | 2,687 | MAC/RRM core |
| `g3_1400__cp_CP2.bin` | `cp_CP2.bin` | `0x733CA000` | 437 | overlay; re-indexed at corrected base; `FUN_733d11f4` recovered with `GHIDRA_MAX_BADDATA=100000` |
| `g3_1400__l1c_BLLK.bin` | `l1c_BLLK.bin` | `0x0` | 976 | PHY controller |
| `g3_1400__l1c_L1C2.bin` | `l1c_L1C2.bin` | `0x73018000` | 1,207 | RF front-end overlay |
| `g3_1400__scp_BLM0.bin` | `scp_BLM0.bin` | `0x0` | 190 | Cortex-M0-class SCP |
| `g3_1400__lk_BLLK.bin` | `g3-lk.bin` | `0x61100000` | 414 | radio LK; matches prior mask-ROM function count |

**CP2 base correction (2026-12-20):** the earlier pass imported
`g3-1400-live/cp_CP2.bin` at `0x73078000`; the firmware signer chunk header
`cp_CP2.ini` specifies `address=733CA000`. The payload was re-indexed at
`0x733CA000`: 437 rows at the same offsets, 54 body hashes (and `FUN_` names)
changed because absolute address references in the decompiled bodies moved,
and the failed `0x733d11f4` row was recovered (`dd5d9192…`). All old
`0x7307…` CP2 rows have been removed from the plus index.

Raw Ghidra scripts used: `SeedThumb.java` / `SetThumbAll.java`,
`ExportIndexRetry.java`, and `ResidualRetry.java` for the CP2 retry. Local
outputs (raw CSVs, failure lists, logs and projects) remain under
`/tmp/opencode/g3gap/`.

### Radio variant cores and older bootloaders (50 programs, 53,891 rows, 0 empty hashes)

All unique non-DSP radio ARM payloads across the nine `zv902-*` variant sets
(`base`, `wa020`, `wa140`, `wa233`, `wa520`, `wa521`, `wa530`, `wm1695`,
`za530_lite`) plus the seven older `ddd-*` bootloader `BLLK` images were
deduplicated by SHA-256 and index-swept (51 jobs including the corrected live
CP2). The `ddd-*` non-bootloader payload hashes are all duplicates of the live
or `zv902-*` payloads. The sweep produced 54,328 rows across 57 unique radio
programs (7 live + 50 new) and 61,509 total radio rows.

### Historical `ddd-*` radio payloads (47 programs, 59,882 rows, 0 empty hashes)

A follow-up 2026-12-20 dedupe of all plaintexts in `decrypted-all/ddd-*`,
`zv902-*` and `g3-1400-live` counted **117 unique G3 core payloads = 96 ARM
non-DSP + 21 DSP (`dsp_BLLK`)** (21 `ap`, 36 `cp`, 37 `l1c`, 2 `scp`). The
existing sweep covered 49 of the 96 ARM core payloads; the remaining **47 unique
historical `ddd-*` ARM payloads** were indexed with the same raw Thumb pipeline:

| Component | Programs | Rows | Named | Empty hashes |
|---|---:|---:|---:|---:|
| `ap_BLLK` | 11 | 16,592 | 0 | 0 |
| `cp_BLLK` | 11 | 25,421 | 88 | 0 |
| `cp_CP2` | 7 | 671 | 0 | 0 |
| `l1c_BLLK` | 11 | 10,276 | 86 | 0 |
| `l1c_L1C2` | 7 | 6,922 | 0 | 0 |
| **Total** | **47** | **59,882** | **174** | **0** |

One CP2 function (`ddd-1300__cp_CP2_8d6c983e.bin` `FUN_733d11f4`) was recovered
with `ResidualRetry.java` / `GHIDRA_MAX_BADDATA=100000`; 0 failures/empty hashes
remain. Merged with the prior 919 programs the published
`zv902-1400-plus.csv.gz` is now **966 programs / 689,598 rows / 522,548 named /
1 documented empty hash** (0 binary/addr collisions; all 47 input SHA-256,
hashes, ordering and sample bodies independently verified). Manifest, report,
per-program CSVs and projects are at
`/home/lenny/.opendji-safe/g3-gap-2026-12-20/historical-radio/`. Total radio
coverage is now **104 programs / 121,391 rows** (7 live + 50 variant/bootloader +
47 historical) with 0 empty hashes.

| Group | New programs | Rows | Notes |
|---|---:|---:|---|
| `ap_BLLK` variants | 9 | 13,647 | `base`, `wa020`, `wa140`, `wa233`, `wa520`, `wa521`, `wa530`, `wm1695`, `za530_lite` |
| `cp_BLLK` variants | 9 | 20,551 | same nine variants |
| `cp_CP2` variants | 7 | 977 | unique overlays; bases `0x73078000` or `0x733CA000` per `.ini` |
| `l1c_BLLK` variants | 9 | 8,177 | same nine variants |
| `l1c_L1C2` variants | 8 | 7,426 | eight unique overlays (two variants share a payload) |
| `scp_BLM0` shared variant | 1 | 228 | shared by `base`, `wa020`, `wa520` etc. |
| `ddd-*` bootloader `BLLK` (`0029`–`1300`) | 7 | 2,885 | 410–414 rows each; older radio LK images |

- Manifest (51 payloads, source refs, bases, SHA-256):
  `/home/lenny/.opendji-safe/g3-gap-2026-12-20/variants/p5_variants_manifest.json`.
- Three CP2 failures were recovered read-only from the existing raw Thumb
  projects with `ResidualRetry.java`, `GHIDRA_MAX_BADDATA=100000`
  (0.37–0.38 s each):
  `g3_1400__cp_CP2.bin` 0x733d11f4 (`dd5d9192…`),
  `zv902-wa530__cp_CP2.bin` 0x733d11f0 (`efef5ac5…`) and
  `zv902-za530_lite__cp_CP2.bin` 0x733d11f4 (`55860def…`).
- All variant rows carry 64-hex normalized-body hashes; the corrected live CP2
  rows replace the old wrong-base rows in the plus index.

### Crash kernel `Image_k2` and `ramdisk_k2.img`

- `root/bin/Image_k2` (`5,212,168 B`, SHA-256
  `bbde599e…`): G3-specific raw AArch64 kernel image, different build string
  (`#3 SMP PREEMPT_RT Tue Jun 9 03:42:46 CST 2026`, build `32055`) and different
  hash from N3's crash kernel. Imported at base `0xffffffc010080000` with entry
  points `0xffffffc010080000` (`Image_k2_code0`) and `0xffffffc0104f0000`
  (`stext`); **17,154 rows, 0 failures, 0 empty hashes**.
- `root/bin/ramdisk_k2.img` (`1,717,613 B`, SHA-256
  `3b144c6a36f015059cea7cc6339e005fc76d7e5efddbdabe661d9e06f24db2bb`):
  byte-identical to the N3 ramdisk (580 cpio entries: 7 regular files, 14
  directories, 559 symlinks). The x86-64 `usr/bin/busybox` (`972,400 B`,
  SHA-256 `19c6d2e57e8d6be4…`) is indexed as 2,929 rows; its one empty-hash row
  (`0x004d2065`, `FUN_004d2065`) is a documented non-code `.rodata` false
  positive (`"root login%s"`). The ARM32 `/bin/busybox` duplicate is already
  represented by `busybox` in the 14-ELF32 closure rows.

### Older vendor partitions (`0029`–`1300`)

The seven older `vendor.img` files in the firmware archive had invalid ext4
superblocks because they had been built from `vendor.new.dat` with the wrong
stream/header handling. They were rebuilt with the local `sdat4img.py`
(`vendor.transfer.list` + `vendor.new.dat` → `artifacts/fw-<ver>zv902/vendor_fixed.img`)
and extracted with `debugfs rdump` into `root_vendor/` for all seven releases
(`0029`, `0100`, `0200`, `0300`, `0900`, `1000`, `1300`).

| Release | Vendor files | Bytes | ELF files | Radio variant dirs |
|---|---:|---:|---:|---|
| `0029` | 164 | 41,743,784 | 17 | `wa140`, `wa233`, `wa520` |
| `0100` | 164 | 41,743,884 | 17 | `wa140`, `wa233`, `wa520` |
| `0200` | 164 | 41,746,185 | 17 | `wa140`, `wa233`, `wa520` |
| `0300` | 192 | 47,626,438 | 14 | + `wa234`, `wa521`, `wm1695` |
| `0900` | 201 | 47,987,294 | 11 | + `za530_lite`, `za530_pro` |
| `1000` | 216 | 49,858,754 | 11 | + `wa020` |
| `1300` | 238 | 51,789,689 | 11 | + `wa530` |

- Full per-file manifest (1,339 rows: path, size, SHA-256, kind):
  `/home/lenny/.opendji-safe/g3-gap-2026-12-20/vendor_inventory.tsv`.
- **All 19 unique vendor ELF hashes** across the seven releases were compared
  to the `fw-1400` corpus: 18 are byte-identical to already-indexed system or
  vendor binaries (including `android.hardware.configstore@1.1-service`,
  `irisdbgc`, `irisdbgd`, `libhwminijail.so`, `libpwirispq.so`,
  `libpwirisPCSce.so`, `libpwirismcfcheck.so`, the `liblcs*` family, GNSS and
  `npidevice` libraries).
- The single new ELF is the old vendor `bin/iriscfg` (`68,656 B`, SHA-256
  `01b0214184273abbfa1f4184d567dae6700a5c1ceb8fb6d887a8ed4878860708`, present
  in `0029`/`0100`/`0200`; the 1400 system copy has a different hash). It was
  Ghidra-indexed as `g3_vendor_0029__iriscfg`: **59 rows, 0 failures**, and
  folded into the plus index.
- Firmware files in the extracted vendor trees are inventoried in the local
  manifest (63/63/63/93/103/113/123 firmware/radio/TA/bitstream files per
  release); the new radio variant directories appear at `0300`/`0900`/`1000`/
  `1300` as listed above.

## 2. CEVA-X DSP status

DSP disassembly/segmentation is separate from the Ghidra function index:
see [`../dsp/g3-verification.md`](../dsp/g3-verification.md) and
[`../dsp/g3-segmentation.md`](../dsp/g3-segmentation.md). All ten G3 `dsp_BLLK`
images are DJI CEVA record containers; their type-1 code segments are reassembled
at true logical addresses (main `0x0` plus a byte-identical 1,312 B loader at
`0x73340000`, SHA-256 `35eb2ce4…`) and decoded with the external CEVA-X SDK
(commit `71dff17`); type-2 data segments are kept separate. Record-aware
`g3-1400-live` (66 records) has 89,936 code cells / 75,212 linear entries:
21,857 recognized entries, 53,355 unknown `.cells`, 6,350 `nop`, 1,975 calls
(1,841 in-code + 134 out-of-code), 1,728 branches, 113 loops, 323 returns, 673
stack ops; 361 in-code primary function targets (253 linear-recognized, 103
linear-unknown, 5 self-branch vector stubs) plus 1,329 branch-only and 56
out-of-code targets, and 15 vector stubs. Targeted decoding recognizes 258/361
primary entries; the bit-14 fallback resolves 10 (93 entry-undecodable);
width-aware opaque traversal gives 19 complete / 263 partial / 74 undecodable /
5 other bodies (1,218 recognized instructions + 533 opaque), and adding
optimistic 1–4-cell resync gives 83/265/8/5 (4,947 instructions, 933
steps/1,867 skipped cells); traversal is segment-aware and includes the 9 loader
primaries per variant. Unknown cells form 11,196 distinct record-aware run
patterns (top `F800` 2,551, `8737 E01E` 1,551, `3C81` 1,074, `CFEA` 797,
`873A 49E6` 796); top-150 occurrences are 55.9% verified width 1/2. Across ten
variants, lead-width validation on 145,386 one-cell and 14,050 two-cell
SDK-decoded entries found 0 violations (`1400`: 15,688 / 1,473 / 0); verified
widths classify `8737 E01E`/`873A 49E6`/`873A 69E6`/`8FEA`/`B3C8` as 2-cell and
`3C81` as 1-cell, while `CFEA`/`C728`/`C72C` remain width-ambiguous. A motif
follow-up (`../dsp/g3-motif-encodings.md`) solves the `0x3Dxx` packet-header
grammar (15,469/15,469 starts), retires the `F4xx`–`FBxx` packet-control label
(`F8xx`/`F9xx` 4-cell prefixes; `F5xx`/`F6xx`/`F7xx`/`FBxx` ordinary 2/3-cell),
validates the `8FEA` operand layout, finds `4C0B` is never an instruction start,
and identifies extension-only cells (`3BFE`/`3801`/etc.). The earlier
flat-file-offset DSP figures (45,889 / 66,924 /
1,972 / 353) are superseded by this record-container correction. A historical
container sweep over all 56 `dsp` plaintexts in `ddd-*`/`g3-1400-live`/`zv902-*`
yields 21 unique hashes = 10 covered G3 + 9 additional G3-layout images (each
byte-identical in main code to a covered twin, differing by 1 byte in type-2
data) + 2 N3-layout images; all 21 share the identical 1,312-byte loader
(`35eb2ce4…`). The three new G3 1600 payloads (`universal`/`wa030`/`wa530`)
carry a distinct 1,312-byte loader (`e3335f60…`) at the same address; their
boundary-v2/primary-v2 metadata is in `../dsp/g3-dsp-boundary-v2.md` §4 and
`../dsp/data/g3-dsp-1600-*.csv`. Full function bodies and execution remain open.

## 3. Remaining static/hardware work

### Closed 2026-12-20: older-release system matrices

The 2026-12-12/13 disk-full incident (`Enheten är full`) left 120 older
`g3-matrix` exports truncated/corrupted across `0029` (26), `0100` (34),
`0200` (59) and `0300` (1). **91 exports** were restored byte-for-byte from
clean same-SHA sibling releases; **29 exports** with no clean sibling were
cleanly re-exported with full Ghidra analysis + `ExportDecomp`. The remaining
**138 failed rows** across all 8 releases (121 older + 17 `fw-1400`) were
recovered from verified bodies: 88 from fw-1400/N3/residual donor bodies, 42
via targeted `ResidualRetry` jobs (including older `libLLVM_android.so`
`visit` 44 B via a full-analysis project and `fw-0200` `libaaa.so`
`init_lens_parameters`), and 8 from same-SHA sibling bodies. All
`index.csv` `ok=1` rows now have matching `decomp.c` headers.

Rebuilt `artifacts/g3-matrix/index/*.json` + `matrix.json`: **8 versions, 6,758
binaries, 4,153,305 functions/rows, 0 failed rows** (+4,753 ok functions versus
the pre-repair totals: +3,912 previously missing rows in repaired exports +
841 previously failed rows). Originals, repair manifests and before/after
counts are in `/home/lenny/.opendji-safe/g3-gap-2026-12-20/`
(`older-g3matrix-diskfull-originals.tar.gz`, `older-g3matrix-recovery/`,
`g3-matrix-index-before/`, `g3-matrix-index-after/`). Re-running
`p9_rehash_g3.py`/`p9_finalize_g3.py` after the
fw-1400 tree recovery reproduces the previous 919-program snapshot
(629,716 rows / 522,374 named / 1 empty hash); adding the 47 historical-radio
programs via the historical-radio finalize script gives the published
**966 programs / 689,598 rows / 522,548 named / 1 empty hash**.

- Only 1 documented empty hash remains in the plus index: the non-code
  `.rodata` false positive `usr/bin/busybox` 0x004d2065. All 17 substantive
  `fw-1400` system/vendor failures, all 3 radio CP2 failures and all older
  `g3-matrix` system failures are recovered.
- **Closed 2026-12-20:** CP LK full-body export and raw MCU/GFSK indexing.
  All **414 / 414** LK function bodies were exported from the existing read-only
  `g3_1400__lk_BLLK.bin` Ghidra project into
  [`../reversing/raw/g3-maskrom/decompiled/`](../reversing/raw/g3-maskrom/decompiled/)
  (`0x<addr>_<name>.c`; every normalized body hash matches the 414-row index CSV;
  0 failures/empty; 38 earlier annotated files retained, the one differing body
  `0x611076fc` replaced with the index-matching export). The seven older
  `ddd-*` bootloader LK projects were also exported read-only (2026-12-20):
  **2,885/2,885** bodies, 0 empty/failures, every normalized hash matching the
  `p5_variants` index CSVs (three release sets: `0029`=`0100`=`0200` 410,
  `0300` 413, `0900`=`1000`=`1300` 414; union 1,113 unique bodies, 7 shared by
  all seven); bodies preserved locally under
  `/home/lenny/.opendji-safe/g3-gap-2026-12-20/lk-bodies/older-ddd/`.
  Raw ARM Thumb MCU firmware: **GNSS `gnssmodem.bin`** @ `0x50000` **644 rows**,
  **WCN `wcnmodem.bin`** @ `0x100000` **4,064 rows**, **GFSK `1403`** @ `0x1000`
  **346 rows** (base corrected from `.ini` `0`; reset/vector/literal-to-AES
  evidence) = **5,054 rows, 0 failures, 0 empty hashes** (fallbacks: GNSS 1
  `stackvars_off`; WCN 4 = 3 `maxbaddata` + 1 `stackvars_off`); published in
  [`../reversing/raw/g3-mcu/index.csv.gz`](../reversing/raw/g3-mcu/index.csv.gz)
  with full `decomp.c`/logs preserved at
  `/home/lenny/.opendji-safe/g3-gap-2026-12-20/mcu-raw/`.
- **Closed 2026-12-20:** full G3 `01.00.16.00` (build 38460 / DJI `10.00.67.17`)
  tree was obtained via DJI Assistant 2 upgrade + root ADB pull
  (`/home/lenny/.opendji-safe/g3-1600-full/full/`, 2,156 canonical files,
  745,300,213 B) and swept: 1,007 ELF files (840 unique SHA-256), 1,920 paths
  unchanged vs 1400, 213 changed (133 ELF + 80 non-ELF), 23 new, 32 removed;
  **135 changed/new unique ELFs Ghidra-decompiled: 136,274 rows, 0
  failures/empty** (77 ET_DYN + 58 `.ko` ET_REL; 13 reused partial + 122 new,
  4 timeouts recovered) in
  [`../reversing/index/fw-1600-full.csv.gz`](../reversing/index/fw-1600-full.csv.gz);
  Iris6 13/13 identical, DSPF 6/6 changed, sparrow2 122 files = 49 unchanged /
  53 changed / 20 new (`universal`, `wa030`), root == `za530_pro`, both TAs
  changed, 39/39 known-hash checks pass. See
  [`zv902-1600-full.md`](zv902-1600-full.md).
- **Closed 2026-12-20 (1600 radio):** all **60/60** IM*H/TBIE Sparrow2 radio
  containers from the 1600 tree decrypted into 86 chunks (both DJI checksums
  verified; 62 files skipped by the offset-0 sweep, including `bootarea.img`
  whose `IM*H` container is at `+0x400`), **68 unique plaintexts = 48 existing +
  4 FreeFPV + 20 new (17 ARM/Thumb + 3 DSP)**. Root/`za530_pro`, `wa020`,
  `wa140`, `wa233`, `wa520`, `wa521`, `wm1695` and `za530_lite` match 1400
  plaintexts; `universal`/`wa030` are new and `wa530` changed, all three adding
  `L1C3` at `0x731D8000`. The 17 new ARM payloads were Ghidra-indexed:
  **23,589 rows, 45 named, 0 empty hashes/failures** (3 residuals recovered) in
  [`../reversing/index/zv902-1600-radio-new.csv.gz`](../reversing/index/zv902-1600-radio-new.csv.gz);
  the 3 new DSP payloads are 66-record CEVA containers (44 type-1 / 21 type-2,
  2/6 segments). See [`zv902-1600-radio.md`](zv902-1600-radio.md).
- **Closed 2026-12-20 (1600 crash kernel):** the changed 1600 `Image_k2`
  differs from 1400 in only **161 metadata bytes** (version/release banners,
  build-id note, embedded empty-initramfs cpio mtimes; **0 function-body
  bytes**), with **35,923 identical kallsyms symbols** and **17,154 Ghidra
  rows / 0 failures/empty** (7 string-literal-only body changes vs 1400) in
  [`../reversing/index/fw-1600-image-k2.csv.gz`](../reversing/index/fw-1600-image-k2.csv.gz);
  System.map in [`data/zv902-1600-image-k2-System.map.gz`](data/zv902-1600-image-k2-System.map.gz);
  notes in [`zv902-1600-image-k2.md`](zv902-1600-image-k2.md).
- **Blockers closeout (2026-12-20):** encrypted SoC containers
  (`normal`/`tos`/`scp`/`bootarea`; outer `+0x400` container parsed for
  `bootarea`, inner layer blocked), TEE TAs (`djita`/`teeta`) and DSPF payloads
  remain key/TEE/OTP-blocked. All **23/23** audit containers parse and pass
  keyless `encr_cksum` verification; six published o-gs `TBIE` keys fail
  `plain_cksum`; prior key-search is 320 candidates / 1,280 attempts / 0 PASS.
  See [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md) and
  [`data/zv902-blockers-closeout.csv`](data/zv902-blockers-closeout.csv).
  (`CPLD` is a non-code bitstream; GNSS/WCN/GFSK are indexed; Iris6 format is
  parsed in [`zv902-iris6-firmware.md`](zv902-iris6-firmware.md).) The
  older-release `za530_pro` radio variant is not missing: its ciphertext
  duplicates `g3-1400-live` (manifest `dup_of`), so
  `decrypted-all/zv902-za530_pro/` is empty only by ciphertext dedupe; older
  `ddd-*`/`fw1000-za530_pro` decrypted outputs also exist locally.
- DSP exact function-body recovery, CFG semantics and the load/execute path
  remain open (not key-blocked; see
  [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md) §5). Closed
  offline in the audit: 1600 new-payload boundary/primary-v2 metadata and N3
  record-aware recount ([`../dsp/data/n3-dsp-record-analysis.csv`](../dsp/data/n3-dsp-record-analysis.csv)).

## 4. Reproduce

```sh
# Ghidra raw radio imports (ARM Thumb, bases above) -> per-program CSVs
python3 /tmp/opencode/g3gap/scripts/p5_decompile_radio_g3.py --workers 2
# Deduplicated radio variants + older ddd bootloaders -> index/p5_variants
python3 /tmp/opencode/g3gap/scripts/p5_decompile_g3_variants.py --workers 4 --timeout 600
# Residual retries for fw-1400 system/vendor failures (fresh no-analysis imports)
python3 /tmp/opencode/g3gap/scripts/p5_residual_g3.py --profile analysis_off --timeout 600
# CP2 maxBadData retry on existing p5_variants raw Thumb projects (3 rows)
# System/vendor 64-hex rehash and merge with radio/core/variant CSVs
python3 /tmp/opencode/g3gap/scripts/p9_rehash_g3.py
python3 /tmp/opencode/g3gap/scripts/p9_finalize_g3.py
# Crash kernel: SetEntryP2/FixEntryP2 import sequence + ExportIndexRetry
# (base 0xffffffc010080000, entries 0xffffffc010080000 and 0xffffffc0104f0000)
# Older vendor images: sdat4img.py + debugfs rdump to root_vendor/;
# old vendor iriscfg exported as g3_vendor_0029__iriscfg (59 rows)
# Older-release system repair/recovery (2026-12-20): restore 91 disk-full
# exports from clean same-SHA siblings, re-export 29 with ExportDecomp,
# recover 138 failed rows, then rebuild all 8 g3-matrix JSON indexes:
cd /home/lenny/Projekt/opendji-archive
python3 tools/rev/build_index.py --base artifacts/g3-matrix
```
