# odji-vr-shim — G2/G3 VR pose bridge and G3 reference stack

[Display and mods index](README.md) · [G2 head tracking](../protocol/g2-headtracking.md) ·
[Discovery log](../FINDINGS_LOG.md)

## Scope and status

| Field | Value |
|---|---|
| Target | DJI Goggles 2 (`ZV900`, build `10.00.81.84`) live; Goggles 3 (`ZV902`) reference/protocol adapter |
| Date | 2026-12-20 |
| Method | **LIVE** root G2 helper + host bridge over ADB/UDP; **HOST** unit and end-to-end tests; **STATIC/EXTERNAL** review of local tinkerglass/`eyepiece-pc` reference clones |
| Repository | `/home/lenny/Projekt/odji-vr-shim` (local MIT git repo, initial commit `e40013a`; no remote configured yet) |
| Status | ✅ G2 live 200 Hz OpenTrack UDP path; ✅ G3/OpenTrack UDP adapter host-tested; ⚠️ G3 hardware not driven by this test; video path separate |

## What was built

A new clean-room MIT repository, **odji-vr-shim** (commit `93afa3a` after
adding the offline decoder/live diagnostic/capture tools), provides one
host-side pose bridge for both headsets while keeping the device-specific
acquisition paths separate:

```text
G2: M7 GFLY log -> gfly_shim (root, 200 Hz) --TCP Q lines--> odji-vr-shim --+
G3: tinkerglass/eyepiece-pc --OpenTrack UDP----------------> odji-vr-shim --+--> OpenTrack UDP
                                                                             (4242 game / 4243 Monado)
```

- **Host bridge** (`odji_vr_shim`): stdlib-only Python CLI with:
  - `g2` input: TCP line stream from the G2 helper, Hamilton quaternion
    recentering `q_rel = conjugate(q_ref) * q_current`, ZYX yaw/pitch/roll,
    optional sign inversion (`--invert-yaw/pitch/roll`), `SIGUSR1` recenter.
  - `g3` / `udp` input: OpenTrack "UDP over network" packet input (six
    little-endian float64 `x, y, z, yaw, pitch, roll`) with optional Euler
    recentering.
  - Shared output: the same six-double OpenTrack UDP packet, positions zero,
    degrees with `+yaw` right / `+pitch` up / `+roll` right ear down; default
    `127.0.0.1:4242`, or `4243` to feed external `eyepiece-xr` into Monado.
- **G2 device helpers** (`device/g2/`): `gfly_shim.c` is the root userspace
  tailer of `/blackbox/gls_flyctrl/GFLY*.DAT`, decoding `0x4A4D` records and
  serving localhost TCP pose lines; `gfly_live.c` is a standalone diagnostic
  printer for one GFLY file. Optional `gfly_keepalive.sh` restarts
  `dji_glasses` every ~40 s to keep M7/ICC alive past the 300 s auto-disable.
  `build.sh` builds both helpers.
- **Offline GFLY decoder and capture tools** (`odji_vr_shim.gfly`, CLI
  `--csv`/`--print-rate`): record/print live pose and decode GFLY logs offline
  (`summary`/`last`/`text`), used for the 25 s roll capture (`/tmp` CSV) and
  smoke-tested live at 400 packets in 2.01 s with 401 CSV lines.

## Live verification

- G2 (`ZV900`, build `10.00.81.84`) root ADB transport `4`: pushed
  `device/g2/out/gfly_shim`, forwarded TCP 39531, ran
  `python3 -m odji_vr_shim g2 --duration 5 --verbose`.
  The bridge delivered **1,000 OpenTrack UDP packets in 5.00 s (200.0 Hz)**;
  first recentered pose `(0, 0, 0)`, positions stayed zero, final stationary
  pose `yaw=-0.006, pitch=0.000, roll=0.031`.
- G3/OpenTrack UDP CLI path: five synthetic OpenTrack UDP packets were
  forwarded unchanged (`yaw=12.50, pitch=-3.25, roll=4.75`). The physical G3
  connected to the bench was not modified or driven at that time.
- Offline suite: **15/15 tests pass**, covering quaternion/Euler math,
  recentering/signs, G2 line parsing, OpenTrack packet codec, fake-G2 TCP to
  UDP, G3/UDP to UDP end-to-end loops, CSV/print capture and the offline GFLY
  decoder.
- AArch64/bionic builds of both `device/g2/gfly_shim.c` and
  `device/g2/gfly_live.c` with NDK r27c passed; top-level `./build.sh` builds
  both and runs the tests.

## G3 VR shim landscape (reference review)

Local clones under `references/repos` (in the main OpenDJI workspace) show:

- **tinkerglass** (`grom-labs`/`tinkerglass-org`, AGPL-3.0-or-later) is the
  Goggles 3 mod platform. Its `core.hub` IMU provider sends DUSS
  **`0x15/0x31`** start `{01 00 00 00 00}` from `test:7` to `imu:2` and stop
  `{00 00 00 00 00}`; the MCU streams **`0x15/0x32`** (26 B:
  `f32 w,x,y,z; u32 t_us; u32 0; u16 rate`) at **100 Hz** via
  `dji_media_server` to `test:3`, held by the helper. No drone is needed.
  It keeps the stream off unless a subscriber exists and handles crash/stop
  recovery via markers (`device/core/hub/{mcu_duss.c,imu.c,duss.h}`).
- **eyepiece-pc** (AGPL-3.0-or-later) is the G3 PC display + head-tracking
  host: it receives pose from the G3 bridge and sends OpenTrack UDP six doubles
  to `127.0.0.1:4242`; `--head-tracking --opentrack 127.0.0.1:4243` feeds
  `eyepiece-xr` (OpenXR/Monado remote driver, experimental). It includes PC
  video capture/encode, USB/ADB transport and a web UI.
- **Shramko Goggles Link** (AGPL-3.0-or-later) uses the eyepiece-pc lineage
  for G3 head tracking; G2/Integra are video-only/experimental with no head
  tracking. G2 video projects (`Ammaar-Alam/goggles-bridge`,
  `Lrnoxium/ray-goggles-stream`, `jakub-nev/dji-goggles2-usb-stream`,
  GPLv3) use stock Virtual Flight over USB `MI04` and do not provide head
  tracking.

**Portability verdict:** G3 device-side code cannot be copied directly to G2:
G2 binaries do not contain the `0x15/0x31`/`0x15/0x32` path or
`media_service` route `192 -> imu:2`, and G2 orientation is acquired from the
root-only GFLY blackbox log at 200 Hz. The reusable layer is the host pose/VR
protocol: OpenTrack UDP, recentering/axis conventions, and OpenXR through
Monado. AGPL-3.0 code from tinkerglass/eyepiece is not copied into the MIT
odji-vr-shim; integration is by network wire format.

## Limitations and next checks

- G3 support in odji-vr-shim is currently a UDP adapter for the existing
  eyepiece-pc bridge, not a bundled G3 device implementation; live G3
  validation with `eyepiece-pc --head-tracking --opentrack` is still open.
- G2 requires root ADB for `/blackbox/gls_flyctrl`; the ~300 s M7 auto-disable
  needs the service-restart keepalive or a lighter policy fix. UI/display
  impact of the keepalive is not visually assessed.
- Physical axis mapping/signs and long-term drift are not calibrated per
  headset yet; `--invert-*` flags are provided for bench calibration.
- G2/G3 video injection is a separate pipeline (G3 eyepiece-pc/tinkerglass;
  G2 stock Virtual Flight/USB or Eimead's experiments) and is not part of this
  pose shim; the root diagnostic G2 USB composition currently exposes only
  `uvc,adb`, not `MI04`.
- The new repo has no remote/push yet; it is a local git repository under
  `/home/lenny/Projekt/odji-vr-shim`.
