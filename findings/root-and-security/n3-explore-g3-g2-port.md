# Cross-Device Porting Gaps — G3 (ZV902) and G2/ZV900 vs the N3 Attack-Surface Map (T13)

**Status:** static / read-only analysis only, 2026-12-19. **No device was touched in this task: no N3 live query, no G2/G3 hardware access, no write, no reboot, no `setprop`, no RCE and no flashing.** All "verified live" statements below are preserved from the cited findings and are **not** re-run here. Worktree: `research/n3-unexplored @ 08baaed`.

**Evidence labels**

| Label | Meaning |
|---|---|
| **VERIFIED-LIVE** | Previously measured on hardware and recorded in the cited finding; preserved evidence, not re-executed in T13. |
| **STATIC** | Direct reading, hashing, string/symbol inspection, disassembly, decompilation or policy/file inspection of archived binaries and images. |
| **EXTERNAL** | Third-party report or public source, not locally verified. |
| **INFERENCE** | Reasoning from static/preserved evidence, not directly exercised. |
| **GAP / UNTESTED** | Not established by available artifacts or not tested under the stated conditions. |

**Artifact roots used**

- `A` = `~/Projekt/opendji-archive/artifacts`
  - G3 trees: `A/fw-{0029,0100,0200,0300,0900,1000,1300,1400}zv902/root` (1400 also has `root_vendor`), `A/g3-full/fw-1400zv902/` (decompiles), `A/g3-matrix/` (function-count matrix), `A/g3-1400/` (live 1400 captures/policy copy).
  - G2: `A/firmware-archive/assistant-2026-12-18-g2/` (15 packages), `A/firmware-archive/g2/`, `A/g2-unpack/` (empty `dec/`), N3 comparison trees `A/zv300-0900`, `A/fw-1000`.
- `G2H` = `~/.opendji-safe/zv900/g2_ap_full` — static extraction of the G2 **E3T host** (`e3t_zv900`, build `19109`, `ro.dji.build.version=10.00.81.84`); partition images in `~/.opendji-safe/zv900/g2_ap_partitions/` and slot-1 tree in `.../g2_ap_slot1` (`build 13472`, `10.00.79.45`).
- `P` = `/tmp/zv900/pigeon-stock/nout/normal_LRFS.rootfs` — decrypted Pigeon (G2 radio die) rootfs from `normal.img` (same build `10.00.81.84`, SHA-256 `15cf0d61…f217c6` per `findings/sdr/pigeon-zv900-architecture.md`); `P/system/lib/` etc.
- `G3-1400-LIVE` = `A/g3-1400/` live captures from G3 build `32055` (`build-info.txt`, `cmdline.txt`, `mb-sockets.txt`, `mount.txt`, `ps.txt`, `sepolicy.cil`).

---

## 0. Bottom line

1. **G3 has no published ZV902 firmware matrix.** Eight G3 release trees (`0029`, `0100`, `0200`, `0300`, `0900`, `1000`, `1300`, `1400`) exist in `A/g3-matrix`/`A/fw-*zv902`, and full Ghidra output exists only for `1400` in `A/g3-full/fw-1400zv902`. G3 `1400` is described in prose/live docs; G3 `1600` (`38460`) exists only as live observations (`sparrow2-g3-1600-variants-and-selinux.md`, analog docs) with **no archived AP rootfs, CIL file or decompiled binary**. The public `1600` package is absent from the archive.
2. **Most N3 static attack-surface structures port to G3 `1400`, many already active by default.** G3 `1400` `plat_sepolicy.cil`, `plat_pub_versioned.cil`, property/file contexts are **byte-identical** to N3 `0900`/`fw-1000`; `libduml_frwk.so` has the same `00/89` `duss_event_shell` + `msg_send` and Logic framing; `dji_sec`/`libdji_secure.so` have the same `sec_comm` subcmd switch (3 anti-rollback, 4 network/cert, 5 RPMB-clear, 6 license-auth); `/vendor/ta/` has both TA containers; `libamt_util.so`/`libfw_util_ca.so` retain the TA cmd 48 / cmd 2 wrappers. **None of the G3 live probes** (00/89 host→dji_sec chain, raw `/dev/tee0` TA invokes, `setprop` toggle, `19/31`, sys_perf, devmem reads) is archived on G3.
3. **G3 per-build delta matters:** `dji_blackbox` gains a `bb_misc_path_char_whitelist_check` only at G3 `1400`; G3 `0029`–`1300` still contain the unquoted `busybox df | grep %s` sink and are static `19/31` candidates (untested on G3). `init.e3t.usb.rc` with the `acm,adb` trigger exists from `0300` onward and is absent in `0029`–`0200`, so the `07/60..65` root vector's USB half is static no-op there. `sys_perf_monitor` appears from `0300` onward and keeps the unquoted `busybox tar -zvcf` sink.
4. **G2/ZV900 has a version-label conflict that must not be papered over.** The repo's root note calls the unit "Ver.05 = V01.05 = 10.00.70.96"; the actual host tree (`G2H`) and Pigeon rootfs (`P`) are **build `19109`, `10.00.81.84`**, which maps to public package `01.12.0000` (`assistant-2026-12-18-g2/README.md`), while slot 1 is `13472`/`10.00.79.45` (`01.10.0000`). Public `01.05` (`10.00.70.96`) is sealed `UFIE`; no static V01.05 host tree exists here. Cross-firmware claims ("analog on V01.05", "root on V01.05") are therefore **not validated on V01.05 by these artifacts**.
5. **`dev_info_enable_uart` pigeon dispatch is statically confirmed, but host-side execution is a no-op and Pigeon-side execution is unreachable from host root today.** On the G2 host (`ro.build.product=e3t_zv900`) the `e3t` branch returns 0 without writes. On Pigeon (`ro.build.product=pigeon_zv900`) the `pigeon` branch calls `busybox devmem 0xf0a410c8 32 0x00000008` and `0xf0a410cc 32 0x00000038` — the **non-production** values, unlike stock `dji_setup_uart.sh`'s production values `0x00010008`/`0x00010038`. Pigeon has no reachable shell from host `su:s0` (DUSS route returns `-1007`; Pigeon ADB off; RNDIS link down); testing the write is not meaningful/safe without Pigeon service-domain access and a physical `ttyS0` observation point.
6. **G2 O4-PHY and analog work are static/bench-partial:** O4 PHY is a static first pass only (`pigeon-o4-phy.md`, no disassembly or live probe); G2 analog was verified live only on `10.00.81.84` via volatile LK mode-0 patching, not on `V01.05`. Root persistence is the `/data/enable_uvc` marker + `start_dji_system.sh:279` → `uvc,bulk,adb`; local static tree proves the mechanism on `10.00.81.84`, while OTA carry-over to `V01.14` is EXTERNAL (OpenG2) only and local survival across OTA is UNTESTED.

---

## 1. G3 (`ZV902`) — coverage, static checks and porting checklist

### 1.1 What exists vs what is missing

| Item | Status | Evidence |
|---|---|---|
| ZV902 firmware matrix document | **GAP** — none in `findings/firmware/`; only ZV300 and ZV900 have matrix notes | `findings/firmware/README.md` |
| Archived G3 release trees | 8 versions: `0029`, `0100`, `0200`, `0300`, `0900`, `1000`, `1300`, `1400` (root trees under `A/fw-*zv902/root`; 1400 also `root_vendor`) | `A/fw-*zv902`, `A/g3-matrix/inventory.json` |
| Function-level cross-version matrix | Data exists (`A/g3-matrix/index/matrix.json`, per-version JSONs, `tasks.txt`) but is **not synthesized** into a finding; full decomp only for `1400` | `A/g3-matrix/index/matrix.json` |
| G3 `1400` static corpus | Full `A/g3-full/fw-1400zv902/<binary>/{decomp.c,index.csv}` (859 binary dirs); live captures `A/g3-1400` | `A/g3-full`, `A/g3-1400/build-info.txt` (`32055`) |
| G3 `1600` (`38460`) | **Live prose only**: variant inventory (`za530_pro`/`wm1695`), AP/L1C addresses, SELinux path matrix; **no AP rootfs/CIL/binary archive**; package not in archive | `findings/sdr/sparrow2-g3-1600-variants-and-selinux.md:3,11-43,111-142`; `findings/firmware/g3-build-support-requirements.md` |
| G3 `1400` vs `1600` build support | `g3-build-support-requirements` measures `32055`, references `35808`/`01.00.1500`; 25% of a 1400/1600 profile (kernel/init constants) unavailable because kernel is `TBIE` and root LSM blocks `/proc`, `dmesg`, `/dev/mem` (fills `0x67`) | `findings/firmware/g3-build-support-requirements.md:10-22,60-102` |

**G3 per-build static deltas (STATIC, hash/string checks in `A/fw-*zv902/root`)**

| Surface | `0029`–`0200` | `0300`–`1300` | `1400` |
|---|---|---|---|
| `bin/dji_blackbox` whitelist | absent; `busybox df \| grep %s` present | absent; same sink present | **present** `bb_misc_path_char_whitelist_check` (`0x11679c`, 376 B) + 3 call sites; sink still present but gated (`decomp.c:12695-12760,34745,34840,35841`) |
| `etc/init/init.e3t.usb.rc` / `acm,adb` trigger | **file absent** (29 rc files; `init.e3t.rc` absent) | present, `acm,adb` stanza at line 157 (33 rc files) | present (line 157) |
| `bin/sys_perf_monitor` | **absent** | present from `0300`; hash `c3a570ebd94bf75d…` for all `0300`–`1400` (differs N3 `85bd05f0…`) | present; unquoted `busybox tar -zvcf %s/%s -C %s %s` (`decomp.c:1304-1306`) |
| `etc/upgrade.json` unsigned `/cache/ota.zip` | `enable` | `enable` | `enable` (+ `enable_secure_access_ctrl=disable`, peer `0x1c04`) |
| `libdji_secure.so` | hash changes at `0300`/`0900` | `0900`–`1400` identical `a0f1e3173a1c204b…` | same |
| `libamt_util.so` / `libfw_util_ca.so` | `0300` vs `0029-0200` changes | `0900`–`1400` identical (`034268d6…` / `b35ae516…`) | same |
| `dji_sec` | per-build hashes differ | per-build hashes differ | `705358edd598b8bb…` |
| `dji_network` factory-test / `wms_feature.json` | `setenforce 0` + `feature_factory_test_server` + `feature_vcom_v3=1` present in all 8 versions | same | same |

### 1.2 N3 findings/attack surfaces → G3 porting status

| N3 finding / surface | G3 status | Evidence / notes |
|---|---|---|
| **Session root `07/60..65`** (wms factory test server) | **VERIFIED-LIVE on G3 `1400` (build `32055`)**: DUML `0x1b`/set `0x07`, ids `0x60..0x64` ACK, `0x65` disconnect → re-enum ~5 s → `adb shell id` = `uid=0 u:r:su:s0`. Static handler `setenforce 0` + `dji_engpc` present all G3 trees; `wms_feature.json` has `feature_factory_test_server=1` all 8. USB half needs `acm,adb` trigger: present `0300+`, absent `0029`–`0200` (INFERENCE no-op there). **G3 `1600` root acquisition method not recorded** in the 1600 finding (that note extracted live policy/RAM data, implying root-level access, but does not document the entry step). | `g3-root-and-comparison.md:3-7`; `A/fw-1400zv902/root/etc/init/init.e3t.usb.rc:157`; `A/fw-1400zv902/root/bin/dji_network` strings; `A/fw-0029zv902/root/etc/init/`; `sparrow2-g3-1600-variants-and-selinux.md` |
| **`dji_blackbox` `19/31` RCE** | **Closed statically at `1400`**: `bb_misc_path_char_whitelist_check` @ `0x11679c` (parse gate `decomp.c:34745`, special-store `:34840`, async gate `:35841`); `busybox df \| grep %s` at `:34865,36052` is whitelist-guarded. **`0029`–`1300` are static candidates** (same unquoted sink, no whitelist string/function); untested on G3. | `g3-full/fw-1400zv902/dji_blackbox/decomp.c`; `strings A/fw-{0029..1400}zv902/root/bin/dji_blackbox`; `g3-root-and-comparison.md:7` |
| **DUSS raw framing / Logic protocol** | **Static parity at `1400`**: `libduml_frwk.so` exports `mb_local_channel_create` `0x99b44`, `mb_local_channel_send` `0x9a2cc`, `mb_pack_message_logic` `0xa2914`, `mb_parse_message_logic` `0xa2dcc`, `duss_event_handle_one` `0x108894`, `duss_event_shell` `0x119fbc` (1176 B), `duss_event_create_dynamic_cmd_tbl` `0x115b30`; strings `/duss/mb` @ `0x1e10f0`, `%s/0x%x` @ `0x1e10e8`; parser magic `0xdead1221` and 24-byte header copy in `mb_pack_message_logic` (`decomp.c:67285`) / `mb_parse_message_logic` (`:67464`). | `A/g3-full/fw-1400zv902/libduml_frwk.so/{index.csv,decomp.c}`; compare N3 `n3-duss-raw-framing.md:15-54` |
| **`00/89` event shell + host→`dji_sec` `msg_send` chain** | **Static present**: built-in command table in `duss_event_create_dynamic_cmd_tbl` registers `PTR_duss_event_shell_00271300` under `.data` `0x2712f8 = 0x89` (same built-in key set `0x89,0x8f,0xbe,0xbf,0xfa,0x8e,0xaa,0x510005`; read from binary); `duss_event_shell` has `strcmp("msg_send")` at `decomp.c:151732` and `SHELL_MSG_SEND` strings; `dji_sec` wrapper `sec_comm_command_handler` @ `0x105fdc` (600 B); `libdji_secure` `sec_cmd_comm_event_handler` @ `0x17bec` (424 B) with switch **3=antirollback_write, 4=network, 5=rpmb_clear, 6=license_auth** (`decomp.c:11024`); `dji.json` has `sec_service/mb_route_table/SEC` (`host glass index 4` = `0x1c04`) and `upgrade.json` `secure_access_peer=0x1c04`. G3 live 1400 socket list already contains `@/duss/mb/0x1c04`, `0x1c01`, `0x1c02`, `0x1c05`, `0x1d02`, etc. **No live 00/89 probe on G3**; receivers (`0x1f`/`0x5d` on N3) not mapped on G3; raw `su:s0` send not tested live. | `A/fw-1400zv902/root/lib64/libduml_frwk.so` `.data` @ `0x2712f8`; `g3-full/.../libduml_frwk.so/decomp.c:148831,151614`; `g3-full/.../dji_sec/decomp.c:2682`; `g3-full/.../libdji_secure.so/decomp.c:11024`; `A/g3-1400/dji.json`; `A/g3-1400/mb-sockets.txt:6-9`; `g3-1400/ps.txt` (ps filtered from root; sockets are direct evidence) |
| **Raw DUSS socket from `su:s0`** | **Static parity with N3 block**: G3 `plat_sepolicy.cil` is byte-identical to N3 `0900` (`sha256 159cd277…c6f172ba6`); there is **no** `(allow su … unix_dgram_socket (sendto))` (only `allow dji_domain su` at `:5594`, `allow domain su` at `:5781`); vendor policy adds no `su` rules. `dji_services` **can** sendto `dji_domain` (`vendor_sepolicy.cil:1489`) but has no execute on `system_data_file` (`:1505`), matching N3's probe-exec limitation. Expected EACCES from `su:s0`; not live-tested on G3. | `A/fw-1400zv902/root/etc/selinux/plat_sepolicy.cil`; `root_vendor/etc/selinux/vendor_sepolicy.cil`; `n3-duss-raw-framing.md:91-115` |
| **Property-gated root daemons** | **Already default-on in G3 `1400`**: `product_config.sh:168-180` sets `dji.sec_service=1`, `dji.upgrade_service=1`, `dji.agent_service=1`, `dji.amt_service=1`, `dji.ftpd_service=1`, `dji.sdrs_agent_service=1` from `start_dji_system.sh` (`boot_config service`, line 29); live sockets confirm `0x1c04`/`0x1c02`/`0x1c01`/`0x1c05` already up. SELinux allows `su` to set `dji.*` (`plat_sepolicy.cil:10824` `system_prop property_service set`) and `ctl.*` (`:10832`), and `su` has full `system_data_file` RW + execute (`:10778-10781`). `dji_sec.rc`/`dji_amt.rc`/`dji_upgrade.rc` are textually identical to N3. Live `setprop dji.sec_service` toggle not tested on G3. | `A/fw-1400zv902/root/bin/product_config.sh:150-180`; `root/bin/start_dji_system.sh:29`; `A/fw-1400zv902/root/etc/init/dji_{sec,amt,upgrade}.rc`; `plat_sepolicy.cil` lines above; `A/g3-1400/mb-sockets.txt` |
| **TA1 (AMT) / TA2 (fw-verify)** | **Static present, different binaries**: `A/fw-1400zv902/root_vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (284,384 B, sha `72608305…`, `PRAK`/`TBIE`, name `teeta`) and `09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (203,296 B, sha `b6adddde…`, name `djita`). `dji_sec` needs `libdji_secure.so`, `libamt_util.so`, `libfw_util_ca.so` (hashes above); `libamt_util.so` `cloud_get_device_secret` @ `0x109124` invokes **TA cmd 0x30, paramTypes `0xee1`** (same as N3 cmd 48); `libfw_util_ca.so` `fw_util_verify_load2ion` @ `0x10160c` invokes **cmd 2, paramTypes `0x11df`** (same as N3 TA2 verify). `tee-supplicant`, `libteec.so` present. G3 `plat_sepolicy.cil:10788` `(allow su device (chr_file …))` gives the same device-label path N3 used to open `/dev/tee0` (N3 T07: `/dev/tee0` is labeled `device`, not `tee_device`). **GAPS:** no live `/dev/tee0`/TA invoke on G3; G3 TA container hashes differ from N3 (`b60ae340…`/`1bc92808…`), so command/layout parity is not proven for all commands; no `/factory_data/device.p12` in the archive (factory partition not pulled); `libamt_util.so` only verified statically for cmd 48 here, other wrappers not re-disassembled. | `A/fw-1400zv902/root/{lib64,bin}`, `root_vendor/ta`; `g3-full/fw-1400zv902/libamt_util.so/decomp.c:5840`; `libfw_util_ca.so/decomp.c:724`; `plat_sepolicy.cil:10788`; `n3-tee-amt-ta.md`; `n3-tee-fw-verify-ta.md`; `n3-explore-optee-supplicant.md:0.1-0.6` |
| **`sys_perf_monitor` / hook persistence** | **Static present from G3 `0300`**: `sys_perf_monitor` service in `init.e3t.rc:54` (`user root`, `seclabel u:r:dji_services:s0`), started by `dji_e3t_platform_config.sh:302 start sys_perf_log`; `decomp.c:1304` builds `busybox tar -zvcf %s/%s -C %s %s` unquoted and `:1306 system(...)`; hook name `ktop.log.` at `:1842`. Hash differs from N3 (`c3a570eb…` vs `85bd05f0…`). **No live G3 sys_perf hook test**; G3 `1600` binary unavailable. | `A/fw-1400zv902/root/etc/init/init.e3t.rc:54`; `root/bin/dji_e3t_platform_config.sh:302`; `g3-full/.../sys_perf_monitor/decomp.c:1304-1306,1842`; `g3-root-and-comparison.md:7` |
| **UART / `dev_info_enable_uart` / devmem** | `dev_info_enable_uart` @ `0x120a0` (288 B) in G3 `libdji_secure.so`: `property_get("ro.build.product")` → `pigeon` / `e1e` / `eagle` / `eagle2` / `e3t`; G3 product `e3t_zv902` takes the `e3t` path and returns 0 with **no `system()` call** (`decomp.c:6608-6685`). No `devmem` call on G3 host from this helper. G3 host DT: 4 UARTs, three enabled (`f8020000`, `f8022000`, `f8025000`; `f8021000` disabled) (`sparrow2-g3-live-surface-scan.md:58-68`); `/dev/ttyS1` is the radio-die console (`g3-root-and-comparison.md:34`, `sparrow2-architecture.md`). `/dev/mem`: G3 `1400` live scan reports strict-devmem/`Bad address`; `32055` support note reports constant `0x67` fill; only N3 AP DRAM is recorded readable (`sparrow2-maskrom-and-bootrom.md:112-124,152`). **No G3 read of `0xf0a410c8/cc` (Bus-error expectation is N3-only measurement).** | `g3-full/.../libdji_secure.so/decomp.c:6608-6685`; `sparrow2-g3-live-surface-scan.md:58-68,85-94`; `g3-build-support-requirements.md:60-71` |
| **Display / analog** | Already heavily applied to G3: Sparrow2 SDR analog live on `1400`/`1600`, `RXDFE0..3`, Band 4 expansion, `za530_pro`/`wm1695` addresses, Iris6/CPLD/dual-OLED maps; G3 `1600` live analog documented in `analog-receive-cycle.md`/`analog-intake-chroma-snr.md`. Remaining G3 gap is static coverage of `1600` binaries/rootfs (none archived), not the analog surface itself. | `g3-root-and-comparison.md:27-51`; `sparrow2-g3-1600-variants-and-selinux.md:47-107`; `analog-receive-cycle.md`; `analog-intake-chroma-snr.md:623,701` |
| **N3-only boot/perma-root vectors** (`/vendor/default.prop` `ro.boot.init_rc`, `gps.default.so` carrier, `0x54/0x30` md-upgrade, `agent_internal_script_upgrade`, `/cache/upgrade_test`, `0x00/0x89` etc.) | **Not ported/assessed in this task** except: `gps.default.so` boot vector exists on G3 `1400` (`g3-root-and-comparison.md:55-61`, `libduml_hal.so` literal + `dlopen`, `18`-byte swap window; not implemented); G3 `su` cannot write `/vendor` (verity B-slot) and `/data` policy boundaries are in `sparrow2-g3-1600-variants-and-selinux.md:111-142`. `0x54/0x30`/agent sink/`/vendor` hook status on G3 is **GAP**. | `g3-root-and-comparison.md:55-61`; `sparrow2-g3-live-surface-scan.md:85-94` |

### 1.3 Static checks possible from the available G3 archives

Already done in this pass (all **STATIC**):

- `libduml_frwk.so` `1400`: exported symbol addresses (`readelf -Ws`) for `duss_event_shell` `0x119fbc`, `mb_pack_message_logic` `0xa2914`, parser magic/struct; `.data` built-in key `0x89` at `0x2712f8`; socket name strings `/duss/mb`, `%s/0x%x`; `msg_send` subcommand present.
- `dji_sec` `1400`: `sec_comm_command_handler` @ `0x105fdc`; `libdji_secure` `sec_cmd_comm_event_handler` @ `0x17bec` switch 3/4/5/6; `dev_info_enable_uart` e3t no-op.
- TA clients `1400`: `libamt_util` cmd 48 (`0x30`, `0xee1`) and `libfw_util_ca` cmd 2 (`0x11df`); TA container headers/hashes/names.
- SELinux `1400`: full `root/etc/selinux/plat_sepolicy.cil` (not `A/g3-1400/sepolicy.cil`, which is only a copy of `vendor_sepolicy.cil`, sha `552e5c7c…`); hash equality of plat policy/contexts with N3 `0900`/`fw-1000`; vendor policy diff (G3 only adds domains such as `dji_ml`, `dji_nn_server`, etc.).
- Per-build hashes/strings across `0029`–`1400`: `dji_blackbox` whitelist only at `1400`; `sys_perf_monitor` `0300+`; `init.e3t.usb.rc` `0300+`; `dji_sec` per-build; `libdji_secure`/`libamt_util`/`libfw_util_ca` stable from `0900`; `upgrade.json` unsigned-enabled all builds.
- Live-socket/ps/policy captures in `A/g3-1400`: `@/duss/mb/0x1c04` and peers present; `build-info 32055`; `cmdline` `mp_state=production … secure_debug=0 slot_suffix=2`.

Still only possible offline (candidate checks, not done here):

- Full `dji_blackbox` `0029`–`1300` decomp/diff to prove the `19/31` parse gate/async gate has no other sanitizer and to produce exact byte-level evidence for those versions (currently string-level inference).
- `dji_sys` static search for `0x54/0x30` md-upgrade / SWARM handler and `dji_agent` `agent_internal_script_upgrade` sink on G3 `1400` (check whether N3 perma-root sinks exist on G3 at all).
- G3 `1400` `libamt_util.so`/`libfw_util_ca.so` complete wrapper command-ID map (only cmd 48 / cmd 2 verified here; N3 wrapper list is known).
- G3 `1400` `libduml_frwk.so` `mb_local_channel_*`/`duss_event_handle_one` behavior parity at instruction level (symbol/struct/string parity already shown).
- G3 `1400` `dji_sec` `sec_comm` enable condition (`proj_sec_comm_info` source) and ops-table registration matching `n3-property-gated-daemons.md` §3; `dji_sec` `0x01/0x0e/0x36` handler IDs on G3.
- G3 `1400` `vendor_sepolicy.cil` full diff against N3 vendor policy (key rules checked; full delta not enumerated).
- G3 `1400` `sys_perf_monitor` hook filename/directory logic and `update_sys_perf_path` comparison against N3 `decomp-rest/sys_perf_monitor.c`.

### 1.4 G3 porting checklist (prioritized)

**P0 — static, no hardware**

1. Finish the G3 `00/89` → `dji_sec` static route map: `A/g3-1400/dji.json` `sec_service/mb_route_table/SEC` (`host=glass, index=4` → `0x1c04`); locate the G3 DUML receivers that register the built-in `00/89` shell (check `dji_sys`/`dji_blackbox`/`dji_sec` registrations analogous to N3 receivers `0x1f`/`0x5d`); confirm G3 `dji_sec` `sec_comm` enable gate. **Do not send `00/89 msg_send` bursts or `route_control`/`00/8f`/`51/05` live without the N3 H5 transport-drop hazard gate** (`n3-operational-hazards.md:24`, `n3-duss-raw-framing.md:189-192`).
2. Complete G3 TA wrapper parity map (`libamt_util.so` cmds 24/48/61/62 etc.; `libfw_util_ca.so` cmds 1–6) and check whether the G3 TA containers' differing hashes change any contract (container names already match N3: `teeta`/`djita`).
3. Diff G3 `0029`–`1300` `dji_blackbox` against N3 `0900`/`fw-1000`: confirm the `19/31` sink path and absence of whitelist at function level; produce a static test target list if a G3 unit on those builds ever lands.
4. Check G3 `dji_sys`/`dji_agent` for N3's other perma-root sinks (`0x54/0x30`, `agent_internal_script_upgrade`) and G3 `1400` `dji_sys`/`libduml_hal` `/vendor` init hook / `gps.default` path; check `/vendor/default.prop` and init parsing on G3 `1400`.
5. Audit `sys_perf_monitor` G3 `1400` `decomp.c:1615-1842` hook path/name logic vs N3; determine whether G3's `dji_services` can create `/blackbox/system/sys_perf/*` hooks (G3 `su`/`dji_services` rules already extracted in `sparrow2-g3-1600-variants-and-selinux.md:111-142`).

**P1 — hardware/read-only (only if a G3 unit is authorized; not done here)**

6. On G3 `1400` root ADB (`su:s0`): confirm `getprop ro.build.product/build.version`, `dji.sec_service`, `/proc/net/unix` `@/duss/mb/*`; read `/vendor/ta` headers/hashes; test `/factory_data/device.p12` presence; read-only `/dev/tee0` open + `TEE_IOC_VERSION` and (only read-only, non-destructive TA cmds 3/35/87/24/48 controls) if TEE is present — follow `n3-tee-amt-ta.md` controls and never run cmds 6/7/17/61/62-write/64/111/88.
7. Read-only `busybox devmem 0xf0a410c8 32` / `0xf0a410cc 32` on G3 (expect Bus error or 0x67-like fill per e3t evidence; **no writes**); capture `/proc/device-tree` UART nodes; do not write pinmux.
8. G3 `1600` (`38460`): pull (read-only, if available) `/system/etc/selinux/{plat_sepolicy.cil,plat_property_contexts,plat_file_contexts}`, `vendor_sepolicy.cil`, `libduml_frwk.so`, `dji_blackbox`, `sys_perf_monitor`, `dji_sec`, `libdji_secure.so`, `libamt_util.so`, `libfw_util_ca.so`, `/vendor/ta/*`, `/vendor/default.prop`, and record the root entry method actually used on 38460; compare hashes/functions with `1400`; pull `/factory_data/device.p12` only if authorized and preserve hash.

**P2 — hardware/write-gated (explicit authorization + recovery plan required; never in this task)**

9. Only after hazard review: test `00/89` host→`dji_sec` on G3 in a short, bounded single `msg_send` (inert `cid=0x36 subcmd=0` first), with USB re-enumeration recovery ready; do not use `route_control`.
10. Only after H4 recovery plan: G3 `sys_perf` hook persistence test or `/vendor` boot vector (not implemented today; G3 `gps.default` boot vector requires backup-first/MD5/revert per `g3-root-and-comparison.md:61`).

---

## 2. G2 / ZV900 (`Pigeon` + E3T host)

### 2.1 Version reconciliation and static artifacts

| Item | Evidence |
|---|---|
| Public root vector target: `V01.05` / `10.00.70.96`, `V01.14` (`10.00.81.97`) patched; GxVRX gate reads version minor at reply offset 19 (`00/01` 22-byte reply) | `findings/root-and-security/zv900-goggles2-recon.md:17-19,37-58`; `EXTERNAL` (GxVRX/OpenG2) |
| Actual bench/static host tree: `e3t_zv900`, Android `19109`, `ro.dji.build.version=10.00.81.84`, `ro.build.product=e3t_zv900`; Pigeon rootfs build `19109`/`MDB08M`; slot-1 tree `13472`/`10.00.79.45` | `G2H/system/build.prop`, `G2H/vendor/default.prop`; `P/system/build.prop`; `.opendji-safe/zv900/g2_ap_slot1/system/build.prop`; `findings/firmware/zv900-firmware-matrix.md:43-49` |
| Public assistant archive: 15 packages `01.01`–`01.15` (adds `01.11`, `01.12`, `01.14`, `01.15`); `01.05` = `10.00.70.96`, **`01.12` = `10.00.81.84`**, `01.13` = `10.00.81.94`, `01.14` = `10.00.81.97`; all `IM*H` v2 `PRAK`/`UFIE`, no public key opens them | `A/firmware-archive/assistant-2026-12-18-g2/README.md:8-36`; `zv900-firmware-matrix.md:131-166,169-200` |
| The prose "Ver.05 = V01.05 = 10.00.70.96" conflicts with the live/static tree's `10.00.81.84`; `STATUS.md` confirms the rooted bench unit is `10.00.81.84` and calls `01.05` the known vulnerable target/`01.14` patched. **Treat the bench unit as `01.12`-generation (`10.00.81.84`), not V01.05**, until a V01.05 unit/tree is actually examined. | `.opendji-safe/zv900/STATUS.md:1-40`; `BRIEFING_ANTIGRAVITY.md:22-31,60`; `zv900-goggles2-recon.md:39-41` |

### 2.2 `dev_info_enable_uart` — exact static dispatch map (N3/G3/G2 host/Pigeon)

N3 reference: `libdji_secure.so` `0x22b60` (N3) dispatches on `property_get("ro.build.product")` by `strstr` (`n3-property-gated-daemons.md:136-157`).

| Target | Function / strings | Dispatch result |
|---|---|---|
| **G2 host E3T** (`G2H/system/lib64/libdji_secure.so`) | `dev_info_enable_uart` @ **`0xff6c`**, size 288 (AArch64 dynsym); strings `ro.build.product` @ `0x45a1e`, `pigeon` @ `0x45a31`, `busybox devmem 0xf0a410c8 32 0x00000008` @ `0x45a38`, `…cc 32 0x00000038` @ `0x45a60`, `e1e`/`eagle2`/`eagle`/`e3t` branches. Disassembly confirmed same branch order: pigeon→c8/cc; e1e→84/88; eagle2→no writes; eagle→84/88; **`e3t`→return 0, no `system()`**; unknown→1. Host `ro.build.product=e3t_zv900` → **`e3t` branch = no writes**. `dji_sec` imports it (`R_AARCH64_ABS64` reloc at `0x215b8`), but the branch is a no-op. | **STATIC** `G2H/system/lib64/libdji_secure.so`; `G2H/system/build.prop` |
| **G2 Pigeon die** (`P/system/lib/libdji_secure.so`) | `dev_info_enable_uart` @ **`0x12160`** (Thumb; dynsym `0x12161`, size 232); strings `ro.build.product` @ `0x2bdd7`, `pigeon` @ `0x2bdea`, `busybox devmem 0xf0a410c8 32 0x00000008` @ `0x2bdf1`, `…cc 32 0x00000038` @ `0x2be19`; disassembly: `ldr` literal pool at `0x12220/0x12224`, `blx <strstr>`, pigeon branch calls `system()` twice then returns 0; e1e/eagle call other devmem pairs; eagle2 returns non-zero; e3t returns 0 (no writes); unknown returns 1. Pigeon `ro.build.product=pigeon_zv900` **contains substring `pigeon`** → would execute `busybox devmem 0xf0a410c8 32 0x00000008` and `0xf0a410cc 32 0x00000038`. | **STATIC** `P/system/lib/libdji_secure.so`; `P/system/build.prop` (`ro.build.product=pigeon_zv900`); `P/system/lib/libdji_secure.so` strings/disasm |
| **Stock Pigeon UART script** (`P/system/bin/dji_setup_uart.sh`) | If `/proc/cmdline` contains `mp_state=production`: writes `0xf0a410c8 = 0x00010008`, `0xf0a410cc = 0x00010038`; else writes **`0x00000008`, `0x00000038`** (the same non-production values as `dev_info_enable_uart`). Service `dji_console` in `P/init.rc:271` runs this script. | **STATIC** `P/system/bin/dji_setup_uart.sh`; `P/init.rc:196-204,271-275` |
| **Pigeon `dji_sec` / startup** | `dji_sec` imports `dev_info_enable_uart` (`UND` PLT `0x10cc`, `R_ARM_ABS32` at `0x7abc`); `P/system/bin/start_dji_system.sh:52` does `setprop dji.sec_service 1`, so `dji_sec` normally runs on Pigeon. No direct `bl/blx 0x10cc` was found in stripped disassembly; the reference sits in a relocation/data table — **caller/trigger not reconstructed** (INFERENCE: indirect callback/ops table). | **STATIC** `P/system/bin/dji_sec` (`readelf -Ws/-r`), `P/system/bin/start_dji_system.sh:52` |

**Consequence:** On Pigeon, `dev_info_enable_uart` would overwrite the production UART-mux words (`0x00010008`/`0x00010038`) with non-production words (`0x00000008`/`0x00000038`) — it would **clear bit 16** relative to stock production `dji_setup_uart.sh`. Whether that routes the `ttyS0` console, changes pad function, or only changes debug/log routing is **not established** from static artifacts. On the host (e3t), the same symbol is a no-op and any host-side `devmem` test of `0xf0a410c8/cc` would test the wrong SoC (N3 e3t reads return Bus error; `n3-property-gated-daemons.md:47-50`).

### 2.3 Pigeon UART console findings and whether a live test is safe/meaningful

**Existing preserved findings (VERIFIED-LIVE / STATIC from `pigeon-zv900-architecture.md` and `pigeon-sdr-command-map.md`):**

- Pigeon kernel cmdline: `console=ttyS0,921600`; `service console /system/bin/sh` on `/dev/console` = Pigeon **`ttyS0`** (UART5 `f0a05000`), root shell `u:r:shell:s0` (`pigeon-zv900-architecture.md:138-148,345-354,458-460,679-682`; `pigeon-sdr-command-map.md:210-211`).
- Host `/dev/ttyS1` at 921600 is wired to Pigeon **`ttyS1`** (UART0 `f0a00000`, the `sec-console-1` log link), **not** `ttyS0`.
- Writing `id` to host `ttyS1` and to `ttyS0`/`ttyS2`/`ttyS4` produced **no shell output** on the bench (`pigeon-zv900-architecture.md:144-148,860-862`; `pigeon-sdr-command-map.md:341-342`).
- The Pigeon LK log console is the OP-TEE ramconsole, not a UART; the DTB marks `uart2@f0a02000` as `console` @921600 while cmdline says `ttyS0` (UART5); host `ttyS1` is Pigeon UART0. A candidate console UART exists outside the host-exposed set but there is **no evidence it is reachable** on host `ttyS0/1/2/4` (`pigeon-zv900-architecture.md:212-216`).
- `P/system/bin/test_uart` exists (links `duss_hal_uart_read/write`), but no live result is archived; `dji_setup_uart.sh` writes the same `0xf0a410c8/cc` block (`pigeon-sdr-command-map.md:211`).

**Is a live test safe/meaningful?**

- **From the G2 host (`su:s0` in `e3t_zv900`)**: **not meaningful** — the host is a different SoC and its `libdji_secure.so` `e3t` branch does not execute any `devmem` write; `dji_mb_ctrl`/`duss_shell` from host `su:s0` returns `-1007` because the route table/channel belongs to the `dji_sdrs_agent`/`dji_sys` service domain (`pigeon-zv900-architecture.md:560-600`; `STATUS.md:24-30`).
- **From Pigeon**: there is currently **no reachable Pigeon shell** — Pigeon `adbd` is disabled by production `setup_usb.sh`, RNDIS link did not come up after stopping the agent, and host root cannot use the DUSS route (`pigeon-zv900-architecture.md:627-656`; `STATUS.md`). Gaining Pigeon shell requires Pigeon service-domain exec (not yet obtained) or the volatile LK mode-0 patched `normal.img` path (bench plan, not executed). A `devmem` **write** would also flip production UART mux values and could disrupt the only wired host↔Pigeon `ttyS1` log link, with no physical `ttyS0` observation point; recovery would require re-running the volatile `brload`/LK flow (`gpio0` reset). Therefore: **do not run the write live now.** If a Pigeon shell is ever obtained, first do **read-only** `busybox devmem 0xf0a410c8 32` / `0xf0a410cc 32` and confirm current values, and only test the write with a physical `ttyS0`/pad observation plan and explicit authorization.

### 2.4 Other G2 gaps

**O4 PHY (`findings/o4/pigeon-o4-phy.md`, STATIC, 2026-12-17)**

- Source: live-rooted ZV900 `cp.img` pull, decrypted with public `TBIE-2020-02` (`plain_cksum 0x8c8a192a` verified). `X450` = sync/channel-estimation (`XC4500_0`), `X451` = MIMO demod (`XC4500_1`), `RTOS` = P1 scheduler + `P_DIAG_HLC_ACCESS_MEMORY_REQ` / `RRC_ACCESS_MEMORY_REQ`; numerology table at X450 `0x58030` (FFT 128…4096; beyond LTE), shared vocabulary/codebase with N3 Sparrow2 DSP table at `0x2f774` (FFT 64…8192). `PHYS` (8,192 B) and `RFNV` (65,536 B) decode pending.
- **GAPS/requirements:** CEVA `XC4500` ISA tooling (Sparrow2 CEVA-X decoder does not apply); live probe path through `dji_hdvt_gnd` + Pigeon RTOS memory-access protocol requires Pigeon service-domain access (host `su` route fails `-1007`); `PHYS`/`RFNV` decode; 40C3 cross-check; air-unit `za530_pro dsp` and `za530_lite l1c` are sealed under all six public TBIE keys (`pigeon-o4-phy.md:121-131`). No disassembly or live O4 PHY run has been done.

**Analog pipeline on root V01.05**

- `docs/guides/g2-analog.md` records live G2 analog **on `10.00.81.84` only (2026-12-13/14)**: volatile LK mode-0 (`0x214`, `modem-pub_key` omitted) via `pigeon_patch_analog.py` + `sdr/pigeon_bringup.py` (`--restore` returns stock); read-only RTA7 hook → IQ8 ring `0x0F000000`; Pigeon AP0 FM-S8 → raw USB `bulk10`; host `pigeon_sdr_daemon` 16-URB usbfs; Route C `VIDEO0` (`plane_id=4`, `ARGB8_I32=20014`, 1920×1080) + `mod_sdr_view`/`mod_display_hook`; live NTSC `rows=240,color=1`; full-screen soak `1860+` frames.
- **GAPS:** cross-firmware run on V01.05 / `10.00.70.96` is **untested** and no V01.05 Pigeon images are in the offline packages; `pigeon_patch_analog.py` targets `10.00.81.84` `cp.img` (`sha256 bbe8d7d5…`); runtime CEVA `X164` frequency change without LK reload still open; stock `libOmxMdcSenderSink` liveview injection path open; 5.8 GHz search lists/channel tables (`0x0E8DDC..`, `0x0E8C24..`, `0x0E8CA4..`, `0x2BEDDC..`) and `7.68 MS/s` mode behind `--lock-all-tables`/`--7m68` remain unverified live (`docs/guides/g2-analog.md:28-36`). Host-root alone cannot perform this (Pigeon service-domain blocker).

**OTA / root persistence**

- **Marker mechanism (STATIC on `10.00.81.84`)**: `G2H/system/bin/start_dji_system.sh:279-281` checks `/data/enable_uvc` and runs `test_usb_property.sh 1 &`; `G2H/system/bin/test_usb_property.sh:8-11` sets `sys.usb.config none` then `uvc,bulk,adb`; `G2H/system/etc/init/init.e3t.usb.rc:157-165` starts `adbd` and sets gadget idProduct `0x0021`. The SSID injection planted `/data/enable_uvc`; a DUML reboot brought up `2ca3:0021` with ADB `uid=0 u:r=su:s0` (VERIFIED-LIVE 2026-12-16, `zv900-goggles2-recon.md:52-58`). `sys_perf` is dead on `10.00.81.84` (`STATUS.md:24-25`; `pigeon-zv900-architecture.md:689`); `dji_blackbox` `19/31` has no `%s` df sink on host (`G2H/system/bin/dji_blackbox` strings; `G2H/system/etc/dji.json` 0 `log_export`) and Pigeon's 9 `log_export` second-order sink is not reachable from host `su` (`pigeon-zv900-architecture.md:686-706`).
- **Default-on service surface**: host `start_dji_system.sh:183-192` sets `dji.system_service`, `dji.sec_service`, `dji.upgrade_service`, `dji.agent_service`, `dji.amt_service`, `dji.ftpd_service` = 1; Pigeon `start_dji_system.sh:52-54` sets `dji.sec_service`, `dji.amt_service`, `dji.sdrs_log_service` = 1 and starts `tee-supplicant` (`:5`). G2 host `plat_sepolicy.cil` extracted read-only via `debugfs` from `p14_system_2.img` has the same `su` property rules (`allow su system_prop (property_service (set))` line 10801; `ctl_default_prop` line 10809; `system_data_file` RW+execute lines 10755-58; `device chr_file` line 10765) and **no `su`→`dji_domain` unix-dgram sendto** — static identical to N3's raw-DUSS block; not live-tested on G2. Host vendor policy allows `dji_sec`/`dji_amt` sendto `dji_domain` and `dji_sys` dgram socket; `dji_sec`/`dji_amt` are already running.
- **OTA/package status**: `G2H/system/etc/upgrade.json` enables unsigned `/cache/ota.zip` (`need_set_upcenter_unsigned_package_name=enable`), same pattern as N3/G3; `G2H/system/xbin/dji_update_engine` (1,883,408 B) exists; all 15 public packages have `antirollback=0`/`enforce=0` and main module `PRAK`/`UFIE`; device-level RPMB counter/TEE gate is the real floor (`zv900-firmware-matrix.md:52-86,131-166`). Local archive proves A/B slots: slot-1 `10.00.79.45` (`01.10`), slot-2 `10.00.81.84` (`01.12`). External OpenG2 claims root was carried to `V01.14` by an official update using the marker path (`pigeon-zv900-architecture.md:703-706,719`); local finding says marker survival across firmware updates is unknown and warns **do not update over a rooted goggle** (`zv900-goggles2-recon.md:80-86`). No local OTA/flashing test was done; downgrade/RPMB unverified.
- **Pigeon persistence**: Pigeon has no persistent patch; analog uses volatile LK mode-0 (`0x214`, `modem-pub_key` omitted), restored by `--restore`/re-brload (`docs/guides/g2-analog.md:19`; `pigeon-zv900-architecture.md:665-677`). Flashing a patched `normal.img` via fail-open LK is a bench plan only, never executed.

**TA / AMT / TA2 on G2 (STATIC)**

- Host `G2H/vendor/ta/`: `09db16c0…ta` 203,296 B sha `84d83db5…` name **`djita`**; `e91c9402…ta` 263,296 B sha `aaf3b6dd…` name **`djita`** (!). G3/N3 TA1 container is `teeta` 284,384 B; G2 host TA1 differs in size, hash and header name. Pigeon rootfs `P/vendor/ta/` has only `e91c9402…ta` 175,328 B sha `9791c4af…` name **`djita`** (no separate 09db container file in Pigeon rootfs).
- Wrappers present: `G2H`/Pigeon `libamt_util.so` `cloud_get_device_secret` (`0x7dd8` host / `0x5e79` Pigeon) invokes **cmd 0x30** with paramTypes **`0xee1`**; `libfw_util_ca.so` `fw_util_verify_load2ion` (`0x124c` host / `0x12a9` Pigeon) invokes **cmd 2** with paramTypes **`0x11df`** (disassembly immediates confirmed). `dji_sec` and `libdji_secure.so` export `sec_cmd_comm_event_handler`; `dji_sec` strings include `[SEC comm] sec_comm isn't enabled` etc.
- **GAPS:** no live `/dev/tee0`/TA probe or `/factory_data/device.p12` pull on G2 is recorded; Pigeon TA2 container (if any) is not in `/vendor/ta` (could be embedded/sealed in TZOS); TA2 name-binding oracle would see `djita` for both G2 host TA containers, not N3's `teeta` for TA1; G2 subcmd switch and other TA wrapper IDs were not fully disassembled here. Treat all destructive TA cmds (6/7/17/61/62-write/64/88/111) as off-limits.

### 2.5 G2 prioritized checks

**Static now (no hardware):**

1. Finish G2 host/Pigeon TA wrapper maps: all `libamt_util.so`/`libfw_util_ca.so` cmd IDs/paramTypes and `libdji_secure.so` `sec_cmd_comm_event_handler` subcmd switch; compare `G2H` vs Pigeon; verify G2 host `dji_sec` `sec_comm` enable and ops tables; check host/Pigeon `duss_event_shell` (host `0xcce44`, Pigeon `0x8ffc5`) command tables and `dji.json` `sec_service` route (`host=glass, index=4` on the host at `G2H/system/etc/dji.json:1640-1644`; `host=ve_gnd, index=5` on Pigeon at `P/system/etc/dji.json:927-931`) to see whether a `00/89 msg_send` path to host/Pigeon `dji_sec` exists in principle.
2. Static Pigeon `dji_sec` call-graph for `dev_info_enable_uart` (data relocation at `0x7abc`; find indirect caller/trigger), and map `0xf0a410c8/cc` bits against DTB/pinctrl/`test_uart`; determine what bit 16 does and whether a Pigeon read-only probe is worthwhile.
3. Static `dji_amt` AMT `cmdstr`/`popen` path and `dji_blackbox` `log_export` second-order sink on G2 host vs Pigeon (host 0 `log_export`, Pigeon 9; reachability requires Pigeon service-domain).
4. Static OTA/root persistence: parse `g2_ap_partitions/p2_env.img` read-only to confirm active slot / `unrd` state; compare G2 `dji_update_engine` recovery/RPMB flow with N3 `update-engine-repair.md`; check whether `start_dji_system.sh:279` marker path runs before/after `setup_usb.sh` no-adb composition and whether any update script touches `/data/enable_uvc`.

**Read-only hardware (requires operator authorization; not done here):**

5. G2 host root ADB (`su:s0`): `getprop ro.dji.build.version`, `/proc/cmdline`, `/proc/net/unix` DUSS sockets, `/dev/tee0`/`/dev/teepriv0` `stat`/open VERSION read-only, `/vendor/ta` readability/hashes, `/factory_data/device.p12` existence/hash, `unrd` reads only. Do **not** send `00/89` bursts/`route_control` without transport hazard review; do **not** run TA write commands.
6. Pigeon read-only (needs Pigeon service-domain exec or volatile LK patched `normal.img` first): read `busybox devmem 0xf0a410c8 32`/`0xf0a410cc 32`, capture host `/dev/ttyS1` log, inspect `/proc/device-tree` UART nodes; **no devmem write** without a physical `ttyS0` observation plan.
7. O4 PHY live read: requires Pigeon service-domain access to `dji_hdvt_gnd` `SDR_AP_CMD_SDR_DEBUG_READ/WRITE`; read-only memory dump only, after static XC4500 mapping.

**Hardware/write-gated (never in T13):** Pigeon patched `normal.img` fastboot flash, `flash:modem-pub_key`, any OTA/downgrade, any Pigeon register write, any TA state-change command.

---

## 3. Consolidated gap register

| # | Gap | Impact | Next check | Hardware needed? |
|---|---|---|---|---|
| G1 | No ZV902 firmware matrix finding; G3 `1400` full decomp only, `1600` (`38460`) no archived binaries/CIL/package | N3-derived static claims cannot be certified for G3 `1600`; per-version G3 security deltas mostly unaudited | Write ZV902 matrix from `A/g3-matrix` + pull `1600` read-only files if unit available | For `1600` yes; `0029`–`1400` static no |
| G2 | G3 `0029`–`1300` `dji_blackbox` lacks whitelist but still has `df \| grep %s` | Static `19/31` candidate on older G3; untested | Decomp/diff those builds; live check only if unit on old build | Static no |
| G3 | G3 `1400` live `00/89`→`dji_sec`, raw TA invokes, `setprop` toggle, devmem reads, sys_perf hooks never run | Static parity only; receiver IDs/TA layouts not live-confirmed on G3 | Read-only live probes + single bounded `msg_send` under hazard gate | Yes |
| G4 | G3 `/dev/tee0` presence and `device.p12` not in archive; TA payload hashes differ from N3 | TA oracle/command map may differ | Read-only TEE VERSION / non-destructive reads on G3 `1400`; pull factory data only if authorized | Yes |
| G5 | G3 `/dev/mem` evidence conflicts (`Bad address`/`0x67` fill); no G3 `0xf0a410c8` read | UART/devmem vector state on G3 unknown; helper is e3t no-op | Read-only devmem read + DT UART census on G3 | Yes |
| G6 | G2 "root V01.05" claim conflicts with actual `10.00.81.84` (`01.12`) host/Pigeon trees; no static V01.05 tree | V01.05 analog/OTA/root claims unvalidated | Obtain V01.05 package key or a V01.05 unit read-only; update version wording | For live V01.05 yes; otherwise key/artifact |
| G7 | G2 Pigeon `dev_info_enable_uart` would write non-production mux (`0x08/0x38`) vs stock prod (`0x00010008/0x38`); caller unresolved; Pigeon shell unreachable | Cannot safely/meaningfully test live from host; risk of UART/log link disruption | Static caller/bit analysis; read-only Pigeon devmem read only after Pigeon shell exists | Yes (Pigeon access + physical UART observation) |
| G8 | G2 O4 PHY static first pass only; `za530_pro`/L1C2 sealed | No live PHY table map; no air-side bw tables | XC4500 tooling; Pigeon service-domain live probe; decode PHYS/RFNV | Yes for live probe |
| G9 | G2 analog verified only on `10.00.81.84`; V01.05 untested; runtime X164 freq change/`libOmxMdcSenderSink` open | Cross-version porting not proven | Re-run analog plan on V01.05 unit/Pigeon images if available; static diff Pigeon images | Yes |
| G10 | G2 OTA/root marker survival across update unverified locally; marker path external OpenG2 only; RPMB/downgrade untested | Cannot claim OTA-safe persistence or rollback | Read-only env/slot parse; no update/flash on rooted unit without recovery plan | Yes for any live update test |
| G11 | G2 TA container names/sizes differ (`djita` for both host containers; Pigeon only 175 KB `djita` TA1; no Pigeon 09db file); no live G2 TEE probe | N3 TA cmd 24/48/61/62 oracle contracts not guaranteed on G2; TA2 container location on Pigeon unknown | Static wrapper/subcmd parity; read-only `/dev/tee0` opens on host; never destructive TA cmds | Yes for live probe |
| G12 | G2 host/Pigeon `00/89` + `sec_service` route (`ve_gnd` idx 5) not tested; host raw DUSS from `su` statically blocked | Possible alternate host-side oracle/shell path unconfirmed | Static route/receiver map; bounded live test only under hazard gate | Yes for live test |

---

## 4. Limitations

- T13 performed **no hardware I/O**: no ADB, no DUML, no TEE, no devmem, no writes/reboots. All G3/G2 live facts are re-cited from the findings and archive listings above.
- G2 host static evidence relies on a host-side extraction (`G2H`) and partition images under `~/.opendji-safe/zv900/` not in `A`; G2 Pigeon evidence relies on `/tmp/zv900/pigeon-stock/` extracted from the `10.00.81.84` unit. Neither is a public-package extraction (all `UFIE` sealed).
- G3 `A/g3-1400/sepolicy.cil` is a copy of `vendor_sepolicy.cil`, not a full policy; full platform-policy analysis used `A/fw-1400zv902/root/etc/selinux/plat_sepolicy.cil` (identical to N3 `0900`/`fw-1000`).
- Addresses are ELF virtual addresses as printed in the cited `decomp.c`/`index.csv`/`readelf` outputs; Ghidra/ELF conventions in the archive are noted per command where relevant. Only the listed commands/wrappers were checked; unlisted TA/AMT handler layouts remain open.
