# Goggles N3 (`ZV300`) Coverage Roadmap

**Date:** 2026-12-21 · **Target:** DJI Goggles N3 (`e3t_zv300`, primary root target fw `01.00.0900` / build `29024`) · **Method:** consolidated audit of repository findings, host unit tests, and source code (no live USB/device writes performed in this pass).

Evidence labels follow [`../README.md#reading-the-evidence`](../README.md#reading-the-evidence): **LIVE** (physical measurement), **REPLAY** (recorded or synthetic input), **STATIC** (code/binary analysis), **EXTERNAL** (third-party reports), and **HYPOTHESIS** (untested proposal).

---

## 1. Subsystem Coverage Matrix

| Subsystem | Current evidence | Verified baseline | Remaining gaps for 100% N3 coverage |
|---|---|---|---|
| **Firmware releases (`0112`–`1300`) & OTA parity** | **STATIC** / **LIVE** (`0900`) | Plaintext archive diffed through `1000`, `antirollback=0`, `sys_perf` survival analysis ([`zv300-firmware-matrix.md`](zv300-firmware-matrix.md), [`decompilation-map.md`](decompilation-map.md), [`../root-and-security/n3-next-rw-goals.md`](../root-and-security/n3-next-rw-goals.md)). | Live `slot_1` (`01.00.1000` / build `32056`) rehearsal remains unexecuted. `1100` and `1300` remain encrypted `UFIE` containers (offline diff unavailable; see [`../root-and-security/crypto-and-containers.md`](../root-and-security/crypto-and-containers.md)). |
| **Early boot hook & SD-card OS (`second-sight` / `kexec`)** | **LIVE** (early hook) / **STATIC** (`kexec`) | `/dev/fmem` kernel dump, `ro.boot.init_rc` hook, and pre-free `.init` capture (~1.09 s before `free_initmem()`, zero eMMC writes) verified on `0900`/`29024` ([`n3-early-boot-hook.md`](n3-early-boot-hook.md), [`n3-sd-card-os.md`](n3-sd-card-os.md)). | Live N3 `kexec` handoff, N3 kernel-patcher offsets, N3-specific initramfs/modules, `/dev/mem` hardware-quiesce checks, and `/vendor` auto-boot layout (`N3BOOT`/`N3ROOT`/`N3VIDEO`/`N3VENDOR`). |
| **Sparrow2 SDR, cadence, diversity & telemetry** | **LIVE** (bringup/IQ) / **REPLAY** (cadence) / **EXTERNAL** (4-lane) / **HOST** (temp fix) | Volatile LK bringup, 27.37 MB/s `usb0bulk10`, 5470.5–5969.5 MHz scan, Raceband lock ([`../sdr/sparrow2-architecture.md`](../sdr/sparrow2-architecture.md), [`../sdr/n3-bench.md`](../sdr/n3-bench.md)). Temperature provenance fixed on host: [`sdr/soc_temp.h`](../../sdr/soc_temp.h), `s2_sdr_daemon.c` emits `temp_valid=0`/`temp_c=unknown` instead of `42`, `analog_menu.c` renders `--` ([`../sdr/radio-control-and-telemetry.md`](../sdr/radio-control-and-telemetry.md#temperature-and-battery-provenance)). | Earlier RAM replay missed 212/1,799 deadlines ([`../sdr/n3-analog-cadence.md`](../sdr/n3-analog-cadence.md)); 4 simultaneous analog chains per-field delivery unconfirmed locally ([`../sdr/antenna-paths-and-combos.md`](../sdr/antenna-paths-and-combos.md)); `1403` GFSK sleep correlation unverified; on-device thermal/battery channel qualification per build remains open. |
| **CEVA-X DSP (`dsp.img`)** | **LIVE** (image hash/disasm) / **STATIC** (addr fix) | Pulled `dsp.img` matches archive (`plain_cksum 0xeb6d6606`), 18 decoded instructions re-encode cleanly ([`../dsp/n3-live-verification.md`](../dsp/n3-live-verification.md)). Container address discrepancy reconciled statically to `0x73200000` (earlier `0x20730000` matches big-endian `entry[2:6]`). | ~64,090 `.cells` entries remain unclassified (code vs. data/constants); DSP-side bus-alias remapping unverified without live DSP execution; custom DSP demodulation remains unverified. |
| **DVR & media storage** | **LIVE** (`NormalRecord`) / **STATIC** (`BackgroundRecord`) | `NormalRecord` verified live writing H.264 `.MOV` to microSD `/mnt/media_rw/sdcard0/DCIM/100MEDIA/DJI_0001.MOV` ([`n3-dvr-media-storage.md`](n3-dvr-media-storage.md)). | Live verification of `BackgroundRecord` (hardcoded to eMMC `emulated` partition), `RecordStreamSink` side effects, and integrated analog DVR recording directly from `sdr-view` to microSD. |
| **On-device mod framework (`mods/`)** | **HOST** (all 26 documented; 17/17 `test_host.sh` pass) | Complete 26-mod directory catalog: 17 existing guides + 9 newly documented diagnostic/probe mods ([`../../mods/README.md`](../../mods/README.md)). All 17 standalone `mods/mods/*/test_host.sh` scripts pass on host (plus `g2-video0` via `make test-g2-video0`). | Live RW `/vendor` verification on N3 for marker-gated `mod_sounds.so`, `menu-inject` (`0900` vtable/GOT), `display-hook`/`sdr-view` (without tripping `DISABLED` crash guard), `pc-display`, `capture`, and `overlay-panel`. |
| **O3/O4 link, LCD pipeline & field tools** | **STATIC** / **LIVE** (partial) | Official vs. firmware O3/O4 compatibility mapped ([`o3-compat-on-goggles.md`](o3-compat-on-goggles.md)); gyro telemetry and link PHY documented ([`../o4/README.md`](../o4/README.md)); host control plane and Termux field notes exist ([`../../mods/host/README-manager.md`](../../mods/host/README-manager.md), [`../../mods/host/termux-field.md`](../../mods/host/termux-field.md)). | Live end-to-end 60 Hz LCD latency measurement (stock vs. `pc-display` OMX tunnel vs. `sdr-view`), backlight/power/fan profiling, and live O4/MSP-OSD bridge in analog mode. |

---

## 2. Prioritized Execution Workplan

### Track A — Completed & Host-Verified (2026-12-21)

- **Temperature telemetry provenance fix (`STATIC` / `HOST`):** added freestanding [`sdr/soc_temp.h`](../../sdr/soc_temp.h) and [`sdr/test_soc_temp.c`](../../sdr/test_soc_temp.c); updated `sdr/s2_sdr_daemon.c` to emit `temp_valid=0` / `temp_c=unknown` instead of hardcoded `42`; updated `mods/mods/analog-menu/analog_menu.c` and `test_analog_menu.c` to parse `temp_c` strictly, preserve legacy numeric compatibility, and display `--` when invalid; updated [`../sdr/radio-control-and-telemetry.md`](../sdr/radio-control-and-telemetry.md#temperature-and-battery-provenance).
- **Mod documentation & host-test audit (`HOST`):** added `README.md` guides for all 9 previously undocumented modules (`duml-probe`, `duss-probe`, `ftp-creds-watch`, `memfd-probe`, `mount-test`, `resource-redirect`, `sdr-status`, `usb-adb-toggle`, `vendor-test`), updated [`../../mods/README.md`](../../mods/README.md), and confirmed all 17 standalone `mods/mods/*/test_host.sh` suites pass.
- **DSP container address reconciliation (`STATIC`):** reconciled `0x73200000` vs. `0x20730000` across [`../dsp/n3-live-verification.md`](../dsp/n3-live-verification.md), [`../sdr/sparrow2-firmware-map.md`](../sdr/sparrow2-firmware-map.md), and [`../sdr/sparrow2-maskrom-and-bootrom.md`](../sdr/sparrow2-maskrom-and-bootrom.md) using `tools/pigeon/pigeon_unpack.py` field parsing.
- **Consolidated N3 roadmap (`STATIC`):** recorded this matrix and bench sequence.

### Track B — Next Bench Milestones (Read-Only / Volatile N3 Hardware)

1. **Step 0 — Mute beeps before interactive work (mandatory bench prerequisite):**
   Silence UI and PWM button beeps at session start using one of the existing mute paths (no `/system` writes):
   - Minimal visible-UI PWM mute launcher: [`mods/host/start_mute_visible.sh`](../../mods/host/start_mute_visible.sh) (loads `buzzer_mute.so` with `ODJI_BUZZER_AUTOSTART=1 ODJI_BUZZER_HOOKS=gs` alongside `display_hook`, `input_guard`, and `overlay_panel`).
   - Buzzer policy mod: [`mods/mods/sounds/README.md`](../../mods/mods/sounds/README.md) (`sounds.mode=ui` or `off`).
   - Asset redirect mute: [`mods/host/silence_audio.py`](../../mods/host/silence_audio.py) paired with [`mods/mods/resource-redirect/README.md`](../../mods/mods/resource-redirect/README.md).
2. **Thermal & battery channel qualification:** enumerate `/sys/class/thermal/thermal_zone*` and battery sysfs nodes read-only across `0900` idle/analog/digital states; record raw units, sample age, and missing-data behavior before adding pack/SoC separation to `s2_sdr_daemon.c`.
3. **Media & DVR verification:** run a live `BackgroundRecord` capture (verifying eMMC `emulated` writes vs. microSD), inspect `RecordStreamSink` behavior, and benchmark analog DVR output from `sdr-view` to microSD.
4. **Analog cadence, diversity & `1403` correlation:** measure live `/proc/<pid>/stat` CPU% and field-deadline drops with a real analog VTX; verify per-field delivery across active antenna chains; test correlating `1403` GFSK SPI activity with the 507 ms L1C2 cycle (receive-only).
5. **Display & link latency:** measure N3 60 Hz LCD end-to-end latency (`sdr-view` vs. `pc-display` OMX tunnel), backlight PWM range, and live O4 telemetry/OSD integration.

### Track C — Guarded Persistence & OS Milestones (Requires Verified Backup Kit)

Precondition: `n3_rescue.py detect` → `HEALTHY-ROOT` and double-verified SHA-256 backup via [`tools/safe-restore/README.md`](../../tools/safe-restore/README.md) (`safe_restore.py verify --complete --live`).

1. **Marker-gated `/vendor` mod bringup:** follow [`../root-and-security/n3-next-rw-goals.md`](../root-and-security/n3-next-rw-goals.md) — validate `mod_sounds.so` first (lowest risk, `health=0`), then `menu-inject`, then `display-hook`/`sdr-view` with crash-guard recovery verified.
2. **Live `slot_1` (`01.00.1000`) rehearsal:** verify `sys_perf` persistence, `19/31` behavior (`e8`), and clean rollback to `slot_0` (`0900`).
3. **Live N3 `kexec` / `second-sight` SD-card OS boot:** complete N3 kernel-patcher offsets, N3 initramfs/modules, hardware-quiesce checks, and boot-flow testing per [`n3-sd-card-os.md`](n3-sd-card-os.md).
