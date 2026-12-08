# ODJI applications

User-facing applications that consume the **ODJI sensor API** described in
[`../docs/odji-sensor-api.md`](../docs/odji-sensor-api.md).

The rule is simple: applications never open `usb0bulk10`, touch the Sparrow2
hook, or drive RXDFE/DMA directly.  The daemon owns the hardware and publishes
`analog.status`, `ant-survey.csv` and raw captures; apps read those files (or a
future socket stream).

## Current apps

| App | What it does |
|---|---|
| [`ant-heatmap/`](ant-heatmap/) | Live per-chain RSSI, pair coherence and best-path view for N3/G3 |

## Planned

| App | Uses |
|---|---|
| `ant-compass/` | coarse AoA / direction finder (`ant-aoa`) |
| `rf-motion/` | passive motion score from RSSI/correlation variance (`motion`) |
| `blackbox-viewer/` | browse and replay raw I/Q snapshots (`blackbox`) |

## Development

```sh
cd apps/ant-heatmap
python3 -m unittest -v test_ant_heatmap.py
python3 ant_heatmap.py --status-file fixtures/status-g3.txt \
                       --survey-file fixtures/survey-g3.csv --once --no-color
```

Apps are Python 3 stdlib only unless a specific app documents otherwise.
