# Goggles 3 — the MB route map from `/system/etc/dji.json`, and duss_shell status

Second live G3 pass (2026-12-11, same evening as [g3-usb-duml-and-duss-shell](g3-usb-duml-and-duss-shell.md)).
Goal: find the G3 host-id map that the first pass proved must exist (every N3
address answered `status=255` on MI1). Found it — it lives as JSON on the AP.

## Where the map lives

`/system/etc/dji.json` (213 535 B) carries **19 `mb_route_table` blocks**, one
per service section (`glass_service`, `system_service`, `amt_service`, …, 
`gfsk_agent_service`). `duml_googletest` names the parser entry:
`duss_mb_create_route_table(json_path, domain, role, …)` — the service sections
of dji.json are the domains, the keys under `mb_route_table` are the roles.
`/system/etc/process.json` is only the *googletest* config (test hosts
`0x1e6x`); the production tables are in dji.json.

`duss_shell config <config_id> <target_mid> <target_host> <service> <role>`
accepted the real pairs (`glass_service/gls_sdr`, `test/diag`) and the MB
mach_id/host_id fell out of its flock path: **glass AP = machine `0x900`,
host id = `<domain_base> | role_index`** (glass `0x1c00`–`0x1c07`).

## G3 host-id domains (from the tables' peer keys)

| base | domain | hosts seen |
|---|---|---|
| `0x00` | whoami | 0x00 |
| `0x10–0x18` | camera | 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18-dummy, 0x19-dummy |
| `0x20–0x27` | mobile (app) | 0x20, 0x21, 0x25, 0x27 (variants `20v1`, `20hp`, `20v2`) |
| `0x30–0x36` | flight | 0x30, 0x35, 0x36 |
| `0x40–0x42` | gimbal | 0x40, 0x41, 0x42 |
| `0x50` | cboard | 0x50 |
| `0x60, 0x65` | **rc** | 0x60 (idx 0), 0x65 (idx 5) |
| `0x80–0x88` | ve_air | 0x80–0x84, 0x85, 0x86, 0x87, 0x88 |
| `0x90–0x97` | vt_air | 0x90, 0x95, 0x97 |
| `0xa0–0xa2` | **pc** | 0xa0, 0xa1, 0xa2 |
| `0xd1–0xd5` | ve_gnd / vt_gnd | 0xd1, 0xd4, 0xd5 |
| `0xe0–0xe7` | vt_gnd | 0xe0, 0xe1, 0xe3, 0xe4, 0xe6, 0xe7 |
| `0xf0–0xf3` | s_to_p_air | 0xf0, 0xf2, 0xf3 |
| `0x110–0x117` | mvision | 0x110, 0x113, 0x116, 0x117 |
| `0x120–0x124` | bvision | 0x120, 0x121, 0x124 |
| `0x170, 0x174` | misc | 0x170, 0x174 |
| `0x192` | imu | 0x192 |
| `0x1b0–0x1b1` | wifi_gnd | 0x1b0, 0x1b1 |
| `0x1c0–0x1c7` | **glass (AP)** | 0x1c0–0x1c6 (+ `1c1v2`, `1c7`) |
| `0x1d0–0x1d7` | blackbox | 0x1d0, 0x1d2, 0x1d7 |
| `0x1e0–0x1ea` | test | 0x1e0–0x1e4, 0x1e6–0x1ea |

This replaces the N3 map (`glass 0x1c`, `sys 0x3c`, `hdvt_gnd 0x0e`, `sdrs 0x8e`,
`wlm 0xee`) — the G3 widened every id to `<domain_base>|<role_index>`.

## Service → role → self-host (who is who)

| service (dji.json key) | role | self host |
|---|---|---|
| glass_service | gls_sdr | 0x1c00 |
| system_service | system | 0x1c01 |
| amt_service | AMT | 0x1c02 |
| upgrade_agent_service | pango_upgrade | 0x1c03 |
| sec_service | SEC | 0x1c04 |
| upgrade_service | sec_upgrade | 0x1c05 |
| ar_home_service | ar_home | 0x1c06 |
| media_service | media_server | 0x1c07 |
| camera_service | camera / body_cpu / disp_vtx_fsm / imu_data / camera_wl / disp_lcdc0_vtx_fsm / liveview_observer / vision_observer / rcam / camera_test / rcam_tld | camera idx 0/4/5/6/7/3/64/65/66/67/68 |
| wl_manager_service | wl_manager | vt_gnd idx 7 |
| sdrs_agent_service | sdrs_agent | vt_gnd idx 4 |
| gfsk_agent_service | gfsk | vt_gnd idx 3 |
| lte_service | lte | vt_gnd idx 6 |
| network_service | wms_local / sw_monitor | wifi_gnd idx 0/1 |
| blackbox_service | blackbox_local | blackbox idx 2 |
| charger_service | charger_local | cboard idx 0 |
| dcs_service | dcs_local | misc idx 4 |
| test | diag / diag2 / disp_auto_test / media_player | test idx 7/8/6/3 |

**The RC is MB host `0x60`** (plus `0x65`). It appears as a peer in `AMT`,
`sec_upgrade`, `sdrs_agent`, `diag`, and `gls_sdr` tables — on the goggles the
RC-N3/Motion 3 traffic surfaces as MB messages to/from host `0x60`, one DUML
hop away from `vt_gnd` (sdrs/gfsk/wl_manager).

## duss_shell: two of three locks opened — and the third root-caused

1. **Route table / service-role check — OPEN.** Real pairs from the map pass
   `duss_mb_create_route_table` (`test/diag` → self host `0x1e07` confirmed in
   its flock path). Arbitrary pairs fail `-1001` at table creation.
2. **`/tmp` write hardening — OPEN via LD_PRELOAD.** The G3 kernel refuses the
   su domain every write to `/tmp` (touch, mount-over, `setenforce 0` — all
   denied; a DJI-custom LSM, everything still reports `u:r:su:s0`). 
   `tools/controllers/flock_redirect.c` is a syscall-only LD_PRELOAD stub
   (bionic-trap rule: no stdio/pthread/dirent) rewriting `/tmp/…` → 
   `/data/local/tmp/…`; built with the NDK in `opendji-mods-builder`:
   ```sh
   docker run --rm -v "$PWD":/src -w /src opendji-mods-builder \
     aarch64-linux-android28-clang -O2 -Wall -fPIC -shared \
     -o flock_redirect.so flock_redirect.c
   adb push flock_redirect.so /data/local/tmp/
   LD_PRELOAD=/data/local/tmp/flock_redirect.so duss_shell …
   ```
   With it, `lock_client`/`unlock_client` succeed — no more Permission denied.
3. **`rmlsync` channel attr — ROOT-CAUSED, fix pending.** The chain, reversed
   in `libduml_frwk.so` (r2, pulled copy):
   - `duss_event_create_client` → `duss_event_module_link_info_push_*` →
     `duss_mb_channel_get_rmlsync_channel` (`0x87268`) → returns `-1001`
     ("channel attr has not been inited yet") because the channel-attr global
     is only filled by `duss_mb_load_channel_attr` (`0x845d8`, a.k.a.
     `duss_mb_load_firewall_filter` in its log context), called from
     `duss_sketch_initialize`.
   - The loader reads **`/data/duml_filter/duml_filter.cfg`** — which does
     **not exist** on this G3. No binary under `/system`/`/vendor` references
     the path; it is runtime-provisioned (factory/engpc or another machine).
   - Format (from the disassembly): 20-byte header with **u16 body length at
     offset `0x12`**, then the body: **u32 CRC32** (via `duss_dv_gen_crc32`)
     stored at body[0] over `body[4..body_len]`, followed by records parsed
     into **426-byte (`0x1aa`) entries**; a group count at `body[0]`... 
     reads overlap the CRC word, so the generator constrains the CRC's low
     byte — the exact layout needs the rest of the 10 KB function reversed
     before anything is written.
   - **Do not blind-write this file**: real services read the same path at
     boot, and a malformed filter could break MB attr loading for them.
     Safe validation loop: craft the file, then run `duml_googletest` — its
     own `duss_sketch_initialize` prints the same rmlsync warning today, so
     the warning disappearing proves the file well-formed *before* the next
   - Corroboration: `duml_googletest` (run live with the flock stub) prints
     the identical `rmlsync` warning and still reports `duss_sketch_initialize
     successfully!` — the attr load is tolerated at sketch level; only the
     event client (what duss_shell needs) hard-fails on it.

## Host-side MI1 still rejected — interpretation update

`get_version` from source `0xa0`/`0xa1` to all glass roles still answers
`status=255`. Combined with the map: the MB's 16-bit host ids do **not** pass
through the 8-bit DUML v1 header directly — the USB pipe is fronted by
something (duss `pc` client stack) that owns its own framing/ids, or the wire
ids are the low bytes with a machine byte elsewhere. Capturing *real* pc↔glass
traffic over MI1 (passive listen while a DJI PC tool talks to the goggles)
would give the true wire format; that needs a passive listener run, not more
guessing.
