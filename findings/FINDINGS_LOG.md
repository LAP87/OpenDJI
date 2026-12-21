# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-21

| Finding | Status | Source |
|---|---|---|
| **Temperature telemetry provenance fixed (host-only):** added freestanding `sdr/soc_temp.h` (`sdr/test_soc_temp.c`), changed `s2_sdr_daemon.c` to emit `temp_valid=0`/`temp_c=unknown` instead of hardcoded `42`, and updated `analog_menu.c` to parse `temp_c` strictly, preserve legacy numeric status compatibility, and render `--` when invalid. On-device thermal/battery channel qualification per build remains open. | ⚠️ static / host-verified | [Temperature provenance](sdr/radio-control-and-telemetry.md#temperature-and-battery-provenance) |
| **All 26 `mods/mods/` directories documented; 17/17 standalone host tests pass:** added `README.md` guides for the 9 previously undocumented diagnostic/probe/marker mods (`duml-probe`, `duss-probe`, `ftp-creds-watch`, `memfd-probe`, `mount-test`, `resource-redirect`, `sdr-status`, `usb-adb-toggle`, `vendor-test`) and ran every `mods/mods/*/test_host.sh` (all exit `0`). | ⚠️ static / host-verified | [Mod catalog](../mods/README.md) |
| **Sparrow2 DSP container address discrepancy reconciled statically:** `tools/pigeon/pigeon_unpack.py` parses `entry` as raw 8 bytes and `BLLK` chunk addresses as `<Q`. Live N3 `0900` `dsp.img` uses `0x73200000` (LE bytes `00 00 20 73 00 00 00 00`), matching `HARQRAM0` staging and startup refs (`0x733F4800`, `0x733403E2`); earlier `0x20730000` corresponds to reading `entry[2:6]` as big-endian. Any DSP-side hardware bus-alias remapping remains unverified. | ⚠️ static | [N3 DSP verification](dsp/n3-live-verification.md#2-live-dspimg-integrity) |
| **Freestanding analog DVR helpers added (`HOST`):** implemented `sdr/dvr_ring.h`, `sdr/dvr_au.h`, `sdr/dvr_mux.h`, and `sdr/test_dvr_helpers.c` per `analog-dvr-design.md` §6; host `gcc -std=c11 -pedantic` tests pass and AArch64 freestanding `clang` syntax-checks cleanly. | ⚠️ host-verified | [Analog DVR design](sdr/analog-dvr-design.md#6-test-plan--host-testable-first) |
| **Live read-only N3 SD-OS check (`0900`/`29024`, zero writes/beeps):** observed N3 booted on SD-card OS (`Permissive`, `androidboot.init_rc=/sdsvc.x`) with only `mmcblk0` (`f9304000.dwsd0`, eMMC `dwmmc0` absent) in `/sys/block/`; `/sys/class/{thermal,power_supply,hwmon}` are empty (confirming why legacy `thermal_zone0/temp` always fell back to `42 °C`), while `/sys/kernel/debug/ddr_temp_monitor/` reports LPDDR MR4 `40`; `aw99703-bl` reads `1453/2047`, CPUfreq range is `200..1200 MHz`, and `/dev/codec-h264e` (`codec_h264e_e3t` loaded) + `e3t_h264_testenc` are present. | ✅ live read-only (N3 `0900`/29024) | [N3 SD-card OS](firmware/n3-sd-card-os.md), [Telemetry](sdr/radio-control-and-telemetry.md#temperature-and-battery-provenance) |
| **Consolidated N3 (`ZV300`) coverage roadmap added:** unifies subsystem coverage across firmware, early boot/`kexec`, Sparrow2 SDR/telemetry, DSP, DVR, all 26 mods, and display/O4, with beep-muting recorded as Step 0 before interactive bench sessions. No device writes were executed in this pass. | ⚠️ static / roadmap | [N3 coverage roadmap](firmware/n3-coverage-roadmap.md) |

---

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
