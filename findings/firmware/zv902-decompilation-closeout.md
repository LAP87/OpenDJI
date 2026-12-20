# Goggles 3 (ZV902) static decompilation closeout — fw 1400 live set (2026-12-20)

**Evidence:** STATIC (offline Ghidra 12.2 headless and local artifact exports;
no device access). **Baseline:** `ZV902 01.00.1400` extracted system/vendor
trees plus the live `g3-1400-live` Sparrow2 plaintext set.

**Merged additive index:**
[`findings/reversing/index/zv902-1400-plus.csv.gz`](../reversing/index/zv902-1400-plus.csv.gz)
— **869 programs, 575,825 rows, 522,224 named symbols, 18 documented empty hashes**.
The older `fw-1400zv902.csv.gz` (845 programs, 509,400 named-only rows) is left
untouched.

## 1. Coverage summary

| Area | Programs | Rows | Empty hashes | Notes |
|---|---:|---:|---:|---|
| System/vendor AArch64 ELF (incl. recovered 32-bit ELFs and `update-binary`) | 859 | 548,065 | 17 | `g3-full/fw-1400zv902` closure tree; 64-hex SHA-256 normalized bodies |
| Sparrow2 radio ARM cores + LK | 7 | 7,618 | 0 | AP, CP, CP2, L1C, L1C2, SCP, LK; raw Thumb Ghidra imports |
| `Image_k2` (crash kernel) | 1 | 17,154 | 0 | G3-specific raw AArch64 kexec crash kernel at `0xffffffc010080000` |
| `usr/bin/busybox` (ramdisk_k2) | 1 | 2,929 | 1 | x86-64 ELF inside `ramdisk_k2.img` (identical to N3); one non-code `.rodata` false positive |
| `g3_vendor_0029__iriscfg` (older vendor partition) | 1 | 59 | 0 | only vendor ELF in `0029`–`1300` not byte-identical to the 1400 corpus |
| **Total** | **869** | **575,825** | **18** | additive G3 closeout tag |

### System/vendor closure (859 programs)

Hash convention: 64-hex SHA-256 of the normalized decompiled body (comments and
whitespace stripped), matching the N3/G2 closeout convention. The 859
directories contain 548,048 ok rows and 17 failed rows (all documented in
`/tmp/opencode/g3gap/out/zv902-1400-allowed_failures.tsv` locally):

- `libLLVM_android.so` 2, `libclang_rt.ubsan_standalone-aarch64-android.so` 2,
  `libopencv_java3.so` 2
- `libaaa.so`, `libapp_util.so`, `libduml_fastrtps.so`, `libew_gls.so`,
  `libsqlite.so`, `media-launch-1.0`, `omx_playertest`, `sh`, `simpleperf`
  (1 each)
- ELF32 residual failures: `busybox` `0x001292ec` and `iotop` `0x0008faec`
  (1 each)

This pass includes the recovered `secilc` (851 functions), `logd` (643; two
variants), `su` (50; two variants) and all 14 ELF32 binaries across the eight
G3 releases recorded in [`zv902-decompilation-gaps.md`](zv902-decompilation-gaps.md).

### Radio ARM cores (7 programs, 7,618 rows, 0 empty hashes)

Ghidra 12.2 headless raw imports (`ARM:LE:32:v7`, Thumb seeded from the vector
table or `TMode=1` for overlays); full per-function normalized-body hashes:

| Program | Source plaintext | Base | Rows | Notes |
|---|---|---:|---:|---|
| `g3_1400__ap_BLLK.bin` | `ap_BLLK.bin` | `0x400` | 1,707 | FreeRTOS AP (Cortex-M7) |
| `g3_1400__cp_BLLK.bin` | `cp_BLLK.bin` | `0x0` | 2,687 | MAC/RRM core |
| `g3_1400__cp_CP2.bin` | `cp_CP2.bin` | `0x73078000` | 437 | overlay; `FUN_7307f1f4` recovered with `GHIDRA_MAX_BADDATA=100000` |
| `g3_1400__l1c_BLLK.bin` | `l1c_BLLK.bin` | `0x0` | 976 | PHY controller |
| `g3_1400__l1c_L1C2.bin` | `l1c_L1C2.bin` | `0x73018000` | 1,207 | RF front-end overlay |
| `g3_1400__scp_BLM0.bin` | `scp_BLM0.bin` | `0x0` | 190 | Cortex-M0-class SCP |
| `g3_1400__lk_BLLK.bin` | `g3-lk.bin` | `0x61100000` | 414 | radio LK; matches prior mask-ROM function count |

Raw Ghidra scripts used: `SeedThumb.java` / `SetThumbAll.java`,
`ExportIndexRetry.java`, and `ResidualRetry.java` for the CP2 retry. Local
outputs (raw CSVs, failure lists, logs and projects) remain under
`/tmp/opencode/g3gap/`.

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
[`../dsp/g3-segmentation.md`](../dsp/g3-segmentation.md). Ten G3 `dsp_BLLK`
images are segmented with the external CEVA-X SDK (commit `71dff17`);
`g3-1400-live` has 127,520 cells, 45,889 recognized entries, 66,924 unknown
cells, 1,972 calls and 353 primary function candidates. Full function bodies
and execution remain open.

## 3. Remaining static/hardware work

- 18 documented Ghidra failures remain in the plus index (17 in `fw-1400`
  system/vendor, 1 `.rodata` false positive in the x86-64 ramdisk busybox).
- Radio ARM cores for the nine `zv902-*` variants and older releases are not
  yet merged into the plus index (only the live `1400` set is indexed here).
- G3 `01.00.16.00` system/vendor, encrypted SoC containers and standalone
  firmware blobs remain outside this closeout.
- DSP function-body recovery, CFG semantics and the load/execute path remain
  open static work.

## 4. Reproduce

```sh
# Ghidra raw radio imports (ARM Thumb, bases above) -> per-program CSVs
python3 /tmp/opencode/g3gap/scripts/p5_decompile_radio_g3.py --workers 2

# System/vendor 64-hex rehash and merge with radio/core CSVs
python3 /tmp/opencode/g3gap/scripts/p9_rehash_g3.py
python3 /tmp/opencode/g3gap/scripts/p9_finalize_g3.py
# Crash kernel: SetEntryP2/FixEntryP2 import sequence + ExportIndexRetry
# (base 0xffffffc010080000, entries 0xffffffc010080000 and 0xffffffc0104f0000)
# Older vendor images: sdat4img.py + debugfs rdump to root_vendor/;
# old vendor iriscfg exported as g3_vendor_0029__iriscfg (59 rows)
```
