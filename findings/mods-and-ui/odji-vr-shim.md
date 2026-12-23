# odji-vr-shim — G2/G3 VR pose bridge and G3 reference stack

[Display and mods index](README.md) · [G2 head tracking](../protocol/g2-headtracking.md) ·
[Discovery log](../FINDINGS_LOG.md)

## Scope and status

| Field | Value |
|---|---|
| Target | DJI Goggles 2 (`ZV900`, build `10.00.81.84`) live; Goggles 3 (`ZV902`, build `10.00.67.17`) live PC Display video + pose (2026-12-23, owner-approved tinkerglass deploy); Android phone live video POCs |
| Date | 2026-12-20 to 2026-12-24 |
| Method | **LIVE** root G2 helper + host bridge over ADB/UDP, keepalive and pose/drift characterization; **HOST** unit/end-to-end tests + real `eyepiece-pc`/`eyepiece-xr` with a fake G3 bridge; **STATIC/EXTERNAL** review of tinkerglass/`eyepiece-pc`, G2 USB video/composition and DUSS closure |
| Repository | https://github.com/LAP87/odji-vr-shim — public MIT repo, branch `main`; commits `e40013a` (initial), `93afa3a` (tools), `1aae1bf` (live capture smoke), `aff9cf2` (keepalive/recenter/calibration/video codec), `839f34c` (rootless blackbox file helpers), `90875d4` (optional G2 tick pacing) and `287154c` (body-frame recenter default after physical calibration) |
| Status | ✅ G2 live 200 Hz OpenTrack UDP path, 330 s held-ref run, real 300 s timer crossing (extra ref, usage 2->1), optional tick-paced output and physical axis/sign calibration; ✅ G3 live PC Display H.264 video + 100 Hz pose with real `eyepiece-pc 0.4.0` and tinkerglass 0.4.0; ✅ PC->phone MJPEG live + phone->G2 MediaCodec/DUML encoder; ⚠️ G2 live video injection and rootless G2 acquisition not done |

## What was built

The video POC additions (phone MJPEG display, G2 Virtual Flight host sender,
phone->G2 MediaCodec/DUML encoder and live G3 PC Display deployment) are
documented separately in [PC video input POCs](video-input-poc.md)
(`odji-vr-shim` branch `research/video-input`, commit `2298f73`).

A new clean-room MIT repository, **odji-vr-shim** (public at
https://github.com/LAP87/odji-vr-shim, branch `main`), provides one host-side
pose bridge for both headsets while keeping the device-specific acquisition
paths separate:

```text
G2: M7 GFLY log -> gfly_shim (root, 200 Hz) --TCP Q lines--> odji-vr-shim --+
G3: tinkerglass/eyepiece-pc --OpenTrack UDP----------------> odji-vr-shim --+--> OpenTrack UDP
                                                                             (4242 game / 4243 Monado)
```

- **Host bridge** (`odji_vr_shim`): stdlib-only Python CLI with:
  - `g2` input: TCP line stream from the G2 helper, Hamilton quaternion
    recentering (default body-frame `q_rel = conjugate(q_ref) * q_current`,
    `--recenter-frame world` for `q_current * conjugate(q_ref)`), ZYX
    yaw/pitch/roll, optional sign inversion (`--invert-yaw/pitch/roll`),
    `SIGUSR1` recenter. Body-frame recenter keeps head-relative yaw/pitch/roll
    independent of reference yaw; the world-frame option mixes pitch/roll when
    reference yaw is non-zero. Optional `--tick-paced --jitter-ms MS` schedules
    output on the 3.84 MHz device-tick timeline to smooth bursty ADB arrivals
    (adds jitter-buffer latency).
  - `g3` / `udp` input: OpenTrack "UDP over network" packet input (six
    little-endian float64 `x, y, z, yaw, pitch, roll`) with optional Euler
    recentering.
  - Shared output: the same six-double OpenTrack UDP packet, positions zero,
    degrees with `+yaw` right / `+pitch` up / `+roll` right ear down; default
    `127.0.0.1:4242`, or `4243` to feed external `eyepiece-xr` into Monado.
- **G2 device helpers** (`device/g2/`): `gfly_shim.c` is the root userspace
  tailer of `/blackbox/gls_flyctrl/GFLY*.DAT`, decoding `0x4A4D` records and
  serving localhost TCP pose lines; `gfly_live.c` is a standalone diagnostic
  printer for one GFLY file. `gfly_keepalive.sh` now holds a single `fg_pm`
  runtime-PM reference (`power/control=on`/`auto`) instead of restarting
  `dji_glasses`; the old restart loop is fallback-only because it tears down
  UI/display and leaks refs. `build.sh` builds both helpers.
- **Offline GFLY decoder and capture tools** (`odji_vr_shim.gfly`, CLI
  `--csv`/`--print-rate`): record/print live pose and decode GFLY logs offline
  (`summary`/`last`/`text`), used for the 25 s roll capture (`/tmp` CSV) and
  smoke-tested live at 400 packets in 2.01 s with 401 CSV lines.
- **Axis calibration and G2 video protocol:** `odji_vr_shim.axis_calibrate`
  prompts for physical yaw/pitch/roll holds over the G2 Q-line stream and
  reports gravity/delta signs (human bench task still required). Clean-room
  `odji_vr_shim.g2_vf` implements G2 Virtual Flight DUML v1 framing/CRC,
  handshake and `0b/53` video fragmentation (offline codec only; no USB
  transport/sender yet). `odji_vr_shim.g2_file` adds rootless-survey helpers
  for the stock MI04 blackbox `0x00/0x2A` file server (request builder,
  path-filter model, LOGH classifier, PC ack frames).

## Live verification

- G2 (`ZV900`, build `10.00.81.84`) root ADB: pushed
  `device/g2/out/gfly_shim`, forwarded TCP 39531, ran
  `python3 -m odji_vr_shim g2 --duration 5 --verbose`.
  The bridge delivered **1,000 OpenTrack UDP packets in 5.00 s (200.0 Hz)**;
  first recentered pose `(0, 0, 0)`, positions stayed zero, final stationary
  pose `yaw=-0.006, pitch=0.000, roll=0.031`.
- G2 characterization: 20 s bridge capture gave 3,999 samples (19.983 s,
  199.9 Hz); 15 s direct Q-line capture gave **199.9998 Hz** device ticks,
  quaternion norm `0.99999906..1.00000095`, gravity error mean 0.053°/max
  0.164°, raw stationary drift 0.841°/15 s, and host arrival bursts up to
  46.6 ms (mean 5.0 ms, p99 19.3 ms). A 330 s held-reference run gave 66,001
  samples / 199.9998 Hz, no tick gap >6 ms, raw drift 2.594° (~0.47°/min yaw),
  and `runtime_usage=2` / ICC OPEN throughout.
- G2 M7 keepalive root cause: `fg_pm` runtime-PM reference counting;
  `dji_glasses` drops its reference at ~300 s. `power/control=on` holds one
  extra ref with no service restart; the old restart loop leaked one ref per
  SIGKILL and tore down VOP/input for ~1.1–1.5 s each cycle. 2026-12-21 real
  300 s timer crossing with one extra reference: usage 2->1 at uptime
  580–584 s while status stayed active, ICC stayed OPEN, `GFLY048.DAT` kept
  growing and a 95 s bridge capture delivered 19,001 samples (199.993 Hz, no
  host gap >47.2 ms).
- **Physical axis/sign calibration (G2, 2026-12-23):** 85 s live capture
  (16,966 samples, 200.03 Hz, unit quaternions) at ~70° reference yaw measured
  body-frame deltas **yaw +56.8°** (turn right), **pitch +38.1°** (look up) and
  **roll +27.2°** (right ear down); signs matched OpenTrack, no `--invert-*`
  needed. The same data showed world-frame recenter mixes pure look-up into
  yaw/roll at non-zero reference yaw (world delta yaw -7.9°, pitch +15.4°,
  roll -35.2°), so default recenter was corrected back to body frame in
  `287154c`.
- **Tick pacing live test (G2, 18 s per mode, 2026-12-21):** raw interval stdev
  5.54 ms / p99 18.58 ms / max 25.70 ms / 31 gaps >20 ms; `--tick-paced
  --jitter-ms 60`: stdev 0.606 ms / p99 5.14 ms / max 37.87 ms / 1 gap >20 ms;
  `--jitter-ms 100`: stdev 0.332 ms / p99 5.14 ms / max 18.36 ms / 0 gaps
  >20 ms, all ~200.0 Hz. Repo commit `90875d4`.
- G3/OpenTrack UDP CLI path: five synthetic OpenTrack UDP packets were
  forwarded unchanged (`yaw=12.50, pitch=-3.25, roll=4.75`). The G3 was later
  (2026-12-23, owner-approved) deployed with tinkerglass 0.4.0 + PC Display and
  live-verified with real `eyepiece-pc 0.4.0` video and 100 Hz pose; see
  [PC video input POCs](video-input-poc.md#3-pc---g3-pc-display-live-video--pose).
- **G3 host loop:** clean-room fake protocol-v4 bridge drove real
  `eyepiece-pc 0.4.0` over TCP (`--host`, no G3 access) → shim → OpenTrack UDP:
  **503 poses in 5.020 s (100.0 Hz)**, positions zero, exact pass-through
  `(10,-5,2.5)`→`(-12.5,7.25,-3.75)`, 503 UDP packets/CSV rows; recenter,
  `--invert-*` and `SIGUSR1` worked. Shim → `eyepiece-xr` → fake Monado TCP
  produced 10 valid 376-byte `mndrmt3\0` packets (yaw 90° → center quaternion
  `(0,-0.707107,0,0.707107)`, position `(0,1.6,0)`).
- Offline suite: **30/30 tests pass**, covering quaternion/Euler math,
  recentering frames/signs, G2 line parsing, OpenTrack packet codec, fake-G2
  TCP→UDP, G3/UDP→UDP loops, CSV/print capture, GFLY decoder,
  axis-calibration math, the G2 Virtual Flight protocol codec, the G2
  blackbox rootless file helpers and the tick pacer.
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

## G3 stock state and video + head-tracking integration (2026-12-20)

See also the G3 reference review above. Read-only G3 inspection and the
simultaneous video/pose analysis found:

- **G3 bench state:** `G3SDADB` is stock `10.00.67.17` (tinkerglass matrix
  `01.00.1600`), Android 9 userdebug, root shell/SELinux permissive, USB
  composition `adb` only (`2ca3:0020` single ADB interface; no `ff/54/02`
  control or `ff/54/03` video). No tinkerglass runtime/hub/PC Display bridge is
  installed or running; `/vendor/tinkerglass` is absent and `/data/tinkerglass`
  is stale Dec 9–10 state. `eyepiece-pc 0.4.0` requires tinkerglass USB mode or
  a running test bridge; its read-only probe failed before opening the device
  (*"not in tinkerglass USB mode"*). Deploying tinkerglass would write
  `/vendor/tinkerglass` (or mount tmpfs), write `/data/tinkerglass`, stop/start
  stock `dji_glasses` under `tgd`, and switch USB mode (ADB drops ~3 s); its
  safety notes warn of brick risk on `/vendor` corruption. This was not done
  on the shared G3 without explicit owner approval.
- **G3 video + pose already share one protocol:** tinkerglass PC Display
  (`pcdisplay_bridge`) + `eyepiece-pc` carry H.264 AUs and 100 Hz pose on
  protocol-v4 over USB `ff/54/03`; `eyepiece-pc --head-tracking --opentrack
  127.0.0.1:4250` can feed `odji-vr-shim g3` for unified recentering/signs,
  outputting 4242 for games or 4243 to external `eyepiece-xr`/Monado. The
  host loop is verified above; real G3 hub/pose remains blocked on deployment.
- **G2 diagnostic USB limitation:** the rooted diagnostic composition
  `2ca3:0021` maps `sys.usb.config=uvc,bulk,adb` to actual config `uvc,adb`,
  linking only `uvc.usb0` and `ffs.adb`; there is **no MI04 and no RNDIS**.
  UVC is an outbound MJPEG 1080p camera gadget (`OMX.dji.video_writer.uvc` /
  `duss_hal_uvc_xfer`) for GUI debug capture to a PC, not a PC-to-goggles
  display sink.
- **G2 stock MI04 + ADB composition exists in init:** `init.e3t.usb.rc`
  defines `rndis,mass_storage,bulk,acm,adb` linking stock interfaces 0–7 (MI04
  at interface 4 `ff/43/01`, bulk OUT `0x04`/IN `0x85`) plus ADB at 8. Switching
  from `uvc,adb` requires root/permissive `sys.usb.config` writes, drops
  ADB/enumeration briefly, leaves `idProduct=0x0021` unless rewritten (`0x0020`
  is stock), and must survive the `dji_sys` AC103 USB state machine and
  FunctionFS `bulk4` health. It is untested on the bench.
- **G2 Virtual Flight wire protocol (clean-room):** DUML v1 PC host `0x2a` to
  goggles `0x1c`/`0x3c`; heartbeat `00/00` payload `000020000000` every
  500 ms, identity `00/ff`, simulator mode `0b/1a` payload `01010000` (stock
  screen must be on More → DJI Virtual Flight), video `0b/53` = 32-byte
  metadata + ≤978 AU bytes per V1 packet, frame cap **56,000 B**
  (1080p60/24 Mbps safe; oversized frames have blacked out the display until
  power-cycle). Stock video is monoscopic; FOV ~51° diagonal per eye.
  Reference projects are GPLv3/AGPL and were used as protocol facts only;
  `odji_vr_shim.g2_vf` is the clean-room offline codec.
- **G2 video blockers/alternatives:** the verified single-ref keepalive avoids
  UI restarts and is promising for Virtual Flight coexistence, but live MI04
  video + GFLY + keepalive is untested, and Virtual Flight itself may change
  the M7/scene timer. A device-side G2 H.264 receiver/renderer over ADB/TCP is
  feasible in principle (vc8000d `/dev/vdec0`, `iv_renderer.yuv.overlay` /
  `liveview`, `zv90x_simulator_pipe.json`, MIT `pc-display`/`pc_omx`, and
  `mod_g2_video0` plane hook), but needs display ownership/arbitration, pacing,
  keepalive interaction and latency work. External Eimead reports 1080p60/
  24 Mbps over RNDIS `192.168.60.2`; exact descriptors/protocol/display sink/
  keepalive/source are still unconfirmed. A 2026-12-20 external preliminary
  MSFS test reported simultaneous PC video + tracking working: 113.83 Hz
  effective tracking, median 8.21 ms tracking RTT, max 35.39 ms gap, 23.18 FPS
  video, 37.50 ms median decode, 899/899 accepted renders and no black bands,
  with reported latency/stutter; sanitized captures and transport/display
  details were requested.

## Limitations and next checks

- G3 support in odji-vr-shim is a UDP adapter for the existing eyepiece-pc
  bridge, not a bundled G3 device implementation. The host loop with real
  `eyepiece-pc`/`eyepiece-xr` passed, but actual G3 MCU pose/rate/signs require
  an approved tinkerglass deployment on the G3.
- G2 requires root ADB for `/blackbox/gls_flyctrl`; rootless acquisition is
  still unsolved. The offline survey found the stock-MI04 generic DUSS
  `0x00/0x2A` file server, but production path filtering + LOGH encryption
  block plaintext GFLY export, the transport is untested normal DUSS mode, and
  export is snapshot-only (no tail). Do not remove `/data/enable_uvc` on the
  bench G2 to return to stock mode; a read-only stock-MI04 bench test remains.
  The single-ref `fg_pm` keepalive works over 330 s and a real 300 s timer
  crossing with one extra reference was observed (usage 2->1, ICC OPEN, GFLY
  continuous); visual UI assessment, an exclusive controlled crossing and
  Virtual Flight coexistence remain.
- Physical axis/sign calibration was verified on 2026-12-23 with
  `axis_calibrate.py` (positive yaw right, pitch up, roll right ear down,
  no inversion); per-unit sign checks are still advisable on other headsets.
  Stationary drift was ~0.5°/min yaw on the tilted bench unit and raw host
  arrival is bursty (up to ~47 ms without extra ADB load), mitigated by
  optional `--tick-paced` (adds jitter-buffer latency). Motion-to-photon
  latency against an external reference is unmeasured.
- G2 live video injection (stock MI04 composition switch or device-side
  receiver) is not implemented/tested; the offline protocol codec is included.
  G2/G3 simultaneous video + pose remains the main hardware follow-up; for G3
  the existing PC Display stream already carries both.
- The internal DUSS `0x15/0x02` path is closed/scoped as an FC/UAV-gated
  aircraft-gimbal command, not a VR pose stream; see
  [G2 head tracking](../protocol/g2-headtracking.md).
