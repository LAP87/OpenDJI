# RC Motion 3 over USB: DUML mapping

Device: RC Motion 3, USB ID `2ca3:1021`, serial `123456789FEDCBA`,
bcdDevice `0x0404`, firmware module name `rc3221`.
Date: 2026-12-16. Method: pyusb host-side capture on a Linux box, device
plugged and powered on, **no aircraft or goggles linked**. Evidence label:
**LIVE** for everything below unless stated otherwise. Raw captures are
session artifacts (timestamped JSONL of complete DUML frames, ~2,400–4,400
frames per run); the poller is `tools/controllers/motion3_poll.py`.

## USB composition

- IF0: vendor bulk, class `ff/0x43/0x01`, EP OUT `0x01` / EP IN `0x81`,
  maxpacket 64 — the only interface with endpoints.
- IF1: same class but **no endpoints**; the RM-series (`2ca3:1023`) pattern
  of reading sticks from IF1 does not transfer.

## DUML behaviour

The device talks plain DUML from sender module `0x06` to the PC (`0x0A`)
with no handshake, login or root requirement. `get-version`
(`00/01`, cmd_type `0x40`) answers immediately with the module name
`rc3221` in the payload.

Unprompted traffic, roughly 1 Hz per type:

| Frame | Payload | Notes |
|---|---|---|
| `00/81` + `00/82` heartbeats | 64 B | contains the ASCII string `rc3221` |
| `06/1e` status | 6 B: `28 0a 00 00 64 01` | last byte flipped 00→01 between power cycles; constant while awake |

Answered polls (cmd_type `0x40`, cmd_set `0x06`, all read-only queries):

| Target | Rate | Payload | Notes |
|---|---|---|---|
| `0x06/0xf5` | ~35 Hz | 7 B: status byte (`0x00`) + three uint16 LE | idle ≈ 1674 / 1666 / 1692, ±4 noise across all runs |
| `0x06/0x40` | ~30 Hz | 5 B: `00 01 xx 29 00` | byte 2 creeps `0x29`→`0x2e` over minutes — temperature or charge state; not identified |

Silent (no reply at all): `0x06/0x05`, `0x0d/0x05`, `0x03/0x05`, `0x00/0x05`,
and a read-only sweep of `0x06/0x10`–`0x70`.

## What the controls do on the wire — open

Controlled sessions operated one control at a time on a fixed schedule:

- **Thumbstick:** in one session, `f5` channel 0 dipped from ~1674 to 462
  during the "joystick left" window and to 1553/1477 during "forward"/
  "back". A scripted repeat with slow, full deflections in all four
  directions produced **zero** movement on all three channels. The
  discrepancy is unresolved: either the first session recorded a different
  input (the throttle lever?), the operator's timing was off, or channel 0
  is not the thumbstick.
- **Device tilt** (±45° on all axes, fast rotation): does **not** affect any
  `f5` value, so these channels are not IMU-derived.
- **Trigger, shutter, FN, dial:** no frame-type change and no payload-byte
  change in any capture. Possibly reported only while linked to an
  aircraft, or via a command not yet found. Only read polls were used to
  search; blind write-command sweeps are out of scope (brick risk).

## Implementation notes

- The DUML CRC16 table has 256 entries; transcribing it from terminal
  scrollback introduced silent errors that produced invalid frames. Copy it
  programmatically and verify against the `o-gs/dji-firmware-tools`
  original before use.
- `motion3_poll.py` embeds the verified CRC tables and builds
  `55 | tag | hdrcrc | sender | receiver | seq16 | cmd_type | cmd_set |
  cmd_id | payload | crc16le` frames; the header checksum uses seed `0x77`
  over the first 3 bytes, the frame checksum seed `0x3692`.

## External reference

- `gregszero/dji-rc-joystick` (RM-series, `2ca3:1023`): DUML over vendor
  bulk, stick poll candidates on cmd_set `0x06`, uinput bridge — used as
  the model for the poll candidates tried here.
- `o-gs/dji-firmware-tools`: DUML framing and CRC routines.
- A third-party RC Motion bridge repository that documented `2ca3:1021`
  (`DJI_RC_Motion_Bridge`) was deleted from GitHub before this session;
  every claim above is from our own captures, not that source.
