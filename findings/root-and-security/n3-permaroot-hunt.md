# N3 Perma-Root Hunt — Boot-Time Script-Exec Sweep (2026-12-11)

**Verdict:** the perma-root primitive already exists on N3 in a cleaner form than the
`sys_perf` filename hook — `dji_sys` itself unzips and **executes a script from
`/blackbox`** (attacker-writable) whenever the SWARM "md upgrade" event fires. Two further
root-exec sinks (`dji_agent` temp.zip, `dji_blackbox` log_export) complete the picture.
Full static sweep of `dji_sys`, `dji_agent`, `dji_blackbox`, `dji_config_store`,
`dji_upgrade`, `dji_hms`, `dji_amt`, `dji_sdrs_agent` (fw 1000 decomp, cross-checked against
the 9-version function index). Live registration + host-transport test on fw 0900
(2026-12-12): the `0x54/0x30` sink is registered, but the event is self-host and the
`duss_event_shell` cannot route to it — see §7.

---

## 1. NEW sink — `swarm_md_upgrade_task` (dji_sys, root, `/blackbox` payload)

`sys_platform_e1e_wm280.c:swarm_md_upgrade_task` (`dji_sys @ 0x216030`, fw 1000) is spawned
by `sys_event_swarm_upgrade_control` (`dji_sys @ 0x215940`) — the duss_event dynamic command
registered in `sys_platform_e1e_wm280_post_init` as set `0x54`, id `0x30` (the SWARM upgrade
control command; `0x54/0x10..12` in the same init are the file-transfer handlers that fill
`/blackbox/dji_file_trans/…`). Action byte `0x01` (event payload `+0x18`) spawns
`swarm_md_upgrade_task`, action `0x00` spawns the fw variant, `0x02` stops; the handler also
registers `swarm_upgrade_info_pusher` (`0x214e30`) on a timer so progress is published back
on the same event set.

Body (decompiled, fw 1000):

```c
system("busybox unzip -o /blackbox/system/md_upgrade.zip -d /blackbox/upgrade/");
system("chmod 755 /blackbox/upgrade/md_upgrade/upgrade_script.sh");
sprintf(acStack_b8, "/blackbox/upgrade/md_upgrade/upgrade_script.sh");
system(acStack_b8);
*(undefined2 *)(param_1 + 5) = 0x6400;   // state 100.0 = done, result 0
```

- **No signature check, no `dji_fw_verify` call, no whitelist** — the zip is accepted from
  `/blackbox/system/md_upgrade.zip` as-is and its `md_upgrade/upgrade_script.sh` is executed
  as **root** by `dji_sys` itself (`uid 0`).
- `/blackbox` is the OTA-surviving data partition that the goggles treat as a scratch/log
  area — the existing `sys_perf` hook already proves it is writable from a `dji_services`
  context (`bb RCE` chain). `/blackbox/system/md_upgrade.zip` therefore is a **write-once,
  root-exec-always hook**: plant the zip once, request the SWARM event once, and every
  subsequent `0x54/0x30` event re-runs the (replaced) script without any host.
- Same body hash (`9a80a33d1a005446`, 628 B) in every N3 image the index covers
  (`fw-0112 → fw-1000`), i.e. **unpatched across all N3 builds**, and present in the G3
  `1400` build (`7f47d9a83b12c78f`, 588 B — only the state constant differs).
- Handler plumbing: `sys_event_swarm_upgrade_control` (`0x215940`, fw 1000) takes a session
  id (payload `+0x14`) + action (payload `+0x18`) and spawns the task for action `0x01`;
  the same file registers `swarm_upgrade_info_pusher @ 0x214e30` so progress is published
  back on the same event set. `action_type 0x02` stops the task (`DAT_002a46ed = 0x0f`),
  action `0x00` starts the fw variant, action `0x01` restarts the md variant.

## 2. Second sink — `agent_internal_script_upgrade` (dji_agent, `/data/upgrade` payload)

`agent_internal.c:agent_internal_script_upgrade` (`dji_agent @ 0x105e10`, fw 1000, identical
body in every indexed build):

```c
open("/data/upgrade/temp.zip", 0x242, 0x1b6)          // write received payload
snprintf(cmd, 0x100, "busybox tar -xvf %s -C %s", "/data/upgrade/temp.zip", "/data/upgrade");
popen(cmd, "r");
// (result interpreted as status: 0x3d on bad magic, 0x3f/0x3e on write errors)
```

Root-context `dji_agent` extracts a received `/data/upgrade/temp.zip` and (per the success
string `agent_internal_script_upgrade` + follow-up `agent_internal_upgrade`) runs the
resulting `upgrade.sh` from `/data/upgrade` as root. Same zip-controlled-code pattern as §1
but triggered from the agent's own upgrade state machine rather than the SWARM event bus;
host-reachable from the same `dji_services`-domain session. (The `busybox tar -xvf` sink is
the same primitive the G3 1400 `sys_perf` variant still exposes.)

## 3. Third sink — `dji_blackbox` log export (correction 2026-12-11)

The known `bb_exp_ext_log_export_start` (`0x5ff80` → `0x604f0`, cmd `19/31`) builds
`"busybox df | grep <client string>"` and `system()`s it. **Correction (entry-surfaces
sweep): the fw-1000 whitelist closes this sink completely** — metachar/`..` rejection sits
at BOTH the parse gate (`dji_blackbox.c:45146`) and the async-export gate (`:47678`), so
`exp_blackbox_rce.py` (`19/31`) is a **fw-0900-only** entry; the LEXICON's
✅0900/❌1000+ split is the correct one. On all N3 builds the surviving no-root exec path is
the `0x54/0x30` md-upgrade sink (§1); on G3 `fw 1400` the `07/60..65` session root.
Listed here so the three sinks are enumerated together.

## 4. `/blackbox` as the persistence carrier — what survives, what is cleared

- `/blackbox` (`ext4`, mounts at `init.e3t.rc` via `mount_all`/`init.mount.rc`) is **not
  cleared by init at boot**; `init_part` (`/sbin/init_part`, `oneshot`, runs `init_part 0`)
  mounts `env`+`cache`, and the sys_perf compressor only touches its own
  `/blackbox/system/sys_perf/{0..3}` subdirectories (rotation-clear of 4 dirs).
- Nothing in the sweep deletes or validates `/blackbox/system/md_upgrade.zip` or
  `/blackbox/upgrade/` — no cleanup job, no factory-reset trigger in `dji_sys`/`init_part`.
- The `sys_perf` hook and the §1 hook can therefore be combined: the md-upgrade script
  (executed as root by `dji_sys`) can re-arm the `sys_perf` hook dirs after every
  rotation-clear, removing the one weakness of the current perma-root chain.

## 5. Where the "swarm" trigger comes from (host reachability)

`sys_event_swarm_upgrade_control` is registered as a duss_event dynamic command (set `0x54`,
id `0x30`) on `dji_sys`'s event client in `sys_platform_e1e_wm280_post_init`; the same file
registers the SWARM file-transfer handlers (`0x54/0x10..12`) that fill
`/blackbox/dji_file_trans/…`. `swarm_fw_upgrade_task` (`0x215570`, same file) shows the
expected payload: it reads `/blackbox/dji_file_trans/trans_file/up_fw/ota.zip` (a `upgrade`
subfolder image) — i.e. this SWARM upgrade family is the mechanism behind the
`dji_file_trans` file-transfer upgrade sessions. The exact host↔event transport for set
`0x54` is self-host on the `0x1c01` system service; the event shell cannot route to it
(see §7). It is not a direct DUML set: `0x54/0x30` over DUML answers `e0`.

## 6. Negative results (no perma-root in these paths)

- `dji_upgrade` / upgrade center: firmware packages are passed through `dji_fw_verify`
  (signature + hash, verified in `dji_update_engine`) before any flash write — **not** an
  unsigned script-exec sink. Its `upgrade.json` does, however, confirm the working
  directories of the whole upgrade toolchain are attacker-writable:
  `upgrade_package_base_path: /blackbox/upgrade/` (exactly where §1's task extracts to),
  `upcenter_unsign_name: /cache/ota.zip`,
  `unsigned_package_saving_base_path: /data/upgrade/unsignimgs`,
  `upgrade_cfg_saving_path: /data/upgrade/`, `upgrade_sec_type: 0`,
  `whitelist_upgrade_enable: 0`.
- `dji_hms`: `enable_hist_export`, `hms_offline_check`, `hms_copy_file` only ever
  `system()` hardcoded strings (`rm -rf`, `cp -f`, `mkdir -p` on fixed paths) — no
  attacker-controlled argument, no path traversal.
- `dji_config_store`: config import/export uses `duss_file_trans_init` with fixed
  directories; the `system()` calls (`sys_subcmd_export_currect_ack_handler`,
  `sys_subcmd_import_exist`) build their command from an internal request path that is not
  host-controlled on the `0x54` bus.
- `dji_amt`: `amt_alloc_and_run_task_thread` builds a `popen()` command from a fixed
  test-script list (`amt_test.sh`-family); the fuzz corpus is factory-only.
- `dji_sdrs_agent`: `sa_bootctrl_task_entry` builds `brload %s -B %d` /
  `fastboot -B %d -f "%s"` commands from internal paths (`sa_multi_type.c` links per-variant
  radio images into the pigeon default path); the `%s` sources are the fixed multi-type
  image tables, not host strings — the radio-die image selection is not an AP root-exec
  sink on the evidence available.
- No init service on N3 execs anything from `/data`, `/blackbox`, `/cache` or `/sdcard`
  (§4 of `bootchain-ab-and-recovery.md` remains the only mount surface).

## 7. Live host-transport result (2026-12-12, N3 fw 0900)

- **The sink is registered.** Disassembly of the live `dji_sys` shows
  `duss_event_register_dynamic_command(client, 0x54, 0x30, handler)` in
  `sys_platform_e1e_wm280_post_init` (`0x116480`; `mov w1,#0x54`, `mov w2,#0x30`).
- **`duss_event_shell msg_send` is the event path** (`libduml_frwk.so` `0x1a850c` calls
  `duss_event_send`), but `0x1c01` is the **local** `dji_sys` host and is absent from the
  MB route table. From the `0x3c` shell (self) → `-1007`; from `0xbc`/`0x8e` with
  `target_machine=0x900` → `-1007`; with `target_machine=0x0` → `e0`; raw DUML
  `0x54/0x30` → `e0`. No `SWARM:` log and no `md_upgrade` execution.
- **Missing primitive:** `duss_event_send_self` (present in `libduml_frwk.so`) or a
  loopback route for `0x1c01`; neither is exposed by `duss_event_shell`. `duss_shell`
  from `su:s0` is blocked by the same `/tmp` flock + rmlsync attr as on G3.
- **Consequence:** the `sys_perf` hooks remain the working cold-boot perma-root; the
  md-upgrade sink needs a local `duss_event_send_self` helper or an MB loopback route.
- **Operational hazard (observed twice, 2026-12-12):** `route_control` on the live
  `00/89` shell can drop the RNDIS/adb route and hang the USB gadget (RNDIS still pings,
  adbd and the MI4 bulk endpoint die). The route table is in-memory; a physical
  power-cycle restores it. Do not use `route_control` on a live USB session.
- **In-process self-send attempt (2026-12-14):** `tools/root/odji_patch_bl.c` finds the
  `msg_send` call site in `dji_sys` (`site=0x702b63650c`) but `PTRACE_ATTACH` from
  `dji_services` is denied (Yama absent; SELinux). `process_vm_writev`/`/proc/<pid>/mem`
  use the same check, so the in-process patch is blocked. The sink remains untriggerable
  from our host; the `sys_perf` hooks remain the perma-root.

## 8. Open / not verified

- Whether `/blackbox/system/md_upgrade.zip` is validated anywhere else in `dji_sys` (the
  static sweep found no other reference to the path or to `md_upgrade/upgrade_script.sh`).
- `agent_internal_script_upgrade`'s zip is written from a received session buffer — the
  `duss_file_trans` framing/ack sequence has not been reconstructed yet (same status as the
  `duss_event_shell` surface in `duml-and-duss.md`).
