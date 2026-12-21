# vendor-test

Diagnostic mod probing `/vendor/odji` write permissions under the `dji_sys` domain.

## Mechanism

- Attempts `mkdir("/vendor/odji", 0755)`, creating `/vendor/odji/test`, and
  creating `/vendor/odji-test`.
- Logs return codes and `errno` strings to `/data/local/tmp/odji/vendor-test.log`.
- Immediately closes and unlinks any test file that succeeds (does not leave
  probe files behind).

## Build & preload notes

- Supports constructor autostart via `ODJI_VENDOR_AUTOSTART=1`.
- Uses `stdio` (`fopen`/`vfprintf`); diagnostic only.

## Scope & status

- **Diagnostic probe only:** respects `AGENTS.md` §1.1 (a `/vendor/odji` probe
  does not establish general write access).
- **Host/device status:** `STATIC` (no standalone `test_host.sh` and no `mod.json`).
