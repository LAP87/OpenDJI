# mount-test

SELinux diagnostic mod testing bind-mounting a silent buzzer config over stock audio config.

## Mechanism

- Calls `mount("/vendor/buzzer-silent.json", "/system/etc/audio/buzzer.json", NULL, MS_BIND, NULL)`.
- Logs the return code, `errno`, and (if successful) the first bytes of
  `/system/etc/audio/buzzer.json` to `/data/local/tmp/odji/mount-test.log`.
- Intended for manual diagnostic runs inside the `dji_sys` domain to test
  whether `mounton` on `system_file` is permitted by SELinux policy.

## Build & preload notes

- Supports constructor autostart via `ODJI_MOUNT_AUTOSTART=1`.
- Uses `stdio` (`fopen`/`vfprintf`); diagnostic only, not for general UI preload.

## Scope & status

- **Volatile bind-mount test only:** does not modify `/system` on disk.
- **Host/device status:** `STATIC` (no standalone `test_host.sh` and no `mod.json`).
