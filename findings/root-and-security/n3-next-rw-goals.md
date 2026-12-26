# N3 — Next RW Goals: OTA Survival & `/vendor`/UI Mods (plan, not executed)

**Status:** ⚠️ historical analysis/plan (2026-12-12) updated 2026-12-25 with the
offline persistence/OS/mods changes and remaining live gates. The recovery kit
is `~/goggles-backup/n3-<date>-full` (26 targets, live-verified); see
[`rescue-matrix.md`](rescue-matrix.md),
[`n3-root-and-persistence.md`](n3-root-and-persistence.md) §4 and
[`tools/safe-restore/README.md`](../../tools/safe-restore/README.md).

> **2026-12-25:** the remaining persistence/OTA/mod validation queue and gates are consolidated in [N3 remaining coverage tracks](../firmware/n3-remaining-tracks.md) §7; bootloader/TEE context is in [tee-and-bootloader-external](tee-and-bootloader-external.md).

---

## A. Does the `sys_perf` perma-root survive an OTA (0900 → 1000/1100)?

**Evidence from this unit's own kit:** the inactive slot_1 already carries a
complete fw-1000 generation — `system.img` build `32056` (`ro.build.date`
"Tue Jun 9 03:30:37 CST 2026"), `boot0.img` = fw-1000 LK bit-exact to the OTA
`bootarea.img`, and `env` has `slot_1.status_bootable=1` with the fw-1000
`system_new_sha1` (`cdf32dc3…`, matching `update-engine-repair.md` §7.1).
Booting slot_1 therefore rehearses the post-OTA state without flashing.

| Surface | OTA effect | Evidence |
|---|---|---|
| `/data` (p22) | **survives** (contents untouched) | `update-engine-repair.md` §2.2 step 4; `--wipe_data` is explicit, not normal OTA |
| `/blackbox` (p21) | **survives** (partition + contents; OTA adds files, removes none of ours) | `n3-permaroot-hunt.md` §4 |
| `/cache` (p20) | partition survives, contents churn | `bootarea.img`, `/cache/recovery/*`, `upcenter_unsign_name` |
| `env` (p2) | partition survives, contents rewritten (slot/status/sha1/counters) | `update-engine-repair.md` §2.2 |
| `system`/`vendor` slots | both converge to the new build | §2.2 step 4 + `REBOOT_B` row |
| `boot0`/`boot1` | both end up new-generation | `lk-boot-and-slot-fallback.md` §3.4 |

**`sys_perf_monitor` is byte-identical 0900↔1000** (`85bd05f0…` in both
`system.img` and `system_2.img`), as are `sys_perf_common.conf`,
`init.e3t.usb.rc`, `setup_usb.sh`, and `prop.default` (except
`ro.bootimage.build.*`). The service starts unconditionally and the hook dirs +
payload live on the two OTA-proof partitions → **the hook should run on 1000
exactly as on 0900.**

**What breaks on 1000+:** `19/31` (`dji_blackbox` whitelist at parse *and* async
gates), and therefore the `19/31` host-rearm/`n3_auto_root.sh` path and
`safe_restore --auto`'s `dji_services` transport. DCS tar traversal
(`0x8e` `msg_send` + `0x50/0x10` subcmd 2/8) is the live `1000`/`1300` root
entry; the `sys_perf_monitor` hook shell is the working `dji_services`
transport on `1000`+/G3 (used by `n3_selinux.py`, `n3_rescue.py slot switch` and now
`vendor_push.py --transport auto|sys_perf`). The `0x54/0x30` md-upgrade sink
remains self-host and unreachable today (`n3-permaroot-hunt.md` §7).
`safe_restore.py --auto` itself is still `19/31`-only. **1100/1300 are separate profiles.** The on-device `dji_fw_verify` oracle
produced verified plaintext `1100`/`1300` trees; `1300`/38448 was live-validated
for A/B flash, DCS root, runtime-permissive and radio parity (Phase 6 §11), while
`1100`/35808 was live-validated on slot 1 on 2026-12-26 (Path A flash, boot,
DCS root, full `n3_selinux` closure with `ab35808`; Phase 6 §12); the campaign
returned to `1300` slot 2 and restored slot 1 to `1000`. LK/SDR/pwr live checks
remain blocked by the absent host UART serial device.

### Proposed plan (ranked)

1. **Freeze baseline (read-only):** `n3_rescue.py detect`; full kit; record
   `unrd`, `cmdline`, `EXT_CSD`, hook counts, `sha256sum /data/dji/*.sh`; arm
   `tools/keep_awake.sh` + `/data/sysmode/ac103_disable_shutdown`.
2. **Make the chain self-sufficient before any OTA:** copy
   `boot-adb.sh`/`usb_adb.sh` to `/blackbox/system/odji/` and re-arm the 16 hook
   files to point there (one-line change in `boot-adb.sh`'s `rearm()`); add a
   self-heal copy back to `/data/dji/`. Clean the `sys_perf` band to exactly 4
   real hooks per dir (remove escaped `ktop.log.*\\;` duplicates and stray
   tarballs — they can move the compressor window off the hooks).
3. **Plant the dormant `md_upgrade.zip`** as second-sink insurance
   (`n3-permaroot-hunt.md` §1); verify layout only, never fire blindly.
4. **Rehearse 1000 live — DONE 2026-12-23 (`LIVE`):** slot 1 `1000`/32056
   booted and ran the `sys_perf` hook transport, DCS tar root entry, dmslice,
   module loads/restore and SDR validation tracks; `19/31` was closed on `1000`;
   rollback to slot 2 `0900`/29024 verified (`PARTITION_CONFIG=0x50`, counters
   0, `/vendor` `ro` 14 entries, radio `2ca3:1020` 5000M) and post-rollback
   `0900` `19/31` `e8` + `boot-adb.sh` restored root ADB. **`1300`/38448** was
   then live-validated (A/B flash, DCS root, runtime-permissive, radio parity)
   and is the active slot 2 (`/vendor` `ro`, 29 entries, `build.prop`
   `4169a1c4…`); `su` is denied `/data/local/tmp` there, so state/stage paths
   use `/data/local/odji` (`ODJI_STAGE_DIR`/`ODJI_STATE_DIR`/`--dev-state`).
   The 2026-12-26 `1300` perma-root cold-boot attempt failed (active
   `sys_perf` dir cleared; prior dir packed; non-active hooks not executed),
   while the `perma_off` kill-switch guard passed live; pre-armed cold boot on
   `1000`, OTA survival on `1000`/`1300` and `0x54/0x30` md-upgrade remain
   untested. See
   [N3 SDR baseline §12](../sdr/n3-sdr-baseline.md#12-n3-1000--0900-rollback-and-sys_perf-hook-ordering-2026-12-23).
5. **OTA runbook:** after each of the 2–3 OTA reboots check
   `tail -5 /data/dji/perma.log` for a new boot_id. If root is missing on 1000,
   do **not** try `19/31`; power-cycle first, then fall back to the Assistant
   0900 downgrade (`antirollback=0`/`enforce=0`).

---

## B. `/vendor` / UI mod path

The December 8 inventory found a single library in `/vendor/lib64/` and
no direct vendor dependency in `dji_glasses`. The [updated evidence review](n3-root-and-persistence.md#3-vendor-so-dt_needed-carrier-survey-2026-12-08)
confirms the N3 loader edge: `/system/lib64/libduml_hal.so` explicitly
`dlopen`s `/vendor/lib64/gps.default.so`. `TamairNV/analog-n3` turns the
15-byte `DT_SONAME` slot into `DT_NEEDED` `/vendor/b.so` (MD5-gated stock
`3d16501de7a4ed0d7232eb4611dccd03` → patched
`18512db0aee96d3ad6d94292423e35f3`); tinkerglass PR #228 uses the same swap
with the original backed up under `/data/tinkerglass/orig` and reports N3
`0900`/build `29024` cold starts. That makes `/vendor/lib64/gps.default.so`
a boot-loaded stock carrier, but modifying it still requires backup,
MD5-verify and restore handling; a carrier that leaves stock files intact
is preferable where possible. The radio service also changes the vendor
mount during firmware selection.

### Best first RW test: `mod_sounds.so` (marker-gated)

- Payload: PLT interposition of `buzzer_play`/`gs_buzzer_playback`;
  `sounds.mode=ui` mutes the ten navigation sounds, warnings still audible.
- `health=0` by construction (no display-hook), so it cannot reproduce the
  `health=1 && frames==0` trip that produced the current `DISABLED`.
- Steps: `vendor_push.py --probe --transport auto` → additive flat-file push to
  `/vendor/mod_sounds.so` (auto selects `19/31` on 0900 or the `sys_perf` hook
  shell on 1000+/1300/G3; `--stage-dir` defaults `/data/dji` and falls back to
  base64 root-shell staging if `adb push` is denied) → write
  `<state>/{mods.enabled,preload.list,sounds.mode}` — `/data/local/tmp/odji` on
  0900/1000, `/data/local/odji` on 1300/G3 via `ODJI_STATE_DIR`/`--dev-state`
  and the loader/mods' `odji_state_dir()` helper → reset `state` → remove
  `DISABLED` → relaunch `dji_glasses` with the proven `LD_PRELOAD` harness →
  verify `loader.log` `mod loaded` + silent menu + warning still audible.
- **Do not** put `display-hook` in `preload.list` without a marker; do not
  replace stock `/vendor` files, `mkdir` in `/vendor`, or leave `/vendor` rw.
- Rollback: `touch <state>/DISABLED` + stock UI; the `.so` is inert without the
  marker/preload entry. `vendor_push.py` still has no `--rm`; removal is the
  guarded rw → `dji_services` rm → ro procedure (use the selected transport,
  not `19/31` blindly on 1000+).
- **Static/host follow-up (2026-12-25, no hardware):** `mods/api.h` state-dir
  helpers + loader/mod paths; `install_mods.py`/`odji_ctl.py`/agent state-dir
  and base64 push fallback; `vendor_push.py` sys_perf transport/base64/mount
  parsing with tests; `perma_root_fast.py` asset paths + kill-switch opt-in;
  `n3_rescue.py` hook-name mismatch fixed (`9999901..04`); `boot-adb.sh` state
  fallback; `n3_auto_root.sh` closed-`19/31` back-off; `n3_sdos_preflight.py`
  payload-vs-card drift check. Live bring-up on 0900 and 1300 remains gated.

Ranked alternatives: (2) menu-inject native row (medium-high: fw-specific
vtable/GOT patch, never live-verified; build-gated to 0900/29024); (3)
`sdr-view`/analog overlay (highest value, highest risk; the display-hook health
producer is the plausible cause of the `DISABLED` trip).

**Remaining gates (2026-12-25):** owned hardware + fresh kit + `/data/dji/perma_off`
ready; `vendor_push.py --probe` and flat `/vendor` MD5/ro checks; 0900 live
sounds/menu-inject/display-hook/sdr-view; 1300 state-dir/sys_perf live check and
menu-inject refusal; post-OTA `/vendor` ro/entry count. No live validation was
performed by the offline track.

---

## Immediate preconditions (both plans)

`n3_rescue.py detect` → `HEALTHY-ROOT`; `safe_restore.py verify --complete
--live` current; `rearm --yes` + `verify`; optional `rehearse --auto` on
`panic`; capture the exact pre-test `/vendor` and `<state>` (`/data/local/tmp/odji` on 0900/1000, `/data/local/odji` on 1300/G3) state.
Never `setprop dji.system_service 0`, never the wms `0x1b` factory event, never
`route_control` on a live USB session (it can drop RNDIS/adb and hang the
gadget — `n3-permaroot-hunt.md` §7).
