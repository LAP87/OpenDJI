# N3 1300 permanent mod boot carrier (live-verified)

[Display and UI research](README.md) · [N3 root and persistence](../root-and-security/n3-root-and-persistence.md) · [Mod framework](../../mods/README.md)

| Field | Value |
|---|---|
| Date | 2026-12-26 (prepared); 2026-12-29 (live-verified) |
| Device / firmware | N3 `e3t_zv300`, firmware `01.00.1300` (`ro.dji.build.version` `10.00.67.15`), build `38448`, slot 2 (flat `/vendor` layout) |
| Status | **LIVE-VERIFIED** — installed and cold-boot verified 2026-12-29 on N3 `1300` Enforcing; trigger re-armed for the next boot. Tinkerglass boot start was already paused; simultaneous Tinkerglass + standalone auto-start remains unimplemented. |
| Method | Static review of the `1300` `upgrade_test` saved-command reader and init runtime rc loader, Tinkerglass flat-layout source/contract and existing live logs, host-side implementation/tests, then live install + single cold boot on owned N3 slot 2 with DCS root recovery (2026-12-29). |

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

## 5. Host verification and completed live checklist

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

Live checklist (completed 2026-12-29; see §6):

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

## 6. Live verification (2026-12-29)

Device: owned N3 `e3t_zv300` build `38448` slot 2 (`ro.dji.build.version`
`10.00.67.15`), selected by `product:e3t_zv300`/explicit transport ID; G2
(`2ca3:0021`) and G3 were not touched. Evidence directory on the host:
`/home/lenny/.opendji-safe/n3-mods-boot-20261229/` (`05-backup-vendor.txt`
through `20-final-hashes-state.txt`).

**Pre-install / backup:**

- Fresh `safe_restore.py backup` of `vendor_2` (144 MiB, SHA-256
  `977bef2a5b62d3464975a39ae8f620d63aea0bb1cb47a06b2a7809baa8b5610c`),
  manifest/image re-verified; baseline `boot_id`
  `60a0666f-e3dc-493c-85eb-89add802e509`.
- Pre-state: `Enforcing` from `dji_services`; `/vendor` `ro` 37 entries
  (stock + Tinkerglass + existing `libodji_loader.so`, `mod_neo2_rc_spoof.so`,
  `mod_sounds.so`, `osd_hook.so`); `/data/local/odji/enabled/` markers already
  existed for `mod_neo2_rc_spoof.so` and `mod_sounds.so`; `/cache/upgrade_test`
  trigger absent (`upgrade_info` empty, saved-command block absent),
  `tgtest_c3`/`tgtest_c4` intact; Tinkerglass `last_boot` remained
  `paused: earlier starts never became healthy`.

**Boot-sound suppression attempt before reboot:** stock `/system/etc/audio.json`
and `/system/etc/dji.json` (and every JSON under `/system`, `/vendor`, `/data`,
`/cache`) contain no `system_boot_music` section, and
`/tmp/boot_music_play_done` was absent (so `dji_audio` did not play boot music);
`/data/volume.json` saved volumes for `headphone`, `usb_out` and `beeper` were
saved to evidence and set to `0/0` with `db_enable=0`;
`/data/local/odji/sounds.mode` was set to `all`; the PWM mute loop was running
and `pwm1` was unexported. After the cold boot `/tmp/boot_music_play_done`
remained absent and `pwm1` absent. No acoustic/audible observation of the
first seconds before the saved-command trigger was possible.

**Install:** `n3_mods_boot.py install` (fresh `vendor_2` backup gate, `--yes`)
pushed `/vendor/odji_boot_hook.so` (`67fcbb8e…`), `/vendor/odji_boot.rc`
(`6802cb5c…`) and `/vendor/odji_boot.sh` (`3e3d507a…`) via the `sys_perf`
`dji_services` transport. Post-install: `/vendor` `ro` 40 entries, hashes
match host assets, trigger `ours`, saved block 105 bytes, tag
`value:0x69`, existing two `enabled/` markers preserved, `tgtest_c3`/`c4`
preserved, all Tinkerglass hashes unchanged, `Enforcing`.

**Cold boot:** `sync; /system/xbin/busybox reboot -f` as `dji_services`
(root-ADB `reboot` itself returns `Operation not permitted`); N3 USB
re-enumerated ~12 s later; DCS recovery payload `odji_1300r37.tar` uploaded;
N3 root ADB returned ~68 s later. New `boot_id`
`80a1b78b-30b0-4a70-a901-159df8e5de2a`.

`/data/local/odji/boot.log`:

```
2026-12-29T22:24:16Z odji_boot start boot_id=80a1b78b-30b0-4a70-a901-159df8e5de2a ctx=u:r:dji_services:s0
2026-12-29T22:24:17Z trigger re-armed payload=105B
2026-12-29T22:24:17Z mute loop started pid=1886
2026-12-29T22:24:17Z stock UI wait: pid=901 waited=0s
2026-12-29T22:24:18Z exec modded UI LD_PRELOAD=/vendor/libodji_loader.so state=/data/local/odji mods=/vendor
```

Fresh `loader.log` (PID 1841): `mod loaded: neo2-rc-spoof v0.5.0-hardened
(mod_neo2_rc_spoof.so)`, `mod loaded: sounds v0.1.0 (mod_sounds.so)`,
`mods loaded: 2`; `odji_boot_hook.so`, `osd_hook.so` and all `tg_*` libraries
were skipped (`no enabled marker`); `crash-guard: boot marked clean after 30s
(frames=0)`. `dji_glasses -g -f` PID 1841 maps `/vendor/libodji_loader.so`,
`/vendor/mod_sounds.so` and `/vendor/mod_neo2_rc_spoof.so`.

**Post-boot state:** `Enforcing`; trigger `ours` with the 105-byte block and
`value:0x69` tag; `tgtest_c3`/`tgtest_c4` intact; `/vendor` `ro` 40 entries and
all Tinkerglass/existing standalone hashes unchanged; mute loop
`/data/local/n3_mute_loop.sh` alive (pid 1886) and `pwm1` absent; no boot
music marker.

**Cleanup:** removed all DCS recovery hooks (`sys_perf` `ktop.log.99999*`),
our `r32`/`r37` `/data/dji` files (`m32.sh`, `m37.sh`, `l_1300r32/r37`,
`odji_adb_done_1300r32/r37`) and our `/data/export/{exported,exist}` tars
(`odji_1300r30/r32/r37.tar`); restored the shared `/data/dji/b.sh` to its
preexisting `r36` content (preexisting `r35`/`r36` residue kept); killed the
duplicate DCS mute loop and kept the carrier mute loop (pid 1886); final
`0` hooks, no TCP `4444` LISTEN socket, no host adb forwards; root ADB still
works; `/vendor` `ro` 40 entries. The carrier trigger was deliberately left
armed for the next boot; `/vendor` writes and mute state remain as installed.

**Limitations:** one normal cold boot was exercised; kill-switch cold boot
(`boot_off`/`DISABLED`), charger bootmode, multi-boot/OTA survival and
simultaneous Tinkerglass + standalone auto-start were not live-tested here.
