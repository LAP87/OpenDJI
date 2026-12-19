# N3 DUSS Peer Surface Beyond `dji_sec` — Local Peer Inventory, Handler Tables & Reachability (T02)

**Target:** DJI Goggles N3 (`ZV300`/`e3t`), firmware `01.00.0900`, 2026-12-19.
**Scope:** Static/offline analysis of DUSS peers other than `dji_sec` (host `0x1c04`), plus
read-only device queries (`adb shell ls/cat/getprop` and read-only `adb exec-out cat` of
system binaries). **No DUSS, DUML or TEE message was sent; no device state was changed.**
Companion peer map for `dji_sec`: [n3-duss-raw-framing.md](n3-duss-raw-framing.md),
[n3-explore-duss-cert-handlers.md](n3-explore-duss-cert-handlers.md),
[n3-explore-duss-state-audit.md](n3-explore-duss-state-audit.md).

**Evidence labels:** **[LIVE]** = read-only observation on the unit this session (2026-12-19);
**[REPLAY]** = preserved 2026-12-19 live evidence re-read
(`~/goggles-backup/n3-oracles-20261219/`, `/tmp/zv900/evidence/`); **[STATIC]** = offline
ELF/config analysis with addresses; **[HYPOTHESIS]** = inference not byte- or live-proven;
**[EXTERNAL]** = third-party/standard reference. Device binaries absent from `/tmp/zv900`
(`dji_glasses`, `dji_agent`, `dji_arhome`, `dji_media_server`, `dji_gfsk_agent`,
`dji_sdrs_agent`, `dji_wlm`, `libupgrade_*.so`) were copied read-only with
`adb exec-out cat /system/bin/<name>` (sizes match `ls -l`) into `/tmp/t02/livebins/` for
static analysis; they are not committed.

---

## 0. Executive summary

1. **[LIVE/REPLAY]** Local abstract-socket peers observed on the unit:
   `@/duss/mb/0x0`, `0x1c00`–`0x1c07`, `0x1d02`, `0x1f00`, `0x500`, `0xe03`, `0xe04`, `0xe07`,
   `0x1704`, plus the non-host-id socket `@/duss/wlm_fmsg_forward`. `0x1c04` (`dji_sec`) is
   property-gated (`dji.sec_service=1`, currently `1`). No sockets were observed for
   `0x1c03`, `0x1e03`, `0x1e06`, `0x1e07`, `0x1e08`, `0x1b00`, `0x1b01`, `0x0e06`.
2. **[STATIC]** Handler maps/registration tables were recovered for **11 peer binaries**:
   `dji_sys` (three clients: `0x1c01`/`0x1f00`/`0x0000`), `dji_blackbox` (`0x1d02`),
   `dji_amt` (`0x1c02`), `dji_upgrade` via `libupgrade_commu_demo.so` (`0x1c05`),
   `dji_config_store` (`0x1704`), `dji_charger` (`0x500`), `dji_media_server` (`0x1c07`),
   `dji_arhome` (`0x1c06`), `dji_gfsk_agent` (`0x0e03`), `dji_sdrs_agent` (`0x0e04`),
   `dji_wlm` (`0x0e07`), and `dji_agent` (`0x1c03`, table present but client likely fails
   at route-table creation). `dji_glasses` (`0x1c00`) imports no `duss_event_*` event API
   in its own dynamic symbols, so its handler table lives in a linked library and remains
   unmapped here.
3. **[STATIC]** Every DUSS event client automatically receives the 10 framework built-ins
   (`00/00` ping echo, `00/89` ASCII shell, `00/8e` stats, `00/fa` log control, etc.;
   `libduml_frwk.so` table `0x272718`). The `00/89` shell's `msg_send` has **no sender
   validation** and routes using the **sending client's own route table**.
4. **[STATIC/HYPOTHESIS]** The live-proven DUML `00/89` receiver `0x5D` = `dji_blackbox`
   (`0x1d02`) has direct local routes only to `0x0000`, `0x1c00`, `0x1c04`, `0x1c05`
   (plus non-local targets). The other live responder, `0x1F` = `dji_sys` `all` client
   (`0x1f00`), has **no local-peer routes** in its `all` table. However `0x1d02 → 0x0000`
   (`system_service/whoami` client of `dji_sys`) is routed and `0x0000` has a route to
   `0x1c01`; `0x1c01`'s `system` route table reaches nearly every local peer, yielding a
   plausible 2–3-hop shell pivot to the whole local peer surface. No hop beyond `0x1d02`
   was tested live.
5. **[STATIC]** High-risk DUSS surfaces exist beyond `dji_sec`: `dji_sys` `0x54/0x10..0x12`
   (file transfer) and `0x54/0x30` (md-upgrade control — proven root-exec sink on fw 0900
   in [n3-permaroot-hunt.md](n3-permaroot-hunt.md)); `dji_upgrade` upgrade state machine
   (`00/07..0x0a`, `00/83..0x85`, `00/94` tools, `00/0b` reboot); `dji_amt` OTP/activation/
   debug handlers (`0xf4..0xf8`, `0x36` subcmds, `0xe0..0xe2`); `dji_gfsk_agent` RF
   firmware update handlers; `dji_sdrs_agent` reboot/firmware-switch/NVRAM handlers;
   `dji_wlm` route/link/power/test handlers; `dji_config_store` parameter/file
   import-export/reset handlers; `dji_blackbox` log-export/tag/reboot handlers; and
   `dji_media_server` liveview/streaming/file-transfer handlers. Do not probe those without
   a hazard entry and explicit authorization.

---

## 1. Peer inventory — observed, configured, owners

Host id formula: `host_id = (machine_class << 8) | index`; route-table JSON key is the
compact `%x%x` form (e.g. glass:4 = `"1c4"` = `0x1c04`). Machine classes from
`libduml_frwk.so` `0x26d408` and `n3_dji.json`; `n3_dji.json` is byte-identical to live
`/system/etc/dji.json` (`md5 1ff446f38d88cd969e1aa0f25402b572`, 208942 B) **[LIVE]**.

### 1.1 Local DUSS peers observed as sockets and/or configured in `dji.json`

| Host ID | Class | `dji.json` service / route table | Owner process (binary, init property) | Live socket | Handler map status |
|---|---|---|---|---|---|
| `0x0000` | `whoami:0` | `system_service` / `whoami` | **`dji_sys`** secondary "whoami" client (`/system/bin/dji_sys`, `dji.system_service=1`) | observed `@/duss/mb/0x0` | **decoded** (static table + built-ins) |
| `0x1c00` | `glass:0` | `glass_service` / `gls_sdr` | **`dji_glasses`** (`/system/bin/dji_glasses -g -f`, `dji.glasses_service=1`) | observed | **unmapped** — binary has no direct `duss_event_*` client import |
| `0x1c01` | `glass:1` | `system_service` / `system` | **`dji_sys`** main client (`/system/bin/dji_sys`, `dji.system_service=1`) | observed | **decoded** (static tables + 51 dynamic call sites) |
| `0x1c02` | `glass:2` | `amt_service` / `AMT` | **`dji_amt`** (`/system/bin/dji_amt`, `dji.amt_service=1`) | observed | **decoded** (static tables) |
| `0x1c03` | `glass:3` | `upgrade_agent_service` / `pango_upgrade` | **`dji_agent`** (`/system/bin/dji_agent`, `dji.agent_service=1`) | **not observed** | table decoded; client init looks up `dji_internal` instead of `pango_upgrade` — likely fails **[HYPOTHESIS]** |
| `0x1c04` | `glass:4` | `sec_service` / `SEC` | **`dji_sec`** (`/system/bin/dji_sec`, `dji.sec_service=1`) | observed while property=1 | decoded in prior reports (see [n3-duss-raw-framing.md](n3-duss-raw-framing.md)) |
| `0x1c05` | `glass:5` | `upgrade_service` / `sec_upgrade` | **`dji_upgrade`** (`/system/bin/dji_upgrade -j /system/etc/upgrade.json -l DUSS63`, `dji.upgrade_service=1`); DUSS client in `libupgrade_commu_demo.so` | observed | **decoded** (libupgrade table) |
| `0x1c06` | `glass:6` | `ar_home_service` / `ar_home` | **`dji_arhome`** (`/system/bin/dji_arhome`, `dji.arhome_service=1`) | observed | **decoded** (static tables) |
| `0x1c07` | `glass:7` | `media_service` / `media_server` (also `dji_sys` sysmode `lpc_client`) | **`dji_media_server`** (`/system/bin/dji_media_server`, `dji.media_server=1`) | observed | **decoded** (runtime-built static tables) |
| `0x1d02` | `blackbox:2` | `blackbox_service` / `blackbox_local` | **`dji_blackbox`** (`/system/bin/dji_blackbox`, `dji.blackbox_service_v2=1`) | observed | **decoded** (static tables) |
| `0x0500` | `cboard:0` | `charger_service` / `charger_local` | **`dji_charger`** (`/system/bin/dji_charger`, `dji.charger_service=1`) | observed | **decoded** (static + dynamic table) |
| `0x0e03` | `vt_gnd:3` | `gfsk_agent_service` / `gfsk`; `gfsk_agent_cfg.json` `host_id=0x0e03` | **`dji_gfsk_agent`** (`/system/bin/dji_gfsk_agent`, `dji.gfsk_agent_service=1`) | observed | **decoded** (static tables) |
| `0x0e04` | `vt_gnd:4` | `sdrs_agent_service` / `sdrs_agent`; `wlm_cfg.json` `sdrs_agent_host_id=0x0e04` | **`dji_sdrs_agent`** (`/system/bin/dji_sdrs_agent`, `dji.sdrs_agent_service=1`) | observed | **decoded** (static tables) |
| `0x0e07` | `vt_gnd:7` | `wl_manager_service` / `wl_manager`; `wlm_cfg.json` `local_wlm_host_id=0x0e07` | **`dji_wlm`** (`/system/bin/dji_wlm`, `dji.wlm_service=1`) | observed | **decoded** (static + dynamic tables) |
| `0x1704` | `misc:4` | `dcs_service` / `dcs_local` | **`dji_config_store`** (`/system/bin/dji_config_store`, `dji.configstore=1`) | observed | **decoded** (generic table + command map) |
| `0x1f00` | `all:0` | `system_service` / `all` | **`dji_sys`** secondary "all" client | observed | **decoded** (static table + built-ins) |

Live socket/property confirmation: `/tmp/zv900/evidence/proc_net_unix_final.txt` **[REPLAY]**
and fresh read-only `adb shell getprop` **[LIVE]** (`dji.sec_service=1`,
`dji.system_service=1`, `dji.amt_service=1`, `dji.agent_service=1`,
`dji.arhome_service=1`, `dji.media_server=1`, `dji.blackbox_service_v2=1`,
`dji.charger_service=1`, `dji.gfsk_agent_service=1`, `dji.sdrs_agent_service=1`,
`dji.wlm_service=1`, `dji.lte_service=1`, `dji.network_service=0`). Init rc files read live
confirm the property triggers above.

Extra socket `@/duss/wlm_fmsg_forward` is not a `/duss/mb/0x<id>` host mailbox; its owner/
consumer is not identified in this pass **[HYPOTHESIS: WLM FastDDS/message forwarding]**.

### 1.2 Configured but not observed as local sockets in the 2026-12-19 snapshot

| Host ID | Service / route table | Configured owner | Evidence / status |
|---|---|---|---|
| `0x0e06` | `lte_service` / `lte` | `dji_lte` | `dji.lte_service=1` **[LIVE]**, but no `/system/bin/dji_lte` binary **[LIVE ls]** and no socket **[REPLAY]**; wlm config references `lte_agent_host_id=0x0e06`. Unmapped. |
| `0x1b00`, `0x1b01` | `network_service` / `wms_local`, `sw_monitor` | `dji_network` (binary imports `duss_event_create_client_more_config`/`duss_mb_create_route_table`) | `dji.network_service=0` **[LIVE]**, no socket **[REPLAY]**; handler table not analyzed. |
| `0x1e03` | `media_service` / `media_player` | `dji_media_player` (`dji.media_player=1`) | no socket in snapshot **[REPLAY]**; handler table unmapped; route table itself only routes to `0x1c07`. |
| `0x1e06` | `disp_auto_test_service` / `disp_auto_test` | `dji_disp_auto_test` (no rc seen) | configured only; no socket; unmapped. |
| `0x1e07`, `0x1e08` | `test` / `diag`, `diag2` | diagnostic/test client (service named `test`) | configured only; no socket in snapshot; route table `diag` reaches every local peer; `0x1c01`/`dji_sys` also runs a separate `cmd_set 0x59` diag server on its own system client. |
| `0x0100,0x0104,0x0105,0x0106,0x0140–0x0144,0x0107,0x0103` | `camera_service` / `camera`, `body_cpu`, `disp_vtx_fsm`, `imu_data`, `liveview_observer`, `vision_observer`, `rcam`, `camera_test`, `rcam_tld`, `camera_wl`, `disp_lcdc0_vtx_fsm` | camera/bvision side route identities (not local glass peers) | configured route-table metadata only; no local abstract sockets observed. |

### 1.3 Peers referenced in `upgrade.json` / module XML (not all local daemons)

From `/tmp/zv900/upgrade.json` and `/tmp/zv900/live-survey/temp_0000.xml` **[STATIC]/[REPLAY]**:

- `0x1c04` `secure_access_peer` (dji_sec); `0x1204` `motor_ctrl_peer` (machine `0x12`, idx 4);
  `0x0306` `motor_check_peer` (flight:6); `0x1902` `query_peer_id` (imu:2);
  `0x1c01` `version_provider` / `check_host_id` / `et_msg_send_target` /
  `reboot_request_peer` / `dji_sys`; `1d02` disk-remain `request_peer` (dji_blackbox);
  `0x1c00` glass request peer; `0x0e03` `ZV300_GFSK` module `com_prama1`; `0x0200`,
  `0x0a01` transfer targets; `0x1c05` V1 communication/transfer/upgrade id.
- `temp_0000.xml`: module 2805 `ZV300_E3T` `com_prama1="0x1c01" is_upgrade_center="true"`;
  module 1403 `ZV300_GFSK` `com_prama1="0x0e03"`.

---

## 2. `00/89` `msg_send` reachability and route-table graph

Known mechanics **[STATIC]**, preserved in
`~/goggles-backup/n3-oracles-20261219/trackA2-duss-shell.md`
and [n3-duss-raw-framing.md](n3-duss-raw-framing.md):

- `00/89` `duss_event_shell` is registered as a framework built-in on **every** DUSS event
  client (table `0x272718`, entries registered by `duss_event_create_dynamic_cmd_tbl` @
  `0x19dd40`). No source-host/machine check exists in the shell, dispatcher
  (`duss_event_handle_one` @ `0x1902f0`) or handler lookup (`duss_event_get_cmd_desc` @
  `0x19e160`).
- `msg_send target_machine=0x0 host_id=0x<H> cmd_set=... cmd_id=... data=0x<hex>` calls
  `duss_event_send_sync_v2` (legacy; attr `0x40`) or `_v3` (attr `0x2000`). Route lookup in
  `duss_mb_send_v2` @ `0xe5420` keys on `target_host | (target_machine<<16)` in the
  **sender client's** route table. Live-proven: `target_machine=0x0` works for local peers;
  `0x900` gives `-1007`.
- **DUML `00/89` live responders** **[REPLAY]**: receiver `0x5D` = `dji_blackbox` (host
  `0x1d02`) and receiver `0x1F` = `dji_sys` `all` client (host `0x1f00`). Receivers
  `0x1C`/`0x3C`/`0x5C`/`0x9C`/`0xBC` did not answer `00/89` in that test; `0x5D` is the
  proven shell endpoint (the live `dji_sec` probes used `0x5D`).
- If `00/89` is delivered to any other peer's client, **that peer's** route table governs
  any nested `msg_send`. Multi-hop is therefore possible in principle **[HYPOTHESIS]**.

### 2.1 Direct local routes per client's own route table (`dji.json`, status=1, channel=local)

Generated from `/tmp/zv900/n3_dji.json`; only local socket host ids are listed.

| Client / route table | Host | Direct local-peer routes |
|---|---|---|
| `system_service/all` (dji_sys all) | `0x1f00` | **none** (only `0x0200`, `0x0807`, `0x0a00`, `0x0a01`, `0x1e00`) |
| `system_service/whoami` (dji_sys whoami) | `0x0000` | `0x1c01` |
| `blackbox_service/blackbox_local` (dji_blackbox) | `0x1d02` | `0x1c00`, `0x1c04`, `0x1c05`, `0x0000` |
| `sec_service/SEC` (dji_sec) | `0x1c04` | `0x1c00`, `0x1c01`, `0x1c02`, `0x1c05`, `0x1d02`, `0x0e06`, `0x0000` |
| `upgrade_service/sec_upgrade` (dji_upgrade) | `0x1c05` | `0x1c00`, `0x1c01`, `0x1c03`, `0x1c04`, `0x1d02`, `0x0e03` |
| `glass_service/gls_sdr` (dji_glasses) | `0x1c00` | `0x1c01`, `0x1c02`, `0x1c04`, `0x1c05`, `0x1c06`, `0x1d02`, `0x0e03`, `0x0e04`, `0x0e07`, `0x1b00`, `0x1b01` |
| `system_service/system` (dji_sys main) | `0x1c01` | `0x1c00`, `0x1c02`, `0x1c03`, `0x1c04`, `0x1c05`, `0x1c06`, `0x1c07`, `0x1d02`, `0x1f00`, `0x0500`, `0x0e03`, `0x0e04`, `0x0e06`, `0x0e07`, `0x1704`, `0x1b00`, `0x0000` |
| `amt_service/AMT` (dji_amt) | `0x1c02` | `0x1c00`, `0x1c01`, `0x1c04`, `0x0000` |
| `upgrade_agent_service/pango_upgrade` | `0x1c03` | `0x1c01`, `0x1c05` |
| `ar_home_service/ar_home` | `0x1c06` | `0x1c00` |
| `media_service/media_server` | `0x1c07` | none (routes `0x0800`, `0x0e00`, `0x1e00`, `0x1e07`, `0x1902`, `0x1e03`) |
| `media_service/media_player` | `0x1e03` | `0x1c07` |
| `charger_service/charger_local` | `0x0500` | `0x1c00`, `0x1c01` |
| `gfsk_agent_service/gfsk` | `0x0e03` | `0x1c00`, `0x1c01`, `0x1c05`, `0x1c06`, `0x0e07` |
| `sdrs_agent_service/sdrs_agent` | `0x0e04` | `0x1c00`, `0x1c01`, `0x1d02`, `0x0e07`, `0x1704` |
| `lte_service/lte` | `0x0e06` | `0x1c00`, `0x1c01`, `0x1c04`, `0x0e07` |
| `wl_manager_service/wl_manager` | `0x0e07` | `0x1c00`, `0x1c01`, `0x0e03`, `0x0e04`, `0x0e06`, `0x1b00` |
| `dcs_service/dcs_local` | `0x1704` | `0x0e04` |
| `network_service/wms_local` | `0x1b00` | `0x1c00`, `0x1c01`, `0x1c02`, `0x1c03`, `0x1c04`, `0x1c05`, `0x1c07`, `0x1f00`, `0x0e07`, `0x1b01`, `0x0000` |
| `network_service/sw_monitor` | `0x1b01` | `0x1b00` |
| `test/diag` | `0x1e07` | every active local peer listed above (`0x1c00`–`0x1c07`, `0x1d02`, `0x1f00`, `0x0500`, `0x0e03/4/6/7`, `0x1704`, `0x1b00`, `0x1b01`) |

### 2.2 Direct vs pivoted reachability from the proven shell endpoints

- **From `0x5D` / dji_blackbox `0x1d02` (live-proven `00/89` receiver):** direct
  `msg_send` routes exist for **`0x0000`**, **`0x1c00`**, **`0x1c04`**, **`0x1c05`** (and
  non-local `0x0200`, `0x0300`, `0x0306`, `0x0400`, `0x0801`, `0x0a00`, `0x1902`, `0x1d00`,
  `0x1e07`). Direct sends to `0x1c01`, `0x1c02`, `0x1c03`, `0x1c06`, `0x1c07`, `0x1d02`
  self, `0x0500`, `0x0e03`, `0x0e04`, `0x0e06`, `0x0e07`, `0x1704`, `0x1b00`, `0x1b01`,
  `0x1e03`, `0x1e06`, `0x1e08` are **not routed** and are expected to return `-1007`
  (**[STATIC/HYPOTHESIS]**; only `0x1c04` was live-tested via this route).
- **From `0x1F` / dji_sys `all` `0x1f00`:** its `all` table has **no local routes**; direct
  `msg_send` to any local peer is expected `-1007` **[STATIC/HYPOTHESIS]**.
- **Two/three-hop pivot [HYPOTHESIS]:** `0x1d02` has a route to `0x0000` (`whoami` client).
  `0x0000` is live-bound, carries the universal `00/89` built-in, and its route table routes
  to `0x1c01`. `0x1c01` carries `00/89` and its `system` table routes to every local peer
  except `0x1e03`/`0x1e06`/`0x1e08`/`0x1b01` (and self `0x1c01`). Thus a nested shell chain
  could reach `0x1c02`/`0x1c03`/`0x1c06`/`0x1c07`/`0x0500`/`0x0e03`/`0x0e04`/`0x0e06`/
  `0x0e07`/`0x1704`/`0x1b00` even though blackbox has no direct route. Caveats: (a) the
  nested async `0x8a` report is sent to the inner message's `source_host` (the outer
  sender, e.g. `0x1d02`), not necessarily the outer sync waiter; (b) no peer other than
  `0x1c04` was live-tested; (c) whether the nested `00/89` shell can be driven through a
  single outer `msg_send` timeout has not been verified.
- **Other potential pivots:** `0x1c00` (`gls_sdr`) reaches `0x1c02`/`0x1c04`/`0x1c05`/
  `0x1c06`/`0x1d02`/`0x0e03`/`0x0e04`/`0x0e07`/`0x1b00`/`0x1b01`; `0x1c05` reaches
  `0x1c03` and `0x0e03`; `0x1c04` reaches `0x0e06`; `0x0e03` reaches `0x0e07`;
  `0x0e04` reaches `0x1704`; `0x1704` reaches `0x0e04`; `0x1e07` (if ever bound) reaches
  everyone.
- **What `msg_send` cannot reach directly:** hosts whose mailbox is absent (see §1.2) and
  hosts absent from the sender's table without using a pivot. `duss_event_shell` also
  exposes `route_control` and the framework built-ins `00/8f` and `51/05`; these are
  **hazards** (known to drop RNDIS/adb); never use them as probes.

---

## 3. Handler maps by peer

All dispatch tables below have entry size `0x18` (`+0x00` sync handler A, `+0x08` async/ack
handler B, `+0x10` flags), unless a runtime-built/dynamic table is noted. Handler names come
from each binary's `.gnu_debugdata` mini-symbol table (same method as `dji_sec`).

### 3.1 `dji_sys` — hosts `0x1c01` (system), `0x1f00` (all), `0x0000` (whoami)

**Client creation sites [STATIC]** (all in `/tmp/zv900/dji_sys`):

- `sys_eagle_event_start` @ `0xb49a0` → `duss_event_create_client` @ `0xb4c94`:
  `system_service` / `system`, host `0x1c01`; stores client at context `+0x300`, global
  client pointer `0x1a2f50`.
- `sys_host_all_event_start` @ `0xb4370` → create @ `0xb4470`: `system_service` / `all`,
  host `0x1f00`; table `0x196ee8` count `0x100` (256).
- `sys_adsb_event_start` @ `0xb4600` → create @ `0xb475c`: `system_service` / `adsb_agent`,
  tables `0x196ee8` count 256 + cmd_set `0x11` table `0x1986f0` count 16. **`adsb_agent` is
  only a `configuration/sub_devices` entry in `dji.json` (`status:0`), not an
  `mb_route_table`**; this client likely does not initialize **[HYPOTHESIS]**, matching
  absence of its socket.
- whoami client @ `0xbb2c0` → create @ `0xbb3c4`: `system_service` / `whoami`, host
  `0x0000`; table `0x19e750` count `0xfb` (251); stored at context `+0x348`.

**Static cmd_set 0 table `0x196ee8` (256 entries, used by `0x1f00` and `0x1c01`) [STATIC]**

| cid | Handler A / Handler B | Class |
|---|---|---|
| `00` | `sys_event_dev_ping` @`0xb33b0` / `sys_event_dev_ping_ack` @`0xb34b0` | read-only echo |
| `01` | `sys_event_dev_ver_get` @`0xb3600` | read-only |
| `0b` | `sys_event_reboot` @`0xb3af0` / `sys_event_reboot_ack` @`0xb5690` | **action (reboot)** |
| `0c` | `sys_event_report_status` @`0xb3d10` | status push |
| `2a` | `duss_file_trans_event` / `duss_file_trans_ack_event` | **file transfer** |
| `34` | `sys_event_security_comm` @`0xb5780` | security comms |
| `36` | `dji_security_general_event` @`0x13c7d0` | security event |
| `37` | `sys_event_data_secure` @`0xb5790` | security |
| `44` | `sys_event_sysmode_req` @`0x153d10` / `sys_event_power_manage_ack` @`0xc98c0` | **power/sysmode action** |
| `48` | — / `ack_ignore` @`0xb57b0` | ack only |
| `4a` | `sys_event_set_date` @`0xb5860` / ack @`0xb6110` | **set RTC** |
| `4b` | `sys_event_get_date` @`0xb61b0` | read-only |
| `51` | `sys_event_get_serial_number` @`0xb3de0` | read-only |
| `54` | `sys_event_get_temp_info` @`0xb6390` | read-only |
| `58` | `sys_event_rtc_sync_time` @`0xb65e0` | action/time sync |
| `59` | `sys_event_test_mode` @`0xb68a0` | **test mode** |
| `5a` | `sys_event_play_sound` @`0xb68b0` | **action (sound)** |
| `5b` | `sys_event_ftpd_control` @`0xb6c10` | **action (ftpd control)** |
| `60` | `sys_event_auto_test_info` @`0xb6e90` | test info |
| `67` | `sys_event_set_sync_delta_time` @`0xb7090` | **time state** |
| `68`,`69` | `sys_event_sync_time` @`0xb7390` | action/time sync |
| `6a` | `sys_event_time_manage` @`0xb7990` | time control |
| `73` | `sys_event_simple_sync_time` @`0xb7dc0` | time sync |
| `76` | `duss_event_track_recv_handle` | event track |
| `86` | `sys_event_check_connection` @`0xc1370` | read-only/status |
| `87` | `sys_event_payload_negotiation` @`0xbb920` | protocol negotiation |
| `88` | `sys_event_notifier_inquiry` @`0xbfa90` | read-only inquiry |
| `8c` | `sys_event_up_download_status` @`0xb42b0` | status |
| `95` | `sys_event_storage_control` @`0xb7f00` | **storage action** |
| `99` | `sys_event_pub_sub_agent_req_cb` @`0x1257f0` | pub/sub agent |
| `9a` | `sys_event_crash_counter_control` @`0xb84f0` | **crash counter action** |
| `9b` | `sys_event_file_search` @`0xb8880` | info disclosure / file search |
| `9d` | `sys_event_rt_pri_ctrl_req` @`0xb8e80` | routing priority |
| `b2` | `sys_event_get_app_poweroff_req` @`0x154210` | read/status |
| `b3` | `sys_event_support_high_power_req` @`0x154380` | power action |
| `b4` | `sys_event_opportune_to_do_actions_req` @`0x1542c0` | **action** |
| `de` | `sys_device_reset_comand_general` @`0xb08e0` | **device reset/factory** |
| `fe` | `sys_event_misc` @`0xb92f0` | misc |
| `ff` | `sys_event_query_device_info` @`0x80810` | read-only |

**Additional static tables on `0x1c01` system client [STATIC]**

| cmd_set | Table / entries / count | Handlers (cid → A / B) |
|---|---|---|
| `0x02` | `0x1990c8`, 237 | `04`→B `duss_event_callback_skip_ack`; `b1`→`set_video_fan_ctrl_cb` @`0xba1f0`; `b2`→`get_video_fan_ctrl_cb` @`0xba250`; `ec`→`camera_status_subcribe_req_cb` @`0xba370` |
| `0x03` | `0x19d100`, 238 | `aa`→`sys_event_fc_msg_req` @`0xb4940`; `ed`→`sys_event_fc_set_esc_msg_req` @`0xb4970` |
| `0x04` | `0x19b438`, 17 | `10`→`sys_event_gimbal_message_subscription_req_cb` @`0xba9f0` |
| `0x06` | `0x19a790`, 51 | `32`→`sys_event_rtc_get_date` @`0xba6f0` (read-only date) |
| `0x07` | `0x19ac58`, 84 | `53`→`sys_event_country_code_changed` @`0xba8d0` |
| `0x09` | `0x198a50`, 69 | `2b`→`sys_hdvt_sdr_revert_role` @`0xb9e70`; `44`→`sys_hdvt_set_sdr_role_mode` @`0xba090` |
| `0x0d` | `0x19a700`, 3 | `02`→`sys_battery_get_dynamic_info` @`0xba420` / B skip-ack |
| `0x15` | `0x19a748`, 3 | `02`→`sys_event_cb_gls_imu_status` @`0xba500` / B skip-ack |
| `0x21` | `0x198870`, 20 | `05`→`sys_event_hms_subscrib_req` @`0x8cc30`; `12`→`sys_event_hms_inject_req` @`0x8c770`; `13`→`sys_event_hms_inject_enable_req` @`0x8c5d0` |
| `0x3c` | `0x19b5d0`, 17 | `10`→`dji_psdk_push_state_event` @`0x13c8c0` |
| `0x4e` | `0x19b768`, 18 | `10`→`sys_event_cb_ext_fc_set_type` @`0xb48e0`; `11`→`sys_event_cb_ext_fc_get_type` @`0xb4910` |
| `0x52` | `0x19b918`, 255 | `fe`→`sys_event_check_expection` @`0xbab20` |

**whoami client `0x0000` table `0x19e750` (count 251):** `00/01` →
`sys_whoami_event_cb_dev_ver_get` @`0xbb5c0`; `00/fa` → `sys_whoami_event_log_control`
@`0xbb910`. All other cids only framework built-ins.

**adsb client (dormant) cmd_set `0x11` table `0x1986f0` (count 16):** `03`
`sys_adsb_set_key_request` @`0x148100`; `04` `sys_adsb_uav_pos_request` @`0x146f10`; `05`
`sys_adsb_adjust_filter_request` @`0x1471f0`; `0a` `sys_adsb_test_mode_request`
@`0x1474d0`; `0b` `sys_adsb_set_antenna_request` @`0x147e50`; `0f`
`sys_adsb_state_get_request` @`0x148790` (each paired with skip-ack).

**Dynamic registrations on `0x1c01` (51 call sites) [STATIC]:**

| Site @ | Key (cmd_set/cid) | Handler / note |
|---|---|---|
| `0x8f89c` | `00/a3` | `sys_usb_state_handle` @`0x8f920` (`sys_platform_post_init`) |
| `0x907d0` | `11/1c` | `sys_device_list_handle` @`0x90890` (`sys_platform_device_list_check_init`) |
| `0xb2db8` | variable | `sys_command_agent_config`: loop registers every cmd_id in config entry `[x28+16]`, cmd_set `[x28+4]`, handler `sys_command_agent_request` @`0xb2f20`; source config object unresolved |
| `0xe5038`, `0xe7580`, `0xed4f8`, `0xf8010`, `0xfe264`, `0x103734`, `0x108b44`, `0x117854`, `0x13ed24` | `06/3a` | platform USB-OTG handlers: `sys_wa233_usb_otg` @`0xe4380`, `sys_wa140_usb_otg` @`0xe63f0`, `sys_wa141_usb_otg` @`0xec9a0`, `sys_ac103_usb_otg` @`0xf4620`, `sys_wm162_usb_otg` @`0x10ef90`, `plat_usb_otg_event_callback` variants @`0x107c90`/`0x10d050`/`0x144250` |
| `0xf8078`, `0xfe660`, `0x103bb4`, `0x108fc4` | `12/11` | `sys_ble_device_set_num` variants (`0xf5e70`, `0xfd6d0`, `0x102b70`, `0x107f80`) |
| `0xf80e0`, `0xfe6c8`, `0x103c1c`, `0x10902c`, `0x13f750` | `07/aa` | `sys_ac103_app_connect` @`0xf44a0`, `sys_ac202_app_connect` @`0xfd550`, `sys_ac203_app_connect` @`0x1029f0`, `sys_ac205_app_connect` @`0x107e00`, `sys_hg212_app_connect` @`0x13d820` |
| `0xf8280` | `04/69` | `sys_event_input_report` @`0xf5ac0` |
| `0x13f810`, `0x13f878`, `0x13f8e0` | `04/05`, `04/08`, `04/30` | `sys_event_0405_pub_sub_agent_req_cb`, `sys_event_0408_gimbal_calibartion_req_cb`/`rsp_cb`, `sys_event_0430_gimbal_calibartion_status_push_req_cb` |
| `0x1162e8` | `00/42` | `sys_event_upgrade_push_handle` @`0x1151d0` |
| `0x116350`, `0x1163b8`, `0x116420`, `0x116488` | `54/10`, `54/11`, `54/12`, **`54/30`** | `sys_event_swarm_trans_file_start_req` @`0x114000`, `finish_req` @`0x114c60`, `data` @`0x114e40`, **`sys_event_swarm_upgrade_control` @`0x115940`** (existing root-exec sink chain; see [n3-permaroot-hunt.md](n3-permaroot-hunt.md)) |
| `0x1164f0` | `09/c0` | `sys_hdvt_firefly_bs_info` @`0x114b80` |
| `0x116b58` | `55/a6` | `v1_cb_event_broadcast` @`0x116be0` (flags `6`) |
| `0x12cdbc`, `0x12ce30`, `0x12cea4`, `0x12cf18`, `0x12d008` | `59/01`, `59/02`, `59/03`, `59/04`, `59/05` | `sys_event_diag_mode_switch_req` @`0x12d080`, `diag_get_capability_req` @`0x12d5e0`, `diag_keep_alive_req` @`0x12d990`, **`diag_execute_req` @`0x12db40`**, `diag_terminate_req` @`0x12dfd0` |
| `0x16c654`, `0x16c6bc` | `15/34`, `15/33` | `plat_usb_otg_event_callback` @`0x171430` (`sys_platform_zv900_post_init`) |
| `0x16c89c` | `03/43` | `sys_zv900_fc_osd_push` @`0x16d0b0` |
| `0x16ee9c` | `03/ab` | `plat_gnss_callback` @`0x1721b0` |
| `0xe5474`, `0xe8c88`, `0xebde8`, `0xec798`, `0xed7b8`, `0x117c34`, `0x16c168` | `00/01` | **zeroed descriptor** (null fnA/fnB) — platform placeholder/cancel; effect of this ht entry vs static `sys_event_dev_ver_get` is not resolved |

`dji_sys` hazards: `00/0b` reboot; `00/de` device reset; `00/44` power/sysmode; `00/4a` set
date; `00/5a` sound; `00/5b` ftpd; `00/95` storage; `00/9a` crash counter; `00/b4` actions;
`00/2a` file transfer; `54/10..12` SWARM file writes; **`54/30` md-upgrade control**;
`59/01`, `59/04`, `59/05` diag mode/execute/terminate (the `0x16c2d0` function is named
`sys_platform_zv900_post_init` in debugdata but contains `ZV300` string usage and `0x15/33`,
`0x15/34`, `0x3/43` registrations — likely active on N3 **[HYPOTHESIS]**).

### 3.2 `dji_blackbox` — host `0x1d02` (also DUML receiver `0x5D`)

- **Client setup [STATIC]:** `bb_start_event` @ `0x2b490` calls
  `duss_mb_create_route_table` @ `0x2b5d8` with `blackbox_service` / `blackbox_local`, then
  `duss_event_create_client` @ `0x2b7fc`; client pointer stored at `0x8b990`
  (`0x8b000+0x990`). Route host = `blackbox:2` = `0x1d02`. The separate function at
  `0x58500` (`bb_log_exporter_secure_access_ctrl`) creates a temporary route table for
  `sec_service`/`SEC` (`0x1c04`) using `dji.json`; not the main blackbox event client.
- **Static tables [STATIC]** (all in `/tmp/zv900/dji_blackbox`):

| cmd_set | Table / count | cid → handler A / handler B |
|---|---|---|
| `0x00` | `0x87f58` / 250 | `01`→B `bb_event_cb_get_version_ack` @`0x2b3b0`; `0b`→`bb_event_reboot` @`0x2bb00`; `2a`→`duss_file_trans_event`/`duss_file_trans_ack_event`; `44`→`bb_event_sysmode_req` @`0x2bc20`; `4a`→`bb_event_cb_set_date` @`0x2be60`; `51`→`bb_event_get_serial_number` @`0x2be70`; `76`→`duss_event_track_recv_handle`; `df`→`bb_event_cb_log_space_control` @`0x2c030`; `e7`→`bb_event_cb_log_file_info` @`0x41300`; `e8`→`bb_event_cb_check_tag` @`0x6e740`; `e9`→`bb_event_cb_add_crash_tag` @`0x6da10`; `ea`→`bb_event_cb_log_export_both` @`0x2c430`; `eb`→`bb_event_cb_log_export_select` @`0x7efa0`; `ed`→`bb_event_cb_log_sync_both` @`0x2c460`; `ee`→`bb_event_cb_log_info` @`0x7caf0`; `f0`→`bb_event_cb_log_record` @`0x2c490`; `f9`→`bb_event_cb_log_description` @`0x2a8f0` |
| `0x03` | `0x86d28` / 194 | `c1`→`bb_event_cb_flyctrl_info` @`0x7dc00` |
| `0x0d` | `0x8a298` / 212 | `d3`→`bb_event_cb_battary_request_closed_loop` @`0x2d0e0` |
| `0x19` | `0x89ce0` / 54 | `31`→`bb_event_cb_log_export_ext` @`0x5ff80`; `35`→`bb_event_cb_manual_tag_log` @`0x6e1f0` |
| `0x21` | `0x896c8` / 65 | `06`→`bb_event_cb_hms_info_recv` @`0x7b980`; `40`→`bb_event_cb_tag_log` @`0x6de80` |
| `0xee` | `0x8a1f0` / 7 | `05`→`bb_event_cb_app_set_privacy_level` @`0x2c560`; `06`→`bb_event_cb_app_closed_loop_support` @`0x2cdb0` |

- **Payload structures:** not decoded in this pass. The 25-entry handler set shows direct
  info/read-only candidates (`00/51` serial, `00/76` event track, `0x0d/...` battery report)
  and state/file actions (`00/0b` reboot, `00/44` sysmode, `00/4a` set date, `00/df` log
  space control, `00/e7..f0`, `0x19/31`, `0x19/35`, `0x21/06`, `0x21/40`, `0xee/05`).
  - Existing [ap-entry-surfaces.md](ap-entry-surfaces.md) documents the separate **DUML
    `19/31`** root command-injection sink in `dji_blackbox` on fw 0900 (not a DUSS table
    entry); do not conflate it with DUSS cmd `0x19/0x31`? (cmd_set 0x19 only has DUSS ids
    `31`/`35`; the DUSS `0x19/0x31` handler is `bb_event_cb_log_export_ext`, not the DUML
    19/31 path).
  - `00/89` is the framework built-in served here; live probes use receiver `0x5D` to make
    `dji_blackbox` issue `msg_send` to routed peers.

### 3.3 `dji_amt` — host `0x1c02`

- **Client setup [STATIC]:** `sys_amt_all_event_start` @ `0xecf0` → route table
  `amt_service`/`AMT`, `duss_event_create_client` @ `0xee40`, host `0x1c02`; table
  `0x14c58` count `0xf9` (249) for cmd_set 0, table `0x163b0` count 6 for cmd_set `0x21`.
  A temporary P1 client is created earlier by `sys_amt_auth_event_start` @ `0xf000`
  (table `0x16440` count `0xe3`=227, cmd_set 0; same route table, destroyed before the main
  client is created), so its table entries are a subset.
- **Static map [STATIC]** (`sys_amt_all_event_start`, cmd_set 0): `01`→`sys_amt_ver_get`
  @`0x9840` (read-only version); `23`→`sys_amt_file_recv_req_proc` @`0x98c0` (file receive);
  `24`→`sys_amt_file_send_proc` @`0x9e80`; `25`→`sys_amt_file_trans_result_proc`
  @`0xad50`; `32`→`sys_amt_onetime_verify_command_general` @`0xc380` (**activation**);
  `36`→`sys_amt_security` @`0xc2a0` (**security/cert/OTP dispatcher**, detailed subcmd map
  in [n3-explore-duss-cert-handlers.md](n3-explore-duss-cert-handlers.md) §3.4: subcmd 2
  OTP/lock, 3 antirollback read, 4 cert-binding check, 5 inert, 6 OTP lock); `44`→
  `sys_amt_factory_mode_handle` @`0xe150` (factory marker files/power state); `50`→
  `sys_amt_set_serial_number` @`0xb710` (**set serial**); `51`→`sys_amt_get_serial_number`
  @`0xbdb0` (read-only); `90`→`sys_amt_audio_factory_test` @`0xa320`; `e0`→
  `sys_amt_task_secure_debug_internal_notify` @`0xb650`; `e1`→
  `sys_amt_task_generate_auth_msg` @`0xb170`; `e2`→
  `sys_amt_task_check_securedebug_auth` @`0xb2c0`; `f4`→`sys_amt_task_start` @`0x7d50`
  (flags 1; task/script runner); `f5`→`sys_amt_task_stop` @`0x8d20`; `f6`→
  `sys_amt_task_get_result` @`0x9050`; `f7`→`sys_amt_task_rst` @`0x9220`; `f8`→
  `sys_amt_task_get_log` @`0x9470`. cmd_set `0x21` cid `05` →
  `hms_event_cb_set_subscriber` @`0xf6c0`.
- **Read-only/first-safe:** `00/01` version, `00/51` get serial. `00/36` only the documented
  subcmd 4 selector 0/certarg 1 path is read-only-ish (writes `/tmp/device.der`, invokes TA
  cmd 24; see T03 report); **avoid** `0x36` subcmd 2/6, `0x50`, `0x32`, `0x44`, `0xe0..e2`,
  `0xf4..0xf8` without review. Existing T03 report has the full `0x36` map and hazard notes.

### 3.4 `dji_upgrade` — host `0x1c05`

- **Client setup [STATIC]:** binary `/system/bin/dji_upgrade` itself has no direct
  `duss_event_*` imports; it links `libupgrade_commu_demo.so`, whose `upgrade_commu_v1_init`
  @ `0x6b50` calls `duss_mb_create_route_table` @ `0x6bfc` and `duss_event_create_client` @
  `0x6c1c`, using `upgrade.json` V1 `upgrade_service` / `sec_upgrade` capability and live
  socket `0x1c05` confirms host `glass:5`. Tables in `libupgrade_commu_demo.so`:
  - cmd_set 0 table `0xb5c8` count `0xfb` (251): 25 non-empty entries:
    `00` `sys_event_dev_ping` @`0x6d90`/ack @`0x6da0`; `01` `sys_event_dev_ver_get`
    @`0x6ea0`/ack @`0x7030` (read-only); `07` `sys_event_enter_upgrade_mode` @`0x7150`;
    `08` `sys_event_accept_upgrade_data` @`0x72e0`; `09`
    `sys_event_transfer_upgrade_data` @`0x7470`; `0a` `sys_event_finish_upgrade_data`
    @`0x7480`; `0b` `sys_event_reboot` @`0x7610`/ack @`0x7720`; `0c`
    `sys_event_report_status` @`0x7790`; `0f` B `upgrade_compatible_upgrade_ack` @`0x78b0`;
    `2a` `upgrade_file_trans_event` @`0x79e0` / `duss_file_trans_ack_event`; `41`
    `sys_event_stop_push` @`0x6760`; `42` `sys_event_update_status` @`0x7b40`; `4f`
    `sys_common_get_cfg_file` @`0x7c80`; `81` `sys_event_register_resp` @`0x7e30`; `83`
    `upgrade_enter_upgrade_mode` @`0x7f20`; `84` `upgrade_accept_upgrade_data` @`0x8170`;
    `85` `upgrade_finish_upgrade_data` @`0x8450`; `8c`
    `upgrade_download_low_power_sleep_time` @`0x6a40`; `93` `upgrade_core_test` @`0x86d0`;
    `94` `upgrade_tools` @`0x88c0`; `96` `sys_enter_force_upgrade_status` @`0x8a60`; `98`
    B `sys_ack_force_upgrade_push` @`0x8b40`; `9c`
    `upgrade_check_device_upgrade_status` @`0x6a90`; `fa` `upgrade_event_log_control`
    @`0x8b80`.
  - cmd_set `0x0d` table `0xcd50` count 3: `02` → `sys_battery_get_dynamic_info` @`0x8b90`.
  - cmd_set `0x21` table `0xcd98` count 6: `05` → `hms_event_cb_set_subscriber` @`0x66b0`
    (flags 1).
- **Classification [STATIC]:** read-only/info: `00/00` ping, `00/01` version, `00/4f`
  `sys_common_get_cfg_file` (already live-answered from DUML `0xbc` per
  [ap-entry-surfaces.md](ap-entry-surfaces.md); returns fw XML), `00/9c` check upgrade
  status, `0d/02` battery dynamic info (probably read-only), `00/00`. State/action:
  `00/07`, `08`, `09`, `0a`, `0b`, `0f`, `41`, `42`, `81`, `83`, `84`, `85`, `8c`, `93`,
  `94` (**upgrade tools command executor** — treat as high risk), `96`, `98`, `fa`, `2a`
  file transfer, `21/05` HMS subscriber. Existing
  [update-engine-repair.md](update-engine-repair.md) records the upgrade center's
  verification chain (`dji_fw_verify` + TA anti-rollback) and root-exec caveats for
  `dji_agent`/upgrade paths; still do not drive the upgrade state machine without hazard
  authorization.

### 3.5 `dji_media_server` — host `0x1c07`

- **Client setup [STATIC]:** `media_service_start_event` @ `0x175a0` creates route table
  `media_service` / `media_server` (`0x17fb4/0x17fb8`, `0x17fc4`), then
  `duss_event_create_client` @ `0x18020` (host `glass:7` = `0x1c07`). The table arrays are
  built at runtime in `.bss` at the addresses below (initial zero loop at
  `0x17614`–`0x177ac`, descriptor stores from `0x177b0` onward); counts are the `S[]`
  values passed in the sizes array. `0x300e8` table entries `cid 0..4` are null slots and
  are omitted; only non-empty handlers are listed.
- **Decoded handler map (runtime-built static tables) [STATIC]:**

| cmd_set | Table / count | cid → handler |
|---|---|---|
| `0x00` | `0x27b98` / 234 | `00`→`dev_ping_cb` @`0x18100`; `01`→`get_version_cb` @`0x18140`; `2a`→`action_general_file_transfer_req` @`0x18820`; `70`→`on_event_datashare_receive` @`0x181b0`; `71`→`on_event_datashare_release` @`0x18250`; `87`→`on_event_device_negotiate` @`0x182f0`; `e9`→`on_event_notify_recorder` @`0x18720` |
| `0x02` | `0x29188` / 226 | `04`→`on_event_USB_connect` @`0x18960`; `4c`→`on_event_set_wl_global_resolution` @`0x18ac0`; `4d`→`on_event_get_wl_global_resolution` @`0x18d90`; `8e`→`on_event_camera_tlv` @`0x18f60`; `e1`→`on_event_set_mode_profile` @`0x19410` |
| `0x04` | `0x2a6b8` / 226 | `27`→`on_event_gimbal_push_info` @`0x197e0`; `2f`→`on_event_receive_focus_cmd` @`0x196c0` |
| `0x08` | `0x2bbe8` / 122 | `41`→`on_event_report_decode_ability` @`0x198c0`; `42`→`on_event_report_decode_fps_ability` @`0x19b30`; `43`→`on_event_debug_set_auto_fps_state` @`0x19ed0`; `44`→`on_event_dm368_set_debug_action` @`0x1a050`; `65`→`on_event_dm368_sub_liveview_status` @`0x1a1c0`; `67`→`on_event_dm368_sub_heartbeat` @`0x1a400`; `68`→`on_event_dm368_req_sdr_liveview` @`0x1a5a0`; `69`→`on_event_dm368_set_liveview_param` @`0x1a950`; `72`→`on_event_dm368_set_codec_param` @`0x1acc0`; `78`→`on_event_dm368_start_live_streaming` @`0x1b010` |
| `0x09` | `0x2c758` / 254 | `4e`→`on_event_hdvt_set_sdr_liveview_mode` @`0x1b480`; `76`→`on_event_hdvt_mac_param_config` @`0x1b610`; `a3`→`on_event_hdvt_set_sdr_broadcast_config` @`0x1b9a0`; `f0`→`on_event_hdvt_liveview_dump_config` @`0x1bbb0`; `fd`→`on_event_hdvt_get_gnd_ability` @`0x1be60` |
| `0x0a` | `0x2df28` / 241 | `f0`→`on_event_vision_glass_atti_quat_msg` @`0x1c110` |
| `0x15` | `0x2f5c0` / 51 | `31`→`on_event_glass_attitude_set` @`0x1c220`; `32`→`on_event_glass_attitude_msg` @`0x1c4d0` |
| `0x19` | `0x2fa88` / 68 | `43`→`on_event_extend_push_info` @`0x1c5e0` |
| `0x22` | `0x300e8` / 39 | `26`→`on_event_notify_recorder` @`0x18720` |
| `0x50` | `0x30490` / 6 | `05`→`on_event_get_audio_remux_state` @`0x1c730` |

- **Notes:** no `duss_event_register_dynamic_command` imports; all handlers are in these
  runtime tables. Read-only/info candidates: `00/01` version, `02/4d` get WLAN global
  resolution, `09/fd` get ground ability, `50/05` get audio remux state. Action/video
  state: `02/04` USB connect, `02/4c` set resolution, `02/e1` set mode profile, `04/27/2f`
  gimbal/focus, `08/41..78` decode/liveview/streaming, `09/4e/76/a3/f0`, `15/31/32`,
  `19/43`, `00/2a` file transfer (disabled unless enabled? handler exists in media server,
  not the `dji_sec` file-transfer gate). Payload structures not reversed in this pass.

### 3.6 `dji_arhome` — host `0x1c06`

- **Client setup [STATIC]:** `ar_event_start` @ `0x25090` → route table
  `ar_home_service` / `ar_home` (`0x250f0/0x250f4`), `duss_event_create_client` @
  `0x25224`, host `glass:6` = `0x1c06`.
- **Static tables [STATIC]:**

| cmd_set | Table / count | cid → handler A / B |
|---|---|---|
| `0x01` | `0x4bbb8` / 3 | `02`→`special_remote_control_handler` @`0x259e0` |
| `0x15` | `0x4d808` / 83 | `51`→`gls_subscribe_ar_marker_attribute_handler` @`0x27520`; `52`→B `gls_push_ar_marker_attribute_ack` @`0x275d0` |
| `0x22` | `0x4ce30` / 105 | `68`→`fc2_ar_data_push_handler` @`0x270c0` |
| `0x23` | `0x4bc00` / 178 | `b0`→`tf_tree_push_handler` @`0x259f0`; `b1`→`markers_push_handler` @`0x25cb0` |
| `0x53` | `0x4ccb0` / 16 | `02`→B `ar_home_handle_ack` @`0x26110`; `03`→`ui_cursor_info_cmd_handler` @`0x26120`; `04`→`ui_ew_platform_cmd_handler` @`0x26280` / B `ar_home_request_event_ack` @`0x26670`; `05`→B `ui_get_ew_platform_online_state_ack` @`0x267d0`; `06`→`ui_ar_home_ar_configure_handler` @`0x26990`; `07`→`xr_action_req_handler` @`0x26b00` / B `xr_action_ack` @`0x26cb0`; `0f`→`ui_ar_home_func_switch_handler` @`0x26e10` |

- **Classification:** mostly AR/UI/XR event and action handlers; no direct file/exec
  handler found in the decoded names, but `0x53/06` (AR configure), `0x53/07` (XR action),
  `0x53/0f` (function switch), `0x01/02` (remote control) are state/action handlers and
  their payloads are unmapped. Only ping (`00/00`, framework built-in) is unquestionably
  safe before payload review.

### 3.7 `dji_config_store` — host `0x1704`

- **Client setup [STATIC]:** `dcs_ipc_start_event_client` @ `0x16c00` calls route table
  `dcs_service` / `dcs_local` (`0x16ee4/0x16ee8`, `0x16ef8`), then `duss_event_create_client`
  @ `0x17108` (host `misc:4` = `0x1704`). It passes **the same 256-entry table `0x43e98`
  for every cmd_set 0..238 with size `0x100`**. That table is `.bss` and is initialized in
  `dcs_ipc_init` @ `0x15a00` so every entry gets A=`commonReqHandler` @`0x15bb0` and
  B=`commonAckHandler` @`0x15d90`.
- **Dispatch behavior [STATIC]:** `commonReqHandler` looks up the full 32-bit `msg_id` in
  a `std::map` at `0x43e80` (keyed by `(cmd_set<<16)|cmd_id`). If found, it tail-calls the
  registered handler pointer (`blr x8` at `0x15d50`) with `(client, msg, user_data)`. If
  not found, it logs `cmd handler was not register, msg_id: %u` and returns without a
  DUSS response (no `resp_err` call), so unknown commands appear as a timeout at the
  requester rather than the framework `0xe0`.
- **Registered map entries [STATIC]:** from `dcs_ipc_init` + table `0x423f8` (stride
  `0x18`: u8 cmd_set, u8 cmd_id, handler ptr, ack ptr):

| Key (cs/cid) | Handler A / B | Class |
|---|---|---|
| `00/00` | `bb_dev_ping` @`0x16260` | read-only ping |
| `00/0e` | `cmd_heartbeat_handler` @`0x16280` | heartbeat |
| `00/92` | `fc_param_cmd_handler` @`0x17b60` | param command (payload unmapped) |
| `00/2a` | `duss_file_trans_event` / `duss_file_trans_ack_event` | **file transfer** |
| `50/10` | `sys_export_import_handler` @`0x19390` / `sys_export_import_ack_event` @`0x197a0` | **parameter import/export (file I/O)** |
| `50/20` | `embeded_pm_subcmd_handler` @`0x2ecf0` | embedded PM subcommand |
| `03/e0` | `ask_table_handler` @`0x2d0f0` / B `router_ask_param_module_table_ack` @`0x2cce0` | read parameter table (payload unmapped) |
| `03/e1` | — / B `router_ask_param_cfg_by_index_ack` @`0x2bdf0` | ack only |
| `03/f7` | `get_cfg_item_info_by_hash_func` @`0x2d7d0` | read param metadata |
| `03/fc` | `router_req_fix_send_handler` @`0x2eea0` / B `..._ack` @`0x2f600` | remote request/fix-send |
| `03/fb` | `router_recv_fix_send_handler` @`0x2f950` | receive/fix-send (write path) |
| `03/f9` | `write_param_by_hash_handler` @`0x2ffc0` (stub? 4-byte function) | **write param** |
| `03/f8` | `read_param_by_hash_handler` @`0x30d20` | read param |
| `03/fa` | `reset_param_by_hash_handler` @`0x30d30` | **reset param** |
| `03/f3` | `reset_all_param_handler` @`0x30d40` | **reset all params** |

  Other static-table entries all resolve to `commonReqHandler`/`commonAckHandler`, i.e.
  they are only generic map lookups and return no response when unregistered. Payload
  layouts for the registered handlers were not reversed here; treat `50/10`, `00/2a`,
  `03/f9/fb/f3/fa` as state/file hazards, and `03/e0/f7/f8` as likely read-only only after
  payload validation. Existing
  [n3-explore-permaroot-writepaths.md](n3-explore-permaroot-writepaths.md) notes DCS import
  tar traversal is not host-controlled on the bus.

### 3.8 `dji_charger` — host `0x0500`

- **Client setup [STATIC]:** `main` @ `0x3a30` → route table `charger_service` /
  `charger_local` (`0x3ba0/0x3ba4`, `0x3bb4`), `duss_event_create_client` @ `0x3ca0`,
  host `cboard:0` = `0x0500`.
- **Static tables:** cmd_set 0 table `0x9158` count 1: `00` → `bb_dev_ping` @`0x4480`;
  cmd_set `0x0d` table `0x9170` count 27: `02`→`dynamic_info_handler` @`0x4530`, `1a`→
  `gui_info_handler` @`0x4600`.
- **Dynamic table:** `register_duss_event_cb` @`0x5750` iterates a 96-entry (`0xc00/0x20`)
  table at `0x93f8` (entry layout: descriptor `0x18` bytes, then u16 cmd_set @`+0x18`, u16
  cmd_id @`+0x1a`; trailing entries are `init_dummy` initcall placeholders):
  - cmd_set `0x06` cid `0x3a` → `sys_req_callback` @`0x57a0`
  - cmd_set `0x00` cid `0x44` → `bat_temp_callback` @`0x5950`
  - cmd_set `0x0d` cid `0x41` → `set_sysmode_callback` @`0x5ad0`
- **Classification:** `00/00` ping is safe; `0d/02` and `0d/1a` names suggest info/status
  handlers but payloads/effects are unmapped; `06/3a`, `00/44`, `0d/41` are
  request/temperature/sysmode callbacks and should be treated as state-changing until
  reversed.

### 3.9 `dji_gfsk_agent` — host `0x0e03`

- **Client setup [STATIC]:** `gfsk_event_start` @ `0x12900` → route table
  `gfsk_agent_service` / `gfsk` (`0x12960/0x12964`), `duss_event_create_client_more_config`
  @ `0x12a8c`, host `vt_gnd:3` = `0x0e03` (also `gfsk_agent_cfg.json` `host_id=0x0e03`
  **[LIVE config read]**).
- **Decoded tables [STATIC]:** cmd_set 0 table `0x262a8` count 89: `00/01`→
  `gfsk_dev_rf_get_version` @`0x12f30` (read-only); `00/07`→`gfsk_dev_rf_fw_entry`
  @`0x133b0`; `00/08`→`gfsk_dev_rf_fw_start` @`0x13810`; `00/09`→
  `gfsk_dev_rf_fw_transmit` @`0x138a0`; `00/0a`→`gfsk_dev_rf_fw_finish` @`0x13930`;
  `00/0b`→`gfsk_dev_rf_dev_reboot` @`0x139c0`; `00/0c`→`gfsk_dev_rf_dev_status`
  @`0x13a50` (read-only status); `00/41`→`gfsk_dev_rf_update_control` @`0x13ae0`;
  `00/51`→B `gfsk_link_mgr_query_peer_rc_ack` @`0x1b1d0`; `00/58`→
  `gfsk_dev_time_sync` @`0x184b0` / ack @`0x18730`.
  - cmd_set `0x06` `0x27e50` count 141: `2f`→`gfsk_dev_remote_ctrl_proc` @`0x16f40`;
    `8c`→B `gfsk_dev_rpt_work_stage_rsp` @`0x179e0`.
  - cmd_set `0x07` `0x26e00` count 174: `19`→B `gfsk_dev_mgr_get_country_code_ack`
    @`0x17cf0`; `ad`→`gfsk_ci_test_entry` @`0x20940` (**test entry**).
  - cmd_set `0x09` `0x29230` count 119: `76`→`gfsk_get_ham_state` @`0x18990`.
  - cmd_set `0x21` `0x291a0` count 6: `05`→`gfsk_hms_set_subscriber` @`0x1bad0`.
  - cmd_set `0x50` `0x28b88` count 65: `40`→`gfsk_factory_test_entry` @`0x21b60`
    (**factory test**).
  - cmd_set `0x51` `0x26b00` count 32: `1d`→`gfsk_dev_wlm_pwr_ctrl_set` @`0x18070`;
    `1f`→`gfsk_dev_wlm_rm_ctrl_set` @`0x17ac0`.
- **Hazards:** firmware loader/update `00/07..0a/41/0b`; factory/CI test `07/ad`, `50/40`;
  remote control `06/2f`; WLM power/RM control `51/1d/1f`; time sync `00/58`. Safe
  read-only candidates: `00/00` ping, `00/01` RF version, `00/0c` RF status, `09/76` HAM
  state (verify payload first).

### 3.10 `dji_sdrs_agent` — host `0x0e04`

- **Client setup [STATIC]:** `sa_event_start` @ `0x306d0` → route table
  `sdrs_agent_service` / `sdrs_agent` (`0x3077c/0x30780`), `duss_event_create_client` @
  `0x30868`, host `vt_gnd:4` = `0x0e04` (`wlm_cfg.json` also names `sdrs_agent_host_id
  0x0e04`).
- **Decoded tables [STATIC]:** cmd_set 0 `0x5aba0` count 256: `00` `sa_event_ping`
  @`0x30a50` (read-only); `01` `sa_event_get_device_version` @`0x30a60` (read-only); `0b`
  `sa_event_sysreboot` @`0x30f20` (**reboot**); `0e`
  `device_heartbeat_handle`/`device_heartbeat_ack`; `1f` `sa_event_get_file_data_resp`
  @`0x30300`; `23` `sa_event_file_recv_req` @`0x31180` (**file receive**); `2a`
  `sa_event_amt_nvram_rw` @`0x315d0` (**NVRAM read/write**); `41`
  `sa_event_multi_type_update_ctrl` @`0x3c8f0`; `ff`
  `sa_event_common_query_device_info` @`0x31990` (read-only).
  - cmd_set `0x06` `0x5c3a0` count 132: `76` `sa_event_multi_type_req` @`0x3a960`;
    `79` `sa_event_multi_type_get_fw_info` @`0x3bb80` (read-only fw info); `81`
    `sa_event_multi_type_switch_fw` @`0x3bde0` (**firmware switch**); `83`
    `sa_event_multi_type_switch_fw_from_cp` @`0x3c3a0`.
  - cmd_set `0x07` `0x5d000` count 49: `30` `sa_event_set_wireless_country_code`
    @`0x37670` (flags 1; **regulatory state**).
  - cmd_set `0x09` `0x5d768` count 86: `55` `sa_event_autotest` @`0x31bf0` (flags 1; test).
  - cmd_set `0x51` `0x5d498` count 30: `1d` `sa_event_wlm_pwr_ctrl_set` @`0x2fd50`
    (WLM power control).
- `duss_register_cmd` @ `0x4f8c0` exists with dynamic-command sites `0x4f928`/`0x4f954` but
  has **no direct callers** in `dji_sdrs_agent` (likely dead/indirect); no other
  `duss_event_register_dynamic_command` imports besides the helper.
- **Hazards:** `00/0b` reboot, `00/23` file receive, `00/2a` NVRAM, `00/41` multi-type
  update, `06/76/81/83` firmware switching, `07/30` country code, `09/55` autotest,
  `51/1d` power control. Safe read-only: `00/00` ping, `00/01` version, `00/ff` query
  device info, `06/79` get fw info (payload may be trivial; verify first).

### 3.11 `dji_wlm` — host `0x0e07`

- **Client setup [STATIC]:** `wlm_et_cb_start` @ `0xf49c0` → route table
  `wl_manager_service` / `wl_manager` (`0xf4a60/0xf4a64`, create @ `0xf4a78`),
  `duss_event_create_client_more_config` @ `0xf4c8c`, host `vt_gnd:7` = `0x0e07`
  (`wlm_cfg.json` `local_wlm_host_id=0x0e07` **[LIVE config read]**).
- **Static tables [STATIC]** (handlers are in `.data`; counts from stack sizes array):

| cmd_set | Table / count | cid → handler A / B |
|---|---|---|
| `0x00` | `0x174fb8` / 256 | `44`→`wlm_et_cb_common_entry_power_mgr_cmd` @`0xf2600` / B `wlm_et_cb_power_ack_process` @`0xf5e10`; `b0`→`wlm_et_cb_common_entry_sysmode_scene` @`0xf2b10`; `ff`→`wlm_query_device_info` @`0xf5ec0` (read-only) |
| `0x01` | `0x178f48` / 2 | `01`→`wlm_recv_i_frame_update_shmem` @`0xecf50` |
| `0x03` | `0x178f78` / 69 | `43`→`wlm_et_cb_common_entry_fc_push_osd` @`0xf19b0`; `44`→`wlm_et_cb_common_entry_fc_push_osd_home` @`0xf2050` |
| `0x06` | `0x17a3d0` / 141 | `8c`→`wlm_rm_recv_app_work_stage` @`0x132770` |
| `0x08` | `0x176f68` / 103 | `66`→`wlm_recv_liveview_status` @`0x8b990` |
| `0x09` | `0x177910` / 237 | `39`→B `wlm_hdvt_set_config_ack` @`0x13c8e0`; `44`→`wlm_recv_sdr_role_revert` @`0xeb8b0`; `62`→`wlm_rm_recv_hdvt_misc_info_sync` @`0x1348e0`; `75`→`wlm_update_local_sig_bar` @`0xfe1d0`; `84`→`wlm_get_hdvt_bindinfo` @`0xec140`; `85`→`wlm_get_hdvt_peer_bindinfo_rpt` @`0xef3a0`; `93`→`wlm_mission_type_info` @`0x8e820`; `a0`→B `wlm_gnd_update_ssfn_ack` @`0xa5300`; `ec`→B `wlm_hdvt_set_sdr_mode_ack` @`0x13c7c0` |
| `0x18` | `0x1795f0` / 72 | `37`→`wlm_get_lte_peer_state_info` @`0xeee80`; `3b`→`wlm_et_get_lte_rpt_track` @`0xf7470`; `47`→`wlm_recv_i_frame_for_wifi` @`0xed170` |
| `0x19` | `0x179cb0` / 68 | `43`→`wlm_recv_rmc_status` @`0x8c290` |
| `0x51` | `0x1767b8` / 82 | `01`→`wlm_process_forward_pkt` @`0x970b0`; `02`→`wlm_link_mode_sw_trigger` @`0x103190`; `03`→`wlm_link_status_report` @`0x95dc0`; `05`→B `wlm_route_switch_ack` @`0x10eb00`; `06`→`wlm_link_sw_res_sync` @`0x103ee0` / B `wlm_link_sw_res_ack` @`0x1043f0`; `07`→B `wlm_link_ctrl_ack` @`0x10bce0`; `08`→`wlm_link_sw_nego_res_proc` @`0x104790` / B `wlm_link_sw_nego_ack` @`0x104d80`; `09`→`wlm_link_switch_test` @`0x139870` / B `wlm_service_test_ack` @`0x139620`; `0a`→`wlm_link_mode_query` @`0x1051e0` (read-only); `0d`→`wlm_receive_debug_control` @`0xf60c0` (**debug control**); `0f`→`wlm_route_switch_req` @`0x1055a0` (**route switch**); `10`→`wlm_et_get_video_unsmoothy_level` @`0xf6d40` (read-only); `15`→`wlm_select_target_dev` @`0xfddb0`; `18`→`wlm_receive_video_status` @`0xfe3e0`; `19`→`wlm_modem_onoff_control` @`0x126e40` (**modem power**); `1a`→`wlm_service_mode_switch_req` @`0x1064c0`; `1b`→`wlm_power_ctrl_agt_rpt` @`0x128690`; `1d`→B `wlm_power_ctrl_set_agent_ack` @`0x127e40`; `1e`→`wlm_rm_recv_local_freq_info` @`0x133e00`; `1f`→B `wlm_rm_recv_local_freq_info_ack` @`0x1343e0`; `20`→`wlm_receive_product_conn_sta` @`0xfe790`; `21`→`wlm_test_callback` @`0x136840` / B `wlm_test_callback_ack` @`0x138350`; `22`→`wlm_bind_status_changed` @`0xea730`; `23`→`wlm_query_status` @`0x137810` (read-only); `24`→B `wlm_agent_test_ack` @`0x13ca00`; `27`→`wlm_rtt_stat_anls` @`0x16b7e0`; `29`→`wlm_et_cb_tlv_process_agent_report` @`0x95180`; `2a`→`wlm_et_cb_common_entry_special_link_rpt` @`0xf1420`; `2c`→`wlm_agt_mgr_bw_attach` @`0x8f020`; `34`→`wlm_dev_mid_neigh_info_req` @`0xd6450`; `41`→`wlm_ability_nego_req` @`0x161a30` / B ack @`0x161d60`; `42`→`wlm_ability_nego_result_req` @`0x1613d0` / B ack @`0x161700`; `51`→`wlm_et_cb_process_v3_forward` @`0xf61d0` |
| `0xee` | `0x17a310` / 8 | `07`→`wlm_recv_app_run_background` @`0x127960` |

- **Dynamic table registration:** after create, `wlm_et_cb_start` registers a second
  command table for **cmd_set `0x51`** via `duss_event_register_dynamic_command_table`
  (`0xf4d5c`, `0xf4dfc`) from stack arrays at `sp+0x8e8/sp+0x1064` (index 81). Table
  `0x17b108` count 52 **[STATIC]**: `31`→`wlm_dev_list_sync_req` @`0xc1220` / B
  `wlm_dev_list_sync_ack` @`0xc1ed0`; `32`→`wlm_dev_state_sync_req` @`0xc3ab0` / B
  `wlm_dev_state_sync_ack` @`0xc46b0`; `33`→`wlm_dev_route_sync_req` @`0xd3a50` / B
  `wlm_dev_route_sync_ack` @`0xd3fa0`. A config-dependent variant registers either
  `0x17b5e8` count 54 (`30`→`wlm_dev_mid_sync_req` @`0xc8320` / B `wlm_dev_mid_sync_ack`
  @`0xc99a0`) or `0x17bb10` count 55 (`35`→`wlm_dev_mid_config_req` @`0xdcd30` / B
  `wlm_dev_mid_config_ack` @`0xdd820`).
- **Additional dynamic handler:** `wlm_event_register_dynamic_command` @ `0xf3970` is
  called from `wlm_et_cb_start` @ `0x14397c` with cmd_set/cmd_id read from config object
  fields `+52/+54` and handler `wlm_dmb_inject_msg_cb` @ `0x143f30`; the configured keys
  are not fixed in the binary (`wlm_cfg.json` driven).
- **Hazards:** `51/02/06/08/09/0f` link/route switching, `51/0d` debug control, `51/15`
  select target, `51/19` modem on/off, `51/1a` service-mode switch, `51/21` test callback,
  `51/41/42` ability negotiation, `00/44/b0` power/sysmode, `01/01` shmem update,
  `15/18` etc. Safe read-only candidates: `00/ff` query device info, `51/0a` link-mode
  query, `51/23` query status, `51/10` get video unsmoothy level, perhaps `09/84/85`
  get-bindinfo queries (verify payload first).

### 3.12 `dji_agent` — host `0x1c03` (configured; socket not observed)

- **Client setup [STATIC]:** `dji_agent` `main` → `agent_internal_event_start` @ `0x5370`
  calls `duss_mb_create_route_table` @ `0x5444` with strings `upgrade_agent_service` and
  **`dji_internal`** (`0x1766`, `0x2211`), then `duss_event_create_client` @ `0x54ac`.
  **`dji_internal` is absent as an `mb_route_table` in `/system/etc/dji.json`** (only a
  `configuration/sub_devices/dji_internal` entry elsewhere; `upgrade_agent_service` has
  `pango_upgrade`). Consistent with `0x1c03` socket absence **[HYPOTHESIS: create_route_table
  fails and `dji_agent` exits/asserts]**; strings in the binary include "Can't find
  dji_internal from sub devices" and "Assertion Comment: duss_mb_create_route_table error".
- **Static table [STATIC]:** cmd_set 0 table `0xb718` count `0x43` (67): `00`→
  `agent_event_dev_ping` @`0x6e30`; `01`→`agent_event_dev_ver_get` @`0x6e40` (read-only);
  `07`→`agent_event_enter_upgrade_mode` @`0x6f70`; `08`→`agent_event_accept_upgrade_data`
  @`0x72b0`; `09`→`agent_event_transfer_upgrade_data` @`0x7810`; `0a`→
  `agent_event_finish_upgrade_data` @`0x7e60`; `0b`→`agent_event_reboot` @`0x8c00`;
  `0c`→`agent_event_report_status` @`0x8d60`; `42`→`agent_event_update_status` @`0x8ea0`.
- **Hazard:** `07..0c` upgrade state machine writes received package/script and is flagged
  as a root-exec sink path in [n3-permaroot-hunt.md](n3-permaroot-hunt.md) §2 (agent
  writes `/data/upgrade/temp.zip`, `busybox tar -xvf`, runs `upgrade.sh`). Only ping/version
  would be safe if the socket ever appears.

### 3.13 `dji_glasses` — host `0x1c00`

- **Owner/config [LIVE/STATIC]:** `glass_service` / `gls_sdr`, `glass:0` = `0x1c00`;
  `/system/bin/dji_glasses -g -f`, `dji.glasses_service=1`; socket observed.
- **Handler table:** `dji_glasses`'s dynamic symbol table and strings contain no
  `duss_event_create_client`/`duss_event_register_dynamic_command`/`duss_mb_create_route_table`
  imports (only `duss_hal_*`, `duss_log_*`, `duss_osal_*`, `duss_sketch_*`); the DUSS client
  is therefore created inside one of its linked DJI libraries (`libduml_media.so`,
  `libew_gls.so`, `libapp_util.so`, `libdji_sec.so`, …) not analyzed here. **Handler table
  unmapped**; only framework built-ins (`00/00` ping echo, `00/89` shell, etc.) are
  guaranteed. Existing protocol notes [duml-and-duss.md](../protocol/duml-and-duss.md) §4
  mention the 52-node GUI accessibility tree via DUML `cmd_set 0x53` (not a DUSS handler
  map).

### 3.14 Other configured clients (brief)

- **`dji_network` (`0x1b00` wms_local, `0x1b01` sw_monitor):** `/tmp/zv900/dji_network`
  imports `duss_event_create_client_more_config` and `duss_mb_create_route_table`; service
  `dji.network_service=0`, sockets absent in snapshot; handler table not decoded.
- **`dji_media_player` (`0x1e03`):** init rc service `/system/bin/dji_media_player`,
  `dji.media_player=1`, but no local socket observed in the snapshot; configured
  `media_player` table host `test:3`; handler table unmapped.
- **`dji_disp_auto_test` (`0x1e06`), `test` diag (`0x1e07`, `0x1e08`), camera hosts:** configured
  route identities only in this pass; no local sockets observed. `dji_sys` independently
  serves a `cmd_set 0x59` diag protocol on `0x1c01` (table above).
- **`dji_lte` (`0x0e06`):** configured in `dji.json`, `dji.lte_service=1`, but no
  `/system/bin/dji_lte` on device (live `ls`) and no socket; unmapped.

---

## 4. Consolidated hazard index (beyond `dji_sec`)

Treat the following as **do-not-probe** without hazard entry, static payload/effect map, and
operator authorization. `route_control`, framework `00/8f`, `51/05`, and `00/89` route
switches are also known USB/adb hazards (see [n3-operational-hazards.md](n3-operational-hazards.md)).

| Peer (host) | High-risk IDs / handlers | Effect class |
|---|---|---|
| `dji_sys` `0x1c01` | `00/0b` reboot; `00/de` device_reset; `00/44` sysmode/power; `00/4a` set date; `00/5a` sound; `00/5b` ftpd; `00/95` storage; `00/9a` crash counter; `00/b4` actions; `00/2a` file transfer; `54/10..12` SWARM file writes; **`54/30` md-upgrade control**; `59/01/04/05` diag mode/execute/terminate; `04/05/08/30` gimbal calibration; `55/a6` broadcast | state / file / root-exec chain |
| `dji_blackbox` `0x1d02` | `00/0b` reboot; `00/44` sysmode; `00/4a` set date; `00/df` log space; `00/e7..f0` log file/export/record; `19/31/35`, `21/06/40`, `ee/05` log/HMS/tag/privacy; `2a` file transfer | state / log files / export |
| `dji_amt` `0x1c02` | `00/32` activation; `00/36` security subcmds (2 OTP/lock, 3 antirollback, 4 cert/TA, 6 OTP lock); `00/44` factory mode; `00/50` set serial; `00/e0/e1/e2` secure debug; `00/f4..f8` task/script runner; `00/23/24/25` file transfer; `00/90` audio factory test | state / OTP / activation / debug / files |
| `dji_upgrade` `0x1c05` | `00/07` enter upgrade; `08` accept data; `09` transfer data; `0a` finish data; `0b` reboot; `0f` compat ack; `41` stop push; `42` update status; `81` register resp; `83/84/85` upgrade sequence; `8c` low-power sleep; `93` core test; `94` upgrade tools; `96` force upgrade; `98` force ack; `fa` log control; `2a` file transfer; `21/05` HMS subscriber | OTA state / files / tools / reboot |
| `dji_config_store` `0x1704` | `00/2a` file transfer; `50/10` export/import; `50/20` embedded PM; `03/f9` write param; `03/fb` recv fix-send; `03/fa` reset param; `03/f3` reset all; `03/fc` req fix-send; `00/92` fc_param | config/state / file I/O |
| `dji_charger` `0x0500` | `06/3a` sys_req_callback; `00/44` bat_temp_callback; `0d/41` set_sysmode_callback; `0d/02`/`0d/1a` dynamic/gui info (payload/effect unverified) | power/sysmode/status |
| `dji_media_server` `0x1c07` | `00/2a` file transfer; `02/04` USB connect; `02/4c/e1` WL resolution/mode profile; `04/27/2f` gimbal/focus; `08/41..78` decode/liveview/streaming/params; `09/4e/76/a3/f0` SDR liveview/MAC/params/dump; `15/31/32` attitude; `19/43`; `22/26` recorder notify | video/stream state / files |
| `dji_arhome` `0x1c06` | `53/06` AR configure; `53/07` XR action; `53/0f` function switch; `01/02` remote control; `15/51` marker attribute subscription | AR/UI state |
| `dji_gfsk_agent` `0x0e03` | `00/07..0a` firmware entry/start/transmit/finish; `00/41` update control; `00/0b` reboot; `00/58` time sync; `06/2f` remote control; `07/ad` CI test; `50/40` factory test; `51/1d/1f` WLM power/RM control | RF firmware / factory / power |
| `dji_sdrs_agent` `0x0e04` | `00/0b` reboot; `00/23` file receive; `00/2a` NVRAM RW; `00/41` multi-type update; `06/76/81/83` multi-type/firmware switch; `07/30` country code; `09/55` autotest; `51/1d` WLM power | reboot / NVRAM / firmware |
| `dji_wlm` `0x0e07` | `00/44/b0` power/sysmode; `01/01` shmem update; `03/43/44` OSD; `06/8c` work stage; `08/66` liveview status; `09/44/62/75` SDR role/misc/sig; `10/...`; `51/02/06/08/09/0f` link/route switch; `51/0d` debug; `51/15` select target; `51/19` modem onoff; `51/1a` service mode; `51/1b/1d/1e/1f` power/freq; `51/21` test; `51/41/42` ability nego; `ee/07` background run | link/route/power/state |
| `dji_agent` `0x1c03` | `00/07..0c`, `00/42` upgrade state machine (root-exec sink in [n3-permaroot-hunt.md](n3-permaroot-hunt.md) §2) | OTA / root-exec |

---

## 5. Gaps and limitations

1. **`dji_glasses` `0x1c00` handler table is unmapped** — DUSS client is not in the binary's
   own imports; linked helper libraries were not analyzed. Only framework built-ins are
   guaranteed.
2. **`dji_network` (`0x1b00/0x1b01`), `dji_lte` (`0x0e06`), `dji_media_player` (`0x1e03`),
   `dji_disp_auto_test` (`0x1e06`), `diag`/`diag2` (`0x1e07/0x1e08`)** — configured but not
   observed as sockets; no handler tables recovered. `dji_media_player` binary not analyzed.
3. **Payload structures** for most handlers beyond the `dji_sec`/`dji_amt 0x36` maps are
   **not reversed** here: only command IDs, handler names and broad classes are known.
   `dji_sys` `54/10..30` payloads are documented in
   [n3-permaroot-hunt.md](n3-permaroot-hunt.md); `dji_config_store` and `dji_media_server`
   payload layouts remain open.
4. **Active platform subset of `dji_sys` dynamic registrations** (51 sites, many product
   variants: `wa233`, `wa140`, `wa141`, `wa234`, `ac103/ac202/ac203/ac205`, `e1e_wm280`,
   `hg212`, `zv900_post_init`, etc.) is not runtime-confirmed; symbols/strings for `ZV300`
   are present but `sys_platform_zv300_init` is not in the debug symbol list. Treat
   platform-specific sites as conditional.
5. **`dji_agent` route-table mismatch** (`dji_internal` vs `pango_upgrade`) is inferred from
   strings/config; the process state could not be read from `su:s0` (`ps` hides
   `dji_services`). No `0x1c03` socket was observed.
6. **Multi-hop shell pivot** (`0x1d02 → 0x0000 → 0x1c01 → …`) is a static route-table
   inference. It was not live-tested; nested asynchronous `0x8a` report routing and
   timeout behavior need static/dispatch verification.
7. **`dji_sys` `00/01` zero-descriptor dynamic entries** on several platform init paths:
   effect of a null descriptor overriding/preceding the static `sys_event_dev_ver_get` was
   not resolved. Do not assume `00/01` behavior through those paths without checking.
8. **DUML ingress filtering** for non-`00/89` command sets is in daemon code outside
   `libduml_frwk.so` and was not re-reversed here (same caveat as prior DUSS reports).
9. **`@/duss/wlm_fmsg_forward`** owner and host-id status remain unidentified.

---

## 6. Prioritized safe read-only next probes (proposed; **not executed**)

All probes below are read-only/info-only in intent. Because the task forbids sending live
messages now, these are ordered plans for a later authorized read-only session. Use the
proven `DUML 00/89` receiver `0x5D` (dji_blackbox) and
`msg_send target_machine=0x0 host_id=0x<H> ...`; capture both the `0x8a` report and device
logs. Always verify the handler's payload contract statically before sending any non-empty
payload.

**P0 — baseline reachability (zero-state, no writes):**

1. **Framework ping `00/00`** with 4-byte marker `data=0x41424344` (echoes verbatim) to
   directly routed peers from blackbox: `0x0000`, `0x1c00`, `0x1c05` (and `0x1c04` already
   proven). This is the no-side-effect reachability test; no private handlers required.
2. **Shell liveness only**: `msg_send host_id=<peer> cmd_set=0 cmd_id=0x89 data=0x<"ping"\0>`
   on `0x0000` and `0x1c00`; first verify the exact `duss_event_shell` subcommand table
   payload semantics statically (see `trackA2-duss-shell.md` §4) and avoid `route_control`,
   `msg_send`, `dump` until needed. If shell on `0x0000` answers read-only `ping`, it
   validates the pivot premise without touching any state-changing handler.

**P1 — read-only info handlers on directly reachable peers:**

3. `0x1c05` (`dji_upgrade`): `00/01` `sys_event_dev_ver_get` (version); `00/4f`
   `sys_common_get_cfg_file` (already live via DUML `0xbc`); `00/9c`
   `upgrade_check_device_upgrade_status` (read-only status; payload contract to verify
   statically first).
4. `0x1d02` (`dji_blackbox`): `00/00` framework ping; `00/51` `bb_event_get_serial_number`
   (read-only serial; verify expected payload length/header from handler disassembly);
   `00/76` event-track handler only after payload review.
5. `0x1c07` (`dji_media_server`, via pivot if P0 shell works): `00/00` ping then `00/01`
   `get_version_cb`; optionally `02/4d` get WLAN global resolution / `09/fd` get ground
   ability / `50/05` get audio remux state after verifying payload lengths and that they
   only read.
6. `0x1c06` (`dji_arhome`): `00/00` ping first; no other low-risk handler until payloads
   are reversed.
7. `0x1c00` (`dji_glasses`): `00/00` ping only; handler table unmapped.
8. `0x0000` (`whoami`): `00/00` ping then `00/01` `sys_whoami_event_cb_dev_ver_get`
   (read-only version); do **not** send `00/fa` log control.
9. `0x1c01` (`dji_sys` via pivot): `00/00`/`00/01` (version), `00/4b` get date, `00/51`
   get serial, `00/54` get temp, `00/86` check connection, `00/88` notifier inquiry,
   `00/8c` up-download status, `00/ff` query device info; `02/b2` get video fan ctrl after
   payload verification. **Never** send `00/0b`, `00/de`, `00/44`, `00/4a`, `00/5a`,
   `00/5b`, `00/95`, `00/9a`, `00/b4`, `00/2a`, `54/*`, `59/*` as read-only probes.
10. `0x1c02` (`dji_amt`): `00/01` version, `00/51` get serial; `00/36` only the T03
    documented read-only-ish subcmd 4 selector 0/certarg 1 is a candidate but writes
    `/tmp/device.der` and invokes TA cmd 24 — treat as gated, not P1. Do not send `0x36`
    other subcmds or `0xf4..f8`.
11. `0x0500` (`dji_charger`): `00/00` ping only until `0d/02`/`0d/1a` payload/effect are
    reviewed; avoid `06/3a`, `00/44`, `0d/41`.
12. `0x1704` (`dji_config_store`): `00/00` ping; `00/0e` heartbeat after checking payload;
    `03/e0`/`03/f7`/`03/f8` only after reversing the hash/table request structs. Remember
    unregistered keys return no response; do not interpret timeouts as handler absence
    without logs (logs are available in `/blackbox/system/system.log`, though DUSS logging
    level may be reduced by prior `00/fa` tests).
13. `0x0e03` (`dji_gfsk_agent`), `0x0e04` (`dji_sdrs_agent`), `0x0e07` (`dji_wlm`): first
    `00/00` ping via pivot; then only version/status/info candidates listed above
    (`gfsk 00/01`, `00/0c`, `09/76`; `sdrs 00/01`, `00/ff`, `06/79`; `wlm 00/ff`,
    `51/0a`, `51/23`, `51/10`) after static payload verification. Avoid all firmware/
    NVRAM/route/power/test handlers.

**Do not use as probes:** `00/89 route_control`, framework `00/8f`, `51/05`, repeated
`msg_send` bursts (USB/adb drop hazard), any file-transfer/export/import, reset/reboot,
upgrade mode/data, OTP/activation/debug, firmware-switch, NVRAM-write or route/link-switch
handler.

---

## 7. Appendix — artifact/reference index

- Configs: `/tmp/zv900/n3_dji.json` = live `/system/etc/dji.json` (md5
  `1ff446f38d88cd969e1aa0f25402b572`); `/tmp/zv900/upgrade.json`;
  `/tmp/zv900/live-survey/temp_0000.xml`; live read-only `gfsk_agent_cfg.json`
  (`host_id=0x0e03`) and `wlm_cfg.json` (`local_wlm_host_id=0x0e07`,
  `sdrs_agent_host_id=0x0e04`, `lte_agent_host_id=0x0e06`, `local_router_host_id=0x1c01`,
  `peer_hdvt_host_id=0x0900`, `peer_wlm_host_id=0x0907`).
- Existing local artifacts: `/tmp/zv900/{dji_sys,dji_blackbox,dji_amt,dji_charger,dji_config_store,dji_upgrade,dji_sec,dji_network,libduml_frwk.so,libduml_frwk.asm}`.
- Live read-only pulled copies (not committed): `/tmp/t02/livebins/{dji_glasses,dji_agent,dji_arhome,dji_media_server,dji_gfsk_agent,dji_sdrs_agent,dji_wlm,libupgrade_*.so}`
  plus `.asm`/`.debug.elf`/`.syms` analysis outputs.
- Framework references: built-ins table `0x272718`; `duss_event_create_dynamic_cmd_tbl`
  @`0x19dd40`; `duss_event_register_dynamic_command_table` @`0x19e9d0`; shell @`0x1a2570`;
  `msg_send_task` @`0x1a8040`; route lookup @`0xe5420`; machine table @`0x26d408`.
- Related repo findings: [n3-duss-raw-framing.md](n3-duss-raw-framing.md),
  [n3-property-gated-daemons.md](n3-property-gated-daemons.md),
  [n3-explore-duss-cert-handlers.md](n3-explore-duss-cert-handlers.md),
  [n3-explore-duss-state-audit.md](n3-explore-duss-state-audit.md),
  [n3-explore-permaroot-writepaths.md](n3-explore-permaroot-writepaths.md),
  [update-engine-repair.md](update-engine-repair.md),
  [ap-entry-surfaces.md](ap-entry-surfaces.md),
  [n3-operational-hazards.md](n3-operational-hazards.md),
  [protocol/duml-and-duss.md](../protocol/duml-and-duss.md),
  [protocol/g3-mb-route-map.md](../protocol/g3-mb-route-map.md).
