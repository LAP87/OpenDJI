# Goggles N3 Root Entry (`dji_blackbox` RCE) & Boot Persistence

**Confirmed live (N3 `e3t_zv300`, fw `01.00.0900`, build `29024`):**
1. **Session root (`dji_blackbox` RCE):** `dji_blackbox` runs as `uid=0` in `u:r:dji_services:s0`, which is allowed by SELinux to execute `/system/bin/sh`. Sending DUML frame `0x0a -> 0x5d`, `set 0x19`, `id 0x31`, `type 0x40` with payload `01 02 00 <len> <client string> 00` reaches `bb_event_cb_log_export_ext` (`0x5ff80`) → `bb_exp_ext_log_export_start` (`0x604f0`), which executes `"busybox df | grep <string>"` via unquoted `system()`.
2. **ADB root activation:** Running `/data/dji/boot-adb.sh` from that shell frees port 5037 (`/system/bin/adb kill-server`), sets `service.adb.root=1`, and toggles `sys.usb.config` to `rndis,mass_storage,bulk,acm,adb`, spawning `adbd --root_seclabel=u:r:su:s0`.
3. **`sys_perf` cold-boot persistence requires all four flight dirs (corrected 2026-12-08):** `sys_perf_monitor` executes unquoted filenames matching `ktop.log.*` inside `/blackbox/system/sys_perf/{0..3}`, rotates the active directory `mod 4` every boot and clears only the new active directory before scanning. Arming only one directory loses the hooks on rotation; with all 4 dirs × 4 hooks armed, a live N3 `0900` cold boot re-rooted with **no host-side trigger** (2026-12-08/12, `perma.log` new boot_id, `usb_switched` marker). `tools/root/n3_auto_root.sh` is only a fallback for single-dir/unarmed `0900` units and explicitly backs off when `19/31` answers `e0`/silent (closed on fw 1000+). The 0900 intro line above is retained as the historical single-dir observation.
4. **Fw `01.00.1000` sanitization:** `dji_blackbox` added `bb_misc_path_char_whitelist_check` (`0x381f0`, 360 B), blocking shell metacharacters across all three export paths. `sys_perf_monitor` remained identical between `0900` and `1000`, and `/data` + `/blackbox` survive OTA updates.
5. **Fw `01.00.1100` (reported on issue #1, not mapped here):** the `0x19/0x31` handler still answers (`e8` = "ran, grep found nothing", not "no handler"; `e0` would mean no handler), so the injection point survives, but the paths around it differ: `/data/dji/boot-adb.sh` is absent on the reporting unit and the id map is not the `0900` one (`0xbc` and `0x3c` both answer `zv300 gl Ver.02`, `0x1c` answers `WM150 GL`). Treat `1100` as a separate profile until a unit is mapped; the practical route reported so far is a downgrade to `0900`.

---

## 1. Wire Protocol & Tools

- **Client:** [`tools/duml/exp_blackbox_rce.py`](../../tools/duml/exp_blackbox_rce.py) (dry-run by default; requires `--send --yes`).
- **Reply codes from `0x5d` (`19/31`):**
  - `0xe8`: handler alive, `df | grep` returned non-zero (shell ran).
  - `0x00`: `system()` returned `0` (injected command succeeded).
  - `0xd7`: exporter busy (`DAT_0018ca58 != 0`; clear with `--cancel` or `--stop`).
  - `0xe0`: handler missing or moved on this firmware build.
- **Arming `sys_perf` hooks:** [`tools/duml/perma_root_fast.py`](../../tools/duml/perma_root_fast.py) places 4 hook filenames (`ktop.log.9999901..04;x=${PATH:0:1};sh ${x}data${x}dji${x}boot-adb.sh`) into all 4 `/blackbox/system/sys_perf/{0..3}` directories (since the compressor's `[count-4, count-3)` window requires ≥4 files). Kill switch: `touch /data/dji/perma_off`. The tool now reads `boot-adb.sh`/`usb_adb.sh` from `tools/rescue/assets/` and refuses to remove an existing `perma_off` unless `--clear-kill-switch` is passed. `tools/rescue/n3_rescue.py` was fixed to arm the same `ktop.log.9999901..04` names (it previously emitted `99999001..04`); `tools/root/tests/test_n3_persistence_static.py` compares all 16 paths across `boot-adb.sh`, `perma_root_fast.py` and `n3_rescue.py`.
- **Host auto-root daemon (fw 0900 only):** [`tools/root/n3_auto_root.sh`](../../tools/root/n3_auto_root.sh) monitors USB for `2ca3:0020` without ADB, configures the RNDIS route (`192.168.60.1/32` → `192.168.60.2`), and invokes `exp_blackbox_rce.py --probe` + `--cmd "foo;sh /data/dji/boot-adb.sh"`. It checks the probe reply first: `e0`/silent (`19/31` closed on `1000`/`1300`/G3) logs a back-off warning instead of firing a doomed command.
- **State dir on fw 1300/G3:** live `1300` final-state capture shows `ls: /data/local/tmp: Permission denied` from root `su`; the SDR bring-up used `ODJI_STAGE_DIR=/data/local/odji`. `boot-adb.sh`/`mute-ui.sh`/`odji-ui.sh` now honor `ODJI_STATE_DIR` and fall back to `/data/local/odji` when the legacy dir is not writable. The mods loader/mods use `odji_state_dir()` (env override, then `/data/local/odji` when present and legacy absent/denied, else `/data/local/tmp/odji`); host tools accept `--dev-state`/`ODJI_STATE_DIR`. `vendor_push.py` now selects `19/31` (0900) or the stock `sys_perf` dji_services shell (1000+/1300/G3), with base64 root-shell staging when `adb push` cannot write `/data/dji`; `safe_restore.py --auto` remains `19/31`-only (`0x54/0x30` replacement still open).

---

## 2. Hard Constraints on N3

| Surface | Policy / State | Consequence |
|---|---|---|
| `/system` | `dm-verity` mode 2 (`restart_on_corruption`) | **Never write `/system`.** |
| `boot` cmdline | `mp_state=production`, `secure_debug=0` | `setup_usb.sh` always boots without ADB until triggered post-boot. |
| `su:s0` vs `dji_services` | Enforcing SELinux | `su:s0` can execute from `/data/local/tmp/`, whereas `dji_services` can write flat `/vendor/*.so` files (via `tools/root/vendor_push.py`) and flush `/dev/unrd`. |

---

## 3. Vendor `.so` `DT_NEEDED` carrier survey (2026-12-08)

**Reassessment, 18 December 2026.** The original N3 survey did not find a loader
edge; host inspection of the stock N3 `0900` archive settles it.

- **Loader edge confirmed (static, N3 `0900`).** `/system/lib64/libduml_hal.so`
  (`944,976 B`, SHA-256 `3df35f7d26cfa6db2a18d8db5291bfecd341833c7eb001819ede14aa33b6ef41`)
  contains the full-path literal `/vendor/lib64/gps.default.so`, imports
  `dlopen`/`dlsym`, and carries `Opening GNSS lib ...`, `Open GNSS lib success - %s`,
  `Open GNSS lib fail! %s` and `Close GNSS lib ...`. The loader call is in
  `libduml_hal`, not in `dji_sys` itself; the December 8 on-device grep missed it
  (on-device `toybox grep -a` under-reports; host extraction finds it).
- **N3 carrier and swap.** `/vendor/lib64/` contains only `gps.default.so`
  (`130,936 B`, `u:object_r:vendor_file:s0`, stock MD5
  `3d16501de7a4ed0d7232eb4611dccd03`). `TamairNV/analog-n3`
  (`n3boot/patch_gps_hook.py`) turns its `DT_SONAME` entry into `DT_NEEDED`: the
  15-byte slot `gps.default.so\0` becomes `/vendor/b.so\0\0\0` (14 changed bytes,
  file size unchanged), accepting only stock MD5 and verifying patched MD5
  `18512db0aee96d3ad6d94292423e35f3`. Its `b.so` constructor runs in `dji_sys`
  (`u:r:dji_services:s0`), checks a kill switch, and double-forks
  `/vendor/odji_boot.sh`. The tinkerglass N3 port (`host/core/src/gpshook.ts`,
  [PR #228](https://github.com/tinkerglass-org/tinkerglass/blob/e4408c672085e3e9e32d95011f2f15edf81969d3/docs/safety.md))
  uses the same swap, backs up the stock file under `/data/tinkerglass/orig`, and
  records cold starts on N3 `0900`/build `29024`; the author's issue #187 report
  names three successful cold starts with core and the analog mod healthy.
  OpenDJI has verified the loader edge and MD5s on the artifact and live device;
  it has not independently booted a patched `gps.default.so`.
- A [separate boot lifecycle report](https://github.com/raven-analog/raven/blob/e411663bcc9d41129eede4f6e5df1ef04aa383ee/docs/N3-PORT.md)
  records a service starting after a cold boot and successful return to the stock
  receiver. It describes saved state under `/cache`; that observation does not
  identify a library loader.

The December 8 observations below are retained as a snapshot, with corrections:

- `/vendor/lib64/` contains a single file, `gps.default.so` (`130,936 B`, `u:object_r:vendor_file:s0`).
- The December 8 checks found no loader edge: the literal string `gps.default` appeared in no file under
  `/system/bin`, `/system/lib64`, `/vendor/lib64`, or `/data/dji` (on-device grep); no decompiled
  N3 `0900` binary imports `hw_get_module` (implementation only, in `libhardware.so`, probing
  `/odm/lib64/hw`, `/vendor/lib64/hw`, `/system/lib64/hw` — none of these directories exist on N3);
  `dji_sys` itself contains zero `dlopen` calls. The `libduml_hal` edge above supersedes the negative conclusion.
- GNSS is also reached through a kernel node: `dji_sys` `gnss_enable_loop` calls
  `duss_hal_device_open("/dev/gps_dev", ...)` (decompiled source path
  `device/dji/e3t/e3t_zv300/source/system/product.c`). Both paths exist; `gps.default.so` is still loaded explicitly.
- `dji_glasses` (`26` `DT_NEEDED`) links only `/system/lib64` libraries (`libduml_*`, `libew_gls.so`,
  `libapp_util.so`, ...); `/system` is `dm-verity` (§2), which limits changes to those direct dependencies.
- Carrier swap: N3 `gps.default.so` `.dynstr` has zero slack; the existing 15-byte
  `DT_SONAME` slot `gps.default.so\0` is the one `analog-n3` turns into `DT_NEEDED /vendor/b.so`;
  the earlier `libduml_util.so\0` (16 B) swap was a hypothetical alternative, not the used one.
- Remaining cold-boot surfaces probed 2026-12-08 (all negative for code persistence):
  - `env` partition (`/dev/block/by-name/env`, UNR0): keys are A/B slot bookkeeping only —
    `boot_partition{1,2}.slot`, `uuid`, `slot_{1,2}.system_{new,zero}_ranges/sha1`,
    `status_bootable`, `status_successful`. No exec paths, no flags init acts on beyond slot
    selection; both system slots are signed and dm-verity protected.
  - `/cache` (`cache_file:s0`): the survey found the following markers — `init_part_done`, `upgrade_info`,
    `upgrade_info_temp`. `init_part` (`/sbin/init_part`, oneshot, runs as `u:r:shell:s0`)
    writes the done marker; `upgrade_info` is read by `libupgrade_common.so` and gated by
    `dji_fw_verify` signature checks.
  - `/data/property/` (persistent properties): `system_data_file`, inaccessible to both
    `su:s0` and `dji_services`.
  - `sys_perf` hook correction (live, 2026-12-08 cold boot): with hook filenames armed in the
    sys_perf directories by `perma_root_fast.py`, the unit came up from a cold boot with ADB
    root **without any host-side trigger** — hook files survived the rotation-clear in the
    non-active directories and executed `boot-adb.sh` during early boot. The intro item 3
    conclusion ("cold reboots require a host-side trigger") holds only for a single-directory
    arming; the all-4-dirs arming re-roots automatically.
- Inactivity → USB suspend mechanism (live-observed + static, 2026-12-08): the goggles drop
  ADB/USB after ~5 min without recognized user input. `dji_sys` `ac103_gui_info_callback`
  receives GUI state 0/1; state 0 → `DAT_002a0a5c = 2` → `ac103_usb0_into_suspend(1)` (USB
  suspended, ADB lost), state 1 → resume. Framework `input keyevent` and kernel-level
  `sendevent` `KEY_UNKNOWN` (240) presses on `/dev/input/event0` + `event3` do **not** reset
  the GUI idle counter (pokes ran every 4 min; drop still occurred). Candidate fix:
  spoof the gui-active state toward `dji_sys` via `duss_event_shell` `msg_send` — pending.
  **Chain fully resolved later the same day (G3 fw 1400 decomp + live):** the suspend
  terminates in `sys_ac103_usb_control` → `system("echo %d > /sys/class/typec_usb_%d/typec_usb/otg_state")`
  — the ADB drop is a **sysfs otg_state write**, nothing deeper. Node confirmed live on
  G3: `/sys/class/typec_usb_0/typec_usb/otg_state` = `3` while ADB is alive. Countermeasure
  shipped as `tools/keep_awake.sh` (`vibe/keep-awake`): captures the working state at
  start and restores it on change every 2 s — no bus publishing, no idle counter needed.
  **N3 `0900` caveat (STATIC + LIVE 2026-12-22):** sysfs writes accept `0` idle, `1`
  peripheral, `2` host but reads return state indices `1/3/9`; writing back the read
  value `3` is rejected by `set_otg_state`, so `keep_awake.sh` is not a valid N3 `0900`
  hold. See [N3 USB host/OTG baseline](../digital-video/n3-usb-host-otg-baseline.md).
  The `gui_user_status` publisher itself remains unidentified (not in `dji_sys`, `dji_glasses`
  or `libew_gls`; five platform variants ac103/ac202/ac203/ac205/hg212 register the same
  subscription). Also note: on-device `toybox grep -a` on binaries **under-reports** (it
  returned 0 for strings that exist — `gui_user_status`, `duss_ps` in the pulled G3
  `dji_sys`); string checks on firmware binaries must run on the host.
- Auto power-OFF (second idle stage, observed live overnight 2026-12-08→09: inactivity
  beep, then the unit fully powered off — it also explains a unit "vanishing" from the
  USB bus). Path: dji_sys charger/RTC state machine (`ac103_rtc_state_change`,
  `ac103_enable_rtc_timer` — hardware RTC timer "system_rtc_timer", 60 min re-arm in
  active/charging states, 5 s grace elsewhere) → `ac103_enable_shutdown_lock` +
  `ac103_shutdown` thread → `property_set("dji_sys.shutdown", ...)`. **Built-in opt-out:**
  `ac103_shutdown` first calls `duss_access_file("/data/sysmode/ac103_disable_shutdown")`
  and returns early when the file exists — same for `ac103_enable_shutdown_lock`. Both
  call sites are the only ones, so manual power-off is unaffected. The marker persists
  in `/data` across reboots. Strings confirmed in the G3 fw 1400 `dji_sys`
  (`ac103_disable_shutdown` ×1, `dji_sys.shutdown` ×3). `keep_awake.sh` arms the marker
  + holds `otg_state`, covering both idle stages. The beep itself is played upstream
  (GUI/MCU) and still occurs; only the power-off act is neutralized.


---

## 3b. Permanent mod boot carrier without `sys_perf` (prepared 2026-12-26, live-verified 2026-12-29/2027-01-01)

The stock `/cache/upgrade_test` saved-command trigger (`upgrade_test load_cmd`)
is an alternative boot-time privileged path on `1300` that does not depend on
`sys_perf` rotation. Setting `ctl.loadrc /vendor/<rc>` loads an init rc from
flat `/vendor` at runtime and can start a `dji_services_exec` carrier (the
stock `/system/bin/dji_glasses`) with an `LD_PRELOAD` library from `/vendor`.
Tinkerglass's flat layout already uses it on `1300` with
`/vendor/tg_boot.rc`; its live log records `tgd boot: started in
u:r:dji_services:s0` (6.75 s and 11.23 s after power-on), before its own
attempt ladder paused boot start. A standalone-mod carrier using the same
trigger is implemented in `tools/root/n3_mods_boot.py` and
`tools/root/assets/odji_boot*`, and was live-verified on N3 `1300`/38448 Enforcing on 2026-12-29 and on
N3 `1500`/41539 Enforcing on 2027-01-01 (cold boot, `u:r:dji_services:s0`
start, trigger re-armed, loader loaded marked mods, `/vendor` `ro`, mute loop
alive, 0 hooks/listener after cleanup); see
[the carrier finding](../mods-and-ui/n3-mods-boot-carrier.md).
Both carriers share the single saved-command slot and refuse to overwrite a
foreign payload; running both automatically in one boot needs a unified
dispatcher.

## 4. Pre-armed perma-root, OTA survival and cleanup status (2026-12-25 static follow-up)

**Live evidence carried forward:** all-4-dir armed `sys_perf` cold boot/re-arm was live on `0900` (2026-12-08/12). `1000` slot 1 and `1300` slot 2 roots in 2026-12-23/24 sessions came from host-planted DCS tar hooks/root entry, not from a pre-armed cold boot. `1300` is slot 2 build `38448` Enforcing with `/vendor` `ro` (29 entries, `build.prop` `4169a1c4…`) and `su` denied `/data/local/tmp`; `/data/dji` still held DCS/test residue (`b.sh`, `odji_adb_lock`, `rearm_hooks.sh`, `test.sh`, `toybox_test`, `cfg/`, `perma.log`) alongside approved `boot-adb.sh`/`usb_adb.sh` at the 16:41 snapshot.

**Offline code/doc changes landed on `research/n3-persist-static` (no hardware access):**
- Fixed the `n3_rescue.py` hook-name drift (`99999001..04` → `9999901..04`) so `rearm`, `boot-adb.sh`, `perma_root_fast.py` and DCS-planted hooks agree; added host static checks for hook paths, kill-switch ordering, rearm-before-guards, `perma_ok`/`perma_bootid` and target transports (`0900` rce vs `1000/1100/1300` + G3 sys_perf).
- `perma_root_fast.py`: corrected missing `artifacts/permaroot/` asset paths to `tools/rescue/assets/`; perma-off removal requires `--clear-kill-switch`.
- `boot-adb.sh` and `mute-ui.sh`/`odji-ui.sh`: configurable/fallback state dir for `1300`; `n3_auto_root.sh` probes `19/31` and backs off on closed replies; `n3_rescue.py` rearm uses base64 root-shell fallback if `adb push` to `/data/dji` is denied.
- `vendor_push.py`: `--transport auto|rce|sys_perf`, base64 stage fallback, `--stage-dir` (default `/data/dji`), mount-option parsing fixed for toybox/proc-mounts formats, guaranteed ro remount on failure, tests in `tools/root/tests/test_vendor_push.py`. DCS tar traversal remains a root-entry path only; no repo DCS file-server transport helper exists.
- Host static check added to `n3_sdos_preflight.py` for staged-payload vs card `.n3-boot` Image/`payload.sha256` drift (tests cover the `499e8c61…` vs `c84c71cb…` scenario).
- No live cleanup/decision was performed: `/data/dji` residue removal, export/upgrade dir emptiness and DCS re-entry still need an owned-hardware session with the kit and kill switch.

**Hardware gates still open:** (1) arm hooks on `1000` slot 1 / `1300` slot 2, physical power-cycle with no host trigger, new `perma.log` boot_id/16 hooks/root ADB, exercise `/data/dji/perma_off`, then test a real update-engine/OTA path (never fire dormant `md_upgrade.zip` blind); (2) live cleanup audit/removal of DCS/test residue and confirm approved re-entry; (3) `1100`/35808 live validation; (4) `/vendor` flat mod live bring-up on `0900` then `1300` (via sys_perf transport); (5) SD-OS cold-boot/kill/cancel/card-absent/restore and BackgroundRecord/DVR live checks.
