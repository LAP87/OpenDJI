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
  directories, but its `0x50/0x10` subcmd `8` `import_exist` does execute
  `system("tar -xf \"<src>\" ./ -C \"/data/export/imported/\"")` on a
  host-supplied filename in `/data/export/exist/`; live on stock N3 `1000`
  (2026-12-23) that is a root-exec path when combined with the `0x8e`
  `duss_event_shell` `msg_send` DCS file-server upload and subcmd `2` copy
  (see §9).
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

## 8. Open / not verified

- Whether `/blackbox/system/md_upgrade.zip` is validated anywhere else in `dji_sys` (the
  static sweep found no other reference to the path or to `md_upgrade/upgrade_script.sh`).
- `agent_internal_script_upgrade`'s zip is written from a received session buffer — the
  `duss_file_trans` framing/ack sequence is partially reconstructed: op1/open/ACK
  suppression and the op1/op2/op3 upload sequence are documented in §9–§10;
  full negotiate/op6/op8/op10 live probes remain (same status as the
  `duss_event_shell` surface in `duml-and-duss.md`).

## 9. Live DCS tar traversal root entry (N3 1000, 2026-12-23)

| Field | Value |
|---|---|
| Device / build | N3 `e3t_zv300`, fw `01.00.1000`/build `32056`, stock Enforcing, active slot 1, boot_id `12a92066-f075-45d4-8086-d1be31aeb16c` |
| Entry | Host DUML `0x2a -> 0x8e` `duss_event_shell` `00/89` `msg_send host_id=0x1704 cmd_set=0x0 cmd_id=0x2a ...` (DCS `dji_config_store` file server) + `0x50/0x10` subcmd `2`/`8`; **not** `19/31` (closed on fw 1000) |
| Result | **LIVE** root ADB `uid=0 context=u:r:su:s0`; 16 `sys_perf` hooks fired in ~50 s (boot-id/log dir `0`), `service.adb.root=1` and `sys.usb.config` switched to `rndis,mass_storage,bulk,acm,adb` |
| Evidence | `/home/lenny/.opendji-safe/n3-1000-live-20261223/logs/` (`dcs-*.txt`, `root-adb-wait.txt`, `root-snapshot.txt`, `exploit-cleanup.txt`) and `backup/` |

**Protocol proven live:**

1. `0x8e` `msg_send` has a `0x3f0`-byte command-string limit (476-byte max DCS
   event payload for `cmd_set=0/0x2a`; 471 max data bytes after the 5-byte
   `[op][seq]` header). DCS `duss_file_trans` (`libduml_frwk.so`) expects 980
   bytes for non-last op2 chunks, but the last chunk of a transfer can be any
   remainder. Using op1 extension `[file_type=0][info_len=3][0][0][flags=0x02]`
   enables the extended ACK (`existing_size` at response offset 10) and
   append lseek for an existing file when `existing_size <= total_size`.
2. `open` uses arm64 `0x10042 = O_RDWR|O_CREAT|O_DIRECT` (not
   `O_DIRECTORY`); appends require the existing size to be 512-aligned. The
   working trick live-tested: upload a file in 512-byte blocks, each as a
   separate `op1(total=n*512)` + `op2(seq=0, 471 controlled bytes)` +
   `op3(md5(block))` transfer. DCS reads the last-chunk expected length 512
   from the event buffer; the 41 bytes past the supplied 471-byte op2 payload
   are zero, and op3 returned `00` on every block (verified for all 20 blocks
   of a 10,240-byte tar, `odji1.tar`, SHA-256 of the exact archive built
   offline). op3 MD5 is computed only over the bytes written by that transfer,
   not the whole appended file.
3. `0x50/0x10` subcmd `2` (`import_file`) with the full source path
   `/data/export/exported/odji1.tar` copied it to `/data/export/exist/odji1.tar`
   (response `00 02`; missing source returns `04 02`). Subcmd `8`
   (`import_exist`) with basename `odji1.tar` returned `07 08`: tar ran first
   (`tar -xf "/data/export/exist/odji1.tar" ./ -C "/data/export/imported/"`)
   and `pm_import_all` then failed on the empty imported dir. Toybox `tar`
   printed `drop` warnings and exited 1 but extracted all 17 traversal entries.
4. The tar entries `./../../../data/dji/b.sh` (mode 755) and
   `./../../../blackbox/system/sys_perf/{0..3}/ktop.log.999990{1..4};x=${PATH:0:1};sh ${x}data${x}dji${x}b.sh`
   resolved from `/data/export/imported/` to `/data/dji/b.sh` and the 16 hooks.
   `sys_perf_monitor` active dir 0 executed `b.sh` within ~50 s (scan cadence
   ~60 s), creating `/data/dji/odji_adb_lock`, setting `service.adb.root=1`,
   `service.adb.tcp.port=5555`, `sys.usb.config none`, sleeping 1, then setting
   `rndis,mass_storage,bulk,acm,adb`; the host saw N3 ADB at 13:22:32 UTC.

**Caveats and cleanup:** DCS upload/list helper returned empty `subcmd1` lists
for `.tar` names (its list path filters `.sur` names); subcmd2 copy responses
were used as the source-existence oracle. **2026-12-25 audit note:** the last
16:41 `1300` snapshot still had DCS/test residue in `/data/dji` (`b.sh`,
`odji_adb_lock`, `rearm_hooks.sh`, `test.sh`, `toybox_test`, `cfg/`, plus
`perma.log`) alongside approved `boot-adb.sh`/`usb_adb.sh`; live cleanup
removal and `/data/export/{exist,exported,imported}` + `/blackbox/upgrade/odji_*`
emptiness checks remain open. Root `su` is denied `/data/local/tmp` on `1300`
(`ls: Permission denied`), so staging uses `/data/local/odji`. The host
`n3_rescue.py` rearm hook-name drift (`99999001..04` vs `9999901..04`) is
fixed offline and checked by `tools/root/tests/test_n3_persistence_static.py`;
`dji_config_store` is `u:r:dji_services:s0`
and its tar child inherits that domain (not `su`), which is sufficient to
write `/data/dji` and `/blackbox/system/sys_perf` and to start the hook shell.
All exploit files/hooks/scripts and the `/blackbox/upgrade/odji_*` leftovers
from the earlier `dji_sys` upload probes were removed after root (see Phase 6
§8); no `/system`, partition, slot, env or bootloader writes were made.

**Defensive note:** the root cause is twofold: DCS trusts a filtered but
host-reachable filename in `/data/export/exist/` and passes it to unquoted-ish
`system("tar -xf ...")` with traversal accepted by toybox; and the
`0x8e` shell `msg_send` reaches DCS's file server despite `19/31` being closed.
On fw 1000 the practical host-triggerable root path is this chain unless DCS
is stopped/removed or the path filter/tar invocation is fixed. The same chain
was repeated live on stock N3 `1300`/38448 Enforcing on 2026-12-24 after the
A/B flash ([Phase 6 §11](phase6-offline-targets.md#11-n3-1300-live-validation-ab-flash-dcs-root-permissive-toggle-live-2026-12-24),
[selinux-and-injection](selinux-and-injection.md)).

## 10. DCS file-transfer `0x00/0x2a` op1/open correction and silent-response paths (STATIC)

| Field | Value |
|---|---|
| Method | **STATIC** decompilation of `libduml_frwk.so` on N3 `0900` and `1000` (`common_file_trans/duml_common_file_trans.c` in `/home/lenny/Projekt/opendji-archive/artifacts/{zv300-0900,fw-1000}/decomp/libduml_frwk.so.c` and `artifacts/campaign-2026-11-09/main/decomp/libduml_frwk/`); prior LIVE op1 probe received no DUML response |
| Scope | File-transfer request handler (`duss_file_trans_req`), open/write task, ACK response helper, filename/payload checks; no new live probe |

**Correction to op1/open ABI (STATIC):** Android AArch64 NDK `asm/fcntl.h`
defines `O_DIRECTORY=040000` (`0x4000`), `O_NOFOLLOW=0100000` (`0x8000`), and
`O_DIRECT=0200000` (`0x10000`). The `open()` call in
`duss_file_trans_open_dio` (`open(path, 0x10042, 0x180)`) is therefore
`O_RDWR | O_CREAT | O_DIRECT`, mode `0600`, **not** `O_DIRECTORY`. The earlier
x86/generic `fcntl` reading was wrong: a valid op1 targeting
`/blackbox/upgrade/<basename>` is expected to succeed and create the file at
open time, not fail at `open()` with `EINVAL`. There is no `O_TRUNC`; the file
is truncated to the declared `file_size` only when the receiver write task
completes (`ftruncate(fd, file_size)` in `duss_trans_write_task`). A successful
op1 creates/opens a 0-byte file (for a new path) and starts the receiver;
bytes arrive only with matching op2 data chunks.

**Filename, path and payload checks (STATIC):** `duss_file_trans_req` validates
the basename using `duss_file_name_is_valid`/the inline mask
`0x5400000000003`: ASCII `A-Za-z0-9` plus `-`, `.`, `[`, `]`, `_` (the log
text omits `-`/`[`/`]`). Slashes are rejected, so the target is restricted to
`/blackbox/upgrade/<basename>` with no subdirectory or traversal. The request
is then parsed by `duss_file_trans_parse_req_extend`: the baseline message
length must be at least `filename_len + 6` (equal length means no extension;
shorter logs `error msg length %d != %d` and returns without a response). For
the earlier probe with filename `odji_probe.txt` (len 15), the payload length
must be exactly `21` (`0x15`); a declared length that omits the trailing NUL
is rejected silently.

**Successful op1 response and ACK suppression (STATIC):** after `open()`,
`duss_file_trans_ack_init` prepares a 6-byte normal ACK (or `0x1d` for the
extended-ACK bit), `duss_trans_write_task_start` starts the receiver, state
becomes `1`, and `duss_event_resp_data_v2` sends the response. That helper
checks the request event attribute (`attr & 0x60`): when zero it logs
`not required ack, should not response! msg_id=0x%x, peer_host=0x%x,
this_host=0x%x` and returns `-0x3ef` without sending a frame;
`duss_file_trans_req` ignores that return and still logs success/returns 0.
`duss_event_resp_err_v2` uses the same suppression. Thus the strongest
explanation for the earlier live op1 silence is a request sent without the
ACK/response attribute (e.g. DUML `cmd_type 0x42` instead of REQ_ACK `0x40`) —
it can create the file and start the receiver while emitting no DUML response.
Other silent failure paths are `open()` failure (e.g. `O_DIRECT` rejected,
permissions, missing `/blackbox/upgrade`, SELinux) logging
`[TRANS]:open file failed`, ACK-timer/extension failure, write-task start
failure, and parse/post-init failure; earlier errors (init, clear resources,
invalid filename, path build) call `duss_event_resp_err_v2(..., 0xe3, ...)`,
which is also suppressed without ACK attr. `request_send` errors (`0xdd`,
`0xd6`) likewise require ACK attr.

**Primitive and remaining handler scope (STATIC):** op1 is a host-controlled
write primitive under `/blackbox/upgrade/` with the basename restriction above
and mode `0600`; it cannot create subdirectories/traverse, and there is no
direct exec from the file server (`dji_services` cannot execute
`system_data_file`). Impact depends on whether upgrade/agent flows later
consume `/blackbox/upgrade/<name>` (for example upgrade package names such as
`dji_system.bin`). Per the same handler analysis, op6 writes fixed
`/blackbox/info/list.json`, op8 downloads allowlisted files, op9 is control
only, op7 is a stub, and op10 negotiates; path filters block
`/blackbox/upgrade...` and `/..` for op6/op8 unless
`androidboot.secure_debug=1`. These other handlers were not re-probed live.

**Safe follow-up probes (planned, not executed; N3 offline):** use
`cmd_type=0x40` (REQ_ACK) for `NEGOTIATE` (`0a 01`), `LIST_COMMON`
(`/blackbox/info`), and `SEND_REQUEST` (`/blackbox/info/list.json`). For an
op1 test, send the exact 21-byte payload for `odji_probe.txt` and check
`/blackbox/upgrade/odji_probe.txt` existence/size immediately after op1
(before op2) to distinguish ACK suppression from open failure, then remove the
probe file. No such probe was run for this correction.


---

## 11. Persistence/OS/UI-mod static follow-up (2026-12-25, host-only)

No live hardware was used. Static/host fixes: `mods/api.h` state-dir helpers +
loader/mod paths; `install_mods.py`/`odji_ctl.py`/`odji_agent.sh` configurable
state + base64 root-shell pushes; `vendor_push.py` `--transport auto|rce|sys_perf`
+ base64 staging + mount-option parsing; `boot-adb.sh`/`mute-ui.sh`/`odji-ui.sh`
`ODJI_STATE_DIR` fallback; `perma_root_fast.py` asset paths and opt-in
`--clear-kill-switch`; `n3_rescue.py` exact `ktop.log.9999901..04` hook names +
base64 push fallback; `n3_auto_root.sh` `19/31`-closed back-off;
`n3_sdos_preflight.py` staged-vs-card payload drift check. Tests: mods
`make test-host`, `tools/root/tests` (including `test_vendor_push.py` and
`test_n3_persistence_static.py`), `tools/rescue/test_n3_rescue.py`,
`tools/kernel/test_n3_sdos_preflight.py`.

Remaining gates (need owned hardware/approval): pre-armed cold boot + kill
switch + OTA survival on `1000` slot 1 / `1300` slot 2; `/data/dji` DCS residue
cleanup audit; flat `/vendor` mod bring-up on `0900` then `1300` (`menu-inject`
refusal); dormant `md_upgrade.zip` `0x54/0x30` layout only; `1100` live unit;
SD-OS stress/card-absent/restore; BackgroundRecord/DVR and RecordStreamSink.
