# Firmware and media

[All findings](../README.md) · [Function index across releases](../reversing/FUNCTION_INDEX.md)

[O3 and O4 compatibility](o3-compat-on-goggles.md) compares official support with firmware evidence.

## Builds by model

| Goggles | Start here | Related evidence |
|---|---|---|
| G2 | [ZV900 matrix](zv900-firmware-matrix.md) | [Media and playback](../mods-and-ui/g2-media.md) |
| G3 | [ZV902 matrix](zv902-firmware-matrix.md) | [Build requirements](g3-build-support-requirements.md) · [Build variants](../sdr/sparrow2-g3-1600-variants-and-selinux.md) · [1600 radio](zv902-1600-radio.md) · [1600 port & SD-card OS](zv902-1600-port.md) · [Live surface scan](../sdr/sparrow2-g3-live-surface-scan.md) |
| N3 | [ZV300 matrix](zv300-firmware-matrix.md) | [Storage and recording](n3-on-device-storage.md) · [Media and DVR storage](n3-dvr-media-storage.md) · [SD-card OS assessment](n3-sd-card-os.md) · [Early boot hook and .init capture](n3-early-boot-hook.md) · [Recovery evidence](../root-and-security/n3-recovery-evidence.md) |

## Catalog and analysis notes

| Document | Summary | Status |
|---|---|---|
| [`firmware/zv900-firmware-matrix.md`](zv900-firmware-matrix.md) | ZV900 (Goggles 2) public firmware catalog: `01.01.0000`–`01.13.0000`, sizes/SHA-256, 01.05 root target, 01.13 module, bench build `10.00.81.84` gap; packages kept off-repo | ✅ downloaded/verified |
| [`firmware/zv900-ghidra-pass.md`](zv900-ghidra-pass.md) | Full offline Ghidra 12.2 pass over ZV900: 9 host ELFs + 132 Pigeon rootfs ELFs + 6 ARM raw images (147 programs, 139,550 functions), key SDR/DUSS/AMT/boot functions, raw load addresses; DSP `X164/X450/X451` unsupported | ✅ offline |
| [`firmware/zv300-firmware-matrix.md`](zv300-firmware-matrix.md) | ZV300 `0112`–`1300` SHA-256 catalog (`antirollback=0`), 12-dimension security audit (`otacerts` testkey, `/xbin/su`), `0900→1000` diff, downgrade routes | ✅ |
| [`firmware/zv902-firmware-matrix.md`](zv902-firmware-matrix.md) | ZV902 (Goggles 3) public firmware catalog `0029`–`1400` (8 packages, sizes/SHA-256, 8-release ELF decompilation counts), live `01.00.16.00` build `38460` tree delta, Sparrow2 radio variant evolution (`universal`/`wa030`/`wa530` + `L1C3`), live SDR validation, live SD-card OS boot, build-support/SDR links; packages kept off-repo | ✅ downloaded/verified + ✅ live 1600 |
| [`firmware/g3-build-support-requirements.md`](g3-build-support-requirements.md) | G3 build-profile requirements per release: stable vs per-build file hashes, init/module lists and kernel/init boundary; measured read-only on `32055`/`1400` and applied to the 38460 profile | ⚠️ live-readonly + static |
| [`firmware/zv902-1600-radio.md`](zv902-1600-radio.md) | G3 `01.00.16.00` Sparrow2 radio images: 60/60 IM\*H/TBIE containers decrypted across 12 dirs (86 chunks, both DJI checksums verified); 68 unique plaintexts, 20 new (17 ARM/Thumb + 3 DSP); `root`/`za530_pro` == 1400-live, `wm1695` and six others match 1400, `universal`/`wa030` new and `wa530` changed, all three add `L1C3` (`0x731D8000`); 17-program ARM index 23,589 rows / 45 named / 0 empty-failures and 3 new 66-record DSP containers | ⚠️ STATIC |
| [`firmware/zv902-1600-port.md`](zv902-1600-port.md) | G3 `01.00.16.00` build `38460` full port: live stock extraction + pre-free `.init` capture; second-sight PR #1 (capture-init remount, ADB transport selection, profile templates); ODJI-sd-builder `g3-38460` profile + custom-OS hook; tools/mods/SDR 1600 port with SELinux `/data/local/odji` staging; live SD-card OS provisioning/boot (`G3SDADB`, `G3ROOT`/`G3VENDOR`/`G3VIDEO`, stock services, card-present autoboot) | ✅/⚠️ LIVE + STATIC |
| [`firmware/decompilation-map.md`](decompilation-map.md) | ZV300 `0900` 601-ELF inventory (`335,189` functions), subsystem map, `wlm_cfg.json` & `disp_agent` glue | ✅ |
| [`firmware/n3-sd-card-os.md`](n3-sd-card-os.md) | Assessment of porting `earlynerd/second-sight` (G3 SD-card OS via `kexec`) to N3: `/dev/fmem` kernel dump, FDT checks, N3 profile/policy deltas, recommended `N3BOOT`/`N3ROOT`/`N3VIDEO`/`N3VENDOR` layout and boot-flow options, capture and kernel-patcher work items; links the live early hook/capture | ⚠️ live + static + external |
| [`firmware/n3-early-boot-hook.md`](n3-early-boot-hook.md) | Live N3 early init hook via `/vendor/default.prop` → `ro.boot.init_rc`: stock-preserving rc imports, `dji_services` carrier, pre-free `.init` capture 1.09 s before `free_initmem()` with zero eMMC writes; capture hashes/witnesses and stock restore verified | ✅ live (N3 `0900`/29024, 2026-12-18) |
| [`firmware/n3-dvr-media-storage.md`](n3-dvr-media-storage.md) | N3 normal DVR output on microSD, background recorder hardcoded to the eMMC `emulated` media partition, G3 second-sight SD `G3VIDEO` mapping, custom recording paths and residual eMMC writes | ⚠️ static/decomp + existing live-read; live DVR tests pending |

For analog video, see [host CPU and media service observations](analog-cpu-re.md).
