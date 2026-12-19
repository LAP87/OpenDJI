# N3 DUSS event-shell subcommands — `dump`, `ping`, `log`, `stat`, `capture`, `asym_ping`, `trans_heartbeat`, `async_ping`, `route_control` (exploration T01)

**Target:** DJI N3 goggles (ZV300/e3t), firmware `01.00.0900`.
**Date / method:** 2026-12-19. Offline static RE of preserved N3 artifacts
`/tmp/zv900/libduml_frwk.so` + `/tmp/zv900/libduml_frwk.asm` (ELF virtual addresses and
asm line numbers below), plus `libduml_util.so` from the N3 bundle
(`/tmp/opencode/n3-bundle/rootstage/.n3-android-29024/system/lib64/libduml_util.so`) for
`argoat_*` and `duss_log_control`. Live facts are **replayed** from preserved
2026-12-19 session notes/logs under `~/goggles-backup/n3-oracles-20261219/` and
`findings/root-and-security/`; **no DUML/DUSS/TEE command was sent in T01 and no device
state was touched**.

Evidence labels used in this report (per [`findings/README.md`](../README.md#reading-the-evidence)):

| Label | Meaning here |
|---|---|
| **[STATIC]** | proven from disassembly / ELF strings of the pulled binaries; addresses are ELF vaddrs |
| **[LIVE]** | observed on the device in a preserved 2026-12-19 session (not re-run in T01) |
| **[REPLAY]** | read back from preserved scripts/logs or recomputed from preserved artifacts |
| **[HYPOTHESIS]** | inference not byte-proven / not live-tested |
| **[EXTERNAL]** | external standard/format fact |

Scope note: `msg_send` is excluded per the task; its handler/task map is in
`~/goggles-backup/n3-oracles-20261219/trackA2-duss-shell.md` §5.

---

## 0. Executive summary

All nine subcommands live in the **same `00/89` shell dispatch** in
`libduml_frwk.so` (`duss_event_shell` @ `0x1a2570`, asm line 234606; subcommand table @
`0x26e190`, dispatch call at `0x1a2968`, asm lines 234851–234861). The shell is registered
as dynamic built-in key `0x00000089` on **every** libduml_frwk event client
(`duss_event_create_dynamic_cmd_tbl` @ `0x19dd40`), and `trackA2` §8 verified there is **no
sender/host validation** in the shell or event dispatcher. Therefore each subcommand has
the **same host reachability as `00/89` on a given client**; no subcommand has a separate
ACL or client-type gate. **[STATIC]**

Preserved live runs on N3 fw 0900 show DUML `00/89` is accepted by DUML receivers `0x1F`
(shell client host `0x1f00`) and `0x5D = dji_blackbox` (shell client host `0x1d02`); the
immediate reply payload begins `\x00\x00msg send uses host:0x<client> start!`, proving both
the bridge and shell execution. Receivers `0xBC/0x1C/0x5C/0x9C` did not answer `00/89` in
that test. **[LIVE]** ([`../root-and-security/n3-duss-raw-framing.md`](../root-and-security/n3-duss-raw-framing.md) §6;
`trackA2-duss-shell.md` §9; [`../root-and-security/n3-explore-duss-state-audit.md`](../root-and-security/n3-explore-duss-state-audit.md) §1.1).
The daemon identity behind client host `0x1f00` and whether `dji_sys` specifically receives
host `00/89` is not proven in the preserved notes — the shell code itself is client-agnostic
(see Gaps).

### 0.1 Classification table

“Read-only” below means **no mutation of device/runtime state**; it does not mean
“no DUML/DUSS traffic”. `dump` and `stat --show` still spawn a task and stream async
`0x8a` reports, while synchronous `capture --list` / `log -f get` / `log -l get` answer only
in the immediate `00/89` reply.

| # | Subcommand | Handler @ | Task / callbacks @ | Class | Immediate reply text (after `00 89` retcode) | Async report |
|---|---|---|---|---|---|---|
| 0 | `dump` | `0x1a2a30` | `_shell_dump_task_entry` `0x1a4b00` | **READ-ONLY**, info disclosure | flag `0x00` + `dump started\n` | `0x8a` chunks (threadpool + MB dump text) |
| 1 | `ping` | `0x1a2c40` | `_shell_ping_task_entry` `0x1a4eb0` | **ACTIVE TX** (stateless target echo) | `0x00` + `ping uses host:0x%x start!` | `0x8a` text report |
| 2 | `log` | `0x1a2f60` | sync argoat callbacks `0x1a5c40/0x1a5cf0/0x1a5d70/0x1a5fa0` | **MIXED**: get = read-only; set/debug/level/format = **STATE**; malformed `--v1` = **HAZARD** (invalid free) | flag `0x01` + text + `log uses host:0x%x config end.\r\n` | only `unrecognized args` default report |
| 3 | `stat` | `0x1a3320` | `stat_task` `0x1a6110`; show `0x1a6240`, reset `0x1a6e60` | `--show` **READ-ONLY**, info disclosure; `--reset` **STATE** (destructive, process-wide stats) | `0x00` + `stat uses host:0x%x start!\r\n` | `0x8a` chunks (`show`); single `0x8a` (`reset`) |
| 4 | `capture` | `0x1a3640` | sync callbacks add `0x1a74f0`, del `0x1a7ae0`, set `0x1a7d90`, list `0x1a8030` | `--list` **READ-ONLY**, info disclosure; add/del/set **STATE** (in-memory sniffer/capture list); add lacks bounds check → **HAZARD** | flag `0x01` + result text + `capture uses host:0x%x config end.\r\n` | only `unrecognized args` default report |
| 5 | `asym_ping` | `0x1a39d0` | `duss_shell_asym_ping_task_entry` `0x1a04f0` | **ACTIVE TX** (stateless target op-1 echo) | `0x00` + `asym ping uses host:0x%x start!` | `0x8a` text report |
| 6 | `trans_heartbeat` | `0x1a3cf0` | task `0x1a0f10`; timer cb `do_shell_trans_heartbeat` `0x1a0e20` | **STATE / HAZARD** (local + target timer/state, periodic TX) | `0x00` + `trans_heartbeat uses host:0x%x start!` | `0x8a` text report |
| 7 | `async_ping` | `0x1a4010` | `duss_shell_async_ping_task_entry` `0x1a1a70` | **STATE / HAZARD** (target async-ping state, burst up to ~4.3 GB theoretical) | `0x00` + `async ping uses host:0x%x start!` | `0x8a` text report |
| 8 | `route_control` | `0x1a4330` | sync (no task) | **STATE / HAZARD (H5)** — toggles live MB route item; observed to drop RNDIS/adb/USB | flag `0x01` + `control route item ... success!\r\n`; `0xe3` on argc/action error | none |

### 0.2 Highest-risk findings (for the hazard register)

1. **`route_control`** is a live route-table toggle (`duss_mb_control_route_item` @ `0x100b50`)
   with no read-only mode; preserved live runs observed it dropping the RNDIS/adb route and
   hanging the USB gadget twice (`n3-permaroot-hunt.md` §7, `n3-operational-hazards.md` H5).
   Route table is in-memory; physical power-cycle required. **Do not send.** **[LIVE]+[STATIC]**
2. **`log --v1 <invalid>` invalid-free (new static bug):** the `--v1` callback
   (`0x1a5cf0`) calls `free()` on its `x0` output pointer when `argv[0]` is neither `enable`
   nor `disable`; that pointer is the shell handler's **stack** slot `sp+0x40`, not heap
   (`0x1a5d44–0x1a5d50`, asm lines 238167–238170). Likely abort/heap corruption. **[STATIC] + [HYPOTHESIS]**
3. **`capture --add` bounds bug (new static bug):** the callback stores the allocated
   entry pointer at `client+0xba8+count*8` and increments the u8 counter with **no capacity
   check** (`0x1a795c–0x1a7980`, asm lines 239964–239973); the client struct reserves only
   16 pointers there (`0xba8..0xc28`, followed by the shell mutex at `0xc28`). Repeated adds
   overwrite adjacent client fields; `calloc` return is also unchecked (`0x1a77a8`,
   `strb` at `0x1a77ac`). `--del`/`--list` trust the same uncapped count. **[STATIC] + [HYPOTHESIS]**
4. **`log` state mutation** uses the same `duss_log_control` @ `libduml_util.so:0x4e920`
   as `00/fa`; `log -d disable` clears the DUSS logging-enable flag (the same process-local
   mechanism that silenced `dji_sec` logs in R9, `n3-explore-duss-state-audit.md` §0.2).
   **[STATIC]+[REPLAY]**
5. **`trans_heartbeat` / `async_ping`** start persistent timer/state machines on both the
   executing daemon and the target's built-in `00/2f` handler; `async_ping` can emit up to
   65535 × 65514 bytes of event traffic. Both are state-changing and traffic-emitting.
   **[STATIC]**

---

## 1. Shared shell mechanics and wire formats

### 1.1 Shell parsing (`duss_event_shell` @ `0x1a2570`)

- Source string: `hardware/dji/duml/framework/event/internal_commands/duml_duss_shell.c`
  (`0x50be2`); function label `duss_event_shell` (`0x6b9a9`). **[STATIC]**
- Payload contract (also `trackA2` §4): NUL-terminated ASCII string in the event payload
  (`msg+0x14`), `strlen` non-zero and payload length `< 0x3f1`; otherwise `0xe3`
  (“SHELL: invalid parameters”); copy to stack, split on spaces into at most 15 tokens
  (`argc` @ `sp+0x88`, `argv[]` @ `sp+0x90`); `>15` tokens → `0xe2`; unknown token 0 →
  `0xe0`; `client+0xc28` mutex locked around dispatch (failure → `0xd8`). **[STATIC]**
  (`0x1a2570–0x1a2a2c`, asm lines 234605–234908).
- `strcmp` chain maps names to table indices 0..9:
  `dump`=0, `ping`=1, `log`=2, `stat`=3, `capture`=4, `asym_ping`=5,
  `trans_heartbeat`=6, `async_ping`=7, `route_control`=8, `msg_send`=9; dispatch is
  `*(fn @ 0x26e190 + idx*0x10 + 8)(client, msg, argv_struct, payload_len, resp_buf, &resp_len)`.
  **[STATIC]** (table verified in `trackA2` §4; dispatch `0x1a2944–0x1a296c`).
- Handler return `ret & 0xff == 0` → `duss_event_resp_data_v2` @ `0x193bf0`; non-zero →
  `duss_event_resp_err_v2` @ `0x190a10` (single error byte, e.g. `0xe3`). **[STATIC]**

### 1.2 Immediate response framing

- `duss_event_resp_data_v2` allocates `resp_len+1` and **prepends a `0x00` protocol
  retcode** before copying the handler's `resp_buf` (`0x193bf0–0x193cb8`, asm line 219544):
  `wire payload = 00 || handler_resp_buf[0] || ASCII text`.
  **[STATIC]**; preserved live `00/89` reply begins `\x00\x00msg send uses host:0x... start!`
  (**[LIVE]**, `n3-duss-raw-framing.md` §6).
- The handler's first `resp_buf` byte is a per-handler status/flag: `0x00` on normal
  success paths for `dump`, `ping`, `stat`, `asym_ping`, `trans_heartbeat`, `async_ping`;
  `0x01` for all `log` replies, all `capture` replies, `route_control` result texts and
  all “needs more args” error-text replies. Treat it as an application status byte, not a
  uniform error code. **[STATIC]**
- Shell-level errors use `resp_err_v2` only for the shell's own checks (`e3/e2/e0/d8`), for
  `route_control` argc≠4/invalid action (`ret 0xe3` @ `0x1a44a0`), and `dump` handler
  calloc failure (`ret 0xe2` @ `0x1a2c0c). **[STATIC]**

### 1.3 Async report messages (`msg_id 0x8a`)

- All task-based subcommands report results out-of-band with an event message
  `msg_id = 0x0000008a` (cmd_set 0x00 / cmd_id 0x8a), `attr = 0x1200`, payload
  `00 01 <ASCII...>` for single reports (payload[0]=0, payload[1]=1) via
  `duss_event_send` @ `0x1942e0`; `msg_send` uses the same report convention
  (`trackA2` §6.4). **[STATIC]**
- Chunked reports (`dump` `0x1a4c84–0x1a4d04`; `stat --show` `0x1a6d1c–0x1a6db8`):
  payload[0]=0, payload[1]=**last-chunk flag** (`cset lo` on remaining < 0x321; 1 on final
  chunk, 0 otherwise), payload[2..] = up to 0x320 (800) bytes of text; `seq_id` field
  (+0x0c) = chunk index starting at 1; each chunk sent by `duss_event_send_v2` @ `0x194890`
  followed by `duss_osal_task_sleep(0x186a0)` = 100 ms. Source buffer is 64 KiB (0x10000).
  **[STATIC]**
- Report header fields are populated from the original task argument copy
  (`task_arg+0x08` is a copy of the incoming 16-byte event header). Single reports go
  through `duss_event_send` @ `0x1942e0`, which **zeros `msg+0x04` target_machine and
  `msg+0x0a` source_machine** before calling `duss_event_send_v2` (`0x194318–0x194320`)
  and keeps the copied target_host; chunked `dump`/`stat --show` reports call
  `duss_event_send_v2` directly and copy target_machine/target_host/source_machine from
  the task arg copy. **[STATIC]** Note: `trackA2` §6.4 calls the `task_arg+0x0e` source
  “source_host”; recomputing offsets shows `task_arg+0x08` is the header start, so
  `+0x0e` is header `+0x06` = target_host in the `trackA2` §2 struct. Flagged as a
  documentation discrepancy in Gaps (the live `0x8a` reports did arrive).
- If report routing fails, the same text is logged to the calling process's log
  (`SHELL_*` strings cited below); note R9 caveat: the `dji_sec` serving PID stopped
  emitting `[SEC comm]` logs after a `00/fa` log-disable event
  (`n3-explore-duss-state-audit.md` §0.2), so do not rely on logs alone. **[REPLAY]**

### 1.4 `argoat` option parser used by `log`, `stat`, `capture`

`log`, `stat`, and `capture` build an `argoat` descriptor table on the stack and call
`argoat_graze` (imported from `libduml_util.so` @ `0x6f730`; asm `/tmp/opencode/argoat.asm`
lines 259+; `argoat_sacrifice` @ `0x6f3b0`). Descriptor layout (0x20 bytes):
`{ const char *name; uint32_t max_args; void *ctx; callback; }`; entry 0 is the default
handler called with collected unmatched tokens. **[STATIC]**

- Option tokens must start with `-`. Single-dash one-letter options (`-d`, `-l`, `-f`,
  `-s`, `-r`, `-a`) match the short name; multi-character names require **double dash**
  (`--debug`, `--v1`, `--level`, `--format`, `--show`, `--reset`, `--add`, `--del`,
  `--set`, `--list`). Single-dash multi-char (e.g. `-v1`, `-add`) is treated as bundled
  one-char flags and will not match. **[STATIC]** (`0x6f7bc–0x6f888`).
- Tokens following an option up to the next `-` token are passed to that option's
  callback up to `max_args`; extras/unmatched tokens go to the default handler
  `_shell_cmd_default_handle` @ `0x1a59d0` (asm line 237950), which logs
  `SHELL: <unrecognized N args ...>` and, when its context has a client/msg, emits an
  extra async `0x8a` report with the same text (`0x1a5b3c–0x1a5ba0`). **[STATIC]**

---

## 2. `dump` — handler `0x1a2a30`, task `_shell_dump_task_entry` `0x1a4b00`

**Addresses / symbols.** Handler `0x1a2a30` (asm line 234910); task entry `0x1a4b00`
(asm line 237003); task name `dump_task` (`0x4aefd`); response-buffer helper `0x1a4dc0`
(asm line 237179). Callback/task uses `duss_event_threadpool_dumpsys` @ `0x19bc00`
(asm line 227802), `duss_mb_dump_router` @ `0xe8240` (line 42472), `duss_mb_dump_dev_list`
@ `0xe87c0` (line 42824), `duss_mb_dump_memory` @ `0xe8a10` (line 42974),
`duss_mb_dump_topo_info` @ `0xe8ba0` (line 43076). **[STATIC]**

**Payload syntax.** ASCII string (`dump` or `dump <word>`), space-tokenized:

```text
dump                     # threadpool dumpsys + MB router dump (flag=1)
dump target              # threadpool dumpsys + MB router dump (flag=0 variant)
dump device              # threadpool dumpsys + duss_mb_dump_dev_list
dump memory              # threadpool dumpsys + duss_mb_dump_memory
dump topo                # threadpool dumpsys + duss_mb_dump_topo_info
dump <other> / >1 arg    # task ignores extra tokens; threadpool dumpsys only
```

Handler has **no argc check**; it allocates a 1200-byte task arg, copies the incoming
message header/payload (payload ≤1008 bytes fits), re-tokenizes, and spawns `dump_task`
(`0x1a2a30–0x1a2c3c`). **[STATIC]**
Task sleeps 100 ms (`0x186a0`) then calls `duss_event_threadpool_dumpsys(client+0xc30, buf,
0x10000, &len)` unconditionally; argc==1 calls `duss_mb_dump_router(w0=1, mb, 5,000,000,
buf+off, &len)`, argc==2 dispatches `target/device/memory/topo`; the MB dump functions take
the 64 KiB buffer and remaining length (`0x1a4b00–0x1a4db8`). **[STATIC]**

**Immediate response.** Handler calloc failure returns `0xe2` to the shell
(`resp_err_v2`). Otherwise it writes `resp_buf[0]=0`, `"dump started\n"` (`0x8927c`,
`0x1a2b9c–0x1a2bb0`) and returns 0; wire payload = `00 00 "dump started\n"`. Note: the
task-create failure path frees the task arg at `0x1a2b8c–0x1a2b90` and then **falls through
to the same “dump started” reply** (no error text branch); no data report arrives in that
case. **[STATIC]**

**Async report.** Up to 64 KiB of dump text is split into `0x8a` chunks (`attr 0x1200`,
payload[0]=0, payload[1]=last-chunk flag, `seq_id`=chunk index, text at payload+2, ≤800
bytes/chunk, 100 ms between chunks, `duss_event_send_v2`). If the buffer length is zero,
nothing is sent (`0x1a4c60–0x1a4d08`). **[STATIC]**

**Data exposed.**
- `duss_event_threadpool_dumpsys`: `"using threads %zu\n"` and
  `"threads[%zu]={status=%d, wip_jobs=%zu, done_jobs=%zu}\n"` — thread-pool occupancy/state.
- `duss_mb_dump_router`: MB client host id, current wl mode(s), `[Default route table]`
  (`tar_host/agent_host/channel_id/scope`), `[Strategy route table]`
  (`src_mid/src_host/tar_mid/tar_host/msg_id/agent_host/channel_id/scope`), channel table
  (`status/name/target/pack_ver/channel_type/channel_id/wl_mode`), target list, route table
  rows (`0x648db`, `0x8521d`, `0x58367`, `0x90ce1`, `0x6ffbc`, `0x67bfc`).
- `duss_mb_dump_dev_list`: `object_num`, `Dev%d Name: %-32s state:%d class:%d index:%d`.
- `duss_mb_dump_memory`: `%s\t (%4d): %zd\t bytes` memory-accounting entries only (not raw
  memory contents).
- `duss_mb_dump_topo_info`: `topo device[%d] mid=%#x, SN=%s,is_local=%d,
  mid_negotiate=%d, route_type=%d` and field-domain payload lines — **exposes device serial
  numbers and topology**. **[STATIC]**

**Classification / reachability.** **READ-ONLY** (process state is only read under locks;
task spawn + async report traffic; no file access, no route/log mutation, no raw memory
read). Sensitive information disclosure, especially `dump topo` (SN) and `dump
target/device` (routes/devices). Reachable via `00/89` on any client that receives host
`00/89`; same dispatch path as `msg_send`. **[STATIC]+[LIVE]**

---

## 3. `ping` — handler `0x1a2c40`, task `_shell_ping_task_entry` `0x1a4eb0`

**Addresses.** Handler `0x1a2c40` (asm line 235042); task entry `0x1a4eb0` (asm line
237238); task name `ping_task`; task source file string `duml_duss_shell.c`; task uses
`duss_event_send_sync_v2` @ `0x195d00` / `_v3` @ `0x195700`. **[STATIC]**

**Payload syntax.**

```text
ping target_machine=<hex> host_id=<hex> length=<dec> count=<dec> interval=<dec>
ping v3 mid=<hex> host_id=<hex> length=<dec> count=<dec> interval=<dec>
```

- `argc` (including the word `ping`) must be in `[5,8]`. Legacy `target_machine=` must be
  **`argv[1]`**; v3 mode requires `argv[1]=="v3"` and `mid=` in **`argv[2]`**. `host_id`,
  `length`, `count`, `interval` are searched across `argv[1..]` by repeated
  `strstr`/`strchr('=')`/`strtoll` (full-consume required; hex for `target_machine`, `mid`,
  `host_id`; decimal for `length`, `count`, `interval`). Missing legacy/v3 target simply
  defaults to 0 if the rest parse. **[STATIC]** (`0x1a4f10–0x1a59cc`).
- Bounds before sending: `length & 0xffff <= 0xffea` (65514; payload stack buffer sized to
  fit exactly), `count & 0xffff != 0`, `interval != 0`, `interval >> 4 <= 0x270` (max 9999;
  units are ms — report string says `every %d ms` and loop sleeps `interval*1000` µs).
  Missing/invalid required fields take the report-only error path. **[STATIC]**
- Message built at `sp+0x10118`: `msg_id = 0x00000000` (built-in
  `duss_event_ping` echo, `0x1a2500`), target_machine = legacy `target_machine` or v3
  `mid`, target_host = `host_id`, attr = `0x40` (legacy `sync_v2`) or `0x2040`
  (`0x2000` v3 bit, `sync_v3`), payload_len = `length`, payload filled with `0xee` bytes.
  Timeout is 5,000,000 µs (`0x4c4b40`) for every iteration; sleeps `interval*1000` µs
  between iterations; results stored in a `calloc(count,4)` array. **[STATIC]**
  (`0x1a5714–0x1a596c`).

**Immediate response.** Handler rejects `argc <= 1` (`0x1a2c74–0x1a2c84`): `resp_buf[0]=1`
+ `ping uses host:0x%x needs more args!` (`0x65ab4`). Alloc failure → `0x01` + `ping uses
host:0x%x can't acquire a arg's memory!`; task-create failure → `0x01` + `ping uses
host:0x%x start task failed :%d!`; success → `0x00` + `ping uses host:0x%x start!`
(`0x5c5df`). Returns 0 in all these paths. Wire reply = `00 || flag || text`. **[STATIC]**

**Async report.** One `0x8a` event message (`duss_event_send`) with attr `0x1200`,
payload[0]=0, payload[1]=1, text fmt `0x806cc`:

```text
ping end: ping to 0x%x for %d times uses %d lenth data every %d ms\r\n
failed counts:%d/%d\r\n
max consume time:%ld(us)\r\nmin consume time:%ld(us)\r\naverage consume time:%ld(us)\r\n
average speed:%.2f(bytes/s)\r\nv3_flag:%d \r\n
```

plus per-failure lines `[%d]ping error:%d %s\r\n` (`0x69024`, `%s` from framework
error-string table @ `0x272908`; strings listed in `trackA2` §6.3) or
`[%d]ping error:%d\r\n` (`0x53c9e`), truncated when text exceeds 0x3ed bytes. Report text
buffer is 1024 bytes. **[STATIC]**

**Classification / exposure.** **ACTIVE TX traffic generator**; target-side built-in
`00/00` `duss_event_ping` is a stateless echo, so no persistent target state, but it sends
`count` synchronous messages of `length` bytes (up to 65514 B each) to an arbitrary
routable machine/host, with 5 s timeout each and sleeps between. Blocks a task for up to
`count * (5 s + interval)`; can load the bus/transport; not read-only under the no-TX rule.
No memory/file data returned (only RTT/error stats). Reachable via `00/89` on any client;
needs a route from the executing client to the target (live `msg_send` used
`target_machine=0x0` for local hosts; `0x900` returned `-1007`). **[STATIC]+[LIVE]**

---

## 4. `log` — handler `0x1a2f60` (synchronous, argoat)

**Addresses.** Handler `0x1a2f60` (asm line 235241), builds an 8-entry argoat table at
`sp+0x60` (default `0x1a59d0`, `-d`/`--debug` → `0x1a5c40`, `--v1` → `0x1a5cf0`,
`-l`/`--level` → `0x1a5d70` (`_shell_log_set_level`), `-f`/`--format` → `0x1a5fa0`
(`_shell_log_set_format`)); callbacks at asm lines 238104, 238146, 238178, 238318. Calls
`duss_log_control` @ `libduml_util.so:0x4e920` (jump table cmds 0..9). **[STATIC]**

**Payload syntax.** Handler requires `argc > 2` (at least one option token after `log`).
Grammar (key=value tokens following an option are consumed by that option):

```text
log -d enable|disable                  # alias: log --debug enable|disable
log --v1 enable|disable                # long form only (single-dash -v1 is bundled flags)
log -l up|down                         # alias: log --level up|down
log -l set module=<hex> level=<hex>    # or --level set module=.. level=..
log -l get module=<hex>                # or --level get module=..
log -f get                             # alias: log --format get
log -f set format=<hex>                # alias: log --format set format=..
```

- `-l`/`--level` callback requires 1 arg for `up`/`down`, 2 args after `set`
  (`module=`, `level=`) and 1 after `get` (`module=`); module/level parsed hex base 16,
  module stored/validated low byte (libduml_util rejects `module` > 0x8b).
- `-f`/`--format` callback: `get` takes no args; `set` takes `format=<hex>` base 16.
- `-d`/`--debug` and `--v1` expect exactly `enable`/`disable` (exact `strcmp` in the debug
  callback; `--v1` callback also uses `strcmp`). **[STATIC]**

**Behavior (from `duss_log_control` / callbacks).**
- `-d/--debug`: `0x1a5c40` allocates 1 byte; for `enable` calls
  `duss_log_control(cmd=0, x1=non-NULL, 0)`; for `disable` passes `x1=0`. Cmd 0 sets the
  process-local DUSS logging-enable byte (`libduml_util` global, the same one `00/fa`
  changes) to `x1 != 0`. Result byte (1=ENABLE / 0=DISABLE) stored at handler `sp+0x50`;
  handler prints `log config general to ENABLE|DISABLE\r\n`. **[STATIC]**
- `--v1`: `0x1a5cf0` only writes result `{present=1, value=1/0}` to `sp+0x40`; **no
  `duss_log_control` call** — appears to be a parse-only/no-op stub; handler prints
  `v1 log config general to ENABLE|DISABLE\r\n`. **Invalid action token bug:** if
  `argv[0]` is neither `enable` nor `disable`, `0x1a5d44` tail-calls `free(x19)` where
  `x19 = x0 = sp+0x40` (stack address) → invalid free/abort. **[STATIC]+[HYPOTHESIS]**
- `-l up` / `down`: `duss_log_control(cmd=1/2, ptr=result+4, 0)` increments/decrements the
  global general log level (clamped 0..5; prints via `printf` in libduml_util); handler
  prints `log set general level UP, now is %d\r\n` / `... DOWN ...`.
- `-l set module=<hex> level=<hex>`: `duss_log_control(cmd=3, module, level)` sets the
  module's level byte in the global level array (module low byte must be ≤0x8b); handler
  prints `log set [%x] module level, now is %d\r\n`.
- `-l get module=<hex>`: `duss_log_control(cmd=4, module, &result+8)` reads the module
  level; handler prints `log get [%x] module level, which is %d\r\n`.
- `-f get`: `duss_log_control(cmd=7, &result+4, 0)` reads the global log-format value;
  handler prints `log get general format 0x%x\r\n`.
- `-f set format=<hex>`: `duss_log_control(cmd=6, format, 0)` sets the global log-format
  value; handler prints `log set general format 0x%x\r\n`. **[STATIC]**

**Immediate response.** `argc <= 2`: `resp_buf[0]=1` + `log uses host:0x%x needs more
args!\r\n` (`0x36317`). Otherwise handler sets `resp_buf[0]=1` **always** (even for
successful config), formats the selected result line, then always appends
`log uses host:0x%x config end.\r\n` (`0x7d742`); if no result pointer and no format result,
`log command can't parsed!\r\n` (`0x4273b`) + suffix. No task, no async report — except
unrecognized tokens go to default handler `0x1a59d0` and produce an additional async `0x8a`
`unrecognized ... args` report. **[STATIC]**

**Classification / exposure.** **MIXED**:
- Read-only: `log -f get`, `log -l get module=<hex>` (libduml_control cmds 7/4; takes its
  log rwlock and writes result only to caller stack); `--v1` is parse-only but unsafe on
  invalid args and useless — avoid.
- State-changing (process-local, in-memory, lost on restart): `-d/--debug` toggles DUSS
  logging enable/disable (can silence logs of the executing daemon — same flag as `00/fa`
  R9), `-l up/down/set` changes general/module verbosity, `-f set` changes log format.
- Exposes: log format value and per-module log levels; no file/memory contents. Reachable
  via `00/89` on any client; scope is that process's `libduml_util` log globals. **[STATIC]+[REPLAY]**

---

## 5. `stat` — handler `0x1a3320`, task `stat_task` `0x1a6110`

**Addresses.** Handler `0x1a3320` (asm line 235481); task entry `0x1a6110` (asm line
238409); task name `stat_task`; callbacks `_shell_event_client_stat` @ `0x1a6240` (asm
line 238485) and `_shell_event_client_stat_reset` @ `0x1a6e60` (asm line 239261); default
`0x1a59d0`; argoat table at `sp+0x40` with 5 entries: `-s`/`--show` → `0x1a6240`,
`-r`/`--reset` → `0x1a6e60`. **[STATIC]**

**Payload syntax.** Handler requires `argc > 2` (option + type). Task sleeps 100 ms then
runs argoat over the re-tokenized payload:

```text
stat --show  send|recv|forward|parse     # short: stat -s ...
stat --reset send|recv|forward|parse     # short: stat -r ...
```

Type token is exact `strcmp` of first option argument (`send`, `recv`, `forward`,
`parse`). Extra/unmatched tokens go to default handler → extra `0x8a` report. **[STATIC]**

**Immediate response.** `argc <= 2` → `0x01` + `stat uses host:0x%x needs more
args!\r\n`; alloc fail → `0x01` + `stat uses host:0x%x can't acquire a arg's memory!`;
task-create fail → `0x01` + `stat uses host:0x%x start task failed :%d!\r\n`; success →
`0x00` + `stat uses host:0x%x start!\r\n` (`0x50c5e`). **[STATIC]**

**Task behavior — `--show` (`0x1a6240`).** Takes `pthread_rwlock_rdlock` on the client-list
container at `[client->mb+0x70]+0x18` and per-client `duss_osal_rwlock_rlock`
(send/recv/forward/parse locks); walks every entry in that list (`count` @ `+0`, array @
`+8`); formats text into a 64 KiB buffer; sends it as `0x8a` chunks via
`duss_event_send_v2` (same 800-byte/100 ms chunk scheme as `dump`; payload[0]=0,
payload[1]=last flag, `seq_id`=chunk index). It also writes source-file/line metadata at
`[client->mb+0x70]+0x58/0x60` before reading the list (debug context update, not
persistent state). Text formats: **[STATIC]**
- `send`: `data send to machine 0x%04x host 0x%04x to channel %d\r\n` and per-msg
  `----msg:0x%08x \t fail/all:%05ld/%05ld \t fail_len/all_len:%08ld/%08ldBytes \t freq:%.2fhz \t send_ver:%d \t final msg timestamp:%ldus\r\n`
- `recv`: `data receive from machine 0x%04x host 0x%04x from channel %d\r\n` and
  `----msg:0x%08x ... recv_ver:%d ...`
- `forward`: `data forward to machine 0x%04x host 0x%04x via channel %d\r\n` and
  `----msg:0x%08x \t from 0x%04x:0x%04x to 0x%04x:0x%04x \t fail/all:... \t receive from channel:%d \t freq:%.2fhz \t forward_ver:%d \tfinal msg timestamp:%ldus\r\n`
- `parse`: `protocol parse \t fail/retry:%08d/%08d \t in channel:%d \t route:%s \r\n`
- empty: `no valid message now!\r\n`; unknown type: `can't recognize stat type\r\n`.

**Task behavior — `--reset` (`0x1a6e60`).** Takes global event-client-list **write** lock
(`pthread_rwlock_wrlock`) and per-client write locks. For `send` / `recv` / `forward` it
calls `util_vector_deinit_rwlock` on every per-channel stats vector, memsets the
per-channel table, zeroes the count/counters; for `parse` it zeroes the parse counters and
per-channel parse stat field (`client+0xc8`, per-channel `+0x330`). If `pthread_rwlock_unlock`
fails the function calls `abort()` (`0x1a74e8`, and `0x1a6e54` in show). It then emits a
single `0x8a` event (`duss_event_send_v2`, attr 0x1200, payload[0]=0, payload[1]=1) whose
text is `message bus send_stat reset over\r\n` / `recv_stat reset over\r\n` /
`forward_stat reset over\r\n` / `parse_stat reset over\r\n`, sleeps 100 ms and returns.
**[STATIC]**

**Classification / exposure.** `--show` is **READ-ONLY** information disclosure: exposes
per-message traffic metadata (msg_id, host/machine ids, channel ids, route names, counters,
byte totals, frequency, version, timestamps), potentially large (up to 64 KiB, streamed in
~800-byte `0x8a` chunks). `--reset` is **STATE-CHANGING / destructive** process-wide (all
event clients in that MB instance lose stats and their stat vectors are deinitialized;
lock failure aborts the process). Both spawn a task and sleep/emit reports. Reachable via
`00/89` on any client; scope is the executing process's MB/event clients. **[STATIC]**

---

## 6. `capture` — handler `0x1a3640` (synchronous, argoat)

**Addresses.** Handler `0x1a3640` (asm line 235680); argoat table at `sp+0x40` with 9
entries; callbacks: add `_shell_capture_add` @ `0x1a74f0` (asm line 239681),
del `_shell_capture_del` @ `0x1a7ae0` (line 240061), set `_shell_capture_set` @ `0x1a7d90`
(line 240232), list `0x1a8030` (line 240400, tiny callback writes result word `0x101`);
default `0x1a59d0`. Options: `-a`/`--add` (max 5 args), `-d`/`--del` (max 2), `-s`/`--set`
(max 3), `-l`/`--list` (max 2). **[STATIC]**

**Payload syntax.** Handler requires `argc > 1` (option token after `capture`).

```text
capture --add module=<hex> mode=<dec> [msg_id=<hex>] [send_host=<hex>] [rec_host=<hex>]
capture --del index=<dec>
capture --set index=<dec> enable|disable
capture --list
```

- `--add`: `module=` (base 16, low byte stored entry+3) and `mode=` (base 10, low byte stored
  entry+2) are mandatory; `msg_id=` (base 16 u32, +8), `send_host=` (base 16 u16, +6),
  `rec_host=` (base 16 u16, +4) optional but **at least one must be non-zero** (log says
  `at least one of (msg_id|sed_host|rec_host) is required!` with typo). Entry is
  `calloc(1,0xc)` and stored in the client capture/sniffer list; `status` word at +0 is
  `1` (enabled). Result index = old `client+0xba0` count.
- `--del`: scans args for `index=<dec>` (base 10); requires `index < client+0xba0`; frees
  entry, shifts later pointers down, clears last slot, decrements count.
- `--set`: scans args for `index=<dec>` (base 10); requires `index < count`; looks at the
  **second** token after the option (`argv[1]`) and uses `strstr` for `enable`/`disable`
  (substring match) to write entry status byte (offset 0) 1/0.
- `--list`: no args needed. **[STATIC]** (`0x1a74f0–0x1a8038`).

**List/entry layout (`client` side).** Client struct (0xca8 bytes allocated) has:
`+0xb98` rwlock (`dump_rwlock`), `+0xba0` u8 count, `+0xba8` array of up to **16** entry
pointers (`0xba8..0xc28`), then `+0xc28` shell mutex, `+0xc30` threadpool handle,
`+0xc38` field. Entry (12 bytes): `+0` u16 status, `+2` u8 mode, `+3` u8 parsed `module`
(meaning not traced further; `duss_event_sniffer_set` @ `0x1a9010` writes `0x43` here),
`+4` u16 rec_host, `+6` u16 send_host, `+8` u32 msg_id. The same list is used by the
`00/aa` node-sniffer setup (`duss_event_sniffer_set`) and copied out by
`duss_mb_capture_dump` @ `0xea8b0` (which caps its copy at 16 entries). **[STATIC]**

**Immediate response.** `argc <= 1` → `resp_buf[0]=1` + `capture uses host:0x%x needs
more args!\r\n`. Otherwise `resp_buf[0]=1` always; text chosen by which result context is
set:
- add: `capture command add for host:0x%x result %d, index:%d\r\n` (`0x7d877`)
- del: `capture command del for host:0x%x result %d, now has %d instance\r\n` (`0x6e37e`)
- set: `capture command set for host:0x%x result %d, index:%d\r\n` (`0x4af3a`)
- list: `capture command list for %x, has %d instance\r\n` (`0x8f20a`) followed by
  `---- index:%d status:%d mode:%d send_host:0x%04x rec_host:0x%04x msg_id:0x%08x\r\n`
  (`0x5c61c`) for each entry
- no recognized option: `capture command can't parsed!\r\n` (`0x3c16a`)
- always suffix: `capture uses host:0x%x config end.\r\n` (`0x5c66d`).
Unrecognized tokens additionally trigger default-handler `0x8a` report. No async task. **[STATIC]**

**Classification / exposure / hazards.** `--list` is **READ-ONLY** (lists sniffer/capture
entries; unsynchronized read, no lock; `--add` also writes the list without taking the
`dump_rwlock`) but discloses capture filter parameters (hosts, msg_id, mode). `--add/--
del/--set` are **STATE-CHANGING** in-memory list mutations (affect the client's
sniffer/capture behavior; lost on restart). **Hazard:** `--add` has no check that
`count < 16` and no `calloc` NULL check: storing at `client+0xba8+count*8` with
`count >= 16` overwrites `client+0xc28` (shell mutex), `+0xc30` (threadpool handle), etc.;
`--del`/`--list` index by the same uncapped u8 count, so a corrupted count could free/read
adjacent client pointers. **[STATIC]** code; **[HYPOTHESIS]** crash/heap-corruption impact.
Reachable via `00/89` on any client; per-client scope. **[STATIC]**

---

## 7. `asym_ping` — handler `0x1a39d0`, task `duss_shell_asym_ping_task_entry` `0x1a04f0`

**Addresses.** Handler `0x1a39d0` (asm line 235906); task entry `0x1a04f0` (asm line
232519); task name `asym_ping_task`; source file `duml_perf_ping.c`; task uses
`duss_event_send_sync_v2` @ `0x195d00` and `duss_event_send` @ `0x1942e0`. **[STATIC]**

**Payload syntax.**

```text
asym_ping host_id=<hex> send_length=<dec> response_length=<dec> count=<dec> \
          interval=<dec> [target_machine=<hex>] [mode=<dec>]
```

- `argc` must be in `[6,8]` (`sub w9,w8,#6; cmp w9,#2; b.hi` fail). `host_id` (hex),
  `send_length` (dec), `response_length` (dec), `count` (dec), `interval` (dec) are
  mandatory; `target_machine` (hex) and `mode` (dec) are optional and default to 0
  (parse with `csel`). All keys scanned across `argv[1..]` with full-consume checks.
  **[STATIC]** (`0x1a04f0–0x1a0e10`).
- Bounds: `send_length` and `response_length` each in `[4, 0x3ef]` (4..1007);
  `count & 0xffff != 0`; `interval` passes the two unsigned checks only for `[1, 9999]`
  (report says `every %d us`; task sleeps that value directly as µs; upper `<=999999` check
  is subsumed). `mode` selects behavior: `mode==0` runs the send/measure loop; `mode==1`
  and other non-zero values take alternate logging/error branches at `0x1a0b74–0x1a0d58`
  (not fully traced). **[STATIC]**
- Message (mode 0): `msg_id = 0x0000002f` (built-in `duss_trans_diag_event` @ `0x1a0240`),
  target_machine/target_host from args, attr `0x40`, payload_len = `send_length`, payload
  filled with `0xee` except `payload[0]=0x01` and u16 LE at `payload[1..2] =
  response_length`. Sent `count` times synchronously via `duss_event_send_sync_v2` with
  timeout 1,000,000 µs (1 s); sleeps `interval` µs between iterations; records per-iteration
  result and checks response payload byte (`resp_msg->msg_buf[0]`) in the loop. **[STATIC]**
  (`0x1a0af4–0x1a0c4c`).
- Target side `00/2f` op `0x01` (`0x1a0294–0x1a02fc`): allocates `min(u16 payload[1..2],
  1008)` bytes, fills `0x5f`, writes u16 length at start, returns via `duss_event_resp_data`
  — stateless ephemeral allocation, no persistent state. **[STATIC]**

**Immediate response.** Handler `argc <= 1` → `0x01` + `asym ping uses host:0x%x needs
more args!` (`0x38dc8`); alloc fail → `0x01` + `asym ping uses host:0x%x can't acquire a
arg's memory!` (`0x8bd33`); task fail → `0x01` + `asym ping uses host:0x%x start task failed
:%d!` (`0x3f8ae`); success → `0x00` + `asym ping uses host:0x%x start!` (`0x6ba8e`). **[STATIC]**

**Async report.** One `0x8a` event (`duss_event_send`, attr 0x1200, payload[0]=0,
payload[1]=1) with fmt `0x5f24d`:

```text
asym_ping end: asym_ping to 0x%x for %d times uses %d send_length %d response_length data every %d us %d mode\r\n
failed counts:%d/%d\r\nmax consume time:%ld(us), or %.2f(ms)\r\n...
```

plus per-failure lines `[%d]asym_ping error:%d %s\r\n` (`0x69008`, framework error table
`0x272908`) or `[%d]asym_ping error:%d\r\n` (`0x7a838`). **[STATIC]**

**Classification / exposure.** **ACTIVE TX** traffic generator (target op-1 is a stateless
echo, no persistent target state). Sends `count` sync requests with payloads up to 1007 B
and expects responses up to 1007 B; can load bus/target and block a task for `count*1 s`
plus sleeps. Not read-only under no-TX rule; no memory/file disclosure beyond RTT/error
stats. Reachable via `00/89` on any client with a route to target; same host-id caveat as
`ping`. **[STATIC]**

---

## 8. `trans_heartbeat` — handler `0x1a3cf0`, task `0x1a0f10`, timer cb `0x1a0e20`

**Addresses.** Handler `0x1a3cf0` (asm line 236105); task
`duss_shell_trans_heartbeat_task_entry` `0x1a0f10` (asm line 233169); timer callback
`do_shell_trans_heartbeat` `0x1a0e20` (asm line 233107); task name
`trans_heartbeat_task`; source `duml_perf_ping.c`. Target-side built-in `00/2f` handler
@ `0x1a0240` (asm line 232345) dispatches ops `0x11`/`0x12` to `duss_trans_heartbeat_start`
@ `0x19fcd0` (line 231988) / `duss_trans_heartbeat_stop` @ `0x19ff10` (line 232134), and
op `0x10` to heartbeat tracking @ `0x1a0398`. **[STATIC]**

**Payload syntax.**

```text
trans_heartbeat host_id=<hex> length=<dec> interval=<dec> log=<dec> action=<dec> \
                [target_machine=<hex>]
```

- `argc` must satisfy `(argc & ~1) == 6`, i.e. **6 or 7** (`0x1a0f78–0x1a0f80`).
  `host_id` (hex), `length` (dec), `interval` (dec), `log` (dec), `action` (dec) are
  mandatory; `target_machine` (hex) optional default 0. All keys scanned across `argv[1..]`
  with full-consume checks. **[STATIC]**
- Bounds: `length` in `[4, 1007]` (`sub w9,w21,#0x3f0; cmn w9,#0x3ec`, `0x1a11c8–0x1a11d4`);
  `interval` passes only for `[101, 999999]` (effective from the `0xfff0bdc0` /
  `0xfff0be25` unsigned checks at `0x1a11d8–0x1a11ec` plus upper check 0xf423f); timer
  period later `interval*1000` (µs; likely ms unit). `action`: `1`=start, `0`=stop; other
  values take a no-op/report branch. `log` is a decimal value placed as one byte in start
  payload. **[STATIC]**
- **Start (`action=1`, only if global running flag `0x2ca000+0xf8a == 0`):** builds
  `msg_id=0x2f`, target fields, attr `0x40`, payload_len=8, payload
  `[0x11, u16 0x3f5e, u8 log, u32 interval]`; synchronous `sync_v2` with 5,000,000 µs
  timeout; retries on `-1002` timeout (`cmn w0,#0x3ea`) up to 3 times with 1 s
  (`0xf4240` µs) sleeps (`0x1a1378–0x1a1548`). On success allocates 16-byte timer param
  (global pointer at `0x2ca000+0xf98`) and creates timer `trans_heartbeat_timer`
  (callback `do_shell_trans_heartbeat`, timer handle at `0x2ca000+0xf90`, period
  `interval*1000`); sets running flag `+0xf8a=1`. Timer callback sends async
  `duss_event_send_v2` `0x2f` payload_len=`length` (`[0x10, u16 seq, zeros...]`, seq from
  global counter `0x2ca000+0xf88`) on every period. **[STATIC]**
- **Stop (`action=0`, only if running flag is 1):** builds `msg_id=0x2f` payload_len=8
  `[0x12, u16 0x5e3f, ...]`, sync_v2 5 s timeout with same `-1002` retry logic; on success
  destroys local timer, frees param, clears globals, running flag=0 (`0x1a15fc–0x1a17f8`).
- Target side op `0x11` (`0x1a043c` → `duss_trans_heartbeat_start` @ `0x19fcd0`): checks
  `payload[1..2]==0x3f5e`; stores config, creates a target-side timer (callback at
  `0x19fbb0`, struct at `0x272000+0x8f8`), sets active flag; op `0x12` (`0x1a0454` →
  `0x19ff10`) destroys it after checking `payload[1..2]==0x5e3f`. So start changes state
  on **both** sender and target. **[STATIC]**
- Global state in libduml_frwk `.bss`: timer handle `0x2ca000+0xf90`, param pointer
  `+0xf98`, running flag `+0xf8a`, seq counter `+0xf88`; single global instance.
  **[STATIC]**

**Immediate response.** Handler `argc <= 1` → `0x01` + `trans_heartbeat uses host:0x%x
needs more args!` (`0x4af72`); alloc fail → `0x01` + `trans_heartbeat uses host:0x%x can't
acquire a arg's memory!` (`0x920bf`); task fail → `0x01` + `trans_heartbeat uses host:0x%x
start task failed :%d!` (`0x4afa2`); success → `0x00` + `trans_heartbeat uses host:0x%x
start!` (`0x427cc`). **[STATIC]**

**Async report.** Single `0x8a` event (`duss_event_send`, attr 0x1200, payload[0]=0,
payload[1]=1) with text one of:
`trans_heartbeat to host_id:0x%x length:%d interval: %d start failed\r\n` (`0x426e3`),
`trans_heartbeat to host_id:0x%x length:%d interval: %d start sucessed\r\n` (`0x4ad7c`,
typo), `trans_heartbeat stop sucessed\r\n` (`0x7d68d`), `trans_heartbeat stop
failed\r\n` (`0x8068d`). **[STATIC]**

**Classification / exposure / hazards.** **STATE-CHANGING / HAZARD**: creates a local
persistent timer and target heartbeat state, emits periodic `0x2f` traffic until stopped,
uses singleton globals (races/concurrent starts can overwrite/leak timer/param pointers),
and relies on the target's `00/2f` handler; no file/memory contents leaked. Not read-only.
Reachable via `00/89` on any client; affects sender process and target service. **[STATIC]**

---

## 9. `async_ping` — handler `0x1a4010`, task `duss_shell_async_ping_task_entry` `0x1a1a70`

**Addresses.** Handler `0x1a4010` (asm line 236304); task entry `0x1a1a70` (asm line
233898); task name `async_ping_task`; source `duml_perf_ping.c`. Target-side `00/2f`
handler ops: `0x21` start @ `0x1a0350`, `0x20` data @ `0x1a046c` (with
`duss_trans_async_ping` @ `0x1a0090`), `0x22` stop @ `0x1a0424` (with
`duss_trans_async_ping_stop` @ `0x1a0110`), state struct @ `0x2ca000+0xf80`, enable flag
`+0x2ca000+0xf84`. **[STATIC]**

**Payload syntax.**

```text
async_ping host_id=<hex> length=<dec> count=<dec> interval=<dec> [target_machine=<hex>]
```

- `argc` must be **5 or 6** (`sub w9,w8,#5; cmp w9,#1; b.hi` fail). `host_id` (hex),
  `length` (dec), `count` (dec), `interval` (dec) mandatory; `target_machine` (hex)
  optional default 0. Values parsed across `argv[1..]` with full-consume checks.
  **[STATIC]** (`0x1a1a70–0x1a1c48`).
- Bounds (`0x1a1e7c–0x1a1ec8`): `length` passes when `(length+0x15)&0xffff >= 0x19`, i.e.
  `4..65514` (65515 wraps to 0 and fails); `count & 0xffff != 0` (1..65535); `interval` in
  `[1, 999999]` (report says `every %d us`; loop sleeps `interval` µs only when
  `interval >= 11`, otherwise bursts without sleeping). **[STATIC]**
- Message `msg_id=0x2f`, target_machine/host_id, attr `0x40`, payload_len=`length`.
  Start: `sync_v2` with 1,000,000 µs timeout, payload `[0x21, u16 0x4e5f, u16 count]`;
  retries on timeout `-1002` 3 times with 1 s sleeps (`0x1a1f40–0x1a2228`).
  On success, loop `count` times: sends **async** `duss_event_send_v2` `0x2f` with
  payload[0]=0x20, payload[1..2]=seq (`count`-bounded), msg `seq_id` field=seq, payload
  length=`length`, sleeps `interval` µs if >=11 (`0x1a2240–0x1a22a8`). Then stop:
  `sync_v2` payload `[0x22, u16 0x5f4e, u16 count]` with 1 s timeout, retries 3× (`0x1a22b0–
  0x1a2308`); response payload fields read (`all_recv_num`, `all_lost_seq_num`) for the
  report. Target state struct `{+0 recv_count, +2 max_count, +4 enabled}`: op 0x21 sets
  max_count/clears recv/enables; op 0x20 increments recv if enabled and seq<max; op 0x22
  disables and returns counts. **[STATIC]**
- Note the local send loop does not wait for acks; total on-wire volume can reach
  `count * length` bytes (theoretical max ~65535*65514 ≈ 4.29 GB) before the stop message.

**Immediate response.** Handler `argc <= 1` → `0x01` + **`asym ping uses host:0x%x needs
more args!`** (`0x38dc8`; static copy/paste bug in async_ping handler; log still says
`SHELL_ASYNC_PING: args not enough`). Alloc fail → `0x01` + `asym ping uses host:0x%x can't
acquire a arg's memory!` (`0x8bd33`); task fail → `0x01` + `async ping uses host:0x%x start
task failed :%d!` (`0x77813`); success → `0x00` + `async ping uses host:0x%x start!`
(`0x53d0a`). **[STATIC]**

**Async report.** Single `0x8a` event (`duss_event_send`, attr 0x1200, payload[0]=0,
payload[1]=1) with fmt `0x4adc4`:

```text
async_ping end: async_ping to 0x%x for %d times uses %d length data every %d us \r\n
failed counts:%d/%d/%d\r\nall consume time:%ld(us), or %.2f(ms), or %.2f(s)\r\n
average consume time:%ld(us), or %.2f(ms)\r\n
average speed:%.2f(bytes/s), %.2f(kb/s), %.2f(Mb/s)\r\n
```

No per-error line table like ping/asym. **[STATIC]**

**Classification / exposure / hazards.** **STATE-CHANGING + ACTIVE TX / HAZARD**: enables
target async-ping state and emits up to 65535 async messages of up to 65514 bytes each;
if stop fails, target state can stay enabled; huge traffic/CPU/transport load/DoS; task
uses ~192 KiB stack buffer (`0x300e0` frame). No file/memory content disclosure (only
traffic stats). Not read-only. Reachable via `00/89` on any client; target route required.
**[STATIC]**

---

## 10. `route_control` — handler `0x1a4330` (synchronous)

**Addresses.** Handler `0x1a4330` (asm line 236503); calls `duss_mb_find_route_item` @
`0xf0e50` (line 51472; wrapper to `duss_mb_find_route_item_ext` @ `0xf0e60`) and
`duss_mb_control_route_item` @ `0x100b50` (line 67740). **[STATIC]**

**Payload syntax.** `argc` must be **exactly 4** (`cmp w9,#4; b.ne` → `0xe3` error):

```text
route_control item_target=<hex> item_index=<hex> enable|disable
```

- `argv[1]`/`argv[2]` must contain `item_target=<hex>` and `item_index=<hex>` (tokens
  searched in `argv[1..3]`, base 16 `strtoll` with full-consume and non-empty value
  checks); **`argv[3]` is the action token** and must `strcmp` exactly `enable` or
  `disable` (otherwise log `SHELL_ROUTE_CONTROL: invalid enable/disable command %s` and
  return `0xe3`). No range validation before packing.
- Key passed to `duss_mb_find_route_item(mb = client->+8->+0x50, key =
  item_index | (item_target << 8), type=0x12, NULL, &out)`; `type=0x12` matches any route
  type; lookup compares `route_item+0x54` u16 with key low 16 (`0xf0ee4–0xf0ef4`).
  Handler takes `mb+0x48` write rwlock around find/control (lock failure ignored).
- Then `duss_mb_control_route_item(mb, route_item, enable?1:0)`:
  checks/stores `route_item[0]` status byte; on enable: `duss_mb_reference_channel`,
  stores channel at `route_item+0x1c0`, status=1, `mb_push_route_item_table`; on disable:
  internal deactivate/destroy path (`0x100cb0`) and status change; then calls
  `mb_dump_rt` to log the route table. If the route item's own rwlock (`item+0x1b0`)
  fails to lock, it logs `Assertion Comment: lock route_item 0x%04x failed!`, dumps a
  backtrace and calls `exit(-1)` (`0x100c48–0x100ca0`). **[STATIC]**

**Immediate response.**
- `argc != 4` or invalid enable/disable → handler returns `0xe3` (`0x1a44a0`), so shell
  calls `duss_event_resp_err_v2` → single error byte `e3` (expected). **[STATIC]**
- Parsing failures (missing/invalid item token) return 0 without calling the response
  helper (`0x1a451c–0x1a4528`): `resp_buf` remains zeroed and `resp_len` stays at the
  shell-initialized 1008, so the wire reply is likely 1008 zero bytes plus the prepended
  `00` retcode; flagged **[HYPOTHESIS]** on exact emitted length (static path is clear).
- Find/control result: sets `resp_buf[0]=1` and formats via helper `0x1a4dc0`:
  `find route item 0x%x0%x failed: %d!\r\n` (`0x5f3f6`),
  `control route item 0x%x0%x %s failed: %d!\r\n` (`0x86718`) or
  `control route item 0x%x0%x %s success!\r\n` (`0x625fc`), then returns 0.
  No async report. **[STATIC]**

**Classification / exposure / hazards.** **STATE-CHANGING / HAZARDOUS (H5)**: modifies
the executing client's in-memory message-bus route table (route active state, channel
reference, push/pop route list) with no read-only mode. Preserved live runs observed it
dropping the RNDIS/adb route and hanging the USB gadget twice; route table is in-memory
and needs physical power-cycle restore (`n3-permaroot-hunt.md` §7,
`n3-operational-hazards.md` H5). The `exit(-1)` assertion path can kill the daemon.
No file/memory contents leaked; response text only. Reachable via `00/89` on any client;
scope is that client's MB route table. **Do not send.** **[STATIC]+[LIVE]**

---

## 11. Cross-cutting hazards and information exposure

| Surface | Exposure / effect | Evidence |
|---|---|---|
| `route_control` | Live route table toggle; drops RNDIS/adb route / hangs USB gadget; in-memory until power-cycle; lock-failure `exit(-1)` | **[LIVE]** preserved (twice 2026-12-12) + **[STATIC]** |
| `capture --add` | Unbounded write of heap ptr into client pointer array (capacity 16) at `client+0xba8+count*8`; no calloc NULL check; adjacent fields include shell mutex `0xc28`, threadpool handle `0xc30`; del/list trust corrupted count | **[STATIC]** code; **[HYPOTHESIS]** crash/heap corruption |
| `log --v1 <bad>` | `0x1a5cf0` calls `free()` on stack pointer `sp+0x40` when action not `enable`/`disable` | **[STATIC]** (`0x1a5d44–0x1a5d50`) + **[HYPOTHESIS]** abort/heap corruption |
| `log -d/--debug`, `-l`, `-f` | Mutates process-local DUSS log enable/level/format via `duss_log_control`; disable silences logs of executing daemon (same flag as cid 0xfa R9 effect) | **[STATIC]** + **[REPLAY]** (`n3-explore-duss-state-audit.md`) |
| `stat --reset` | Destroys stats vectors/tables for all event clients in process; lock failure `abort()` | **[STATIC]** |
| `trans_heartbeat` | Creates local + target heartbeat timers/state, periodic `0x2f` traffic, singleton global timer/param pointers; races can leak/overwrite | **[STATIC]** |
| `async_ping` | Enables target async-ping state, up to ~4.3 GB burst traffic, stop may fail leaving state; no read wait per send | **[STATIC]** |
| `ping` / `asym_ping` | Active synchronous traffic (length/count controlled, 5 s/1 s timeout each); target handlers stateless echo op0x01/00 but bus/target load possible | **[STATIC]** |
| `dump` | Reads threadpool, MB route/default+strategy tables, channel list, device list, memory accounting stats, topology + **device serial numbers** (`SN=%s`) and field-domain payload names | **[STATIC]** |
| `stat --show` | Reads message-bus traffic stats (msg_id, host/machine ids, channels, routes, counters, timestamps) up to 64 KiB via `0x8a` chunks | **[STATIC]** |
| `capture --list` | Reads client sniffer/capture list (status/mode/hosts/msg_id) | **[STATIC]** |
| `log` gets (`-l get`, `-f get`) | Reads module log level / global log format | **[STATIC]** |

No subcommand among these nine invokes `system`/`popen`, opens files, or exposes raw
file contents. `dump memory` returns allocator statistics (`%s (n): bytes`), not raw
memory; `dump topo`/`device`/`target` and `stat --show` are the main sensitive data
disclosures. **[STATIC]**

---

## 12. Safe read-only probe recipes (for later; **not sent in T01**)

**Preconditions for any future session:** serialize device access; one DUML request at a
time; background with `timeout` + host-side log; check device health/`ps` after; do not
toggle `dji.sec_service` or touch partitions; use receiver `0x5D` (live-proven shell
receiver; immediate reply includes `host:0x...` so the executing client host id is
observable) and NUL-terminated ASCII payload. Capture the full immediate reply and any
`0x8a` async report (`resp_data` hex between `resp_data:` and `msg_send end` if using the
`msg_send` probe path; `resp_len` is authoritative). All of these are still DUML/DUSS
traffic; “read-only” means no state mutation.

| # | Command payload (NUL-terminated) | Expected immediate reply `00 || flag || text` | Expected async | Notes |
|---|---|---|---|---|---|
| R1 | `capture --list\0` | `00 01 capture command list for <client-host> has N instance\r\n...capture uses host:0x<client> config end.\r\n` | none | **Lowest risk read-only**; normally N=0; do not run if count known corrupted (it should not be); synchronous only |
| R2 | `log -f get\0` | `00 01 log get general format 0x<hex>\r\nlog uses host:0x<client> config end.\r\n` | none | read-only `duss_log_control(cmd=7)`; synchronous; no mutation |
| R3 | `log -l get module=0x0\0` | `00 01 log get [0] module level, which is <dec>\r\nlog uses host:0x<client> config end.\r\n` | none | read-only `duss_log_control(cmd=4)`; module must be ≤0x8b; pick 0x0 |
| R4 | `dump memory\0` | `00 00 dump started\n` | `0x8a` `attr=0x1200` chunks `00 <last-flag> <text...>` | threadpool table + memory usage statistics (no raw memory); read-only but spawns task and streams chunks (verify host receives 0x8a; if lost, check daemon log); prefer over `dump topo/device/target` to limit SN/topology disclosure |
| R5 | `stat --show parse\0` | `00 00 stat uses host:0x<client> start!\r\n` | `0x8a` chunks with `protocol parse ...` or `no valid message now!\r\n` | read-only traffic parse stats; may be large (up to 64 KiB / ~8 s at 800 B per 100 ms); `send/recv/forward` also read-only but larger and more metadata-rich |
| R6 (optional) | `stat --show send\0` / `capture --list` | as above | `0x8a` chunks | treat output as sensitive (host ids, msg ids, channel/route names) |

**Explicitly do not send without separate hazard approval:** `route_control` (H5 USB/adb
drop), `capture --add/--del/--set` (state mutation + buffer-overflow path), `log -d/--debug
enable|disable`, `log -l up|down|set`, `log -f set`, `log --v1 ...` (invalid arg free bug;
no useful state anyway), `stat --reset ...` (destructive process-wide stats reset + abort
path), `ping` / `asym_ping` (active TX; large length/count), `trans_heartbeat` /
`async_ping` (persistent timer/target state + large traffic), and `dump
topo/device/target` unless the operator accepts serial-number/topology/route disclosure.
`--v1` with valid `enable`/`disable` is statically no-op but should still be avoided until
the invalid-free bug is reviewed. **[STATIC]+[HYPOTHESIS]**

---

## 13. Remaining gaps / next safe tests

1. **Client/daemon mapping:** preserved live `00/89` replies identify shell client hosts
   `0x1d02` (receiver `0x5D`, mapped to `dji_blackbox`) and `0x1f00` (receiver `0x1F`);
   the daemon owning `0x1f00` and whether `dji_sys` (glass:1 = `0x1c01`) can receive host
   `00/89` are not established in the preserved live material. Offline cross-reference
   against `n3_dji.json` route tables/client init and, later, read-only live shell reply
   text can identify the client host id; do not send exploratory sweeps.
2. **Live framing confirmation for the synchronous subcommands:** only `msg_send`’s
   immediate reply (`00 00 msg send ...`) is preserved live. After approval, R1/R2/R3
   would confirm the predicted `00 01 ...` flag byte and response text without mutating
   state. No live test of `dump`/`stat`/`capture` was performed in T01. **[HYPOTHESIS]**
3. **`log --v1` invalid-free bug:** static code path at `0x1a5d44–0x1a5d50` is clear; whether
   Android `free()` on a stack address aborts outright or corrupts heap should be treated
   as unsafe and not tested live. **[STATIC]+[HYPOTHESIS]**
4. **`capture --add` overflow impact:** static missing bounds/NULL checks at
   `0x1a77a8–0x1a7984`; exact client struct field layout past `+0xc28` and whether
   `duss_mb_capture_dump`/other users can be reached with a corrupted count are inferred
   from offsets (`+0xc28` mutex, `+0xc30` threadpool, `+0xc38` ptr); do not test on live
   device. Confirm array capacity 16 from a later offline/emulated harness. **[HYPOTHESIS]**
5. **`capture --add module=` field semantics:** the callback parses `module=<hex>` into
   entry byte `+3`, but `capture --list` does not print it and the runtime consumer was
   not traced (sniffer path writes `0x43` there). Static cross-reference with `00/aa`
   sniffer message matching remains. **[STATIC]/[HYPOTHESIS]**
6. **`stat --reset` side effects:** exact operational impact of deinitializing per-channel
   stat vectors while the daemon runs was not tested; lock failure `abort()` path is
   static. Keep off live unit pending hazard review. **[STATIC]**
7. **`dump` flag difference:** `dump` uses `duss_mb_dump_router(flag=1)` and `dump target`
   uses `flag=0` (the latter branches to a different hash/target-list dump at
   `0xe84c4–0xe84ec`); exact section difference and whether any other `dump` word matches
   a hidden argument were only partially traced. No live run. **[STATIC]**
8. **Async report destination:** report header target_host is copied from
   `task_arg+0x0e` (header offset `+0x06`), which `trackA2` §6.4 called source_host; static
   offsets show `+0x08` is the header start so the field is `msg+0x06` (target_host in the
   `trackA2` §2 struct). Preserved live `msg_send` reports did arrive as `0x8a`; re-check
   the exact bridge field mapping if report routing matters. **[STATIC]/[REPLAY]**
9. **`route_control` key/field semantics:** key `item_index | (item_target << 8)` and
   log format `0x%x0%x` were statically read; exact route-table target/index naming and
   behavior of enabling a previously disabled route (channel refcount / push) were not
   exercised. Treat as hazardous; no live probe. **[STATIC]**
10. **No live TX in T01:** all nine subcommands remain unexercised from the host in this
    track; the safe recipes in §12 are proposals only. Re-validate the R9 caveat before
    using device logs as the sole oracle for shell task reports (`dji_sec` logs were
    silenced by the earlier `00/fa` log-disable; the executing shell client may be a
    different daemon with logging still intact). **[REPLAY]**
