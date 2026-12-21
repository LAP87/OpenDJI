# N3 SD-card OS (eMMC replacement): second-sight port assessment

**Date:** 2026-12-18 · **Scope:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024`;
comparison with [`earlynerd/second-sight`](https://github.com/earlynerd/second-sight)
(G3 `zv902`, builds 35808/38460, commit `1501b41`). Initial assessment 2026-12-18;
the same day's live early-hook and pre-free `.init` capture test, with stock
restoration, is in [N3 early boot hook](n3-early-boot-hook.md). Later that day the
host-built N3 bundle, load-only `kexec` gate and SD-card deployment were exercised;
a live **N3 SD-card OS boot** was subsequently observed read-only on 2026-12-21
(`e3t_zv300`, fw `01.00.0900` / build `29024`, `Permissive`, `androidboot.init_rc=/sdsvc.x`,
`initcall_blacklist=kpanic_init,dji_minidump_init`): `/sys/block/` exposes only
`mmcblk0` (`f9304000.dwsd0`, **no eMMC `dwmmc0`**); `mmcblk0p2` (`7.8G`, `4.2G` avail)
backs `/` (`ro`) and `/data`, `/cache`, `/blackbox`, `/cali`, `/factory_data` (`rw`);
`mmcblk0p3` (`51G`, exFAT) is mounted at `/mnt/media_rw/emulated` with `sdcard0`
symlinked to it; `mmcblk0p4` is mounted at `/vendor` (`rw`); `dji_glasses` and
stock services are running.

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
| `/dev/mem` | Opens; System-RAM reads return `EPERM` (`devmem limit`) from `su:s0` and `dji_services` | G3 extraction/worker path cannot be reused; no permissive toggle on N3 |
| `/dev/fmem` | Read-only physical-memory device (`crw------- root root`, `u:object_r:device:s0`); readable from `su:s0` and live-read from a `dji_services` `LD_PRELOAD` service (2026-12-18); maps System RAM `00000000-3b9fffff` (954 MiB); writes return `EINVAL` | **Working read-only route** for the warm kernel and early capture helper |
| `/proc/kcore` | Absent; `/proc/iomem`, `/proc/kallsyms`, `/proc/version` denied to `su:s0` (P3 read them in `dji_services`) | Use `/dev/fmem`; profile values are not needed at runtime |
| Production kernel | Read via `/dev/fmem` at physical `0x80000`, `image_size=0x1c75000` = 29,839,360 B; banner `Linux version 5.4.123-rt59-g9f5c230d0af7-ab29024 ... #4 SMP PREEMPT_RT Wed Mar 25 12:27:08 CST 2026` | Same kernel lineage as G3 (`g9f5c230d0af7`, `5.4.123-rt59`), new build 29024 |
| Kernel kallsyms | Base `0xffffffc010080000`, table at image offset `0xB40A00`, 85,855 symbols; decoded System.map SHA-256 `adfbb5e1dc8c14811e173497d509df00925da861b902110762d5c82dca747fbe`; `_text` offset `0`, `_sinittext` `0xE30000`, `_einittext` `0xE66A40` (`_sinittext` length `0x36A40`) | N3 profile constants can be derived; `/proc/iomem` shows code `0x80000-0xEAFFFF`, reserved init gap `0xEB0000-0xF3FFFF` (0x90000), data `0xF40000-0x1CF4FFF` |
| `.init` in warm dump | The warm dump is not a pre-free capture; the init pages are freed after `start_dji_system.sh` runs `cat /proc/deferred_initcalls` | Resolved live: the early `ro.boot.init_rc` hook captured 589,824 B at physical `0xEB0000..0xF3FFFF` at 0.748 s, about 1.09 s before `free_initmem()` (1.843 s); see [N3 early boot hook](n3-early-boot-hook.md) |
| Early init hook | `/vendor/default.prop` is loaded before `LoadBootScripts()`; non-empty `ro.boot.init_rc` makes init parse only that rc. A flat `/vendor` rc importing the stock list and a `dji_services_exec` carrier ran at 0.637 s | Live-verified flat alternative to the G3 pad + `gps.default.so` proxy for capture; early SD-mount use is not yet live-tested |
| FDT `/sys/firmware/fdt` | 165,929 B, raw SHA-256 `e5418dd2be3f920213d1381a81cb84f2ce8ec035913dbbecb5e495607bc9560a`; normalized SHA-256 `8137703042079e0bb8c2a0ca9f960a8ebe724eaa4fda33f152c837d18b1156c4`; 1,151 nodes | Storage, `/chosen`, memory, pstore/ramoops, VISUB/MCTF IDs and clock gates all satisfy `build_sd_dtb` checks; only node count (G3 pins 1,220) and profile hash differ |
| SELinux policy | `dji_domain` has `capability sys_boot`; `su` does not. `dji_services`, `start_dji_system` and `su` can read/write `device`/`kmem_device` char files | `kexec_load`/`kexec -e` are permitted from `dji_services` by policy (not executed yet); `su` cannot reboot/kexec; no permissive toggle is needed for the syscall itself |
| `kexec` | `/system/bin/kexec` present; `/sys/kernel/kexec_loaded=0`, `/sys/kernel/kexec_crash_loaded=1`, `kexec_load_disabled=0` | Crash-kernel loading is live; load-only normal `kexec` gate passed 2026-12-18 from `dji_services` under Enforcing (load rc 0, `kexec_loaded` 1, unload rc 0, `kexec_loaded` 0, crash slot stayed 1); `-e` not run yet |
| Stock files | `/init` `1b34d3d4…`, `/init.rc` `7d5271d5…`, `/init.devtmpfs.rc`/`/init.environ.rc`/`/logo` match G3 hashes; `/vendor/build.prop` `0a3d7e1a…`, `fstab.e3t` `8b16b7fa…`, `product_config.sh` `ec8321c6…`, `dji.json` `8f284849…`, `media_storage_conf.json` matches G3 `4c43620b…`, `spi-slave-nrf52810-rx.ko` `00bfc2e6…`; `/system/etc/init` has 29 files (G3 19) | Need a new `BuildProfile` and N3 `initramfs.py` service/property/module lists; G3 `/vendor/firmware/iris` set is absent on N3 |
| `/vendor` | Stock vendor UUID `57f8f4bc-abf4-655f-bf67-946fc0f9f25b` (same as G3); only flat files in `/vendor` root can be created; `su` can remount, `dji_services` writes; no `mkdir` in `/vendor` | G3 layout (`/vendor/lib64/gps.default.stock.so`, `/vendor/g3_sd_boot/`, `/vendor/lib64/g3_initcap/`) is not allowed; adapt to flat `/vendor/*` plus backup under `/data` |
| SD storage | Removable card on `f9304000.dwsd0` (`mmcblk1`, 59.5 GiB present, one partition); eMMC on `f9300000.dwmmc0` | FDT already has the storage nodes second-sight expects |

## N3 SD layout and boot flow (host-built and deployed; first boot not yet run)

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
slot.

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
   and `sdhci_dji_ops+0xC8` is not zero. Of the 1,254 `cold_state_rules.json` entries,
   1,231 reference symbols present in the N3 map (14 unique symbols missing, including
   panel/driver statics); several instruction witnesses do match
   (`ramoops_probe+0x100`, `panic`, `vtx_core_online_get+0x18`,
   `pd_property_parse+0x68`, `optee_*`). The N3 host prototype uses page tables
   `0xE23000` and `0xE27000`, 1,244/1,254 cold-state rules (39 offset remaps,
   10 G3-only rule skips), N3 pads inside `0x9A8100..0x9A9080`,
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
   2026-12-18). The G3 proxy path is not usable as-is.
4. **`stock_transition.sh` hardware checks.** It uses `/system/xbin/busybox devmem`
   (via `/dev/mem`) to read DMA/display registers before `kexec`. N3 `/dev/mem` reads
   are `EPERM`; whether `/dev/fmem` exposes the relevant MMIO registers is untested,
   so the quiesce checks need an N3 path or replacement. N3 display/camera/radio node
   names and service properties also differ from G3 and need validation.
5. **kexec on stock Enforcing.** Policy allows `dji_services` `sys_boot`;
   `su` lacks `sys_boot`, `CONFIG_KEXEC_FILE` is off, and the crash slot is already
   occupied. G3's permissive flip (which N3 cannot do) must not be carried over
   blindly. **Load-only gate passed 2026-12-18** from a `dji_services` shell under
   Enforcing: `kexec -c -l Image --dtb=retail-ram.dtb --initrd=rootfs.cpio.gz
   --append=<bootargs> --mem-min=0x5000000 --mem-max=0x1dffffff` returned 0 with four
   segments (entry `0x6e0d690`), `kexec_loaded` went 0→1, then `kexec -c -u` returned
   0 and `kexec_loaded` returned to 0; `kexec_crash_loaded` stayed 1 and neither
   `-e` nor `-p` was used. Payload was staged in RAM under `/dev` via a temporary
   copy on `/data/local/tmp` that was removed; the test left no loaded kernel.
6. **SD OS initramfs.** The N3 host port generates an N3 `sdsvc.x` from the 29 stock
   init files, N3 service/property sets, 26 selected modules of the 54 stock modules
   (no G3 `camecg_drv`/`dji_wl`), N3 root aliases, USB product/typing, comment-only
   `init.mount.rc`, and Enforcing staging. A 29/29 host validation pass covers
   bootstrap hashes, symlinks, SELinux labels/capabilities, `N3ROOT`/`N3VENDOR`
   UUID/label and `e2fsck`. The real N3 initramfs/rootfs boot remains to be validated
   on hardware.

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

Remaining:

1. First SD-OS boot via a safe carrier/`upgrade_test` lane (`kexec -e` has not been
   run). Verify display/panel without iris, touch/buttons, audio, camera/video,
   GNSS/Wi-Fi/BT, USB/ADB, SELinux Enforcing, vold/DVR on `N3VIDEO`, eMMC absence and
   shutdown/reboot.
2. Diff the N3 `stock_transition.sh` hardware reads against `/dev/fmem`/sysfs before
   porting the handoff to the early boot hook; validate the N3 display/camera/audio/
   USB/ADB and vold behaviour on the booted SD OS.
3. Measure pre-`kexec` and post-switch-root eMMC write-sector deltas; the stock
   first-stage mounts remain a known residual.
4. Install early-hook autoboot only after manual first boot and restore/rollback,
   kill/cancel and card-absent tests pass. DVR/media storage paths are in
   [N3 media and DVR storage](n3-dvr-media-storage.md).

No vendor binaries, keys or decrypted firmware are included in this repository;
the production kernel and rootfs files referenced above were kept in local scratch
only.
