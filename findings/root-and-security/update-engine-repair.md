# dji_update_engine / dji_upgrade — Repair Capabilities & Safe Rewrite Procedures

**Confirmed (static RE of fw-1000 `dji_update_engine`/`dji_upgrade` decomp + all `libupgrade_*.so`, `libunrd.so`, `libamt_util.so`, `boot_control` and the fw-1000 OTA payload; body-hash cross-check over `findings/reversing/index/fw-0112…fw-1000` + `zv300-0900`):**
On N3 the update stack splits into (1) `dji_update_engine` = the **AOSP recovery binary itself** (statically linked adbd + install.cpp + boot_control HAL; **zero DUML/DUSS code**), (2) `dji_upgrade` = the **upgrade-center daemon** (DUML/DUSS surface, started as `dji_upgrade -j /system/etc/upgrade.json -l DUSS63`), and (3) the CLIs `unrd` (UNR0 env KV), `boot_control` (slot-state CLI) and `mmc_utils` (EXT_CSD/bootarea). Partition flashing is done by the **`update-binary` shipped inside each OTA package**, not by any of these. All engine/upgrade-stack bodies are **byte-identical across every N3 build in the index** (`dji_update_engine` `getCurrentBootPartition` hash `53c0635f575603c8`, `libeagle_md_up.so upgrade()` `4009ddc800ad375f` in fw-0112→fw-1000 incl. zv300-0900), so the procedures below hold for all archived N3 firmwares.

Sources abbreviated:
`UE` = `artifacts/fw-1000/decomp/dji_update_engine.c` (`@addr` = ELF vaddr−0x100000; `UE:NNN` = decomp file line),
`UP` = `artifacts/fw-1000/decomp/dji_upgrade.c`,
`EAGLE` = `root/lib64/libeagle_md_up.so` (disassembly; vaddrs as-is),
`UPUP` = `root/lib64/libupgrade_upgrade.so`, `UPINIT` = `libupgrade_init.so`, `UPPROD` = `libupgrade_product.so`, `AMT` = `libamt_util.so`, `BC` = `root/bin/boot_control`,
`JSON` = `root/etc/upgrade.json`, `SCR` = `root/bin/*.sh`, `OTA` = `artifacts/fw-1000/ota/`.

---

## 1. Who is who (and where the DUML commands really are)

| Binary | Role | Comm surface | Launch |
|---|---|---|---|
| `xbin/dji_update_engine` (UE) | AOSP **recovery** (`bootable/recovery/*.cpp` strings: `recovery.cpp`, `install.cpp`, `verifier.cpp`, `minadbd`; reads BCB, `Supported API: 3`) | none — `strings UE \| grep -iE 'duss\|duml'` = 0 hits; talks only to files, `/dev/unrd`, eMMC ioctls, adb | exec'd (its own `_start_main @ 0x132e50` re-execs `/sbin/recovery recovery --adbd` for the sideload daemon) |
| `bin/dji_upgrade` (UP) | **upgrade center**: package find/unsign/backup, module orchestration, state machine | duss V1 client/served events; service id **`0x1c05`** (`JSON upgrade_service_layer_cfg.communication.capability.V1.ID`); **`DUSS63` is only the log tag** — `UP` main parses `sscanf(optarg,"DUSS%02x")` → `upgrade_set_log_tag(0x63)` (UP `main @ 0x105520`, decomp `dji_upgrade.c:1108-1115`; libupgrade_common `"Set upgrade tag success! The tag is DUSS%x"`) | `etc/init/dji_upgrade.rc`: `service dji_upgrade /system/bin/dji_upgrade -j /system/etc/upgrade.json -l DUSS63`, started by `setprop dji.upgrade_service 1` from `SCR/product_config.sh:163` on every non-charger boot |
| `bin/boot_control` (BC) | standalone **boot-control CLI** over the same code linked into UE | `/dev/unrd` + block devices | manual / `SCR/dji_e3t_platform_config.sh:278` (`boot_control -m` every boot) |
| `bin/unrd` + `lib64/libunrd.so` | **env (UNR0) KV CLI** | `/dev/unrd` char driver | manual / updater (`OTA .../updater-script`) |
| `OTA/META-INF/com/google/android/update-binary` | the actual **flasher** (AOSP updater + DJI unrd/hash extensions) | `/dev/unrd`, block devices | fork+execv by UE `try_update_binary` |

The DUML *set/ids* that feed the upgrade path are registered in **`dji_sys`**, not in the engine: the SWARM upgrade control dynamic command **set `0x54`, id `0x30`** (actions `0x00` fw / `0x01` md / `0x02` stop; `sys_event_swarm_upgrade_control @ 0x215940`) and the SWARM file-transfer handlers `0x54/0x10..12` — already documented in `n3-permaroot-hunt.md` §1/§5 and reused here as the trigger path. The upgrade center itself serves the duss event protocol on host id `0x1c05`; the trigger messages observed from the `dji_sys` client side are **msg `0x83`** (request upgrade), **`0x84`** (negotiate), **`0x85`** (trigger upgrade) — `dji_sys` `swarm_fw_upgrade_task @ 0x215570`, `negotiate @ 0x2152d0`, `upgrade @ 0x215400`.

## 2. dji_update_engine — command surface

### 2.1 Launch modes and options (`main @ 0x133f60`)

`argv[1] == "--adbd"` → sideload daemon (`_start_main @ 0x132e50`): stops adbd (`ctl.stop`), sets `sys.usb.config`, spawns `/sbin/recovery recovery --adbd`, waits for `/sideload/package.zip` (poll 1 s, ~300 s → `"Timed out waiting for package."`), then `install_package("/sideload/package.zip", …)`.

Otherwise the recovery main parses (verified in the getopt switch, UE:1790–1885 + case list at UE:1869–1885):

| Option (char) | Meaning | Effect in main |
|---|---|---|
| `--update_package=<file>` (`u`) | install OTA zip | stored, later `install_package` (UE:2049) |
| `--wipe_data` (`w`) | factory reset | `wipe_data(Device)` |
| `--wipe_cache` (`c`) | wipe cache | `wipe_cache(false,…)` |
| `--prompt_and_wipe_data` (long, 20 chars, UE:1848 cmp @0x107a29) | UI-confirmed factory reset | menu → `wipe_data` |
| `--wipe_ab` (long, 7 chars, UE:1909 cmp @0x10845b) | A/B userdata copy wipe | `wipe_ab_device(size)` (reads the tail "wipe_package", checks `pre-device=`/`serialno=`) |
| `--wipe_package_size=<n>` (long, 17 chars, UE:1969 cmp @0x10cb94) | size for wipe_ab | strtoull → local |
| `--sideload` (`s`) / `--sideload_auto_reboot` (`a`) | sideload session | `apply_from_adb` (+auto reboot) |
| `--security` (`e`) | AOSP security page | flag |
| `--headless` (`p`) | no UI | flag |
| `--retry_count=<n>` (`n`) | install retry counter | parsed int (also handled by `set_retry_bootloader_message @ 0x136310`) |
| `--locale=<l>` (`l`) | locale | stored, saved to `/cache/recovery/last_locale` |
| `--shutdown_after` (`r`) | shutdown after action | optarg → global |
| `--just_exit` (`x`) | exit immediately | flag |

Argument sources, in order: (1) **misc BCB** via `read_bootloader_message @ 0x14a140` — **dead on N3**: the GPT (p1–p24, `root/etc/mount/init.mount.rc:2-27`) has no `misc`; a failed read just zeroes the 2 KiB struct (UE:1240–1246); (2) the **`/cache/recovery/command` fallback** — live and the *actual* OTA trigger: when the boot message yields ≤1 argument and /cache mounts (`DAT_0022a230`), main reads `/cache/recovery/command`, splits it into argv (UE:1658–1680, `"Got N arguments from boot message"`), exactly the file `libeagle_md_up.so` fills with `echo --update_package=%s > /cache/recovery/command` (EAGLE `upgrade @ 0x4bd0`, string @0x1300 resolved at 0x4d4c); (3) CLI args; (4) adb sideload. `finish_recovery` (end of main) clears BCB, unlinks `/cache/recovery/command` (UE:2729-2741) and then — DJI addition — runs `system("unrd -g boot.mode | grep none")` (UE:2749): if `boot.mode` **≠ none** it reboots (`reboot(...)` UE:2769) or shuts down (action 8 → `sys.powerctl=shutdown`); only `boot.mode=none` lets it return.

### 2.2 `install_package @ 0x142e70` — verification and slot choreography

1. **`verify_package @ 0x144980`** (UE:14411): stock AOSP — `load_keys("/res/keys")`, `verify_file(...)` whole-file signature (RSA/EC, `read_pkcs7 @ 0x17029`, `parse_rsa_key @ 0x17135`); failure = `"Signature verification failed"`, INSTALL_SIG_VERIFY. ⚠️ `/res/keys` lives in the (encrypted, `IM*H` PRAK/TBIE) `normal.img` ramdisk — key set not readable from artifacts; the updater-script identifies the build as `userdebug/test-keys` (`OTA .../updater-script:2`), so the enrolled key(s) cannot be confirmed offline.
2. **Anti-rollback (DJI)**: `dlopen("libamt_util.so")` → `dlsym("dji_upgrade_get_unrd")` (UE:13637) → `dji_upgrade_get_unrd("firmware.antirollback", 0x16, &val, &len)`. ⚠️ Despite the name, in libamt_util.so this is **not** `/dev/unrd`: `dji_upgrade_get_unrd @ 0x8f30` is a pure **TEE client** (`TEEC_InitializeContext/OpenSession/InvokeCommand`, TA UUID `02941ce9-a064-0f47-88e7-bf5d3c606b18` @0x2580) — the counter lives in **RPMB-backed secure storage** ("Can not get antirollback from rpmb, continue", UE:13652). If `(val >> 16) == 0xdc61` the check is enforced: extract `bootarea.img` from the package, read the anti-rollback byte at **header offset 0x423** ("Anti-rollback value in image header:", magic at +0x400, UE:13760–13800); fail if current low byte < image byte. Otherwise "Anti-rollback check pass".
3. **`try_update_binary @ 0x1453d0`** — the A/B choreography (all env writes verified):
   - `update_binary_command` extracts `META-INF/com/google/android/update-binary` to `/tmp/update_binary`.
   - `init @ 0x21eb70` opens `/dev/unrd` (waits ≤100 s for `/dev/block/by-name/env`), binds handle to `/dev/block/by-name/env`; device type from cmdline `boot_device_type=ufs` (else eMMC, main node `/dev/block/mmcblk0`).
   - `getCurrentSlot @ 0x21e570` (cmdline `androidboot.slot_suffix=1|2`), `getCurrentBootPartition @ 0x21e340` (cmdline default → env bind `boot_partition{1,2}.slot` override → raw `EXT_CSD[179]` only if both bind keys absent), `getCsdBootPartition @ 0x21e280` (raw `EXT_CSD[179]>>3`).
   - env-derived boot partition ≠ `EXT_CSD` → **`"[AB_OTA] repeat ota upgrade detected, reset csd boot partition"`** → `setEnBootPartition(current)` — self-heals a half-applied hardware slot flip (UE:15284–15292).
   - Target = other slot/other hw partition: `setSlotAsUnbootable(target)` → `slot_<t>.status_bootable="0"`, `slot_<t>.status_successful="0"` (+flush, `setSlotAsUnbootable @ 0x21ea70`); `setBootForceRo(0)` → `echo 0 > /sys/block/mmcblk0boot{0,1}/force_ro` (`setBootForceRo @ 0x21e6f0`); log `"[AB_OTA] ==flush data to slot %d and boot %d"` (UE:15304–15308); fork/execv the updater.
   - Updater stdout parsed: `"retry_update"` (12 chars, UE:15655) and `"log"` (3 chars, UE:15668) commands.
   - On exit status 0 and no retry: `setBootForceRo(1)` → `setActiveBootSlot(target) @ 0x21e920` (writes `slot_<t>.status_active="1"`, `slot_<t>.status_bootable="1"`, `slot_<other>.status_active="0"`, each with `unrd_flush`; constants `"1"`@0x10ec93 / `"0"`@0x10ba9c) → `setEnBootPartition(target_boot)` (EXT_CSD) → `"OTA UPGRADE (A/B) INSTALL SUCCESS!!"` (UE:15738–15760).
4. `update-binary` itself does the flashing — verified from the actual fw-1000 `OTA .../updater-script`: `block_image_update("/dev/block/mirror/system_2"|"vendor_2", …)` (ext4 deltas, then `range_sha1` verify of new+zero blocks against hardcoded SHA-1s), `package_extract_file("normal.img"|"tos.img"|"scp.img", "/dev/block/mirror/{normal_2,tos_2,scp_2}")` with `range_sha1_size` checks, `bootarea.img` staged to **`/cache/bootarea.img`** (not flashed directly!) and applied by `run_program("/sbin/mmc_utils","bootarea","update","/dev/block/mmcblk0")` (writes the *inactive* hw boot partition, zeroes the last 512 B of both — see `lk-boot-and-slot-fallback.md` §3.4), then the env tail: `unrd -s boot.mode none`, `unrd -s force_ota no`, `unrd -s crash_counter 0`, `unrd -s wipe_counter 0`, plain `unrd`. The updater's DJI extensions save the per-slot hashes into env (`unrd -s slot_%d.%s_%s_ranges/sha1 %s`, `save_range_sha1_to_unrd @ 0x2779f0` / `save_md5str_to_unrd @ 0x2774d0` / `get_slot @ 0x27e060` in the OTA update-binary, index `fw-1000.csv.gz`).

**What dji_update_engine does *not* do:** no DUML/DUSS receive path (zero hits), no arbitrary "flash partition X from file Y" command — flashing is only ever (a) an OTA package through §2.2, or (b) the recovery menu/sideload variants of it.

## 3. dji_upgrade (upgrade center) — package flow and the eagle module state machine

### 3.1 Config (JSON, all values verified in `root/etc/upgrade.json`)

`upgrade_package_base_path=/blackbox/upgrade/`, `upcenter_unsign_name=/cache/ota.zip`, `unsigned_package_saving_base_path=/data/upgrade/unsignimgs`, `upgrade_logs_saving_path=/blackbox/system/`, `upgrade_info_cfg/LINUX_cfg/base_dir=/cache/` (→ tag store **`/cache/upgrade_info`**, cf. `/cache/upgrade_info_temp` in the no-space whitelist), `upgrade_sec_type=0`, `whitelist_upgrade_enable=0`, transfer FTP path `/blackbox/upgrade`, self-update tool `Android9_AB` with `reboot_request_peer ZV300_E3T (0x1c01)`, modules `ZV300_E3T` (2805, `is_upgrade_center_self`, op lib `libeagle_md_up.so`, `fail_repeat=2`) and `ZV300_GFSK` (1403, `0x0e03`, `force_upgrade=true`). Parsed by `libupgrade_init.so` (strings `upgrade_sec_type` @0xa74c, `whitelist_upgrade_enable` @0xa7ac, `upcenter_unsign_name` @0xacac, `unsigned_package_saving_base_path` @0xa8b8, `antirollback_notify_target` @0xa6fc). The whole json is identical on fw-0900 except the FTP fallback IP (`192.168.60.2` vs `192.0.2.2`).

### 3.2 How packages get in and how they are verified

- **Triggers:** dji_sys SWARM task (§1) — for the fw variant it unzips `/blackbox/dji_file_trans/trans_file/up_fw/ota.zip` into `/blackbox/upgrade/` then sends the `0x85` trigger (`dji_sys.c`, `swarm_fw_upgrade_task @ 0x215570`); the md variant (`md_upgrade.zip`, `swarm_md_upgrade_task @ 0x216030`) **bypasses the whole center** — see §5. Sub-device push, SD-card storage upgrade (`enable_storage_upgrading=disable` on N3) and the engineering FTP pull (`busybox ftpget -v -u root 192.168.2.3 ...`, "now we try to find engineering signed or unsigned package", UPPROD) are compiled in but disabled/config-gated.
- **Check** (`internal_upgrade_package_check @ 0x42a40`, UPUP): the package header is inspected — **"The package is encripted, we should do the verify!"** vs **"Unsigned package, just copy to %s"** + `cp %s %s` (UPUP 0x42a70/0x42ae0/0x42b04). So an already-unsigned package **skips `dji_fw_verify` entirely** and is copied into the working dirs; per-file `md5_unsign` values from the (plaintext) cfg are re-checked later (`"unsign img md5 not match, md5: %s, unsign_md5: %s"`, `upgrade_package_verify_image @ 0x343c0`).
- **Verify/unsign of signed packages** (`upgrade_package_unsign_img @ 0x32770` → `sec_op->up_sec_verify`, the pointer at `sec_op+0x8`): on ZV300 (`upgrade_sec_type=0`) the sec-op row is **eagle** — `upgrade_sec_module_init @ 0x4f160` copies the row from `table + sec_type*64` (8 pointers; +0x8 = verify, consumed in `upgrade_package_unsign_img` via `blr x8`). Rows exist for `eagle`, `mcu`, `rk3399`, `qcs8550` (exported `*_up_sec_{verify,get,set,get_unrd,set_unrd}` sets in UPUP @0x4f160–0x50e20).
- **`eagle_up_sec_verify @ 0x4f5c0`** runs the check by **shelling out**: `popen("dji_fw_verify -n %s -c %s -o %s '%s'")` (format string @0x1b504, refs at 0x4f6dc/0x4f880), with retries ("force free data and retry dji_fw_verify") and a `[up_security]… exit status` result parse. `dji_fw_verify` (`bin/dji_fw_verify`, decomp `dji_fw_verify.c`: `getopt_long("o:n:s:c:hv:V:d:D:")`, `-n image name`, `-c chunk id`, `-s ION size MB`, `-o output`, `-d/-D symkey(+ver)`, `-v/-V pubkey(+ver)`) calls `dji_fw_verify_file(...)` from `libfw_util.so`, which funnels into **`libfw_util_ca.so` → TEEC_InvokeCommand** — i.e. IM*H container signature/decryption is verified **inside the TEE** (keys: `PRAK` RSA per `crypto-and-containers.md` §1; the shipped 2805 module for fw-1000 is `auth_alg=3, auth_key=PRAK, enc_key=` empty, `anti_version=00.00.00.00` per `fw_2805.ini`).

### 3.3 `libeagle_md_up.so` — the E3T self-upgrade module (state machine)

- `init @ 0x4230` parses `eagle_module_up_lib_cfg`: `self_update_tool` (`Android9_AB`/`Android6_AB`/`Recovery`), `reboot_after_upgrade`, `reboot_request_peer` (name/method/ID), `support_parallel_upgrade`, `force_up_ab_slot` ("this eagle module need force upgrade both AB slot!").
- `upgrade @ 0x4bd0` (invoked for the upcenter's own package): logs `eagle_up_state`, `upgrade_mkdirs("/cache/recovery")`, then `upgrade_run_cmd_retry("echo --update_package=%s > /cache/recovery/command")` (strings @0x1300/0x12bc, refs 0x4d4c–0x4da8), sets state **UP_STATE_OTA_READY**, "trigger_android_ota_upgrade!" — then `eagle_lib_reboot @ 0x3bc0` does `sync` + `duss_event_send` reboot request to peer `0x1c01` with 5 retries ("[%s]: send reboot to %s failed, retry_count = %d, exit!").
- Boot mode: the reboot goes to recovery via env **`boot.mode=recovery`** (set by `libeagle_md_up.so`: `unrd -s boot.mode recovery`, and cleared after result check: `unrd -s boot.mode none`; `dji_sys` reads it with `system("unrd boot.mode recovery")`; `libupgrade_product.so sys_check_boot_mode_normal @ 0x14a70` runs `popen("unrd boot.mode | busybox grep recovery")`).
- `continue_upgrade @ 0x4f50` runs on the next boot: reads tag `eagle_up_state` (helper @0x40f0 = `upgrade_info_get_tag`+atoi) and dispatches through a jump table (@0x1278, 8 byte-entries, targets 0x4fd8+4*b):

| `eagle_up_state` | Meaning | Action |
|---|---:|---|
| 0 | IDLE | "not support continue" |
| 1 | COPYFILE_DONE | "not support continue" |
| 2 | BEGIN | "not support continue" |
| 3 | OTA_READY | "not support continue" |
| 4 | (unused) | "Invalid" |
| 5 | REBOOT | → `check_ota_result @ 0x5280`, report success/failure |
| 6 | (unused) | "Invalid" |
| 7 | REBOOT_B | → `check_ota_result`, then **"we need to upgrade the other partition too!(A/B upgrade)"** (second pass) |

- `check_ota_result` greps the recovery log: success = `cat /cache/recovery/last_log | grep "script succeeded: result was [0]"` (@0x1a8a); failure probe = `grep "Anti-rollback check failed"`; also `"recovery_upgrade's result check not support now!"` for non-OTA tools. Crash log: `/blackbox/system/last_ota_fail.log`.

## 4. `unrd` — env repair capabilities (Q2)

CLI (`bin/unrd`, usage string verified; library `libunrd.so` exports the same API used by every daemon: `unrd_open/close/alloc_handle/release_handle`, `unrd_{get,set}_{string,int32,int64,float32/64,binary}`(+`_unerasable`), `unrd_get_length`, `unrd_delete`, `unrd_clear`, `unrd_clear_all`, `unrd_flush`, `unrd_dump`, `unrd_get/set_version`):

```
unrd               # show all items        unrd key           # show value
unrd key value     # set                   -s/--set, -g/--get, -d/--delete
-n/--set_negative  -b/--binary (get)       -z/--setbinary     -i/-a int32 get/set
-l/--length        -r/--reset (clear ERASABLE items only)    -c/--clear_all
-S/--show          -u/--unerasable         -p/--part <node>   (default env)
```

- Transport: ioctls on `/dev/unrd` (verified in UE's own copies: alloc handle `0xc0087584`, release `0xc0087585`, set string `0x40287581`, get string `0x80287581`, flush/commit `0xc0087586` — `UE:201325-201617`; `boot_control` uses the int32 variant `0xc0287582`, `BC 0x2170d0`). `-p` re-binds the handle to another UNR0 partition, so the same CLI services `env`, `factory_raw`, `cali_raw1/2` (dual-copy format in `lk-boot-and-slot-fallback.md` §2; copy selection by generation in `libunrd read_context @ 0x4900`, see `lk-boot-and-slot-fallback.md` §4.1).
- **(a) Repair a single corrupt KV — yes.** `unrd -d <key>` then `unrd -s <key> <value>` + implicit flush re-commits; `unrd -u` marks a key unerasable (survives `-r`). A *copy* whose item CRC is bad is rejected wholesale at load time and the older copy serves (`lk-boot-and-slot-fallback.md` §4.2), so one bad item never wedges the unit unless both copies are bad — that case needs `unrd -c` + rebuild (§7.4) or the byte-level rebuild of §7.4c. ⚠️ Whether the driver accepts writes into a both-copies-bad store is inside the encrypted kernel (`normal.img`) — not statically decidable.
- **(b) Force a slot switch — yes, with one caveat.** The env side is `unrd -s slot_<N>.status_active 1`, `status_bootable 1`, `status_successful 1` (+0 on the other slot) and, if needed, the bind keys `boot_partition{1,2}.slot` — the exact keys `getCurrentBootPartition` consumes (UE:200791-200802). But the **hardware** selector `EXT_CSD[179]` is separate: flip it with `mmc_utils bootpart enable <1|2> 1 /dev/block/mmcblk0` (`lk-boot-and-slot-fallback.md` §5) or let dji_update_engine resync it ("repeat ota upgrade detected…" self-heal, UE:15284). The cmdline `slot_suffix` itself is composed by LK (⚠️ encrypted) — so a *software-only* switch relies on LK honoring `status_*` on its boot path (framework evidence: radio-LK strings "The current slot%d is unbootable, change slot"; threshold unknown).
- **(c) Clear `status_successful` so the bootloader falls back — yes, deliberately possible:** `unrd -s slot_<N>.status_successful 0` (+`unrd -s crash_counter <n>`) — this is exactly what `setSlotAsUnbootable` writes (UE:201149) and what the userspace marker logic expects; `boot_control -m` (run every boot from `SCR/dji_e3t_platform_config.sh:278`) re-marks the *current* cmdline slot `status_successful=1` (int32 1 via ioctl 0xc0287582) after a healthy boot. ⚠️ The LK's fallback *decision* (which of `status_bootable`/`status_successful`/`crash_counter` gates it, and after how many strikes) is inside the encrypted LK — see `lk-boot-and-slot-fallback.md` §3.
- **Not env at all:** `firmware.antirollback` — TEE/RPMB (§2.2). No `unrd` command can lower it, and nothing should try.

Full env key inventory as observed live + writers/consumers: `lk-boot-and-slot-fallback.md` §2.1 (includes `boot.mode`, `force_ota`, `crash_counter`, `wipe_counter`, `bootrom_change_num`, `slot_switched`, `startup_counter`, `lk_log_1..5`, `slot_%d.system_{new,zero}_{ranges,sha1}` — the latter written by the OTA updater).

## 5. Verification chain and the paths that skip it (Q3)

Two independent layers exist; conflating them is the main pitfall:

| Layer | Enforced by | Checks | Skippable? |
|---|---|---|---|
| **L1 — IM*H container** (PRAK signature, optional UFIE/…) | `dji_upgrade` via `eagle_up_sec_verify` → `dji_fw_verify` CLI → `libfw_util.so` → `libfw_util_ca.so` TEE | per-module container auth (+decrypt) + `md5_unsign` re-check | **Yes for unsigned input**: `internal_upgrade_package_check` copies an unsigned package as-is ("Unsigned package, just copy to %s"); `upgrade_sec_type=0` and `whitelist_upgrade_enable=0` (JSON) mean no whitelist/second-guessing on N3 |
| **L2 — recovery package** | `dji_update_engine` `verify_package @ 0x144980` | AOSP whole-file signature against `/res/keys` + RPMB anti-rollback vs `bootarea.img`@0x423 | **No** — every `--update_package` install runs it; no bypass found in `install_package` (⚠️ the key set itself is unreadable, §2.2) |
| **L0 — no verification at all** | — | — | Three verified sinks bypass **both** layers: `swarm_md_upgrade_task` (`/blackbox/system/md_upgrade.zip` → unzip → exec `upgrade_script.sh` as root, `n3-permaroot-hunt.md` §1); `agent_internal_script_upgrade` (`/data/upgrade/temp.zip` → `busybox tar -xvf` → `upgrade.sh`, §2 of the same doc); and `dji_blackbox` 19/31 `df \| grep` injection (`n3-root-and-persistence.md`). These are root-exec sinks, not flashers — they cannot repair a slot, but they can *prepare* one. |

Practical consequence for the rescue matrix: **unsigned system/normal images cannot be installed through the recovery path** (L2 blocks them), but **can be written with `dd` from a live root session** (§7) because on N3 the L1/L2 signature checks are the only system-integrity gates — dm-verity (below) is the residual one.

## 6. Interrupted OTA — state machine and what a power cut leaves behind (Q4)

The authoritative state is the triple (cmdline `slot_suffix` ← LK/EXT_CSD, env `slot_*` keys, `/cache/upgrade_info` tags). Verified transitions:

1. **Idle**: all `status_*=1` on the active slot (`boot_control -m` after every healthy boot), `eagle_up_state=0` (IDLE), `boot.mode=none`, `crash_counter=0`.
2. **Transfer/prepare**: package lands in `/blackbox/upgrade/` (+`/data/upgrade/unsignimgs` after unsign); tags in `/cache/upgrade_info` (`upgrade_step` = `internal_up_finish_success`/`internal_up_finish_failure`/stage names, `upgrade_action`, `internal_upgrade_mode` — UPUP string refs 0x43198-0x43e08) and `eagle_up_state` = 1..3.
3. **Trigger**: `eagle_up_state=5` (REBOOT) or `3`→`5`; BCB file `/cache/recovery/command` gets `--update_package=<unsigned ota>`; `boot.mode=recovery`; reboot request to `0x1c01`.
4. **Recovery install** (UE §2.2): target slot marked **unbootable** (`status_bootable=0`, `status_successful=0`) *before* any byte is written; EXT_CSD force_ro cleared; updater writes the **inactive** slot only (`/dev/block/mirror/{system,vendor,normal,tos,scp}_2`); per-slot hash keys written; `bootarea.img` staged to `/cache` and applied to the inactive hw boot partition by `mmc_utils bootarea update`.
5. **Success**: force_ro restored, `setActiveBootSlot(target)` (env) + `setEnBootPartition(target_boot)` (EXT_CSD), updater tail resets `boot.mode=none`, `force_ota=no`, `crash_counter=0`, `wipe_counter=0`.
6. **Next boot after success**: upcenter `continue_upgrade` sees `eagle_up_state=5/7` → `check_ota_result` (grep of `/cache/recovery/last_log`) → success report → (A/B) `REBOOT_B` pass upgrades the *other* slot too ("we need to upgrade the other partition too!") → state back to IDLE.

**Power-cut matrix** (what the next boot does — all from verified code paths):

| Cut during | Left-behind state | Next boot |
|---|---|---|
| (A) transfer/prepare | tags 1–3, no BCB, no slot change | normal boot on old slot; upcenter sees non-continuable state ("not support continue") → user-restartable upgrade |
| (B) recovery flashing the *inactive* slot | BCB file + `boot.mode=recovery` + `eagle_up_state=5`; target slot flags 0; **active slot untouched, EXT_CSD untouched** | LK boots the **old slot normally** (cmdline unchanged); upcenter `continue_upgrade` → `check_ota_result` fails (no `script succeeded: result was [0]`) → failure report → `fail_repeat=2` retry/abort per JSON |
| (C) after `setActiveBootSlot`, before `setEnBootPartition` | env says target active, `EXT_CSD[179]` still old | hardware boots the OLD partition (BootROM reads EXT_CSD); UE's next install run detects the divergence and resyncs (`"repeat ota upgrade detected, reset csd boot partition"`) — or the mismatch is repaired per §7.3 |
| (D) during `mmc_utils bootarea update` (bootarea write) | new LK on inactive hw partition, active untouched | old LK still selected → boots; re-running the OTA completes the bootarea write to the *other* partition (`lk-boot-and-slot-fallback.md` §3.4/§7.4) |
| (E) after everything, before tag cleanup | `boot.mode=recovery` may persist | ⚠️ recovery-loop risk: UE's finish_recovery reboots instead of idling when `boot.mode ≠ none` (UE:2749-2760) — clear it per §7.3 |

There is **no `tries_remaining`/boot_count A/B retry key on the AP side** — the retry bookkeeping is `crash_counter` (+ LK-internal per-slot `status_crashcounter` in the framework, ⚠️ threshold inside encrypted LK), reset by the platform script every healthy boot.

## 7. Safe rewrite procedures given a live root session (Q5)

Baseline tools: `tools/safe-restore/safe_restore.py` (host-side, adb; gates G1–G9 quoted in its docstring: `--write`, manifest sha256/size, SKU/partition-map guard, **G5 no active-slot writes**, **G6 `--allow-bootloader`** for boot0/boot1, **G7 `--allow-env`**, **G8 rpmb refused always**, G9 no rw-mounted targets, mandatory post-write readback) versus driving the device's own machinery (`unrd` / `boot_control` / `mmc_utils` / `dji_update_engine`). Recommendation per case:

### 7.1 Rewrite `normal_2` / `system_2` (and `vendor_2`) from a known-good image

**Prefer safe_restore** (`backup --full` first, then `restore --write --partitions system_2` …): G5 guarantees you only ever write the *inactive* slot — the single most important invariant, identical to what the OTA itself does (§2.2 step 4). Residual risks and their handling:
- **dm-verity on system/vendor** (`n3-root-and-persistence.md` §2: mode 2, `restart_on_corruption`): a hand-made ext4 will boot-loop, not brick. The known-good source must therefore be either (a) the device's own earlier backup, or (b) the OTA-rebuilt partition — the `range_sha1` pairs in `OTA .../updater-script` let you verify a rebuilt `system_2` offline exactly like the updater does (e.g. fw-1000 `system` new-blocks sha1 `cdf32dc3a94572c5f3aa6db5c18f597467dcad53` over range `16,0,43,…,159744`). ⚠️ The verity *metadata layout* (appended tree vs separate) is inside the signed image family; regenerate via the OTA `block_image_update` path if in doubt.
- **normal (kernel) is an `IM*H` PRAK+TBIE container** (`file normal.img` = "DJI firmware update (auth PRAK, enc TBIE)"): the LK verifies it, so only genuine images (device backups or extracted OTA payloads) are safe; a patched kernel fails L1 there.
- `e2fsdroid`/`make_ext4fs` helpers exist on-device (`root/bin`), but the safest rewrite remains the byte-exact image + `safe_restore` double-readback.
- Writing the *active* slot at all: only with `--allow-active-slot`, from a rescue shell booted from the other slot — never as a first resort.

### 7.2 Switch the active slot back

Use the same keys the engine writes (§2.2), from a root shell — not a raw env partition dd:

```sh
unrd -s boot.mode none                                   # stop recovery-loop risk
unrd -s slot_<good>.status_active 1 ; unrd -s slot_<good>.status_bootable 1 ; unrd -s slot_<good>.status_successful 1
unrd -s slot_<bad>.status_active 0 ; unrd -s slot_<bad>.status_bootable 0 ; unrd -s slot_<bad>.status_successful 0
unrd -d slot_switched ; unrd -s crash_counter 0 ; unrd -s bootrom_change_num 0
mmc_utils bootpart enable <hw-part-of-good> 1 /dev/block/mmcblk0   # EXT_CSD[179] (§4b)
reboot
```

The `boot_control` CLI wraps parts of this (`-c` = set all six `slot_{1,2}.{active,bootable,successful}` int32=1, BC @0x216510; `-m` = mark *current cmdline* slot `status_successful=1`, @0x216a40; `-e` = **zero the last 512 B of BOTH boot partitions** — the marker scrub, @0x2167a0+0x216810, same tail-scrub as `mmc_utils bootarea update`; ⚠️ not a full erase). `safe_restore` deliberately does **not** do slot switches (G5 guards writes only) — env surgery is the `unrd`/`boot_control` lane, ideally after `safe_restore backup env` so the original key set is on disk.

### 7.3 Repair env

Tiered:
1. **Single bad/missing key** → `unrd` (§4a). The driver's dual-copy + generation logic makes each `set`+flush a safe, crash-atomic-ish commit (generation bump, alternating copy — driver behavior ⚠️).
2. **Many keys lost / state mangled but a copy still parses** → snapshot first (`adb exec-out dd if=/dev/block/by-name/env > env.img`, or `safe_restore backup env`), then either key-by-key rebuild from the minimum working set (`lk-boot-and-slot-fallback.md` §7.3b) or `unrd -r` (erasable-only) — **avoid `-c/--clear_all` unless you can re-set the full 30-key shape** (it also drops LK log items and calibration hand-offs).
3. **Both copies unreadable** → offline UNR0 rebuild from the documented format and `dd` both copies (gen N / N−1) — the deterministic fallback in `lk-boot-and-slot-fallback.md` §7.3c; `safe_restore restore env --allow-env` restores a *pre-capture* env image byte-exactly (G2/G3/G7 + readback), which is preferable whenever a matching backup exists because it also restores `slot_%d.system_*_sha1` history.

### 7.4 Driving dji_update_engine itself (vs. manual dd)

Valid when the payload is a **genuine signed package**: put it where recovery can mount it (`/cache` or `/data` — `/blackbox` is **not** in `root/etc/recovery.fstab`, so a BCB path under `/blackbox` fails `ensure_path_mounted`), then `unrd -s boot.mode recovery` + write `--update_package=<path>` into `/cache/recovery/command` + `reboot recovery` (the exact `dji_sys`/`libeagle_md_up` sequence). This gets you the full verified chain (L2 + antirollback + updater slot choreography + bootarea staging). It is **closed** for unsigned/custom images (§5) — for those, §7.1's dd route is the only one, which is precisely why `safe_restore`'s gates (never active slot, mandatory readback, no bootloader/env without explicit flags) are the recommended wrapper. Sideload (`adb sideload` against the `--adbd` mode) is equivalent to the BCB path and equally gated by L2.

### 7.5 Never-touch set (unchanged from `lk-boot-and-slot-fallback.md` §8.1)

`mmcblk0rpmb` (G8, write-once); both boot partitions *simultaneously*; `env` without a prior backup; anything that would leave `boot.mode=recovery` or a stale `/cache/recovery/command` after repair (recovery-loop, §6-E).

## 8. `upgrade`, `panic` and `meta_raw` partitions (Q6)

| Partition (GPT idx) | Referenced by | Role / recovery value |
|---|---|---|
| `panic` (p3) | **kernel**: `Image_k2` strings `/dev/block/by-name/panic` + kpanic driver (`kpanic_part_init`, `kpanic_writeflashpage/readflashpage`, `kpanic_write_minidump/fulldump`, `"kpanic part initilized with start(0x%llx), end(0x%llx)"`); `Image_k2` cmdline params `blackbox_path=`/`system_path=` | Kernel-panic dump sink. `Image_k2` is the **kexec crash kernel** (loaded by `SCR/dji_crashdump.sh:389-391` via `/system/bin/kexec --type zImage -p /system/bin/Image_k2 --initrd=/system/bin/ramdisk_k2.img …`): it reads the panic partition back (`kpanic_readflashpage`, `/proc/kpanic`) and exports `kpanic_console` under the blackbox path; `dji_crashdump.sh` + `dji_sys` (`/blackbox/system/kpanic_trace`, `fw_0801_kpanic_event_track`) then analyze it. **Recovery role: post-mortem forensics only** — never part of the boot chain; safe to read/backup, no need to preserve for boot. |
| `meta_raw` (p6) | **none found**: zero hits for `meta_raw` in the entire extracted system (`bin/`, `lib64/`, `xbin/`, `etc/`, `vendor/`), in all decompiled binaries, and in `Image_k2` beyond ext4-internal "metadata" noise; also absent from the LK's PL*I map (`lk-boot-and-slot-fallback.md` §1.4) | ⚠️ No consumer identified in any available artifact — likely factory/metadata mirror following the shared eagle partition layout (the same name appears in the G3 live map, `sparrow2-g3-live-surface-scan.md` §4). Treat as opaque, back it up, don't rewrite. |
| `upgrade` (p23) | **none found on N3**: no `by-name/upgrade` reference in any binary/decomp/script/kernel string; not in the LK PL*I map; `libupgrade_upgrade.so`'s per-platform code (rk3399/qcs8550 paths) suggests the name is a platform-shared slot for OTA staging used elsewhere | Unused/reserved on N3 (the OTA staging actually happens on `blackbox`/`cache`/`data`, §3.2). Safe to ignore for rescue; still included in `safe_restore`'s `DATA_PARTS` backup set. |

## 9. Open questions

1. **LK-side fallback constants** (crash_counter threshold, `status_successful` vs `status_bootable` precedence, whether LK re-reads `/cache/recovery/command`-equivalent state): encrypted LK (`lk-boot-and-slot-fallback.md` §8.1) — needs the plaintext radio-LK route or a live LK console.
2. **`/res/keys` content** of the embedded recovery (which key signs the shipped OTA zips — L2): inside the encrypted `normal.img` ramdisk; testable live by presenting an unsigned package to recovery and reading `/tmp/recovery.log`.
3. **`/dev/unrd` + `/dev/block/mirror/*` kernel drivers**: inside the encrypted production kernel (the kexec Image_k2 has neither) — live confirmation via `ls -l /dev/block/mirror`, `cat /proc/devices` under a root session (`lk-boot-and-slot-fallback.md` §8.2).
4. **Both-copies-bad env write behavior** of the `/dev/unrd` driver (does a fresh store start at gen 0? defaults synthesized?): testable per §7.3 on a sacrificial unit.
5. **`boot_control -c`** (sets *both* slots active+bootable+successful) is not called by any script in the tree — intent (factory normalization?) and safety under a running system unknown.
6. Exact `%s` package path chosen by `libeagle upgrade()` for the BCB `--update_package` (the copied unsigned OTA under `/data/upgrade/unsignimgs` vs `/blackbox/upgrade/signimgs`) — the buffer comes from the parsed module list; confirm live from `/cache/recovery/command` after a real OTA.
