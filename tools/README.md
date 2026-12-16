# tools/ — Root, DUML & Safe Recovery Toolbox

Lean host-side utilities required for **ADB root**, **read-only status/recon**, **two-domain `/vendor` mod deployment**, and **multi-gated partition backup/recovery**.

For DJI Goggles 2 (G2, `ZV900`), see the [Pigeon tools](pigeon/README.md) and [G2 analog guide](../docs/g2-analog.md).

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

### `tools/safe-restore/` — Partition Backup & BootROM Die Rescue
- [`tools/safe-restore/README.md`](safe-restore/README.md) — 9 safety gates and brick recovery matrix.
- `tools/safe-restore/safe_restore.py` — double-verified SHA-256 partition `backup` (`--all` = 24 GPT partitions + boot0/boot1), `verify --complete`, multi-gated `restore`, live `rehearse` (write-path proof on `panic`), and offline `selftest`. Live-verified on N3 `fw 0900` 2026-12-12 (toybox `dd` needs numeric `bs`, no `conv=`; `su:s0` cannot open block devices under enforcing SELinux, so `restore --auto` uses the `dji_services` `19/31` RCE with chunked staging).
- `tools/safe-restore/rescue_die.py` — automated BootROM (`gpio0` → `2ca3:0040`) → `brload` → LK (`18d1:d00d`) rescue confirmation for Sparrow2.

### `tools/rescue/` — Triage & Recovery for Bricked Units
- [`tools/rescue/README.md`](rescue/README.md) — usage, safety gates, asset provenance.
- `tools/rescue/n3_rescue.py` — state classification (`detect`), pre-flight `backup` (wraps `safe_restore`), `rearm` (boot-hook re-arming from root adb), `verify`, `slot show`, `matrix` — companion to `findings/root-and-security/rescue-matrix.md`.
- `tools/rescue/assets/boot-adb.sh`, `assets/usb_adb.sh` — v2 persistence scripts (restored from the archived `artifacts/permaroot/` after the repo cleanup).

### `tools/pigeon/` — G2 Pigeon container tools
- [`tools/pigeon/README.md`](pigeon/README.md) — `IM*H` reader, repacker and analog patch for the Goggles 2 (`ZV900`) Pigeon die.

### `tools/controllers/` — RC / Motion USB findings
- `tools/controllers/rc_usb_probe.py` — enumerate and probe DJI controllers (RC 2, RC-N, RC Motion 3) over USB/DUML.
- `tools/controllers/rc_watch.sh` — watch the G3 on-disk logs for RC/Motion events.
- `tools/controllers/flock_redirect.c` — `LD_PRELOAD` stub that redirects `/tmp` lock paths for `duss_shell` on the G3.

### `tools/field/` — field controller (Orange Pi 5 host)
- [`tools/field/README.md`](field/README.md) — `odji_field.py` controller for a portable Linux host.

### `tools/opendji-web/` — browser field client
- [`tools/opendji-web/README.md`](opendji-web/README.md) — static WebUSB + in-page ADB client for phones and desktop Chrome/Edge.

### Top-level helpers
- `tools/gate_stats.py` — summarise a `gate-scan.txt` receive-cycle log.
- `tools/keep_awake.sh` — hold `typec otg_state` so `dji_sys` never suspends USB/ADB.
- `tools/odji-mobile.sh` — OpenDJI client for a portable Linux host.

