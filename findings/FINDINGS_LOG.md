# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-22

| Finding | Status | Source |
|---|---|---|
| **Runtime permissive scope and review follow-ups validated.** PR #92 is live on one N3 `0900`/29024, but permissive only disables kernel SELinux enforcement; capabilities, DAC/mount state, seccomp, other LSMs and userspace checks remain. Saved SD-OS permissive logs show `CapEff=0x3fffffffff` and readable `dmesg`/`/proc/iomem` but `/proc/kallsyms` empty, `/dev/mem` RAM `EPERM`, tracefs `ENODEV`, and `runcon`/`setprop` still denied. PR #92 cred leak, dmslice fail-open/path compare/alignment/`strtoull`, Python slot/install/stderr/remount and TCP 4444 root-shell issues are confirmed statically. | ✅ live tool + ⚠️ static/offline + replay | [Runtime permissive surface](root-and-security/runtime-permissive-surface.md) |
| **Kernel module ABI and G3/N3 offline matrix.** `kheaders.ko` exists across N3 `0112`–`1000` and G3 `0029`–`1600`; embedded configs show no `MODULE_SIG`/`MODULE_SIG_FORCE`/`MODVERSIONS`, no `BLK_DEV_RAM`/`LOOP`, G3-only `ZRAM`; headers lack `Module.symvers`. G3 `1600` kernel commit is `g4d0cc6697013-ab38460`. G3 CIL allows `module_load` only for `dji_domain`, while `su` can write `/blackbox` (`sys_perf_monitor` sink static-only). N3 `1000` vermagic is `ab32056` but `19/31` is closed and the tool rejects it. | ⚠️ static/offline | [Runtime permissive surface](root-and-security/runtime-permissive-surface.md), [G3 build support](firmware/g3-build-support-requirements.md) |
| **SD-card OS/bootchain and mods/display/SDR scope reconciled.** Existing N3 `kexec` load-only and block deployment ran under Enforcing from `dji_services`; permissive does not grant `su` capabilities or replace cold-boot carriers. Module MMIO quiesce, ramoops persistence, block tracepoints, direct preload/bind/ptrace and kernel display/input/PWM/DVR paths remain hypotheses. Host `.ko` cannot lift M7/USB/CPU ceilings; "leaked URB locks" is disproven; 50 µs sleep is idle-only; Bulk Streams and tracefs/kprobes availability are unverified. Unmerged branches record live N3 SD-OS permissive/telemetry evidence to absorb separately. | ⚠️ static/offline + live G3/replay + branch live | [N3 SD-card OS](firmware/n3-sd-card-os.md#runtime-permissive-implications-and-validation-plan-2026-12-22), [Permissive-mod surface](mods-and-ui/permissive-mod-surface.md), [Permissive SDR host](sdr/permissive-sdr-host.md), [USB host drivers](digital-video/usb-host-driver-options.md) |

Detailed session table: [22 December 2026](log/2026-12-22.md).

## 2026-12-21

| Finding | Status | Source |
|---|---|---|
| **N3 runtime SELinux permissive.** A kernel module loaded from a `system_file`-labelled ext4 image writes `/sys/fs/selinux/enforce`. The image sits in an all-zero slice of the inactive vendor slot, mapped with `dm-linear`. `enable`, `disable` and `restore` work end to end, and `restore` zeroes the slice. | ✅ live (N3 `0900`/29024) | [SELinux runtime permissive](root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module) |

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| **N3 `gps.default.so` loader edge confirmed:** `/system/lib64/libduml_hal.so` (`944,976 B`, SHA-256 `3df35f7d…`) contains `/vendor/lib64/gps.default.so` and `dlopen`/`dlsym`; `analog-n3`/tinkerglass PR #228 swap the 15-byte `DT_SONAME` to `DT_NEEDED` `/vendor/b.so` (stock MD5 `3d165…`, patched MD5 `18512…`) and report N3 `0900`/29024 cold starts. | ✅ host artifact + external hardware | [N3 loader edge](root-and-security/n3-root-and-persistence.md#3-vendor-so-dt_needed-carrier-survey-2026-12-08) |
| **N3 `/dev/mem` System-RAM reads return `EPERM`; `/dev/fmem` is the read-only physical-memory path.** A 29,839,360-byte production kernel dump (fw `0900` build `29024`, `5.4.123-rt59-g9f5c230d0af7-ab29024`) was read via `/dev/fmem`; the earlier `/dev/mem` md5 was toybox `dd`'s error string. | ✅ live N3 `0900`/29024 | [Mask ROM and readable memory](sdr/sparrow2-maskrom-and-bootrom.md#what-is-readable) |
| **N3 media/DVR storage paths mapped:** stock `media_storage_conf.json` makes logical `INTERNAL` the microSD master (`/mnt/media_rw/sdcard0`); `NormalRecord` generates `/mnt/media_rw/sdcard0/DCIM/###MEDIA/DJI_*.MP4` and fails rather than falling back to eMMC when the card is absent. In contrast, `BackgroundRecord` selects the EMMC-typed entry and `LastDurRemux` hardcodes `/mnt/media_rw/emulated`, so stock background clips always write the 140 MiB eMMC media partition even with a card inserted. The second-sight SD layout maps both paths onto an SD exFAT `G3VIDEO` partition via `/dev/block/by-name/media`, `sdcard0` → `emulated`, and the patched storage config. Other writers and remaining pre-kexec eMMC writes are catalogued; live DVR/card tests remain. | ⚠️ static/decomp + existing live-read | [N3 media and DVR storage](firmware/n3-dvr-media-storage.md) |
| **N3 early init hook and pre-free `.init` capture live-verified:** stock `/vendor/default.prop` loaded before `LoadBootScripts()` can set `ro.boot.init_rc=/vendor/<hook>.rc`; the hook rc imports the exact stock parse list (`/init.rc`, `/init.devtmpfs.rc`, `/system/etc/init`) and starts a `dji_services_exec` carrier with a flat `/vendor` `LD_PRELOAD` constructor on `early-init`. On N3 fw `0900`/29024 the service started at `0.637 s`; the constructor read 589,824 B from `/dev/fmem` physical `0xEB0000..0xF3FFFF` in 4.3 ms and finished at `0.752 s`, ~1.09 s before `free_initmem()` (`1.843 s`), with zero eMMC writes and no G3 hardlink pad. Capture SHA-256 `53cebd08…`; `init_text_sha256` `6ac4b348…`; `start_kernel+0x34` and `optee_driver_init+0x374` witnesses match. Stock `default.prop`/flat files were restored, `/vendor` remounted `ro`, reboot returned stock (no ADB, 8-interface `2ca3:0020`, stock UI), and stock DUML `19/31` re-entry brought root ADB back in ~5 s. | ✅ live (N3 `0900`/29024) | [N3 early boot hook](firmware/n3-early-boot-hook.md) |
| **N3 SD-card OS (`second-sight`) port assessment:** `/dev/fmem` warm-kernel dump and FDT checks are compatible; pre-free `.init` capture and an early `ro.boot.init_rc` hook are live-verified (see [N3 early boot hook](firmware/n3-early-boot-hook.md)). Recommended N3 layout is `N3BOOT`/`N3ROOT`/`N3VIDEO`/`N3VENDOR`; boot flow A (early hook + `kexec -c` from `dji_services` Enforcing) minimizes writes but is boot-critical, flow B (14-byte GPS carrier + flat helper) is the lower-risk fallback, and flow C (`upgrade_test`) is bring-up only. `CONFIG_KEXEC_FILE` is off, the crash slot is loaded while the normal slot is free, and load window `0x5000000..0x1dffffff` fits the N3 payload; stock first-stage eMMC mounts at 0.437–0.513 s remain before any hook. N3 kernel patcher offsets, G3-specific initramfs/modules, `/dev/mem` hardware-quiesce checks and `/vendor` auto-boot layout still need N3 porting; `kexec` is not yet live-tested. | ⚠️ Live + static + external | [N3 SD-card OS](firmware/n3-sd-card-os.md) |
| A modified N3 receiver reported four active lanes. Per-field delivery remains unverified locally. | ⚠️ External N3 test | [Receiver comparison](sdr/third-party-sdr.md#four-chain-reception-and-field-timing) |
| The G3 TX buffer trial improved throughput while the FM stream still skipped samples. | ⚠️ External G3 test | [Transport](sdr/usbdev-bulk-pool.md#external-g3-throughput-measurements) |
| Two N3 boot reports limit the December 8 survey's negative conclusion. | ⚠️ External reports, build 29024 | [Evidence review](root-and-security/n3-root-and-persistence.md#3-vendor-so-dt_needed-carrier-survey-2026-12-08) |
| The daemon can report 42 °C without a sensor reading. | ⚠️ Source review | [Telemetry](sdr/radio-control-and-telemetry.md#temperature-and-battery-provenance) |

## 2026-12-16

| Finding | Status | Source |
|---|---|---|
| The N3 0900 image and G3 1600 share vector stubs. The G2 X164 spot check also supports CEVA-X. Custom DSP demodulation remains unverified. | ⚠️ Archived image and offline comparisons | [DSP verification](dsp/n3-live-verification.md) |
| A continuous NTSC fixture produced 59 publications. Declaring unknown DMA gaps on identical bytes reduced this to 56. No duplicated field IDs in 18 emulated ARM runs. | ⚠️ Offline | [N3-01F/G](sdr/n3-bench.md) |
| The earlier N3 RAM replay averaged 59.943 fields/s but missed 212 of 1,799 deadlines. Four simultaneous analog inputs remain unconfirmed. | ⚠️ Device replay and stored windows | [Cadence](sdr/n3-analog-cadence.md), [antenna evidence](sdr/antenna-paths-and-combos.md) |
| The G3 scheduling experiment improved several counters without a visible picture gain. | ⚠️ External G3 test | [Receive cycle](sdr/analog-receive-cycle.md) |

## Earlier observations

- [12–15 December 2026](log/2026-12-12-to-15.md)
- [8–11 December 2026](log/2026-12-08-to-11.md)
- [1–7 December and earlier observations 2026](log/2026-12-01-to-07.md)
