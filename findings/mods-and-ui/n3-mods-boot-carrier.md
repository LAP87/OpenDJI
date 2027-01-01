# N3 1300/1500 permanent mod boot carrier (live-verified)

[Display and UI research](README.md) · [N3 root and persistence](../root-and-security/n3-root-and-persistence.md) · [Mod framework](../../mods/README.md)

| Field | Value |
|---|---|
| Date | 2026-12-26 (prepared); 2026-12-29 (live 1300); 2027-01-01 (live 1500/41539) |
| Device / firmware | N3 `e3t_zv300`, slot 2: firmware `01.00.1300` (`ro.dji.build.version` `10.00.67.15`, build `38448`) and firmware `01.00.1500` (`ro.dji.build.version` `10.00.69.07`, build `41539`, `dji.prop.external_version` `01.00.15.00`); flat `/vendor` layout |
| Status | **LIVE-VERIFIED** — installed and cold-boot verified on N3 `1300`/38448 (2026-12-29) and `1500`/41539 (2027-01-01) under Enforcing; trigger re-armed for the next boot. Tinkerglass, n3sd SD-OS autoboot and this carrier all share the single `/cache/upgrade_test` saved-command slot; simultaneous auto-start remains unimplemented. |
| Method | Static review of the `upgrade_test` saved-command reader and init runtime rc loader, Tinkerglass flat-layout source/contract and existing live logs, host-side implementation/tests, then live install + single cold boot on owned N3 slot 2 with DCS root recovery on `1300`/38448 (2026-12-29) and `1500`/41539 (2027-01-01). |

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
| Host installer | `tools/root/n3_mods_boot.py` | `status`, `install`, `arm`, `disarm`, `uninstall`; requires `--yes` for mutations, a fresh `safe_restore` backup containing `vendor_2`, and target identity N3 `e3t_zv300` build `38448` (1300) or `41539` (1500) slot 2; auto-detects N3 by `product:e3t_zv300` and never uses the shared serial with `adb -s` |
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

- `python3 -m unittest tools.root.tests.test_n3_mods_boot` — 9 tests OK (1300/1500 identity gate added 2027-01-01);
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

## 7. Live verification on N3 1500/41539 (2027-01-01)

After N3 was flashed to firmware `01.00.1500` (build `41539`, external version
`01.00.15.00`, slot 2), the carrier was re-validated and the installer target
gate adapted from `38448` only to `SUPPORTED_BUILDS = ("38448", "41539")`
(fail-closed `validate_identity` still requires `e3t_zv300` slot 2 root ADB).
Stock `/system/bin/upgrade_test` (`8a8ba687…`) and `/system/bin/dji_glasses`
(`061596…`) hashes match the prior build, and `/cache/upgrade_test` remains the
same saved-command slot. Evidence directory:
`/home/lenny/.opendji-safe/n3-1500-mods-boot-20270101/` (`01`–`12-*`).

- **Pre-state:** Enforcing; `/vendor` `ro` 18 entries = stock 14 + Tinkerglass
  `tinkerglass/` tree (87 files) + n3sd flat files (`n3sd.so`,
  `n3sd_autoboot.sh`, `n3sd_boot.rc`) from another track. The n3sd SD-OS
  autoboot had entered a ~30 s kexec/reboot loop (its log: repeated
  `kexec payload loaded`/`executing kexec -e`); a DCS traversal marker
  `/data/dji/n3sd_autoboot.dryrun` plus the existing
  `/data/dji/n3sd_autoboot.off` stopped the loop and left stock Android (the
  n3sd trigger was later removed/backed up, its vendor files kept). Battery
  `real_soc=96%`, `cur_vol≈7.9 V`, `current=0 mA`, `bat_on_charge=2`.
- **Backup:** fresh `safe_restore.py backup --partitions vendor_2` (144 MiB,
  SHA-256 `6a42416924ce17d31247f16abcaba5020732ef66d0048feb9e9bb61934719964`,
  baseline boot_id `f2a2eb81-811c-48b8-8739-7db1e87184f9`) verified against its
  manifest before writes.
- **Install:** adapted `n3_mods_boot.py install` (fresh `vendor_2` backup gate)
  pushed `/vendor/odji_boot_hook.so` (`67fcbb8e…`), `/vendor/odji_boot.rc`
  (`6802cb5c…`), `/vendor/odji_boot.sh` (`3e3d507a…`); because the flash had
  wiped the loader/mod fixtures, the previously verified
  `/vendor/libodji_loader.so` (`076e355b…`) and `/vendor/mod_sounds.so`
  (`c2167ee6…`) were also restored. Existing `/data/local/odji/enabled/`
  markers (`mod_neo2_rc_spoof.so`, `mod_sounds.so`) were preserved;
  Tinkerglass (87 files) and n3sd vendor files hashes unchanged; `/vendor` `ro`
  23 entries.
- **Trigger:** an n3sd saved-command block (104 B, tag `0x68`) had overwritten
  the trigger during a concurrent track's test; it was recorded in
  `07-arm-ours-1500.txt`, the two cache files were removed and
  `/vendor/odji_boot.sh arm` re-planted our 105 B payload/tag `0x69`
  (`trigger=ours`). `tgtest_c3`/`tgtest_c4` remained intact.
- **Boot-sound suppression before reboot:** no `system_boot_music` config in
  `/system/etc`, `/vendor`, `/data`, `/cache`; `/tmp/boot_music_play_done`
  absent; `/data/volume.json` headphone/usb_out/beeper all `0/0`;
  `/data/local/odji/sounds.mode=all`; mute loop running, `pwm1` unexported.
  After boot the boot-music marker remained absent and `pwm1` absent (no
  acoustic observation possible).
- **Cold boot:** `sync; /system/xbin/busybox reboot -f` via `dji_services`;
  N3 USB returned ~10 s later, DCS `odji-1500-r40.tar` recovered root ADB after
  ~70 s; new boot_id `1a89ea0a-1b32-4deb-931c-e24a78aa82d0`.
  `/data/local/odji/boot.log` recorded:

```
2027-01-01T19:53:24Z odji_boot start boot_id=1a89ea0a-1b32-4deb-931c-e24a78aa82d0 ctx=u:r:dji_services:s0
2027-01-01T19:53:24Z trigger re-armed payload=105B
2027-01-01T19:53:25Z mute loop started pid=1887
2027-01-01T19:53:25Z stock UI wait: pid=905 waited=0s
2027-01-01T19:53:26Z exec modded UI LD_PRELOAD=/vendor/libodji_loader.so state=/data/local/odji mods=/vendor
```

- Fresh `loader.log` (PID 1843): `mod loaded: sounds v0.1.0 (mod_sounds.so)`,
  `mods loaded: 1`; `n3sd.so` and `odji_boot_hook.so` skipped (`no enabled
  marker`); `crash-guard: boot marked clean after 30s (frames=0)`.
  `dji_glasses -g -f` PID 1843 maps `/vendor/libodji_loader.so` and
  `/vendor/mod_sounds.so`.
- **Post-boot verification:** `getenforce` `Enforcing` (`enforce=1`); trigger
  `ours` 105 B/tag `0x69`; `tgtest_c3`/`c4` intact; `/vendor` `ro` 23 entries
  with all odji/Tinkerglass/n3sd hashes unchanged; mute loop pid 1887 alive;
  `pwm1` absent; battery ~96% while on USB.
- **Cleanup:** removed our DCS hooks (`sys_perf` `ktop.log.*` names), our
  `/data/dji` r39/r40 scripts/markers (including `b.sh`, `m39.sh`, `m40.sh`,
  `l_1300r39`, `l_1500r40`, `odji_adb_done_*`) and our DCS tar export entries
  (`odji-1500-r40.tar`, `odji-root-01.tar`, `odji-stoploop-01.tar`,
  `odji_1300r39.tar`); removed the dryrun marker we added; left the other
  track's `odji-off-*`/r35..r45 exports, Tinkerglass tree and n3sd vendor
  files untouched. Final state: 0 `sys_perf` hook files, no TCP 4444 LISTEN,
  no host adb forwards, mute loop 1887 alive, `pwm1` absent, `/vendor` `ro`.
- **Limitations:** n3sd SD-OS autoboot (other track) and this carrier still
  compete for the single saved-command slot; its SD-OS debug boot loop was
  stopped via markers during this test and its boot was not validated here.
  One normal cold boot on 1500 was exercised; kill-switch/charger/multi-boot/
  OTA and simultaneous Tinkerglass+n3sd+standalone auto-start remain
  untested. The `upgrade_info.tmp.13929` leftover from an interrupted arm was
  removed via a final `dji_services` cleanup; final hook/listener cleanup was
  verified after the other track's transient sys_perf runs.
