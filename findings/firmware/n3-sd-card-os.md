# N3 SD-card OS (eMMC replacement): second-sight port assessment

**Date:** 2026-12-18 · **Scope:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024`;
comparison with [`earlynerd/second-sight`](https://github.com/earlynerd/second-sight)
(G3 `zv902`, builds 35808/38460, commit `1501b41`). Initial assessment 2026-12-18;
the same day's live early-hook and pre-free `.init` capture test, with stock
restoration, is in [N3 early boot hook](n3-early-boot-hook.md). Later that day the
host-built N3 bundle, load-only `kexec` gate and SD-card deployment were exercised.
Subsequent one-shot manual `kexec` boots of the N3 SD OS (enforcing and
`androidboot.selinux=permissive`) were run on 2026-12-20; the permissive AP-side
evaluation (shell context `u:r:su:s0`; only `mmcblk0` visible, eMMC absent; AP
debugfs/proc access, unchanged secure-world blockers) is in
[N3 SD-OS permissive evaluation](n3-sd-os-selinux-permissive.md). Read-only
2026-12-21/22 runs confirmed the SD-OS mount layout and telemetry: only `mmcblk0`
(`f9304000.dwsd0`, **no eMMC `dwmmc0`**) in `/sys/block/`, `mmcblk0p2` (`7.8G`)
backing `/` (`ro`) and `/data`/`/cache`/`/blackbox`/`/cali`/`/factory_data` (`rw`),
`mmcblk0p3` (`51G`, exFAT) mounted at `/mnt/media_rw/emulated` with `sdcard0`
symlinked to it, and `mmcblk0p4` at `/vendor` (`rw`); `androidboot.init_rc=/sdsvc.x`
and `initcall_blacklist=kpanic_init,dji_minidump_init`; `dji_glasses` and stock
services running. Display/backlight IRQs, PWM map, `omc-v1` temperature, media
config/handles and hardware H.264 encode results are cited in the topic pages.
These live runs do not replace the repeatable cold-boot or unattended carrier
gates below; see the
[2026-12-22 addendum](#runtime-permissive-implications-and-validation-plan-2026-12-22)
and the Phase 4.1 [N3 SD-OS probe, block kprobe and controlled kexec/rollback](n3-sdos-probe.md).

## What second-sight does on G3

A clean-room SD-card OS that boots beside stock via `kexec` instead of replacing the
internal eMMC:

- Reconstructs the production kernel from the stock machine: a warm kernel dump from
  `/dev/mem`, plus a one-shot pre-`free_initmem()` capture of the 576 KiB `.init`
  region. The `normal.img` container itself is PRAK/TBIE-encrypted and not decryptable
  with public keys.
- Patches the reconstructed kernel for a cold `kexec` boot (page tables, BSS,
  `ro_after_init`/data resets, GIC/OPTEE/camera/power-domain/ramoops shims, SD-root
  shutdown remount, eMMC tuning-save guard), and patches the stock FDT to disable
  `dwmmc0@f9300000` and set the SD boot arguments.
- Partitions the card into `NATARTOS` (FAT32), `G3ROOT` (ext4), `G3VIDEO` (exFAT) and
  `G3VENDOR` (ext4 with the stock vendor UUID), and clones stock `/system`, `/vendor`,
  `/init`, `/cali` and `/factory_data` onto it. `stock_transition.sh` quiesces the
  camera/mic/SDR/display, then `kexec -e` enters the SD OS with eMMC absent.
- Card-present auto-boot replaces `/vendor/lib64/gps.default.so` with a verified
  proxy plus a Stage-2 worker under `/vendor/g3_sd_boot/`; a Back-button press or
  `/data/.g3_sd_boot_disabled` keeps stock. Stock G3 setup also flips SELinux
  permissive and uses `/dev/mem` for the capture helper, worker and MMIO checks.

## What the N3 provides (live, build 29024)

| Item | N3 result | Bearing on second-sight |
|---|---|---|
| `/dev/mem` | Opens; System-RAM reads return `EPERM` from `su:s0` and `dji_services` (N3 `0900` embedded `autoconf.h` has `CONFIG_DJI_STRICT_MEM=1` and `CONFIG_DEVMEM_ADDR_LIMIT=1`, with `CONFIG_STRICT_DEVMEM`/`CONFIG_IO_STRICT_DEVMEM` absent; G3 `1400`/`1600` have `CONFIG_DJI_STRICT_MEM=1` without `CONFIG_DEVMEM_ADDR_LIMIT`; N3 `1000` `autoconf.h` was previously found identical to `0900`) | G3 extraction/worker path cannot be reused. No `/dev/mem` permissive toggle on N3; the N3 runtime SELinux-permissive route is a separate mechanism and does not remove the System-RAM limit (see [runtime permissive](../root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module) and the [runtime-permissive addendum](#runtime-permissive-implications-and-validation-plan-2026-12-22)) |
| `/dev/fmem` | Read-only physical-memory device (`crw------- root root`, `u:object_r:device:s0`); readable from `su:s0` and live-read from a `dji_services` `LD_PRELOAD` service (2026-12-18); maps System RAM `00000000-3b9fffff` (954 MiB); writes return `EINVAL` | **Working read-only route** for the warm kernel and early capture helper |
| `/proc/kcore` | Absent; `/proc/iomem`, `/proc/kallsyms`, `/proc/version` denied to `su:s0` (P3 read them in `dji_services`) | Use `/dev/fmem`; profile values are not needed at runtime |
| Production kernel | Read via `/dev/fmem` at physical `0x80000`, `image_size=0x1c75000` = 29,839,360 B; banner `Linux version 5.4.123-rt59-g9f5c230d0af7-ab29024 ... #4 SMP PREEMPT_RT Wed Mar 25 12:27:08 CST 2026` | Same kernel lineage as G3 (`g9f5c230d0af7`, `5.4.123-rt59`), new build 29024 |
| Kernel kallsyms | Base `0xffffffc010080000`, table at image offset `0xB40A00`, 85,855 symbols; decoded System.map SHA-256 `adfbb5e1dc8c14811e173497d509df00925da861b902110762d5c82dca747fbe`; `_text` offset `0`, `_sinittext` `0xE30000`, `_einittext` `0xE66A40` (`_sinittext` length `0x36A40`) | N3 profile constants can be derived; `/proc/iomem` shows code `0x80000-0xEAFFFF`, reserved init gap `0xEB0000-0xF3FFFF` (0x90000), data `0xF40000-0x1CF4FFF` |
| `.init` in warm dump | The warm dump is not a pre-free capture; the init pages are freed after `start_dji_system.sh` runs `cat /proc/deferred_initcalls` | Resolved live: the early `ro.boot.init_rc` hook captured 589,824 B at physical `0xEB0000..0xF3FFFF` at 0.748 s, about 1.09 s before `free_initmem()` (1.843 s); see [N3 early boot hook](n3-early-boot-hook.md) |
| Early init hook | `/vendor/default.prop` is loaded before `LoadBootScripts()`; non-empty `ro.boot.init_rc` makes init parse only that rc. A flat `/vendor` rc importing the stock list and a `dji_services_exec` carrier ran at 0.637 s | Live-verified flat alternative to the G3 pad + `gps.default.so` proxy for capture; live SD-OS boots used `androidboot.init_rc=/sdsvc.x` via one-shot manual `kexec`; an unattended early-hook autoboot carrier remains to be installed/tested |
| FDT `/sys/firmware/fdt` | 165,929 B, raw SHA-256 `e5418dd2be3f920213d1381a81cb84f2ce8ec035913dbbecb5e495607bc9560a`; normalized SHA-256 `8137703042079e0bb8c2a0ca9f960a8ebe724eaa4fda33f152c837d18b1156c4`; 1,151 nodes | Storage, `/chosen`, memory, pstore/ramoops, VISUB/MCTF IDs and clock gates all satisfy `build_sd_dtb` checks; only node count (G3 pins 1,220) and profile hash differ |
| SELinux policy | `dji_domain` has SELinux `capability sys_boot`; `su` lacks that policy permission. `dji_services`, `start_dji_system` and `su` can read/write `device`/`kmem_device` char files. Process capability bitmaps (`CapEff`/`CapPrm`/`CapBnd`) are not recorded for either context in the mainline 2026-12-18 record; the 2026-12-20 N3 SD-OS permissive boot (**LIVE**, not stock PR #92) recorded a `su`-spawned process with `CapEff=0x3fffffffff` | `kexec_load` from `dji_services` is allowed by policy and passed the load-only gate under Enforcing; one-shot manual `kexec -e` SD-OS boots succeeded on 2026-12-20 (enforcing and permissive). `su` cannot reboot/kexec under Enforcing; runtime SELinux permissive relaxes the policy denial only, and stock PR #92 capability sets for `su` remain unaudited (the permissive SD-OS boot did not record a successful `su` reboot/kexec). No permissive toggle is needed for the syscall path from `dji_services` |
| `kexec` | `/system/bin/kexec` present; `/sys/kernel/kexec_loaded=0`, `/sys/kernel/kexec_crash_loaded=1`, `kexec_load_disabled=0` | Crash kernel (`Image_k2`, loaded by stock `dji_crashdump.sh` via `kexec -p`) occupies the crash slot; load-only normal `kexec` gate passed 2026-12-18 from `dji_services` under Enforcing (load rc 0, `kexec_loaded` 1, unload rc 0, `kexec_loaded` 0, crash slot stayed 1); live one-shot manual `-e` SD-OS boots followed on 2026-12-20/21 |
| Stock files | `/init` `1b34d3d4…`, `/init.rc` `7d5271d5…`, `/init.devtmpfs.rc`/`/init.environ.rc`/`/logo` match G3 hashes; `/vendor/build.prop` `0a3d7e1a…`, `fstab.e3t` `8b16b7fa…`, `product_config.sh` `ec8321c6…`, `dji.json` `8f284849…`, `media_storage_conf.json` matches G3 `4c43620b…`, `spi-slave-nrf52810-rx.ko` `00bfc2e6…`; `/system/etc/init` has 29 files (G3 19) | Need a new `BuildProfile` and N3 `initramfs.py` service/property/module lists; G3 `/vendor/firmware/iris` set is absent on N3 |
| `/vendor` | Stock vendor UUID `57f8f4bc-abf4-655f-bf67-946fc0f9f25b` (same as G3); only flat files in `/vendor` root can be created; `su` can remount, `dji_services` writes; no `mkdir` in `/vendor` | G3 layout (`/vendor/lib64/gps.default.stock.so`, `/vendor/g3_sd_boot/`, `/vendor/lib64/g3_initcap/`) is not allowed; adapt to flat `/vendor/*` plus backup under `/data` |
| SD storage | Removable card on `f9304000.dwsd0` (`mmcblk1`, 59.5 GiB present, one partition); eMMC on `f9300000.dwmmc0` | FDT already has the storage nodes second-sight expects |

## N3 SD layout and boot flow (host-built, deployed and booted)

**Card layout for v1** (destroys existing card content; back up videos first):

| Partition | Type | Size | Role |
|---|---|---:|---|
| `N3BOOT` (optional) | Linux FS GUID | 64 MiB FAT32 | host-visible backup/recovery partition; live boot payload belongs in `N3ROOT/.n3-boot/` |
| `N3ROOT` | Linux FS GUID | 6–8 GiB ext4 | `.n3-android-29024` subtree with `system/`, `vendor/`, `init*`, `cali/`, `factory_data/`, `data/`, `cache/`, `blackbox/`, root aliases, and boot payload (`Image`, DTB, `rootfs.cpio.gz`, bootargs, hashes) |
| `N3VIDEO` | MS Basic Data GUID | remainder (~52 GiB) | exFAT; vold media/DVR target, mapped as the `emulated` volume with `sdcard0` symlinked to it |
| `N3VENDOR` | Linux FS GUID | 512 MiB ext4 | stock N3 `/vendor` clone, label `N3VENDOR`, stock vendor UUID `57f8f4bc-abf4-655f-bf67-946fc0f9f25b` |

Only `N3VIDEO` uses the MS Basic Data GUID; N3's custom vold scanner does not
recognize Linux-FS GUIDs, so hybrid-card vold behaviour needs a spare-card bench test.
A separate `N3DATA` ext4 partition is possible later but requires extending the
`sd_root_shutdown` remount patch and bootstrap/media views.

**Boot flow options:**

- **A — early `ro.boot.init_rc` hook + direct `kexec` from SD:** lowest write path.
  The flat hook rc imports the stock parse list, mounts `N3ROOT` read-only, starts a
  small `dji_services` helper, verifies the SD payload and runs `kexec -c -l`/`-e`
  under Enforcing. The permanent hook rc is boot-critical (missing rc means no stock
  scripts load); use only after restore/rollback validation.
- **B — 14-byte GPS `DT_SONAME`→`DT_NEEDED` carrier + flat helper:** stock rc parsing
  always runs, so a broken helper cannot stop init; lower brick risk, but stock
  `dji_sys` starts at ~3.8 s unless an early trigger is arranged, allowing some stock
  second-stage log writes before `kexec`.
- **C — `/cache/upgrade_test` + `ctl.loadrc` (~9–11 s):** safe bring-up lane with no
  stock file edits, but too late for a longevity final because stock services and
  logs have already written eMMC.

**N3 `kexec` constraints:** only `kexec_load` exists (`CONFIG_KEXEC_FILE` off), so
`kexec -c` is required; the 12 MiB crash slot is already loaded while the normal slot
is free; the load window `0x5000000..0x1dffffff` fits the 29,839,360 B Image plus
initrd and DTB. Run it from `dji_services` under Enforcing; do not touch the crash
slot. The load-only gate was accepted in this window with the crash slot loaded; the
load-only gate was followed by live one-shot manual `kexec -e` SD-OS boots on
2026-12-20 (enforcing and permissive) and 2026-12-21 (read-only telemetry); the
unattended cold-boot carrier, restore/rollback and repeatable stress gates remain
open (see the 2026-12-22 addendum below).

**Residual eMMC writes:** stock first-stage init mounts the eMMC partitions at
0.437–0.513 s before any second-stage hook, so ext4 metadata/journal activity before
`kexec` cannot be removed from userspace. Early hook `kexec` around 0.7 s skips the
stock second-stage services and logs. After `switch_root`, disabling `dwmmc0` in the
DTB and clearing the eMMC tuning-save callback removes all runtime eMMC block
devices/writes; measure `/sys/block/mmcblk0` write-sector deltas before and after.

## Port delta and blockers

**Reusable with a new N3 profile/constants:** FDT build (node count/profile hash
parameterisation), stock extraction hashes, SD partitioning layout, rootfs clone and
`kexec` command shape. N3 `/dev/fmem` replaces G3's `/dev/mem` for the warm dump; the
SELinux permissive requirement in `extract.py` is unnecessary for `/dev/fmem` reads.

**Needs N3-specific work or bench checks, not drop-in:**

1. **Kernel patcher profile.** The G3 `kernel_build.py` hardcodes padding offsets
   (`ENTRY_GIC_OFFSET`, `SD_SHUTDOWN_OFFSET`, `VISUB_HOLD_OFFSET`, `MCTF_CLK_OFFSET`,
   `RAMOOPS_PANIC_OFFSET`, `FIRST_FAULT_OFFSET`, `CAMERA_GUARD_OFFSET`,
   `OPTEE_DRAIN_OFFSET`), the `mc` symbol address, `start_kernel+0x34`, and the
   `gls_panel_platform_shutdown` symbol. On N3 those pad regions are not empty at the
   G3 offsets, `start_kernel+0x34` differs, `gls_panel_platform_shutdown` is absent,
   and `sdhci_dji_ops+0xC8` is not zero. Of the 1,254 base `cold_state_rules.json`
   entries, the current N3 override applies 1,242 base rules plus 22 N3 extra rules
   (1,264 total), skips 12 base rules across 8 G3-only symbols, and remaps 39 base
   image offsets; several instruction witnesses do match
   (`ramoops_probe+0x100`, `panic`, `vtx_core_online_get+0x18`,
   `pd_property_parse+0x68`, `optee_*`). The N3 host prototype uses page tables
   `0xE23000` and `0xE27000`, N3 pads inside `0x9A8100..0x9A9080`,
   and `boe_rs035_platform_shutdown`; the pre-free capture confirms
   `start_kernel+0x34` and `optee_driver_init+0x374`, while
   `genpd_power_off_unused+0x50` (`737646f9…`) differs from the G3 witness
   (`73ba45f9…`) and must use N3 bytes. The N3 kernel is the same base commit but
   needs re-derived offsets/patches, not a copy of the G3 constants.
2. **Pre-free `.init` capture (resolved for N3).** G3 loads a temporary
   `gps.default.so` proxy inside `dji_sys` plus a `/data/remote_cache` hardlink pad.
   On N3 the early `ro.boot.init_rc` hook replaces both: a flat `/vendor` rc starts a
   `dji_services_exec` carrier on `early-init`, reads `/dev/fmem` physical
   `0xEB0000..0xF3FFFF` and writes the 576 KiB capture to RAM before `free_initmem()`
   (0.748 s finish vs 1.843 s free, zero eMMC writes; see
   [N3 early boot hook](n3-early-boot-hook.md)). The remaining SD-OS work is kernel/FDT
   reconstruction, initramfs/rootfs and SD-root integration, not capture timing.
3. **Stock auto-boot/install under N3 policy.** N3 cannot create directories in
   `/vendor` or write `/vendor/lib64/` new files, and `/vendor/lib64/gps.default.so`
   is a stock file. A port can follow `analog-n3`/tinkerglass PR #228 (flat
   `/vendor/b.so` + MD5-gated `DT_SONAME`→`DT_NEEDED` patch, backup in `/data`) or a
   non-stock carrier such as `upgrade_test` + flat `/vendor/*.rc`; the early
   `ro.boot.init_rc` hook is an even earlier flat `/vendor` entry point (live-verified
   2026-12-18). The G3 proxy path is not usable as-is. Runtime SELinux permissive is
   volatile and does not replace a boot-persistent carrier for unattended cold boot
   (see the 2026-12-22 addendum).
4. **`stock_transition.sh` hardware checks.** It uses `/system/xbin/busybox devmem`
   (via `/dev/mem`) to read DMA/display registers before `kexec`. N3 `/dev/mem` reads
   are `EPERM`; whether `/dev/fmem` exposes the relevant MMIO registers is untested,
   so the quiesce checks need an N3 path or replacement. Runtime SELinux permissive
   does not restore `/dev/mem`; a kernel module using `ioremap` for read-only MMIO
   probing or a later hardware-quiesce sequence is an untested hypothesis (see the
   [runtime-permissive implications](#runtime-permissive-implications-and-validation-plan-2026-12-22)).
   N3 display/camera/radio node names and service properties also differ from G3 and
   need validation.
5. **kexec under Enforcing versus runtime-permissive.** Policy allows `dji_services`
   `sys_boot`; `su` lacks that SELinux permission, `CONFIG_KEXEC_FILE` is off, and the
   crash slot is already occupied. G3's `/dev/mem` permissive flip does not work on N3
   (see [runtime permissive](../root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module)
   for the SELinux-only N3 route; it does not grant Linux capabilities or `/dev/mem`)
   and must not be carried over
   blindly. **Load-only gate passed 2026-12-18** from a `dji_services` shell under
   Enforcing: `kexec -c -l Image --dtb=retail-ram.dtb --initrd=rootfs.cpio.gz
   --append=<bootargs> --mem-min=0x5000000 --mem-max=0x1dffffff` returned 0 with four
   segments (entry `0x6e0d690`), `kexec_loaded` went 0→1, then `kexec -c -u` returned
   0 and `kexec_loaded` returned to 0; `kexec_crash_loaded` stayed 1 and neither
   `-e` nor `-p` was used. Payload was staged in RAM under `/dev` via a temporary
   copy on `/data/local/tmp` that was removed; the test left no loaded kernel.
   Runtime-permissive is not required for this `dji_services` path. Whether it would
   let `su` run `kexec` is not established for the stock PR #92 runtime toggle
   because stock capability bitmaps have not been audited; the 2026-12-20 N3 SD-OS
   permissive boot (**LIVE**, not stock PR #92) recorded full effective capabilities
   for a `su`-spawned process but no successful reboot/kexec from `su` (see addendum).
6. **SD OS initramfs.** The N3 host port generates an N3 `sdsvc.x` from the 29 stock
   init files, N3 service/property sets, 26 selected modules of the 54 stock modules
   (no G3 `camecg_drv`/`dji_wl`), N3 root aliases, USB product/typing, comment-only
   `init.mount.rc`, and Enforcing staging. A 29/29 host validation pass covers
   bootstrap hashes, symlinks, SELinux labels/capabilities, `N3ROOT`/`N3VENDOR`
   UUID/label and `e2fsck`. A live N3 SD-OS boot was observed read-only on
   2026-12-21 (and permissive/enforcing one-shot boots on 2026-12-20); repeatable
   cold-boot stress, restore/rollback and unattended carrier validation remain open.

## Bench status and next checks

Completed live 2026-12-18:

- `/dev/fmem` read from `dji_services`; early `ro.boot.init_rc` hook with
  stock-preserving imports; pre-free `.init` capture at 0.748 s (589,824 B, zero eMMC
  writes); stock `default.prop`/flat-file restore and post-reboot stock verification;
  stock DUML `19/31` ADB re-entry. Details in
  [N3 early boot hook](n3-early-boot-hook.md).
- Host-built N3 SD-OS bundle: patched Image, DTB, initramfs (`Alpine` busybox/musl +
  static `sd-mount`), N3 `sdsvc.x`/fstab/DVR configs, and clean filesystem images with
  xattrs/capabilities; 29/29 host validation checks passed (`e2fsck` clean, bootstrap
  hashes, symlinks, SELinux labels, UUID/label). The N3 early-capture/profile port
  passes 43/43 kernel witness checks.
- Load-only normal `kexec` gate from `dji_services` under Enforcing with the built
  Image/DTB/initramfs in RAM: load and unload both returned 0, `kexec_loaded` went
  0→1→0, crash slot stayed loaded and untouched; no `-e` or `-p` was used.
- Reduced deployment set (64 MiB N3BOOT, 512 MiB N3VENDOR, 2 GiB N3ROOT) written to
  the card's N3BOOT/N3ROOT/N3VENDOR partitions through a `dji_services` network
  listener streaming gzip directly to the block devices (no host card reader, no
  `/vendor` writes). Readback hashes match the images; the 2 GiB N3ROOT filesystem
  occupies the start of its 8 GiB partition, with trailing space unused. `N3VIDEO`
  stayed mounted and its write counters were unchanged.

Completed live 2026-12-20/21/22 (one-shot manual `kexec` boots and read-only SD-OS runs):

- Enforcing and `androidboot.selinux=permissive` N3 SD-OS boots (2026-12-20);
  permissive AP-side evaluation and unchanged secure-world blockers in
  [N3 SD-OS permissive evaluation](n3-sd-os-selinux-permissive.md).
- Read-only SD-OS boot and mount layout (2026-12-21): `mmcblk0` only (eMMC absent),
  `N3ROOT` root/data/cache, `N3VIDEO` as `emulated`/`sdcard0`, `N3VENDOR` at
  `/vendor`; stock services running.
- Read-only telemetry: display/backlight/PWM/sysfs IRQ profile
  ([display & compositor](../mods-and-ui/display-compositor-and-ui.md#4-live-n3-display-backlight--interrupt-profile-2026-12-21-sd-os-090029024)),
  `omc-v1` temperature (`63–66 °C` live, `temp_valid=1`), media config and
  `dji_media_server` handles ([N3 DVR media storage](n3-dvr-media-storage.md#live-sd-os-media-storage-verification-2026-12-21-build-29024)),
  storage throughput (~21.5–21.9 MB/s) and hardware H.264 encode
  ([analog DVR design](../sdr/analog-dvr-design.md#7-bench-plan--needs-the-goggles)),
  and live RX-path VTX route/antenna survey
  ([cadence](../sdr/n3-analog-cadence.md#live-vtx-route-profiling-2026-12-22-sd-os-090029024),
  [antennas](../sdr/antenna-paths-and-combos.md#9-live-n3-5800-mhz-vtx-survey-2026-12-22-sd-os-090029024)).

Remaining:

1. Repeatable cold-boot stress testing via a safe carrier/`upgrade_test` lane and a
   clean restore/rollback record; first one-shot SD-OS boots succeeded, but unattended
   cold-boot autostart is not yet installed or validated. Verify display/panel without
   iris, touch/buttons, audio, camera/video, GNSS/Wi-Fi/BT, USB/ADB, SELinux Enforcing,
   vold/DVR on `N3VIDEO`, and shutdown/reboot across cycles. Also test kill/cancel
   during handoff and card-absent boot; the preflight cross-checks staged payload vs
   card `.n3-boot` Image/`payload.sha256` drift (`--payload` + `--card-root`),
   covering the observed `499e8c61…` card vs `c84c71cb…` staged-payload mismatch.
   On 2026-12-25 the card payload was verified intact by raw ext4 read when mount
   was denied, and a one-shot SD-OS `kexec -e` on stock N3 `1300`/38448 booted and
   rolled back cleanly; no card payload write was issued (see
   [SD-OS probe](n3-sdos-probe.md#n3-1300-raw-card-verification-and-one-shot-sd-os-kexecrollback-2026-12-25)).
2. Diff the N3 `stock_transition.sh` hardware reads against `/dev/fmem`/sysfs before
   porting the handoff to the early boot hook; validate the N3 display/camera/audio/
   USB/ADB and vold behaviour on repeat boots.
3. Measure pre-`kexec` and post-switch-root eMMC write-sector deltas; the stock
   first-stage mounts remain a known residual (eMMC absence during SD-OS operation was
   observed 2026-12-21).
4. Install early-hook autoboot only after restore/rollback, kill/cancel and card-absent
   tests pass. DVR/media storage paths are in
   [N3 DVR media storage](n3-dvr-media-storage.md); stock `BackgroundRecord`
   still hardcodes `/mnt/media_rw/emulated` and waits on live verification.
5. Residual eMMC write-sector delta measurement before `kexec` and after
   `switch_root` (or a passive `n3_blk_trace` attribution run) remains live;
   the offline static follow-up changed tooling/docs only and made no device
   writes.

### Raw-card verification and 1300 one-shot kexec/rollback (2026-12-25, LIVE)

On stock N3 `1300`/38448, mounting `mmcblk1p2` read-only was denied for both
`dji_services` and `su`; root-ADB raw block reads plus an offline ext4 parser
verified the card without mounting it: `.n3-boot/DISABLED` present and
`payload.sha256` 5/5 (working `Image` `499e8c61…`, DTB `0fb1ce83…`, rootfs
`c86db7a0…`, bootargs `bf4978c2…`, root_uuid `34fcf6db…`), with
`n3_sdos_preflight.py --card-root` passing 3/0/0. The payload was staged to
`/data/local/odji/n3boot` from those raw bytes, loaded with `kexec -c -l`
(`kexec_loaded` 0→1→0, crash slot 1) and executed with `kexec -c -e`; the SD OS
booted as `N3SDADB` (boot_id `1118694d…`, build `29024`, Permissive,
`init_rc=/sdsvc.x`, eMMC absent, `console-ramoops-0` 47,472 B preserved,
`pwm1` absent). `/system/xbin/busybox reboot -f` plus DCS recovery returned
stock build `38448` slot 2 (final boot_id `6b0a00e8…`, Enforcing, `/vendor` ro
29 entries, radio `2ca3:1020` 5000M C5, slot 2 active/EXT_CSD `0x50`,
counters 0). Raw card verification after rollback repeated payload 5/5
unchanged; SD-OS mounts N3ROOT `/data` rw so data-tree logs may have changed.
The newer host-staged `c84c71cb…` payload remains undeployed. Full details:
[SD-OS probe](n3-sdos-probe.md#n3-1300-raw-card-verification-and-one-shot-sd-os-kexecrollback-2026-12-25).

## Runtime-permissive implications and validation plan (2026-12-22)

**Device / build:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024` (one
live unit for the runtime-permissive result and 2026-12-18 kexec/SD deployment);
G3 `zv902` build `38460` is comparison only. **Method:** reconciliation of the
PR #92 live runtime-permissive result (2026-12-21), the PR #93 live N3 raw-block
read record (2026-12-22), the 2026-12-18 live N3 load-only kexec gate and SD-card
deployment, the 2026-12-20/21/22 one-shot manual N3 SD-OS boots and read-only
telemetry, static N3 profile/FDT analysis, embedded config/symbol inspection, and
recovery tooling; no new hardware measurement in this pass. **Sources:** this page,
[N3 early boot hook](n3-early-boot-hook.md),
[N3 SD-OS permissive evaluation](n3-sd-os-selinux-permissive.md),
[SELinux and injection](../root-and-security/selinux-and-injection.md),
[LK boot and slot fallback](../root-and-security/lk-boot-and-slot-fallback.md),
[rescue matrix](../root-and-security/rescue-matrix.md), [ZV902 matrix](zv902-firmware-matrix.md),
[n3_selinux.py](../../tools/root/n3_selinux.py), [n3_dump.sh](../../tools/root/n3_dump.sh),
[n3_rescue.py](../../tools/rescue/n3_rescue.py) and
[safe-restore README](../../tools/safe-restore/README.md). **Limitations:**
runtime-permissive is live-verified on stock N3 fw 0900 and in the 2026-12-20
permissive SD-OS boot (scoped to that SD-OS boot, not the stock PR #92 runtime
toggle); N3 SD-OS one-shot manual boots and read-only telemetry are **LIVE**, while
repeatable cold-boot carrier, restore/rollback and eMMC-write-delta gates remain
open. Items marked **HYPOTHESIS** below still need the listed device test.
Capability, module and storage mechanics are in
[runtime permissive surface](../root-and-security/runtime-permissive-surface.md)
and [SELinux and injection](../root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module);
this section stays scoped to the SD-OS/bootchain track.

**Offline config/symbol additions (N3 `0900`/`1000`, G3 `1400`/`1600`; **STATIC**):**
`CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE` and `CONFIG_MODVERSIONS` are absent
(module loading still requires `CAP_SYS_MODULE`, SELinux `module_load`/path and
matching vermagic/ABI). `CONFIG_KPROBES=1` and `CONFIG_DEBUG_FS=1` are built-in,
while `CONFIG_KPROBE_EVENTS`, `CONFIG_FTRACE`, `CONFIG_FUNCTION_TRACER`,
`CONFIG_TRACEPOINTS`, `CONFIG_TRACING`, `CONFIG_USB_MON` and
`CONFIG_BLK_DEV_IO_TRACE` are absent, so tracefs, ftrace, tracepoints and usbmon
are not compiled in; passive module kprobes require a GPL-compatible module via
GPL-only `register_kprobe` (**HYPOTHESIS** until built/tested). `CONFIG_SECURITY_YAMA`
and `CONFIG_DEBUG_CREDENTIALS` are absent. `CONFIG_BLK_DEV_RAM` and
`CONFIG_BLK_DEV_LOOP` are absent; `CONFIG_ZRAM=1` only on G3 `1400`/`1600`.
Built-in USB video/gadget/configfs/functionfs/usbnet/CDC/RNDIS/QMI, ACM, serial,
HID, input-uinput/evdev and PWM/GPIO sysfs support is static only until live
binding confirmation (full list in [runtime permissive surface](../root-and-security/runtime-permissive-surface.md));
N3 `0900` additionally has RT/debug/display/VTX options including `CONFIG_RT_MON`,
`CONFIG_DJI_BPF`, `CONFIG_DRM_DJI` and `CONFIG_DRM_DJI_VOP_V4`; G3 `1400`/`1600`
have `CONFIG_DJI_BPF` and `CONFIG_DRM_DJI` but not `CONFIG_RT_MON`, and specific
USB serial/network chip drivers plus out-of-tree `rtl88xxau` are absent on the
inspected builds. On N3
`0900`, `production_kernel_Image.bin` has 5,410 non-GPL and 4,707 GPL-only
exports: `__ioremap`, `memremap`, `__put_cred`, `prepare_kernel_cred`,
`override_creds`, `revert_creds`, `kernel_write`, `input_register_handler` and 18
`dji_display_*` symbols are non-GPL, while `register_kprobe`, USB and `pwm_request`
examples are GPL-only; `kallsyms_lookup_name` exists at `0xffffffc010147c68` but
is not exported. `put_cred` is `static inline` in `include/linux/cred.h`; only
non-GPL `__put_cred` is exported. G3 export tables have not been verified like
N3 `0900`.

### Runtime-permissive boundary

| Property | Evidence | Bearing on SD-OS / bootchain |
|---|---|---|
| Implementation | **LIVE** (2026-12-21, one N3 fw 0900/build 29024): `tools/root/n3_selinux.py` places a 4 MiB ext4 image labelled `u:object_r:system_file:s0` in a verified all-zero 4 MiB slice at 124 MiB of the inactive vendor slot, maps it read-only with `dm-linear`, and loads a module that writes `/sys/fs/selinux/enforce`; both modules return `-ECANCELED` so none stays loaded. `enable` also places `n3_selinux_dmslice` in active `/vendor`; active dmslice and inactive vendor slice persist until `restore`. The tool requires root ADB, USB network link, exact device/version/kernel match, and opens an unauthenticated root shell on TCP 4444 only for its commands | Volatile and vendor-modifying until `restore`; run `restore` before firmware update, factory reset or risky kexec tests. It is not a cold-boot carrier |
| Persistence | **LIVE**/**STATIC**: mode is RAM state; reboot returns Enforcing (`n3_selinux.py`, `selinux-and-injection.md` §4). A `kexec` into the SD OS enters that kernel/initramfs with its own bootargs/policy; stock runtime-permissive state does not carry across | Unattended cold boot still needs a boot-persistent carrier: flow A early `ro.boot.init_rc` hook (edits flat `/vendor/default.prop` and rc; capture live-verified only), flow B GPS carrier, or flow C `upgrade_test`. The SD OS is staged Enforcing, so bootstrap helpers must still satisfy Enforcing labels/capabilities unless SD bootargs explicitly set permissive; a permissive SD-OS boot was validated on 2026-12-20, while the default staged payload remains Enforcing |
| Policy versus capabilities | **STATIC**: `dji_domain` has SELinux `capability sys_boot`; `su` lacks that policy permission. Stock PR #92 `CapEff`/`CapPrm`/`CapBnd` are unmeasured; the 2026-12-20 N3 SD-OS permissive boot (**LIVE**, not stock PR #92) showed a `su`-spawned process with `CapEff=0x3fffffffff`. Permissive relaxes SELinux LSM allow denials; it does not grant Linux capabilities, lift the `/dev/mem` System-RAM `EPERM` (consistent with `CONFIG_DJI_STRICT_MEM=1`/`CONFIG_DEVMEM_ADDR_LIMIT=1`), or change dm-verity or secure-world/bootloader state | `dji_services` `kexec_load` and raw block writes already work under Enforcing; raw block **reads** from `su` are **LIVE** under PR #92 permissive (N3 `0900`, PR #93 26-target ~7.3 GiB dump with matching host/device SHA-256; Enforcing denied reads); `su` `kexec`/`reboot` and direct block **writes** under permissive are **not established** without a capability audit (later one-shot manual SD-OS boots are recorded separately) |
| What permissive can help with | **HYPOTHESIS** (except mode read in **LIVE** tool and raw block reads in **LIVE** PR #92 permissive session): lifts SELinux denials in a running stock session, e.g. `su` reading SELinux mode/dmesg/procfs, `dji_services` executing/mapping `/data` debug helpers without relabeling, block-device writes if DAC/capabilities permit, or experimental probe modules. Labelled `system_file` module loading itself already works under Enforcing (**LIVE**, PR #92) | Useful for interactive stock-session bring-up/debug probes; not needed for `dji_services` `kexec_load`, labelled module loading, or the already-live `dji_services` SD block-write deployment. Does not close bootchain/secure-world blockers |
| Existing live references | **LIVE** (2026-12-18): load-only normal `kexec` gate from `dji_services` under Enforcing; SD-card partition deployment by `dji_services` streaming gzip to block devices with readback hashes and unchanged `N3VIDEO` counters. **LIVE** (N3 `0900`/29024, PR #92 permissive, 2026-12-22): raw block **reads** from `su` ADB shell of all 26 dump targets (~7.3 GiB) with matching host/device SHA-256, recorded in the PR #93 [n3_dump.sh](../../tools/root/n3_dump.sh) description (read-only/dry-run by default without changing SELinux state; Enforcing denied `su` raw reads; writes not tested; caveat: final script validated with mock adb after device disconnect before a final live rerun, while the capture method and dump were live). **LIVE (G3)** (2026-12-20): G3 `zv902` build 38460 booted the second-sight SD OS (`G3ROOT`/`G3VENDOR`/`G3VIDEO`, eMMC disabled; [ZV902 matrix](zv902-firmware-matrix.md)). **LIVE (N3 SD-OS)** (2026-12-20/21): one-shot manual `kexec -e` boots (enforcing, and `androidboot.selinux=permissive` scoped to that SD-OS boot, not stock PR #92) and read-only N3 SD-OS telemetry (display/PWM/thermal/media/encoder) | N3 SD-OS one-shot boots and read-only telemetry are live; repeatable cold-boot carrier, restore/rollback and eMMC-write-delta gates remain open |

### Claim reconciliation

| Report claim | Repo evidence and label | Verdict / required test |
|---|---|---|
| **Blocker #4:** a `.ko` can `ioremap` LCDC/display, DMA, VISUB/MCTF clocks and power domains and cleanly quiesce hardware at bring-up | FDT `build_sd_dtb` checks cover storage, `/chosen`, memory, pstore/ramoops, VISUB/MCTF IDs and clock gates (**LIVE FDT / STATIC**, 2026-12-18); `/dev/mem` System-RAM reads are `EPERM` (N3 `0900` config has `CONFIG_DJI_STRICT_MEM=1`/`CONFIG_DEVMEM_ADDR_LIMIT=1`, no `CONFIG_STRICT_DEVMEM`/`CONFIG_IO_STRICT_DEVMEM`); `stock_transition.sh` quiesce reads use `/dev/mem`; no N3 quiesce path is validated (**STATIC**). N3 `0900` exports `__ioremap` and `memremap` non-GPL and 18 `dji_display_*` symbols non-GPL (**STATIC** export table) | **HYPOTHESIS.** `ioremap` for MMIO is plausible and the N3 `0900` export table confirms `__ioremap`/`memremap` and `dji_display_*` exports, but the repo has no proof of exported clock/power-domain APIs, register maps, or a safe quiesce sequence. Direct LCDC/DMA/clock/power-domain writes risk bus hang, panic or watchdog reset. First test a read-only `ioremap` probe of display/DMA/clock state and diff against `stock_transition.sh` expectations; only then controlled writes with rollback and watchdog/panic safety. Permissive does not restore `/dev/mem` |
| **Blocker #1:** a read-only probe `.ko` can verify `sdhci_dji_ops+0xC8` (eMMC tuning-save callback, non-zero on N3) and call `.data`/`__ro_after_init` baselines live before first `kexec -e` | The G3 eMMC tuning-save guard target `sdhci_dji_ops+0xC8` is already recorded non-zero from N3 profile analysis (**STATIC**, blocker #1); the N3 host prototype has 1,264 applied cold-state rules (1,242 base + 22 extra), 39 offset remaps, 12 base-rule skips across 8 G3-only symbols, N3 pads in `0x9A8100..0x9A9080` and 43/43 host witness checks; `ramoops_probe+0x100` witness matches, while `genpd_power_off_unused+0x50` must use N3 bytes (**STATIC/REPLAY**). N3 `0900` export table has `__ioremap`/`memremap` non-GPL, `register_kprobe` GPL-only with `CONFIG_KPROBES=1`, and no exported `kallsyms_lookup_name`; module signing (`CONFIG_MODULE_SIG`/`CONFIG_MODULE_SIG_FORCE`) and `CONFIG_MODVERSIONS` are absent but capability/policy/vermagic still apply (**STATIC**); G3/`1000` export tables are not verified. Phase 4.1 host-side probe/baseline and read-only preflight are in [N3 SD-OS probe](n3-sdos-probe.md) (**REPLAY/STATIC** build + **LIVE** read-only gates) | **HYPOTHESIS** only for a live probe; the non-zero offset is not new. A probe would **read and compare** `.data`/`__ro_after_init` words against profile baselines, not write them: `__ro_after_init` is read-only after init (write-protected), and second-sight's resets are static image patches. A custom module may use the PR #92 labelled-ext4 route (modules loaded under Enforcing), but live custom-module loading, kernel ABI/vermagic and symbol access are not tested yet |
| **Blockers #5 & #3:** permissive lets `su` run `kexec -c -l`/`-e` and image `mmcblk1p*` directly without `/vendor/default.prop` edits; final unattended cold boot still needs an Enforcing `ro.boot.init_rc` carrier | Only `kexec_load` exists; crash slot loaded while normal slot free; load-only gate passed from `dji_services` under Enforcing 2026-12-18 (rc 0, `kexec_loaded` 0→1→0, `kexec_crash_loaded` stayed 1; no `-e`/`-p`) (**LIVE**), followed by one-shot manual `kexec -e` SD-OS boots on 2026-12-20/21 (**LIVE**). SD-card deployment wrote `N3BOOT`/`N3ROOT`/`N3VENDOR` through a `dji_services` block-streaming listener under Enforcing; readback hashes matched, `N3VIDEO` counters unchanged (**LIVE**). `su` lacks `sys_boot` policy and safe-restore records `su` denied block writes under Enforcing; raw block reads from `su` are **LIVE** under PR #92 permissive (PR #93), but stock-PR-#92 capability bitmaps are unrecorded and the N3 SD-OS permissive boot recorded full effective capabilities for a `su`-spawned process (**STATIC/LIVE**). PR #92 writes active `/vendor/n3_selinux_dmslice` and the inactive vendor slice until `restore`, without editing `/vendor/default.prop` (**LIVE/STATIC**) | **Partly DISPROVEN / partly HYPOTHESIS.** Permissive is not required for `dji_services` `kexec_load` or SD imaging; both already work under Enforcing. `su` kexec/reboot and block **writes** under permissive are not established (raw block **reads** are LIVE under PR #92 permissive, PR #93): audit `CapEff`/`CapPrm`/`CapBnd` and do a safe load/unload probe before claiming; SELinux permissive does not grant `CAP_SYS_BOOT`. "Zero `/vendor`" is inaccurate for PR #92 itself (flat active dmslice plus inactive vendor slice until restore), though it avoids `/vendor/default.prop`. The cold-boot need is correct, but not exclusive to `ro.boot.init_rc`: any persistent carrier (flow A/B/C) is required; runtime permissive disappears on reboot and kexec into Enforcing SD OS stays Enforcing |
| **Safer kexec debugging:** a `.ko` can test ramoops/pstore survives reboot, verify crash slot (`Image_k2`) does not collide with `0x5000000..0x1dffffff`, and log PID/LBA-exact `mmcblk0` writes via `block_rq_issue` tracepoints | FDT pstore/ramoops nodes satisfy `build_sd_dtb` checks and `ramoops_probe+0x100` matches (**LIVE FDT / STATIC**); no repo evidence of live pstore reboot persistence; inspected N3 `0900`/`1000` and G3 `1400`/`1600` embedded configs have `CONFIG_TRACING`, `CONFIG_FTRACE`, `CONFIG_FUNCTION_TRACER`, `CONFIG_TRACEPOINTS`, `CONFIG_KPROBE_EVENTS`, `CONFIG_USB_MON` and `CONFIG_BLK_DEV_IO_TRACE` absent (**STATIC**), and `CONFIG_KPROBES=1` with GPL-only `register_kprobe`. Crash slot is loaded (`kexec_crash_loaded=1`), 12 MiB; the 2026-12-18 load-only gate accepted four segments in `0x5000000..0x1dffffff` while the crash slot stayed loaded (**LIVE**). `Image_k2` is the stock crash kernel loaded by `dji_crashdump.sh` via `kexec -p`; `panic` p3 is the kpanic dump sink (**STATIC**). The existing residual-write plan uses `/sys/block/mmcblk0` write-sector deltas (**STATIC**) | Collision at load time is already **DISPROVEN** by the live load-only gate; the exact crash region can be read via `/proc/iomem` from `dji_services` or a module before `-e`; one-shot manual `kexec -e` SD-OS boots succeeded on 2026-12-20/21, while pre-`-e` crash-region/ramoops checks remain open. Ramoops persistence remains **HYPOTHESIS**: test reserved-memory/driver binding and `/sys/fs/pstore` across a controlled reboot without overwriting crash records. Tracefs/`block_rq_issue` tracing is not compiled in on the inspected builds; for PID/LBA attribution use sysfs sector deltas or build/test a GPL-compatible passive module kprobe hook (**HYPOTHESIS**; `register_kprobe` GPL-only, `kallsyms_lookup_name` not exported). PID/LBA tracing complements, not replaces, sysfs sector deltas. AP UART is unknown/unavailable; LK logs are recoverable from env `lk_log_1..5` |
| **Slot-fallback warning:** repeated watchdog resets increment LK `crash_counter` and can trigger automatic fallback to the inactive slot, so move the PR #92 image to SD or `panic` during bring-up | Framework/static mechanism: abnormal boot (`Panic`/`panic`/`hung`/`crash`/`Watchdog` detection in `sw_boot`) increments `crash_counter`; past the LK threshold LK switches slot; the site and threshold are inside encrypted LK; userspace clears counters on a healthy boot (`dji_e3t_platform_config.sh:274-280`); live boot0=fw1000 while running slot2/fw0900 is consistent with a prior fallback (**STATIC/LIVE env**). PR #92 leaves a 4 MiB slice at 124 MiB in the inactive vendor slot and dmslice in active `/vendor` until `restore`; whether fallback boot checks the vendor image is unknown (**STATIC/LIVE**) | Mechanism confirmed at framework/static level; threshold and whether the modified vendor slice breaks a fallback boot are **HYPOTHESIS/unverified**. Repeated watchdog resets during kexec bring-up are a real risk: run `n3_selinux.py restore`, keep a current `safe_restore` kit, and check `unrd` counters/`slot_switched` and `EXT_CSD[179]` after failures. Relocating the image to SD or `panic` is an untested mitigation: SD avoids vendor writes but needs an unmounted SD slice/partition; `panic` is GPT p3, 16 MiB (live-verified kit), non-boot-chain kpanic dump sink—a 4 MiB image there overwrites crash dumps and may conflict with kpanic, so back it up and use safe-restore gates. If fallback happens before `restore`, active/inactive roles swap and `n3_selinux.py restore` can skip the old dmslice because it checks active `/vendor` (**STATIC code analysis, unverified**) |

### Validation plan (ordered)

| # | Test on stock N3 fw 0900 / SD-OS lane | Pass evidence | Safety |
|---:|---|---|---|
| 1 | Audit `su:s0` and `dji_services` `CapEff`/`CapPrm`/`CapBnd` (`/proc/self/status`) under Enforcing, run `kexec -c -l` + `kexec -c -u` from `su`/`dji_services`, then `n3_selinux.py enable`, repeat the capability audit and load/unload from `su`; no `-e` | Distinguishes SELinux denial from capability `EPERM`; `kexec_loaded` returns to 0; crash slot stays 1 | No `-e`, no `/dev/mem`, run `n3_selinux.py restore`/`disable` and remove test payloads after |
| 2 | Build a minimal read-only probe module with the N3 vermagic and `system_file` label (offline real-header build chain for N3 `0900`/`1000` and G3 `1400`/`1600` verified in [kernel module build chain](../root-and-security/kernel-module-build-chain.md); the Phase 4.1 probe was live-loaded read-only as `dji_services` under Enforcing — see [N3 SD-OS probe](n3-sdos-probe.md)); read `sdhci_dji_ops+0xC8`, profile `.data`/`__ro_after_init` words and (after address validation) `ioremap` LCDC/DMA/clock registers; log results, return error so it does not stay loaded. N3 `0900` exports `__ioremap`/`memremap` and 18 `dji_display_*` symbols non-GPL; `register_kprobe` is GPL-only with `CONFIG_KPROBES=1` and `kallsyms_lookup_name` is not exported (**STATIC**); module signing/MODVERSIONS absent, but capability/policy/vermagic still apply | Values match N3 profile/static expectations; no panic; `__ro_after_init` writes avoided | Read-only only; back up/restore the image slice; no MMIO writes yet |
| 3 | Only after #2: controlled hardware-quiesce writes for display/DMA/VISUB/MCTF clocks and power domains mirroring `stock_transition.sh`; verify no watchdog/panic, diff against `/dev/fmem`/sysfs reads and block-write deltas, and roll back | Clean quiesce with no watchdog reset; parity with `stock_transition.sh` requirements | Stop on hang/watchdog; keep stock restore path; do not assume exported APIs |
| 4 | Ramoops/pstore test: verify reserved-memory/ramoops probe, `/sys/fs/pstore` entries and crash region; test record survival across a controlled reboot/kexec | Record persists across the tested reset and is readable from the next boot | Back up existing pstore/`panic` content first; do not overwrite existing crash dumps |
| 5 | Tracefs/block tracepoints are absent in inspected N3 `0900`/`1000` and G3 `1400`/`1600` embedded configs (`CONFIG_TRACING`/`FTRACE`/`TRACEPOINTS`/`BLK_DEV_IO_TRACE`/`KPROBE_EVENTS` absent; **STATIC**); compare `/sys/block/mmcblk0` write-sector deltas during the pre-`kexec` window; if module attribution is needed, build/test a GPL-compatible passive kprobe hook (`register_kprobe` GPL-only, `kallsyms_lookup_name` not exported) | PID/LBA-exact writes attributed if module hook tested; otherwise totals agree with sysfs sector deltas | Keep trace volume bounded in RAM; no persistent `/data` log writes |
| 6 | Before kexec bring-up: `n3_selinux.py restore`, `safe_restore.py verify --complete --live`, record `unrd` counters/`EXT_CSD[179]`; if testing SD/`panic` image relocation, back up the target, verify readback and restore it after; after any failed boot inspect `unrd`/`lk_log_*`/boot reason. Phase 4.1 ran the read-only preflight (39/0/2) and controlled one-shot `kexec -e`/stock rollback: `crash_counter=0`, slots baseline, vendor `ro`/14 entries, TCP 4444 closed ([N3 SD-OS probe](n3-sdos-probe.md)) | Baseline restored; fallback state (`crash_counter`, `slot_switched`, active slot) understood after failure | Follow safe-restore gates (no active slot, bootloader/env explicit, rpmb always refused); leave `boot.mode=none` |
| 7 | Repeatable N3 SD-OS cold-boot gate: one-shot manual `kexec -e` boots were observed (enforcing and permissive, 2026-12-20/21, and the controlled Phase 4.1 permissive rollback on 2026-12-22) with eMMC absent and storage/services up; now choose an unattended carrier lane, validate restore/rollback, kill/cancel and card-absent, then repeat cold boots and check Enforcing/eMMC-write deltas | Repeatable N3 SD-OS boots; all remaining boot checks above pass | Only after manual restore/rollback, kill/cancel and card-absent tests; G3 38460 live boot is reference only |

No vendor binaries, keys or decrypted firmware are included in this repository;
the production kernel and rootfs files referenced above were kept in local scratch
only.
