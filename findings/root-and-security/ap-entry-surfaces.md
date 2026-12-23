# Host-Reachable Entry Surfaces When the Goggles Stop Responding

**Status: ⚠️ static analysis (fw-1000 + zv300-0900 decomp, extracted `/system` trees, boot
partitions) cross-checked against the live-verified findings cited inline; no hardware was
touched for this doc.** Purpose: the rescue-matrix column "which ways in per failure mode".
Every claim is verified against decompiled code or shipped binaries; items that could not be
closed from the artifacts are marked ⚠️ with the reason.

- Address convention: `file.c:LINE` refers to the decompiled C in
  `opendji-archive/artifacts/fw-1000/decomp/` (or `zv300-0900/decomp-rest/`), `@ 0x…` is the
  address printed by that decompilation (Ghidra image base `0x100000` for the `decomp-rest`
  set, e.g. vold decomp `0x1bd0d0` = binary vaddr `0xbd0d0`). `root/...:LINE` refers to the
  extracted filesystem tree.
- Live-verified facts (USB IDs, boot cmdline, `19/31`, `00/89`, G3 `07/60..65`, die rescue)
  are imported from the cited findings docs and not re-derived here.
- Bench rule that dominates everything below: **the goggles drop USB after ~5 min without
  recognized GUI input** (`ac103_usb0_into_suspend`, see §1.3) and **auto-power-off** on the
  RTC timer (§1.3) — an unattended bricked unit loses every USB surface, and the anti-suspend
  markers (§3 inventory, `/data/sysmode/*` rows) are the first thing to arm through any window
  you get.

---

## 1. Transport baseline — what a host PC sees on a stock N3

### 1.1 USB composition state machine

| `sys.usb.config` value | Who sets it | adbd | Trigger in `init.e3t.usb.rc` |
|---|---|---|---|
| `none` | `setup_usb.sh:139,144` before re-config; `ac103_*` paths | stop + UDC `""` | `init.e3t.usb.rc:88` (UDC clear, `stop adbd`) |
| `rndis,mass_storage,bulk,acm` | **boot** (production cmdline) via `setup_usb.sh:140`; wms factory v2 path | **no** | `init.e3t.usb.rc:121` |
| `rndis,mass_storage,bulk,acm,adb` | `setup_usb.sh:148` (non-production cmdline); `boot-adb.sh` root chain | **start** | `init.e3t.usb.rc:104` (`start adbd`, UDC `f9100000.usb`) |
| `rndis,empty_storage,bulk[,adb]` | dji_sys ac103 state machine idle/suspend paths (6 sites, e.g. `dji_sys.c:101571,102230`) | — | **no trigger stanza exists** → UDC never (re)bound (⚠️ semantics inferred: `empty_storage` config = gadget down / suspended; matches the live idle drop) |
| `acm,adb` | `setup_usb.sh:146` (`/data/wifi_factory` branch); wms factory v3 path (`dji_network.c:11798`) | would be `start adbd` | **absent on N3** (present on G3 1400: `fw-1400zv902 root/etc/init/init.e3t.usb.rc:157`) |

- Stock PC enumeration: `2ca3:0020`, product `Goggles_N3` — gadget assembled in `on init_usb1`
  (`init.e3t.usb.rc:37-78`: `idVendor 0x2ca3`, `idProduct 0x0020`, ffs `adb`+`bulk`+`bulk4/5/6/1`,
  `mass_storage.0`, `rndis.0`); DUML lives on the vendor-bulk interface (`ff/43/01`, EP `0x04`
  OUT / `0x85` IN — `duml-and-duss.md` §4; `adb_enable.py` constants).
- `setup_usb.sh` decision (`root/bin/setup_usb.sh:133-148`): ADB **off** iff
  `mp_state=production` in cmdline AND (`secure_debug=0` present OR no `secure_debug` token).
  Live cmdline (G3, identical scheme): `mp_state=production … secure_debug=0`
  (`sparrow2-g3-live-surface-scan.md` §3); N3 same (`n3-root-and-persistence.md` §2).
- `usb_bulk_raw{,_04,_05,_06,_01}` services (`init.e3t.usb.rc:10-35`) run as **`u:r:shell:s0`,
  uid 2000**; they only write functionfs descriptors to `/dev/usb-ffs/bulk*/ep0`
  (`decomp-rest/usb_bulk_raw.c:122-160`) and sleep — no command surface.

### 1.2 Who fires `init_usb1`/`init_usb2`

Both are bare-name triggers (`init.e3t.usb.rc:37,79`); **no `trigger` statement exists anywhere
in the extracted `/system` trees** (the only `trigger` in any rc is `mountprop`,
`init.e3t.rc:13`). `init_usb2` is the adbd-relevant one: it sets `service.adb.tcp.port 5555`
(`init.e3t.usb.rc:80`), starts the five `usb_bulk_raw` services, then `setup_usb`. The queueing
actor must live in the boot-image ramdisk (`normal.img` is a TBIE-encrypted container —
`file normal.img` = "DJI firmware update (auth PRAK, enc TBIE)"), so the exact firing order
cannot be verified from these artifacts ⚠️. What is verifiable: `service.adb.tcp.port` is set
once per boot *before* `setup_usb` runs, i.e. before adbd can ever start.

### 1.3 Lifecycle kill-switches (rescue-window killers)

- **Idle USB suspend:** GUI state 0 → `ac103_usb0_into_suspend(1)` →
  `sys_ac103_usb_control` → `system("echo %d > /sys/class/typec_usb_%d/typec_usb/otg_state")`
  (`n3-root-and-persistence.md`, live-verified countermeasure `tools/keep_awake.sh`). Every
  USB surface in this doc dies with it.
- **Auto power-off:** `ac103_rtc_state_change` → 60 min RTC timer → `ac103_shutdown`;
  opt-out marker `/data/sysmode/ac103_disable_shutdown` checked first
  (`dji_sys.c:100396,100608`; documented in `n3-root-and-persistence.md`).
- **Crashed-UI variant ⚠️:** the suspend is driven by `ac103_gui_info_callback` state pushes;
  whether a *crashed* (silent) `dji_glasses` still yields the suspend push, or the unit stays
  up indefinitely, is not resolvable statically.

---

## 2. adbd — every enable path (task Q1)

| # | Path | Mechanism | Reachable without root? | Verdict |
|---|---|---|---|---|
| 1 | `setup_usb.sh` cmdline branch | greps `mp_state=production` / `secure_debug=0` (`setup_usb.sh:5,12,19,133-142`); dji_sys mirrors it: `main @ 0x182af0` runs `system("cat /proc/cmdline \| busybox grep mp_state=production")` → info+0x98674, engineering/factory → +0x9866c/+0x98670 (`dji_sys.c:13482-13487`), `is_secure_debug_enable` greps `androidboot.secure_debug=1` (`dji_sys.c:5976-5986`); the flag `DAT_002a0a16` (= add `,adb` to every ac103 SM config) = 1 iff NOT production OR secure-debug enabled (`dji_sys.c:100899-100901`) | **No** — cmdline is composed by LK inside the encrypted boot image; `env` (UNR0) holds only slot bookkeeping, no `mp_state` keys (`bootchain-ab-and-recovery.md` §4) | Flash-time only |
| 2 | `/data/wifi_factory` → `acm,adb` | `setup_usb.sh:145-146` | Would need `/data` write first | **Dead twice on N3:** (a) `if [-f /data/wifi_factory ];then` — missing space; `/system/bin/sh` is **mksh** (`bin/sh` strings `${ENV:-/system/etc/mkshrc}`), which tokenizes `[-f` as a single word → command `[-f` not found → else branch; verified parse behavior on POSIX shells (`[-f: command not found` → ELSE). (b) Even fixed, N3's rc has **no** `on property:sys.usb.config=acm,adb` stanza (present on G3 1400, `fw-1400zv902 .../init.e3t.usb.rc:156-167`) → the setprop is a no-op. G3: live-verified composition switch (`g3-root-and-comparison.md` §3) |
| 3 | `persist.sys.usb.config=adb` | `/system/etc/prop.default:17` (both N3 + G3) | — | **Inert on the shipped builds:** no rc or init stanza consumes `persist.sys.usb.config` (grep over both root trees: only `prop.default`); live units boot without ADB. It is a factory default, not a runtime carrier (`duml-and-duss.md` §4 already flags this) |
| 4 | `service.adb.tcp.port=5555` → TCP listener | Set unconditionally on `init_usb2` (`init.e3t.usb.rc:80`); adbd reads it, falls back to `persist.adb.tcp.port`, and binds the TCP listener in addition to ffs (`decomp-rest/adbd.c:413-470`: ffs check at `:413`, `service.adb.tcp.port` at `:417`, `persist.adb.tcp.port` fallback at `:443`) | Only once adbd is already running | **adbd listens on TCP 5555 on every interface whenever it runs** — i.e. ADB over RNDIS `192.168.60.2:5555` (host `192.168.60.1`, `tools/root/n3_auto_root.sh`) works as soon as any adb config was activated |
| 5 | Root ADB | `service.adb.root=1` honored because `ro.debuggable=1` (`prop.default:8`), `adbd --root_seclabel=u:r:su:s0` (`init.e3t.usb.rc:1`) → `uid=0 … u:r:su:s0` | No — but this is what the DUML RCE chain arms | Documented live: `n3-root-and-persistence.md` §1 (via `/data/dji/boot-adb.sh`) |
| 6 | wms factory-test event (vcom_v3 branch) | `v1_proc_cert_factory_test_server_run` (`dji_network.c:11739-11809`): `echo 1 > /data/misc/wifi/start_engpc` → **`system("setenforce 0")`** → `setprop sys.usb.config none` → `setprop sys.usb.config acm,adb` (no-op on N3, no trigger) → `dji_engpc &` | Possibly yes — see row 16 of the inventory | **On G3 this is the `07/60..65` ADB enable** (trigger exists there); **on N3 the USB half is a no-op but `setenforce 0` still executes** ⚠️ (never sent live on N3; also note it first sets `none` → the gadget drops off the bus until the ac103 state machine re-asserts a config) |

**Answer to "which is reachable without root":** none of the adbd paths — stock production
units never start adbd; every working path to ADB is *post-code-exec* (DUML `19/31` on fw 0900,
`0x54/0x30` md-upgrade, G3 `07/60..65`). **"When does adbd listen on TCP":** whenever it runs at
all, because `service.adb.tcp.port=5555` is applied before it can ever be started (§2 row 4).

---

## 3. Inventory — one row per surface

Reachability columns: **UI dead** = goggles UI crashed/frozen; **ADB dead** = stock (no adbd);
**both** = stock bricked-looking unit with USB still enumerating. ✓ = reachable, ✗ = not,
⚠️ = conditional/unverified (see note column / §5 open questions). "n/u" = USB dropped (idle
suspend) or unit powered off — see §1.3, applies to every row.

| Surface | Trigger / precondition | Runs as | UI dead | ADB dead | Both | Capability | Evidence |
|---|---|---|---|---|---|---|---|
| **adbd (USB ffs)** | `sys.usb.config=*adb` trigger; stock never fires it | `u:r:adbd:s0` uid 2000; `uid 0 u:r:su:s0` with `service.adb.root=1` (`ro.debuggable=1`) | ✗ | ✗ | ✗ | Full ADB: shell, push/pull, root | `init.e3t.usb.rc:1-8,104-105`; `prop.default:8` (`ro.debuggable=1`); `n3-root-and-persistence.md` §1 |
| **adbd TCP 5555** | adbd running (any cause); property set at `init_usb2` | same as above | ✗ | ✗ | ✗ | Same, over RNDIS (`192.168.60.2:5555`) | `init.e3t.usb.rc:80`; `decomp-rest/adbd.c:417-470` |
| **duss_event_shell `00/89`→`00/8a`** | any DUML session from PC (`0x2a`) to AP hosts `0xbc`/`0x3c`/`0x8e` | uid 0, `u:r:dji_services:s0` (runs inside each duss service) | ✓ | ✓ | ✓ | MB meta-shell: `dump`, `stat`, `capture`, `route_control`, **`msg_send` (send any duss event to any host)** — no `/bin/sh` exec | live: `duml-and-duss.md` §3, `LEXICON.md` §5; code: `libduml_frwk.so.c:148612` (`duss_event_shell @ 0x2a25a0`), subcmd dispatch `:148709-148754`, no `system()` in body |
| **dji_sys `0x3c` (`0x1c01`)** system service | DUML over MI4 bulk; no user interaction needed | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | `00/00,00/01,00/ff` alive; ac103 USB SM; **`0x54/0x10..12` SWARM file transfer → `/blackbox/dji_file_trans/…` + `0x54/0x30` md-upgrade control → unzips+root-executes `/blackbox/system/md_upgrade.zip!/md_upgrade/upgrade_script.sh`** | live: `LEXICON.md` §3; `n3-permaroot-hunt.md` §1 (code @ `0x216030`/`0x215940`, body quoted), §5 |
| **dji_blackbox `0x5d` (`0x1d02`)** | DUML `19/31` type 0x40 payload `01 02 00 <len> <client> 00` | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | **fw 0900: root sh via unquoted `system("busybox df \| grep <client>")`**; fw 1000+: whitelisted (metachars + `..` rejected at parse and before the async task) → closed | live: `n3-root-and-persistence.md` §1; fw-1000 whitelist: `dji_blackbox.c:45146` (parse gate), `:47678` (async gate), `bb_misc_path_char_whitelist_check @ 0x1381f0` (`dji_blackbox.c:14577-14650`); LEXICON marks `19/31` ✅0900 / ❌1000+ |
| **dji_blackbox log-export start (`19/30` family)** | export-start event | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | **spawns `dji_ftpd`** (`bb_misc_system("start dji_ftpd")`, `system("/system/bin/dji_ftpd &")`) | `dji_blackbox.c:47413` (`bb_exp_ext_log_export_ftpd`), `:71165-71169` (`bb_event_cb_log_export_start @ 0x17e460`) |
| **dji_upgrade `0xbc` (`0x1c05`)** | DUML; upgrade center | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | `00/00,00/01,00/4f` (fw identity XML, 24 chunks) live; registers "to app & pc" every 20 s (log tag **DUSS63**); working dirs attacker-writable (`/blackbox/upgrade/`, `/cache/ota.zip`, `/data/upgrade/unsignimgs`) but **packages pass `dji_fw_verify` signature check → not an exec sink**; full set/id table ⚠️ not reconstructed | `LEXICON.md` §5 (`00/4f`); `g3-mb-route-map.md` (DUSS63 upgrade.log); `n3-permaroot-hunt.md` §6 (`upgrade.json` paths, verdict); registration: `dji_upgrade.c:816-846` (`upgrade_center_init @ 0x104990`) |
| **dji_agent `0x7c` (`0x1c03`)** upgrade agent | agent upgrade state machine (duss file-trans transport ⚠️ framing unreconstructed) | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ⚠️ | **root-exec sink:** writes received payload to `/data/upgrade/temp.zip`, `busybox tar -xvf` → runs `upgrade.sh` as root (`agent_internal_script_upgrade @ 0x105e10`) | `n3-permaroot-hunt.md` §2 |
| **dji_amt `0x5c` (`0x1c02`)** | DUML; service started by `dji.amt_service=1` | uid 0, root (`dji_amt.rc:1-5`) | ✓ | ✓ | ✓ | `start_factory`/`stop_factory` events create/delete `/data/dji/cfg/in_factory{,_oneshot}` + `/data/sysmode_factory` (flips dji_sys `sys_check_mode` to factory mode 2 → USB auto-switch disabled); test corpus is a fixed `amt_test.sh` list — no host-controlled exec | `dji_amt.c:6641-6648` (start_factory string), `:6990-7030` (`sys_amt_factory_mode_handle @ 0x10e150`, unlink list), `:6959` (`create_factory_file`); dji_sys mode: `dji_sys.c:12312` (`cat /data/dji/amt/state`), `:13263-13265` (grep factory → `+0x358 = 2`), `sys_usb_switch` mode guard `dji_sys.c:24800-24812`; corpus verdict: `n3-permaroot-hunt.md` §6 |
| **dji_sdrs_agent `0x8e` (`0x0e04`)** | DUML; radio-die proxy | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | `00/00,00/01,00/ff,06/79` (402 B fw table), `06/76` opts 0-2, param manager `03/*`; owns die reset/power/FEM GPIOs and **bootctrl (`brload`/`fastboot` flashing of the die)**; TCP log listener `:8902` | live: `radio-control-and-telemetry.md` §1; `sdrs-agent-surface.md` §2; bootctrl conf `dji.json` `/sdrs_agent_service/configuration/bootctrl/usb`; socket: `dji_sdrs_agent.c:4630-4713` (`sdrs_socket_monitor_task`, `socket(2,1,0)`+`bind`+`listen(5)`, INADDR_ANY) |
| **hdvt_gnd die `0x0e` (`0x0e00`)** | DUML via sdrs_agent relay chain (gadget ffs bulk → frwk → `0x0e04` → `/dev/bulk_usb` → die) | (die FreeRTOS AP) | ✓ | ✓ | ✓ | `09/45` link status, `09/2c` TM identity, `09/0d` channel select, `09/55` CP state; **`09/55 00640018` factory console gated inside the die (retail)**; sender allowlist `0x0a/0x2a` only | `radio-control-and-telemetry.md` §2 (full table incl. gating); `LEXICON.md` §5 |
| **gfsk agent `0x6e` (`0x0e03`)** | DUML; 2.4 GHz control link | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | Link/RC telemetry; `1403` module cmds (`up41/42/4F/81..85`, DTM); its `system()` calls are fixed GPIO sysfs writes (not host-controlled) | `radio-control-and-telemetry.md` §5; `dji_gfsk_agent.c:11493-11740` (`gfsk_gpio_init` → `system("echo %d > /sys/class/gpio/export")` with internal args) |
| **wlm `0xee` (`0x0e07`)** | DUML | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | `0x51xx` ability/link; no manual freq setters (negative) | `radio-control-and-telemetry.md` §3 |
| **wms / dji_network `0x1b` (`0x1b00`)** | DUML set `0x07`, ids `0x60..0x65` scan (ids drift per build/boot); `feature_factory_test_server=1` in `wms_feature.json:10` | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ⚠️ | **N3: `setenforce 0` + `dji_engpc &` + `/data/misc/wifi/start_engpc`; USB `none`→`acm,adb` = no-op (no rc trigger) → gadget drops until the ac103 SM re-asserts. G3: full ADB + permissive (toolya-verified).** vcom_v1/v2=0, v3=1 on N3 (`wms_feature.json:25-27`) | handler: `dji_network.c:7554-7640` (`wms_evt_factory_test_server_run @ 0x10ed6c`, gate `feature_factory_test_server_isenable`), body `:11739-11815`; linkage to `07/6x`: target `0x1b` = wifi_gnd idx 0 (`dji.json` `network_service/mb_route_table/wms_local`) + G3 live behavior — ⚠️ id↔event mapping inferred, not live-proven on N3 |
| **dji_glasses `0x1c` (`0x1c00`)** | DUML/AOA | uid 0, `u:r:dji_services:s0` | ✗ (it *is* the UI) | ✓ | ✗ | `53/00` GUI tree read; actions ignored unprivileged | `duml-and-duss.md` §4; `LEXICON.md` §5 |
| **dcs_server (`dji_config_store`)** | runs live (shadowing rc); config import/export; reachable via `0x8e` `msg_send` | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | **LIVE N3 `1000` root entry (2026-12-23):** `0x00/0x2a` file-server upload through `0x8e` `msg_send` (512-byte aligned blocks) + `0x50/0x10` subcmd `2` copy to `/data/export/exist/` + subcmd `8` `import_exist` runs `tar -xf` traversal; placed `/data/dji/b.sh` + 16 `sys_perf` hooks -> root ADB `u:r:su:s0` | `n3-permaroot-hunt.md` §9; `selinux-and-injection.md` §3; `/home/lenny/.opendji-safe/n3-1000-live-20261223/logs/` |
| **dji_ftpd (TCP 21)** | started by `dji.ftpd_service=1` (nothing sets it on stock; `cpu_hotplug.sh:41` sets 0), or by the `19/30` export path above | **uid 0 root** (`dji_ftpd.rc:1-5`) | ✓ | ✓ | ⚠️ | Binds `0.0.0.0:21` (`DAT_0010e088 = 0x15000002`, `dji_ftpd.c:44-69`); serves `/blackbox/upgrade/` + `/blackbox/export_tmp/{info,hms}` with a char whitelist; **auth = `/etc/ftp.conf` (`dji_ftpd.c:2243`), which does not exist in the shipped `/system/etc` → every login fails (530)** → unusable on stock even when running | `dji_ftpd.c:44-69,2243-2290,2723,2921,2983`; start sites: `dji_blackbox.c:47413,71165` |
| **sdrs log socket (TCP 8902)** | always running while `dji_sdrs_agent` lives | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | INADDR_ANY:8902 listener — SDR log stream (read-only telemetry) | `dji_sdrs_agent.c:4630-4713`; port from `dji.json` `/sdrs_agent_service/configuration/sdrs_log/channel/da_log_out/socket/port` |
| **per-service blackbox log ports (UDP 89xx)** | always running | uid 0, `u:r:dji_services:s0` | ✓ | ✓ | ✓ | 8906/8910/8912/8913/8914/8916/8918/8919/8922/8923/8925/8926 log info funnel (read-only) | `dji.json` `output_port` map; `dji_blackbox.c:19596` (UDP socket), `bb_lgc_socket_listener_entry @ 0x144b10` (`:25743`) |
| **mb "adb" channel (TCP 22345)** | mobile-app route (host `0x20`) via adbd | — | ✗ | ✗ | ✗ | app transport only; needs adbd + adb-forward | `dji.json` `/system_service/mb_route_table/system/20/adb` (`remote_port 22345`) |
| **dbus / bluealsa / wpa_supplicant / hostapd / dnsmasq** | dbus on `hbl.dbus_service=1`; WiFi off (`feature_wifi_dont_start: 1`) | — | ✓ (dbus, unix-only) | ✓ | ✓ | dbus = unix socket `0660 root root` only; no TCP; WiFi stack not started on stock N3 → no WiFi entry | `dbus.rc:1-9`; `wms_feature.json:8`; `dji_network.c:30244` (dnsmasq only in AP-mode path) |
| **mass_storage LUN ( userdata export)** | `attach_pc` — via vold socket cmd or dji_sys (Assistant/app connect, GUI file-transfer); guarded by `persist.dji.storage.exportable` (default 1) + `sys.usb.state` containing `mass_storage` | vold: uid 0, `u:r:vold:s0`; socket `/dev/socket/vold 0660 root mount` | ⚠️ (needs GUI to have requested file-transfer mode, or vold cmd from a shell) | ⚠️ | ⚠️ | **Host gets raw RW on the "major storage" volume block device (emulated internal storage, root `/mnt/media_rw/emulated`, f2fs userdata family)** — full userdata rewrite (plant `boot-adb.sh`, markers, or brick `/data`) | vold: `decomp-rest/vold.c:84352` (`attachPC @ 0x1bd0d0`; exportable guard `:84391`), usb-state check `:84460`, `:84716` (`exportPC @ 0x1bd890` → `echo %s > %s`), LUN path string `/sys/kernel/config/usb_gadget/g1/functions/mass_storage.0/lun.` (vold .rodata), LUN index counter `:41695` (`getNextExportPCInfo`, VolumeManager+400), detach (clear) `:83930`; commands `attach_pc/detach_pc/force_attach_pc/force_detach_pc` (CommandListener, `:52398-52440`; strings verified at binary `0x188ce/0x14dd0/0x11c8d/0x19889`, Ghidra base `0x100000`); dji_sys triggers: `dji_sys.c:24806,24816` (`sys_usb_switch @ 0x18e7d0`), `:51014,55549,55618` (`sys_event_storage_control`); volume identity: `media_storage_conf.json`, DjiProxy "is set as major storage" (`decomp-rest/vold.c:53876-53882`); vold identical (md5) across fw-1000/zv300-0900 |
| **vold socket commands** | connect to `/dev/socket/vold` | uid 0 root only (socket `0660 root mount`) | ✗ | ✗ | ✗ | `attach_pc` etc. — not reachable from a stock host | `vold.rc:5` |
| **mp_state=engineering/factory** | kernel cmdline (LK) | — | ✗ | ✗ | ✗ | Flips `setup_usb.sh` to the adb branch and dji_sys `,adb` suffix — but **no host-settable path**: `env`/`factory_raw` carry no `mp_state` keys; boot images encrypted (TBIE/TBLD) | `setup_usb.sh:4-8,133-148`; `dji_sys.c:13482-13487`; `sys_eagle_is_production @ 0x180330` (`dji_sys.c:10884-10924`, "0-eng:2-factory:3-production"); `bootchain-ab-and-recovery.md` §4 |
| **engpc mode** | wms factory event (row 16) or `/data/misc/wifi/start_engpc` | `dji_engpc` spawned from dji_network (`system("dji_engpc &")`) → `u:r:dji_services:s0` | ✓ | ✓ | ⚠️ | engpc_ctl unix socket + engpc channels from `/vendor/etc/engpc/{chnl,dev}` (vendor tree not extracted ⚠️; N3 wifi-test scripts referenced by dji_network are absent from `/system/bin`) | `dji_engpc.c:1204,1215,7896`; `dji_network.c:11748,11807`; absent scripts: `wifi_test_start.sh`/`wifi_certification.sh` not in `root/bin/` |
| **check_secure_debug / sec_debug_state** | QC/flash-time tool | uid 0 (invoked by tooling) | ✗ | ✗ | ✗ | Reads secure-debug state via `sec_debug_state()` lib call; no runtime host path | `decomp-rest/check_secure_debug.c:38-70,96-99` |
| **`/data/usb_debug`** | file exists at dji_sys post-init | (marker) | n/a | n/a | n/a | Sets `DAT_002a0a15=0` → `ac103_change_usb_debug_mode` on charger on/off — **does not enable adbd and is not an external-host switch**: it tries `typec_usb_1`=host, aborts if absent (live N3 has only `typec_usb_0`), then writes USB0=peripheral. External USB0 host is `sys_ac103_usb_control(2,0)` via the authenticated MCU selector path or the observed auto-role transition ([baseline](../digital-video/n3-usb-host-otg-baseline.md)). | `dji_sys.c:100886-100897` (access check in `sys_platform_ac103_post_init @ 0x1f7bf0`), gates at `:101699-101709`, `:101853-101855`, target fn `ac103_change_usb_debug_mode @ 0x1fbf60`; `ac103_mcu_sm_host` at `:101925-101966` |
| **`/data/sysmode/ac103_disable_shutdown`** | file exists | (marker) | n/a | n/a | n/a | Cancels auto power-off (`ac103_shutdown` early return) — the keep-alive marker | `dji_sys.c:100396,100608`; `n3-root-and-persistence.md` (live) |
| **`/data/sysmode/disable_suspend`, `disable_poweroff`, `charger_force_suspend`, `force_{disable,enable}_bat_det`, `ac103_rtc_test`** | file exists | (marker) | n/a | n/a | n/a | sysmode power state machine gates (suspend/poweroff/battery-detect) | `dji_sys.c:171083,172620,173644,185116,150907,93218,94991-95557,103604` |
| **`/data/sysmode_factory` + `/data/dji/cfg/in_factory{,_oneshot}`** | created by amt `start_factory` | (marker) | n/a | n/a | n/a | Factory sysmode (slave-register wake path, `dji_sys.c:158747-158790`); oneshot variant self-deletes | `dji_amt.c:6637-6716,6959,6990-7030` |
| **`/data/dji/cfg/ubuntu_vold_delay`** | file exists | (marker) | n/a | n/a | n/a | vold sleeps 1 s before attachPC ("Enter test mode") | `decomp-rest/vold.c:42557` (`VolumeManager::attachPC`; vold binaries are md5-identical between fw-1000 and zv300-0900) |
| **`/data/dji/boot-adb.sh`, `/blackbox/system/sys_perf/*` hooks, `/blackbox/system/md_upgrade.zip`** | planted via any code-exec or userdata RW | (payloads) | n/a | n/a | n/a | The persistence layer of the root chain — see cited docs | `n3-root-and-persistence.md` §1; `n3-permaroot-hunt.md` §1,§4 |
| **Sparrow2 die `2ca3:1020` (C5)** | internal xHCI bus `2-1`, ifaces 4/7/8/9 held by sdrs_agent usbfs | (die cores) | ✗ (needs AP) | ✗ | ✗ | **Not reachable from the host connector**: the die hangs off the goggles' own xHCI behind a reset-controlled hub; PC→die is always relayed by the AP (`0x8e`). When the AP is dead the die is invisible outside ⚠️ (wiring inference; no direct device-tree evidence of connector muxing) | `sparrow2-architecture.md` §1; `radio-control-and-telemetry.md` §1 (relay chain); `sdrs-agent-surface.md` §1 (USB hub reset pin) |
| **Sparrow2 BootROM `2ca3:0040` / LK `18d1:d00d`** | sdrs_agent (or a rooted shell) pulses gpio0 11 ms — **requires a live AP** | — | ✗ | ✗ | ✗ | Die-only rescue (brload → LK fastboot); rescues the radio die, **not** the AP; no AP BootROM recovery exists | `sparrow2-architecture.md` §2 (handshake, IDs); `bootchain-ab-and-recovery.md` §1,§4 (`tools/safe-restore/rescue_die.py`) |

---

## 4. Failure-class playbook (task Q8)

| Failure class | Still alive | Best first action | Then |
|---|---|---|---|
| **ADB dead, UI alive** (soft-locked, idle-killed USB) | DUML MI4 (`2ca3:0020`), RNDIS, mass-storage request path | Re-plug USB to wake the composition, arm keep-awake (`touch /data/sysmode/ac103_disable_shutdown` + `disable_suspend` once inside), then run the session-root chain: fw 0900 → `exp_blackbox_rce.py` (`19/31`); any N3 fw → `0x54/0x30` md-upgrade (needs `/blackbox/system/md_upgrade.zip` planted) or `sys_perf` hooks | From the resulting dji_services shell run `/data/dji/boot-adb.sh` → root ADB (TCP 5555 also comes up, §2 row 4) |
| **UI dead, DUML alive** (dji_glasses crashed; dji_sys + services up) | Same DUML plane — every DUML row above is UI-independent | `00/89` `duss_event_shell` to `0x3c`: `msg_send` → swarm `0x54/0x30` md-upgrade exec (zip must already be in `/blackbox/system/`), or `19/31` on 0900; G3: `adb_enable.py` scan `07/60..65` | Watch the ~5-min idle suspend (§1.3): a dead UI may speed it up ⚠️ — keep a charger event flowing (plug/unplug) to keep the ac103 SM in an active state, and re-assert USB by triggering SM transitions if the gadget drops |
| **Only mass-storage enumerates** (file-transfer mode was active, or LUN still backed) | vold-exported volume on the gadget | Mount it RW on the host; this is full userdata access: plant `/data/dji/boot-adb.sh`, `/data/dji/cfg/*` + `/data/sysmode/*` markers, or restore a bad `/data` from backup | If the LUN has no medium (stock boot config — LUN written only by `attach_pc`), there is **no** host write path from this state → treat as the next class. Exact exported node (raw `by-name/userdata` vs `/data/media` backing vs dm device) not pinned from artifacts ⚠️ |
| **No USB at all** (a: idle suspend; b: AP hung; c: gadget broken) | nothing on the bus | a: power-cycle with USB attached, watch enumeration (`2ca3:0020` → class a/b, `2ca3:1020` on an external bus would be a wiring surprise ⚠️); b/c: nothing host-side — the die BootROM rescue needs the AP alive | Hardware-level only: teardown, UART/test points; **never** blind-reflash `boot0`/`boot1`/`env` — no AP BootROM recovery exists (`bootchain-ab-and-recovery.md` §1) |

Two cross-cutting cautions for any rescue attempt:

1. **The wms factory event (row 16) is a trap on N3 during rescue:** it fires `setprop
   sys.usb.config none` (gadget drops) before the dead `acm,adb` setprop; on a marginal unit
   that can look like a new brick until the ac103 state machine re-asserts a config. Its real
   gain on N3 is `setenforce 0` + a running `dji_engpc`, not ADB.
2. **`19/31` is dead on fw 1000+** (whitelist at parse *and* at the async-export gate); the
   surviving no-root exec path on all N3 builds is the `0x54/0x30` md-upgrade sink
   (`n3-permaroot-hunt.md` §1, same body hash across fw-0112 → fw-1000), whose open question
   remains the exact host→event transport for set `0x54` (§7 there).

---

## 5. Open questions (all ⚠️ in the tables, consolidated)

1. Actor that queues `init_usb1`/`init_usb2` (boot-image ramdisk, encrypted; §1.2).
2. Whether the wms `0x07/0x60..0x65` ↔ `wms_evt_factory_test_server_run` mapping holds on N3,
   and the concrete id per build (ids drift; scan required) — and what N3's live reaction is
   (predicted: `setenforce 0` + engpc, gadget drop/re-assert).
3. Exact block device vold writes into `mass_storage.0/lun.<n>` (raw userdata vs
   `/data/media`/virtual-disk backing) and whether FBE is active on the exported volume.
4. `empty_storage` config-token semantics in the kernel gadget layer (kernel image strings not
   extractable from this artifact set; inferred: no rc trigger → UDC unbound).
5. dji_upgrade's own DUML set/ids beyond `00/0x` (registration is runtime-built; the
   `static_cmd_tbl` construction was not reconstructed).
6. duss_event_shell registration coverage beyond the live-verified `0xbc/0x3c/0x8e` hosts
   (likely all duss services; `amt 0x5c` untested).
7. Whether a crashed (vs idle) UI still triggers the `ac103_usb0_into_suspend` push (§1.3).
8. engpc channel topology on N3 (`/vendor/etc/engpc/*` not in the extracted tree) and the vcom
   v3 "virtual COM" endpoint it would ride on.
