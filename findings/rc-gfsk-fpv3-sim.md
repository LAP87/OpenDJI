# FPV3 GFSK RC link: S13 stick frame, SBUS channel map, mode-3 unlock, and an nRF52840 RC simulator

**Status:** live-verified end-to-end on Goggles 3 (`ZV902`, firmware `01.00.1600`) + Avata 2
(`wa520`, stick mode 3) and + O3 air unit (stick mode 4) with a custom nRF52840 2.4 GHz GFSK
transmitter (Seeed XIAO nRF52840) that replaces the stock RC. Updated 2026-12-30 with the O3
16-channel SBUS map, S11/S12 fields, mode-4 wheel alignment, CRSF-loss failsafe and enclosure.
A 2026-12-31 review follow-up adds reproducible host tests under `tools/rc-gfsk-fpv3-sim/tests/`
and clarifies the S7 probe bit and the mode-3 C1 evidence.

**Scope & method.** Owned hardware, bench setup (props removed or restrained for anything that can spin
the motors). Every value below was observed either in the goggles' own logcat/OSD fields while the
simulator was the active RC, in the simulator's serial telemetry, or on the Betaflight receiver page
(O3 SBUS). The RC side was built by black-box observation of the air frames and the goggles'
reactions. No vendor firmware, binary or extracted string is included. Unless stated otherwise the
2026-12-30 live work used Goggles 3 `01.00.1600` + O3; the Avata 2 was used for the earlier mode-3
work.

## Summary

- The goggles-to-RC 2.4 GHz GFSK link uses a short handshake followed by 10-byte polls; the RC answers
  with a 21-byte `ver1` reply (plus optional attached blocks).
- The stick/button state travels in a 13-byte **S13** block carried inside the `ver1` reply.
- `S13[9]` selects the **stick mode**: `0x0c` for Avata 2 (mode 3: axes 364..1024..1684),
  `0x12` for O3/O4 (mode 4: axes 192..992..1792).
- `S12` bits 2-3 carry the 3-position mode switch: `0x00` -> `fc_mode 31` (S), `0x04` -> `fc_mode 0` (M),
  `0x08` -> `fc_mode 6` (N). Mode 3 swaps mid/high at the input; mode 4 does not.
- The goggles' 10-byte poll `payload[2]` identifies the connected video unit (`0x33` Avata 2,
  `0x58` O3), so the simulator can pick the stick mode automatically.
- Two unlock gestures were found on Avata 2. N (`fc_mode 6`): **inner-eight** (roll min, pitch min,
  throttle min, yaw max). M (`fc_mode 0`): **throttle low + C2 down**.
- The `0x0605` rc-param stream (emitted while the goggles' stick-calibration page is open) uses the
  "calibration" scale 364..1024..1684 in both modes: mode 3 reports the S13 axis values as they are,
  mode 4 rescales them by 0.825.
- **O3 (mode 4) map (2026-12-30):** CH1..4 are the sticks; CH5 = `S12[3:2]`; CH6 = `S10[7:6]`;
  CH7..9 = the three 2-bit fields in `S10[5:0]`; CH10..13 = `S11[7:0]` (four 2-bit fields);
  CH14 = `S12[7:6]`; CH15 and CH16 stayed at 1500 for every tested source.
- The wheel (`channel_4`) is 364..1024..1684 in **both** modes (S7 `0x16..0x40..0x69`); it is a
  goggles-UI value, not an FC channel. See [§6](#6-s11s12-fields-wheel-alignment-and-probes-2026-12-30).
- A CRSF-loss timeout (default 500 ms) gates the `ver1` replies so the goggles drop the RC; it is
  host-tested, not yet live-verified against a CRSF source.

## 1. S13 (13-byte stick/button block)

| byte | content |
|---|---|
| 0 | `0x00` |
| 1..6 | little-endian 48-bit packing: four 11-bit axes + low 4 bits of the 11-bit wheel (`channel_4`) |
| 7 | bits 0..6 = wheel bits 48..54 = `(channel_4 >> 4) & 0x7F`; bit 7 is spare (default 0) |
| 8 | `S8` = `0x00` (default; reached only by the `9` probe) |
| 9 | `S9` = stick mode: `0x0c` = mode 3 (Avata 2), `0x12` = mode 4 (O3/O4) |
| 10 | `S10`: C2 in bits 7-6; mode 4 uses the low 6 bits for C1/start/pause (three 2-bit fields); mode 3 low 6 bits = 0 |
| 11 | `S11`: mode 3 C1 state (`0x0c` idle / `0x0d` single / `0x0e` double); mode 4 normally 0, four 2-bit fields on demand |
| 12 | `S12`: bits 2-3 = mode switch; bits 0/5 = shutter short/long; bits 4/7 = pause short/long in mode 3; bits 7-6 = FC CH14 in mode 4 |

Axis packing (bit offsets from byte 1): **Roll 0, Pitch 11, Throttle 22, Yaw 33**, wheel bits
44..54 (11 bits each). An 11-bit axis value is transferred as-is; the value range depends on the
stick mode:

| stick mode | axis range (min..centre..max) | notes |
|---|---|---|
| 3 (`0x0c`) | 364 .. 1024 .. 1684 | Avata 2 / wa520 |
| 4 (`0x12`) | 192 .. 992 .. 1792 | O3 (mode 4) / O4 path |
| wheel (`channel_4`) | 364 .. 1024 .. 1684 | both modes; S7 `0x16..0x40..0x69`; not an FC channel |

All-mid baseline in mode 4: `00 e0 03 1f f8 c0 07 40 00 12 55 00 04` (S7 = `0x40` = 1024,
S10 = `0x55`, S11 = 0, S12 = `0x04`).

`S12` bits 2-3 ("original mode value") -> `special_mode_channel` -> `fc_mode` (from goggles OSD):

| S12 bits 2-3 | S12 byte | special_mode_channel | fc_mode | position |
|---|---|---|---|---|
| 0 | `0x00` | 7 | 31 | S |
| 1 | `0x04` | 2 | 0 | M |
| 2 | `0x08` | 0 | 6 | N |

With the Avata 2 mode-3 input order the mid switch position produces `0x08` -> N (`fc_mode 6`);
with mode 4 the mid switch position produces `0x04` -> M (`fc_mode 0`). The physical labels on
the switch are not part of S13; the table maps the wire value to the goggles' mode.

**Mode-3 C1 evidence.** `S11 = 0x0c` (idle) and `0x0d` (single-click) are from a 2026-12-18
real RC3 mode-3 capture (the decoded S13 shows `S11 = 0x0d` at the single-click event). The
double-click value `0x0e` was added on 2026-12-28 and is covered only by firmware/host test
vectors; it is not confirmed by a real-RC capture or an Avata 2 test in the recorded evidence.

## 2. Auto stick mode from the poll

The goggles poll (10 bytes) carries a unit-dependent byte 2:

| poll byte 2 | meaning | simulator action |
|---|---|---|
| `0x33` | Avata 2 connected | mode 3 |
| `0x58` | O3 connected | mode 4 |
| `0xf2` | SDR down | hold current mode |

Switching after 20 consecutive identical polls (~50 ms). A mode change makes the goggles log
`stick mode changed` and re-establish the RC link; in testing the RC reconnected on its own.
This is an empirical correlation, not a documented contract. `3`/`4` select a mode manually and
disable the automatic selection until the next replug.

## 3. Unlock / motor state (Avata 2, mode 3)

The goggles' OSD exposes `fc_mode`, `MoterUp`/`Motor State Change`, `RelativeHeight`, `LandStatus`.
Both gestures below were exercised with Avata 2 / mode 3.

- **N (`fc_mode 6`) - inner-eight.** roll min, pitch min, throttle min, yaw max (11-bit
  `364, 364, 364, 1684`) held ~2 s: `Motor State Change 0 -> 1`, `fc_mode 6 -> 41 -> 10`.
  The **same gesture again** locks the motors (`1 -> 0`, `fc_mode 10 -> 6`). Returning the sticks to
  centre does **not** stop them.
- **M (`fc_mode 0`) - throttle low + C2 down.** throttle min (`364`) plus C2 down (`S10 = 0x80`):
  `Motor State Change 0 -> 1`. C2 back to mid (`0x40`) -> `1 -> 0`. C2 up (`0x00`) does nothing.
  In one such test the OSD `RelativeHeight` went 0 -> 1 -> 4 and `take off succeeded` appeared while
  the throttle was at minimum: **treat the M + C2 unlock as a take-off-capable path** (restrain the
  aircraft when testing).

## 4. Stick calibration stream (`0x0605`)

While the goggles' 「RC calibration」 page is open, the RC streams a 38-byte DUML block
(`0x0605`, `dji_rc_channel_params_push_t`): `u16 LE ch_a@0, ch_e@2, ch_t@4, ch_r@6, GYRO@8`, flags at
`0x0c`. The four channels use the same **364..1024..1684** scale the calibration page
displays (0%..50%..100%).

- mode 3: the S13 axes are already in that scale -> report the raw 11-bit value.
- mode 4: the S13 axes are 192..992..1792 -> rescale `1024 + (ax - 992) * 0.825`.

Verified on the calibration page: centre `1024` = 50%; extremes `364` = 0% and `1684` = 100%.

## 5. O3 (mode 4) 16-channel SBUS map

**Evidence: LIVE** — Goggles 3 `01.00.1600` + O3, stick mode 4, Betaflight receiver page
(2026-12-30). The FC decodes each 2-bit switch field as `00`→1000 µs, `01`→1500 µs, `10`→2000 µs.

| FC ch | use | S13 source | decode / note |
|---|---|---|---|
| CH1 | Roll | axis 0 | 1000..1500..2000 µs |
| CH2 | Pitch | axis 1 | analog |
| CH3 | Throttle | axis 2 | analog |
| CH4 | Yaw | axis 3 | analog |
| CH5 | AUX1 | `S12[3:2]` | 3-position switch; `00`→1000, `01`→1500, `10`→2000 |
| CH6 | AUX2 | `S10[7:6]` | 3-position switch; same decode |
| CH7 | AUX3 | `S10[1:0]` | 2-bit switch; `00`→1000, `01`→1500, `10`→2000 |
| CH8 | AUX4 | `S10[3:2]` | 2-bit switch; same decode |
| CH9 | AUX5 | `S10[5:4]` | 2-bit switch; same decode |
| CH10 | AUX6 | `S11[1:0]` | 2-bit switch; same decode; 1000 while S11 = 0 |
| CH11 | AUX7 | `S11[3:2]` | 2-bit switch; same decode |
| CH12 | AUX8 | `S11[5:4]` | 2-bit switch; same decode |
| CH13 | AUX9 | `S11[7:6]` | 2-bit switch; same decode |
| CH14 | AUX10 | `S12[7:6]` | `00`→1000, `01`→1500, `10`→2000, **`11`→1000** |
| CH15 | AUX11 | — | constant 1500 in all tests |
| CH16 | AUX12 | — | constant 1500 in all tests |

Not on the FC map: the wheel `channel_4` (goggles UI only), `S12` bits 0/5 (shutter events),
`S12` bits 4/1, `S7` bit 7, `S8` and the spare `S9` bits. The `11` decode was measured only
for `S12[7:6]`; the S10/S11 fields only receive `00`/`01`/`10` from their 3-position inputs.
Mode-4 `S12` bits 4/7 were never seen set in real mode-4 RC captures.

The simulator-side input mapping (which CRSF channel drives which S13 field) and the serial
commands for the `7`/`8`/`9` experiments are in
[`tools/rc-gfsk-fpv3-sim/CHANNEL-MAP.md`](../tools/rc-gfsk-fpv3-sim/CHANNEL-MAP.md).

## 6. S11/S12 fields, wheel alignment, and probes (2026-12-30)

**Evidence: LIVE** on the same Goggles 3 + O3 setup, Betaflight receiver page, unless noted;
probes driven through the serial console (`V`, `7`, `8`, `9`).

- **`S11[7:0]` = CH10..13, four 2-bit fields.** With the `7` experiment on and S11 = `0x66`
  (CH12..15 level 2/1/2/1 → fields 2/1/2/1), Betaflight CH10..13 changed from 1000 to
  2000/1500/2000/1500. Fields map `S11[1:0]`→CH10, `[3:2]`→CH11, `[5:4]`→CH12, `[7:6]`→CH13.
  With `7` off S11 is 0 and CH10..13 read 1000.
- **`S10[5:0]` is three 2-bit fields and supports a true low state.** With the `8` level mode
  on, CH7 = low, CH10 = mid, CH9 = high produced `S10 = 0x46`; Betaflight CH7..9 read
  2000/1500/1000. Thus `S10[1:0]`→CH7, `[3:2]`→CH8, `[5:4]`→CH9 and `00`→1000 (the previous
  toggle encoding only produced 01/10). Without `8`, mode 4 latches each field on the rising
  edge between 01 and 10.
- **`S12[7:6]` = CH14.** Driving the probe bits: `S12[7:6]=00`→1000, `01` (`940`)→1500,
  `10` (`980`)→2000, `11` (`9c0`)→1000. No dedicated CRSF channel input maps here yet.
- **Wheel alignment.** The mode-4 wheel now uses the same 364..1024..1684 scale as mode 3:
  at mid input S7 = `0x40` and `channel_4` = 1024; the goggles log `channel_4 value 1684->1024,
  percent: 100%->50%` while sweeping the wheel. The old mode-4 code used 192..1792 and produced
  S7 `0x3E` / 992 (47%).
- **No CH15/CH16 source found.** `S12` bit 4 (`0x10`), bit 1 (`0x02`), bit 0 (`0x01`),
  bit 5 (`0x20`), the combined `0x12` value, `S7` bit 7, `S8 = 0xFF`, `S9` bits 5..7 (`0xF2`),
  `S9` bit 0 (`0x13`) and wheel 100% all left CH15/CH16 at 1500. The probe was cleared with `90`
  and the baseline restored (`S11 = 0`, S12 mode bits unchanged).
- **One caveat on the `0x12` probe.** Setting `S12` bits 4 and 1 (`9` probe `912`) coincided with
  an O3 power loss in one run. The goggles log showed the O3 SDR link dropping (`get uav version
  failed fffffc16`, no live video); after power-cycling the O3, the RC returned automatically and
  re-applying the probe kept the link. That run is not evidence of a channel mapping.

The per-command details and bit layout are in the
[channel map](../tools/rc-gfsk-fpv3-sim/CHANNEL-MAP.md); the host test sources and vectors
(`S11 = 0x64`, `S10 = 0x55`/`0x46`, `9` bit mappings, mode-3 C1) are in
[`tools/rc-gfsk-fpv3-sim/tests/`](../tools/rc-gfsk-fpv3-sim/tests/README.md).

## 7. CRSF-loss failsafe

The simulator now tracks the last valid CRSF frame (`g_crsf_last_ok_us`) and gates its `ver1`
replies when the input goes quiet:

- default timeout **500 ms**; armed only after at least one valid CRSF frame has been seen;
- after the timeout, `ver1` replies stop, so the goggles drop the RC and the FC can enter failsafe;
- a fresh CRSF frame clears the state and replies resume;
- `6<ms>` sets the timeout (`0` disables), `6` reports `SIMFS timeout=... active=...`;
- `V` test injection clears the timestamp so manual bench tests are not blocked by the timer.

**Evidence: host test only.** `make -C tools/rc-gfsk-fpv3-sim/tests test` runs `sim_opt_test`,
which drives a synthetic CRSF frame and confirms: inactive before any CRSF, inactive at 400 ms,
active at 600 ms, cleared by a fresh frame, disabled by timeout 0, and `V` resets the anchor.
A live CRSF-loss test against the goggles was not recorded for 2026-12-30.

## 8. Simulator notes and enclosure

- Hardware: Seeed XIAO nRF52840 (bare-metal C, nRF52840 RADIO in 2.4 GHz GFSK, USB CDC for control).
- It implements the RC side of the handshake, the `ver1` replies (with the S13 block), and the
  `0x0605` calibration block; a USB serial console injects channels (`V<ch>,<val>`), selects the
  stick mode (`3`/`4`), enables the CRSF input (`C1`), and exposes the 2026-12-30 bench commands
  `6`/`7`/`8`/`9`. A 16-channel CRSF input path (UARTE1 on D0/P0.02, 420000 8N1) can drive the
  simulator from a normal RC link.
- The 2026-12-30 firmware added the mode-4 wheel fix, the CRSF-loss failsafe, the `7` S11
  experiment, the `8` 3-position AUX mode and the `9` spare-bit probe. Firmware sources:
  [`tools/rc-gfsk-fpv3-sim/`](../tools/rc-gfsk-fpv3-sim/README.md).
- **Host tests (review follow-up, 2026-12-31):** the two host tests (`sim_opt_test.c` and
  `sim_crsf_stress.c`), the small nRF52840 mock and a `Makefile` are in
  [`tools/rc-gfsk-fpv3-sim/tests/`](../tools/rc-gfsk-fpv3-sim/tests/README.md). Run them with
  `make -C tools/rc-gfsk-fpv3-sim/tests test`; the same step is wired into
  `.github/workflows/test.yml`.
- Serial commands added or updated on 2026-12-30:

  | command | function |
  |---|---|
  | `6<ms>` | CRSF-loss timeout (default 500; `0` off); `6` reports |
  | `7` | toggle mode-4 S11 experiment (CH12..15 → S11 2-bit fields) |
  | `8` | toggle mode-4 S10 low-6-bit 3-position level mode |
  | `9<8hex>` | spare-bit probe: bits 0..7 OR into S12, bits 8..15 = S8, **bit 23 (byte 2 bit 7)** OR into S7 bit 7, bits 24..31 OR into S9; `9` reports; `90` clears |

  The host test pins the byte-2-bit-7 path: `900800000` (argument `00800000`) sets S7 bit 7 (bit 23).
  `SIM2` reports `fs=`, `fsm=`, `s11e=`, `a3p=` and `e9=` for these features.
- **Enclosure (added 2026-12-30):** [`tools/rc-gfsk-fpv3-sim/enclosure/nano-sim.3mf`](../tools/rc-gfsk-fpv3-sim/enclosure/nano-sim.3mf)
  is a one-plate, two-part model (`nano45` and `nano42`, ≈ 30 × 40 mm each, 3.0 mm and 7.96 mm
  tall as placed), printed with an embedded Creality K2 Pro 0.4 mm / 0.14 mm layer / 3-wall /
  100% infill profile. Preview, checksums and print settings:
  [`enclosure/README.md`](../tools/rc-gfsk-fpv3-sim/enclosure/README.md).

## 9. Validation and limitations

Validation covered:

- mode 3/4 frame formats, auto stick mode, all three mode-switch positions;
- N inner-eight start/lock and M+C2 start/stop (Avata 2, mode 3);
- calibration values, and goggles reboot reconnect;
- O3 mode 4: S11→CH10..13, S10 low-6-bit 3-position decode→CH7..9, `S12[7:6]`→CH14,
  CH15/16 constant, wheel alignment (2026-12-30);
- mode-3 C1 idle/single (`S11 = 0x0c`/`0x0d`) from a 2026-12-18 real RC3 capture; the
  double-click `0x0e` value is host/firmware-verified only;
- host tests in `tools/rc-gfsk-fpv3-sim/tests/`: mode-4 wheel, CRSF failsafe, `7` S11,
  `8` 3-position AUX, `9` extra-bit probe (including bit 23 -> S7.7), mode-3 C1
  single/double encoding and the CRSF stress path; run with
  `make -C tools/rc-gfsk-fpv3-sim/tests test` (wired into CI);
- build reproducibility: with zig 0.17.1 the current sources build the bench-tested UF2
  bit-for-bit (229,376 bytes, SHA-256 `f583629d...`).

Known limitations:

- not a general-purpose RC (no telemetry uplink beyond the observed replies);
- a USB `reset` command does not survive a SYSRESET without a cable replug;
- the CRSF failsafe is host-tested, not yet live-verified against a CRSF source;
- mode-3 C1 double-click (`S11 = 0x0e`) is host/firmware-verified only; no real-RC
  capture or Avata 2 confirmation is recorded;
- O3 CH15/CH16 could not be driven from the tested S13 fields; O4 head tracking was not
  tested here;
- the O3 16-channel map is live-verified on mode 4 only; mode 3's native fields are not an
  O3-style SBUS map.
