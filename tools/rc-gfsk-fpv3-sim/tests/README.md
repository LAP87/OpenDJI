# Host tests for rc-gfsk-fpv3-sim

These tests compile the same `sniffer_main.c` used on the XIAO with `-DSIM_BUILD`
against the small nRF52840 register/radio mock in this directory. They exercise the
RC-side state machine, S13 packing, CRSF decoder and serial-command paths on a PC;
no radio hardware, XIAO, goggles or flight controller is needed.

## Run

From the repository root:

```sh
make -C tools/rc-gfsk-fpv3-sim/tests test
```

`gcc`/`cc` is used by default. If only Zig is installed, pass it explicitly:

```sh
make -C tools/rc-gfsk-fpv3-sim/tests test CC="zig cc"
```

The same command runs in the `test` workflow (`.github/workflows/test.yml`).

## What is covered

`sim_opt_test` checks the 2026-12-30 firmware changes:

- **Wheel / `channel_4`**: mode-independent 364..1024..1684 scale and S7
  `0x16..0x40..0x69`; mode-3 centre unchanged.
- **CRSF-loss failsafe**: 500 ms default, armed only after a CRSF frame, inactive at
  400 ms, active at 600 ms, cleared by a fresh frame, disabled by timeout 0, and
  re-armed by the `V` manual-injection command.
- **`7` S11 experiment**: CH12..15 → S11 four 2-bit fields (`0x64` test vector),
  baseline 0 when off.
- **`8` 3-position AUX**: S10 low-6-bit level mapping (`0x55` idle and `0x46`
  mixed test vectors).
- **`9` extra-bit probe**: low byte ORed into S12; byte 1 assigned to S8; byte 2
  bit 7 (bit 23 of the argument) ORed into S7 bit 7; byte 3 ORed into S9; `90`
  restores the baseline. The S7 case pins the corrected documentation (see
  `findings/rc-gfsk-fpv3-sim.md`).
- **Mode-3 C1 encoding**: host-side check that S11 goes idle `0x0c` → single
  `0x0d` → double `0x0e` → idle `0x0c`. The single-click value is live-capture
  verified; the double-click `0x0e` value is firmware/host evidence only.

`sim_crsf_stress` feeds the CRSF UART path: 1,000,000 valid frames with changing
channel 0, 10,000 byte-fragmented frames, garbage and a bad-CRC frame followed by
recovery, then a sustained 100,000-frame run and `C0` source selection.

## Scope

These are host tests of the firmware logic; they do not prove RF, goggles or flight
controller behavior. In particular, the CRSF-loss failsafe has not been run live
against a CRSF source, and the mode-3 C1 double-click value `S11 = 0x0e` has not
been confirmed on hardware (the live-verified values are in
[`../../../findings/rc-gfsk-fpv3-sim.md`](../../../findings/rc-gfsk-fpv3-sim.md)).
