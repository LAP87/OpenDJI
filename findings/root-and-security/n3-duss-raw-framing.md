# N3 DUSS Raw Message-Bus Framing — Reversed Offline; Raw su:s0 Send Blocked, host→dji_sec Chain Live-Proven

Status: ⚠️ static framing fully reversed + ✅ live host→dji_sec chain proven via the DUML `00/89` shell (2026-12-19, §6) · ❌ raw send from `su:s0` blocked by SELinux (EACCES, §5).

The DUSS message bus on N3 uses **abstract unix datagram sockets** named
`@/duss/mb/0x<host-id>` (e.g. `@/duss/mb/0x1c04` = `dji_sec`). This document records the raw
socket-level wire format reversed from `libduml_frwk.so` (the existing
[n3-duss-event-self-helper.md](n3-duss-event-self-helper.md) and
[n3-permaroot-hunt.md](n3-permaroot-hunt.md) §7 cover the `duss_event` API level, not the raw
socket level). Full evidence with addresses: preserved at
`~/goggles-backup/n3-oracles-20261219/trackA-duss-framing.md`.

---

## 1. Socket layer (libduml_frwk.so)

- Name built by `snprintf(sun_path+1, 107, "%s/0x%x", "/duss/mb", host_id)` (format @ `0x91492`,
  prefix @ `0x85aa3`); `sun_path[0]=0` (abstract), bind addrlen = `strlen+3`.
- Create/bind: `mb_local_channel_create` @ `0x11ccb0` (`socket(AF_UNIX, SOCK_DGRAM)`,
  `SO_REUSEADDR`, receive callback `duss_mb_socket_read_cb` @ `0xe1600` into the poll loop).
- Send: `mb_local_channel_send` @ `0x11d430` — `sendto(fd, buf, len, MSG_DONTWAIT, &dst)` with the
  destination sockaddr built from the route item; retries on EINTR/EAGAIN.

## 2. Wire format — "Logic" protocol (all 529 local routes in `n3_dji.json`)

24-byte little-endian header + payload, plain struct copy (`mb_pack_message_logic` @ `0x125b70`,
validated by `mb_parse_message_logic` @ `0x126040`, magic check `0xDEAD1221`):

```c
struct mb_msg_head {                 /* offset  size  meaning */
    uint32_t magic;                  /* +0x00   4     0xDEAD1221 (wire: 21 12 AD DE) */
    uint16_t target_machine;         /* +0x04   2     0 on local socket */
    uint16_t target_host;            /* +0x06   2     e.g. 0x1c04 (dji_sec) */
    uint16_t source_host;            /* +0x08   2     sender host id */
    uint16_t source_machine;         /* +0x0a   2     0 on local socket */
    uint16_t seq_id;                 /* +0x0c   2     sequence (not validated by parser) */
    uint16_t attr;                   /* +0x0e   2     flags (bits 7/12 tested in send_v2; semantics open) */
    uint32_t msg_id;                 /* +0x10   4     (cmd_set << 16) | cmd_id — routing key */
    uint16_t payload_len;            /* +0x14   2     payload length */
    uint16_t reserved;               /* +0x16   2     0 */
};                                   /* payload at +0x18; datagram = 24 + payload_len */
```

- `msg_id = (cmd_set << 16) | cmd_id` proven by `duss_event_register_dynamic_command` @ `0x19e3c0`
  (`bfi w2, w1, #16, #16`) and the v1 parser's `bfi` reconstruction.
- Protocol function table @ `0x271898` (9 protocols × 0x40-byte entries, recovered by decoding the
  APS2 packed relocations): logic=0, v0=1, v1=2, nal=3, mavlink=4, raw=5, hp=6, v2=7, v3=8.
  The v1 framing (0x55 magic, CRC8 seed 0x77, CRC16 seed 0x3692, XOR obfuscation when
  `(attr & 0xf) == 3`) is documented in the preserved full report; its CRC algorithms are libc
  imports and were not extractable.
- Framework built-in per-client command table @ `0x272718` (registered on **every** event client
  by `duss_event_create_dynamic_cmd_tbl` @ `0x19dd40`): keys `0x00`, `0x2f`, **`0x89`** (the
  event shell), `0x8f`, `0xbe`, `0xbf`, `0xfa`, `0x8e`, `0xaa`, `0x510005` with handlers
  `0x1a2500`…`0x1a9660`.

## 3. dji_sec handler structure

- `dji_sec` imports no `duss_event_register_*`; its `sec_cmd_*` logic lives in `libdji_secure.so`
  and is reached via dji_sec wrappers bound at runtime (ops-struct registration:
  `sec_cmd_dbg_set_operations` @ dji_sec `0x9ba0`, `…rpmb_clear…` @ `0xb07c`, `…act…` @ `0xcaf0`,
  `…dp…` @ `0x129e4`).
- Receive wrapper `sec_comm_command_handler` @ dji_sec `0xb4f0` (`.data` slot `0x19ff0`) calls
  `sec_cmd_comm_event_handler` @ `libdji_secure.so` `0x28980`, which requires
  `payload_len >= (u16 @ payload+2) + 4` and dispatches on `payload[0]` (subcmd):
  **3 → antirollback_write @ `0x2b050`, 4 → network (cert ops) @ `0x2a070`, 5 → rpmb_clear @ `0x2ac10`,
  6 → license_auth @ `0x28b30`** (the cmd 48 `cloud_get_device_secret` caller lives in the subcmd-4
  network handler, selector 0x20). Numbering verified against the binary 2026-12-19 (byte-indexed
  jump table @ `0x12143` = `00 12 06 0c`, GOT/PLT symbol resolution, case blocks @ `0x28a68`–`0x28ab0`;
  full map: `~/goggles-backup/n3-oracles-20261219/trackR4-djisec-cmdmap.md` §4). ⚠️ earlier revisions
  of this document misassigned 4/5/6 (4=rpmb_clear, 5=license_auth, 6=network) — corrected.
  Log format: `"[SEC comm] subcmd(0x%02x) received, seq_id=0x%x"` (dji_sec @ `0x4c36`, android_log).
- The msg_id (cmd_set/cmd_id) → wrapper binding is established at runtime and could not be
  determined statically; the `sec_service/mb_route_table/SEC` keys in `n3_dji.json`
  (`00, 20, 60, 81, 84, a0, a1, d0, d5, e2, e6, f3, 1c0, 1c1, 1c2, 1c5, 1d2, 1e0, 1e7`) are the
  candidate cmd_id values for probes.

## 4. Peer / host-id map (from config artifacts)

| Peer | Owner | Evidence |
|---|---|---|
| 0x1c00 | glass base / app-facing | `upgrade.json` request_peer dst_name="glass" ID="0x1c00" |
| 0x1c01 | **ZV300_E3T main SoC (dji_sys / upgrade center)** | `temp_0000.xml` module 2805 `com_prama1="0x1c01" is_upgrade_center="true"`; `upgrade.json` reboot_request_peer |
| 0x1c04 | **dji_sec (secure access)** | `upgrade.json` `secure_access_peer="0x1c04"`; SEC route table host "glass" index 4; socket appears when `dji.sec_service=1` (live-verified) |
| 0x1c05 | upgrade center id | `upgrade.json` communication/capability/V1/ID |
| 0x1c07 | lpc_client (scene control) | `n3_dji.json` sysmode scene_config |
| 0x0e03 | **ZV300_GFSK module** | `temp_0000.xml` module 1403 `com_prama1="0x0e03"` |
| 0x0e07 | forward_client | `n3_dji.json` sysmode forward_client |
| 0x1d02 | upgrade disk-space request peer | `upgrade.json` enable_check_upgrade_disk_remain_size |
| machine_id | 0x900 (local) | `n3_dji.json /platform/machine_id` = 2304 |

## 5. Live send attempt — SELinux block (❌ negative, scoped)

Tool: `tools/root/duss_probe.c` (freestanding aarch64 raw-syscall client implementing the Logic
framing; bind own `@/duss/mb/0x<src>`, sendto peer, ppoll/recvfor replies).

Live 2026-12-19 (N3 fw 0900, adb root `u:r:su:s0`, `dji.sec_service=1` so `@/duss/mb/0x1c04`
existed):

```
./duss_probe 1c04 9999 0 20 -            → bind rc=0, sendto rc=-13 (EACCES)
./duss_probe 1c04 9999 0 60 -            → sendto rc=-13 (EACCES)
./duss_probe 1c04 9999 0 81 0600040000000000 → sendto rc=-13 (EACCES)
```

**Cause (static, `plat_sepolicy.cil`):** there is **no** `(allow su … (unix_dgram_socket
(sendto)))` rule anywhere in the policy — `dji_domain → su` sendto exists (CIL:5594) but not the
reverse, so the `su` domain cannot send datagrams to any DJI daemon socket. The alternative
runner domain (`dji_services` via the 19/31 RCE) cannot execute the probe binary either:
`dji_domain` has no `execute` on `system_data_file` (CIL:5671 lists file perms without execute;
`neverallow` CIL:5723), and both `/data/local/tmp` and `/blackbox/system` carry
`system_data_file` labels live. (Note: `su` CAN execute `system_data_file`, CIL:10781 — the probe
binary runs fine as su; only the sendto is denied.)

**Scoped negative:** sending raw DUSS datagrams to DJI daemon sockets is denied **from `su:s0`**
on fw 0900 by type enforcement; nothing here generalizes to other domains or firmwares.

**Next path (identified at the time; since executed and proven — see §6):** the framework's built-in **`00/89` event shell**
(command table key `0x00000089`, handler @ `libduml_frwk.so` `0x1a2570`) runs inside `dji_sys`
and is reachable from the host over the DUML channel (raw DUML commands from the host are
 proven to reach dji_sys — prior `0x54/0x30` tests). `dji_sys` → `dji_sec` traffic is normal
production traffic, so a `00/89 msg_send` targeting peer `0x1c04` should route where our raw
socket could not. Payload layout RE since completed and the path proven live — see §6; shell RE preserved at
`~/goggles-backup/n3-oracles-20261219/trackA2-duss-shell.md`; DUML wrapping exercised live via
the Pi tooling (`/tmp/duml_tool/`).

---

## 6. LIVE: host → dji_sec message chain proven (2026-12-19, later same day)

The `00/89` shell path works end-to-end from the host. Full shell RE preserved at
`~/goggles-backup/n3-oracles-20261219/trackA2-duss-shell.md`.

**Shell**: `duss_event_shell` @ `0x1a2570`, payload = NUL-terminated ASCII, space-tokenized.
Sub-commands incl. `msg_send` @ `0x1a46e0` (handler `msg_send_task` @ `0x1a8040`). Syntax:
`msg_send target_machine=0x<T> host_id=0x<H> cmd_set=0x<S> cmd_id=0x<C> data=0x<hex>` —
sends **synchronously (5 s timeout)** and reports back in an **async report msg_id `0x8a`**
with a text report + hex-dumped response. **No sender validation** (⚠️ static RE) in shell,
dispatcher (`duss_event_handle_one` @ `0x1902f0`) or lookup. Host id = `(machine_class<<8)|index`
(machine table @ `0x26d408`); `glass`=0x1c → dji_sys=glass:1=0x1c01, dji_sec=glass:4=0x1c04.

**DUML reachability (live)**: DUML `00/89` (cmd_set 0x00, cmd_id 0x89, type 0x40) answered by
receivers **0x1F** (shell client host `0x1f00`) and **0x5D = dji_blackbox** (client host
`0x1d02`); receivers 0xBC/0x1C/0x5C/0x9C do not answer 00/89. Reply payload begins
`\x00\x00msg send uses host:0x... start!`.

**Routing recipe (live-proven)**: `target_machine` must be **0x0** for local glass hosts
(0x900 → `-1007` "no route"); `host_id` = destination host; `cmd_id` sweep shows the
command id space is separate (dji_sec's own logs show it sending `msg_id=1` to host 0x801 and
`msg_id=0x74` to host 0x200). Working send to dji_sec (dji_sec running, `dji.sec_service=1`):

```
DUML 00/89 → receiver 0x5D, payload:
"msg_send target_machine=0x0 host_id=0x1c04 cmd_set=0x00 cmd_id=0x1c4 data=0x41424344\0"
→ 0x8a report: "resp_msg: peer_host 0x1c04, resp_len 1, resp_data: e0"
   "msg_send end: ... failed count: 0/1"   ← delivered, dji_sec answered (default handler: e0)
```

**cmd_id sweep (complete over the full 0x00–0xFF range**, safe subcmd-0 payload, via receiver
0x5D) — the original run covered 0x00–0xe5; a follow-up on 2026-12-19 covered 0xe6–0xff with the
terminator `SWEEP2 DONE` present, adding exactly one hit: `cid=0xfa`→5 B (data starts `00`).
Non-default responses from dji_sec (baseline = 1-byte `e0`): `cid=0x00`→9 B, `0x01`→31 B,
**`0x0e`→161 B**, `0x2a`→`c0`, `0x32`→2 B, **`0x36`→`c0` (sec_comm wrapper — log-confirmed)**,
`0x51`→`e3`, `0x74`→5 B, `0x89`/`0x8e`→`e3` (built-in shell keys), `0xbe`/`0xbf`→`d6`
(built-in keys), `0xe1`→39 B, `0xe0`/`0xe2`/`0xe5`→`e3`, **`0xfa`→5 B**. Raw sweep logs
preserved at `~/goggles-backup/n3-oracles-20261219/duss-cid-sweep.log` (0x00–0xe5) and
`~/goggles-backup/n3-oracles-20261219/duss/sweep3-cid-e6-ff.log` (0xe6–0xff, with terminator).
⚠️ caveat: the subcmd-0 payload is only meaningfully inert for cid 0x36; other cids interpret
payload bytes with their own semantics, so handler-specific side effects of the sweep on
non-0x36 cids were not fully assessed.

**sec_comm wrapper reached live (log-confirmed)**: `cid=0x36` hits
`sec_cmd_comm_event_handler` — dji_sec log (`/blackbox/system/system.log`, DUSS4A tag; preserved
excerpt: `~/goggles-backup/n3-oracles-20261219/duss/system-log-sec-excerpts.txt`, full log:
`~/goggles-backup/n3-oracles-20261219/duss/system.log-20261219`):
`[SEC comm] subcmd(0x00) received, seq_id=0x76` → `unsupport subcmd(0x00)` →
`succeed with result 0xc0`. Subcmd **4 (network)** dispatches into
`sec_cmd_comm_network_event_handler` @ `0x2a070` — a **certificate-operation dispatcher**:
u16 selector at payload+4 (jump table @ `0x12147`, index must be ≤ 0x20), u32 argument at
payload+6. Selector map (static, trackR4 §5): 0x00 = check_cert (`sec_cert_find_cert` +
`sec_cert_check`), 0x01 = cert_md5, 0x02 = cert_path, 0x10 = RSA sign (`sec_cert_req_rsa_sign`),
0x20 = device secret (call site @ `0x2a630` → `cloud_get_device_secret`).

**Live-confirmed 2026-12-19 (later the same day):** subcmd 4 + selector 0x20 returned a **167-byte** structured response embedding the device serial plus two length-prefixed (0x20) 16-byte values ASCII-hex encoded — **fresh per call** (two runs differ), the same derivative-oracle behavior as TA cmd 48, now reachable via the DUSS path. This also live-confirms the corrected subcmd numbering (under the old misnumbering, subcmd 4 = rpmb_clear would have returned a 1-byte illegal-type error). Evidence: `~/goggles-backup/n3-oracles-20261219/duss/duss-s4secret-dump-20261219.txt`. Endpoint liveness cross-check after `[SEC comm]` logging stopped: cid 0x01→31 B, 0x0e→161 B, 0x74→5 B — the handler table is fully functional; only log-based verification is currently unavailable. Track R9 (2026-12-19): the serving dji_sec pid 2750 is **alive** (SELinux denies /proc/2750 to the su domain — an earlier 'PID gone' reading was wrong) but has logged nothing since 14:02:36.798 local; no crash artifacts exist; leading hypothesis is an in-process stall. Toggling `dji.sec_service` is NOT recommended (init SIGKILLs the running instance; possible bind failure). ⚠️ an earlier live probe
sent subcmd 6 expecting the network handler (old misnumbering) — it actually reached license_auth
(payload[4]=0 → illegal type); the observed 0xe4 is consistent with both paths and was
misinterpreted at the time. ⚠️ subcmd 3 (antirollback_write), 5 (rpmb_clear) and 6 (license_auth)
are state-changing — not fired.

**Hazards confirmed**: do not use `route_control` / `00/8f` / `51/05` on a live USB session
(drops RNDIS/adb). A reboot test during this session also showed
**`persist.sys.usb.config=adb` alone does NOT bring up adbd at boot** on fw 0900 (scoped
negative; re-entry via 19/31 RCE + USB config cycle re-verified working, ~15 s).
