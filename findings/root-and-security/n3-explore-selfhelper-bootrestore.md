# N3 exploration T10 — `0x54/0x30` self-helper alternatives & boot0/boot1 restore + recovery-L2 `/res/keys`

**Scope:** offline mapping/plan for (a) the self-host `0x54/0x30` SWARM md-upgrade path and
(b) `boot0`/`boot1` restore and recovery-L2 `/res/keys` verification. Worktree
`research/n3-unexplored` @ `08baaed`, 2026-12-19.

**No device writes, no ptrace/patch, no DUML/DUSS execution, no slot/boot/env/RPMB changes,
no reboots.** Device access was limited to one read-only `adb shell` baseline query through
`ssh root@<lab-pi>` (2026-12-19). Offline checks read local artifacts/captures and
`~/goggles-backup/` only.

Evidence labels: **[LIVE]** observed on device in this session; **[REPLAY]** preserved live
dumps/logs or recorded device evidence re-read offline; **[STATIC]** binary/config/decomp
analysis; **[HYPOTHESIS]** inference not byte/live proven; **[EXTERNAL]** outside report or
upstream reference.

---

## 0. Executive summary

### (a) `0x54/0x30` self-helper

1. **[STATIC]** The `0x54/0x30` handler is registered **only on the `dji_sys` `system` client
   host `0x1c01`**. `sys_platform_e1e_wm280_post_init` (starts at `dji_sys` `0x1162b0`) gets
   that client via `get_system_client` (`0xb55d0` → global pointer `[0x1a2f50]`, stored at
   `0xb4d9c` from the EAGLE/system client created at `0xb4c94`) and calls
   `duss_event_register_dynamic_command` for `0x54/0x30` at `0x116480` (descriptor
   `0x1a0ce8`). The handler is `sys_event_swarm_upgrade_control @ 0x115940`: session id at
   `msg+0x14`, action byte at `msg+0x18`; action `1` spawns `swarm_md_upgrade_task @ 0x116030`
   (root `system()` unzip + chmod + execute `/blackbox/upgrade/md_upgrade/upgrade_script.sh`),
   action `0` spawns the fw variant, action `2` stops.
2. **[STATIC + LIVE]** Host DUML `00/89` shell executions live in `dji_blackbox` host `0x1d02`
   (receiver `0x5D`) or `dji_sys` `all` client host `0x1f00` (receiver `0x1F`). Their route
   tables (`blackbox_local`, `all`) have **no local route key `"1c1"` (0x1c01)**; `system`'s
   own table also lacks `"1c1"`. `msg_send host_id=0x1c01` therefore returns `-1007`
   ("no resource/no route"); with `target_machine=0x900` all local routes also miss (`-1007`);
   local sends require `target_machine=0x0`. Raw DUML `0x54/0x30` returned `e0` (dispatcher
   unknown-command code).
3. **[STATIC]** `tools/root/odji_patch_bl.c` constants/encoding verify against
   `/tmp/zv900/libduml_frwk.so`: file offset `0x1a750c` bytes `75 af ff 97` = `0x97ffaf75`
   = `bl 0x1942e0 <duss_event_send>`; targets `duss_event_send_self @ 0x1962b0`
   (`0x97ffb769`) and `..._v2 @ 0x196370` (`0x97ffb799`) exist. **But the patched call site
   `0x1a850c` is the 00/8a report send at the end of `msg_send_task`, not the target-event
   send.** The target send uses `duss_event_send_sync_v2` at `0x1a8cbc` (legacy) or
   `duss_event_send_sync_v3` at `0x1a8cf0` (v3). Patching `0x1a850c` to
   `duss_event_send_self` would enqueue the `msg_id=0x8a` report into the **executing
   client's** local msgq (`client+0x10`) — never into the `0x1c01` system client and never
   into the `0x54/0x30` handler. In addition, the helper is documented to patch `dji_sys`,
   while the live-proven `0x5D` shell executes in `dji_blackbox` (`0x1d02`); even in
   `dji_sys`, receiver `0x1F` executes on the `all` client `0x1f00` (which also has no route
   to `0x1c01` and does not own the `0x54/0x30` registration).
4. **[STATIC + REPLAY]** PTRACE/SELinux blocks it independently: plat CIL allows self-ptrace
   only for selected domains (e.g. `crash_dump`, `shell`, `mediaserver`, ...), allows
   `crash_dump → dji_domain` ptrace, and has **no** `allow dji_domain/dji_services self
   (process ptrace)`; vendor CIL adds self-ptrace only for `dji_glasses` and
   `dji_wireless_mic`, not `dji_services`. `su` is in `sys_ptrace_violators`. In addition,
   `dji_domain` lacks `execute` on `system_data_file` (`plat_sepolicy.cil:5671` list has no
   execute, `:5723` neverallow; vendor `execute_violators` includes `dji_services`), so the
   helper cannot be executed from `/data/local/tmp` as `dji_services` via the 19/31 RCE;
   `su:s0` can execute it but cannot ptrace `dji_services` (and cannot send DUSS datagrams).
5. **[STATIC/LIVE pieces; chain HYPOTHESIS]** A valid alternative exists without patching:
   a **two-hop nested `00/89` shell pivot**. Host DUML `00/89` at receiver `0x5D`
   (`dji_blackbox`) sends a `msg_send` to `dji_sec` `0x1c04` (`cmd_set=0x00`, `cmd_id=0x89`)
   whose ASCII hex payload is an inner `msg_send target_machine=0x0 host_id=0x1c01
   cmd_set=0x54 cmd_id=0x30 data=0x<session,action>`. `dji_sec` has the built-in `00/89`
   shell on every DUSS client (live sweep cid `0x89` answered `e3`), and its `SEC` route
   table has `"1c1"` → local direct host `glass:1` (`0x1c01`). The inner `msg_send` therefore
   routes to `0x1c01` with `target_host=0x1c01` (passes the socket target-host check) and
   dispatches the `0x54/0x30` handler. The full two-hop chain has **not** been executed live.
   Secondary second-hop peers with a `1c1` route: `whoami 0x0000` (same process as `dji_sys`),
   `dji_upgrade 0x1c05`, `dji_glasses 0x1c00` (shell presence untested, lower confidence).
6. **[STATIC]** `00/89 msg_send` itself cannot register handlers or add routes; the shell has
   a fixed 10-subcommand table and `route_control` only enables/disables existing route
   items (self route absent) and is a known USB-drop hazard. `dji_sys` imports and calls
   `duss_event_send_self` at ~25 internal sites with fixed internal state/temp/kpanic msg
   ids; static scan found no generic host-controlled self-send handler and no direct `bl`
   caller of `0x115940`/`0x116030` outside the dynamic table. The on-device `duss_shell`
   binary is a separate client blocked by `/tmp` flock/rmlsync config and su SELinux; not a
   trigger path.

### (b) boot0/boot1 restore and recovery-L2 `/res/keys`

1. **[REPLAY/STATIC]** `boot0` (4 MiB) sha256 `664fdc90…`, prefix `0x1135e0` =
   OTA `bootarea.img` sha256 `14c2609c…`, IM*H date `0x20260609` (fw-1000 LK);
   `boot1` sha256 `435cc087…`, date `0x20260325` (fw-0900 LK). Live 2026-12-19: both boot
   nodes exist (`179:8`/`179:16`), size 8192 sectors (4 MiB), `force_ro=1` on both.
2. **[REPLAY/new correction]** Both `boot0.img` and `boot1.img` contain a **992-byte nonzero
   block at `0x1135e0..0x1139c0`** (different contents, entropy ≈7.8) before the zeros and
   (on boot0) the `im` marker at `0x3ffe00`. Therefore the doc statement "boot0 differs from
   zero-padded `bootarea.img` only by `im`" is inaccurate: zeroing `im` in `boot0.img` gives
   sha256 `4b4e1c95…`, not the documented padded golden `0fe184d5…`; `0fe184d5…` is the hash of
   `bootarea.img` zero-padded from `0x1135e0` to 4 MiB. Restore verification must use the
   exact 4 MiB backup image hashes (`664fdc90…` / `435cc087…`) or verify prefix
   `14c2609c…` separately, not assume `0fe184d5…` describes live boot0.
3. **[REPLAY/STATIC]** The only write path claimed live is the `safe_restore.py` v2
   `dji_services` 19/31 RCE chunked `busybox dd` transport, exercised on `panic` rehearsal
   (and reported on inactive `vendor`/`system`). It has **never** been exercised on
   `boot0`/`boot1`; `force_ro` toggling through the RCE, block writes to the boot nodes,
   readback and post-restore boot are untested. `safe_restore.py` still has live gate
   defects: G5 active-slot parser misses `androidboot.slot_suffix=` (returns `unknown`);
   G6 allows `boot0`+`boot1` in one invocation and does not check `EXT_CSD[179]`
   (`slot_of` uses software slot, not hardware selector); G9 misses `/system` (`dm-0`) and
   `/vendor` (`mmcblk0p16`); no SKU check; selftest lacks G4/G8/G9/live-G5/pair coverage.
   Current `EXT_CSD[179]` hardware selector is **unknown from su** (`mmc_utils` open denied);
   identity bind + running slot_2 implies boot1/fw-0900 selected, but that is a hypothesis.
4. **[REPLAY/LIVE/STATIC]** Recovery-L2 identity is now resolved for the live fw-0900 rootfs:
   `/res/keys` (read-only rootfs pull, 2026-12-17) is 2791 B, sha256 `5c07294f…`, AOSP
   verifier format with **2 RSA-2048 keys**: key 0 has exponent 3 and modulus matching the
   AOSP `testkey.x509.pem` inside `/system/etc/security/otacerts.zip` (same hash
   `07762da7…` in fw-0900 and fw-1000); key 1 is `v2`-prefixed, exponent 65537, modulus
   matching the DJI certificate (CN=Dji) embedded in every stock OTA signature. `verify_file`
   runs `cat /proc/cmdline | grep mp_state=engineering`: **engineering** selects key 0
   (then can try key 1), **production** (`mp_state=production` on this unit) starts at
   **key 1 only**. Historical recovery logs in the `cache.img` backup confirm:
   `2 key(s) loaded`, `read key e=3 hash=20`, `read key e=65537 hash=20`,
   `whole-file signature verified against RSA key 1`, RPMB anti-rollback `3697344512`
   (`0xdc610000`) vs image header 0 → pass, and successful OTA installs for target_build
   29024/24631/18951/32056. AOSP testkey is **not** a production bypass; unsigned/custom
   package rejection was not live-tested in this session. Live `/res` exists but
   `ls -la /res` is denied from `su:s0` (SELinux `rootfs`), as are `/cache/recovery/*`.
5. **[STATIC]** No AP BootROM/fastboot recovery exists; simultaneous `boot0`+`boot1` loss is
   unrecoverable. Recovery entry via `boot.mode=recovery` without an updater tail that
   resets `boot.mode=none` risks a recovery reboot loop with no in-recovery clear path.

---

## 1. (a) `0x54/0x30` self-helper path — static verification

### 1.1 The sink: registration and handler

Evidence: `/tmp/zv900/dji_sys` disassembly; `/tmp/zv900/libduml_frwk.so`/`.asm`;
[`n3-permaroot-hunt.md`](n3-permaroot-hunt.md) §1/§5/§7;
[`n3-explore-duss-peers.md`](n3-explore-duss-peers.md) §3.1.

- **Registration site (fw-0900 `dji_sys`):** `sys_platform_e1e_wm280_post_init` begins at
  `0x1162b0`. It calls `get_system_client @ 0xb55d0` at `0x1162d0`; `0xb55d0` implements
  `return *(global *)0x1a2f50` (`0xb55d4: ldr x0,[x8,#0xf50]`). The EAGLE/system event
  client is created via `duss_event_create_client_more_config @ 0xb4c94`, stored at
  `[x19+0x300]`, and copied to `[0x1a2f50]` at `0xb4d94-0xb4d9c`.
- **Dynamic registrations on that client (`x19`):**
  `00/42` at `0x1162e8`; `54/10` at `0x116350`; `54/11` at `0x1163b8`; `54/12` at
  `0x116420`; **`54/30` at `0x116480`** (`mov w1,#0x54`, `mov w2,#0x30`, descriptor pointer
  `0x1a0ce8`); `09/c0` at `0x1164f0`. `[STATIC]`
- **Target descriptor/handler:** `sys_event_swarm_upgrade_control @ 0x115940`
  (peers report; matched by disassembly):
  - logs `SWARM: upgrade control session_id: %d, action_type: %d` (`0x115980` reads
    `w21=[x1+0x14]`, `0x115988` reads `b19=[x1+0x18]`; string offset `0x18b9b` at
    `0x1159a4`).
  - Action `2`: stop path at `0x1159bc-0x115a7c` (checks state byte at `0x1a46ed`; destroys
    timer if state ≠ `0xf`, sets state `0xf`).
  - Non-stop action: compares requested session with stored global session at
    `0x1a46e8` (`0x115a0c-0x115a18`); if equal logs `SWARM: already in upgrade state, or
    same session` (`0x18bd3` at `0x115a4c`) and returns without spawning. If different,
    stores session/action/client at `0x1a46e8..`, and for **action 1** creates task
    `0x116030` at `0x115ad0-0x115af8` (`mov w9,#0x116030` at `0x115adc`); action `0`
    creates `0x115570` (fw variant) at `0x115aac`.
  - **Task `0x116030`:** calls `system()` at `0x116074` (format string at file offset
    `0x29d43` = `busybox unzip -o /blackbox/system/md_upgrade.zip -d /blackbox/upgrade/`),
    `chmod` at `0x116114`, executes `/blackbox/upgrade/md_upgrade/upgrade_script.sh` at
    `0x1161d0`, then sets state `0x6400`. No signature/whitelist check in this chain.
- **Which client needs the event:** only client `0x1c01` owns the `0x54/0x30` dynamic
  hash-table entry. `00`, `1f00` (all), and `0000` (whoami) are separate DUSS clients in the
  same `dji_sys` process; `all`/`whoami` do not receive this registration. `[STATIC]`
- **No other direct trigger found:** a scan of every `bl` in `/tmp/zv900/dji_sys` text
  (vaddr `0x70250`, size `0x11ea80`) found **zero direct calls** to `0x115940` or
  `0x116030`; only dynamic table dispatch reaches them. `[STATIC]`

### 1.2 Why host `00/89 msg_send` cannot reach `0x1c01` directly

Evidence: `/tmp/zv900/n3_dji.json` route tables; `/tmp/zv900/libduml_frwk.asm`;
[`n3-duss-raw-framing.md`](n3-duss-raw-framing.md) §6;
[`n3-explore-duss-peers.md`](n3-explore-duss-peers.md) §2/§2.1.

- **`msg_send` mechanics:** `duss_event_shell @ 0x1a2570` subcommand `9` (`msg_send` handler
  `0x1a46e0`, task `0x1a8040`) parses
  `msg_send target_machine=<hex> host_id=<hex> cmd_set=<hex> cmd_id=<hex> data=0x<hex>
  [count=<dec>]` (legacy; `v3 mid=...` variant adds attr `0x2000`). It builds an internal
  event message (`msg_id = cmd_id | cmd_set<<16` at `0x1a8bbc/0x1a8bf0`, target machine
  `[msg+4]` at `0x1a8bec`, target host `[msg+6]` at `0x1a8be8`, attr `0x40` at `0x1a8bd8/f4`,
  length `[msg+0x10]`, payload `[msg+0x14]`) and calls `duss_event_send_sync_v2` at
  `0x1a8cbc` or `_v3` at `0x1a8cf0`. `[STATIC]`
  (`trackA2-duss-shell.md` §5; `libduml_frwk.asm` lines 241138-241216).
- **Route lookup:** `duss_mb_send_v2 @ 0xe5420` builds lookup key
  `target_host | (target_machine << 16)` at `0xe5510` and looks it up in the **sending
  client's** route table (`util_ht_get` at `0xe551c`). A miss returns `-1007`
  (`0xe5460` defaults to `-1007`). Local route entries are stored with target_machine 0;
  live tests confirmed `target_machine=0x0` routes local peers while `0x900` returns
  `-1007` (`/tmp/zv900/evidence/logs/system.log.2:185763`, later `target_machine=0` success
  in `n3-duss-raw-framing.md` §6). `[STATIC/LIVE]`
- **Relevant route tables (`/tmp/zv900/n3_dji.json`):**
  - `system_service/system` (dji_sys `0x1c01`, sender/receiver client): local
    status=1 routes include `00` whoami:0, `1c0`, `1c2`-`1c7`, `1c4`, `1d2`, `1f0`, `50`,
    `e3`/`e4`/`e6`/`e7`, etc. **No `"1c1"` key.** (So even the `0x3c` shell on the system
    client cannot `msg_send` to itself — live `-1007` recorded in `n3-permaroot-hunt.md`
    §7.)
  - `blackbox_service/blackbox_local` (`0x1d02`, receiver `0x5D`): local status=1 keys
    `00` (whoami:0), `1c0`, `1c4`, `1c5`, `1d0`, `1e7`, `20`, `30`, `36`, `40`, `81`, `a0`.
    **No `"1c1"` key.**
  - `system_service/all` (`0x1f00`, receiver `0x1F`): local keys `1e0`, `20`, `87`, `a0`,
    `a1` (all local direct_host `glass:1` aliases, not `1c1`). **No `"1c1"` key.**
  - `system_service/whoami` (`0x0000`): `"1c1"` target glass:1 local direct_host glass:1;
    also `20`.
  - `sec_service/SEC` (`0x1c04`): contains `"1c1"` → target glass:1, local direct_host
    glass:1 (plus `1c0`, `1c2`, `1c5`, `1d2`, `e6`, etc.).
  - `upgrade_service/sec_upgrade` (`0x1c05`): contains `"1c1"` local glass:1.
  - `glass_service/gls_sdr` (`0x1c00`): contains `"1c1"` local glass:1.
- **Host DUML reachability/live negatives:**
  - `[REPLAY]` DUML `00/89` is answered by receivers `0x1F` (shell host reported `0x1f00`)
    and `0x5D` = `dji_blackbox` (shell host `0x1d02`); receivers
    `0xBC/0x1C/0x5C/0x9C/0x3C` did not answer `00/89` in that fresh test (the earlier
    `n3-permaroot-hunt.md` §7 note of a `0x3c` shell self-send `-1007` and the
    `LEXICON.md` row saying `0x3C` answers conflict; treat direct `0x3c` shell reachability
    as unresolved and not needed).
  - `[REPLAY]` Live host `00/89 msg_send` from receiver `0x5D` to `dji_sec` host `0x1c04`
    works (`failed count: 0/1`, peer answered; sweep cid `0x89` returned `e3` = shell
    built-in reached on `dji_sec`). Self-send to `0x1c01` returned `-1007`; raw DUML
    `0x54/0x30` returned `e0`.
  - `[STATIC/HYPOTHESIS]` The raw DUML `0x54/0x30 -> e0` result means the raw frame did not
    reach the dynamic `0x54/0x30` table on client `0x1c01`; the exact DUML→event bridge
    client mapping (whether `0x3c` frames are dispatched on `0x1c01` or `0x1f00`) is not
    visible in the stripped daemon artifacts and remains open.
- **Alias-host shortcut rejected (`[STATIC/HYPOTHESIS]`):** Several route entries route
  e.g. `"20"` (mobile:0) locally to `direct_host glass:1`. Sending to `host_id=0x200`
  delivers the datagram to `@/duss/mb/0x1c01`, but **keeps `target_host=0x0200`**. The
  socket read callback `duss_mb_socket_read_cb @ 0xe1600` checks `target_host` at
  `0xe1954-0xe1960` against the client's own host id (`[x20]`): on mismatch it does not
  dispatch locally; it executes the protocol forward at `0xe16a4` (`protocol table
  @ 0x271898`, `+0x20 = duss_mb_router_forward @ 0xfed80`) — for `system` table key `"20"`
  that is the ADB route to `127.0.0.1:22345`, not the `0x54/0x30` handler. So the alias
  table is not a direct handler-invocation shortcut.
- **No sender validation:** `duss_event_shell @ 0x1a2570`, `duss_event_handle_one
  @ 0x1902f0`, and `duss_event_get_cmd_desc @ 0x19e160` dispatch by `msg_id` only
  (`get_cmd_desc` hashes `[msg]` at `0x19e198`), with no source-host/source-machine check
  (`trackA2-duss-shell.md` §8). The only host check is the receiver socket's
  `target_host == own_host` check above; a message addressed to `0x1c01` satisfies it.

### 1.3 What `odji_patch_bl` actually patches (and why it cannot work)

Evidence: [`../../tools/root/odji_patch_bl.c`](../../tools/root/odji_patch_bl.c);
[`n3-duss-event-self-helper.md`](n3-duss-event-self-helper.md);
`/tmp/zv900/libduml_frwk.asm`.

| Item | Verified value | Evidence |
|---|---|---|
| Call site | `0x1a850c` (`libduml_frwk.so` file offset `0x1a750c`, bytes `75 af ff 97`) | `libduml_frwk.asm:240711`; offline bytes |
| Original instruction | `0x97ffaf75` = `bl 0x1942e0 <duss_event_send>` | `0x1a850c`; encoding recomputed |
| `self` target | `duss_event_send_self @ 0x1962b0`; `bl` encoding `0x97ffb769` | `libduml_frwk.asm:222043` |
| `self_v2` target | `duss_event_send_self_v2 @ 0x196370`; encoding `0x97ffb799` | `libduml_frwk.asm:222093` |
| What `0x1a850c` sends | **00/8a report message**, not the target event | see below |

- **`msg_send_task @ 0x1a8040` has two distinct send paths:**
  1. **Target event send (inside the count loop):** event message built at `sp+0x10158`:
     `msg_id` at `0x1a8bbc`, target_host `[+6]` at `0x1a8be8`, target_machine `[+4]` at
     `0x1a8bec`, attr `0x40` at `0x1a8bd8/f4`, length `[+0x10]` at `0x1a8bf8`, payload copied
     at `0x1a8bfc`. Sent with `x0=[x26]` (task client) via `duss_event_send_sync_v2` call at
     `0x1a8cbc` or `duss_event_send_sync_v3` at `0x1a8cf0`. This is the only call that
     determines the target host/route.
  2. **Report send (after the loop):** report built at `sp+0x158`: `msg_id=0x8a` at
     `0x1a836c`, target_host = original message's `source_host` (`ldrh w9,[x26,#0xe]` at
     `0x1a8370`, stored `[sp+0x15e]` at `0x1a83b0`), attr `0x1200` at `0x1a8380`/`0x1a83b4`,
     payload length `strlen(report)+2` at `0x1a84f8-0x1a8508`. At `0x1a8500` x1=`sp+0x158`;
     at `0x1a8504` x0=`[x20]` = `task_arg->client`; at `0x1a850c` calls
     `duss_event_send(client, report)`. **This is the call `odji_patch_bl` replaces.**
- **Effect of replacing `0x1a850c` with `duss_event_send_self @ 0x1962b0`:**
  `duss_event_send_self` expects `(client, msg)`, reads length `[x1+0x10]` at `0x1962d8`,
  zeroes `[x1+0xa]`/`[x1+0x4]` at `0x1962dc/e0`, loads `x0=[client+0x10]` at `0x1962e8`,
  adds `0x14` at `0x1962ec`, and calls `duss_osal_msgq_send` at `0x1962f0` — i.e. it pushes
  the **0x8a report message** into the **same executing client's local msgq**. `0x8a` is not
  one of the 10 framework built-ins (`00/00`, `00/2f`, `00/89`, `00/8f`, `00/be`, `00/bf`,
  `00/fa`, `00/8e`, `00/aa`, `51/05`; table `0x272718`), and it is never delivered to client
  `0x1c01` or handler `0x54/0x30`. Thus even a successful patch would not trigger the SWARM
  sink. `[STATIC]`
- **`patch_v2` (`duss_event_send_self_v2 @ 0x196370`)** has the same report-call-site
  problem; it differs only by not zeroing `[x1+0xa]`/`[x1+0x4]` (`0x19639c-0x1963a8`).
  `[STATIC]`
- **Process/client mismatch:** the helper's usage (`odji_patch_bl.c:24-27`) runs against
  `$(pidof dji_sys)`. The live-proven `00/89` shell receiver `0x5D` is `dji_blackbox`
  (host `0x1d02`), a different process mapping of `libduml_frwk.so`. Patching `dji_sys`
  cannot alter `dji_blackbox`'s `msg_send_task`. The live `0x1F` responder is `dji_sys`
  `all` client `0x1f00`, not the `system` client `0x1c01`; its route table lacks `"1c1"`
  and self-enqueueing a report into `0x1f00` still does not reach the `0x1c01` handler.
  `[STATIC/LIVE]`
- **What is right in the helper:** `find_site()` correctly finds the executable
  `libduml_frwk.so` mapping in `/proc/<pid>/maps` and computes runtime address
  `start + (SITE_OFF - off)`; word-check logic `ORIG_WORD`/`SELF_WORD`/`SELF_V2_WORD` matches
  this build; `restore` refuses unless a patched word is present. Those checks do not fix
  the wrong call site or the execution/ptrace blocks below. `[STATIC]`

### 1.4 Why PTRACE/SELinux (and exec) blocks the helper

Evidence: `/tmp/zv900/plat_sepolicy.cil`;
`/tmp/opencode/stock-vendor-0900/etc/selinux/vendor_sepolicy.cil` (sha256 `75e775b5…`,
identical to the `vendor2` extracts); [`selinux-and-injection.md`](selinux-and-injection.md)
§1; [`n3-duss-raw-framing.md`](n3-duss-raw-framing.md) §5.

- **SELinux ptrace (type enforcement, default deny):**
  - `plat_sepolicy.cil:5388`: `(allow dji_domain self (process (fork sigchld … setrlimit)))` —
    **no `ptrace` in the list**.
  - Self-ptrace allows exist only for selected domains: `crash_dump self`
    (`plat:5271`), `shell self` (`:10651`), `mediaserver self` (`:9691`), `audioserver self`
    (`:12882`), `isolated_app self` (`:13861`), `priv_app self` (`:14508`), etc.
  - Cross-domain ptrace: `crash_dump → dji_domain` (`plat:5272`) and
    `crash_dump → base_typeattr_364` (`:13200`). No `dji_domain`/`dji_services` cross-domain
    ptrace allow.
  - `neverallow base_typeattr_57 base_typeattr_58 (process (ptrace))` (`plat:4713`);
    `base_typeattr_57 = appdomain minus sys_ptrace_violators` (`plat:17577`),
    `base_typeattr_58 = domain minus appdomain` (`:17576`). `sys_ptrace_violators = { su }`
    (`plat:773`; vendor adds `init shell su`, vendor `vendor_sepolicy.cil:52`).
  - Vendor CIL grants self-ptrace only to `dji_glasses` (`:1246`) and `dji_wireless_mic`
    (`:1783`), plus `debug_ptrace_violators` (`:55`); `dji_services` self rules are
    capability/execmem/sockets, no process ptrace (`:1388-1397`).
  - Therefore `PTRACE_ATTACH` on `dji_sys` from `dji_services` (both are `dji_services`
    domain) is denied because no allow rule exists; from `su:s0`, no ptrace allow to
    `dji_services` and `su` is in `sys_ptrace_violators` (prior live `su` ptrace denial
    recorded in `n3-duss-event-self-helper.md` / `selinux-and-injection.md`).
- **Execution domain block:** `plat_sepolicy.cil:5671` allows `dji_domain` on
  `system_data_file:file` ioctl/read/write/create/.../open **but not `execute`**;
  `plat:5723` has `(neverallow base_typeattr_96 system_data_file (file (execute)))`;
  vendor `execute_violators` includes `dji_services` (`vendor_sepolicy.cil:23`). Live
  `/data/local/tmp` and `/blackbox/system` are `system_data_file`. Thus the RCE command
  path `foo;/data/local/tmp/odji_patch_bl ...` would be refused at exec in `dji_services`
  (and a helper placed in `/vendor` could execute via `vendor_file` but still hits the
  ptrace wall). `su:s0` can execute `system_data_file` (`plat:10781`), but
  `su:s0` lacks `ptrace` to `dji_services` and also lacks `unix_dgram_socket sendto` to
  DJI sockets (`n3-duss-raw-framing.md` §5 live `sendto` EACCES).
- **Net:** the self-helper is blocked at three independent layers: wrong call site/report
  message, wrong process/client for the live shell, and SELinux ptrace/exec. `[STATIC]`

### 1.5 Alternatives now that host→`dji_sec` `msg_send` works

#### 1.5.1 Two-hop nested `00/89` shell pivot (recommended plan, not executed)

Components verified: **[LIVE/REPLAY]** `0x5D` shell and host→`0x1c04` message delivery;
`dji_sec` built-in `00/89` dispatch (sweep cid `0x89` → `e3`); **[STATIC]** `SEC` route
`"1c1"` → local `glass:1` `0x1c01`; no sender checks in shell/dispatcher; `0x54/0x30`
registration on `0x1c01`; socket target_host check passes because inner target_host is
`0x1c01`. **Full chain = HYPOTHESIS until exercised with approval.**

Proposed command shape (planning only; **do not send in T10**):

1. **Outer DUML frame** to receiver `0x5D` (`dji_blackbox`, host `0x1d02`):
   `cmd_set=0x00`, `cmd_id=0x89`, payload = NUL-terminated ASCII string:
   ```
   msg_send target_machine=0x0 host_id=0x1c04 cmd_set=0x00 cmd_id=0x89 data=0x<hex>
   ```
   where `<hex>` is the ASCII bytes of the inner shell command plus a trailing `00`
   NUL:
   ```
   msg_send target_machine=0x0 host_id=0x1c01 cmd_set=0x54 cmd_id=0x30 data=0x0100000001000000
   ```
   - `target_machine=0x0` is required for local routes; `0x900` misses (`-1007`).
   - `data=0x...` must have the `0x` prefix and an even number of hex digits (the shell's
     hex decoder starts at `eq+3`; `trackA2-duss-shell.md` §5.2). The inner command must be
     NUL-terminated in the outer payload.
   - The outer `msg_send` sends `cmd_set=0x00, cmd_id=0x89` to host `0x1c04`; `dji_sec`
     has the framework built-in `00/89` on its client and runs the inner shell command in
     `dji_sec`'s context.
2. **Inner `msg_send` (executes in `dji_sec` client `0x1c04`):** route lookup in `SEC` table
   for key `0x1c01` finds `"1c1"` → local direct host `glass:1` (`0x1c01`), socket
   `@/duss/mb/0x1c01`. The delivered message has `target_host=0x1c01`, which matches the
   receiver client's own host at `0xe1954-0xe1960`, so it is dispatched (not forwarded).
   `duss_event_handle_one` dispatches `msg_id=0x00540030` to the `0x1c01` dynamic table →
   `sys_event_swarm_upgrade_control @ 0x115940`. The inner sync send returns after the
   handler returns (handler only spawns the task); the task then runs the root
   `md_upgrade.zip` step if planted.
3. **Payload for action 1:** 8 bytes at `msg+0x14`: session_id u32 LE at `+0x14`,
   action byte at `+0x18` (`data=0x0100000001000000` means session=1, action=1). Choose a
   session id **different from the stored global session** at `0x1a46e8` (initial/unknown
   from userland; same id is silently ignored by `0x115a18-0x115a60`); a fresh random u32
   is safer than 1. Action `1` = md variant; `0` = fw variant (different path), `2` = stop.
4. **Observation caveats:** outer sync `msg_send` reply only confirms the inner shell was
   spawned; the inner `msg_send_task` report (`00/8a`) is sent by `dji_sec` to the outer
   `source_host` (`0x1d02`), where `00/8a` is not a known handler (likely unknown-command
   log). `dji_sec` DUSS logging was silenced by prior `0xfa` sweep (R9 state; check live
   before relying on logs). Reliable observation: `/blackbox/system/system.log` for
   `dji_sys` `SWARM:` lines (dji_sys logging not silenced), or a benign marker file
   written by the upgrade script. Before any real payload, a route-only proof with inner
   `host_id=0x1c01 cmd_set=0x00 cmd_id=0x00 data=0x41424344` (built-in ping) would avoid
   touching the SWARM handler, if approved.

**Why it should work statically:** `duss_event_shell` has no sender check; `dji_sec`'s
client is created with the framework built-ins; `SEC` route table contains `1c1` (see
§1.2); `duss_event_get_cmd_desc` looks only at `msg_id`; `dji_sys` `0x1c01` dynamic table
contains `0x540030`. **Remaining risks:** target-host/machine handling in the unstripped
DUML bridge of `dji_sec` (the `00/89` message arrives via MB local socket, so it uses the
normal event receive path, not DUML ingress); inner task timeout 5 s; handler state
collision; `dji_sec` may be stopped if `dji.sec_service=0` (live prop currently `1`).

#### 1.5.2 Other second-hop peers / direct routes

| Route | Table evidence | Status |
|---|---|---|
| `0x5D` blackbox → `0x1c04` dji_sec → `0x1c01` dji_sys | blackbox `1c4` + SEC `1c1`; host→dji_sec live-proven; dji_sec 00/89 built-in live `e3` | Best candidate; full 2-hop untested |
| `0x5D` blackbox → `0x0000` whoami (dji_sys) → `0x1c01` | blackbox `00` whoami:0; whoami table `1c1` → glass:1; socket `@/duss/mb/0x0` live | Second hop stays inside dji_sys; shell on whoami untested; **untested** |
| `0x5D` blackbox → `0x1c05` dji_upgrade → `0x1c01` | blackbox `1c5`; sec_upgrade `1c1` → glass:1; socket `0x1c05` live | Shell presence assumed (uses libduml_frwk); touching upgrade daemon has state hazard; **untested** |
| `0x5D` blackbox → `0x1c00` dji_glasses → `0x1c01` | blackbox `1c0`; gls_sdr `1c1` → glass:1; socket live | DUSS handler table unmapped; receiver `0x1C` did not answer `00/89`; **low confidence** |
| `0x5D` blackbox → `0x1c01` direct | blackbox table lacks `1c1` | Live `-1007`; impossible via route table |
| `0x1F` dji_sys `all` (`0x1f00`) → `0x1c01` | `all` table lacks `1c1` (only aliases `20/a0/a1/1e0/87` to glass:1) | Local send `-1007`; alias host fails target_host check → forward path, not handler; impossible |
| `0x3C` dji_sys `system` (`0x1c01`) shell → self | `system` table lacks `1c1` | Self `-1007`; raw DUML `0x54/0x30` returned `e0`; no loopback route |

#### 1.5.3 Can `00/89 msg_send` itself invoke the right handler/registration?

- **Registration:** no. The shell command table (`0x26e190` / `trackA2-duss-shell.md` §3)
  has 10 subcommands: `dump`, `ping`, `log`, `stat`, `capture`, `asym_ping`,
  `trans_heartbeat`, `async_ping`, `route_control`, `msg_send`. None calls
  `duss_event_register_dynamic_command`; registration is process-local in `dji_sys` init
  (`0x116480`) and cannot be invoked by a message handler except a handler that already
  does so (none found).
- **Route add/change:** `route_control` (`0x1a4330` / `route_control` helper) toggles existing
  route items by target/index in the current client table; no self route exists to enable,
  and the subcommand is a documented USB/RNDIS-drop hazard (observed twice;
  `n3-permaroot-hunt.md` §7). Do not use.
- **Self-send API:** `dji_sys` imports `duss_event_send_self` (`dynsym` line 280; PLT
  `0x18dd00`) and calls it at many internal sites (e.g. `0xdd184`, `0xdd210`, `0xdd34c`,
  `0xdd3d0`, `0xde888`, `0xde914`, `0xdfce4`, `0xe5840`, `0xe8a50`, `0xe8e60`, `0xea5ec`,
  `0xed990`, `0xf19d4`, `0xfaebc`, `0xfc930`, `0x1026e8`, `0x10642c`, `0x10b7ec`,
  `0x10f85c`, `0x142e0c`, `0x162178/1e0/248/2b0/318`). They build fixed internal state /
  temperature / kpanic / platform events from local data; none is a generic guest-supplied
  `msg_id`/payload pass-through, and none targets `0x54/0x30`. A host-reachable DUSS handler
  that forwards an arbitrary event to itself was not found. `[STATIC]`
- **`dji_blackbox` / `dji_sys` "shell commands":** the `00/89` "shell" is an in-process DUSS
  meta-shell, not `/bin/sh` and not a route to `0x1c01`. `dji_blackbox` `19/31` gives a root
  `system()` shell only on fw-0900 (closed on fw-1000+ by path whitelist) and is itself not a
  DUSS route; `duss_shell` on device is a separate DUSS client requiring `/tmp` flock and
  rmlsync config (`g3-mb-route-map.md` §duss_shell; `n3-permaroot-hunt.md` §7), blocked from
  `su:s0`, and its client route table is not the `0x1c01` system client. `[STATIC]`
- **`msg_send` limits:** only sends event messages; cannot call `duss_event_send_self`
  directly (shell has no such subcommand); `msg_send` calls sync send through the router,
  so the route table must have the destination key.

### 1.6 Safe read-only checks and proposed gated verification (a)

**Read-only checks run/available (no DUML, no writes):**
- `[LIVE 2026-12-19]` `/proc/net/unix` has `@/duss/mb/` endpoints for `0x0`, `0x1c00`,
  `0x1c01`, `0x1c02`, `0x1c04`, `0x1c05`, `0x1c06`, `0x1c07`, `0x1d02`, `0x1f00`, `0x500`,
  `0xe03`, `0xe04`, `0xe07`, `0x1704`. `dji.sec_service=1`, `dji.system_service=1`,
  `dji.upgrade_service=1`, `init.svc.dji_sec=running`. `/blackbox/system/md_upgrade.zip`
  absent. `id` = root `u:r:su:s0`.
- `[STATIC/REPLAY]` Read-only source checks: `/proc/cmdline` (`mp_state=production`,
  `androidboot.secure_debug=0`, `androidboot.slot_suffix=2`), `unrd` full read-only dump,
  `/proc/mounts`, `/sys/block/mmcblk0boot*/force_ro`, `/dev/block/by-name`, `/dev/block/mirror`.
- Verify file hashes/strings of `libduml_frwk.so` and `dji_sys` offline (not via ptrace or
  `/proc/pid/mem`); check `ldd`/maps only if needed and permitted. Do not attempt
  `PTRACE_ATTACH` or execute `odji_patch_bl`.

**Future gated verification plan (requires operator approval; not done in T10):**
1. Record baseline with read-only commands; confirm `dji.sec_service`, `dji.system_service`,
   endpoints, no `md_upgrade.zip`, `/blackbox/system/system.log` accessible/rotation state,
   and note `dji_sec` logging enable state if previously toggled.
2. **Route proof only (no SWARM payload):** if approved, send the two-hop outer/inner
   `00/89 msg_send` with inner `host_id=0x1c01 cmd_set=0x00 cmd_id=0x00
   data=0x41424344`. Expected: `dji_sec` executes inner shell, `dji_sys` `0x1c01` echoes
   ping, inner report goes to `0x1d02`; observe `SHELL_MSG_SEND`/unknown `0x8a` log or
   response. Stop if no route proof or if USB/adb drops.
3. **Only after route proof and explicit authorization**, test action 1 with a benign
   script/zip (e.g. writes a marker, no state changes), with fresh session id and no
   persistent modifications; restore `dji_sys` to normal/idle and remove marker/zip after.
4. Never run `odji_patch_bl`, never use `route_control`/`00/8f`/`51/05`, never stop
   `dji_sys`; if the gadget drops, recover via `n3_reentry.sh` or physical power-cycle.

---

## 2. (b) `boot0`/`boot1` restore and recovery-L2 `/res/keys`

### 2.1 Verified partition/backup/live baseline

Sources: `~/goggles-backup/n3-20261212-full/{manifest.json,SHA256SUMS,RESTORE.md,metadata/*}`;
[`lk-boot-and-slot-fallback.md`](lk-boot-and-slot-fallback.md) §1/§2/§3/§4/§5/§7;
[`update-engine-repair.md`](update-engine-repair.md) §2/§4/§7;
[`n3-explore-recovery-gaps.md`](n3-explore-recovery-gaps.md) §1/§2.4-2.8.

| Item | Value | Evidence |
|---|---|---|
| `boot0.img` (backup 2026-12-12, 4 MiB) | sha256 `664fdc90a04ea1bfcebdf77caa0f97131234d1f037d381afabbeec149cfb15dd`; bytes `[0:0x1135e0]` sha256 `14c2609c…`; IM*H `date @0x468` = `0x20260609`; `0x3ffe00` = `69 6d` (`im`); nonzero `0x1135e0..0x1139c0` (992 B) | backup SHA256SUMS / Python replay; `lk-boot-and-slot-fallback.md:22-29,43-48` |
| `boot1.img` (backup, 4 MiB) | sha256 `435cc087c4d8b28cc05ead27aba5f06aa8ea7fd02074383107c8213ac908b7ee`; date `0x20260325`; `0x3ffe00` zero; nonzero `0x1135e0..0x1139c0` (different 992 B) | backup; `lk-boot-and-slot-fallback.md:22-29` |
| OTA `bootarea.img` | 1,127,904 B (`0x1135e0`), sha256 `14c2609c…`, bit-exact to `boot0[0:0x1135e0]`; zero-padded-to-4MiB hash `0fe184d5ea19ed318d405fb25e7cc83ad74ae2e74ba250a4bf5994d5080d3003` | `lk-boot-and-slot-fallback.md:26-28,312,319`; recomputed locally |
| **Correction** | Zeroing only `im` in `boot0.img` yields sha256 `4b4e1c95f1af260e753f6fd070fbf11d817dfe3580ae358d4490e057667365ce`, **not** `0fe184d5…`; because `0x1135e0..0x1139c0` is nonzero in both partitions. Padded golden hash describes zero-padded `bootarea.img`, not the current full boot0 image. | `[REPLAY]` offline hash computation on `n3-20261212-full/boot0.img` |
| Live boot baseline 2026-12-19 | `androidboot.slot_suffix=2`, `androidboot.mode=normal`, `mp_state=production`, `secure_debug=0`, `veritymode=enforcing`; `/dev/block/mmcblk0boot0` (`179:8`), `boot1` (`179:16`) exist; `/sys/block/.../size` = `8192` (4 MiB); `force_ro=1` both; `/dev/block/mirror` exists with inverse symlinks (`system -> system_2`, etc.) while slot_2 | `[LIVE]` read-only adb 2026-12-19 |
| Live env baseline 2026-12-19 | `boot_partition1.slot=1`, `boot_partition2.slot=2`; `slot_2.status_active=1`, `slot_1.status_active=0`; both `status_bootable=1`, `status_successful=1`; `boot.mode=none`; `force_ota=no`; `crash_counter=0`; `wipe_counter=0`; `bootrom_change_num=0`; `lk_log_num=0`; `startup_counter=0x23c` (572); `set_string=odji_probe2`; `slot_switched` absent | `[LIVE]` `unrd` read-only 2026-12-19; T05 baseline `n3-explore-recovery-gaps.md` §1 |
| Live denied/unknown | `/res` exists (`ls -ld` works) but `ls -la /res` and `/res/keys` are **Permission denied** from `su:s0`; `/cache/recovery/*` files present but denied from `su:s0`; `/cache/bootarea.img` absent; `/dev/block/mmcblk0rpmb` not present at that path; `mmc_utils extcsd read` denied (`open: Permission denied`) → **hardware boot selector `EXT_CSD[179]` unknown from normal adb root** | `[LIVE]` 2026-12-19; `n3-explore-recovery-gaps.md:174` |
| Backup kit verification | Host `safe_restore.py verify ~/goggles-backup/n3-20261212-full --complete` → all 26 targets image ok (local only; does not prove current device state). `env.img` stale: startup_counter 486/older vs live 572; `vendor_2.img` stale (older mods); metadata `extcsd.txt` = `open: Permission denied`, `lk_log_*.bin` = 23-byte `unrd_get_length failed` text | `[REPLAY/LIVE]` local verify run; `verify-final.log`; `n3-explore-recovery-gaps.md:159`; `n3-explore-ota-1000.md:46,61` |
| Active hardware boot partition | Not measurable as `su`; identity bind 1→1,2→2 + running slot_2/fw-0900 implies `boot1` selected, but `EXT_CSD[179]` is **unmeasured** | `[HYPOTHESIS]`; `n3-explore-recovery-gaps.md:174-175`; `n3-explore-ota-1000.md:47,243` |

### 2.2 What is documented vs what is proven / untested

#### Proven / recorded

- **Backup read path:** `[REPLAY]` `n3-20261212-full` kit contains 26 images; boot0/boot1
  read and hashed; `verify-final.log` records device MATCH for boot0/boot1 (2026-12-18
  review), but that review made no internal storage writes (`n3-recovery-evidence.md`).
- **Write transport (not boot partitions):** `[REPLAY/recorded live]` `safe_restore.py` v2
  `dji_services` 19/31 RCE transport (`tools/safe-restore/README.md`; `log/2026-12-12-to-15.md:45`)
  reported `rehearse` on `panic` and 144 MiB inactive `vendor` + 624 MiB inactive `system`
  writes with readback matches. Caveat: `n3-recovery-evidence.md` says the 2026-12-12 review
  performed no internal-storage writes; the claim rests on earlier records, and the
  current session did not re-run any write. `[REPLAY]`
- **Historical stock recovery/L2 (from `cache.img` backup):** four recovery logs
  (`/recovery/last_log` .. `.3`) show `dji_update_engine --update_package=/cache/ota.zip`,
  `2 key(s) loaded from /res/keys`, `read key e=3 hash=20`, `read key e=65537 hash=20`,
  `whole-file signature verified against RSA key 1`, `Anti-rollback value in rpmb:
  3697344512` (`0xdc610000`), `Anti-rollback value in image header: 0`, `Anti-rollback
  check pass`, and `OTA UPGRADE (A/B) INSTALL SUCCESS!!` for `target_build` 29024 (also
  24631, 18951, 32056). This proves stock signed-package recovery verification ran on the
  unit historically; it does not prove rejection of an unsigned package, nor a successful
  restore of a deliberately corrupted boot partition. `[REPLAY]` via `debugfs` read-only on
  `cache.img`; cf. `n3-explore-recovery-gaps.md:187-193`.
- **Recovery FS table observed in those logs:** `/cache`, `/recovery -> by-name/recovery`
  (stale), `/system -> mirror/system_2`, `/vendor -> mirror/vendor_2`,
  `/normal -> mirror/normal_2`, `/tos -> mirror/tos_2`, `/scp -> mirror/scp_2`,
  `/bootarea -> /dev/block/mmcblk0boot0`; `failed to find /misc partition` (known dead BCB).
  `[REPLAY]`

#### Only rehearsed on `panic` / never on boot partitions

- `safe_restore.py` write path itself was rehearsed on **`panic`** (`REHEARSE_SAFE =
  {"panic"}`, `safe_restore.py:93,972-984`), not on `boot0`/`boot1`; `n3-explore-recovery-gaps.md:202`
  states boot0/boot1 restore was never live-exercised, force_ro toggling on boot partitions
  never live-exercised, and no proof that `dji_services` can write the boot nodes/sysfs.
- `safe_restore.py` gate/safety defects (verified by replay/static in `n3-explore-recovery-gaps.md:144-165,258-265`):
  - **G5 broken:** `active_slot()` (`safe_restore.py:424-433`) matches
    `tok.startswith("slot_suffix=")` but live cmdline token is
    `androidboot.slot_suffix=2` → returns `unknown`; active-slot guard skipped. `slot_of()`
    (`:435-445`) maps `boot0→slot1`, `boot1→slot2` (software slot), not the `EXT_CSD[179]`
    hardware-selected partition.
  - **G6 incomplete:** `safe_restore.py:897-900` requires `--allow-bootloader` only; no
    one-at-a-time enforcement; `cmd_restore()` loops all requested names so `boot0 boot1`
    in one invocation passes; no `EXT_CSD[179]` check.
  - **G9 incomplete:** `mounted_rw()` (`:412-422`) compares exact
    `/dev/block/by-name/<name>` source; live `/system` is `/dev/block/dm-0` and `/vendor` is
    `/dev/block/mmcblk0p16`, so rw mounts of system/vendor slots are not detected.
  - **G4 overnamed:** only existence/size; no SKU/model check (`safe_restore.py:27,891-896`).
  - **Selftest coverage gaps:** no G4/G8/G9/live-G5/boot0+boot1-pair assertions
    (`safe_restore.py:1143-1144`; `n3-explore-recovery-gaps.md:165`).
  - **Historical backup-integrity tests** (from old commit, not in checkout) fail 13/16
    against current script (`n3-explore-recovery-gaps.md:65,160`).
- **`_write_via_services` (`safe_restore.py:274-411`)** toggles `force_ro` through the
  19/31 RCE (`vp.rce_cmd("echo 0 > /sys/block/mmcblk0bootX/force_ro")`) and writes
  `busybox dd ... conv=fsync` in ≤64 MiB chunks through `/data/local/tmp` with a marker.
  On fw-0900 only (19/31 is closed on fw-1000+); `su:s0` cannot open block devices for write
  (`block_device:blk_file` denied). Not tested on boot nodes/sysfs.

#### Untested / open

- Live `boot0`/`boot1` restore: full write, force_ro off/on, readback SHA-256, boot from
  restored partition, marker/`im` preservation.
- `mmc_utils bootarea update` self-heal from recovery/OTA; `boot_control -e` last-512B scrub;
  `EXT_CSD[179]` read/flip; slot switch live; `boot.mode`→recovery translation; recovery
  entry/exit (`unrd -s boot.mode recovery` + reboot is static only; leftover key loops);
  SD-card / `adb sideload` install; `/dev/block/mirror/*` updater target semantics.
- L2 rejection of an unsigned/custom package in live recovery; fw-1000 `/res/keys` file not
  separately extracted from encrypted `normal.img` (see §2.3).

### 2.3 Recovery-L2 `/res/keys` verification — resolved identity and caveats

Sources: `~/.opendji-safe/zv300/gap_run/out/p3_report.md:50-56` and
`out/p3/rootfs_manifest.tsv:9`; `~/.opendji-safe/zv300/gap_run/plaintext/p3/rootfs_initramfs/odji_rootfs/keys`;
`~/Projekt/opendji-archive/artifacts/fw-1000/decomp/dji_update_engine.c`;
`~/goggles-backup/n3-20261212-full/cache.img` recovery logs;
`/tmp/opencode/stock-vendor-0900/etc/selinux` not relevant; `otacerts.zip` in
`artifacts/zv300-0900/root/etc/security/` and `artifacts/fw-1000/root/etc/security/`.

- **Static verification path:** `verify_package @ 0x144980` (Ghidra/UE) calls
  `load_keys("/res/keys", ...)` (`dji_update_engine.c:14445`), logs
  `Failed to load keys` / `N key(s) loaded from /res/keys`, then `verify_file(...)`
  (`:14486`); failure logs `Signature verification failed` (`:14513`). `load_keys`
  (`@ 0x148960`, `:17379+`) parses either `{64,0x..., {...},{...}}` (`'{'` branch →
  exponent 3, hash 20) or `v2 {64,0x..., {...},{...}}` (`'v'` branch → exponent 65537,
  hash 20); `parse_rsa_key @ 0x148420` reads modulus and RR and builds RSA key. No
  per-key hash algorithm distinction here (both hash=20; SHA-1 signed PKCS#7).
- **Key selection (`verify_file @ 0x1475c0`, decomp `:16796-16818`):**
  `iVar10 = system("cat /proc/cmdline | grep mp_state=engineering")`; `uVar15 =
  (iVar10 != 0)`. It starts at `Certificate vector[uVar15]` and loops to the end. Thus:
  - `mp_state=engineering` → grep exits 0 → `uVar15=0` → tries key[0] (AOSP testkey),
    then key[1] if needed.
  - **non-engineering (production, live `mp_state=production`) → `uVar15=1` → starts at
    key[1] only; key[0] (AOSP testkey) is never tried.** Log line
    `whole-file signature verified against RSA key 1` (`:16851`, cache logs line 304)
    confirms key index 1.
- **Live `/res/keys` capture (N3 fw-0900 rootfs, read-only pull 2026-12-17):**
  `/res/keys`, 2791 bytes, sha256 `5c07294fc1cf20dbee31a4424426c0940ac52454645b9226c4d9ca55f18ca1fb`.
  Two entries:
  - **key 0:** no prefix, n0inv `0xc926ad21`, exponent 3, modulus big-endian starts
    `d6931904dec60b24b1edc762e0d9d825…`, modulus sha256
    `9be0d75bd0a4947485e874b0b8ca5be4cc938a3cb9b0594d724acaa75aa81ef7`. Modulus and
    exponent match `otacerts.zip`'s `testkey.x509.pem` (subject/issuer `O=Android,
    OU=Android, CN=Android`, SHA-256 fingerprint
    `A4:0D:A8:0A:59:D1:70:CA:A9:50:CF:15:C1:8C:45:4D:47:A3:9B:26:98:9D:8B:64:0E:CD:74:5B:A7:1B:F5:DC`).
    `otacerts.zip` sha256 `07762da7…` is identical in fw-0900 and fw-1000; both builds are
    `userdebug/test-keys`. **This is the engineering key, not the production trust key.**
  - **key 1:** `v2` prefix, n0inv `0x18b8eb73`, exponent 65537, modulus starts
    `e0e66a76ea1cce9a7a544b1016ac694b…`, modulus sha256
    `24cabc5c95d512a742e204c0cd549689c52f412ea77faf98888f80ac53ac694c`. This matches
    the self-signed **DJI** certificate (subject/issuer `C=CN, ST=Guangdong, L=Shenzhen,
    O=Dji, OU=Dji, CN=Dji, email=dji@dji.com`, SHA-1 RSA signature) embedded as the
    whole-file PKCS#7 signer in the stock OTA cache logs (`last_log` line 303 hex includes
    modulus `e0e66a76…`). 
  - **Note:** the earlier statement "cache/recovery/last_log shows RSA testkey" in
    `gap_run/out/tbie_keysearch_report.md:45` is imprecise: the log says **RSA key 1**,
    which is the DJI key, not testkey key 0.
- **Historical cache logs match capture:** `2 key(s) loaded from /res/keys`, `read key
  e=3 hash=20`, `read key e=65537 hash=20`, `whole-file signature verified against RSA key
  1`, anti-rollback read `3697344512` (`0xdc610000`; high word `0xdc61`), image header
  anti-rollback 0, `Anti-rollback check pass`, successful OTA installs for target builds
  29024 (`last_log`, `last_install`), 32056 (`last_log.1`), 24631 (`last_log.2`), 18951
  (`last_log.3`). `[REPLAY]`
- **Anti-rollback (L2 second gate):** `verify_package` calls
  `dji_upgrade_get_unrd("firmware.antirollback", ...)` (despite the name, a TEE client in
  `libamt_util.so`, TA UUID `02941ce9-a064-0f47-88e7-bf5d3c606b18`, RPMB-backed); enforcement
  if `(val>>16)==0xdc61`, image byte at `bootarea.img` header offset `0x423`, fail if
  current low byte < image byte. Observed TEE value `0xdc610000` and image byte 0 →
  passes (`update-engine-repair.md:56,128-129`; live TEE read recorded in prior docs).
- **Scope/caveats:** Live `/res/keys` capture is from the running **fw-0900 rootfs**;
  fw-1000's rootfs `normal.img` is encrypted and its `/res/keys` was not independently
  extracted. However fw-1000 root `build.prop` is also `userdebug/test-keys`, fw-1000
  `otacerts.zip` is identical, and historical cache log `last_log.1` target_build 32056
  verified a fw-1000 package with RSA key 1; still mark **fw-1000 `/res/keys` exact file =
  HYPOTHESIS/inferred**, not extracted. Live `/res` and `/res/keys` cannot be read from
  `su:s0` (`ls` Permission denied, 2026-12-19; SELinux rootfs), and `/cache/recovery/*`
  logged files are also denied from `su:s0`; use the rootfs pull and `cache.img` backup for
  offline verification. Never attempt to modify `/res/keys` (rootfs/verity).

### 2.4 Risks and gates

| Risk | Mechanism | Mitigation / gate |
|---|---|---|
| Write currently active LK | `EXT_CSD[179]` selection unknown from `su`; G5 broken; `safe_restore` has no selector check | Determine active partition read-only via a permitted domain before any write; never write selected partition; require operator approval |
| Both LK copies destroyed | Both `boot0`+`boot1` bad = no AP BootROM/fastboot; Sparrow2 BootROM rescues die only | Write **one** partition only; enforce external check (G6 does not); keep exact 4 MiB backup and verify readback |
| Bad image / wrong size / stale backup | Wrong hash, truncated write, stale env/vendor; `safe_restore` historical integrity gaps | Fresh backup + manifest SHA-256; use exact 4 MiB backup image (`664fdc90…`/`435cc087…`); understand `0fe184d5…` vs nonzero `0x1135e0..0x1139c0` block; never restore stale `env.img` blindly |
| `force_ro` left 0 / write fails | `force_ro` toggled via RCE/su; sysfs write on boot nodes untested; failure can leave partition rw/protected | Read `force_ro=1` both before/after; always restore in `finally`; verify readback; if `echo 0` denied, stop (no write) |
| Transport unavailable | `dji_services` 19/31 closed on fw-1000+; `su` block writes denied; `--auto` fallback only proven 0900 | Do not restore boot partitions from fw-1000 session relying on 19/31; no alternative transport proven |
| Recovery loop | `boot.mode=recovery` left set; `finish_recovery` reboots if `boot.mode != none`; updater-script tail is only normal reset | Never enter recovery/BCB for an unsigned package on primary; leave `boot.mode=none`; no stale `/cache/recovery/command`; have physical power-cycle plan; no in-recovery clear documented |
| Anti-rollback / RPMB | TEE/RPMB-backed counter; writes irreversible | Never write RPMB/TA anti-rollback; do not downgrade below enforced counter; check image `anti_version` (currently 0) |
| Recovery-L2 key test | Testing unsigned package in recovery on production unit would hit `Signature verification failed`, updater-script does not run to reset `boot.mode` → recovery loop | Do not run on primary; verify `/res/keys` and L2 behavior offline/replay; if live test is ever needed, use sacrificial/secondary unit and pre-prove recovery exit |
| Stale docs/tools | `safe_restore` gates/README mismatch, `n3_rescue.py recovery` note inverted, `/res/keys` docs said unknown | Treat as planning inputs; verify independently; do not trust `safe_restore` G5/G6/G9 as safety barriers |

---

## 3. Proposed verification checklist / runbook (plan only — no execution)

### 3.1 boot0/boot1 restore runbook (for future authorized operation)

**G0 — authorization and hardware:** explicit operator approval for boot-partition write;
exclusive hardware access (H13); physical power-cycle available; no reliance on `adb reboot`
(LSM-denied on N3); no active-slot or both-partition write.

**G1 — backup/verify (read-only):**
1. Fresh full backup of `boot0`, `boot1`, `env`, `gpt` and critical partitions; preserve old
   `n3-20261212-full` separately. Verify local manifest/complete coverage (`safe_restore.py
   verify ... --complete`) and record full 4 MiB SHA-256 for `boot0.img` and `boot1.img`.
2. Confirm kit images are exact 4 MiB (`4194304` B); note expected hashes
   `664fdc90…` (boot0, includes `im` marker and 992-byte block) and `435cc087…` (boot1).
   Do **not** substitute `0fe184d5…` for a full-partition restore unless using zero-padded
   `bootarea.img` and accounting for the old trailing block.
3. Live read-only baseline: `/proc/cmdline`, `unrd` (all keys), `/proc/mounts`,
   `/sys/block/mmcblk0boot0/force_ro`, `/sys/block/mmcblk0boot1/force_ro`, sizes,
   `/dev/block/by-name`, `/dev/block/mirror`; check `boot.mode=none`, bind keys `1/2`,
   slot statuses; no `/cache/recovery/command`; no stale `/cache/bootarea.img`.

**G2 — active hardware boot partition (read-only, permitted domain):**
- Determine `EXT_CSD[179]` bits `[5:3]` (1→boot0, 2→boot1, bit 6 ack) via `mmc_utils extcsd
  read /dev/block/mmcblk0` in a domain permitted to open the block node (not `su` if denied;
  record result). If selector cannot be read, **STOP** — do not write either boot partition.
- Correlate with `androidboot.slot_suffix` and `boot_partition{1,2}.slot` bind (live identity
  1↔1, 2↔2), but treat hardware selector as authoritative. Target only the **inactive**
  hardware partition; keep the healthy/selected LK untouched.

**G3 — fix or bypass tool gates:** do not use `safe_restore.py restore bootX --auto` as-is
unless G5/G6/G9 are fixed/checked; manually ensure target is not selected, only one boot
partition in the invocation, and exact full-image hash. `--auto`/`--via-services` requires
fw-0900 and 19/31 RCE; if unavailable, stop (no transport).

**G4 — write (only after G0-G3):**
- Read `force_ro` (expect `1` both). Clear only target boot partition's `force_ro`; verify
  it became `0`.
- Write the **exact 4 MiB backup image** to the inactive node (e.g. `dd bs=1048576
  seek=...` or `cat` if exact 4 MiB; sync; marker completion if using RCE chunked write).
  Never `mmc_utils bootarea update` on a partition whose selector state is unknown; never
  write both.
- Restore `force_ro=1` in all cases; verify both `force_ro=1`.
- Read back full 4 MiB and compare SHA-256 to the backup manifest
  (`664fdc90…`/`435cc087…`) and size; if mismatch, `DO NOT REBOOT`, investigate (tool
  already retries once then reports mismatch; do not power-cycle on unknown state).

**G5 — state/cleanup verification:** re-check `unrd` (`boot.mode=none`, bind identity,
active slot unchanged), no `/cache/recovery/command`, `/cache/bootarea.img` absent, no
`slot_switched`; leave `force_ro=1`. Optional only if needed: verify selector/switch via
separate explicit approval; do not write the newly restored partition again until a clean
boot has been observed.

**G6 — power-cycle and verify:** physical power-cycle; verify boot reaches USB/adb, cmdline
slot/active matches, `unrd` counters/status, new `lk_log` behavior (if LK logging), and
`dji.build.version`. Record device/firmware/date/hashes/result. If boot fails with selector
on a dead partition, there is no AP BootROM/fastboot fallback — this is why G2 is a hard gate.

**Alternative recovery path (OTA self-heal):** with healthy LK selected and an intact
signed stock OTA package, use the genuine DJI recovery flow (`/cache/ota.zip` or SD/sideload;
`mmc_utils bootarea update` rewrites the inactive boot partition with 11 retries + md5
readback; last 512 B of both partitions zeroed; engine flips selector only after success).
This is documented/static for the self-heal case and only historically evidenced for
normal OTA installs; do not rely on it as a tested dead-LK rescue.

### 3.2 Recovery-L2 `/res/keys` verification checklist (read-only / offline)

1. **Identity of captured keys:** verify `gap_run` rootfs `/res/keys` sha256
   `5c07294f…` (2791 B); if a fresh read-only rootfs pull through a permitted domain is
   performed, compare byte-for-byte/hash. Confirm 2 entries:
   - key 0 e=3, modulus sha256 `9be0d75b…` = AOSP `testkey.x509.pem` in
     `otacerts.zip`;
   - key 1 `v2` e=65537, modulus sha256 `24cabc5c…` = DJI OTA signing cert (CN=Dji).
2. **Selection logic check:** verify live `/proc/cmdline` has `mp_state=production` (and
   no `mp_state=engineering`), which per `verify_file` decomp selects only key index 1.
   Check `security_debug=0`, `veritymode=enforcing`.
3. **Historical recovery log cross-check:** from `cache.img` backup (do not read live
   `/cache/recovery` via su; it is denied), verify `last_log*` lines: `2 key(s) loaded`,
   `read key e=3 hash=20`, `read key e=65537 hash=20`, `verified against RSA key 1`,
   `Anti-rollback value in rpmb: 3697344512`, `Anti-rollback value in image header: 0`,
   `Anti-rollback check pass`, `OTA UPGRADE (A/B) INSTALL SUCCESS` for target builds.
4. **Do not perform a live unsigned-package rejection test on the primary unit.** It
   requires recovery entry (`boot.mode=recovery` + `/cache/recovery/command`/reboot) and
   an L2 failure leaves `boot.mode` uncleared (no updater-script tail runs) → recovery
   reboot loop; no in-recovery clear path is documented. If such a test is ever authorized,
   use a sacrificial unit or first verify an independent recovery exit (e.g. a signed
   package/updater-script reset path or live root session recovery); capture
   `/tmp/recovery.log`/`last_log`, and ensure `boot.mode=none` is restored.
5. **Never modify `/res/keys`** (rootfs/verity) and never touch RPMB/TA anti-rollback state.

---

## 4. Hazards (cross-reference [`n3-operational-hazards.md`](n3-operational-hazards.md))

- **H4 boot images/partitions:** writing `boot0`/`boot1` can brick; both dead = no AP
  recovery; wrong selector = no boot. No write performed here.
- **H5 USB transport:** `00/89 msg_send` bursts/route changes can drop RNDIS/adb; recover via
  `tools/root/n3_reentry.sh` (~15 s) or physical power-cycle. Avoid `route_control`,
  `00/8f`, `51/05`.
- **H7 / `dji_sys` stop:** never `setprop dji.system_service 0`; tears down USB gadget,
  physical power-cycle only.
- **H4 SWARM sink:** action `1` on `0x54/0x30` mutates `dji_sys` upgrade state/timer and
  executes `md_upgrade.zip` as root; do not fire without explicit approval and cleanup
  plan. Current live check: `/blackbox/system/md_upgrade.zip` absent.
- **H13 shared hardware:** serialize any future live DUSS/DUML or boot test with other
  agents; current session performed only read-only adb.
- **Recovery-loop trap:** `boot.mode=recovery` without updater-script completion reboots
  repeatedly; leave `boot.mode=none`.
- **RPMB/anti-rollback:** write-once/irreversible; never write.

---

## 5. Verified vs unverified summary

| Claim | Category |
|---|---|
| `0x54/0x30` registered on `dji_sys` client `0x1c01` at `0x116480`; handler `0x115940`/task `0x116030` root unzip/exec | **STATIC verified** |
| Host shells at `0x5D`/`0x1F`; route tables lack `1c1`; self `msg_send` `-1007`; raw DUML `0x54/0x30` `e0` | **LIVE/REPLAY + STATIC** |
| `odji_patch_bl` `0x1a850c` patches the `00/8a` report send (`x0=client`, `x1=report`), not target send `0x1a8cbc`/`0x1a8cf0`; self patch only queues `0x8a` locally | **STATIC verified** |
| PTRACE denied for `dji_domain`/`dji_services`; helper cannot execute from `system_data_file` in `dji_services`; `su` ptrace/DUSS blocked | **STATIC verified** (+ prior live `su` negatives) |
| Nested `00/89` pivot `0x5D → 0x1c04 → 0x1c01 → 0x54/0x30` works end-to-end | **HYPOTHESIS** (components live/static; not executed) |
| `0x0000`, `0x1c05`, `0x1c00` second-hop variants | **STATIC/HYPOTHESIS** (untested) |
| `boot0`/`boot1` hashes, OTA prefix, live `force_ro=1`/4 MiB nodes, env baseline | **REPLAY/LIVE** |
| Nonzero `0x1135e0..0x1139c0` block; `0fe184d5` is zero-padded `bootarea.img` only | **REPLAY** (hash computation) |
| `safe_restore` write transport only recorded on `panic`/inactive vendor/system; boot restore untested; G5/G6/G9 defects | **REPLAY/STATIC** |
| Live `/res/keys` identity (2791 B, 2 keys; key0 AOSP testkey e=3; key1 DJI e=65537; production selects key1) | **REPLAY(rootfs pull)/STATIC** |
| Historical stock recovery verified/installed official packages with RSA key1 and anti-rollback pass | **REPLAY** (`cache.img` logs) |
| fw-1000 `/res/keys` exact file, live unsigned rejection, live recovery entry/exit, live boot restore, `mmc_utils bootarea update`, slot switch | **UNVERIFIED / HYPOTHESIS** |

---

## 6. Key sources / addresses

- `/tmp/zv900/libduml_frwk.so` / `libduml_frwk.asm`: `duss_event_send @0x1942e0`
  (lines 219994-220028), `duss_event_send_self @0x1962b0` (lines 222043-222091),
  `duss_event_send_self_v2 @0x196370` (lines 222093-222138), `duss_event_send_v2 @0x194890`
  (lines 220361+), `duss_event_shell @0x1a2570`, `msg_send_task @0x1a8040` (report
  lines 240607-240711; target send lines 241138-241216), `duss_event_handle_one @0x1902f0`
  (lines 215866+), `duss_event_get_cmd_desc @0x19e160` (lines 230213+),
  `duss_event_create_dynamic_cmd_tbl @0x19dd40` (lines 229945+), built-in table `0x272718`,
  `duss_mb_send_v2 @0xe5420` (keys at `0xe5510`), `duss_mb_socket_read_cb @0xe1600`
  (target-host check `0xe1954-0xe1960`; forward `0xe16a4`), protocol table `0x271898`.
- `/tmp/zv900/dji_sys`: `sys_platform_e1e_wm280_post_init` `0x1162b0`, registrations
  `0x1162e8/0x116350/0x1163b8/0x116420/0x116480/0x1164f0`; `get_system_client @0xb55d0`
  (`[0x1a2f50]`); client creation/store `0xb4c94/0xb4d9c`;
  `sys_event_swarm_upgrade_control @0x115940`; `swarm_md_upgrade_task @0x116030`;
  `duss_event_send_self` PLT `0x18dd00` / import dynsym line 280.
- `/tmp/zv900/n3_dji.json`: route tables `system_service/{system,all,whoami}`,
  `blackbox_service/blackbox_local`, `sec_service/SEC`, `upgrade_service/sec_upgrade`,
  `glass_service/gls_sdr`.
- SELinux: `/tmp/zv900/plat_sepolicy.cil` lines 773, 4713, 5271-5272, 5388, 5671, 5723,
  10651, 10781, 13200; `/tmp/opencode/stock-vendor-0900/etc/selinux/vendor_sepolicy.cil`
  lines 23, 52, 55, 1246, 1388-1397, 1783.
- Repo docs: [`n3-permaroot-hunt.md`](n3-permaroot-hunt.md) §1/§5/§7;
  [`n3-duss-raw-framing.md`](n3-duss-raw-framing.md) §2/§5/§6;
  [`n3-explore-duss-peers.md`](n3-explore-duss-peers.md) §2/§3;
  [`n3-duss-event-self-helper.md`](n3-duss-event-self-helper.md);
  [`selinux-and-injection.md`](selinux-and-injection.md) §1;
  [`lk-boot-and-slot-fallback.md`](lk-boot-and-slot-fallback.md) §1-§7;
  [`update-engine-repair.md`](update-engine-repair.md) §2/§4/§7;
  [`n3-explore-recovery-gaps.md`](n3-explore-recovery-gaps.md) §1-§2;
  [`n3-explore-ota-1000.md`](n3-explore-ota-1000.md) §1/§4;
  [`n3-operational-hazards.md`](n3-operational-hazards.md) H4/H5/H7/H13.
- Preserved: `/tmp/zv900/trackA2-duss-shell.md`; `~/goggles-backup/n3-oracles-20261219/trackD-permaroot.md`;
  `~/goggles-backup/n3-20261212-full/`; `cache.img` recovery logs;
  `~/.opendji-safe/zv300/gap_run/out/p3_report.md`,
  `out/p3/rootfs_manifest.tsv`, `plaintext/p3/rootfs_initramfs/odji_rootfs/keys`;
  `~/Projekt/opendji-archive/artifacts/fw-1000/decomp/dji_update_engine.c`;
  `artifacts/{zv300-0900,fw-1000}/root/etc/security/otacerts.zip`.
