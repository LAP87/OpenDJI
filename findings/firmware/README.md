# Firmware and media

[All findings](../README.md) · [Function index across releases](../reversing/FUNCTION_INDEX.md)

[O3 and O4 compatibility](o3-compat-on-goggles.md) compares official support with firmware evidence.

## Builds by model

| Goggles | Start here | Related evidence |
|---|---|---|
| G2 | [ZV900 matrix](zv900-firmware-matrix.md) | [Media and playback](../mods-and-ui/g2-media.md) |
| G3 | [Build requirements](g3-build-support-requirements.md) | [Build variants](../sdr/sparrow2-g3-1600-variants-and-selinux.md) |
| N3 | [ZV300 matrix](zv300-firmware-matrix.md) | [Storage and recording](n3-on-device-storage.md) · [Recovery evidence](../root-and-security/n3-recovery-evidence.md) |

## Catalog and analysis notes

| Document | Summary | Status |
|---|---|---|
| [`firmware/zv900-firmware-matrix.md`](zv900-firmware-matrix.md) | ZV900 (Goggles 2) public firmware catalog: `01.01.0000`–`01.13.0000` downloaded/SHA-256, online `01.14.0000` (`10.00.81.97`) root status and `01.15.0000` (2026-12-17) release note, 01.05 root target, bench build `10.00.81.84` gap; packages kept off-repo | ✅ downloaded/verified + online check |
| [`firmware/zv900-ghidra-pass.md`](zv900-ghidra-pass.md) | ZV900 Ghidra 12.2 coverage: baseline 148 programs / 117,761 functions and 2026-12-18 final index **840 programs / 749,833 functions** across active `10.00.81.84` and inactive slot `10.00.79.45` (both AP slots, raw slot 2 recovery, both Pigeon builds, raw ARM images, TA ELF, Pigeon RTOS variants, K2 kernel/ramdisk; **0 residual failures / 0 empty hashes**; see [`reversing/residual-functions.md`](../reversing/residual-functions.md)); DSP `X164/X450/X451` via external CEVA-X SDK | STATIC |
| [`firmware/zv900-decompilation-gaps.md`](zv900-decompilation-gaps.md) | G2 decompilation audit and closure record: both AP slots (active raw 957 files / 506 ELF, inactive 951 / 506), TA/substructures, 0 residual Ghidra failures (all 14 recovered), encrypted-partition limits, 14 DSP variant sets and explicit DSP unknown-cell limits | STATIC |
| [`firmware/zv900-decompilation-workplan.md`](zv900-decompilation-workplan.md) | Executed G2 decompilation closure workplan (P0–P9): batch commands, outputs, acceptance criteria, slot-1/second-Pigeon pass and CEVA-X tooling/no-go notes | STATIC |
| [`firmware/zv900-pigeon-variants.md`](zv900-pigeon-variants.md) | 13 unique Pigeon `cp.img` variants in AP `/vendor/modem_firmware`, inactive-slot differences, chunk hash matrix, RTOS Ghidra coverage, K2 kernel/ramdisk and opaque AP TA containers | STATIC |
| [`firmware/zv900-device-images-and-partitions.md`](zv900-device-images-and-partitions.md) | Read-only G2 partition pulls: both AP slots (`p13`/`p15` = 10.00.79.45, `p14`/`p16` = 10.00.81.84), live-mount visibility gap (31 files / 20 ELFs), env/panic/factory/cali/cache/upgrade contents and local `01.12.0000` OTA package | LIVE / STATIC |
| [`firmware/zv300-firmware-matrix.md`](zv300-firmware-matrix.md) | ZV300 `0112`–`1300` SHA-256 catalog (`antirollback=0`), 12-dimension security audit (`otacerts` testkey, `/xbin/su`), `0900→1000` diff, downgrade routes | ✅ |
| [`firmware/decompilation-map.md`](decompilation-map.md) | ZV300 `0900` 601-ELF inventory (`335,189` functions), subsystem map, `wlm_cfg.json` & `disp_agent` glue | ✅ |

For analog video, see [host CPU and media service observations](analog-cpu-re.md).
