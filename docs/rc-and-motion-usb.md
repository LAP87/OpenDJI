# Controllers on USB, and what the radio can add

Two scripts for an evening with the RC 2, an RM-series controller and the RC
Motion 3 attached to a Linux box, plus the goggles for the radio half.

```sh
python3 -m venv ~/venvs/dji-rc && ~/venvs/dji-rc/bin/pip install pyusb
PY=~/venvs/dji-rc/bin/python

$PY tools/controllers/rc_usb_probe.py list              # descriptors, no I/O
$PY tools/controllers/rc_usb_probe.py duml --wait 1.2   # handshake + versions
$PY tools/controllers/rc_usb_probe.py listen 20 --out rc2.jsonl
$PY tools/controllers/rc_usb_probe.py raw 30 --out motion3.bin
```

## What each controller should look like

| Device | USB ID | Interfaces | What the vendor interface carries |
|---|---|---|---|
| RC 2 (`rc331`, QCS5430) | `2ca3:1021` | IF0 vendor bulk (subclass `0x43`), IF1 MTP, IF2 ADB stays offline | DUML: heartbeats `00/81`, `00/82`; `00/00`, `00/01`, `00/09`, `00/42` answer `0x01` |
| RM-series smart controller | `2ca3:1023` | vendor bulk, EP `0x02`/`0x83` | DUML carrying stick positions |
| RC Motion 3 | `2ca3:1021` | IF0 vendor bulk `0x43/0x01`, EP `0x01`/`0x81` maxpkt 64; IF1 has **no endpoints** | DUML from module `0x06` (`rc3221`): heartbeats `00/81`+`00/82` (64 B, name string), status `06/1e` (6 B, `280a00006401`), stick poll `06/f5` (see below) |
| Goggles (stock) | `2ca3:0020` | RNDIS + mass storage + DUML + ACM when rooted | DUML to `0x1C`/`0xBC` |

`duml` sends from `0x0A` (PC) to `0x0D` (RC). A single `0x01` byte back is the
"not authorised" answer, not a failure — the interface still answers, which is
what `dji-rc-joystick` exploits to read sticks without root.

## Motion 3

Live-probed 2026-12-16 over USB (plugged, powered on, no aircraft linked).
It speaks plain DUML on IF0 from sender module `0x06` to the PC (`0x0A`), no
handshake needed — `get-version` (`00/01`, cmd_type `0x40`) answers
immediately with the module name `rc3221`.

Always-on traffic (unprompted, ~1 Hz each):

- `00/81` and `00/82` heartbeats, 64 B payloads containing `rc3221`.
- `06/1e` status, 6 B: `28 0a 00 00 64 01` (last byte flips 00/01 across
  power cycles; constant while awake).

Answered polls (cmd_type `0x40`, cmd_set `0x06`), all read-only:

| cmd_id | rate | payload | notes |
|---|---|---|---|
| `0xf5` | ~35 Hz | 7 B: status byte (`0x00`) + three uint16 LE | idle ≈ 1674 / 1666 / 1692, ±4 noise; see open question below |
| `0x40` | ~30 Hz | 5 B: `00 01 xx 29 00` | byte 2 creeps `0x29`→`0x2e` over minutes — temperature or charge state |
| `0x05` (to `0x06`) | — | — | silent; `0x0d/0x05`, `0x03/0x05`, `0x00/0x05` also silent |

Open questions (measured, unresolved):

- In one scripted session, `f5` channel 0 dipped to 462 while the notes said
  "joystick left", and to 1547–1477 during "forward"/"back"; a controlled
  repeat with slow full deflections of the thumbstick produced **zero**
  movement on all three channels. Either the first session recorded a
  different input (the throttle lever?), the operator's timing was off, or
  channel 0 is not the thumbstick. Needs a rerun with one control at a time
  and a live min/max display.
- Trigger, shutter, FN button and the dial produced **no** frame-type change
  and no new payload bytes in any capture. Possibly they only report while
  linked to an aircraft, or they arrive as events on a poll we have not
  found. Do not brute-force write commands to find out — polls only.
- Device tilt (±45° on all axes) does not affect any `f5` value, so these
  are not IMU-derived.

Tooling: the scratchpad `motion_poll.py` (frame builder with the
`o-gs/dji-firmware-tools` CRC tables — **transcribing that 256-entry CRC16
table by hand is a trap, verify against the original**), plus
`motion_map.py` / `motion_tilt.py` / `motion_joy.py` phased test drivers.

### First capture protocol (kept for comparison work)

1. `raw 30 --out motion3_idle.bin` with the controller untouched.
2. `raw 30 --out motion3_move.bin` while moving it.
3. Compare with `cmp -l` or the byte-histogram in the JSONL timing file: a
   stream that changes with motion is the payload; a stream that does not is
   housekeeping.

If it enumerates with an ID not in the table, `list` still prints the full
descriptor tree, which is what identifies the interface worth dumping.

## Radio half

```sh
python3 sdr/rc_link_capture.py plan --freq 2440        # NF code arithmetic
python3 sdr/rc_link_capture.py snapshot                 # current RF/RXDFE regs
python3 sdr/rc_link_capture.py run --freq 2440 --bytes 0x100000
python3 sdr/rc_link_analyze.py artifacts/rc-link/capture.iq
```

`plan` is pure arithmetic from the L1C band table: band 1 is NF 1001–1200 at
2400.5–2599.5 MHz in 1 MHz steps, so 2440 MHz is NF 1041.

`snapshot` and `run` need a `die_probe` session that is already running; they
never flash, reboot or touch `/system`. They also do **not** switch frequency —
the register that selects band and NF on RXDFE is not verified, so every capture
is written with a JSON sidecar recording both the requested frequency and the
NF code, and marked `"applied": false`.

The analyser is the part that already works on any capture: DC removal,
spectrum peak, occupied bandwidth, burst count/length/duty, and a baud range
derived from the occupied bandwidth (`BW ≈ Rs·(1+h)`, h in 0.25–0.6). On a
synthetic 2.048 MBd GFSK signal with h = 0.3 it reports 2.64 MHz occupied and
1.65–2.11 MBd, which brackets the truth.

## Why the radio half matters

USB gives identity, versions, settings traffic and — on the RM-series — stick
positions. It never gives the air protocol: hopping, GFSK framing and timing
between controller and aircraft. That only exists on the air, and the goggles
are the one device in this repository that can receive band 1 at 1 MHz
granularity.

## Underlag

- `whitelewi1-ctrl/dji-rc2-research` — RC 2 descriptors, DUML replies, WiFi ports 8901/8902/40007/40009, Assistant firmware cache (`IM*H`, `PRAK`).
- `gregszero/dji-rc-joystick` — RM-series vendor bulk EP `0x02`/`0x83`, sticks over DUML, `uinput`.
- `o-gs/dji-firmware-tools` — DUML framing and CRCs (the same code this repo's `tools/duml` derives from).
- `samuelsadok/dji_protocol`, `sworrl/GlassFalcon` — DUML framing background, per-airframe opcodes.

