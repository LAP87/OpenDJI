# sdr-status

Device-side logger for host-collected SDR/OFDM control-surface snapshots.

## Mechanism

- Spawns a worker thread that reads `/data/local/tmp/odji/sdr-snapshot.json`
  every 5 seconds and appends `tick_local=<val> snapshot=<json>` to
  `/data/local/tmp/odji/sdr-status.log`.
- `sdr_read_tick_local()` is currently a placeholder returning `-1`.
- The read-only DUML query (`cmd_set 0x09` on target `0x0e`) runs host-side via
  `mods/host/sdr_status.py`, which writes the snapshot file over ADB.

## Build & preload notes

- Uses `stdio` and `pthread` (`pthread_create` / `pthread_join`).
- Intended for loader-managed execution rather than early Bionic preload.

## Scope & status

- **Read-only logging:** consumes a host-written snapshot file; sends no DUML
  or RF commands.
- **Host/device status:** `STATIC` (no standalone `test_host.sh`).
