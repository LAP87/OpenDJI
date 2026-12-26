# N3 1300 permanent mod boot carrier (prepared, live verification pending)

[Display and UI research](README.md) · [N3 root and persistence](../root-and-security/n3-root-and-persistence.md) · [Mod framework](../../mods/README.md)

| Field | Value |
|---|---|
| Date | 2026-12-26 |
| Device / firmware | N3 `e3t_zv300`, firmware `01.00.1300`, build `38448` (flat `/vendor` layout) |
| Status | **PREPARED / HOST-TESTED** — no live installation or cold-boot test yet; live verification is pending an exclusive N3 window. |
| Method | Static review of the `1300` `upgrade_test` saved-command reader and init runtime rc loader, Tinkerglass flat-layout source/contract and existing live logs, plus host-side implementation/tests of the standalone-mod carrier. No device writes were made for this page. |

## 1. Why the `sys_perf` perma-root path does not solve mods on 1300

The 2026-12-26 cold-boot test showed that canonical `boot-adb.sh` hooks in all
four `/blackbox/system/sys_perf/{0..3}` directories do **not** survive the
`1300` rotation as an automatic root path: the active dir is cleared, the
previous dir is packed into `log.tar.gz`, and hooks left in the other dirs are
not executed (see [minimal campaign §10](../firmware/n3-minimal-reboot-flash-schedule.md#10-execution-record-live-2026-12-26)).
That is a root-ADB persistence problem, not a `/vendor` persistence problem:
the mod loader and flat `/vendor` files live outside `sys_perf`, but boot-time
injection still needs a privileged process in `u:r:dji_services:s0`.

## 2. Stock `upgrade_test` saved-command carrier

`1300` already has a stock boot hook that does **not** use `sys_perf`:

1. `product_debug_config` runs `start_upgrade_test.sh -r` on every boot;
   `upgrade_test load_cmd` reads `/cache/upgrade_test/upgrade_info` and
   `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD`, deletes both, and runs
   the saved command line as root.
2. The saved line can set `ctl.loadrc /vendor/<rc>`; init parses that rc at
   runtime and starts a service on a property trigger.
3. The service runs `/system/bin/dji_glasses` (`dji_services_exec` file
   label), so init's existing transition puts it in `u:r:dji_services:s0`.
   `dji_glasses` is the proven carrier: it can execute vendor files in
   `dji_services` and launch the UI with an `LD_PRELOAD` library from `/vendor`.

The stock `1300` `/system/bin/upgrade_test` is byte-identical to `0900`/`1100`
(`8a8ba687…`), and `/system/etc/init/upgrade_test.rc` is present.

**Tinkerglass already uses this exact mechanism on `1300`.** Its flat layout
installs `/vendor/tg_boot.rc` and `/vendor/tg_bootstrap.so`; the saved line is
`setprop ctl.loadrc /vendor/tg_boot.rc; setprop dji.tinkerglass.boot 1; : upgrade_test`.
Its live log on the current `1300` build recorded:

- `tgd[1073] boot: started in u:r:dji_services:s0, 6.75 s after power-on`
- `tgd[1842] boot: started in u:r:dji_services:s0, 11.23 s after power-on`

The stock GNSS library `/vendor/lib64/gps.default.so` remains unmodified on
this unit (MD5 `3d16501de7a4ed0d7232eb4611dccd03`), so the earlier
`gps.default.so` swap is not what Tinkerglass uses here. Tinkerglass's own
attempt ladder paused boot start after two starts without a healthy UI
(`/data/tinkerglass/state/last_boot`: `paused: earlier starts never became
healthy`; its log shows `boot trigger tag removed` / `boot trigger block
removed`), which is why the trigger files are currently empty/absent.

## 3. Standalone-mod carrier

Original OpenDJI implementation in this tree:

| Piece | Path | Role |
|---|---|---|
| Boot hook | `tools/root/assets/odji_boot_hook.c` | NDK r27c API 28, AArch64/bionic `.so`; constructor only acts with `ODJI_BOOT=1`, drops `LD_PRELOAD`/marker and execs `/vendor/odji_boot.sh` in `dji_services` |
| Init rc | `tools/root/assets/odji_boot.rc` | `on property:odji.mods.boot=1` starts oneshot `odji_mods_boot /system/bin/dji_glasses` with `LD_PRELOAD=/vendor/odji_boot_hook.so` and `ODJI_BOOT=1`; no `seclabel` override |
| Launcher | `tools/root/assets/odji_boot.sh` | runs as `dji_services`: re-arms the `/cache` saved-command trigger, starts the PWM mute loop, waits for the stock UI, stops it, and execs `dji_glasses -g -f` with `LD_PRELOAD=/vendor/libodji_loader.so`, `ODJI_STATE_DIR=/data/local/odji`, `ODJI_MODS_DIR=/vendor` |
| Build helper | `tools/root/build_odji_boot_hook.sh` | builds the `.so` with the NDK; default checks the known local NDK path or `ANDROID_NDK`/`ANDROID_NDK_ROOT` |
| Host installer | `tools/root/n3_mods_boot.py` | `status`, `install`, `arm`, `disarm`, `uninstall`; requires `--yes` for mutations, a fresh `safe_restore` backup containing `vendor_2`, and target identity N3 `e3t_zv300` build `38448` slot 2; auto-detects N3 by `product:e3t_zv300` and never uses the shared serial with `adb -s` |
| Host tests | `tools/root/tests/test_n3_mods_boot.py` | payload/tag layout, rc/script asset checks, trigger plant/readback, foreign-trigger preservation, other tag-line preservation, kill-switch/arm/disarm, non-normal bootmode gate, backup validation |

Installed flat vendor files (`/vendor` stays `ro`):

- `/vendor/odji_boot.rc`
- `/vendor/odji_boot.sh`
- `/vendor/odji_boot_hook.so`

The trigger payload is 105 bytes:

```
/system/bin/setprop ctl.loadrc /vendor/odji_boot.rc; /system/bin/setprop odji.mods.boot 1; : upgrade_test
```

`upgrade_info` carries `upgrade_tag:client_saved_cmd_size\nvalue:0x69\n`; the
block file contains exactly the 105-byte payload (mode `0600`). The launcher
merges its tag pair without dropping unrelated `upgrade_info` tags, refuses to
overwrite a non-empty foreign saved-command block, and removes only its own
tag pair on `disarm`. It also refuses to re-arm when `/data/local/odji/boot_off`
or `/data/local/odji/DISABLED` exists, and skips UI takeover on non-normal
`bootmode` (charger boot) while arming the next normal boot.

To avoid the loader treating every `*.so` in `/vendor` as a mod (including
Tinkerglass libraries), the installer creates `/data/local/odji/enabled/` once
with markers for the existing `/vendor/mod_*.so` files and leaves an existing
marker set untouched. Only flat `mod_*.so` files are then enabled; the
Tinkerglass `tg_*` libraries have no marker and are skipped by the loader.

The boot carrier does **not** enable ADB/root; root after boot remains the
documented DCS/sys_perf host path. It changes no stock library, `/system` file,
`/vendor/default.prop`, `boot0`/`boot1`, `env` or slot state.

## 4. Tinkerglass coexistence boundary

Tinkerglass and this standalone carrier both use the single stock
`/cache/upgrade_test` saved-command slot. Each side treats a foreign non-empty
block as foreign and does not overwrite it, so one boot cannot silently run
both; whichever carrier planted the block owns the next boot. Running both
Tinkerglass and standalone mods automatically in the same boot needs a unified
dispatcher (for example Tinkerglass's boot launcher starting the odji loader
or one shared rc/service choice), which is not implemented here. For now the
standalone carrier is for installs where Tinkerglass boot start is off
(`tgd` paused/removed its trigger), while Tinkerglass boot start remains
available by restoring its own trigger and not arming this carrier.

## 5. Host verification and live checklist

Host-side verification at preparation time:

- `python3 -m unittest tools.root.tests.test_n3_mods_boot` — 8 tests OK;
  `tools/root/tests` full discovery — 197 tests OK (1 skipped).
- `sh -n tools/root/assets/odji_boot.sh` — syntax OK.
- NDK r27c build of `odji_boot_hook.c` — AArch64 ELF64 ET_DYN with
  `SONAME=odji_boot_hook.so`, `NEEDED libdl.so`/`libc.so`, no glibc symbols or
  `TEXTREL`; SHA-256
  `67fcbb8ef34a07edeca323fefbf40a33c37c2eace85fe211114edeee68f07c30`.
- Asset hashes: `odji_boot.rc`
  `6802cb5c2facce80b3c73fa24be7858be69b32b068a893ae163e11e472288336`,
  `odji_boot.sh`
  `3e3d507acb01e5f62d9806ff5b05bc1c7b06d47f348fc190e9240f51c9ac6eb8`.
- `check_docs.py` — 222 Markdown files and flow snapshot OK.

Live checklist (pending exclusive N3):

1. Verify N3 identity/slot 2, `Enforcing`, `/vendor` `ro` with Tinkerglass
   hashes and existing standalone mod files intact; stop no active
   Tinkerglass session.
2. Take a fresh verified `safe_restore` backup including `vendor_2`.
3. Build/verify `odji_boot_hook.so`; run `n3_mods_boot.py install --backup-dir
   <dir> --hook <built.so> --yes`; verify `/vendor` `ro`, trigger state `ours`,
   `enabled/` markers, mute loop and root/DCS recovery path.
4. Cold boot; recover root via fresh-name DCS tar; verify `boot.log` re-arm and
   UI take-over, `loader.log` mod loaded, `dji_glasses` maps
   `/vendor/libodji_loader.so`, `/vendor` `ro`, Tinkerglass files unchanged,
   mute loop/pwm1 absent, trigger armed again for the next boot.
5. Clean DCS/hooks/staging; record final state and update this page's status.
