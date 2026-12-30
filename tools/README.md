# tools/ — Root, DUML & Safe Recovery Toolbox

Lean host-side utilities required for **ADB root**, **read-only status/recon**, **two-domain `/vendor` mod deployment**, and **multi-gated partition backup/recovery**.

For DJI Goggles 2 (G2, `ZV900`), see the [Pigeon tools](pigeon/README.md) and [G2 analog guide](../docs/guides/g2-analog.md).

---

## Layout

### `tools/duml/` — DUML v1 Client & N3 `fw 0900` Root Entry
- [`tools/duml/README.md`](duml/README.md) — package docs, frame layout, and read-only CLI (`identify`, `version`, `heartbeat`, `listen`, `selftest`).
- `tools/duml/duml/` — pure-stdlib DUML v1 codec (`frame.py`, `payload.py`) + PyUSB MI4 transport (`transport.py`, `client.py`).
- `tools/duml/tests/` — offline `unittest` suite (`python3 -m unittest discover -s tools/duml/tests -v`).
- `tools/duml/exp_blackbox_rce.py` — guarded N3 `fw 0900` `dji_blackbox` (`19/31`) root RCE client (`--probe` / `--marker` / `--cmd` / `--shell`, requires `--send --yes`).
- `tools/duml/perma_root_fast.py` — arms the 4-directory `sys_perf` hook chain for session/restart root retention on N3 `fw 0900` (requires `--yes`).

### `tools/o4/` — O4 Air Unit / O4 Air Unit Pro Bench Helpers
- [`tools/o4/README.md`](o4/README.md) — read-only identification, guarded session root/ADB activation and recon capture for the air side; offline tests in `tools/o4/test_o4_tools.py`; plan in [O4 drill-down and drone test plan](../findings/o4/o4-drone-test-plan.md).
- `tools/o4/o4_identify.py` — read-only USB enumeration + `00/01` host sweep + optional `00/4F` identity XML and beacon listen; selects by `iProduct` prefix `O4`.
- `tools/o4/o4_adb_enable.py` — dry-run by default; guarded `19/31` root probe + session `/data/dji/boot-adb.sh` + ADB composition switch (`--send --yes`).
- `tools/o4/o4_recon.py` — read-only root-ADB capture of props, partitions, SELinux, modem hashes and small config files.
- `tools/o4/o4_safe_restore.py` — O4-profile verified backup/verify/gated-restore/rehearse with the 23 GPT partition table + boot0/boot1, G1–G11 gates, and air-side `19/31` RCE fallback (`--auto`, dst `0x1D`); `selftest` works offline and is covered by `tools/o4/test_o4_tools.py`.

### `tools/root/` — ADB Enable, Auto-Root, Recon & `/vendor` Push
- `tools/root/adb_enable.py` — guarded DUML `0x1b` (`07/60..6f`) session ADB root enabler (verified on Goggles 3 `fw 1400`).
- `tools/root/n3_auto_root.sh` — Linux host loop watching USB `2ca3:0020` for unrooted N3 (`fw 0900`) and triggering `exp_blackbox_rce.py` + `/data/dji/boot-adb.sh`.
- `tools/root/n3_root_probe.sh` — read-only on-device surface capture over root ADB (`--list` to print commands).
- `tools/root/die_status.py` — read-only Sparrow2 die (`0x0e`) status reader (`00/01`, `09/45`, `09/a4`, `09/55 0002`, `09/2c`; `--selftest` works offline).
- `tools/root/vendor_push.py` — two-domain (`su` remount + `dji_services` write + MD5 check + `ro` remount) installer for flat `/vendor/*.so` mods.
- `tools/root/odji_patch_bl.c` — freestanding aarch64 helper (no libc) that patches the `duss_event_send` call in `libduml_frwk.so`'s `msg_send` path to `duss_event_send_self` inside a running `dji_sys`, and restores it. Build: `clang --target=aarch64-linux-gnu -O2 -static -nostdlib -fno-stack-protector -fno-builtin -Wl,-e,_start -o odji_patch_bl odji_patch_bl.c`; run as `dji_services` via the `19/31` RCE (`check`/`patch`/`restore`). The only path found for the self-host `0x54/0x30` event; not live-tested.
- `tools/root/patch_dji_json.py` — adds the four sections `duss_shell` needs on N3 (`mb_channel`, `host_id_maptable`, `usbaoa_devs_array`, `process.duss_shell.self_lib`) to a pulled `/system/etc/dji.json`; use with `tools/controllers/flock_redirect.c` for local `duss_shell` debugging.
- `tools/root/n3_selinux.py` — runtime SELinux permissive/enforcing switch (`status|enable|disable|restore`) with `--target` profiles for N3 `0900`/`1000`/`1100`/`1300` and live G3 `1400`/`1600`; `enable` asks once (`--yes` skips), needs root ADB + USB network, own hardware only. N3 `0900` uses the live-validated `19/31` RCE transport; N3 `1000` and `1300` and G3 `1400`/`1600` use the stock `sys_perf_monitor` hook transport (`tools/root/sys_perf_transport.py`) because `19/31` is closed; N3 `1100` is prepared and pending live validation. Target profiles live in `tools/root/target_profiles.py`; build helpers: `tools/root/n3_selinux_build.sh` (`--target`, `--stock-ko`, `--vermagic`, `--modules-only`), `tools/root/n3_selinux_dmslice.c`, `tools/root/n3_selinux_dmslice_lib.h`, `tools/root/n3_selinux_mod.c`; offline tests: `tools/root/tests/test_n3_selinux*.py` (host tool, transport, profiles, dmslice C helpers, module build/ELF/behavior). `n3_selinux.py` verifies both module vermagics against the profile before loading; `restore` validates/zeroes its slice while dmslice is absent by temporarily installing the host-built helper from `--build` and removing it again. Phase 2.2 live-validated the full hardened flow on stock N3 `0900` Enforcing; the full `status`/`enable`/`disable`/`restore` flow was then live-validated on stock N3 `1000` (`32056`, Enforcing) through the `sys_perf` transport on 2026-12-23, on stock N3 `1300` (`38448`, Enforcing; `ab38448` modules) on 2026-12-24, and on stock G3 `1600` (`38460`, Enforcing) and G3 `1400` (`32055`, slot-2 boot, Enforcing) on 2026-12-24, including the Enforcing vs Permissive LSM-wall comparison. Target identity uses immutable `ro.product.device` + `ro.build.version.incremental`; runtime `dji.prop.external_version` can be stale (N3 `1000` reported `01.00.09.00`) or absent (G3 `1400`/`1600`) and only warns on mismatch. A G3 `1600` SD-OS (Permissive) read-only audit and harmless `su`→`sys_perf` pivot, plus a stock G3 `1600` **Enforcing** carrier audit (access matrix, two-domain `/vendor` write, inactive-vendor-slice `dmslice` map and G3-built GPL v2 probe module load/unload, zram) were live-validated 2026-12-23; the G3 `1400` live audit, runtime toggle/LSM comparison, slot-2 backup/switch/return and cleanup were validated 2026-12-24. G3 `1500` has no public artifact/profile (only the `ODJI-sd-builder` metadata profile, no firmware included). The `sys_perf`/`services_shell_run` protocol uses a `__ODJI_DONE__` marker instead of a client half-close (busybox `nc` can drop the reply) and timeout cleanup attempts to stop a listener. See [Runtime permissive via a labelled module](../findings/root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module), [hardening/live validation](../findings/root-and-security/n3-selinux-hardening.md) and [Phase 6 offline targets](../findings/root-and-security/phase6-offline-targets.md).
- `tools/root/n3_selinux_policy.py` + `n3_selinux_policy.c` — runtime SELinux permissive switch (`status|enable|disable`) for N3 `0900` through an init policy load; no kernel module, partition write or TCP listener. Needs root ADB and libsepol on the host (see [runtime permissive via init](../findings/root-and-security/selinux-and-injection.md#6-runtime-permissive-via-an-init-policy-load)).
- `tools/root/n3_dump.sh` — read-only chunked dump of N3 eMMC partitions (`--list`, `--name`, `--out`; dry-run by default, `--yes` required; PR #93). The listing and `partition_index.txt` name the active A/B slot, read from the `/vendor` mount. Requires root ADB; raw block reads need SELinux Permissive (see [SELinux runtime permissive](../findings/root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module)) or a `dji_services` transport.
### `tools/integra-walk/` — Integra (ZV901) upgrade-walk driver

- [`tools/integra-walk/README.md`](integra-walk/README.md) — unauthenticated FileTrans push + upgrade-service walk (enter/negotiate/finish) driving the stock update ceremony over raw DUML on USB interface 4 (pyusb/libusb0); live-verified on Integra fw 01.11. See [Integra upgrade-walk finding](../findings/protocol/zv901-integra-upgrade-walk.md).

### `tools/controllers/motion3_link/` — Motion 3 (RC221) offline link validator
- [`tools/controllers/motion3_link/README.md`](controllers/motion3_link/README.md) — read-only log/frame validator + explicit state machine for the documented Motion 3 ↔ N3/G3 GFSK link (WL `0x69` / RM `0x96` / v1 `0x55`, `0x01/0x02`, `0x06/0x05`), with observed/inferred/unknown field labels, valid/invalid/truncated/out-of-order verdicts, synthetic fixtures and 40 host tests. See [Motion 3 link FSM finding](../findings/protocol/motion3-link-fsm.md).

### `tools/controllers/` — Controller offline validators
- `tools/controllers/bumblebee_hid.py` + `tests/test_bumblebee_hid.py` — evdev `getevent` parser and canonical Bumblebee RC state mapper (CH1–8, SB/SF, buttons/dials; 10 host tests; offline/REPLAY).
- `tools/controllers/hid_descriptor.py` — HID report descriptor parser/decoder, Bumblebee profile check and evdev stream validator (synthetic/REPLAY; no device access). See [Neo 2 / Bumblebee HID validation](../findings/protocol/neo2-bumblebee-hid-host-validation.md).
- `tools/controllers/rcn3_usb_validate.py` — RC-N3/RC151 USB-DUML raw and LogicLink-wrapper offline validator; fixtures in `tools/controllers/tests/fixtures/rcn3_usb/`. See [RC-N3 USB evidence matrix](../findings/controllers/rcn3-usb-evidence-matrix.md).
- `tools/controllers/tests/test_rc_usb_probe.py` — host tests for the controller USB probe, including refusal of forbidden `00/0B` reboot probe.

### `tools/ghidra/` — Offline Ghidra helper scripts
- [`tools/ghidra/README.md`](ghidra/README.md) — `ExportSummary.java` plus raw Cortex-M vector/seed/xref helpers used for offline firmware RE (e.g. N3 `1403`); no device access.

### `tools/rc-gfsk-fpv3-sim/` — nRF52840 FPV3 GFSK RC Simulator
- [`tools/rc-gfsk-fpv3-sim/README.md`](rc-gfsk-fpv3-sim/README.md) — bare-metal Seeed XIAO nRF52840 RC-side simulator for the FPV3 2.4 GHz GFSK link (S13 stick/button block, O3 16-channel SBUS map, 0x0605 calibration stream, CRSF failsafe, USB CDC console); protocol notes in [FPV3 GFSK RC link](../findings/rc-gfsk-fpv3-sim.md).
- [`tools/rc-gfsk-fpv3-sim/CHANNEL-MAP.md`](rc-gfsk-fpv3-sim/CHANNEL-MAP.md) — CRSF input → S13 → O3 SBUS channel map, mode-3 fields, bench probes and serial test commands.
- [`tools/rc-gfsk-fpv3-sim/enclosure/README.md`](rc-gfsk-fpv3-sim/enclosure/README.md) — `nano-sim.3mf` printable enclosure, preview images, print profile and checksums.
- `tools/rc-gfsk-fpv3-sim/build_zig.py` — portable `zig cc` build (or `make ZIG=1`); `build_xiao.py` targets the XIAO UF2 layout.

### `tools/kernel/` — Offline Kernel ABI & Artifact Checks
- [`tools/kernel/README.md`](kernel/README.md) — offline-only ARM64 kernel image/`kheaders.ko` utilities; no ADB, USB or device access.
- `tools/kernel/kernel_exports.py` — parses `__ksymtab`/`__ksymtab_gpl` (abs64 and PREL32), extracts `kheaders.ko` vermagic/config, writes/comparisons normalized export matrices; tests in `test_kernel_exports.py`; see [kernel export matrix](../findings/root-and-security/kernel-export-matrix.md).
- `tools/kernel/build_kernel_module.py` + `minimal_module.c` — real-header build chain from `kheaders.ko` via `clang --target=aarch64-linux-gnu` + `ld.lld`, verifying `struct module`, arm64 placeholder sections and vermagic; tests in `test_build_kernel_module.py`; see [kernel module build chain](../findings/root-and-security/kernel-module-build-chain.md).
- `tools/kernel/dji_config_matrix.py` — config matrix and kallsyms/export presence for DJI kernel options; tests in `test_dji_config_matrix.py`; see [DJI kernel subsystems](../findings/root-and-security/dji-kernel-subsystems.md).
- `tools/kernel/g3_storage_check.py` — read-only ext4 geometry/bitmap and 124 MiB slice inspector; tests in `test_g3_storage_check.py`; see [G3 storage/init offline](../findings/firmware/g3-storage-init-offline.md).
- `tools/kernel/n3_probe_baseline.py` + `n3_probe_baseline.h`/`n3_probe_symvers.txt`, `n3_ro_probe.c` — N3 `0900` read-only SD-OS diagnostic module baseline/build and source/ELF policy tests; see [N3 SD-OS probe](../findings/firmware/n3-sdos-probe.md).
- `tools/kernel/n3_blk_trace.c` + `n3_blk_trace_symvers.txt` — passive `blk_mq_start_request` kprobe ring/proc for `mmcblk0` PID/LBA write attribution; tests in `test_n3_blk_trace.py`; see [N3 SD-OS probe](../findings/firmware/n3-sdos-probe.md).
- `tools/kernel/n3_vsync_probe.c` + `n3_vsync_probe_symvers.txt` — passive VOP VSync/TE-in/config IRQ cadence kprobe ring/proc; tests in `test_n3_vsync_probe.py`; see [N3 display/VSync/input/DVR](../findings/mods-and-ui/n3-display-vsync-input-dvr.md).
- `tools/kernel/n3_input_probe.c` + `n3_input_probe_symvers.txt` — passive `input_handler` observer for `gpio_keys`/`omc_keys` EV_KEY events (no grab/filter/inject); tests in `test_n3_input_probe.py`; see [N3 display/VSync/input/DVR](../findings/mods-and-ui/n3-display-vsync-input-dvr.md).
- `tools/kernel/n3_usb_spi_trace.c` + `n3_usb_spi_trace_symvers.txt` — passive GPL v2 kprobe observer for N3 internal radio URBs (`2ca3:1020`), SPI-slave callbacks, GPIO 0/96/99 setter calls and `dji_display_wait_vsync`; `/proc/n3_usb_spi_trace` read-only; tests in `test_n3_usb_spi_trace.py`; see [N3 SDR baseline](../findings/sdr/n3-sdr-baseline.md).
- `tools/kernel/n3_sdos_preflight.py` — read-only backup/payload/card/live stock preflight gates before controlled SD-OS `kexec`; tests in `test_n3_sdos_preflight.py`; see [N3 SD-OS bring-up gates](../docs/guides/n3-sdos-bringup-gates.md).

### `tools/safe-restore/` — Partition Backup & BootROM Die Rescue
- [`tools/safe-restore/README.md`](safe-restore/README.md) — 9 safety gates and brick recovery matrix.
- `tools/safe-restore/safe_restore.py` — double-verified SHA-256 partition `backup` (`--all` = 24 GPT partitions + boot0/boot1), `verify --complete`, multi-gated `restore`, live `rehearse` (write-path proof on `panic`), and offline `selftest`. Live-verified on N3 `fw 0900` 2026-12-12 (toybox `dd` needs numeric `bs`, no `conv=`; `su:s0` cannot open block devices under enforcing SELinux, so `restore --auto` uses the `dji_services` `19/31` RCE with chunked staging).
- `tools/safe-restore/rescue_die.py` — automated BootROM (`gpio0` → `2ca3:0040`) → `brload` → LK (`18d1:d00d`) rescue confirmation for Sparrow2.

### `tools/rescue/` — Triage & Recovery for Bricked Units
- [`tools/rescue/README.md`](rescue/README.md) — usage, safety gates, asset provenance.
- `tools/rescue/n3_rescue.py` — state classification (`detect`), pre-flight `backup` (wraps `safe_restore`), `rearm` (boot-hook re-arming from root adb), `verify`, `slot show|switch` (writes via `dji_services` RCE or `sys_perf` shell with readback), `recovery`, `lk-logs`, `matrix` — companion to `findings/root-and-security/rescue-matrix.md`; offline host tests in `tools/rescue/test_n3_rescue.py`.
- `tools/rescue/assets/boot-adb.sh`, `assets/usb_adb.sh` — v2 persistence scripts (restored from the archived `artifacts/permaroot/` after the repo cleanup).

### `tools/controllers/` — RC-N3 / RC3 offline controller tracks
- [`tools/controllers/rcn3_host/README.md`](controllers/rcn3_host/README.md) — RC-N3 DUML stream decoder/resync, read-only poll frames, virtual joystick model with neutral-on-timeout watchdog, dry-run Linux uinput backend; owner-gated `06/24 01/00`; offline tests.
- [`tools/controllers/rcn3_mobile/README.md`](controllers/rcn3_mobile/README.md) — Android USB-OTG + BLE-HID/ESP32 bridge prototype: receive-only DUML parser, 17-byte HID report/C header, watchdog, fail-safe PUBLIC_CLAIM handling and risk report; offline tests.
- [`tools/controllers/rc3_bridge/README.md`](controllers/rc3_bridge/README.md) — FPV RC3 13-byte stick payload / 20-byte RM `0x96` / 25-byte DUSS decoder, RC3 HID mapper/simulator, compatibility matrix and FunctionFS/LD_PRELOAD design; offline tests.
- [`tools/controllers/rc_spoof_offline/README.md`](controllers/rc_spoof_offline/README.md) — Goggles UI/state spoof offline simulator and host tests; pairs with `mods/mods/neo2-rc-spoof/` and [UI spoof assessment](../findings/controllers/goggles-ui-spoof-assessment.md).
- [`tools/controllers/rcn3_radio_model/`](controllers/rcn3_radio_model/model.py) — Offline RC-N3-as-radio gap model; see [radio-spoof feasibility](../findings/protocol/rcn3-radio-spoof-feasibility.md) (no radio claim).
- [`tools/controllers/rcn3_idle/README.md`](controllers/rcn3_idle/README.md) — Offline idle-beep/`06/1e` interval meter, Tier A allowlist/forbidden-write audit, regular-file guard and guarded passive read-only logger; see [idle-beep report](../findings/protocol/rcn3-idle-beep.md).
- [`tools/controllers/cross_tests/README.md`](controllers/cross_tests/README.md) — Cross-track offline parity/safety-gate/watchdog tests across all six tracks.

### `tools/field/`
- [`tools/field/README.md`](field/README.md) — field controller and N3 USB census.
- `tools/field/n3_usb_census.py` — read-only N3 USB/OTG/role/driver census over root ADB (`--live`, `--selftest`, JSON output); tests in `tools/field/tests/test_n3_usb_census.py`; see [N3 USB host/OTG baseline](../findings/digital-video/n3-usb-host-otg-baseline.md).
- `tools/field/usb_descriptor_parse.py` — pure-stdlib USB configuration/SuperSpeed endpoint companion parser + live N3 `2ca3:1020` fixture; tests in `tools/field/tests/test_usb_descriptor_parse.py`; see [N3 SDR baseline](../findings/sdr/n3-sdr-baseline.md).
- `tools/field/n3_tx_poc21_gate.py` — host-only POC 2.1 TX offline gate (`--selftest`, `--template`, `--plan`, `--backup`): checks the shared TXDFE/CP-TX-release guard, operator attestations and backup manifest; no device access and no TX trigger. Tests in `tools/field/tests/test_n3_tx_poc21_gate.py`; see [TX path](../findings/sdr/tx-path.md).

### `tools/opendji-web/`
- [`tools/opendji-web/README.md`](opendji-web/README.md) — field client (WebUSB + in-page ADB).
