# ant-compass

Coarse RF direction finder.  Triggers a two-chain raw capture (or reads a saved
one), computes the cross-correlation phase between the lanes and turns it into
a rough bearing for a chosen baseline.

This is an **experimental, uncalibrated AoA**.  The chains share the LO, but
per-chain phase/gain is not factory-calibrated, and the bearing is ambiguous
without a known baseline/zero.  Use it as a fun "which way is the VTX?" gauge,
not as a precision instrument.

## Run

```sh
# Live: capture pair 0x0c (ANT2+ANT3) and render a compass
./ant_compass.py

# Another pair / frequency
./ant_compass.py --antenna div13 --freq-mhz 5866

# Offline from a saved raw capture
./ant_compass.py --capture /tmp/b8_mimo.iq --baseline-mm 25.8

# JSON for another tool
./ant_compass.py --json
```

Options:

| Option | Meaning |
|---|---|
| `--antenna` | pair mode to capture (`div`, `mimo02`, `0x0a`, …) |
| `--freq-mhz` | carrier for the wavelength (default `5866`) |
| `--baseline-mm` | chain spacing (default `25.8` = λ/2 at 5.8 GHz) |
| `--invert` | flip the bearing sign (calibration) |
| `--wait` | wait after `capture` before pulling (default `1.0 s`) |
| `--json` | one JSON report |

## Output

```text
ODJI antenna compass  pair=0x000c 23 (ANT2+ANT3)
freq=5866.0 MHz  baseline=25.8 mm  phase=+47.3 deg  coherence=0.82
rms0=48.1  rms1=47.9  bearing=+15.2 deg

    N
 NW | NE
W---+---E
 SW | SE
    S
needle: NE  (coherence 0.82, high confidence)
```

`coherence` is the normalized magnitude of the cross-correlation (0..1).  Low
coherence means the bearing is mostly noise; ignore it.

## Tests

```sh
python3 -m unittest -v test_ant_compass.py
```

11 host tests cover in-phase/anti-phase/quadrature synthetic I/Q, bearing math,
compass rendering, JSON and the CLI.
