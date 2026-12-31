# rc-gfsk-fpv3-sim — nRF52840 RC simulator for the FPV3 GFSK control link

Bare-metal firmware for a **Seeed XIAO nRF52840** that plays the RC side of the FPV3
2.4 GHz GFSK control link (Goggles 3 `ZV902` fw `01.00.1600`) against both an Avata 2
(`wa520`, stick mode 3) and an O3/O4 air unit (stick mode 4; bench-verified on O3).
Protocol notes and observed values: [`../../findings/rc-gfsk-fpv3-sim.md`](../../findings/rc-gfsk-fpv3-sim.md).
Complete input/S13/SBUS map and 2026-12-30 probes: [`CHANNEL-MAP.md`](CHANNEL-MAP.md).

It completes the RC handshake, answers the goggles' 10-byte polls with the 21-byte `ver1`
reply carrying the 13-byte **S13** stick/button block (and the `0x0605` calibration block
while a calibration page is open), and is driven over USB CDC. A CRSF input path
(`C1`, UARTE1 on D0/P0.02 at 420000 8N1) or the `V` test command drives its 16 channels.

## Files

| file | role |
|---|---|
| `sniffer_main.c` | main firmware: RC handshake/replies, S13 builder, CRSF input + failsafe, `0x0605` calibration stream, serial console |
| `sniffer_core.c/.h`, `crypto_sim.c/.h` | crypto helpers (AES-CCM / key schedule used by the RC frames) |
| `hw_nrf52840.c`, `hw.h`, `nrf52840.h`, `board.h` | nRF52840 RADIO (2.4 GHz GFSK), timers, GPIO, USB |
| `usb_cdc.c/.h`, `startup.c`, `libc_min.c`, `string_min.h` | USB CDC console, vector table, minimal libc |
| `nrf52840_bl.ld`, `nrf52840.ld` | linker scripts (XIAO bootloader layout / flat image) |
| `build_xiao.py`, `build_zig.py`, `build_fastscan.py`, `Makefile` | build scripts (zig cc cross-compile) |
| `diag_main.c`, `fastscan_main.c`, `scan_main.c`, `swd_main.c` | auxiliary variants (diagnostics / scanning) |
| `CHANNEL-MAP.md` | CRSF input → S13 → O3 SBUS channel map, mode-3 fields and bench probes |
| `enclosure/` | `nano-sim.3mf` printable enclosure, preview images and print settings |
| `tests/` | host tests for the firmware logic (C compiler, no hardware) |

## Enclosure

[`enclosure/nano-sim.3mf`](enclosure/nano-sim.3mf) is the printable enclosure model for the
simulator, added 2026-12-30. The project contains one plate with two parts named `nano45`
and `nano42` (30 × 40 mm footprint each; 3.0 mm and 7.96 mm as placed) and a Creality K2 Pro
0.4 mm print profile. Details, hashes and print settings are in
[`enclosure/README.md`](enclosure/README.md).

![nano-sim enclosure plate preview](enclosure/nano-sim-plate.png)

## Build

Requires Python 3 and `zig` (0.17.x). `build_xiao.py` finds zig through `$ZIG`, `PATH`, or
the PyPI `ziglang` module.

```sh
python build_xiao.py
# -> build/sniffer_xiao.uf2 / .bin / .elf
```

With zig 0.17.1 this reproduces the bench-tested 2026-12-30 image bit-for-bit:
`sniffer_xiao.uf2` is 229,376 bytes, SHA-256
`f583629dfaccf253bb397131a63884622d7db013664099efa807bed7420732e`.

## Host tests

The firmware state machine can be compiled for a PC with `-DSIM_BUILD` and the small
nRF52840 mock in `tests/`. From the repository root:

```sh
make -C tools/rc-gfsk-fpv3-sim/tests test
```

This uses `cc`; pass `CC="zig cc"` to build with Zig instead. The tests cover the
wheel scale, CRSF-loss failsafe, `7`/`8`/`9` commands, mode-3 C1 single/double encoding
and the CRSF stress path. See [`tests/README.md`](tests/README.md) for coverage and
scope; these are host tests and do not replace the live checks below.

## Flash

1. Put the XIAO in UF2 bootloader: send `1` on the USB serial console (or double-tap reset).
2. A `UF2` drive appears; copy `build/sniffer_xiao.uf2` to it. The board reboots into the app.
   If it does not enumerate after the copy, unplug and replug the XIAO.

## Serial console (USB CDC, 115200 baud)

The console takes one command per line. `?` prints information and counters, `S` prints
counters, and `Z` prints the simulator report (`SIM ...`, `SIM2 ...`, `SIM5 ...`, `SIMK ...`).

| command | meaning |
|---|---|
| `V<ch>,<val>` | inject a CRSF-style channel value into channel `ch` (0..15); see channel notes below |
| `3` / `4` | stick mode 3 (Avata 2: 364..1024..1684) / mode 4 (O3: 192..992..1792) manually; disables auto mode selection until replug |
| `C1` / `C0` | enable / disable the CRSF monitor on D0/P0.02 (UARTE1, 420000 8N1); `C` reports |
| `i<idx>` | CRSF channel index (0-based) used for the wheel; default `10` (CH11) |
| `6<ms>` | CRSF-loss failsafe timeout in ms (default `500`; `0` disables); `6` alone reports `SIMFS timeout=... active=...` |
| `7` | toggle the mode-4 **S11** experiment (CH12..15 → S11 2-bit fields); off by default |
| `8` | toggle mode-4 **3-position AUX** level mode for the S10 low-6-bit fields; off by default |
| `9<8hex>` | probe spare S13 bits (see below); `9` alone reports `SIME9 ...`; `90` clears |
| `o<ms>` | `0x0605` cadence in ms (default 60) |
| `I` | toggle listen-only mode (follow polls, never transmit) for capturing a real RC |
| `1` | enter UF2 bootloader |
| `0` | USB soft reset (does not re-enumerate reliably; prefer a cable replug) |
| `S` / `Z` / `?` | counters / simulator report / information + counters |

Channel values are CRSF-style 172..992..1811. Channel indices are 0-based (index 0 = CH1):
sticks = 0..3 (roll/pitch/throttle/yaw), mode switch = 4, C2 = 5, C1 = 6, shutter = 7,
pause/RTH = 8, start/stop = 9, wheel = 10 (default), S11 experiment = 11..14 (CH12..15),
bind = 15 (CH16). Switches decode `<600` low, `600..1400` mid, `>1400` high; buttons trigger
at `>1400`, long press at 600 ms, double-click within 350 ms. `V` is a debug/test injection;
it clears the failsafe timestamp until the next CRSF frame.

The `7` and `8` switches are opt-in experiments (mode 4 only) that expose additional
S13 fields to the FC:

- `7` on: CH12..15 drive `S11[1:0]`, `S11[3:2]`, `S11[5:4]`, `S11[7:6]`.
- `8` on: CH7/C1, CH10/start, CH9/pause drive the S10 low-6-bit fields as levels
  (`00`/`01`/`10`), instead of the default rising-edge toggles.

The `9<8hex>` probe takes a 32-bit hex value: bits 0..7 (byte 0) ORed into `S12`;
bits 8..15 (byte 1) assigned to `S8`; **bit 23 (byte 2 bit 7)** ORed into `S7` bit 7;
bits 24..31 (byte 3) ORed into `S9`. Examples: `940` sets `S12[7:6]` to `01`
(FC CH14 = 1500), `980` sets `10` (2000), `9c0` sets `11` (1000), and `900800000`
(argument `00800000`) sets `S7` bit 7; `90` clears all probe bits. Probe bits are for bench
experiments; only `S12[7:6]` and the S11/S10 fields above produced FC channel changes
in testing.

## Channel mapping (summary)

- **Mode 4 (O3, S9 = `0x12`)**: FC CH1..4 are the sticks; CH5 = `S12[3:2]`; CH6 = `S10[7:6]`;
  CH7 = `S10[1:0]`; CH8 = `S10[3:2]`; CH9 = `S10[5:4]`; CH10..13 = `S11[7:0]` (four 2-bit
  fields, 1000/1500/2000); CH14 = `S12[7:6]` (`00`→1000, `01`→1500, `10`→2000, `11`→1000);
  CH15/CH16 stayed at 1500 in every test. `channel_4` (the wheel, 364..1024..1684 in **both**
  modes, S7 `0x16..0x40..0x69`) is shown in the goggles UI but is not an FC channel.
- **Mode 3 (Avata 2, S9 = `0x0c`)**: native Avata 2 layout; C2 on `S10[7:6]`, C1 on `S11`,
  mode/photo/pause bits on `S12`. See [`CHANNEL-MAP.md`](CHANNEL-MAP.md) for the field order.
- Auto selection uses the poll: `0x33` → mode 3, `0x58` → mode 4, `0xf2` holds; a mode change
  makes the goggles reconnect the RC link on their own. `3`/`4` override this until replug.

**Mode-3 C1 evidence.** `S11 = 0x0c` (idle) and `0x0d` (single-click) come from a real
RC3 mode-3 capture (2026-12-18). The double-click value `0x0e` was added on 2026-12-28
and is covered by host test vectors only; it has not been captured from a real RC or
confirmed on an Avata 2 in the recorded evidence.

## Failsafe

After at least one CRSF frame has been received, 500 ms without a fresh CRSF frame gates all
`ver1` replies, so the goggles drop the RC and the FC can enter failsafe. A new CRSF frame
restores replies; `V` injection clears the timer until the next CRSF frame, and `60` disables
it. `6<ms>` changes the timeout.
This is host-tested (inactive at 400 ms, active at 600 ms, fresh frame clears, timeout 0 disables);
a live CRSF-loss run against the goggles was not recorded for the 2026-12-30 bench session.

## Bench validation (2026-12-30)

- `7` on, S11 = `0x66` → Betaflight CH10..13 changed from 1000 (values 2000/1500/2000/1500).
- `8` on, S10 = `0x46` → Betaflight CH7..9 = 2000/1500/1000.
- `9` probes: `S12[7:6]` → CH14: `0x40`→1500, `0x80`→2000, `0xC0`→1000; no FC change for
  `S12` bits 4/1/0/5, `S7.7`, `S8=0xFF`, `S9` spare bits, or the wheel at 100%.
- Goggles log: wheel `channel_4 1684->1024`, `100%->50%` after the mode-4 dial fix.
- Host tests: `make -C tools/rc-gfsk-fpv3-sim/tests test` — `sim_opt_test` (dial,
  failsafe, `7`/`8`/`9`, mode-3 C1 encoding) and `sim_crsf_stress` pass.
- Firmware rebuild: bit-identical to the image flashed to the bench XIAO (hash above).

## Notes

- Bench use only; restrain the aircraft. The N inner-eight gesture and the M throttle-low +
  C2-down gesture both start the motors (see the findings doc).
- The simulator picks the stick mode from the goggles' poll byte (`0x33` Avata 2 -> mode 3,
  `0x58` O3 -> mode 4) and reconnects by itself after a mode change.
- O3 provides no moving CH15/CH16 source through S13 spare bits in these tests; O4 head
  tracking was not tested here.
