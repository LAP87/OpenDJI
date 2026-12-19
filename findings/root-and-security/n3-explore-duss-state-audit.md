# N3 DUSS State Audit — Retroactive `cmd_id` Sweep Assessment (H11/R8) and `[SEC comm]` Log Stoppage Root Cause (R9)

Status: ✅ live read-only state snapshot 2026-12-19 16:10–16:26 device-local (≈host CET;
device clock ≈1 min ahead), ✅ preserved live evidence from earlier 2026-12-19 sessions, ⚠️ static RE of the
retained ZV300/e3t `01.00.0900` artifacts. Device: N3 goggles (ZV300/e3t), fw `01.00.0900`,
adb root `u:r:su:s0` via `ssh root@<lab-pi> 'adb shell …'`, no DUSS/DUML/TEE traffic and
no device writes in this audit.

Evidence labels used below:

- ✅ **live** — observed on the device during this audit with read-only adb commands (2026-12-19 16:10–16:26).
- ✅ **preserved-live** — recorded by earlier live runs on the same unit on 2026-12-19 and preserved under `~/goggles-backup/n3-oracles-20261219/`; not re-executed here.
- ⚠️ **static** — disassembly/decompilation of `dji_sec`, `libdji_secure.so`, `libduml_frwk.so`, `libduml_util.so` from the `zv300-0900` artifact set; addresses are ELF virtual addresses unless noted.
- 🧪 **inference/hypothesis** — explicitly marked where runtime state was not read directly.
- ❌ **scoped negative** — bounded by the tested conditions; see [Gaps](#6-gaps-and-limitations).

## 0. Executive summary

1. **The complete `0x00–0xFF` `cmd_id` sweep did not mutate device password, activation,
   secure-debug, license, DJICare, RPMB/anti-rollback or filesystem state** — every
   responding handler took an ack/error/read-only path with the fixed 8-byte payload
   `00 00 04 00 00 00 00 00`; preserved device logs confirm the actual handler paths and
   no state-changing log signatures. This extends and corrects the interim assessment in
   `trackR8-statechange.md:436-451` (see §3).
2. **The sweep did have one real side effect that was missed in R8 and is the root cause of
   R9:** the follow-up `0xe6–0xFF` sweep hit **cid `0xfa` (`duss_event_log_control`)** with
   `payload[0]=0x00, payload[1]=0x00` at ≈14:02:37 device time. In `dji_sec` this calls
   `duss_log_control(0, 0, 0)`, which sets the process-local DUSS logging-enable flag
   `DAT_001d3668` to **0** (⚠️ static, `libduml_util.so.c:8950-8953`). Both
   `duss_log_gen_head` and `duss_log_print` then suppress all DUSS logging in that process
   (`libduml_util.so.c:9232`, `:9323`). This silences every `[SEC comm]` line and every
   other DUSS log line from `dji_sec` pid 2750 from just after 14:02:36.798 onward, while the
   process stays alive and its DUSS endpoint keeps answering. It is **not** the in-process
   stall/deadlock hypothesized in `trackR9-logging.md:96-108`.
3. **R9 current state (✅ live 16:25:49):** `dji_sec` is running (`init.svc.dji_sec=running`,
   `dji.sec_service=1`), pid **2750** is alive (preserved round2 capture 16:02–16:03: State S,
   19 threads in normal waits, 19 threads total; no D-state thread), it still owns
   `@/duss/mb/0x1c04` via socket inode **36567** (unchanged since 14:50), and the endpoint
   was still responding at 16:03:19 (round2 probes). Logging is **not** going to another
   file: `system.log` is rotating normally every ~50 min (current rotation at 16:23:13) and
   actively growing (~16 KiB/s), but it contains **0** lines from pid 2750 after
   14:02:36.798 in all rotations since; other processes continue logging.
4. **Corrections to earlier text:** `findings/log/2026-12-19.md:47` and
   [n3-duss-raw-framing.md](n3-duss-raw-framing.md):183 speak of the "serving PID changed"/"PID
   2750 gone". PID 2750 is alive; `/proc/2750` returns **EACCES, not ENOENT** from the
   `su` shell. The endpoint did not rebind (inode 36567 throughout) and the owning pid is
   still 2750 (preserved round2 scan). The R9 stoppage is a logging-state mutation, not a
   process/PID change.

## 1. Scope, method, and sweep reconstruction

### 1.1 Fixed sweep payload and decoding

Payload sent at each cid (`duss/pi-duss-scripts-20261219.tgz` → `duss_sweep2.py`,
`duss_sweep3.py`):

```text
data=0x0000040000000000   (8 bytes, little-endian field view)
payload[0] = 0x00         subcmd / operation selector
payload[1] = 0x00         arg1 (notably the log-enable byte for cid 0xfa)
u16 @ +2   = 0x0004       inner length (for cid 0x36 length check)
payload[4] = 0x00         type/action byte used by several sub-handlers
payload[5] = 0x00
u32 @ +4   = 0x00000000
```

The message was delivered as
`DUML 00/89` → receiver `0x5D` (shell host `0x1d02`) →
`msg_send target_machine=0x0 host_id=0x1c04 cmd_set=0x00 cmd_id=0x<C> data=0x0000040000000000`
([n3-duss-raw-framing.md](n3-duss-raw-framing.md):149-166; `trackA2-duss-shell.md`).
The preserved sweep scripts confirm the exact payload and the per-cid 1.0 s polling
loop (`duss_sweep2.py`, `duss_sweep3.py` in the preserved tarball).

### 1.2 What actually ran, and preserved log confirmation

- **Wide sweep (`duss_sweep2.py`, `range(0x00,0x100)`):** response log preserved at
  `~/goggles-backup/n3-oracles-20261219/duss-cid-sweep.log` (19 lines: cids `00,01,0e,2a,
  32,33,36,51,74,89,8e,93,ae,be,bf,e0,e1,e2,e5`), **no terminator** and no `cid=fa` line.
  Device log `evidence-R9/logs/system.log.2` (12:34–13:53) confirms sweep messages 0x02–0xee
  arriving at dji_sec pid 1172 between **12:56:54** (cid 01 log at line 212433) and
  **13:00:56** (cid ee unknown-cid log), i.e. the wide run stopped before reaching `0xfa`.
  The script's 1.0 s drain loop matches the observed ~1.017 s per-cid cadence.
- **Follow-up sweep (`duss_sweep3.py`, `range(0xe6,0x100)`):** response log preserved at
  `~/goggles-backup/n3-oracles-20261219/duss/sweep3-cid-e6-ff.log`: **only** `cid=fa →
  peer=0x1c04 len=5 data=00`, then `SWEEP2 DONE`. Device log
  `evidence-R9/logs/system.log.1` (13:53–14:43) confirms e6–f9 arriving at dji_sec pid 2750
  from **14:02:15.820** (line 91617) to **14:02:36.203** (lines 95053–95057); the next cid
  in the script was `0xfa`, sent ≈14:02:37.2 (see §4.1).
- Together the two preserved runs cover the full `0x00–0xFF` cmd_id range; no single raw
  log contains all 256 lines, but the union is complete (the follow-up re-sent e6–ff after
  the wide run was interrupted around ee).

### 1.3 Dispatch model (recap, ⚠️ static)

`dji_sec` registers one static table at `0x19ae0` with **230 entries × 0x18 bytes**
(cmd_id 0–229 = `0x00–0xE5`) via `duss_event_create_client`; only **11 entries** are
non-empty: static handlers at `0x01, 0x0e, 0x2a (+B-handler for attr bit 7), 0x32, 0x36, 0x51,
0x74, 0xe0, 0xe1, 0xe2, 0xe5` (`trackR4-djisec-cmdmap.md:16-43,163-190`). The framework
registers 10 dynamic built-ins in `libduml_frwk.so` @ `0x272718`; for cmd_set 0 the reachable
keys are `0x00, 0x2f, 0x89, 0x8e, 0x8f, 0xaa, 0xbe, 0xbf, 0xfa` (0x51/0x05 is a separate
cmd_set and was never sent) (`trackR4-djisec-cmdmap.md:192-219`). Lookup checks the dynamic
hash table first (except flags bit3/static-first keys such as 0x00), then the static table;
any miss returns NULL → `duss_event_resp_err_v2(...,0xe0,...)` 1-byte default
(`trackR4-djisec-cmdmap.md:26-28,101-128,444-452`). Cmd_ids ≥230 (`0xE6–0xFF`) skip the
table and log `cmd_id >= cmd_desc_num` before the unknown-cid path (seen live in
`system.log.1:91613` etc.).

## 2. Classification of every responding cid

The table below covers every cid in the sweep response logs (20 listed entries including
three `peer=0x0 len=0` script anomalies) plus the dynamic built-ins that produced handler
logs without a non-default response line. “Reply” is from the preserved sweep logs;
“Handler evidence” is from preserved device logs for the actual sweep delivery and local
static RE. Default replies (1 byte `0xe0`) are suppressed by the sweep scripts and not
listed individually.

| cid | Dispatch / handler (ELF addr) | Behavior with `00 00 04 00 00 00 00 00` | Reply | State / side-effect verdict | Handler evidence |
|---|---|---|---|---|---|
| `0x00` | dynamic `duss_event_ping` @ `0x1a2500` | Echoes 8-byte payload via `duss_event_resp_data_v2` | 9 B (`00…`) | **None** (ephemeral echo; 8 B echo + wrapper byte) | No log; static `libduml_frwk.so.c` `duss_event_ping`; reply `duss-cid-sweep.log:1` |
| `0x01` | static `sys_common_dev_ver_get_handler` @ `0x9510` | Calls `dji_keyrepo_read_pack_version`, returns 30-byte version struct | 31 B | **Read-only**; logs `there is no keyrepo image` / version `00.00.0000` | `evidence-R9/logs/system.log.2:212433-212434` |
| `0x0e` | static `sec_heartbeat_command_general` @ `0xd920` | Logs heartbeat, returns 160 zero bytes | 161 B | **Read-only/no-op** stub | `.2:213414` (`heartbeat message received … subcmd [0x0]`) |
| `0x2a` | static `sys_common_general_file_trans_handler` @ `0x9650` | Global enable bytes at `0x1b5d8/0x1b5e8` are 0 → `resp_err(0xc0)`; file transfer not entered (handler B not selected: attr bit 7 clear) | 1 B `c0` | **None** (gated off; no file op) | `.2:215495` (`general file trans module isn't enabled`) |
| `0x2f` | dynamic `duss_trans_diag_event` @ `0x1a0240` | `payload[0]=0` hits default branch: logs fatal `unknow trans_diag->op type 0`, returns `-1011` | no non-default line (error/default path) | **None** | `.2:215974-215975` (`msg_id=0x2f`, `-1011`) |
| `0x32` | static `sec_act_command_general` @ `0xd810` → lib `sec_cmd_act_command_handler` @ `0x27320` | `payload[0]=0` → fixed ack `resp[0]=3, *resp_len=1`; no ops call | 2 B | **None** — no activation/reboot/RPMB op; logs `message received … subcmd [0x0]` | `.2:216200` |
| `0x33` | none (static table empty, no dynamic entry) | Framework lookup miss → `-1010`; sweep script reported `peer=0x0 len=0` (report/transport artifact, not a handler reply) | — | **None** — no handler executed | `.2:216261-216265` (msg 0x33 from `0x1d02` to `1c04`, `-1010`) |
| `0x36` | static `sec_comm_command_handler` @ `0xb4f0` → lib `sec_cmd_comm_event_handler` @ `0x28980` | len 8 ≥ 4 and ≥ inner_len(4)+4 passes; `payload[0]=0` not in {3,4,5,6} → default `resp[0]=0xc0, *resp_len=1` | 1 B `c0` | **None** — anti-rollback/network/rpmb_clear/license sub-handlers never reached | `.2:216494-216496` (`subcmd(0x00) received` → `unsupport` → `0xc0`) |
| `0x51` | static `sys_sec_djicare_req_rc_sn_chipid_receive` @ `0x10fc0` | `payload[0]=0` neither 0x04 (product SN) nor 0x02 (chip UUID) → logs `Get sn pattern not supported`, `resp_err(0xe3)` | 1 B `e3` | **None** — no `amt_get_uuid`/SN read or DJICare write | `.2:218520-218521` |
| `0x74` | static `sec_dp_command_general` @ `0x13380` → lib `sec_cmd_dp_command_handler` @ `0x2d840` | `payload[0]=0` → fixed ack `resp[0]=1, *resp_len=4`; no role/ops call, no password parse | 5 B | **None** — device-password ops/store untouched; logs `message received … subcmd [0x0]` | `.2:221134` |
| `0x89` | dynamic `duss_event_shell` @ `0x1a2570` | Payload first byte is NUL; `strlen(__s)==0` → logs `SHELL: invalid parameters`, returns `0xe3`; no token parsing/exec | 1 B `e3` | **None** — no shell command executed | `.2:222706-222707` |
| `0x8e` | dynamic `duss_event_query_msg_stats` @ `0x19f080` | `payload[0]=0` but `payload_len=8 != 0x0e` → logs `QUERY_MSG_STATS msg len 8 doesn't match!` → `resp_err_v2(0xe3)` | 1 B `e3` | **None** (read-only query rejected on length) | `.2:223080` |
| `0x8f` | dynamic `duss_event_common_route_switch` @ `0x1a9460` | `payload[0]=0` not 3/4 → logs `RS: unsupport rs command :0`, returns error; no route switch | no non-default line | **None** | `.2:223148` |
| `0x93` | none | Framework `-1010`; sweep script reported `peer=0x0 len=0` (report artifact) | — | **None** | `.2:223440` (`msg_id=0x93`, `-1010`) |
| `0xaa` | dynamic `duss_event_node_sniffer_req` @ `0x1aa460` | `payload[0]=0` invite path; no sniffer channels (`all_num 0`), node table empty → forward error `-1007`; only in-message byte increment at `msg+0x19` | no non-default line | **None persistent** — no forwarding/channel/node-table change | `.2:225173-225176` |
| `0xae` | none | Framework `-1010`; sweep script reported `peer=0x0 len=0` (report artifact) | — | **None** | `.2:225473` (`msg_id=0xae`, `-1010`) |
| `0xbe` | dynamic `duss_event_availability_field_manage` @ `0x19f340` | RS manager unsupported global → logs `rs manager not supported, this host: 1c04`, `resp_err(0xd6)`; no `rs_manager_*` call | 1 B `d6` | **None** | `.2:226665` |
| `0xbf` | dynamic `duss_event_availability_node_manage` @ `0x19f870` | Same unsupported gate → `resp_err(0xd6)` | 1 B `d6` | **None** | `.2:226735` |
| `0xe0` | static `sec_dbg_command_misc_handler` @ `0xa1f0` → lib `sec_cmd_dbg_misc_event_handler` @ `0x2b440` | `subcmd = u16 @ payload[0..1] = 0`; case 0 requires len > 39; len 8 fails → logs `input length(8) is shorter than the size need`, ret `0xe4` → wrapper `0xe3`; no crypto call | 1 B `e3` | **None** — no debug message generated/notification hook | `.2:229223-229225` |
| `0xe1` | static `sec_dbg_command_req_handler` @ `0xa430` → lib `sec_cmd_dbg_req_event_handler` @ `0x2bae0` (master) | len 8 > 7 proceeds; `*resp_len=39`; `u32 @ payload+4 == 0` → `dev_info_get_product_sn` (master; slave uses chip SN) + `sec_tee_amt_get_nonce_4Byte()` → `amt_get_nonce` (AMT secure-chip query) into response | 39 B | **Read-only normal-world**; **residual:** secure-chip nonce query may advance an internal chip counter (not observable here, outside binaries) | `.2:229303` (`request message received`); static `libdji_secure.so.c:9887-9937`, `:62530-62546` |
| `0xe2` | static `sec_dbg_command_auth_handler` @ `0xa630` → lib `sec_cmd_dbg_auth_event_handler` @ `0x2bd00` | len 8 ≤ 0xb3 → rejects, logs `input length(8) is shorter than needed`, ret `0xe4` → wrapper `0xe3`; `check_onetime_auth_msg` and `hook_after_debug_on` never reached | 1 B `e3` | **None** — debug unlock/auth path not reached | `.2:229368-229370` |
| `0xe5` | static `sys_sec_djicare_gls_general` @ `0xf8b0` | `payload[0]=0` not in {3,0x10,0x12,0x17,0x43,0xff} → logs `illegal CMD id 0x0`, `resp_err(0xe3)`; gate open (production) but no sub-handler called | 1 B `e3` | **None** — no `write_whitelist`/loss-verify/rcinfo call | `.2:229584-229585` |
| **`0xfa`** | **dynamic `duss_event_log_control` @ `0x1a90e0`** | `payload[0]=0`, `payload[1]=0` → `duss_log_control(0,0,0)`: sets process-local `DAT_001d3668 = (arg1 != 0) = 0`; returns `resp_data` 4 bytes (`local_d4=payload[1]=0`) | **5 B `00…`** | **⚠️ PROCESS-LOCAL STATE CHANGED:** DUSS logging disabled in `dji_sec` pid 2750. **No persistent device/security state**; reversible by `0xfa` `payload[1]≠0` or process restart. **Follow-up sweep only** (not in `duss-cid-sweep.log`; line 1 of `sweep3-cid-e6-ff.log`). | Static `libduml_frwk.so.c:149179-149264`; `libduml_util.so.c:8929-8953,9212-9235,9297-9335`; timing §4 |
| other `0x00–0xFF` | none (static entry zero / cmd_id ≥ 230) | Framework lookup miss → `-1010`/default 1-byte `0xe0` (`trackR4-djisec-cmdmap.md:26-28,444-452`); no handler body | default `e0` (suppressed) | **None** | `.2` unknown-cid log stream 12:56:55–13:00:56; `.1:91613-95057` for e6–f9 |

**Additional dynamic built-ins not hit by cmd_set 0:** `0x00510005` (`cmd_set=0x51`, cid 0x05
`duss_event_wl_route_switch`) is unreachable by a cmd_set-0 sweep and was not sent
(`trackR4-djisec-cmdmap.md:210`). All remaining sweep entries had empty static table slots
(219 of 230) and no dynamic entry; they took only the framework default path.

## 3. Retroactive risk assessment (H10/H11/R8)

### 3.1 Per-state-domain verdict

| State domain | Reachable path in sweep? | Verdict | Key evidence |
|---|---|---|---|
| Device password store (`cid 0x74`, `plt_access_control_device_password`) | No: `payload[0]=0` → fixed ack at `0x2d97c`; no ops pointer call | **Not mutated** | Static `trackR8-statechange.md:42-144,437-451`; live 5 B reply `duss-cid-sweep.log:9`; log `.2:221134` subcmd 0 only |
| Activation / RPMB area counter (`cid 0x32`) | No: `payload[0]=0` → fixed ack at `0x273a0`; no `0x3f` trail-times/RPMB write, no reboot/onetime | **Not mutated** | Static `trackR8-statechange.md:146-226`; live 2 B reply; log `.2:216200` |
| Secure debug (`cid 0xe0/0xe1/0xe2`) | `0xe0` len 8 fails case-0 len>39; `0xe2` len 8 fails ≥180; `0xe1` is read-only SN+nonce response | **Not mutated** (no debug enable/auth hook); residual `amt_get_nonce` query | Static `trackR8-statechange.md:229-297`; logs `.2:229223-229225,229303,229368-229370`; live replies e3/39 B/e3 |
| Anti-rollback / RPMB clear / license (`cid 0x36` subcmds 3/5/6) | No: `payload[0]=0` → default `resp[0]=0xc0`; subcmd dispatch requires payload[0]=3/5/6 | **Not mutated** | Static `trackR4-djisec-cmdmap.md:253-349`; live 1 B c0; log `.2:216494-216496` |
| Cert/network ops (`cid 0x36` subcmd 4 selectors incl. RSA sign/device secret) | No in sweep: subcmd 4 never selected. (The later deliberate selector-0x20 probe `duss-s4secret-dump-20261219.txt` is a separate read-only derivative-oracle probe, not part of the sweep.) | **Not mutated by sweep** | `trackR4-djisec-cmdmap.md:375-440`; `n3-duss-raw-framing.md:183-187` |
| DJICare whitelist / loss-verify (`cid 0xe5`) | No: `payload[0]=0` illegal cmd → error before any sub-handler | **Not mutated** | Static `trackR8-statechange.md:299-349`; live 1 B e3; log `.2:229584-229585` |
| File transfer / filesystem (`cid 0x2a`) | No: disabled globals return 0xc0 before file-transfer entry | **Not mutated** | Static `dji_sec.c` `sys_common_general_file_trans_handler`; log `.2:215495`; live 1 B c0 |
| DUSS logging state (`cid 0xfa`) | **Yes, in follow-up sweep only:** `payload[0]=0,payload[1]=0` → `duss_log_control(0,0,0)` sets `DAT_001d3668=0` | **Process-local logging disabled** (no persistent storage); root cause of R9 | Static `libduml_frwk.so.c:149179-149264`, `libduml_util.so.c:8929-8953,9232,9323`; live `sweep3-cid-e6-ff.log:1`; timing §4.1 |
| Framework / transport state | Ping echo, stats/query rejected, route-switch rejected, sniffer invite found no channel/node table, availability unsupported; only in-memory message counters/logs (normal traffic) | **No persistent mutation**; `0xaa` touched only its message buffer (`msg+0x19 += 1`) and failed to forward | Static `libduml_frwk.so.c` handlers; logs `.2:222706,223080,223148,225173-225176,226665,226735` |
| Secure element | `cid 0xe1` calls `amt_get_nonce` once per sweep hit | **Low residual uncertainty:** no normal-world state changed; whether the AMT chip's internal nonce counter/state is affected is outside these binaries and was not observed | `trackR8-statechange.md:446`; `libdji_secure.so.c:9887-9937` |

### 3.2 Anomaly checks in preserved logs

- **No dji_sec crash/tombstone around either sweep.** `trackR9-logging.md:44-65,74-82`
  records no `Fatal signal`/`has died`/`SIGSEGV`/`dji_sec` tombstones across all rotations;
  first sweep process pid 1172 continued logging/responding until the later boot; second
  sweep process pid 2750 continued responding after 14:02:37 (round2 probes 16:03).
- **Context changes that were not sweep effects:** the device rebooted at ≈13:41:07 between
  the first and second sweeps (`boot_index 570`; `persist.sys.boot.reason=reboot,sysmode`;
  `trackR9-logging.md:28`), and at 14:00:44.5/45.5 another session's `dji.sec_service`
  1→0→1 toggle SIGKILLed pid 951 and started pid 2750
  (`evidence-R9/kmsg2.log:2687-2697`; `trackR9-logging.md:32-34`). No causal link between
  the first sweep and the 13:41 reboot is established; there is no crash signature. The
  14:00 toggle was deliberate external activity, not the sweep.
- **Deliberate, non-sweep subcmd-6 probes at 13:01:04** hit `sec_comm` subcmd 6 with
  `payload[4]=0` and failed `[SEC COMM LIC AUTH] illegal type_cmd_id 0x0` before any license
  action (`.2:230787-230792`); they are not part of the fixed-payload sweep but are worth
  noting for completeness. No license state mutation path was reached.
- **After the 14:02 fa hit:** zero pid-2750 lines in all rotations after 14:02:36.798;
  `/blackbox/system/system.log` keeps growing with other pids; socket inode 36567
  unchanged; round2 probes at 16:03 succeed. This pattern is consistent with logging
  suppression only, not with a crash, hang, file-full, or log-pipeline failure.

## 4. R9 — why `[SEC comm]` logging stopped after 14:02

### 4.1 Timeline and causal chain (device-local logcat time)

| Time | Event | Evidence |
|---|---|---|
| 13:53:44–14:43:23 | Rotation captured as `evidence-R9/logs/system.log.1` at 15:52 snapshot (now `/blackbox/system/system.log.3` after later rotations) contains all current-boot pid-2750 lines | `evidence-R9/logs/system.log.1` line count 521 pid-2750 lines |
| 14:00:44.5–45.5 | `dji.sec_service` 1→0→1 toggle: pid 951 SIGKILLed, pid 2750 started | `evidence-R9/kmsg2.log:2687-2697`; `trackR9-logging.md:32-34` |
| 14:00:45.859 | First pid 2750 log line; startup config missing warnings | `system.log.1:75470` |
| 14:02:05.209–.211 | Last `[SEC comm]` lines: `subcmd(0x00) received, seq_id=0x0` → `unsupport subcmd(0x00)` → `succeed with result 0xc0` (a probe, cid 0x36 subcmd 0) | `system.log.1:89556-89561`; `trackR9-logging.md:35` |
| 14:02:15.820 → 14:02:36.203 | Follow-up sweep `duss_sweep3.py` delivers cids `0xe6…0xf9` to pid 2750 (~1.02 s cadence); f9 is last logged unknown-cid event | `system.log.1:91617,95053-95057`; sweep log `sweep3-cid-e6-ff.log:1` |
| ≈14:02:37.2 | Next script iteration sends **cid `0xfa`** with `data=0x0000040000000000`. The preserved sweep output records `cid=fa -> peer=0x1c04 len=5 data=00` (`sweep3-cid-e6-ff.log:1`). The cadence places its arrival right after f9 (≈1.0 s after 14:02:36.203). | preserved `sweep3-cid-e6-ff.log`; cadence from `system.log.1:91617-95057` |
| **14:02:36.798** | Last log line from pid 2750 ever: `[SEC DUSS] sending message failed, host=804, msg_id=e5, subcmd=ff, result=-1002` (thread 2784) | `system.log.1:95178`; next line 95179 is another pid 3 ms later, so logging pipeline is healthy |
| after 14:02:36.798 | Zero lines from pid 2750 in `.1` from line 95179→end and in every later rotation; expected autonomous DJICare retry ~14:02:37.6 and DP state logs never appear | `system.log.1`; live counts 16:25: current 0, `.1` 0, `.2` 0, `.3` 521 (`/blackbox/system/system.log*`) |
| 16:03:19 | Round2 response probes hit 0x1c04 successfully (no logs emitted): cid 0x36→e3, 0x01→31 B, 0x51 subcmd 02→12 B, 0x51 subcmd 04→17 B, 0x8e→e3 | `duss/round2-20261219/round2-probes.log:1-5` |
| 16:02–16:03 | Preserved scan identifies pid 2750 as owner of socket inode 36567; status State S, 19 threads; wchan threads: 4× `hrtimer_nanosleep`, 9× `futex_wait_queue_me`, 2× `ep_poll`, 4× `__skb_wait_for_more_packets` (normal waits, no D-state) | `duss/round2-20261219/pid2750-status.txt:1-25`, `pid2750-wchan.txt`, `pid2750-scan.txt:1-24` |

### 4.2 Static mechanism (why cid 0xfa silences the process)

All addresses below are ELF vaddrs for the retained `zv300-0900` artifacts; the Ghidra
decompilation text prefixes addresses with image base `0x100000` (e.g. decomp
`@ 002a90e0` = ELF `0x1a90e0`).

1. Dynamic built-in key `0x000000fa` maps to `duss_event_log_control` @ ELF `0x1a90e0`
   (`trackR4-djisec-cmdmap.md:209`; `libduml_frwk.asm:241468`).
2. `duss_event_log_control` reads `payload[0] = *(u8 *)(msg + 0x14)` into `uVar2`.
   For `payload[0]=0` it takes `case 0` (same arm as 8): reads `payload[1] = *(u8 *)(msg + 0x15)`
   into `uVar7` and calls `duss_log_control(uVar2=0, uVar5=payload[1]=0, uVar6=0)`
   (⚠️ static, `decomp/libduml_frwk.so.c:149198-149239`).
3. In `duss_log_control` @ ELF `0x4e920`, `case 0` executes
   `DAT_001d3668 = (param_2 != 0)` (`decomp/libduml_util.so.c:8949-8953`; asm
   `aarch64-linux-gnu-objdump` at `0x4e978`). With `param_2=0` this sets the process-local
   enable flag to **0** and returns 0.
4. `duss_event_log_control` then returns `duss_event_resp_data(..., &local_d4, 4)` where
   `local_d4 = uVar7 = payload[1] = 0` (`decomp/libduml_frwk.so.c:149234-149247`). That gives
   the observed **5-byte** reply (wrapper/status + 4 zero bytes) matching
   `sweep3-cid-e6-ff.log:1` (`len=5 data=00`).
5. The flag `DAT_001d3668` gates both log paths in `libduml_util.so`:
   - `duss_log_gen_head` only formats a head if `param_1 < 0x8c && DAT_001d3668 != 0`
     (`decomp/libduml_util.so.c:9232`; if 0 returns 0);
   - `duss_log_print` only invokes the registered output callback if
     `DAT_001d3668 != 0` and level passes (`decomp/libduml_util.so.c:9323-9329`).
   Callers in `dji_sec` follow `if (duss_log_gen_head(...) != 0) duss_log_print(...)` — e.g.
   `sec_comm_command_handler` at ELF `0xb580` / `0xb5a4` calls both PLT functions for the
   `[SEC comm]` line (`dji_sec.asm` lines 2542–2550), and the framework/DP/DJICare/debug
   handlers use the same pair. With the flag at 0, **no** DUSS log is generated or printed
   anywhere in that process, regardless of tag/level/logd.
6. `DAT_001d3668` is a BSS variable in the `libduml_util.so` mapping of **each process**;
   disabling it in `dji_sec` does not affect other processes (observed: DUSS4A lines from
   pid 898 etc. continue uninterrupted after 14:02:36.798). It is not persisted; a process
   restart or a later `0xfa` with `payload[1] != 0` would set it back to 1.

**Causal confidence:** the static path is deterministic and the live timing is exact
(last pre-fa pid-2750 log 14:02:36.798; fa sent ≈14:02:37.2; next periodic log expected
≈14:02:37.6 absent; only fa's 5-byte success response appears in the follow-up log; zero
pid-2750 lines for >2 h while the endpoint responds). This supersedes H1 in
`trackR9-logging.md:96-108` (in-process stall/deadlock). Direct runtime memory inspection of
`DAT_001d3668` was not possible (see gaps); the conclusion is a high-confidence causal
inference from static code + preserved logs/timing, not a byte-read of process memory.

### 4.3 Live current-state verification (2026-12-19 16:25:49 device-local)

Commands were run as `ssh -o BatchMode=yes root@<lab-pi> "adb shell '…'"` with only
read-only commands (`date`, `uptime`, `getprop`, `grep`, `ls`, `stat`, `head`, `tail`, `cat`,
`/proc` reads). No properties toggled, no services restarted, no DUSS/DUML/TEE messages sent.

| Check | Live result | Interpretation |
|---|---|---|
| Device clock / uptime | `Sat Dec 19 16:25:49 GMT 2026`; `up 2:44, load average: 10.24, 11.62, 11.43` | Device-local clock ≈1 min ahead of Pi CET; no reboot since 13:41 boot (`trackR9:28`) |
| Service props | `getprop dji.sec_service` → `1`; `getprop init.svc.dji_sec` → `running`; filtered getprop shows `dji.sec.amt.init.sync=1` | Service enabled/running (boot-time start log 14:00:45.5); `dji.sec.amt.init.sync=1` set by `sec_dbg_entry` at startup |
| PID / start time | Current `su` shell `/proc/2750/status`, `/proc/2750/wchan`, `/proc/2750/fd`, `ls -ld /proc/2750` all → **Permission denied (EACCES)**. Preserved round2 capture (16:02–16:03): `/proc/2750/status` `Name: dji_sec`, `State: S (sleeping)`, `Pid: 2750`, `PPid: 1`, `Uid: 0`, `Threads: 19`; `pid2750-scan.txt` owner `/proc/2750 /system/bin/dji_sec`, fd 7 → `socket:[36567]`; thread wchan counts 4/9/2/4 normal waits | PID 2750 alive at 16:02–16:03; `EACCES` is SELinux denial (not ENOENT). Exact `starttime` ticks not captured; derived start from kmsg init event at boot+1178.543 s = **14:00:45.5** device time, first pid-2750 log at 14:00:45.859 (`system.log.1:75470`). **`ro.boottime.dji_sec=4371299738`** is the initial boot-time service start (4.371 s after boot) and does **not** represent the current pid 2750 instance. |
| Endpoint | `/proc/net/unix` at 16:10, 16:23, 16:25: `0000000031efeb3e: 00000002 00000000 00000000 0002 01 36567 @/duss/mb/0x1c04` (one binder); same inode 36567 in round2 16:03 and in `trackR9` samples 14:50–15:27 | Endpoint exists and has not been rebound since at least 14:50; owner pid 2750 (round2 scan) |
| Responding? | **No live probes sent by this audit** (rule). Last preserved live probes at **16:03:19** (`round2-probes.log:1-5`): cid 0x36 payload `04000a0010000100000001000000` → 1 B `e3`; cid 0x01 → 31 B (`0012…`); cid 0x51 subcmd 0x02 → 12 B `000900<chip-sn>`; cid 0x51 subcmd 0x04 → 17 B `000e00384841584d424630303133364a58`; cid 0x8e → 1 B `e3`; `ROUND2 DONE` | Endpoint was functional/responding after logging stopped; no `[SEC comm]` log lines were produced because logging is disabled |
| Log rotation | Live 16:25: `/blackbox/system/system.log` current (starts `12-19 16:23:13.713`), `.1` 15:33:22–16:23:13 (67,108,877 B), `.2` 14:43:23–15:33:22 (67,108,887 B), `.3` 13:53:44–14:43:23 (67,108,959 B), `.4` 12:34:05–13:53:44, `.5` 11:44:28–12:34:05 | Normal `logcat -r65536 -n5` rotation every ~50 min; no truncation/rotation fault. Preserved 15:52 copies have older rotation names (`.1`=13:53–14:43, `.2`=12:34–13:53). |
| `system.log` mtime/growth | 16:23:40: 600,179 B (`system.log`, new rotation); 16:25:49: 3,507,089 B, mtime `16:25:49.709` | Actively growing (~16 KiB/s); other pids logging continuously (tail at 16:25:49 is pid 941 DUSS6F); no global logging stop |
| `[SEC comm]` / pid-2750 counts | Live `grep -c -F '[SEC comm]'`: current **0**, `.1` **0**, `.2` **0**, `.3` **4**; live `grep -c ' 2750 '`: current **0**, `.1` **0**, `.2` **0**, `.3` **521** | All post-14:02:36.798 pid-2750 logs absent; the 4 `[SEC comm]` lines in `.3` are the 14:00:46 subscribe + 14:02:05 probe (3 lines), all before the disable |
| Other files? | Inspected `/blackbox/system/{upgrade.log,df00.log,dfall00.log,kmsg.log,teec.log}` and `/data/dji/{dbg.log,deploy.log}`: **no** `[SEC comm]` matches; `/data/dji/dbg.log` 0 B at 16:25 (33 B at 16:10; unrelated/shared-device activity); `/blackbox/logs` last updated Nov 2026 | No evidence logging moved to another file; static mechanism shows `duss_log_print` suppresses the callback before any sink, so no destination receives dji_sec DUSS logs while the flag is 0. Scope: not an exhaustive filesystem scan. |
| Shared-device activity | `/data/local/tmp` has other-session files updated 16:07–16:10 (`cmd25_sweep.sh`, `oracle_batch.log`); `probe.log` lists `/dev/n3k/deploy.sh`; load average ~10–12 | Other agents are active; coordinate before any state-changing action (H13) |

## 5. Safe next steps

### 5.1 Read-only device-state verification proposals (not executed; no writes)

These are read-only checks to close the residual gaps. DUSS/TA probes are still messages to
device services and require operator approval under the standing rules; nothing below was
sent by this audit. Prefer the no-message checks first.

**No-message checks (safe immediately):**
- Re-check `getprop dji.sec_service`, `getprop init.svc.dji_sec`, `/proc/net/unix` entry for
  `@/duss/mb/0x1c04` and its inode; watch for unexpected reboot/start events in
  `/blackbox/system/kmsg.log` (read-only) and `/proc/uptime` from a less-confined domain if
  available.
- Continue observing `/blackbox/system/system.log` rotation/growth and counts of pid 2750 /
  `[SEC comm]` after any approved logging re-enable (see §5.2).
- Read-only compare of `/data` config files against the preserved baseline
  `~/goggles-backup/n3-oracles-20261219/live-survey/` (`ms_setting.json`, `us.db`,
  `us_factory.db`, `us_uav.db`, `nfz.db`, `temp_0000.xml`) and `ls -l` of `/data/dji`,
  `/data/dji/cfg`, `/data/dji/amt`, `/blackbox/system/tombstones` to confirm no unexpected
  file creation/modification around the sweep timestamps; do not write to the device.
- Check `/blackbox/system/tombstones` newest mtime and grep kmsg/system.log for kill/OOM/
  fatal signatures (trackR9 already found none; a fresh read-only check confirms no
  post-sweep crash).

**Operator-approved read-only DUSS/TA probes (response-based; do not use sweep loops):**
- **Endpoint liveness / keyrepo:** `cid=0x01` (static read-only 31-byte version; expected
  `00.00.0000` / no keyrepo image) or `cid=0x0e` (read-only heartbeat, 161 bytes). These have
  no state-changing side effects and avoid 0xfa.
- **Device-password state:** TA cmd **115 `plt_access_control_device_password_state`**
  (read-only; already live-observed `ret=0xffffffff, value.a=0` in
  [n3-live-oracles-2026-12-19.md](n3-live-oracles-2026-12-19.md):97). Alternatively DUSS
  `cid=0x74 subcmd 0x21` (`get_pw_state`, read-only 99-byte response, master role — startup
  logs confirm master device at `system.log.1:75634`), only after reviewing
  `trackR8-statechange.md:92-120,138-144`.
- **Activation state:** DUSS `cid=0x32 subcmd 0x31` read-only 59-byte info response
  (product SN, active time via RPMB read, module map, active state; static
  `trackR8-statechange.md:156-226`) and/or `subcmd 0x37` read-only init check; avoid `0x38`,
  `0x39`, `0x3f` type 0. The startup log already showed `core board active state is [true]`
  for the current boot before the sweep (`system.log.1:76505`, 14:00:51).
- **Secure-debug state:** DUSS `cid=0xe0 subcmd 2` (`dji_get_unrd` secure-debug count,
  read-only, 5-byte response, `trackR8-statechange.md:234-249,290-297`) or the TA read-only
  state-gated probe cmd 33 types 1/2 (already live-observed `0xffffffff` =
  `sec_debug_state=0`, [n3-live-oracles-2026-12-19.md](n3-live-oracles-2026-12-19.md):98).
  Do **not** send a ≥180-byte `0xe2` auth message.
- **License state:** TA cmd **95 `lock_license_get`** read-only (already live-observed ret=0,
  256 zero bytes — no license provisioned,
  [n3-live-oracles-2026-12-19.md](n3-live-oracles-2026-12-19.md):94); optional DUSS
  `cid=0x36 subcmd 6` `get_state` path (`payload[4]=3, payload[6]=3`, read-only per
  `trackR8-statechange.md:393-412`) only if exact framing is reviewed first — it shares the
  license handler, so prefer the TA path.
- **DJICare whitelist/loss-verify:** no direct read-only getter is present in the mapped
  `cid=0xe5` table; `subcmd 0xff` is an echo only, `0x10` generates a request message, and
  `0x12` is the write. Rely on the static proof that `payload[0]=0` is rejected before any
  sub-handler (`trackR8-statechange.md:299-349`) plus the absence of whitelist/config file
  changes in the read-only filesystem comparison; do not send `0xe5` subcmd `0x12`.
- **Cert/network:** not needed for the sweep assessment (subcmd 4 was never reached);
  `duss-s4secret-dump-20261219.txt` records the separate read-only selector-0x20 oracle
  probe.

### 5.2 How to resume log-based verification

1. **Preferred low-impact re-enable (requires operator approval; not fired here):** send one
   DUML `00/89` shell `msg_send` to `host_id=0x1c04`, `cmd_set=0x00`, `cmd_id=0xfa` with
   `data=0x0001040000000000` (payload[0]=0x00 log-control op, **payload[1]=0x01**). Static
   effect: `duss_event_log_control` case 0 calls `duss_log_control(0,1,0)` → sets
   `DAT_001d3668=1` in `dji_sec`; response is 5 bytes with data `01 00 00 00` (wrapper byte +
   value). This changes only the process-local logging-enable flag (no persistent/device
   security state) and is reversible with `payload[1]=0` or process restart. It is still a
   DUSS message and a state change to process-local logging, so it needs operator approval
   and coordination under H13; verify endpoint ownership first.
2. **Verify logging resumed:** after the approved re-enable, send one read-only
   `cid=0x36 subcmd 0x00` probe (`data=0x0000040000000000`, the same safely inert 8-byte
   payload used for the sweep's cid 0x36) and check the new `/blackbox/system/system.log`
   for lines from the current `dji_sec` PID:
   `[SEC comm] subcmd(0x00) received, seq_id=…` → `unsupport subcmd(0x00)` → `succeed with
   result 0xc0`. Autonomous `[SEC DJICare RC]` / `[SEC DP]` / framework logs should also
   resume immediately (they are periodic and were suppressed since 14:02:36.798).
3. **Alternative fallback:** a `dji.sec_service` 0→1 toggle restarts `dji_sec` and resets the
   flag, but SIGKILLs pid 2750, causes endpoint downtime, and has the EADDRINUSE risk
   discussed in `trackR9-logging.md:112-140`; only in a coordinated maintenance window and
   only if the `0xfa` re-enable is unavailable. A restart does not prevent recurrence if a
   future sweep again sends `0xfa` with `payload[1]=0`.
4. **Prevent recurrence:** update the H11 sweep rule / hazard register to exclude `0xfa`
   from blind sweeps, or if log control is ever probed deliberately, keep `payload[1]=1`
   (enabled) never `0`; note that `0xfa` is an unauthenticated process-local log-suppression
   primitive for any reachable DUSS client. Also correct the “PID 2750 gone / serving PID
   changed” wording in the 2026-12-19 log and raw-framing note.
5. **Shared-file follow-up (not done here per write scope):** link this audit from
   [n3-operational-hazards.md](n3-operational-hazards.md) H10/H11/R8/R9, and from
   `findings/log/2026-12-19.md`; update the open-items list once reviewed.

## 6. Gaps and limitations

- **No runtime memory read of `DAT_001d3668`.** The R9 root cause is a deterministic static
  mechanism plus exact timing/log correlation; direct inspection of pid 2750 memory was not
  available from the `su` shell and was not attempted via other privileged contexts.
- **Live `/proc/2750` is EACCES from `u:r:su:s0`.** The detailed pid-2750 status/fd/wchan/owner
  evidence at 16:02–16:03 comes from the preserved `duss/round2-20261219/` capture; the
  provenance/method used to obtain that privileged read (different SELinux domain/console/
  RCE) is not documented in the preserved files and was not re-run here (RCE/DUML traffic is
  outside this audit's permitted commands). `starttime` ticks (`/proc/2750/stat` field 22)
  were not captured; start time is derived from the init kmsg event and first log line.
- **Artifact/build match:** `dji_sec`, `libdji_secure.so` and `libduml_frwk.so` in `/tmp/zv900`
  match the `opendji-archive/artifacts/zv300-0900` hashes (`dji_sec`
  `29b9bfdb…`, `libdji_secure` `5fb0a572…`, `libduml_frwk` `9196f88c…`). The static
  `libduml_util.so` analysis uses the same `zv300-0900` archive artifact
  (`de029c0f…`); it was not hash-compared to the live `/system/lib64/libduml_util.so` in
  this session (read-only command scope), so a live-library build mismatch is a low
  residual gap (the live 5-byte cid=fa response and observed all-log stoppage match the
  archive behavior).
- **Sweep raw logs are split and script-truncated:** `duss-cid-sweep.log` records only
  non-default replies and stops at `0xe5` (wide run interrupted before fa); the follow-up
  `sweep3-cid-e6-ff.log` records e6–ff non-default (`fa`). Combined with `system.log.2`
  (cid messages through ee) and `system.log.1` (e6–f9 + fa output) coverage is complete for
  the audit, but no single raw log contains every one of the 256 responses.
- **Regex truncation in sweep scripts:** `resp_data` hex capture stops at the first space
  in the report, so sweep logs show only the first byte (`data=00`, `data=c0`, etc.);
  lengths and first bytes are reliable, full response bytes are not preserved in those
  logs. Handler-path evidence is from static RE + system.log lines + round2 probes.
- **Log completeness:** `/blackbox/system/system.log` is written by a userspace `logcat`
  service under high load (~10–12); absence of a log line is strong but not absolute
  (trackR9 limitation). `dmesg` is EACCES from `su`; persisted `kmsg.log` was used instead.
- **First sweep on an earlier boot instance (pid 1172) and second on current pid 2750.**
  Persistent state checks were not performed across the 13:41 reboot; the audit's
  “not mutated” conclusion is based on the absence of any write path in the sweep payload
  semantics plus preserved live responses/logs, not on a before/after digest of every
  secure-storage blob. The 13:41 reboot's cause (`reboot,sysmode`) is not established.
- **Filesystem scan for alternate logs was limited** to `/blackbox/system/{upgrade.log,
  df00.log,dfall00.log,kmsg.log,teec.log}`, `/data/dji/*.log`, and live system.log
  rotations; not an exhaustive scan of all `/data` or `/blackbox`.
- **No live DUSS/DUML/TEE probes were sent** in this audit (per task rules). The current
  “responding” status rests on the preserved 16:03:19 round2 probes and the unchanged
  socket; the last live endpoint existence check is 16:25:49.

## Appendix A — Commands run (all read-only)

Via `ssh -o BatchMode=yes root@<lab-pi> "adb shell '…'"`:
- `date`, `uptime`, `getprop` (`dji.sec_service`, `init.svc.dji_sec`, `ro.boottime.dji_sec`,
  `getprop | grep -E 'dji.sec|log.tag|persist.log'`)
- `grep`/`head`/`tail`/`stat`/`ls` on `/proc/net/unix`, `/blackbox/system/system.log*`,
  `/blackbox/system/{upgrade.log,df00.log,dfall00.log,kmsg.log,teec.log}`,
  `/data/dji/*.log`, `/data/local/tmp/`
- read-only attempts on `/proc/2750/{status,wchan,fd}` and `ls -ld /proc/2750` (all EACCES
  from `u:r:su:s0`)
- `cat /proc/self/attr/current`, `cat /proc/uptime` (EACCES), `cat /data/dji/dbg.log`,
  `wc -c`, `od -An -c /data/dji/dbg.log`
- local host-side reads/greps of preserved evidence under
  `~/goggles-backup/n3-oracles-20261219/` and `opendji-archive/artifacts/zv300-0900/`;
  temporary extraction of the preserved Pi scripts into `/tmp/opencode/duss-scripts/` only
  (no repo changes besides this file). No `setprop`, no service restart, no DUML/DUSS/TEE
  send, no device file writes, no commits.

## Appendix B — Evidence inventory (key paths)

- `~/goggles-backup/n3-oracles-20261219/duss-cid-sweep.log` — wide sweep non-default replies
  (19 lines, lines 1–19).
- `~/goggles-backup/n3-oracles-20261219/duss/sweep3-cid-e6-ff.log` — follow-up; line 1
  `cid=fa -> peer=0x1c04 len=5 data=00`, line 2 `SWEEP2 DONE`.
- `~/goggles-backup/n3-oracles-20261219/duss/pi-duss-scripts-20261219.tgz` — sweep scripts
  (`duss_sweep2.py` fixed `DATA="0000040000000000"` range 0x00–0x100; `duss_sweep3.py`
  range 0xe6–0x100; 1.0 s drain loop); preserved in `/tmp/zv900/work/pi-scripts` era.
- `~/goggles-backup/n3-oracles-20261219/duss/system-log-sec-excerpts.txt` — earlier
  SEC/DUSS excerpts (12:27 lines from prior instance).
- `~/goggles-backup/n3-oracles-20261219/duss/system.log-20261219` — preserved 13:53–14:01
  snapshot (83,778 lines; ends before the 14:02 stoppage; contains pid-2750 startup line
  75611 `[SEC comm] subscribe upgrade event success`).
- `~/goggles-backup/n3-oracles-20261219/evidence-R9/logs/system.log.{1,2,3,...}` — preserved
  15:52 rotation copies: `.1` = 13:53:44–14:43:23 (521 pid-2750 lines; last `[SEC comm]`
  lines 89556–89561; f9 95053–95057; last pid-2750 line 95178 at 14:02:36.798), `.2` =
  12:34:05–13:53:44 (first-sweep handler logs cited in §2), `.3` = 11:44–12:34, etc.
- `~/goggles-backup/n3-oracles-20261219/evidence-R9/kmsg2.log` (and kmsg.log/kmsg3/4):
  lines 2687–2697 init `dji.sec_service` 0/1 toggle and pid 951 SIGKILL → pid 2750 start;
  line 108 boot reason.
- `~/goggles-backup/n3-oracles-20261219/duss/round2-20261219/`:
  `round2-probes.log:1-5` (16:03 endpoint responses), `pid2750-status.txt:1-25`,
  `pid2750-wchan.txt` (19 thread wait states), `pid2750-scan.txt:1-24` (inode 36567 owner
  `/proc/2750`, fd 7), `scan.sh`, `duss_round2.py`.
- `~/goggles-backup/n3-oracles-20261219/duss/duss-s4secret-dump-20261219.txt` — separate
  subcmd-4 selector-0x20 read-only device-secret probe and liveness checks after stoppage.
- `~/goggles-backup/n3-oracles-20261219/trackR4-djisec-cmdmap.md` — static 230-entry table
  and handler/selector map (`:16-43,163-190,192-219,228-247,253-349,375-440`).
- `~/goggles-backup/n3-oracles-20261219/trackR8-statechange.md` — per-handler state-change
  map and interim sweep table (`:1-4,436-451`); superseded for `0xfa` by §4.2 here.
- `~/goggles-backup/n3-oracles-20261219/trackR9-logging.md` — prior R9 analysis/timeline
  (`:10-19,24-40,44-82,96-108,112-140`); H1 stall hypothesis superseded by §4.2 here.
- `~/Projekt/opendji-archive/artifacts/zv300-0900/decomp/libduml_frwk.so.c`
  (`duss_event_log_control` @ line 149179; Ghidra addr `0x2a90e0` = ELF `0x1a90e0`),
  `.../decomp/libduml_util.so.c` (`duss_log_control` @ line 8929; case 0 lines 8950-8953;
  `duss_log_gen_head` flag check line 9232; `duss_log_print` flag check line 9323),
  `.../root/lib64/libduml_util.so` (sha256 `de029c0f82e96b7ffd42b1ffdee431a89b4fcbd3521c9bcc16623d4838d864b0`),
  `.../root/lib64/libduml_frwk.so` (matches `/tmp/zv900/libduml_frwk.so` sha256
  `9196f88c…`), `.../root/bin/dji_sec` (matches `/tmp/zv900/dji_sec` sha256 `29b9bfdb…`).
- Repo docs: [n3-operational-hazards.md](n3-operational-hazards.md):29-30 (H10/H11), :66-75
  (open items); [n3-duss-raw-framing.md](n3-duss-raw-framing.md):149-187 (chain/sweep/log
  note); [n3-live-oracles-2026-12-19.md](n3-live-oracles-2026-12-19.md):89-101 (state
  reads); `findings/log/2026-12-19.md:41,45,47,49` (sweep/log summary; PID-gone wording
  corrected here).
