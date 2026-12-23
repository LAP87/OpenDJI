# odji-mods manager — one control plane for list / enable / install / start

Status: **host-side implementation + unit tests pass; the manager itself is
UNVERIFIED on hardware as a whole.** Read-only commands (`list`, `doctor`,
`adapters`, `apply --dry-run`) were exercised against a live N3 (fw 0900
`e3t_zv300`, build 29024) on 2026-12-06. No write command was run as part of
that check. See [bench steps](#n3-bench-steps) for the exact sequence that
turns this from “tested in a fake adb” into “proven on the goggles”.

Files:

| File | Role |
|---|---|
| [`../manifest.toml`](../manifest.toml) | single source of truth: one entry per mod |
| [`odji_ctl.py`](odji_ctl.py) | CLI, device detection, reconcile, install, logs, adapters |
| [`odji_tui.py`](odji_tui.py) | curses UI (falls back to text) |
| [`../device/odji_agent.sh`](../device/odji_agent.sh) | on-device reconcile/start/stop + opt-in boot hook |
| [`adapters/`](adapters/) | `e420z`, `companion`, `fpvos` detection/invocation only |
| [`../tests/test_odji_ctl.py`](../tests/test_odji_ctl.py) | offline tests with a fake `adb` |

## Why a manager

The mod sources and the loader already exist. What was missing was a single
place that answers: *which mods exist, which are on, which are installed, how
do I install one, how do I start the UI with them, and how do I get stock
back?* `install_mods.py`, `mod_toggle.py`, `field_daemon.py` and the boot
script each do one slice; `odji_ctl.py` composes them without rewriting them.

Design rules:

- **Python 3 stdlib only.** `tomllib` on ≥ 3.11, a deliberately small TOML
  parser otherwise. No pip, no network at runtime.
- **Dry run is the default.** Every mutating command prints the plan and
  writes nothing until `--apply` is given.
- **No guessing which device.** 0 or > 1 devices in `device` state is an
  error unless a selector is passed. Select with `--transport <adb transport_id>`
  (preferred when N3+G3 share the same adb serial), `--usb-port`, `--product`
  (`g3`/`n3`), or a unique `--serial`.
- **Serial numbers never leave the tool.** Output says `SERIAL`; the real
  serial is only used in the adb command line.
- **Every write has an inverse.** The kill switch plus `stop` restore stock;
  `install-persist` has `uninstall-persist`; `install` has `uninstall`.

## Layout on the device

N3 fw 0900:

```
/vendor/libodji_loader.so              loader (LD_PRELOAD)
/vendor/mod_<id>.so                    one flat file per installed mod
/data/local/tmp/odji/
  mods.enabled                         user intent, one id per line
  mods.index                           id -> device .so + preload/target map
  enabled/<so>                         loader filter (absent dir = load all)
  preload.list                         exact LD_PRELOAD list
  preload.<exe>.list                   per-process list (e.g. dji_sys)
  DISABLED                            kill switch: present => stock UI
  loader.log, <mod>.log, frames        logs + render health
  odji_agent.sh                        agent (pushed by start/install-persist)
```

G3 1400/1600 ([devices.g3] overrides; `for_model()` rebases the paths):

```
/data/local/odji/libodji_loader.so     loader (LD_PRELOAD)
/data/local/odji/mod_<id>.so           one flat file per installed mod
/data/local/odji/
  mods.enabled, mods.index, preload.list, preload.<exe>.list, enabled/<so>,
  DISABLED, loader.log, <mod>.log, frames, odji_agent.sh, mod_<id>.json
```

G2 e3t_zv900 ([devices.g2] metadata; `capabilities.g2 = false`, live
execution fail-closed): follows the existing G2 launcher layout with loader
`/data/local/tmp/odji/libodji_loader.so`, mods in
`/data/local/tmp/odji/mods/`, and state/logs in `/data/local/tmp/odji/`.
No verified G2 service-domain launch path exists for `dji_sys` (the
`duss-probe` target); `install_mods.py --yes` and `duss_capture.py --run`
refuse G2 until a live bench verifies it.

G3 SELinux: `adbd` cannot write `system_data_file` (`/data/local/odji`), while
root `su:s0` can write/map/execute there; `su`/`dji_services` cannot reach
`shell_data_file` (`/data/local/tmp`). `install_mods.py` therefore tries
`adb push` and falls back to base64 streaming over `adb shell` with an atomic
temp+rename; `odji_ctl` state writes use the same helper. On N3 the `/vendor`
split remains: mods that must run inside `dji_services` cannot `dlopen` a `.so`
from `/data` (SELinux `CANNOT LINK`), and `/vendor/odji/` **cannot** be created
from `su` or `dji_services` (live finding 2026-12-05), so flat `/vendor` files
are used. On G3 1600 `dji_blackbox 19/31` is closed so `vendor_push.py` now
refuses explicitly; G3 loads mods from `/data/local/odji` in the root `su`
session. Mods honor `ODJI_STATE_DIR` and auto-detect `/data/local/odji` when
legacy `/data/local/tmp/odji` is absent/inaccessible.

## Quick start (desktop, USB)

```bash
# read-only, works with no device attached:
python3 mods/host/odji_ctl.py list
python3 mods/host/odji_ctl.py list --json | python3 -m json.tool

# with one rooted N3 attached:
python3 mods/host/odji_ctl.py doctor
python3 mods/host/odji_ctl.py status
python3 mods/host/odji_ctl.py apply --dry-run

# with N3+G3 both attached (same adb serial): always pass a selector
python3 mods/host/odji_ctl.py status --transport 34
python3 mods/host/odji_ctl.py status --allow-g3 --transport 27
python3 mods/host/odji_ctl.py status --allow-g3 --product g3

# after `make docker` in mods/ produced mods/build:
python3 mods/host/odji_ctl.py install duml-probe --transport 34   # dry run
python3 mods/host/odji_ctl.py install duml-probe --transport 34 --apply
python3 mods/host/odji_ctl.py enable duml-probe --transport 34 --apply
python3 mods/host/odji_ctl.py apply --transport 34 --apply
python3 mods/host/odji_ctl.py start --transport 34 --apply
python3 mods/host/odji_ctl.py logs --transport 34 --lines 40
python3 mods/host/odji_ctl.py stop --transport 34 --apply          # back to stock

# G3 1600 (gated until live bench; defaults to /data/local/odji paths):
python3 mods/host/odji_ctl.py status --allow-g3 --transport 27
python3 mods/host/odji_ctl.py install display-hook --allow-g3 --transport 27
python3 mods/host/odji_ctl.py install display-hook --allow-g3 --transport 27 --apply

# curses UI:
python3 mods/host/odji_tui.py
```

`Goggles 3` is behind two locks: the manifest `[capabilities] g3 = false` and
the explicit `--allow-g3` / `ODJI_ALLOW_G3=1`. The G3 1600 host port
(`/data/local/odji` paths, base64 shell push fallback, 1600 symbol audit,
`firmware_seen` 1400+1600) is host-tested; live staging/install/apply with
explicit `--serial G3SDADB` was verified on SD OS 2026-12-20 (loader + 8 mods,
matching hashes, preload list omitting missing default artifacts), but the
modded-UI runtime bench lost `G3SDADB` and `g3` stays `false` until a full
runtime session is complete. `preload.list` now includes only installed
preload `.so` files (missing defaults no longer break `odji_agent.sh`
preflight). See
[`../../findings/mods-and-ui/g3-1600-mods-audit.md`](../../findings/mods-and-ui/g3-1600-mods-audit.md) §7.

## Commands

| Command | Reads/writes | Notes |
|---|---|---|
| `list` | read-only, works with no device | manifest + optional device state |
| `status` | read-only, needs device | kill switch, loader, intent, markers, pid |
| `doctor` | read-only | explains missing adb, non-root, missing loader, empty build |
| `enable <id>` | dry run by default | adds the id to `mods.enabled` + marker |
| `disable <id>` | dry run by default | removes it from intent + marker |
| `install <id>` | dry run by default | pushes loader + `mod_<id>.so` via `install_mods.py --only` |
| `uninstall <id>` | dry run by default | removes `.so`, `mod_<id>.json`, marker |
| `apply` | dry run by default | reconciles markers/intent/index/preload to intent |
| `start` | dry run by default | pushes the agent, starts UI with `LD_PRELOAD`, verifies `loader.log` |
| `stop` | dry run by default | kill switch + stock UI (inverse: `start --apply --clear-kill-switch`) |
| `logs [--mod id]` | read-only | `tail` of loader or one mod log; `--follow` |
| `adapters [e420z\|companion\|fpvos]` | detection only | `--start`/`--stop` only where meaningful |
| `install-persist` | dry run by default | appends one delimited block to `/data/dji/boot-adb.sh` |
| `uninstall-persist` | dry run by default | removes exactly that block |

Every command accepts `--json`. The success envelope is stable:

```json
{
  "ok": true,
  "command": "list",
  "device": null,
  "warnings": [],
  "data": {}
}
```

Errors add an `error` object with `code`, `message` and `detail`; exit codes
are `0` ok, `2` usage, `3` no device, `4` unsupported device, `5` partial
failure.

### `enable` vs `apply`

`enable`/`disable` change intent **and** reconcile the device in one go (with
`--apply`). `apply` is the idempotent “make the device match intent” command
you can run after an install, a reboot, or by hand. Both are safe to repeat.

The loader's rule is: **if `enabled/` exists, only names with a marker load**.
The manager always creates `enabled/` and touches exactly the desired
`mod_<id>.so` names, so stale legacy files (`buzzer_mute.so`, `capture.so`, …)
do not load by accident. Removing the directory restores “load everything”,
which is why `stop` uses the kill switch instead.

### `install` and build artifacts

`install <id>` runs:

```
# N3
python3 mods/host/install_mods.py --only <id> --no-restart \
  --yes --i-own-this-device --dev-root /vendor --dev-state /data/local/tmp/odji
# G3 1600 (after --allow-g3; paths resolved from [devices.g3])
python3 mods/host/install_mods.py --only <id> --no-restart \
  --yes --i-own-this-device --dev-root /data/local/odji --dev-state /data/local/odji
```

`--only` limits descriptors/binaries to that mod id (repeatable/comma-separated)
and still pushes the loader. On N3 the push uses the two-domain procedure in
[`tools/root/vendor_push.py`](../../tools/root/vendor_push.py) (`su` remounts,
`dji_services` writes, `su` verifies and remounts ro). On G3 1600 `vendor_push`
refuses (19/31 closed); files are pushed to `/data/local/odji` via `adb push`
with a base64-over-`adb shell` fallback when adbd is denied. A dry run with an
empty `mods/build` lists the files and warns; `--apply` refuses.

`install-persist` / `uninstall-persist` remain N3-only (boot-adb.sh hook) and
refuse on G3; G3 1600 uses the toolya session root and `/data/local/odji`.

### `start` and the domain caveat

Starting the UI from adb `su:s0` gives a working process but loses DCS and the
network (live finding 2026-12-03). `start` therefore:

1. reconciles markers/preload,
2. refuses if `DISABLED` is present (`--clear-kill-switch` removes it first),
3. sets `dji.glasses_service=0`, kills the old UI, launches
   `dji_glasses -g -f` with `LD_PRELOAD`,
4. verifies a pid **and** that `loader.log` grew; otherwise it rolls back
   (kill, `DISABLED`, stock UI).

It prints a warning that plain adb is not domain-preserving. The
domain-preserving path is the boot hook or the blackbox RCE
([`dji_sys-inject.md`](dji_sys-inject.md)).

## On-device agent

[`../device/odji_agent.sh`](../device/odji_agent.sh) is `sh`-only and uses
toybox tools present on the N3. Commands: `status`, `reconcile`, `start`,
`stop`, `boot`, `install-persist`, `uninstall-persist`.

- `reconcile` maps `mods.enabled` ids through `mods.index` to `mod_*.so`
  names, creates/removes `enabled/` markers, and writes `preload.list` and
  `preload.dji_sys.list`. It is idempotent (writes only on change).
- `DISABLED` wins over everything: markers are cleared and the stock UI is
  requested.
- `start` preflights every preload path, launches from the current domain,
  and verifies the loader log. On failure it kills the launch, writes
  `DISABLED`, and sets `dji.glasses_service=1` so the goggles come back stock.
- `boot` runs at most once per `boot_id` (`agent.boot-id`), and skips entirely
  if `persist-off` exists or there is no intent file.

### Boot hook: exactly what `install-persist` writes

It appends this block to `/data/dji/boot-adb.sh` (the already-proven perma-root
primitive; the manager never creates it):

```sh
# >>> odji-mods persist BEGIN (managed by odji_ctl.py install-persist)
# One self-healing start per boot; respects DISABLED and persist-off.
# Remove with: odji_ctl.py uninstall-persist --apply
if [ -f /data/local/tmp/odji/odji_agent.sh ] && [ ! -f /data/local/tmp/odji/persist-off ]; then
  ODJI_STATE_DIR=/data/local/tmp/odji ODJI_MODS_DIR=/vendor ODJI_LOADER=/vendor/libodji_loader.so \
    sh /data/local/tmp/odji/odji_agent.sh boot >> /data/local/tmp/odji/agent.log 2>&1
fi
# <<< odji-mods persist END
```

Before the first edit it copies `/data/dji/boot-adb.sh` to
`/data/dji/boot-adb.sh.odji-manager-bak` (if that backup does not exist). It
runs `sh -n` on the edited file and leaves the original untouched if the
syntax check fails. `uninstall-persist` removes only the delimited block
(inclusive) and re-checks `sh -n`.

Runtime kill without uninstalling: `touch /data/local/tmp/odji/persist-off`.
Inverse: remove that file.

## Adapters

Adapters only detect and describe; no vendor binaries, no redistribution, no
account/device-lock bypass.

| Adapter | Detects | Invocation |
|---|---|---|
| `e420z` | `/vendor/n3mods.so`, `n3mods.list`, logs, buzzer/redirect libs | reports the exact `LD_PRELOAD` command; refuses to run it from `su` because it must come from `dji_services`; `--stop` restores stock |
| `companion` | a closed-source third-party companion install on the host | none: its plugins are server-delivered and device-locked; reports presence only |
| `fpvos` | local fpvOS/Kestrel checkout | none: other hardware; flashing is out of scope. `not_applicable` unless an artifact exists |

`status=unknown`/`not_applicable` is scoped to the check on this host and
date, not a claim about the hardware (AGENTS.md §1.2).

## Verified vs unverified (2026-12-06)

Verified here:

- `list --json` with no device, one device, and two devices (`--serial`).
- duplicate-serial N3+G3 selection by `--transport` and `--product`,
  ambiguity refusal, serial masking.
- G3 1600 gated/unlocked status and `/data/local/odji` path overrides
  (`state_dir`, `mods_dir`, `loader`, `preload.list`).
- G3 `apply --apply` against a fake adb that denies `adb push` under
  `/data/local/odji`: base64-over-shell fallback writes intent/markers/preload.
- `doctor` explains missing adb, non-root, missing loader, empty build.
- dry-run vs `--apply` against a fake `adb` that persists a fake filesystem.
- unknown mod id (exit 2), unsupported model (exit 4), G3 gate (exit 4 until
  `--allow-g3`), kill switch (exit 5).
- JSON envelope/shape and serial masking.
- real N3 read-only output: `list`, `doctor`, `adapters`, `apply --dry-run`.
- agent passes `sh -n` and contains the documented persist block.

**UNVERIFIED / needs the bench:**

- real `install --apply` (the G3 base64 path is tested with a fake adb; the
  real two-domain N3 push is separately proven, but not through this wrapper).
- `apply --apply` / `enable --apply` / `disable --apply` on hardware.
- `start --apply` from `su` (expected DCS loss; the in-process check only
  proves pid + loader log).
- `install-persist --apply` + a real power-cycle; `uninstall-persist --apply`.
- Goggles 3 anything live (static 1600 audit + host tests only; g3 remains
  gated until the live bench).
- The e420z `--start` path (deliberately manual).
- TUI on a real 80x24 terminal (only the text fallback ran here).

## N3 bench steps

Prereqs: one N3 on fw 0900, root adb (E420Z chain), `mods/build` populated
(`make docker` in `mods/`), and a USB power-cycle available (adb reboot is
not available from `su`).

```bash
cd OpenDJI
python3 mods/host/odji_ctl.py doctor                 # expect 10/10 or a clear fix
python3 mods/host/odji_ctl.py apply --dry-run        # read the plan
python3 mods/host/odji_ctl.py apply --apply          # /data only
python3 mods/host/odji_ctl.py status                 # intent + markers + preload
python3 mods/host/odji_ctl.py install duml-probe --apply
python3 mods/host/odji_ctl.py logs --mod duml-probe --lines 20
```

Then start in a domain-preserving way and check the UI:

```bash
# session (expect the DCS warning) OR the boot hook below
python3 mods/host/odji_ctl.py start --apply
python3 mods/host/odji_ctl.py logs --lines 40
adb shell cat /data/local/tmp/odji/frames             # frames=<n> health=<0|1>
```

Rollback:

```bash
python3 mods/host/odji_ctl.py stop --apply            # DISABLED + stock UI
python3 mods/host/odji_ctl.py stop --apply --json | grep -i inverse
```

Persistence (only after the session start works):

```bash
python3 mods/host/odji_ctl.py install-persist --apply
# read the block it printed, then power-cycle the goggles (not adb reboot)
adb shell cat /data/local/tmp/odji/agent.log
python3 mods/host/odji_ctl.py uninstall-persist --apply
```

Record each result in `FINDINGS_LOG.md`; a step that fails is scoped to
method/device/fw/date, not a permanent wall.

### G3 1600 bench steps (after live root ADB is available and G3 is free)

```bash
# replace 27 with the current G3 transport_id from `adb devices -l`
python3 mods/host/odji_ctl.py status --allow-g3 --transport 27
python3 mods/host/install_mods.py --probe --transport 27
# with build artifacts present (make docker in mods/):
python3 mods/host/odji_ctl.py install display-hook --allow-g3 --transport 27 --apply
python3 mods/host/odji_ctl.py apply --allow-g3 --transport 27 --apply
python3 mods/host/odji_ctl.py logs --allow-g3 --transport 27 --lines 40
# session start from root su (G3 path /data/local/odji):
python3 mods/host/odji_ctl.py start --allow-g3 --transport 27 --apply
# verify loader.log under /data/local/odji; rollback:
python3 mods/host/odji_ctl.py stop --allow-g3 --transport 27 --apply
```

Do not run `install-persist` on G3; keep `/vendor` untouched on G3 1600
(`vendor_push` refuses).

## Troubleshooting

| Symptom | Check / fix |
|---|---|
| `no adb device in 'device' state` | cable, `adb devices`, authorize; Termux: grant USB permission |
| `2 adb devices … pass --transport/--serial` | N3+G3 share a serial; select with `--transport <id>` (or `--usb-port`/`--product`); serials are masked in output |
| `--serial matches 2 adb transports` | duplicate serial — use `--transport <id>` or `--usb-port` |
| `unsupported device` | `getprop ro.product.device` must be `e3t_zv300` (N3), `e3t_zv900` (G2, static metadata only) / `e3t_zv902` (G3) |
| `Goggles 2 (g2) capability is disabled` | expected fail-closed state: static `duss-probe` compatibility and `/data/local/tmp/odji` paths are recorded, but no verified service-domain `dji_sys` launch path exists yet |
| `Goggles 3 support is behind a capability flag` | expected; bench first, then `--allow-g3` (port-ready 1600 host path) |
| `adb shell is not root` | re-run the E420Z root chain (N3) / `adb_enable.py` (G3); mods need uid 0 |
| `build artifact missing` | `make docker` in `mods/` |
| `DISABLED kill switch is present` | `odji_ctl.py stop` did its job; remove it explicitly with `start --apply --clear-kill-switch` |
| UI lost DCS/network | started from `su`; use the boot hook / blackbox RCE (N3); G3 session injection is the bench path |
| `preload.dji_sys.list` missing | only written when a `target = "dji_sys"` mod is enabled |
| `install-persist/uninstall-persist is N3-only` | G3 uses the toolya session root + `/data/local/odji`; no boot-adb.sh hook |
| `/vendor` write refused on G3 | expected; use `/data/local/odji` (default on G3), `vendor_push` 19/31 is closed |

## Tests

```bash
python3 -m unittest discover -s mods/tests -p 'test_odji_ctl.py' -v
# or, if pytest is installed:
python3 -m pytest mods/tests/test_odji_ctl.py -q
```

The fake `adb` is a Python script in a temp dir; it implements only the
commands the manager uses and stores device files under a temp root. No real
device, no network, no writes outside `/tmp`.
