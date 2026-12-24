# tools/ — Root, DUML & Safe Recovery Toolbox

Lean host-side utilities required for **ADB root**, **read-only status/recon**, **two-domain `/vendor` mod deployment**, and **multi-gated partition backup/recovery**.

---

## Layout

### `tools/duml/` — DUML v1 Client & N3 `fw 0900` Root Entry
- [`tools/duml/README.md`](duml/README.md) — package docs, frame layout, and read-only CLI (`identify`, `version`, `heartbeat`, `listen`, `selftest`).
- `tools/duml/duml/` — pure-stdlib DUML v1 codec (`frame.py`, `payload.py`) + PyUSB MI4 transport (`transport.py`, `client.py`).
- `tools/duml/tests/` — offline `unittest` suite (`python3 -m unittest discover -s tools/duml/tests -v`).
- `tools/duml/exp_blackbox_rce.py` — guarded N3 `fw 0900` `dji_blackbox` (`19/31`) root RCE client (`--probe` / `--marker` / `--cmd` / `--shell`, requires `--send --yes`).
- `tools/duml/perma_root_fast.py` — arms the 4-directory `sys_perf` hook chain for session/restart root retention on N3 `fw 0900` (requires `--yes`).

### `tools/root/` — ADB Enable, Auto-Root, Recon & `/vendor` Push
- `tools/root/adb_enable.py` — guarded DUML `0x1b` (`07/60..6f`) session ADB root enabler (verified on Goggles 3 `fw 1400`).
- `tools/root/n3_auto_root.sh` — Linux host loop watching USB `2ca3:0020` for unrooted N3 (`fw 0900`) and triggering `exp_blackbox_rce.py` + `/data/dji/boot-adb.sh`.
- `tools/root/n3_root_probe.sh` — read-only on-device surface capture over root ADB (`--list` to print commands).
- `tools/root/die_status.py` — read-only Sparrow2 die (`0x0e`) status reader (`00/01`, `09/45`, `09/a4`, `09/55 0002`, `09/2c`; `--selftest` works offline).
- `tools/root/vendor_push.py` — two-domain (`su` remount + `dji_services` write + MD5 check + `ro` remount) installer for flat `/vendor/*.so` mods.
- `tools/root/odji_patch_bl.c` — freestanding aarch64 helper (no libc) that patches the `duss_event_send` call in `libduml_frwk.so`'s `msg_send` path to `duss_event_send_self` inside a running `dji_sys`, and restores it. Build: `clang --target=aarch64-linux-gnu -O2 -static -nostdlib -fno-stack-protector -fno-builtin -Wl,-e,_start -o odji_patch_bl odji_patch_bl.c`; run as `dji_services` via the `19/31` RCE (`check`/`patch`/`restore`). The only path found for the self-host `0x54/0x30` event; not live-tested.
- `tools/root/patch_dji_json.py` — adds the four sections `duss_shell` needs on N3 (`mb_channel`, `host_id_maptable`, `usbaoa_devs_array`, `process.duss_shell.self_lib`) to a pulled `/system/etc/dji.json`; use with `tools/controllers/flock_redirect.c` for local `duss_shell` debugging.
- `tools/root/n3_selinux.py` + `n3_selinux_build.sh` — N3 SELinux policy tooling and module builder.
- `tools/root/target_profiles.py` — device target profile definitions.
- `tools/root/zv900_ssid_root.py` — ZV900 (Goggles 2) SSID-based root helper.

### `tools/safe-restore/` — Partition Backup & BootROM Die Rescue
- [`tools/safe-restore/README.md`](safe-restore/README.md) — 9 safety gates and brick recovery matrix.
- `tools/safe-restore/safe_restore.py` — double-verified SHA-256 partition `backup` (`--all` = 24 GPT partitions + boot0/boot1), `verify --complete`, multi-gated `restore`, live `rehearse` (write-path proof on `panic`), and offline `selftest`. Live-verified on N3 `fw 0900` 2026-12-12 (toybox `dd` needs numeric `bs`, no `conv=`; `su:s0` cannot open block devices under enforcing SELinux, so `restore --auto` uses the `dji_services` `19/31` RCE with chunked staging).
- `tools/safe-restore/rescue_die.py` — automated BootROM (`gpio0` → `2ca3:0040`) → `brload` → LK (`18d1:d00d`) rescue confirmation for Sparrow2.
- `tools/safe-restore/media_roundtrip.py` — media partition roundtrip verification.
- `tools/safe-restore/test_backup_integrity.py` — backup integrity test suite.

### `tools/rescue/` — Triage & Recovery for Bricked Units
- [`tools/rescue/README.md`](rescue/README.md) — usage, safety gates, asset provenance.
- `tools/rescue/n3_rescue.py` — state classification (`detect`), pre-flight `backup` (wraps `safe_restore`), `rearm` (boot-hook re-arming from root adb), `verify`, `slot show`, `matrix` — companion to `findings/root-and-security/rescue-matrix.md`.
- `tools/rescue/assets/boot-adb.sh`, `assets/usb_adb.sh` — v2 persistence scripts (restored from the archived `artifacts/permaroot/` after the repo cleanup).

### `tools/pigeon/` — Goggles 2 (ZV900) Pigeon Offline Tooling
- [`tools/pigeon/README.md`](pigeon/README.md) — offline parser/decryptor, container repacker, and analog patcher for Pigeon firmware images.
- `tools/pigeon/pigeon_unpack.py` — offline Pigeon `IM*H` container parser/decryptor (`TBIE-2020-02` key).
- `tools/pigeon/pigeon_repack.py` — container repacker for modified Pigeon images.
- `tools/pigeon/pigeon_patch_analog.py` — analog-mode patcher for Pigeon firmware.

### `tools/controllers/` — RC Input & HID Controllers
- `tools/controllers/bumblebee_hid.py` — Jumper Bumblebee (EdgeTX) USB-HID capture parser and canonical RC state mapper (roll/pitch/throttle/yaw, SB 3-position mode switch, button state). Gate 0 for the Neo 2 RC spoof. Verified live on Bumblebee VID/PID `1209:4f54`.
- `tools/controllers/test_bumblebee_hid.py` — host test suite for the Bumblebee HID parser.
- `tools/controllers/flock_redirect.c` — flock redirect helper for local `duss_shell` debugging.
- `tools/controllers/rc_usb_probe.py` — USB RC probe tool.
- `tools/controllers/rc_watch.sh` — RC watch script.

### `tools/g2/` — Goggles 2 (ZV900) Display Tools
- [`tools/g2/README.md`](g2/README.md) — G2 display tooling docs.
- `tools/g2/pull_display.sh` — guarded read-only display puller for G2 OLED render path analysis.

### `tools/ghidra/` — Ghidra Post-Scripts
- [`tools/ghidra/README.md`](ghidra/README.md) — Ghidra 12.2 post-script docs.
- `tools/ghidra/ExportSummary.java` — reusable Ghidra 12.2 post-script for OpenDJI function index export.
- `tools/ghidra/DecompSelected.java` — selected-function decompilation export script.

### `tools/headtrack/` — G2 Head-Tracking Investigation
- [`tools/headtrack/README.md`](headtrack/README.md) — static/offline notes and test scaffolding from the G2 head-tracking investigation.
- `tools/headtrack/g2_headtrack.py` — G2 head-track DUSS codec.
- `tools/headtrack/icc_probe.c` — ICC probe for head-tracking.
- `tools/headtrack/test_g2_headtrack.py` — host test suite.

### `tools/field/` — On-Device Field Runner
- [`tools/field/README.md`](field/README.md) — run the volatile Sparrow2 stack and analog daemon from the device the goggles are connected to.
- `tools/field/odji_field.py` — field deployment runner.

### `tools/opendji-web/` — Web UI
- [`tools/opendji-web/README.md`](opendji-web/README.md) — static web app that talks ADB directly to the goggles over USB from a browser.
- `tools/opendji-web/server.py`, `app.js`, `index.html`, `style.css`, `build.sh` — web app sources.

### `tools/media/` — Media Settings
- `tools/media/compare_media_settings.py` — media settings comparison tool.

### `tools/esp-c5-vtx/` — ESP32-C5 Test VTX
- Host paint script for the XIAO ESP32-C5 + `esp-sdr-zephyr` `rfprobe` test VTX (see [`findings/sdr/esp32-c5-test-vtx.md`](../findings/sdr/esp32-c5-test-vtx.md)).
