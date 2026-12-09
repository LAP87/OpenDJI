# blackbox-viewer

Host-side FPV black box.  Keeps a ring of raw I/Q snapshots on the host by
triggering the daemon's existing `capture` command, pulling
`capture_*MHz.iq` and pruning older snapshots.

This is a **snapshot ring** (one capture per interval), not a gapless DMA ring.
It is enough to keep the last few seconds of an FPV feed around for "what just
happened?" analysis; a future core `blackbox` command can make it continuous.

## Run

```sh
# Keep the last 8 snapshots while recording for 30 s
./blackbox_viewer.py --record 30 --ring 8

# One snapshot
./blackbox_viewer.py --once --antenna mimo

# List the local ring
./blackbox_viewer.py --list
./blackbox_viewer.py --list --json
```

Options:

| Option | Meaning |
|---|---|
| `--dir` | local ring directory (default `~/.odji/blackbox`) |
| `--ring` | snapshots to keep (default `8`) |
| `--antenna` | antenna mode for each capture |
| `--interval` | seconds between snapshots while recording |
| `--wait` | wait after `capture` before pulling |
| `--json` | machine-readable listing |

## Output

```text
ODJI blackbox ring  /home/you/.odji/blackbox  (3 snapshots)
   #  file                                 bytes    rms0    rms1  age
   1  snap_20261208_221501_123.iq         983040   48.21   47.93  4s
   2  snap_20261208_221502_456.iq         983040   47.88   48.10  3s
   3  snap_20261208_221503_789.iq         983040   48.05   47.99  2s
```

The viewer is also a quick way to inspect any raw capture: `--dir` can point at
a directory of `snap_*.iq` files.

## Tests

```sh
python3 -m unittest -v test_blackbox_viewer.py
```

5 host tests cover snapshot summaries, pruning, listing, JSON and argument
validation.
