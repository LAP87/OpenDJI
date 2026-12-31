# FPV3 RC simulator channel map (2026-12-30)

Firmware: the sources in this directory, built and flashed as `sniffer_xiao.uf2` with
SHA-256 `f583629dfaccf253bb397131a63884622d7db013664099efa807bed7420732e`.
Bench: Goggles 3 `ZV902` firmware `01.00.1600`, O3 air unit for the FC SBUS map (stick mode 4),
Avata 2 `wa520` for the mode-3 fields. Protocol background:
[`../../findings/rc-gfsk-fpv3-sim.md`](../../findings/rc-gfsk-fpv3-sim.md).

All CRSF channel values are 172..992..1811; channel indices below are **0-based** (`idx 0` = CH1).
Three-position inputs decode `<600` → level 0, `600..1400` → level 1, `>1400` → level 2;
buttons trigger at `>1400` (long press 600 ms, double-click within 350 ms).

## 1. Input side (CRSF / `V` index)

| idx | CRSF | function | notes |
|---|---|---|---|
| 0 | CH1 | Roll | analog |
| 1 | CH2 | Pitch | analog |
| 2 | CH3 | Throttle | analog |
| 3 | CH4 | Yaw | analog |
| 4 | CH5 | 3-position mode switch | mode 4: low `0x00` / mid `0x04` / high `0x08` in `S12[3:2]`; mode 3 swaps mid/high (`0x08` / `0x04`) |
| 5 | CH6 | C2 | 3-position |
| 6 | CH7 | C1 | button in mode 3; in mode 4 it is a latch on the rising edge into `S10[5:4]` (or level with `8`) |
| 7 | CH8 | Shutter / record | short/long sets `S12` bit 0 / bit 5 |
| 8 | CH9 | Pause / RTH | mode 4: latch into `S10[1:0]` (or level with `8`); mode 3: `S12` bit 4 / bit 7 |
| 9 | CH10 | Start / stop | mode 4: latch into `S10[3:2]` (or level with `8`); mode 3: no encoding |
| 10 | CH11 | Wheel (`channel_4`) | default source; `i<idx>` changes it. 11-bit, 364..1024..1684 in both modes |
| 11..14 | CH12..15 | S11 experiment | only with `7` on in mode 4; otherwise unused |
| 15 | CH16 | Bind | `>1600` for 5 s (`N` also forces bind) |

Stick mode is selected automatically from the goggles poll: byte 2 `0x33` → mode 3,
`0x58` → mode 4, `0xf2` holds the current mode; 20 identical polls (~50 ms) debounce a
change. `3` / `4` select a mode manually and disable auto selection until the next replug.

## 2. S13 layout (13 bytes)

```
[0]      00
[1..6]   little-endian 48-bit packing:
           bits  0..10  Roll
           bits 11..21  Pitch
           bits 22..32  Throttle
           bits 33..43  Yaw
           bits 44..47  low nibble of channel_4 (wheel)
[7]      wheel bits 48..54 in bits 0..6 = (channel_4 >> 4) & 0x7F; bit 7 spare (default 0)
[8]      S8 = 0x00
[9]      S9 = 0x0c (mode 3) / 0x12 (mode 4)
[10]     S10
[11]     S11
[12]     S12
```

All-mid baseline in mode 4: `00 e0 03 1f f8 c0 07 40 00 12 55 00 04`
(S7 = `0x40` = 1024, S10 = `0x55`, S11 = 0, S12 = `0x04`).

- Stick axes: mode 3 is 364..1024..1684; mode 4 is 192..992..1792.
- Wheel (`channel_4`): **364..1024..1684 in both modes**, independent of the stick axis scale.
  S7 is therefore `0x16..0x40..0x69`. The 2026-12-30 fix aligns mode 4 with the real RC
  (`S7 = 0x40` at centre; the old mode-4 code produced `0x3E` / 992).
- `S10[7:6]` is C2; the low six bits hold three 2-bit fields in mode 4.
- `S11` carries C1 in mode 3; in mode 4 it is normally 0 and is used by the `7` experiment.
- `S12[3:2]` is the mode switch, `S12[0]`/`S12[5]` are shutter short/long; mode 3 also uses
  `S12[4]`/`S12[7]` for pause short/long. Mode 4 uses `S12[7:6]` for FC CH14.

## 3. Mode 4 (O3) FC SBUS channel map

Observed live on the O3 FC receiver page through Betaflight. "S13 source" is what the
simulator sends; the FC decodes switch fields as 2-bit values.

| FC ch | Betaflight use | S13 source | Decode on FC | Current firmware driver |
|---|---|---|---|---|
| CH1 | Roll | axis 0 | 1000..1500..2000 | CRSF CH1 (`idx 0`) |
| CH2 | Pitch | axis 1 | 1000..1500..2000 | CRSF CH2 (`idx 1`) |
| CH3 | Throttle | axis 2 | 1000..1500..2000 | CRSF CH3 (`idx 2`) |
| CH4 | Yaw | axis 3 | 1000..1500..2000 | CRSF CH4 (`idx 3`) |
| CH5 | AUX1 | `S12[3:2]` | `00`→1000, `01`→1500, `10`→2000 | mode switch, CH5 (`idx 4`) |
| CH6 | AUX2 | `S10[7:6]` | `00`→1000, `01`→1500, `10`→2000 | C2, CH6 (`idx 5`) |
| CH7 | AUX3 | `S10[1:0]` | `00`→1000, `01`→1500, `10`→2000 | pause/RTH latch, CH9 (`idx 8`); level with `8` |
| CH8 | AUX4 | `S10[3:2]` | `00`→1000, `01`→1500, `10`→2000 | start/stop latch, CH10 (`idx 9`); level with `8` |
| CH9 | AUX5 | `S10[5:4]` | `00`→1000, `01`→1500, `10`→2000 | C1 latch, CH7 (`idx 6`); level with `8` |
| CH10 | AUX6 | `S11[1:0]` | `00`→1000, `01`→1500, `10`→2000 | CH12 (`idx 11`) with `7`; 1000 with `7` off |
| CH11 | AUX7 | `S11[3:2]` | `00`→1000, `01`→1500, `10`→2000 | CH13 (`idx 12`) with `7`; 1000 with `7` off |
| CH12 | AUX8 | `S11[5:4]` | `00`→1000, `01`→1500, `10`→2000 | CH14 (`idx 13`) with `7`; 1000 with `7` off |
| CH13 | AUX9 | `S11[7:6]` | `00`→1000, `01`→1500, `10`→2000 | CH15 (`idx 14`) with `7`; 1000 with `7` off |
| CH14 | AUX10 | `S12[7:6]` | `00`→1000, `01`→1500, `10`→2000, **`11`→1000** | no channel input; `9<8hex>` probe sets `S12[7:6]` |
| CH15 | AUX11 | — | constant 1500 | no source found |
| CH16 | AUX12 | — | constant 1500 | no source found |

Notes:

- The default mode-4 S10 low six bits are rising-edge latches: `01` or `10` per field
  (idle `0x15`). `8` switches the three fields to direct levels: `00`/`01`/`10`.
- The default `S11` is 0, so CH10..13 read 1000 until `7` is enabled.
- `S11` and `S10` fields only ever receive `00`, `01` or `10` from the 3-position inputs.
  `11` was measured only on `S12[7:6]`, where it reads 1000.
- `channel_4` (the wheel) is **not** an FC channel; it appears in the goggles UI
  (`channel_4`, 0–100%). `S12[0]`/`S12[5]` (shutter short/long) are event bits, not FC
  channels. `S12` bits 4/1, `S7` bit 7, `S8`, `S9` spare bits and the wheel did not move
  CH15/CH16 in the probe tests.
- Mode 4 `S12` bits 4/7 were not observed set in real mode-4 RC captures.

## 4. Mode 3 (Avata 2) fields

Mode 3 is the native Avata 2 layout; there is no O3-style 16-channel SBUS table for it.
Axes are 364..1024..1684 and `S9 = 0x0c`.

| function | input | encoding |
|---|---|---|
| 3-position mode switch | CH5 (`idx 4`) | `S12[3:2]`: low `0x00` / mid `0x08` / high `0x04` (mid/high swapped) |
| C2 | CH6 (`idx 5`) | `S10[7:6]`: low `0x80` / mid `0x40` / high `0x00` |
| C1 | CH7 (`idx 6`) | `S11`: `0x0c` idle / `0x0d` single / `0x0e` double |
| Shutter | CH8 (`idx 7`) | `S12` bit 0 (short) / bit 5 (long) |
| Pause / RTH | CH9 (`idx 8`) | `S12` bit 4 (short) / bit 7 (long) |
| Start / stop | CH10 (`idx 9`) | no encoding |
| Wheel | CH11 (`idx 10`) | `channel_4` bits 44..54, 364..1024..1684 |

`S10` low six bits are 0; `S11` upper six bits are 0 (base `0x0c`).

Mode-3 C1 evidence: `S11 = 0x0c` (idle) and `0x0d` (single-click) are live/capture
verified from a real RC3 mode-3 capture (2026-12-18). The double-click value `0x0e`
was added on 2026-12-28 and is host-test/firmware evidence only; it is not confirmed
by a real-RC capture or an Avata 2 test in the recorded evidence.

## 5. Bench probes behind this map (2026-12-30)

| observation | evidence |
|---|---|
| `S11[7:0]` drives CH10..13 as four 2-bit fields | with `7` on and S11 = `0x66` (CH12..15 levels 2/1/2/1), CH10..13 changed to 2000/1500/2000/1500 |
| `S10` low six bits decode `00` → 1000, giving true 3-position AUX | with `8` on, CH7 = low, CH10 = mid, CH9 = high → S10 = `0x46` → CH7..9 = 2000/1500/1000 |
| `S12[7:6]` drives CH14 | `940` → 1500, `980` → 2000, `9c0` → 1000, cleared → 1000 |
| mode-4 wheel alignment | goggles log `channel_4 value 1684->1024, percent: 100%->50%`; `S7 = 0x40` at centre |
| no CH15/CH16 source found | probes: `S12` bit 4 / bit 1 / bit 0 / bit 5, `S7` bit 7, `S8 = 0xFF`, `S9` bits 5..7 and bit 0, wheel 100% → CH15/16 stayed 1500 |

The `912` probe (`S12` bits 4 and 1) coincided with an O3 power loss in one run. The goggles
log showed the O3 SDR link dropping; after power was restored, the RC came back automatically
and re-applying the probe did not break the link. That run is not treated as evidence of a
channel mapping.

## 6. Serial commands added on 2026-12-30

| command | function |
|---|---|
| `6<ms>` | CRSF-loss failsafe timeout (default 500; `0` disables). `6` alone reports `SIMFS timeout=... active=...` |
| `7` | toggle mode-4 S11 experiment: CH12..15 → `S11[1:0]`/`[3:2]`/`[5:4]`/`[7:6]` |
| `8` | toggle mode-4 3-position AUX: CH7 → `S10[5:4]`, CH10 → `[3:2]`, CH9 → `[1:0]` as levels 0/1/2 |
| `9<8hex>` | spare-bit probe: bits 0..7 ORed into `S12`; bits 8..15 = `S8`; **bit 23 (byte 2 bit 7)** ORed into `S7` bit 7; bits 24..31 ORed into `S9`. `9` reports `SIME9 ...`; `90` clears |

`SIM2` now includes `fs=` (failsafe active), `fsm=` (timeout ms), `s11e=` (S11 experiment on),
`a3p=` (`8` level mode on) and `e9=` (probe bits). See the [README](README.md#serial-console-usb-cdc-115200-baud)
for the rest of the console and the failsafe behavior.
