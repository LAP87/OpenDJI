# G2 Pigeon CP firmware variants and K2 AP images

**Date:** 2026-12-18 · **Evidence:** STATIC (offline analysis of files already pulled from the ZV900 AP)

## 1. Pigeon CP variants in `/vendor/modem_firmware`

The ZV900 AP `/vendor` tree contains 14 `pigeon*` firmware directories. All 13
unique `cp.img` containers decrypt and verify (`plain_cksum`) with the public
`TBIE-2020-02` key; `pigeon_za530_lite` contains only `cp_info.txt` and
`rta7_nvram_r2.bin` (no `cp.img`). Every `cp.img` has the same eight chunks in the
same layout: `RTOS`, `M0IM`, `X164`, `X450`, `X451`, `SHRI`, `PHYS`, `RFNV`.

| Variant | `cp_info` release candidate | `cp.img` SHA-256 (prefix) | RTOS (prefix) | X164 | X450 | X451 | PHYS |
|---|---|---|---|---|---|---|---|
| `pigeon` (active stock) | stock current image | `bbe8d7d5a7dc` | `e2d7f538d639` | `b08e0adb0824` | `d032e6cceba3` | `2af384be41e9` | `d1d0ad222509` |
| `pigeon_universal` | `glass_for_wm169`, 2022-07-25 | `8dab36a52b02` | `f5879b9ae1e0` | `33480c81ca5a` | `3db1f4898928` | `b73ed5dd9f7b` | same as active |
| `pigeon_wa140` | `glass_for_wa140`, 2023-11-30 | `e167d66892eb` | `58cdd88feb2d` | `a5de39082fa4` | `7dc0c3fd1784` | `b7715bc081e0` | `b946efc3f086` |
| `pigeon_wa233` | `glass_for_wa233`, 2023-11-30 | `8f7448778760` | `1e510eea52f8` | `a83a113fd60c` | `9c50a28506ea` | `b0fb3c3a45c2` | `de1d03659a9c` |
| `pigeon_wa520` | `glass_for_wa520`, 2024-05-06 | `bf20312bb7d4` | `a6398c8ffdb4` | `bc08997d9f34` | `8368d4201e7f` | `9fffe53a8b7f` | `7621c0ed28e8` |
| `pigeon_wm150_unit` | `glass_for_wm150`, 2022-11-23 | `cc6d152c6bad` | `f4e23c5b20eb` | `fde3c93253ff` | `8ec50e8ae60c` | `f31bb27dcab7` | `a0553f5019a3` |
| `pigeon_wm162` | `glass_for_wm162`, 2023-04-10 | `d5fdbe23879b` | `4f2b92729cd4` | `ec18a8e3be1a` | `fcdbb4a7f6f6` | `645ee2ef8258` | `46b9f0af4533` |
| `pigeon_wm169` | `glass_for_wm169`, 2023-03-06 | same as active (`bbe8d7d5a7dc`) | `e2d7f538d639` | `b08e0adb0824` | `d032e6cceba3` | `2af384be41e9` | `d1d0ad222509` |
| `pigeon_wm169_unit` | `glass_for_wm169_unit`, 2024-08-19 | `8eac32759172` | `579341675048` | `a29f0280a567` | `ed55ab231fb6` | `f072c4ec6146` | `eb2fed91e5ee` |
| `pigeon_wm170` | `glass_for_wm170`, 2023-05-15 | `395556f1393c` | `ff0839b90102` | `bc9b154d1844` | `86ae59817e58` | `3b4a4527d569` | `b5b3ee2150b3` |
| `pigeon_wm260` | `glass_for_wm260`, 2023-04-10 | `c68406556ec0` | `3975540965c3` | `01f6ed9226cc` | `a0f269b2ca8b` | `2efad1daec6e` | `7eb9d760d86c` |
| `pigeon_wm2605` | `glass_for_wm2605`, 2023-04-10 | `acace535dae2` | `380f2a7f0d70` | `086a028ce3b0` | `ce5ee6bdd419` | `c39cd7b1d8ad` | `800a0b2a7d1b` |
| `pigeon_wm261` | `glass_for_wm261`, 2023-04-10 | `47e2615eb8c9` | `c26736787584` | `6e62134d0c47` | `bea0f46971d8` | `07fb8c2ac663` | `11ad2e8baa97` |
| `pigeon_za530` | `glass_for_za530`, 2025-02-12 | `2ccd5623f9f1` | `d0af8ce845ad` | `cc95d2969dff` | `c3fc524e1e3d` | `96f660609399` | `3f918e2c7deb` |
| `pigeon_za530_lite` | info only (`wa520` 2023-01-06 path), no `cp.img` | — | — | — | — | — | — |

Unique chunk counts across the 14 directories: **13 RTOS, 13 X164, 13 X450, 13 X451,
12 PHYS; 1 M0IM, 1 SHRI, 1 RFNV** (identical across all variants). Chunk load
addresses match the active `cp.img`: RTOS `0x10020000`, M0IM `0x0FFFC000`, X164
`0x12804000`, X450 `0x12A04000`, X451 `0x12C04000`, SHRI `0xFFFC2000`, PHYS
`0x0BBD6000`, RFNV `0x0B8B2000`.

### Ghidra coverage of the RTOS variants

All 13 unique RTOS images were analyzed by Ghidra `ExportIndex` as raw ARMv7
images at base `0x10020000` (active `pigeon` already indexed as `cp_RTOS.bin`, 6,659
functions; `pigeon_wm169` is the same hash). The 12 new variant programs add
**80,356 functions** to `zv900-0105-plus.csv.gz` (6,613–6,840 functions each).
Four functions initially failed with a deterministic Ghidra low-level error
("Could not finish collapsing block structure") and an objdump fallback (all are
the same 100-byte ARM pattern): `pigeon_rtos_pigeon_wa140.bin:0x100af840`,
`pigeon_rtos_pigeon_wa233.bin:0x100af274`, `pigeon_rtos_pigeon_wa520.bin:0x100afaec`
and `pigeon_rtos_pigeon_za530.bin:0x100afaec`. All four were later recovered
with a semantically equivalent NOP of the redundant `cmp r5,#0` + `beq` pair
in a Ghidra-only copy (`../reversing/residual-functions.md`); these programs now
have 0 empty hashes. The X164/X450/X451 variant chunks are
CEVA-X DSP code and were not Ghidra-decompiled; they are recorded by hash here.

### Inactive slot (10.00.79.45) Pigeon differences

The inactive slot's `/vendor/modem_firmware` adds a distinct older build of
`pigeon_wm169_unit` (`cp_info` release candidate
`glass_for_wm169_unit_20221226213308`, vs
`glass_for_wm169_unit_20240819122729` in the active slot). All other CP
variants in the inactive slot decrypt to the same chunk hashes as the active
slot; only `pigeon_wm169_unit` differs:

| Chunk | Active slot SHA-256 prefix | Inactive slot SHA-256 prefix |
|---|---|---|
| `cp_RTOS.bin` | `579341675048` (3,634,792 B) | `ac3623eba055` (3,633,596 B) |
| `cp_X164.bin` | `a29f0280a567` (996,768 B) | `7c3be48f9b2c` (985,376 B) |
| `cp_X450.bin` | `ed55ab231fb6` (915,456 B) | `049e5d162b6e` (824,256 B) |
| `cp_X451.bin` | `f072c4ec6146` (477,536 B) | `0c7dfac43328` (477,184 B) |

The inactive-slot `cp_RTOS.bin` was indexed as
`pigeon_rtos_pigeon_wm169_unit_slot1.bin` (6,659 functions, 0 empty hashes).
The inactive-slot `normal.img` and `bootarea.img` also differ from the active
slot:

- Pigeon Ubuntu/Android rootfs build IDs: active
  `full_pigeon_zv900-userdebug 6.0 MDB08M 19109` (2025-02-26), inactive
  `full_pigeon_zv900-userdebug 6.0 MDB08M 13472` (2024-05-16).
- `normal_KERN`/`vmlinux`: active kernel
  `4.9.130-rt125-gcc9451ceb` (2025-02-26), inactive
  `4.9.130-rt125-g7603def9` (2024-05-16); both 17,424,384 B decompressed
  vmlinux, different bodies.
- `normal_LRFS`: 183 files in both; 45 changed (40 ELFs, plus `default.prop`,
  `system/build.prop`, `selinux_version`, `sepolicy`, `system/etc/sepolicy.dbg`).
  All 132 Pigeon rootfs ELFs in each build are indexed (active names
  `pigeon_*`, inactive changed 40 as `pigeon_13472_*`). The two `libLLVM.so`
  files differ in only 31 bytes (build-id/rodata; all in-file function byte
  ranges are identical), and the five retried functions (`0x001c55e4`,
  `0x00242278`, `0x00337874`, `0x005fb33c`, `0x0060e720`) hash identically to
  the active build after retry.
- `bootarea_BLLK` differs (154,076 B; indexed in both builds);
  `bootarea_BLFA` is a changed 128 B data block (0 functions in both);
  `normal_TZOS`, `normal_LDTB` and `info_SHRI` are byte-identical.

See [`zv900-device-images-and-partitions.md`](zv900-device-images-and-partitions.md)
and the slot-1 extraction/index reports in the bench `gap_run/`. The three
inactive-slot `cp_X164`/`cp_X450`/`cp_X451` chunks were decoded with the same
external CEVA-X SDK (full listings/stats under
`gap_run/out/ceva_slot1_wm169_unit/` and `gap_run/listings/ceva_slot1_wm169_unit/`;
all 14 unique X164/X450/X451 sets are covered in
[`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md) §8, aggregate
`gap_run/out/ceva_variants_summary.tsv`).

## 2. K2 kernel / ramdisk and AP TA containers

- `system/bin/Image_k2` is an ARM64 Linux kernel Image (4,356,104 B; Linux
  `4.9.130-rt125-g65f3775-dirty`), imported as raw `AARCH64:LE:64:v8A` at base
  `0xffffff8008080000`; Ghidra exported **12,691 functions, 0 empty hashes**
  (all `FUN_*`; no symbol table). `system/bin/e3t-zv900-k2.dtb` is the matching
  FDT v17 device tree (178,334 B).
- `system/bin/ramdisk_k2.img` is a gzip-compressed SVR4 cpio (3,088,384 B
  uncompressed, 580 entries, 7 regular files). It contains `/bin/busybox`
  (2,033,320 B, ARM64, identical to the already indexed `/system/xbin/busybox`)
  and `/usr/bin/busybox` (972,400 B, x86-64, distinct) plus `verity_key` and
  small `etc/` boot files. The x86-64 busybox was indexed as `ramdisk_k2_busybox`:
  **3,142 functions, 791 named, 0 empty hashes**.
- `vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (263,296 B) and
  `vendor/ta/09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (203,296 B) are `PRAK`/`TBIE`
  `djita`/`TZTA` containers; none of the six public TBIE keys verifies
  `plain_cksum`. They remain opaque encrypted TA blobs.

## 3. Evidence (bench scratch)

Files were extracted to the bench scratch tree (`zv900/pigeon_variants/`), with
manifests `gap_run/in/pigeon_variants_manifest.json` and
`gap_run/in/pigeon_variants_matrix.tsv`, and Ghidra reports/logs under
`gap_run/out/` and `gap_run/index/`. Full AP files remain in the read-only pull
tree `g2_ap_full/`; no vendor binaries are committed.
