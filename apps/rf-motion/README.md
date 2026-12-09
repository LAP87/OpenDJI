# rf-motion

Passive RF motion score.  Polls `analog.status` and turns changes in signal
level, H-sync and the per-chain AUTO scan into a 0..1 motion score.

No transmitter is required: a person moving through the room changes the
multipath pattern, and a VTX or ambient 5.8 GHz source makes that visible.
This is a coarse, fun metric, not a calibrated presence sensor.

## Run

```sh
./rf_motion.py                 # live, 5 Hz
./rf_motion.py --once --json
./rf_motion.py --window 30 --interval 0.1
```

Options:

| Option | Meaning |
|---|---|
| `--status-file` | read `analog.status` from a file instead of adb |
| `--interval` | poll interval (default `0.2 s`) |
| `--window` | samples in the sliding window (default `20`) |
| `--once` | one sample and exit |
| `--json` | machine-readable status + metrics |

## Output

```text
ODJI RF motion  route=host16  ant=div  signal=-67 dBm  hsync=100  cvbs=1
motion [##########..........] 0.48
rms_var=2.10 dB^2  hsync_var=12.00  scan_delta=34.0  samples=20
```

The score is a weighted mix of the signal-level variance, H-sync variance and
the mean per-chain RMS change between samples.  It is intentionally simple and
tunable.

## Tests

```sh
python3 -m unittest -v test_rf_motion.py
```

7 host tests cover stable vs varying sequences, parsing, rendering, JSON and
argument validation.
