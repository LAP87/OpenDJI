# neo2-rc-spoof (Gate 0/1 scaffold)

Goal: rooted DJI goggles accept a Jumper Bumblebee ELRS radio over USB-C HID,
spoof FPV Remote Controller 3 identity and inject Manual/Acro sticks into the
goggle RC pipeline — no hardware modification, no real RC3.

## Current state

- **Gate 0 done (host):**
  - `tools/controllers/bumblebee_hid.py` + tests: `getevent` parser, CH1-4
    normalization, SB (CH6) N/S/M debounce, SF (CH5) ARM, button mapping.
  - `rc_core.c` / `test_rc_core.c`: pure C core + 13-byte DUSS `0x01/0x02`
    payload encoder (W2 golden neutral bytes match) and ARM/failsafe FSM.
- **Gate 1 scaffold + B1/air code:** scans `/dev/input/event0..31` for a device
  name containing `Bumblebee`, reads evdev, maps state and logs. With
  `/data/local/tmp/odji/neo2-rc-spoof-spoof` present it interposes
  `RCProductTypeManager::getRCType` (6), `isRCTypeValid` (1),
  `isStandardController` (0), `RCConnectionHandler::getRcLinkStatus` (1),
  `GfskManager::getGfskState` (4), forces `updateRCInfo(6)`, and sends the
  13-byte DUSS `0x01/0x02` payload to **host `0x0e00`** (Sparrow2/vt_gnd:0
  `HIGH_TRA` O4 injector) via the GimbalManager DUSS client in `dji_glasses`.
  `payload[12]` bits 2..3 encode flight mode: `1`=Manual, `2`=Normal,
  `3`=Sport (live-verified 2026-12-27; Manual requires FC
  `fswitch_selection_2_0=0x00`, which the goggle Custom Mode = Manual path
  writes). `rc-kill` disables spoof and sends one neutral frame. **Air path and patched mod live-verified on N3 with Bumblebee HID (2026-12-27);
  single `dji_glasses` instance required. See findings/controllers/neo2-rc-spoof-live.md §6.**

## Controls (verified live on Alioth, 2026-12-24)

- `ABS_X` roll / CH1, `ABS_Y` pitch / CH2, `ABS_Z` throttle / CH3,
  `ABS_RX` yaw / CH4 (raw 0..2048, center 1024).
- `ABS_RY` CH5 = SF latching switch = ARM (0/2048; rising edge + throttle low).
- `ABS_RZ` CH6 = SB 3-way = NORMAL(0) / SPORT(1024) / MANUAL(2048).
- Buttons = CH9..CH32.

## Run / stop

- Host tests: `sh test_host.sh`
- Build (Docker opendji-mods-builder or NDK): `sh build.sh`
- Kill file: `/data/local/tmp/odji/rc-kill` (observer sets failsafe/neutral).
- Logs: `/data/local/tmp/odji/neo2-rc-spoof.log`, `.state`

Safety: no auto-arm, ARM requires SF rising edge with throttle low, failsafe
neutral on HID link loss/unplug (`fd` error/ENODEV/poll error) or `rc-kill`;
idle/held sticks do not time out (evdev only emits on value changes), physical
props off for all bench gates.
