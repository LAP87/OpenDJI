# Device Contract (`contract/`)

Single-source-of-truth specification for the runtime filesystem layout, IPC
filenames, kill switches, shared-memory canvas header, daemon magic constants,
and supported headset identifiers shared between `sdr/` and `mods/`.

## Files

| File | Purpose |
|---|---|
| [`device.json`](device.json) | Canonical contract (`schema_version: 1`) |
| [`check_contract.py`](check_contract.py) | Stdlib drift validator against C, shell, and Python sources |
| [`test_contract.py`](test_contract.py) | Host unit tests covering live parity and drift detection |

## Running checks

```sh
python3 contract/check_contract.py
python3 -m unittest discover -s contract -p 'test_*.py' -v
```
