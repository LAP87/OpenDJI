# Property-Gated Root Daemons & the `libdji_secure.so` Attack Surface (N3/e3t, pigeon/G2)

**Status:** ✅ **live-verified on hardware** (N3 `e3t_zv300`, fw `01.00.0900`, 2026-12-19, adb root
shell `u:r:su:s0`) for the §0 results only — the `dji.sec_service` toggle and its DUSS socket side
effect, the `ctl.start` rc=0 return, the baseline property survey, read-only `devmem` probes, I2C
enumeration · ⚠️ **static RE** for §1–§5 (service/property tables, sepolicy rules, `sec_cmd_*`
handler map, symbol counts, `upgrade.json` contents, §4 register-write table). The §4 `e3t`
"no-op" row is static dispatch analysis, corroborated live only by the §0 `devmem` Bus-error reads.

**Device / method:** N3 connected to Orange Pi 5 lab host. Live tests from the adb root shell
(`setprop`, `/proc/net/unix` snapshots, `busybox devmem` reads, I2C enumeration); static RE of
`/system/etc/init/*.rc`, `/system/etc/selinux/plat_property_contexts`,
`/system/etc/selinux/plat_sepolicy.cil`, `/system/etc/upgrade.json`, `/system/bin/dji_sec`,
`/system/bin/dji_amt`, `/system/bin/dji_upgrade`, `/system/lib64/libdji_secure.so`,
`/system/lib64/libduml_frwk.so`, `/system/lib64/libduml_fastrtps.so` (extracted with
`debugfs dump` from the archived `zv300-0900` images). Companion findings:
[n3-tee-amt-ta.md](n3-tee-amt-ta.md), [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md).

---

## 0. LIVE RESULTS (2026-12-19)

- **`setprop dji.sec_service 1` from the adb root shell works** (rc=0, property reads back 1) —
  exactly as the shipped sepolicy predicts (`su` may set `system_prop`).
- **The property genuinely starts/stops the daemon**: snapshotting `/proc/net/unix` across a
  0→1→0 toggle shows the abstract DUSS socket **`@/duss/mb/0x1c04` appearing on 0→1 and disappearing
  on 1→0** — i.e. `dji_sec` (re)registers its message-bus endpoint, matching
  `upgrade.json`'s `secure_access_peer: "0x1c04"`. (Process listing cannot confirm this directly:
  `ps` from the `su` domain does not show `dji_services` processes — the RCE-spawned supplicant
  and the known-running `dji_blackbox` are likewise invisible. **Indirect evidence / inference:**
  this is *consistent with* `ps` being domain-restricted from the `su` domain, but it does not
  directly prove the restriction or its mechanism; the direct evidence is the socket
  appearing/disappearing across the toggle.)
- **DUSS message-bus endpoints observed live**: abstract unix datagram sockets named
  **`@/duss/mb/<peer-id>`** — observed peer IDs `0x1c00`–`0x1c07`, `0x1d02`, `0x1f00`, `0x500`,
  `0xe03`, `0xe04`, `0xe07`, `0x1704`, plus `@/duss/wlm_fmsg_forward` and `@/duss/mb/0x0`.
  These are DUSS message-bus endpoints (the live-observed instance of the transport family listed
  in §2); the peer IDs match the `*_peer` values in `/system/etc/upgrade.json`
  (`secure_access_peer 0x1c04`, `motor_ctrl_peer 0x1204`, `query_peer_id 0x1902`). Speaking DUSS
  to `dji_sec` = connecting to `@/duss/mb/0x1c04` (message framing reversed offline and live host→dji_sec delivery proven via the DUML `00/89` path — see [n3-duss-raw-framing.md](n3-duss-raw-framing.md)).
- **`ctl.start` also returns rc=0** from the `su` domain (whether the service starts via that path
  was not separately confirmed — the property-trigger path is the proven one).
- **Baseline property survey**: many `dji.*` service properties are already `1` at boot
  (`dji.amt_service`, `dji.blackbox_service_v2`, `dji.charger_service`, `dji.config_store`,
  `dji.ftpd_service`, `dji.glasses_service`, `dji.media_player`, `dji.media_server`, …) — most
  DJI daemons run by default; `dji.sec_service` is among the ones that do not.
- **`dev_info_enable_uart` register block absent on e3t**: read-only `busybox devmem` of
  `0xf0a41080/84/88/c8/cc` returns **Bus error** (unmapped physical address) — consistent with the
  static no-op row for `e3t`; the UART-enable writes apply to pigeon/e1e/eagle SoCs only.
- **I2C adapters present**: `i2c-0`, `i2c-7`, `i2c-11`, `i2c-12`, `i2c-13`, `i2c-15` (`i2c-7`
  observed in a later live recheck; A1006 auth-chip survey not yet performed).
- `/cache/ota.zip` does not exist on the unit; `/system/etc/upgrade.json` present (14,298 B).

## 1. Property-gated root daemons (vector class, live-confirmed for dji_sec)

`/system/etc/init/*.rc` defines a set of **`disabled` services running as `root`**, each started by
setting a property:

| Property | Service | Binary |
|---|---|---|
| `dji.sec_service=1` | `dji_sec` | `/system/bin/dji_sec` — SEC communication daemon (RPMB clear, anti-rollback, activation, DJI Care binding) |
| `dji.amt_service=1` | `dji_amt` | `/system/bin/dji_amt` — AMT daemon (onetime-auth client of `dji_sec`) |
| `dji.upgrade_service=1` | `dji_upgrade` | `/system/bin/dji_upgrade -j /system/etc/upgrade.json -l DUSS63` — upgrade/OTA daemon |
| `dji.blackbox_service=1`, `dji.blackbox_service_v2=1` | `dji_blackbox` | `/system/bin/dji_blackbox` |
| `dji.configstore=1` | `dji_config_store` | `/system/bin/dji_config_store` |
| `dji.media_player=1` | `dji_media_player` | `/system/bin/dji_media_player` |
| `hbl.dbus_service=1` | `dbus` | `dbus-daemon --system` (root, socket `dbus` 0660 root:root) |

**SELinux allows the adb root shell to set these properties** (verified in the shipped policy):

- `plat_property_contexts`: prefix `dji.` → `u:object_r:system_prop:s0`; prefix `ctl.` →
  `u:object_r:ctl_default_prop:s0`.
- `plat_sepolicy.cil`: `(allow su system_prop (property_service (set)))` and
  `(allow su ctl_default_prop (property_service (set)))` — the `su` domain (adb root shell,
  `u:r:su:s0`) may set both.

So from the adb root shell, `setprop dji.sec_service 1` should make `init` start `dji_sec` as
root (the `on property:` trigger path does not go through the `ctl.*` mac-permissions check).
`setprop ctl.start <service>` also returns rc=0 from the `su` domain (live, §0; `ctl.` →
`ctl_default_prop`, also `su`-settable), but whether the service actually starts via that path was
**not confirmed** — Android P's `CheckControlMacPerms` on the `ctl.*` path may refuse it
silently. The `dji.*` trigger path is the proven one.

## 2. `dji_sec` command surface (DUSS message handlers)

`dji_sec` links the DUML stack (`libduml_frwk/hal/osal/util`, `libduml_fastrtps.so` = eProsima
FastDDS with UDPv4/v6, TCPv4/v6 and SharedMem transports) and registers a family of
**`sec_cmd_*` message handlers**:

| Family | Handlers (examples) | Purpose |
|---|---|---|
| `sec_cmd_comm_*` | `rpmb_clear_set_operations`, `rpmb_clear_register_notify`, `event_handler` | **RPMB clear / anti-rollback update** ("`[SEC comm] update anti-rollback value succeed`", item `firmware.antirollback`) |
| `sec_cmd_dbg_*` | `set_operations`, `internal_get_auth_msg_generate`, `internal_get_auth_msg_resp_verify`, `internal_save_auth_msg_generate`, `misc_internal_request/check/notify`, `req_slave`/`auth_slave`/`auth` event handlers | secure-debug message flows (pairs with AMT TA cmds 33/34) |
| `sec_cmd_act_*` | `send_onetime_auth`, `send_auth`, `start_send`, `set_operations`, `command_handler`, `send_notice_msg`, `send_sysmode_msg` | activation / one-time auth (client: `dji_amt`) |
| `sec_cmd_dp_*` | `set_operations`, `command_handler`, `send_verify_req`, `send_flyctrl_req`, `slave_get_pw_state_req` | data-protection / flyctrl requests |
| `sec_cmd_ssd_*` | `get_challenge_resp`, `bind_resp` | SSD bind challenge/response |
| `sec_cmd_dc_clean_*` | `clean_request_command_handler`, `clean_request_pack_ack` | "DC clean" request flow |
| `sec_cmd_anti_rs_*` | `anti_rs_get_info` | anti-rollback RS info |

Transport (static RE from `libduml_frwk.so` strings/symbols): Unix domain sockets with **virtual
ports** (`Unix_Dsock_Create_By_VPort`, proc entry `/proc/net/unix_dji_extend`), UDP with multicast
(`Udp_Add_Multicast`), and FastDDS. The abstract `@/duss/mb/<peer-id>` datagram sockets observed
live (§0) are the message-bus endpoints seen on this unit; how they map onto the
VPort/UDP/FastDDS transports is **not yet mapped**. The client-side send primitive
`duss_event_send_sync` is exported by `libdji_secure.so`. VPort numbering and message framing for the `sec_cmd_*` handlers
are **not yet mapped** — that is the next step for actually invoking them.

## 3. `libdji_secure.so` — exported attack-surface map (555 defined exported symbols)

Dynsym layout of the extracted `zv300-0900` library: **722 dynsym entries total = 555 defined
exported symbols (540 FUNC + 15 OBJECT) + 167 undefined imports**. The client library statically
links mbedtls + ECC and exports, among others:

- **TA wrappers:** `sec_tee_*` (67) incl. `sec_tee_act_gen_rpmb_clear_msg` /
  `sec_tee_act_verify_rpmb_clear_msg` (tail-calls to AMT TA cmds 61/62 — see
  [n3-tee-amt-ta.md](n3-tee-amt-ta.md)), `sec_tee_amt_debug_*`, `lock_license_get/set/rpmb_verify`,
  `dji_active_rpmb_get/set`.
- **Message clients:** `sec_cmd_*` (59), `duss_event_send_sync`,
  `duss_event_resp_data_without_retcode`.
- **Anti-rollback state:** `anti_rs_get_rs_info`, `anti_rs_set_rs_info`, `anti_rs_get_fc_state`,
  `anti_rs_set_fc_state`, `anti_rs_verify_rs_info`.
- **SSD bind flow:** `dji_ssd_bind/verify/unbind/get_challenge/get_info/get_status`,
  `dji_ssd_bind_external`, `dji_ssd_verify_external`.
- **A1006/A100x authentication chip (I2C secure element):** `a1006_auth_challenge/response/verify`,
  `a1006_bind_device`, `a1006_lock_device`, `a1006_oneway_authentication`,
  `a1006_update_cipher_1`, `a1006_get/set_cipher`, `a100x_generateChallenge/verifyResponse`,
  `a100x_decompressCert`, `a100x_verifyDERSig`, plus `a1006_duss_i2c_*` and the generic
  **`duss_hal_attach_linux_i2c` / `duss_hal_i2c_write` / `duss_hal_i2c_write_then_read`** —
  raw I2C write access to the auth chip from userspace.
- **Device info:** `dev_info_enable_adb`, `dev_info_enable_uart`,
  `dev_info_reload_sepolicy`, `dev_info_is_production`, `dev_info_is_secure_debug`,
  `dev_info_get_chip_sn/board_sn/product_sn`.
- **GPS data crypto:** `dji_encrypt_gog_gps_data`, `dji_generate_gog_gps_data_mac`.
- **TLS client:** `https_client_sign`, `https_check_private_key`.

## 4. `dev_info_enable_uart()` — raw physical register writes (devmem)

`dev_info_enable_uart` (`libdji_secure.so` @ `0x22b60`) reads `ro.build.product` and runs
`system()` commands selected by substring match:

| `ro.build.product` contains | Commands executed |
|---|---|
| `pigeon` (G2/ZV900) | `busybox devmem 0xf0a410c8 32 0x00000008` ; `busybox devmem 0xf0a410cc 32 0x00000038` |
| `e1e` | `busybox devmem 0xf0a41084 32 0x00000008` ; `busybox devmem 0xf0a41088 32 0x00000028` |
| `eagle` | `busybox devmem 0xf0a41084 32 0x00000001` ; `busybox devmem 0xf0a41088 32 0x00000007` |
| `eagle2` | none |
| `e3t` (this N3) | none (returns 0) |

These are **physical-address register writes in the `0xf0a41000` SoC register block** — a
hardware-level peripheral enable (UART pinmux/clock), executed via `busybox devmem` from a root
process. On the G2 (pigeon, which has adb root) the same writes can be issued directly from a
root shell; whether a UART pad is bonded out on the PCB is a hardware question. On the N3 (e3t)
the function is a no-op, but the register block may still be readable/writable manually.
**Read-only survey done** (see §0): `busybox devmem` reads of `0xf0a41080/84/88/c8/cc` all return
**Bus error** — the block is unmapped on e3t. No writes were issued (no writes without
authorization).

Related helpers in the same library:

- `dev_info_reload_sepolicy` @ `0x22c80` → `system("setprop selinux.reload_policy 1")` — the
  Android sepolicy-reload trigger (on userdebug builds this can load a policy from a
  writable location; **untested**).
- `dev_info_enable_adb` @ `0x22730` → polls `property_get("sys.usb.config", …, "none")` with
  `strstr(..., "none")` + 1 s `usleep` — a wait helper in the adb-enable flow (not itself a
  write primitive).

## 5. Upgrade daemon config (`/system/etc/upgrade.json`)

`dji_upgrade -j /system/etc/upgrade.json` reads, among others:

- `need_set_upcenter_unsigned_package_name`: state **`enable`**, param
  `upcenter_unsigned_package_name = "/cache/ota.zip"` — the upgrade service is configured to
  accept an **unsigned package at `/cache/ota.zip`** (the package still has to pass the
  verification chain — TA2 verify + anti-rollback unrd — see
  [n3-tee-fw-verify-ta.md](n3-tee-fw-verify-ta.md); **do not test without explicit
  authorization**, brick risk).
- `enable_secure_access_ctrl`: state `disable` (peer `0x1c04`).
- `enable_motor_ctrl` / `enable_power_ctrl`: state `enable` with peer IDs.

## 6. Limitations

- Live-confirmed so far: the `dji.sec_service` property toggle and its DUSS socket side effect
  (§0). The other gated daemons (`dji.amt_service`, `dji.upgrade_service`, …) were not individually
  toggle-tested; several are already running at boot per the baseline property survey.
- The `sec_cmd_*` message framing/VPort map is not yet reversed — the DUSS endpoints are known
  (§0) but the message format to invoke handlers (e.g. `sec_cmd_comm_rpmb_clear_set_operations`)
  is still open. `duss_event_send_sync` (exported by `libdji_secure.so`) is the client primitive
  to replicate.
- `ctl.start` returned rc=0 but service start via that path was not separately confirmed
  (Android P `CheckControlMacPerms` may still block it silently).
- The pigeon/G2 rows of §4 come from the same library binary (product-string dispatch), not from
  G2-specific images; no devmem write has been issued on any unit (e3t reads return Bus error —
  the block is unmapped there).
- Single firmware (`0900`) / single unit.
