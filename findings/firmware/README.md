# Firmware and media

[All findings](../README.md) · [Function index across releases](../reversing/FUNCTION_INDEX.md)

[O3 and O4 compatibility](o3-compat-on-goggles.md) compares official support with firmware evidence.

## Builds by model

| Goggles | Start here | Related evidence |
|---|---|---|
| G2 | [ZV900 matrix](zv900-firmware-matrix.md) | [Media and playback](../mods-and-ui/g2-media.md) |
| G3 | [ZV902 matrix](zv902-firmware-matrix.md) | [Build requirements](g3-build-support-requirements.md) · [Storage/init offline](g3-storage-init-offline.md) · [Build variants](../sdr/sparrow2-g3-1600-variants-and-selinux.md) · [Live surface scan](../sdr/sparrow2-g3-live-surface-scan.md) · [SD OS 1600 live validation](zv902-1600-sdos-live.md) |
| N3 | [ZV300 matrix](zv300-firmware-matrix.md) | [Coverage roadmap](n3-coverage-roadmap.md) · [Storage and recording](n3-on-device-storage.md) · [Media and DVR storage](n3-dvr-media-storage.md) · [SD-card OS assessment](n3-sd-card-os.md) · [Early boot hook and .init capture](n3-early-boot-hook.md) · [Decompilation closeout](zv300-decompilation-closeout.md) · [Recovery evidence](../root-and-security/n3-recovery-evidence.md) |

## Catalog and analysis notes

| Document | Summary | Status |
|---|---|---|
| [`firmware/zv900-firmware-matrix.md`](zv900-firmware-matrix.md) | ZV900 (Goggles 2) public firmware catalog: `01.01.0000`–`01.13.0000`, sizes/SHA-256, 01.05 root target, 01.13 module, bench build `10.00.81.84` gap; packages kept off-repo | ✅ downloaded/verified |
| [`firmware/zv900-ghidra-pass.md`](zv900-ghidra-pass.md) | Full offline Ghidra 12.2 pass over ZV900: 9 host ELFs + 132 Pigeon rootfs ELFs + 6 ARM raw images (147 programs, 139,550 functions), key SDR/DUSS/AMT/boot functions, raw load addresses; DSP `X164/X450/X451` unsupported | ✅ offline |
| [`firmware/zv300-firmware-matrix.md`](zv300-firmware-matrix.md) | ZV300 `0112`–`1300` SHA-256 catalog (`antirollback=0`), 12-dimension security audit (`otacerts` testkey, `/xbin/su`), `0900→1000` diff, downgrade routes | ✅ |
| [`firmware/zv902-firmware-matrix.md`](zv902-firmware-matrix.md) | ZV902 (Goggles 3) public firmware catalog `0029`–`1400` (8 packages, sizes/SHA-256, 8-release ELF decompilation counts), live `01.00.16.00` build `38460` tree delta, Sparrow2 radio variant evolution (`universal`/`wa030`/`wa530` + `L1C3`), build-support/SDR links; packages kept off-repo | ✅ downloaded/verified + ✅ live 1600 |
| [`firmware/g3-build-support-requirements.md`](g3-build-support-requirements.md) | G3 build-profile requirements per release: stable vs per-build file hashes, init/module lists and kernel/init boundary; measured read-only on `32055`/`1400` and applied to the 38460 profile | ⚠️ live-readonly + static |
| [`firmware/g3-storage-init-offline.md`](g3-storage-init-offline.md) | Offline G3 `1400`/`1600` storage and init check: G3 `1400`/older vendor images have a bitmap-free all-zero 4 MiB slice at 124 MiB; G3 `1600` raw vendor image missing; stock `product_config.sh` configures `/dev/block/zram0` as 150M lz4 swap; G3 `1500`/`35808` and N3 `1000` kernel artifacts absent offline | ⚠️ static/offline |
| [`firmware/zv902-1600-sdos-live.md`](zv902-1600-sdos-live.md) | G3 SD OS 1600 deep live validation: root ADB/SELinux/mounts and eMMC absence, VOP/compositor/IRIS panel frames, camera/DSP/OP-TEE readiness, DVR/G3VIDEO configuration; Real View VST mechanism mapped; live frame/VST/DVR/reboot tests blocked by concurrent-session fallback to unresponsive stock USB; `custom_os_hook` must use a separate provisioned card | ✅/⚠️ LIVE + BLOCKED |
| [`firmware/decompilation-map.md`](decompilation-map.md) | ZV300 `0900` system inventory and subsystem map; corrected coverage counts (`587` canonical / `603` unique ELF; `381,558` rows, 11 baseline failures) and closeout pointer | ✅ STATIC |
| [`firmware/zv300-decompilation-closeout.md`](zv300-decompilation-closeout.md) | N3 `01.00.0900` decompilation coverage closeout: `zv300-0900-plus` tag **647 programs / 506,559 rows / 506,558 non-empty 64-hex hashes / 1 non-code `.rodata` false positive**; all code-bearing artifacts indexed/classified or external-blocked | ✅ STATIC / LIVE |
| [`firmware/zv300-decompilation-gaps.md`](zv300-decompilation-gaps.md) | Initial N3 decompilation coverage audit and gap inventory; closeout status supersedes section 0 | ⚠️ STATIC (historical audit) |
| [`firmware/zv300-decompilation-workplan.md`](zv300-decompilation-workplan.md) | N3 P0–P9 decompilation coverage workplan and completed closeout checklist | ✅ STATIC / LIVE |
| [`firmware/zv300-post-closeout-deep-dives.md`](zv300-post-closeout-deep-dives.md) | N3 post-closeout deep dives: 14/15 residual failures recovered; Sparrow2 checksum resolution (`35/35` containers / `48/48` chunks verified after clean kickoff-skip capture; earlier `29/48` audit preserved as historical); OP-TEE `fw_util` TA/keyrepo tests (`1,280` tests / `320` keys, 0 pass; signed-only `.fw.sig` verified); CEVA-X record-container correction + deep-dive #2 (`592,688` code cells, `333,554` `.cells` remaining, external code at `0x73340000`) | ✅ STATIC / LIVE / external blockers |
| [`firmware/n3-sd-os-selinux-permissive.md`](n3-sd-os-selinux-permissive.md) | N3 SD-card OS SELinux-permissive (`enforce=0`) evaluation: permissive boot verified; AP-side proc/debugfs/files exposed, but AP boot-chain key, N3 TBIE key/keyrepo, Sparrow2 SWD/JTAG+TRACE32 and CEVA-X decoder blockers unchanged; `/dev/mem` RAM still blocked (`CONFIG_DJI_STRICT_MEM=1` + `CONFIG_DEVMEM_ADDR_LIMIT=1`; no `CONFIG_STRICT_DEVMEM`/`IO_STRICT_DEVMEM`), `/dev/fmem` read-only | ✅ LIVE (AP side only; no blocker reduction) |
| [`firmware/n3-sd-card-os.md`](n3-sd-card-os.md) | Assessment of porting `earlynerd/second-sight` (G3 SD-card OS via `kexec`) to N3: `/dev/fmem` kernel dump, FDT checks, N3 profile/policy deltas, recommended `N3BOOT`/`N3ROOT`/`N3VIDEO`/`N3VENDOR` layout and boot-flow options, capture and kernel-patcher work items; live one-shot manual N3 SD-OS boots (2026-12-20/21) and 2026-12-22 runtime-permissive addendum | ✅ live (loader/early hook/manual SD-OS boot) + ⚠️ static/external |
| [`firmware/n3-early-boot-hook.md`](n3-early-boot-hook.md) | Live N3 early init hook via `/vendor/default.prop` → `ro.boot.init_rc`: stock-preserving rc imports, `dji_services` carrier, pre-free `.init` capture 1.09 s before `free_initmem()` with zero eMMC writes; capture hashes/witnesses and stock restore verified | ✅ live (N3 `0900`/29024, 2026-12-18) |
| [`firmware/n3-dvr-media-storage.md`](n3-dvr-media-storage.md) | N3 normal DVR output on microSD, background recorder hardcoded to the eMMC `emulated` media partition, G3 second-sight SD `G3VIDEO` mapping, custom recording paths and residual eMMC writes; live SD-OS media-storage config and `dji_media_server` handle check (2026-12-21) | ⚠️ static/decomp + live SD-OS read-only; live DVR recording tests pending |
| [`firmware/n3-coverage-roadmap.md`](n3-coverage-roadmap.md) | Consolidated N3 (`ZV300`) coverage matrix, completed host fixes (telemetry provenance, 26-mod documentation, DSP container address reconciliation), mandatory beep-mute bench Step 0, and prioritized Tracks A/B/C | ⚠️ host-verified + roadmap |

For analog video, see [host CPU and media service observations](analog-cpu-re.md).
