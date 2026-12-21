# usb-adb-toggle

Device-side marker module paired with the confirm-gated host USB/ADB mode switch tool.

## Mechanism

- Logs module presence (`init`, `exit`, and unimplemented menu-register stub)
  to `/data/local/tmp/odji/usb-adb-toggle.log`.
- Sends no USB or DUML frames; the goggles act as USB device, so switching
  modes (`(6,0x3A)` / `(7,0xAA)` frames) is performed from the host via
  `mods/host/usb_adb_toggle.py` (per-session, reverts on power cycle).

## Build & preload notes

- Uses `stdio` (`fopen`/`fprintf`) for marker logging only.
- `mod.json` marks `"default": false` (`"type": "tweak"`).

## Scope & status

- **Marker only:** performs no USB/DUML writes or persistent changes.
- **Host/device status:** `STATIC` (no standalone `test_host.sh`).
