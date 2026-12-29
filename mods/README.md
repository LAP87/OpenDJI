# odji-mods — On-Device Mod Framework for DJI Goggles 2 / Goggles 3 / Goggles N3

For G2, see the [VIDEO0 display mod](mods/g2-video0/README.md) and [analog video bench guide](../docs/guides/g2-analog.md).

> **Status:** Active MIT-licensed mod framework (`libodji_loader.so` + UI/SDR
> mods) built with Android NDK r27c (API 28, bionic). Zero DJI vendor code or
> binaries are included or redistributed.
>
> Related findings:
> [`../findings/mods-and-ui/mod-framework-and-bionic.md`](../findings/mods-and-ui/mod-framework-and-bionic.md)
> and
> [`../findings/mods-and-ui/display-compositor-and-ui.md`](../findings/mods-and-ui/display-compositor-and-ui.md).

## Why

We want full control over our **own hardware** on our own terms: no accounts,
no device-locked tokens, no proprietary plugins, and no vendor binaries in the
repository. This directory provides the `LD_PRELOAD` loader, crash guard,
mod API, and the on-device UI/SDR companion mods for the internal Sparrow2
analog SDR stack ([`../sdr/README.md`](../sdr/README.md)).

## Design

An `LD_PRELOAD` loader (`libodji_loader.so`) runs inside `dji_glasses`, manages
a boot crash guard and kill switch, and loads opt-in `*.so` mods implementing
`odji_mod_entry()`. Everything here is original MIT code; see `NOTICE` for
pattern attribution.

```text
host PC (Linux/Windows)                       goggles (Android 9, aarch64)
───────────────────────                       ────────────────────────────
mods/host/*.py                                N3: /vendor/libodji_loader.so + mod_*.so,
  ├── install_mods.py    ── adb root ──►          state /data/local/tmp/odji/
  ├── field_daemon.py                           N3 1300 / G3 1400/1600:
  └── odji_ctl.py                                   /data/local/odji/ (ODJI_STATE_DIR)
```

- **Loader (`loader/loader.c`):** constructor → flock crash guard → scan mods
  dir → `dlopen` each `*.so` → `dlsym("odji_mod_entry")` → API version check →
  `init()`. Watchdog marks a boot clean after 30 s; 5 unclean boots inside 120 s
  writes `DISABLED` and reverts to stock.
- **Mod API (`api.h`, `hookkit.h`):** exports `odji_mod_t`, `odji_flag_enabled()`,
  `odji_health_frame()`, state-dir helpers (`odji_state_dir()`,
  `odji_state_path()`, `odji_state_file()`), and inline-hook helpers.
  Mods honor `ODJI_STATE_DIR`; when it is unset they auto-detect
  `/data/local/odji` (when it exists and `/data/local/tmp/odji` is
  absent/inaccessible — N3 `1300` denies `su` `/data/local/tmp`, G3 has no
  `shell_data_file` rules), otherwise legacy `/data/local/tmp/odji`. Prefer an
  explicit `ODJI_STATE_DIR=/data/local/odji` on 1300/G3; host helpers accept
  `--dev-state` or `ODJI_STATE_DIR`.
- **`mods.list` / `mods.available`:** the loader publishes the loaded set
  (`so name version`) and every `.so` plus its enable-marker state. The
  `analog-menu` MODS page toggles `enabled/<so>` markers (self-disable is
  refused) and prompts for a UI restart; the loader applies the new set on
  the next start.
- **Write scope:** N3 `0900`/`1000` uses `/data/local/tmp/odji/`; N3 `1300`
  and G3 `1400`/`1600` use `/data/local/odji/` (`system_data_file`) because
  `su`/`dji_services` lose reachable `shell_data_file` access there and `adbd`
  cannot write `system_data_file`. Flat files in `/vendor/` are written via
  `tools/root/vendor_push.py` as `dji_services`: `--transport auto` selects
  `19/31` on 0900 or the stock `sys_perf` hook shell on 1000+/1300/G3, with
  base64 root-shell staging fallback when `adb push` to `/data/dji` is denied.
  Zero partition writes; never `/system` (dm-verity), never OTP/RPMB. **N3
  `1300` boot start:** the `odji_agent.sh install-persist` hook in
  `/data/dji/boot-adb.sh` depends on the `sys_perf` perma-root path, which does
  not survive `1300` cold-boot rotation. Use the live-verified stock
  `upgrade_test`/`ctl.loadrc` carrier in
  [`../tools/root/n3_mods_boot.py`](../tools/root/n3_mods_boot.py) instead (see
  [`../findings/mods-and-ui/n3-mods-boot-carrier.md`](../findings/mods-and-ui/n3-mods-boot-carrier.md)).
  See [`../findings/mods-and-ui/README.md`](../findings/mods-and-ui/README.md)
  and [`../findings/root-and-security/n3-root-and-persistence.md`](../findings/root-and-security/n3-root-and-persistence.md) §4.

> **Bionic API 28 constraint:** An `LD_PRELOAD`ed `.so` that references
> `stdio`/`pthread`/`dirent` symbols can deadlock `dji_glasses` at startup
> (`futex_wait`). Keep early byte-stream hooks 100% syscall-based.

## Mod catalog

The table links to modules with individual guides.

| Mod | What it does |
|---|---|
| [`analog-menu`](mods/analog-menu/README.md) | ODJI settings UI: DIGITAL ↔ ANALOG, band grid, sounds, backgrounds, themes |
| [`sdr-view`](mods/sdr-view/README.md) | Live Sparrow2 RF spectrum / waterfall / analog video overlay |
| [`display-hook`](mods/display-hook/README.md) | Pass-through interposition & repush for `duss_hal_display_push_frame` |
| [`menu-inject`](mods/menu-inject/README.md) | Native "ODJI" row in DJI's left sidebar (N3 fw 0900/29024 only; build-gated, G3 1600 rejected) |
| [`input-guard`](mods/input-guard/README.md) | Mutes stock EW input while the overlay is open (N3/G3 1600) |
| [`overlay-panel`](mods/overlay-panel/README.md) | On-screen status window (N3/G3 1600) |
| [`g2-video0`](mods/g2-video0/README.md) | Direct `VIDEO0` hardware-plane renderer for Goggles 2 (`ZV900`) |
| [`sounds`](mods/sounds/README.md) | Mutable buzzer policy (off / UI-only / all) |
| [`buzzer-mute`](mods/buzzer-mute/README.md) | Silence the N3 PWM button beeps (N3-only; unsafe 16-byte inline patch on G3 1600 packed thunks) |
| [`background`](mods/background/README.md) | Moddable home background & screensaver |
| [`clip-poll`](mods/clip-poll/README.md) | Answers DJI's 1 Hz O4 background-clip query from cache in analog |
| [`capture`](mods/capture/README.md) | Live 1920×1080 ARGB screenshot |
| [`pc-display`](mods/pc-display/README.md) | PC → N3 H.264 receiver + OMX tunnel |
| [`compositor-hook`](mods/compositor-hook/README.md) | DJI compositor postprocess callback |
| [`hdvt-channel`](mods/hdvt-channel/README.md) | Observe/seed the HdvtManager channel list |
| [`wms-bitrate`](mods/wms-bitrate/README.md) | Air-link port/bitrate control (WMS) |
| [`wms-probe`](mods/wms-probe/README.md) | Read-only dump of the WMS software link table |

### Diagnostic and probe mods

These modules support observation, redirection, host-paired markers, and SELinux
diagnostics. See each guide for preload constraints and current verification
status.

| Mod | What it does | Status |
|---|---|---|
| [`duml-probe`](mods/duml-probe/README.md) | Syscall-only read-only DUML v1 frame counter and transport observer (`LD_PRELOAD`) | `STATIC` |
| [`duss-probe`](mods/duss-probe/README.md) | Inline/PLT hook capturing WMS `0x510003` link-state DUSS events | `HOST` (`test_host.sh` pass) |
| [`ftp-creds-watch`](mods/ftp-creds-watch/README.md) | Device-side marker paired with host-side `mods/host/ftp_creds_watch.py` | `STATIC` |
| [`memfd-probe`](mods/memfd-probe/README.md) | Syscall-only probe for `memfd_create` labels, `dlopen` on memfd, and ELF64 loading | `STATIC` |
| [`mount-test`](mods/mount-test/README.md) | Diagnostic `MS_BIND` mount test (`buzzer-silent.json` over stock `buzzer.json`) | `STATIC` |
| [`resource-redirect`](mods/resource-redirect/README.md) | Read-only libc path redirector (`LD_PRELOAD`; pairs with `silence_audio.py`) | `STATIC / HOST` |
| [`sdr-status`](mods/sdr-status/README.md) | Logs host-written `sdr-snapshot.json` from `mods/host/sdr_status.py` | `STATIC` |
| [`usb-adb-toggle`](mods/usb-adb-toggle/README.md) | Device-side marker paired with confirm-gated `mods/host/usb_adb_toggle.py` | `STATIC` |
| [`vendor-test`](mods/vendor-test/README.md) | Diagnostic probe for `/vendor/odji` write permissions under `dji_sys` | `STATIC` |

### Host tools

[`host/README-manager.md`](host/README-manager.md) (one control plane for list/enable/install/start), [`host/termux-field.md`](host/termux-field.md) (field package from a phone), [`host/ELF-VALIDATION.md`](host/ELF-VALIDATION.md) (offline ELF validation before install).

## Layout

```text
mods/
├── README.md              This file
├── LICENSE                MIT license
├── NOTICE                 Pattern attribution (no third-party code copied)
├── api.h                  Mod API (odji_mod_t, flag toggles, render health)
├── hookkit.h              AArch64 inline hook helpers
├── Makefile               Cross-build (NDK r27c) + host tests
├── Dockerfile             NDK r27c API 28 builder image
├── loader/                LD_PRELOAD loader + host unit tests
├── mods/                  Active UI/SDR mods
│   ├── analog-menu/       ODJI settings UI (v0.4.0: DIGITAL<->ANALOG, 11x8 band grid, sounds, backgrounds, themes)
│   ├── sdr-view/          Companion live RF spectrum / waterfall / FM video canvas overlay
│   ├── display-hook/      Pass-through interposition & repush for duss_hal_display_push_frame
│   ├── menu-inject/       Injects native "ODJI" row into DJI's left sidebar (fw 0900)
│   ├── input-guard/       Mutes EwBspKey/TouchEventProcess (PLT) while overlay is open
│   ├── sounds/            Mutable buzzer policy (off / UI-only / all) via buzzer_* interposition
│   ├── background/        Home background + screensaver from <state>/bg
│   └── clip-poll/         Answers DJI's 1 Hz O4 background-clip query from cache in analog
└── host/                  Host-side Python helpers
    ├── install_mods.py    Read-only --probe + guarded installer (--yes --i-own-this-device)
    ├── field_daemon.py    Host-side auto-injection, render watchdog, and --dim powersave
    ├── analog_theme.py    Theme validator and palette scaffolder for analog-menu
    ├── background.py      Prepare/push 1920x1080 home + 2304x1080 idle pictures
    ├── mod_toggle.py      Per-mod enabled/<so> marker CLI
    ├── menu_actions.py    Host poller/trigger for menu.cmd
    └── test_field_health.py Offline unit tests for field_daemon health parsing
```

`display-hook`, `sounds`, `background`, `input-guard` and `clip-poll` interpose
host symbols, so `install_mods.py` adds them to `LD_PRELOAD` (`INTERPOSING_MODS`)
as well as the loader's scan directory. `analog-menu` creates/removes
`<state>/overlay-on` with its panel, which is the switch `input-guard` uses
to mute the stock EW input path.

## Per-Mod Enable Markers & Runtime Flags

- If `<state>/enabled/` exists, the loader only loads mods with a matching
  marker file (`enabled/mod_analog_menu.so`). Manage with
  `python3 mods/host/mod_toggle.py --state <state> --list|--enable|--disable`
  (or `ODJI_STATE_DIR`).
- Runtime flags (`rt-*` under `<state>`) are cleared by the loader at init;
  persistent flags (`<mod-id>`) survive reboots; `DISABLED` disables
  everything. `<state>` is `/data/local/tmp/odji` on N3 0900/1000 and
  `/data/local/odji` on N3 1300 / G3 (`ODJI_STATE_DIR` overrides).

## Render Health

Producers call `odji_health_frame()`. The loader writes `<state>/frames`
(`frames=<n> health=<0|1>`) every second and refuses to mark a boot clean until
frames are flowing when a producer is active. `field_daemon.py` monitors the
same file and falls back to stock UI on a black-screen boot.

## Build & Test

Cross-build for aarch64 against **bionic** (API 28):

```sh
cd mods
make docker        # builds NDK r27c Docker image and outputs .so files to mods/build/
# or with NDK on PATH:
make               # uses aarch64-linux-android28-clang
```

Host-only syntax checks and unit tests (no device or NDK required):

```sh
cd mods
make check-host
make test-host
```

## Install & Recovery

When N3 and G3 are both attached they can share the same adb serial; pass
`--transport <id>` (or `--usb-port`/`--product g3|n3`/unique `--serial`) to
every host tool. Never rely on implicit first-device selection.

```sh
# N3 0900/1000 (defaults: flat /vendor + state /data/local/tmp/odji)
python3 mods/host/install_mods.py --probe --transport 34
python3 mods/host/install_mods.py --transport 34 --yes --i-own-this-device

# N3 1300 / G3 1400/1600 (state on system_data_file; adb push falls back to
# base64-over-root-shell and /vendor uses vendor_push auto/sys_perf)
python3 mods/host/install_mods.py --probe --dev-state /data/local/odji --transport 27
python3 mods/host/install_mods.py --dev-state /data/local/odji \
    --transport 27 --yes --i-own-this-device
python3 mods/host/install_mods.py --only analog-menu --dev-state /data/local/odji \
    --transport 27 --yes --i-own-this-device --no-restart
```

Or use the one-command internal SDR + UI launcher (owned by the SDR track;
pass `--stage-dir /data/local/odji --dir /data/local/odji` on G3 1600):

```sh
./sdr/odji_analog_start.sh
./sdr/odji_analog_start.sh --stop   # restore stock 2ca3:1020
```

Kill switch: `adb shell 'touch <state>/DISABLED'` + restart UI, or power-cycle
the goggles. `<state>` is `/data/local/tmp/odji` on N3 `0900`/`1000` and
`/data/local/odji` on N3 `1300` / G3 `1400`/`1600` (`ODJI_STATE_DIR` overrides
in the loader and mods). On G3 the UI must be launched from the root `su` shell
(session injection); `dji_services` cannot map `system_data_file` `.so` files.
On N3 `1300`, `su` is denied `/data/local/tmp`, so use `/data/local/odji` for
state/stage paths and keep `ODJI_STATE_DIR` aligned with `--dir` in
`sdr/odji_analog_start.sh`.

G3 1600 mod support/limits are documented in
[`../findings/mods-and-ui/g3-1600-mods-audit.md`](../findings/mods-and-ui/g3-1600-mods-audit.md)
(`menu-inject` N3-only, `pc-display`/WMS tools N3-only, audited UI/SDR mods
enabled for G3 1600 in the manifest). **Complete 2026-12-23 live runtime
validation on G3 1600 SD OS**: explicit `--serial G3SDADB` staging + `odji_ctl`
state apply, loader `mods loaded: 8`, display-hook/input-guard/clip-poll/
sounds/background/resource-redirect runtime hooks, session-2 background home
override, `mod_capture` 1920x1080 dmabuf capture and stock-UI restore all
passed (evidence in the audit §7; `G3VIDEO` untouched by mods cleanup).
