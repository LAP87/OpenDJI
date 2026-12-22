# duml-probe

Read-only, in-process DUML v1 traffic observer for `dji_glasses`.

## Mechanism

- Interposes `connect`, `open`, `write`, `read`, `send`, `recv`, and `sendto`
  to validate DUML v1 frame headers (`0x55` sync, version nibble `1`, length
  `13..1023`, header CRC-8).
- Tracks per `cmd_set/cmd_id` TX/RX counters, last wire length, and peer byte
  (up to 64 routes), flushing summary lines once per second to
  `/data/local/tmp/odji/duml-probe.log` (override with `ODJI_DUML_LOG`).
- Also logs `/dev/*` opens and `AF_UNIX` socket connections within a bounded
  line cap (`4000` lines total; `20` frame samples / `100` open/connect lines).
- Body CRC-16 is intentionally skipped on the hot path.

## Preload & Bionic notes

- **Must** be listed in `LD_PRELOAD` itself (`mod.json` `"preload": true`); a
  `dlopen()`-only load cannot retroactively re-bind libc calls.
- **Syscall-only:** avoids `stdio`, `pthread`, `dirent`, and `dlsym` to prevent
  the Bionic API 28 startup `futex_wait` deadlock.

## Scope & status

- **Read-only:** never writes to observed file descriptors.
- **Host/device status:** `STATIC` (source review only; no standalone
  `test_host.sh` and no separate N3 hardware verification recorded here).
