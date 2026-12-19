# N3 OTA 0900→1000 Rehearsal Mapping & fw-0900 vs fw-1000 Security Diff (T08)

**Date:** 2026-12-19 · **Device:** Goggles N3 (ZV300 / E3T) · **Running image:** fw `01.00.0900`, build `29024`, active slot 2 · **Worktree:** `research/n3-unexplored` @ `08baaed`

**Status:** Offline/static analysis + host-side replay only. **No device write, no reboot, no flash, no slot/boot/env change was performed in this task.** The rehearsal runbook in §4 is a **plan only**; it must not be executed without explicit operator approval and a verified recovery path.

**Archive roots used:**
- `A = ~/Projekt/opendji-archive/artifacts`
- `B = ~/goggles-backup/n3-20261212-full` (26-target kit captured from this unit on 2026-12-12)
- `~/goggles-backup/n3-oracles-20261219/` (2026-12-19 oracle reports)

**Evidence labels:**

| Label | Meaning |
|---|---|
| **LIVE** | Read-only observation on hardware. No new device command was run in T08; facts labelled LIVE below are recorded in the cited project reports (not re-run here). |
| **REPLAY** | Host-side deterministic calculation/replay against archive images, env dumps or files. |
| **STATIC** | Static reading/decompilation/disassembly/hash comparison of archive artifacts. |
| **HYPOTHESIS** | Inference from static/replay evidence not exercised live. |
| **EXTERNAL** | Report out-of-tree or vendor documentation; not locally verified. |

---

## 0. Executive summary

1. **Inactive slot_1 is a real, staged fw-1000 generation, not a pristine OTA package copy.** Slot_1 `/system` is byte-identical to the fw-1000 OTA `system.img` (build `32056`, sha256 `266d9214…`), its env `slot_1.system_new_sha1 = cdf32dc3…` matches the actual image (`REPLAY`), its `normal`/`tos`/`scp` prefixes are byte-identical to the fw-1000 OTA payloads, and `boot0` is bit-exact to the OTA `bootarea.img` plus a 2-byte `im` tail marker. **Exception:** slot_1 `/vendor` differs from the fw-1000 OTA vendor image in 7 top-level `modem_firmware/sparrow2/*` files, which are byte-identical to the fw-1000 `za530_lite` variant files — consistent with `dji_sdrs_agent`'s runtime multi-type firmware switch having run when that slot was previously booted. See §1.
2. **What is hardened in fw-1000:** `dji_blackbox` gains a path-character whitelist used at the 19/31 parse gate, the special-store path check and the async-export gate (closing the fw-0900 19/31 shell injection); `libduml_frwk.so` gains a `device_name` whitelist before an event-track `busybox gzip` shell command; `libupgrade_common.so` gains a missing `final_cmd` bounds check in the upgrade command resolver. See §2.4.
3. **What is changed but not clearly a root-chain security delta:** `dji_sec` changes one 16-bit constant in the cid `0x01` version response (`0x3b29`→`0x3e18`); `dji_sys` changes the return condition of `check_is_valid_for_update_GPS_2_APP` (a GPS-info-to-DJI-Fly gate, not a root path); `dji_glasses` adds aspect-ratio/gimbal-mid-calibration feature code; TA containers, Sparrow2 modem firmware, kernel modules, TEE/AMT TA payloads and encrypted boot/TOS/SCP/normal images changed with opaque payloads. See §2.2–2.5.
4. **No init rc, SELinux policy/property-context, service, keyring, or `sys_perf_monitor` change was found.** All `/system/etc/init/*`, `/system/etc/selinux/*`, `/vendor/etc/*`, the 14 vendor public keys, `otacerts.zip`, `libdji_sec.so`/`libdji_secure.so`/`libdji_crypto_lib.so`/`dji_fw_verify`, and the `sys_perf_monitor` hook binary are byte-identical 0900↔1000. **The sys_perf perma-root mechanism is statically intact on fw-1000**, but the current unit was recorded as *unarmed* with no `/data/dji/boot-adb.sh` (recorded LIVE 2026-12-18/19), so it must be prepared and cold-boot-verified on 0900 before any slot_1 rehearsal. See §2.1 and §4.
5. **Operational trap not previously highlighted:** fw-1000 configs change the RNDIS USB-network IP from `192.168.60.2` to `192.0.2.2` (`etc/device_table.json`, parsed by `dji_sys`) and change DDS peer/whitelist IPs and the upgrade FTP IP to `192.0.2.x`. Existing host scripts (`tools/root/n3_auto_root.sh`, `tools/root/n3_reentry.sh`, `perma_root_fast.py --rce`) hardcode `192.168.60.2`. USB ffs ADB should still work, but RNDIS/TCP-5555/route-dependent tooling will not. See §2.6.
6. **The rehearsal has no proven way back from a non-booting fw-1000.** T05's gap register is decisive: fw-1000 closes 19/31 and has no replacement host transport; `su:s0` ADB root is SELinux-denied block-device/unrd writes; the Assistant 0900 downgrade is untested on N3 (anti-rollback static gate appears passable, but `/res/keys`/TA behavior is unverified). The rehearsal must stay **NO-GO** until a concrete rollback path (pre-armed `dji_services` helper or verified Assistant downgrade) exists and is accepted by the operator. See §4 gates.

---

## 1. Verified state of inactive slot_1 / fw-1000 from archive (`REPLAY`/`STATIC`)

### 1.1 Slot mapping and env baseline

| Item | Archived value | Label / evidence |
|---|---|---|
| Running slot / cmdline | `androidboot.slot_suffix=2`, `ro.boot.slot_suffix=2`, build `29024`, `ro.dji.build.version=10.00.59.41` | **LIVE** recorded in `B/metadata/cmdline.txt`, `B/metadata/getprop.txt`, T05 §1; also `A/zv300-0900/root/build.prop` |
| Active slot (env) | `slot_2.status_active=1`, `slot_2.status_bootable=1`, `slot_2.status_successful=1`; `slot_1.status_active=0`, `slot_1.status_bootable=1`, `slot_1.status_successful=1` | **REPLAY** `B/env.img` parsed; same keys in `A/blockpart-2026-12-05/envA.img`/`envB.img` (older generation) |
| Bind table | `boot_partition1.slot=1`, `boot_partition2.slot=2` (identity) | **REPLAY** env dumps; T05 **LIVE** |
| `env` dual-copy integrity | copy A offset `0x0`, generation `5494`, 31 items, `data_len=1976`, header CRC valid, items CRC valid; copy B offset `0x800000`, generation `5493`, same counts, CRCs valid | **REPLAY** `B/env.img` parsed with UNR0 layout (`head_size=36`, CRC32 rules from `lk-boot-and-slot-fallback.md` §4) |
| Extra env key | `set_string = odji_probe2` (not in documented 30-key baseline; present in `B/env.img` and T05 LIVE) | **REPLAY**/**LIVE** recorded; harmless residue, but env backups carry it |
| Live baseline differences | T05 LIVE (2026-12-19) recorded `startup_counter≈572` (vs `486` in 2026-12-12 `B/env.img`), `boot.mode=none`, `crash_counter=0`, `bootrom_change_num=0`, `slot_switched` absent, `lk_log_num=0` | **LIVE** recorded in `n3-explore-recovery-gaps.md` §1; do not restore the older `B/env.img` blindly |
| Hardware boot selector `EXT_CSD[179]` | **Unknown from archive.** `B/metadata/extcsd.txt` is `open: Permission denied`; T05 LIVE `mmc_utils extcsd read /dev/block/mmcblk0` also returns `open: Permission denied` from `su:s0`. Implication of running slot_2/fw0900 and identity bind is that boot1/fw0900 is selected, but this is **not confirmed** (`HYPOTHESIS`) | **LIVE**/`STATIC` per T05 §2.5 |

### 1.2 Slot_1 contents vs fw-1000 OTA — byte-level verification

| Slot_1 artifact | Archive comparison | Result | Label |
|---|---|---|---|
| `system` (`B/system.img`, p13) | `A/fw-1000/ota/system.img` sha256 `266d921440405a9aa4d29dc91e99abd047ee52a5d7331e3570dd7104df682eea` | **Exact match**; `/build.prop` = `e3t_zv300-userdebug 9 PD1A.180720.031 32056 test-keys`, date `Tue Jun  9 03:30:37 CST 2026`, utc `1780947037` | **REPLAY**/**STATIC** |
| Slot_1 `system_new_sha1` / `zero_sha1` in env | `cdf32dc3a94572c5f3aa6db5c18f597467dcad53` / `353086cc8b03e0e119593d49fcae9e7dfc5dc8a0` over the updater-script ranges | **Computed SHA-1 matches** both the slot_1 image and `A/fw-1000/ota/system.img`; the same values appear in `A/fw-1000/ota/META-INF/com/google/android/updater-script` | **REPLAY** |
| Slot_2 `system_new_sha1` / `zero_sha1` | `82c0663658f410666c42d5601c2101d46fcb8bea` / `e10bc8e5a58b7cf14387a94f6c049e2145f13cd3` | Computed match against `A/zv300-0900/images/system.img` (= `B/system_2.img`, sha256 `2e9f75e3…`, build `29024`) | **REPLAY** |
| Slot_1 `normal` / `tos` / `scp` prefixes | `B/normal.img` first 29,458,400 B vs `A/fw-1000/ota/normal.img` sha256 `29faa3e7…`; `tos` first 516,480 B vs `5821a21d…`; `scp` first 81,952 B vs `8864f03f…` | **Exact prefix match** for all three (partitions are 32 MiB/16 MiB/16 MiB; OTA payload sizes shorter) | **REPLAY** |
| Slot_1 `/vendor` (`B/vendor.img`) | sha256 `95f63689…`, build props `32056`; **differs** from `A/fw-1000/ota/vendor.img` sha256 `125bf541…` in 7 files: `modem_firmware/sparrow2/{ap.img,cp.img,dsp.img,ipc.bin,l1c.img,pwr.bin,scp.img}` | All 7 slot_1 files are **byte-identical to `A/fw-1000/root_vendor/modem_firmware/sparrow2/za530_lite/`** (e.g. `ap.img` `d342783e…`; `cp.img` `f2a71e21…`; `dsp.img` `ee2412fa…`; `ipc.bin` `48062f16…`; `l1c.img` `68d97fa2…`; `pwr.bin` `a3b6ba7e…`; `scp.img` `03578880…`). This is the signature of `dji_sdrs_agent`'s runtime multi-type firmware relink (rescue-matrix §0.5), so slot_1 `/vendor` was modified after the OTA write (likely a prior boot of slot_1 or factory/provisioning). | **REPLAY**/**STATIC**; origin **HYPOTHESIS** |
| `boot0` | sha256 `664fdc90a04ea1bfcebdf77caa0f97131234d1f037d381afabbeec149cfb15dd`; first `1,127,904` bytes = `A/fw-1000/ota/bootarea.img` (`14c2609c…`) **bit-exact**; plaintext `IM*H` `date` at `0x468` = `0x20260609` (2026-06-09); last sector `0x3FFE00` contains ASCII `im` | **REPLAY**/**STATIC** (`lk-boot-and-slot-fallback.md` §1.1/§1.2/§3.4) |
| `boot1` | sha256 `435cc087c4d8b28cc05ead27aba5f06aa8ea7fd02074383107c8213ac908b7ee`; `date` at `0x468` = `0x20260325` (matches fw-0900 build date); last sector zero | **REPLAY**/**STATIC**; boot1 = fw-0900-era LK |
| `normal`/`bootarea` payload encryption | `file` shows `IM*H` PRAK/TBIE containers; LK body/M7 firmware encrypted (inner efuse layer for LK) | Body strings/diff **UNKNOWN** offline; generation identified only by plaintext header/date | **STATIC** (`lk-boot-and-slot-fallback.md` §1.3) |
| Backup kit caveats | `B/vendor_2.img` snapshot contains older operator mods (top-level `*.so`, `bg_*.jpg`, etc.) and top-level `sparrow2` runtime changes; `B/vendor.img` is slot_1; `n3-findings-20261218.md` says unit was cleaned to stock 0900 after `B` was taken (`vendor_2` now stock `b906140b…`). `safe_restore` kit verified locally by T05 (`verify --complete` OK). | Do not treat `B/vendor_2.img` as current active `/vendor`; fresh backup required before rehearsal | **REPLAY**/**STATIC** |

**Conclusion §1:** The docs' claim (`n3-next-rw-goals.md` lines 13–17) is verified: slot_1 is a complete fw-1000 `system/normal/tos/scp` generation with matching env hashes, and `boot0` is the fw-1000 LK. Additions/corrections:
- slot_1 `/vendor` is **not** byte-identical to the OTA vendor image; 7 `sparrow2` top-level files are `za530_lite` hashes.
- Hardware `EXT_CSD[179]` selection is **not** in the archive and was not readable from `su:s0` live; must be read from a permitted domain before switching.
- `B/env.img` is 2026-12-12 era (`startup_counter` 486, `set_string=odji_probe2`), not the current 2026-12-19 env.

---

## 2. fw-1000 vs fw-0900 security-relevant delta (static diff checklist + actual findings)

### 2.1 Scope and unchanged baseline

Compared `A/fw-1000/root` (system image build `32056`) vs `A/zv300-0900/root` (build `29024`) and `A/fw-1000/root_vendor` vs `A/zv300-0900/root_vendor` by path + sha256 (1,432 files in `/system` root tree, 180 in `/vendor`; no files added/removed; 94 system files and 46 vendor files hash-changed). Also compared decompiled sources `A/fw-1000/decomp/*` vs `A/zv300-0900/decomp/*`, decomp-rest where available, and function index `findings/reversing/index/{fw-1000,zv300-0900}.csv.gz` (Ghidra image base `0x100000`; `Ghidra address = ELF vaddr + 0x100000`).

**Unchanged / negative for the root and boot chain (`STATIC` hash equality):**

| Surface | Result |
|---|---|
| `/system/etc/init/*` (all rc files, services) | **Byte-identical** (`diff -rq` empty) |
| `/system/etc/selinux/*` (policy, property/service/file contexts, seapp, mappings) | **Byte-identical** |
| `/vendor/etc/*` including `vendor_sepolicy.cil`, SELinux contexts, `fstab.e3t`, vintf | **Byte-identical** |
| `sys_perf_monitor` | **Byte-identical**: sha256 `85bd05f08bee5db35769611c1d09e4c113a027b23ef5f621d59a2acc851418fb` |
| `init.e3t.usb.rc`, `setup_usb.sh`, `dji_e3t_platform_config.sh`, `save_lk_log.sh` | **Byte-identical** (hashes `e4bc5d5e…`, `904d3fd8…`, `5817aa3f…`, `e60efbbc…`) |
| `dji_update_engine`, `dji_upgrade`, `dji_agent`, `dji_config_store`, `boot_control`, `unrd`, `mmc_utils`, `adbd`, `vold`, `dji_fw_verify` | **Byte-identical** (function-index counts/sizes match; see also `n3-explore-recovery-gaps.md` for `vold` identical) |
| `libdji_sec.so` `6fca32c8…`, `libdji_secure.so` `5fb0a572…`, `libdji_crypto_lib.so` `ad5f3180…`, `dji_fw_verify` `136476ac…` | **Byte-identical** |
| `/vendor/public_key/*` (14 keys: AfterSales, Agriculture, AirLink, Base, Battery, Camera, DJIFlyCustom, FlightHub, FlySafe, Gimbal, RC, Security, Vision, Waypoint) | **All 14 sha256 identical** |
| `/system/etc/security/otacerts.zip` (`07762da7…`), `dji_dc_ecc_public_key.bin` (`3e6b072e…`), `logutil_pubkey_label_id.cfg` (`7eb39b60…`) | **Byte-identical** |
| `/vendor/default.prop` | Same keys; only build-version value changes (`ro.dji.build.version 10.00.59.41 → 10.00.62.24`) |

### 2.2 Actual findings — high-value security deltas

#### F1. `dji_blackbox` — new path-character whitelist closes 19/31 RCE (`STATIC`)

New function in fw-1000 only: `bb_misc_path_char_whitelist_check @ Ghidra 0x1381f0` (ELF `0x381f0`), size 360 B, hash `740b6b92b14b45cc`, decomp `A/fw-1000/decomp/dji_blackbox.c:14577-14650`. It returns 0 for valid / 1 for rejected. Rules:

- Rejects any path containing `..` (`strstr(param_1,"..")`, lines 14595/14625).
- Allows a byte only if it is ASCII letter (`(c & 0xdf) - 0x41 <= 0x19`), digit (`c - 0x30 <= 9`), `-` (`0x2d`), `.` (`0x2e`), `/` (`0x2f`), or `_` (`0x5f`); every other byte (including shell metacharacters `; $ ` & | ( ) < > \n ' " space`, etc.) is rejected with log `MIS, path_char_whitelist_check: '%s' contains disallowed char ...` (lines 14602-14610). Note `/` is allowed but `..` is forbidden, so traversal is blocked while absolute paths remain expressible.

Call sites (all new/changed in fw-1000):

| Gate | 0900 | 1000 | Effect |
|---|---|---|---|
| Parse gate in `bb_event_cb_log_export_ext` (`0900 @Ghidra 0x15ff80`, size 1388, hash `9b81f7b2377bb462`; `1000 @0x1602d0`, size 1460, hash `eafbf4e1bc08cf0b`) | No path check; copies client string directly into `DAT_0018cddc` and starts task (`0900 decomp:45050-45180`) | For new-version message (`ver==2`), checks `param_2+0x18` via whitelist before copying (`fw-1000 decomp:45145-45157`); on invalid path logs `EXP, log_path contains invalid characters, rejected.` and returns `duss_event_resp_err(param_1,param_2,0xd6,0,0)` (`dji_blackbox.c:45203`) | **Blocks 19/31 injection at the parse gate**; static response is error code `0xd6` (not `e8`/`0x00`) |
| Special-store path in `bb_exp_ext_log_export_start` (`0900 @0x1604f0`, 4460 B, `5acce737…`; `1000 @0x160890`, 4548 B, `e197b614…`) | No whitelist check on `param_3+4` special store path | Calls whitelist at `fw-1000 decomp:46783-46786`; invalid path logs at `:46849-46850`; returns error `0xd6` (`uVar11=0xd6` at `:46853`, sent via `duss_event_resp_err(...,uVar11,0,0)` at `:46888`) | Blocks malicious SD export store path |
| Async-export gate in `bb_exp_ext_log_export_for_async_resp` (`0900 @0x162580`, 960 B, `5467ffb6…`; `1000 @0x162980`, 1056 B, `eed4f3d8…`) | Only checks path non-empty (`0900 decomp:47558-47580`), then creates task | Re-checks stored `DAT_0018d23c` via whitelist (`fw-1000 decomp:47678-47685`); on failure logs `EXP, log_path contains invalid characters, rejected: %s` (`:47719-47720`) and sets status byte `0xff` in response (`:47724`) before `duss_event_resp_data_without_retcode` (`:47726`) | Closes race/second gate even if stored path came another way |
| `bb_misc_file_sanity_check` (`0900 @Ghidra 0x137e80`, 396 B, `c8c4480d…`; `1000 @0x138020`, 452 B, `d2d45de7…`) | Limit-dir list: `/system/`, `/vendor/`, `/proc/`, `/bin/`, `/sbin/` plus `..` check (`0900 decomp:14502-14565`) | Same list **plus `/etc/` and `/data/`** (`fw-1000 decomp:14533-14537`); still returns 1 if path is in any listed dir (`:14548-14566`). Used by `bb_exp_ext_log_export_pigz` at `fw-1000 decomp:47117` to reject those paths | Additional log-export path restrictions; not a new exec sink |

**Verdict F1:** The `19/31` `dji_blackbox` RCE (`bb_event_cb_log_export_ext` → `bb_exp_ext_log_export_start` → unquoted `system("busybox df | grep <client string>")`) is statically closed on fw-1000. Therefore:
- `exp_blackbox_rce.py` (`19/31` injection) is **fw-0900-only**.
- `safe_restore --auto`’s `dji_services` fallback transport (`vendor_push.rce_cmd`, 19/31) cannot work on fw-1000; no replacement transport is implemented.
- `n3_auto_root.sh` / `n3_reentry.sh` 19/31 path cannot re-root a running fw-1000 unit.
- **HYPOTHESIS (not live-verified):** an attempted 19/31 injection on fw-1000 should receive the static parse-gate error (`duss_event_resp_err` code `0xd6`) rather than `0xe8`/`0x00`; exact wire reply encoding depends on framework error handling. A benign whitelist-passing string still reaches `df | grep`, but cannot inject shell commands.

#### F2. `libduml_frwk.so` — new `device_name` whitelist before event-track gzip shell command (`STATIC`)

In fw-1000 only, the function named by its log strings `compress_latest_json_and_create_new_json` (`FUN_00317270 @ Ghidra 0x317270`, ELF `0x217270`; 0900 `FUN_00317240 @0x317240`, ELF `0x217240`) inserts a byte-loop before constructing the shell command (`A/fw-1000/decomp/libduml_frwk.so.c:216225-216244`):

- Rejects `device_name` bytes unless: ASCII letter, digit, `-`, `.`, or `_` (bitmask test at `:216230-216231`; `/` is **not** allowed here). Logs `[EVENT_TRACK]: ... unsafe char in device_name, refuse to compress: %s` and returns early (`goto LAB_003175c4`).
- In 0900 there is no such loop: after `param_1`/`param_2` null check and closing any open `FILE*`, it goes straight to `snprintf(local_170, "%s/ET_%s_%06d.json", "/blackbox/system/event_track", param_2, ...)` (`0900 decomp:216223-216224`) and then `snprintf(local_470, 0x100, "busybox gzip -cf %s > %s", ...)` (`0900 decomp:216235` approx / `fw-1000:216250`), executed via the helper at `FUN_00316d20` (1000) / `FUN_00316cf0` (0900).
- This removes shell-metacharacter/path-separator injection through `device_name` into the gzip shell command. Reachability from host/DUML was **not** established in this task (`HYPOTHESIS`: callers include `find_file_and_update_header` at `fw-1000 decomp:214498`; device_name originates from event-track state; label reachability UNKNOWN).

#### F3. `libupgrade_common.so` — missing `final_cmd` bounds check added (`STATIC`)

`upgrade_common_cmd_get_cmd_func`:
- 0900: `@ Ghidra 0x10d5e0` (ELF `0xd5e0`), size 656 B, decomp `A/zv300-0900/decomp-rest/libupgrade_common.so.c:4335-4410`.
- 1000: `@ Ghidra 0x10d620` (ELF `0xd620`), size 660 B (no decomp; disassembled `aarch64-linux-gnu-objdump -d --start-address=0xd620 --stop-address=0xd8b4 A/fw-1000/root/lib64/libupgrade_common.so`).
- 1000 adds after the sub-command lookup: load `final_cmd_count` at sub_cmd `+0x20` (`ldrb w5,[x26,#32]` at ELF `0xd740`), compute `param_3 - 1` (`sub w8,w23,#1` at `0xd744`), compare and branch to error if `count <= (param_3 - 1)` (`cmp w5,w8,uxtb; b.ls d84c` at `0xd748-d74c`), logging `[up_common_cmd] final_cmd[0x%02x] is out of range [0x01]~[0x%02x]` (rodata string at file offset `0x4241`; log line number `0xe4`).
- In 0900, after the sub-command lookup the code compares the count byte at sub_cmd `+0x20` against `param_2` (the sub-command index) and then indexes `final_cmd` array at `base + param_3*0x20` without a check of `param_3` against the final-cmd count (`0900 disasm 0xd700-0xd7c8`; decomp `:4366-4397`). **The 1000 change is a bounds/OOB-read fix in the upgrade command resolver.**

#### F4. `dji_sec` — one constant changes in the cid `0x01` device-version response (`STATIC`)

- Function `sys_common_dev_ver_get_handler @ Ghidra 0x109510` (ELF `0x9510`, size 308 B, same address/size both builds): 0900 hash `cdd04c85a01b5295`; 1000 hash `a1ea96c2dbcd510c`.
- Only semantic diff in the decompiled function (`fw-1000/decomp/dji_sec.c:508` vs `zv300-0900/decomp/dji_sec.c:508`): `local_47 = 0x3b29` → `local_47 = 0x3e18`.
- Per T07 `trackR7-readonly.md` §2.2 (live 0900 + static), `local_47` is response bytes `+0x11..+0x12` in the 30-byte payload returned by `duss_event_resp_data` (wire cid `0x01`, 31-byte success response = retcode + 30-byte struct): wire bytes changes `29 3b` → `18 3e`. Bytes `+0x00=0x12`, `+0x14=0x0a`, `+0x15..+0x18=keyrepo pack version`, `+0x19=1` are unchanged; log string is `[SYS common] current keyrepo version is %02d.%02d.%04d`.
- **Semantic meaning of the 16-bit constant is UNKNOWN** (not printed in log; no consumer reference found in the diff scope). The rest of `dji_sec` and `libdji_sec.so`/`libdji_secure.so`/`libdji_crypto_lib.so` are byte-identical.

#### F5. `dji_sys` — `check_is_valid_for_update_GPS_2_APP` return condition changed (`STATIC`, assembly-verified)

- Function `check_is_valid_for_update_GPS_2_APP @ Ghidra 0x26b760` (ELF `0x16b760`), size 500 B both builds; 0900 hash `e78e42d9507b8688` → 1000 hash `d70d4e5b2f48ef81`.
- Both send sync event `0x74/0x1040` via `duss_event_send_sync` and require response bytes `local_82c == 0 && local_82b == 0` (common/ack return codes); then:
  - **0900** (`0900 decomp:182550-182554`; ELF disasm `0x16b908-0x16b924`): returns 1 only if `(local_828 & 1) != 0` **and** `(local_808 & 1) != 0` **and** `(local_7e8 & 1) == 0`; otherwise 0. Assembly: `tbz` branches to invalid on zero for the first two bits, `tbnz` branches to invalid if last bit is one.
  - **1000** (`fw-1000 decomp:182550-182555`; ELF disasm `0x16b908-0x16b924`): returns 1 if `(local_828 & 1) == 0` **or** `(local_808 & 1) == 0` **or** `(local_7e8 & 1) == 0`; only returns 0 if all three bits are 1 (plus return-code bytes nonzero). Assembly: `tbz` branches to valid return on zero for first two, `tbnz` branches to invalid if last bit is one.
- Caller: `last_drone_info_to_dji_fly` at `fw-1000 decomp:184085` / `0900 decomp:184083`: if 0 logs `[ZV300] Avoid update GPS info to DJI FLY APP`; if 1 reads `/blackbox/last_drone_info` and forwards GPS info. This is a **business-logic gate change**, not a root/persistence path; it widens the condition under which GPS info is accepted. No other semantic code change was found in `dji_sys` decomp after normalizing addresses/build-stamp strings (remaining diffs are string-table address shifts and build timestamp `Mar 25 2026 12:18:18` → `Jun 9 2026 03:34:43` in `main`/`sys_event_query_device_info`).

#### F6. `dji_glasses` — feature additions, not a security regression found (`STATIC`)

- `gs_mw_media_file_get_file_name_request_cb`: 0900 `@0x122460`, size 356 B, hash `221a4690dc865e4a`; 1000 `@0x122520`, size 484 B, hash `3188cb41036dbaff`. New code parses `media://w=%d,h=%d,uuid=%d`, and if dimensions >999 calls new `playback_get_file_aspect_ratio(local_1fc,&local_200,&local_204)` to clamp/override requested dimensions to the file aspect ratio (`fw-1000 decomp:3640-3700`; new PLT wrapper `playback_get_file_aspect_ratio @ Ghidra 0x13d7a0`). No new shell/exec/path construction; still `strncpy` + `image_loader_request`.
- `gs_mw_callbacks_init` 6620→6632 B (`0900 @0x1256f0` → `1000 @0x125830`); new functions `camera_set_gimbalmid_cali @0x129980` (68 B; maps case 1/2/3/4 to `gimbal_set_calibration_wrap`/`gimbal_reset_mid_cali_status`) and PLT wrapper `gimbal_reset_mid_cali_status @0x13df00`. No new suspicious strings beyond these feature names.

### 2.3 Other changed binaries/libs — classification

| Object | Change vs 0900 | Security assessment |
|---|---|---|
| `dji_amt` | Build timestamp/rodata only; decomp diff only `main`/`snprintf`/`sprintf` string-address shifts; `amt_alloc_and_run_task_thread`, `check_single_slot_sha1` hashes changed only from string-table layout | **No semantic delta identified** (`STATIC`); AMT TA client binary rebuilt. Re-verify if relying on AMT command parser. |
| `dji_arhome` | +784 B; new AR vector-ball attribute functions (`ARNativeARDevice_SetArVectorBallAttribute`, `DuArMarkerAttributeArMarkerAttribute_onUpdateVectorBallAttribute`), several size changes; new log `camera type changed %d -> %d, cleaned ARDATA buffer` | Feature/bugfix (buffer cleanup); not root chain. |
| `dji_wlm` | `wlm_link_switch_handler` +8 B (same Ghidra address both builds; exact address verified from decomp) | Unaudited minor logic change; no new strings/shell sinks. |
| `libapp_util.so` | New `HeadTrackVectorCameraAngle`, `GimbalMidCali` classes, photo aspect ratio override, AuxiliaryLiveview vector camera; new messages only (no shell/exec strings) | Feature churn; increases code surface; no root-chain primitive found in diff. |
| `libew_gls.so` | Large UI/feature delta (+~164 KiB; 111 new symbols, 45 size-changed funcs: GimbalMidCali, VectorBallCameraAngle, Gallery/Notification/AuxiliaryLiveview UI) | Feature churn; not exhaustively audited; no new native exec/service. |
| `libwl_codec.so` | `wl_codec_vdec_skip_disp` 668→844 B; new warnings when not skipping garbled frames (`Ond-GDR dec_error`, `num_recon`) | Codec robustness change; not root chain. |
| `libwlm.so` | 11 channel-parse functions changed hashes (same sizes) | Unreviewed parser changes; not root chain. |
| `libduml_async_remux.so` | Imports `gmtime_r` replacing `gmtime`, `localtime_r`, `mktime` | Thread-safe time fix; not root chain. |
| `libupgrade_common.so` | See F3 | **Bounds check added** (hardening). |
| `libduml_orte.so` | Compile timestamp string only (`Mar 25 2026 12:16:21`→`Jun 9 2026 03:32:46`) | Build-only. |
| `dji_hms`, `dji_gfsk_agent`, `dji_sdrs_agent`, `dji_media_player`, `dji_media_server` | Build timestamp/string-table shifts (`dji_media_player` compile string only; `dji_sdrs_agent` device-info build timestamp; `dji_hms` build string; `dji_media_server` no semantic diff in decomp) | Build-only. |
| `Image_k2`, 54 kernel modules, `lib/modules/*.ko` | All hashes changed; `Image_k2` 5,212,168 B both; modules mostly same sizes (kheaders 3,912,808→3,912,424) | Rebuild / potentially real kernel module changes; **not decompiled here — UNKNOWN**; cannot rule out security-relevant kernel delta. |
| `omx_playertest`, `test_mux`, `test_fan_capture.sh` | Test/benchmark binaries changed; `test_fan_capture.sh` PWM/fan speed constants 35→55 (`2250→5452`, `7250→10258`) | Non-production test artifacts; thermal profile change. |

### 2.4 DUSS routes / dynamic commands / init services

- **No init/service changes:** all `/system/etc/init/*.rc` and `/vendor/etc/*` byte-identical (`diff -rq` empty); no service added/removed; no SELinux policy or property context change. `vold` identical.
- **`dji_sys` DUSS dynamic command registration unchanged:** `sys_platform_e1e_wm280_post_init` (`@Ghidra 0x2162b0`, 768 B) has identical hash `f1858c60d20b0090` in both builds; decomp shows identical registrations: `set 0x00 / id 0x42` (upgrade push), `0x54/0x10`, `0x54/0x11`, `0x54/0x12` (file transfer), **`0x54/0x30`** (SWARM upgrade control/md-upgrade sink), and `set 0x09 / id 0xc0` (firefly). `sys_event_swarm_upgrade_control` (`a07705c2289e1791`), `swarm_fw_upgrade_task` (`de21bb133164be3d`), `swarm_md_upgrade_task` (`9a80a33d1a005446`) are byte-hash identical. **The fw-0900 self-host-only `0x54/0x30` sink persists unchanged on fw-1000.**
- **`dji_blackbox` handler surface:** same DUML 0x5d set / 0x19 id / 0x31 handler exists but path whitelist applies (F1). `libduml_frwk.so` event-track check (F2) does not change DUSS routing; only a command-string safety check. `etc/dji.json` changes only fan values; no route table change. `dds.json` IP whitelist/peerlist change does not change binary routing code (`libduml_fastrtps.so` is byte-identical), but changes which peer IPs are allowed/contacted (see §2.6).
- **`dji_sec` command surface:** same cid `0x01` handler address; only version payload constant changed (F4).
- **New/changed daemons:** no brand-new service binaries; changed binaries are existing daemons/libs listed above.

### 2.5 Keys, TAs and sealed containers (`STATIC`)

| Item | 0900 | 1000 | Assessment |
|---|---|---|---|
| `/vendor/ta/09db16c0-873b-4fed-b87ea5d2b86293a2.ta` (TA2 `libfw_util_ca.so` verify trustlet, 203,296 B) | sha256 `1bc92808c1edced29e4b2e3a2f796bb61c2136de8d0a8aa2250a594b3b806e6c` | sha256 `17768c13cdc824b99a47b322895a54a8b9a0452fcefaebb4a57b5c2d93039a48` | **Changed; sealed IM*H/TBIE container, all six public TBIE keys failed to decrypt in prior work (`n3-tee-amt-ta.md` §7)** → decrypted diff **UNKNOWN** |
| `/vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (AMT trustlet: unrd/RPMB/keyrepo/antirollback, 284,384 B) | sha256 `b60ae3409bb2a520be755f579a376bac2711a35a2e3b4f853d6a84068803b408` | sha256 `a4035194bd852fe785a410c69f5b2b5867432514680f4358b65a4544f23bc0a3` | **Changed; sealed TBIE → UNKNOWN**; relevant to RPMB/unrd/anti-rollback behavior; cannot diff offline |
| `/vendor/public_key/*` (14) | identical to 1000 | identical | **Unchanged** |
| `/system/etc/security/otacerts.zip`, `dji_dc_ecc_public_key.bin`, `logutil_pubkey_label_id.cfg` | unchanged | unchanged | **Unchanged** |
| `libdji_crypto_lib.so`, `libdji_sec.so`, `libdji_secure.so`, `dji_fw_verify` | unchanged | unchanged | **Unchanged** (only `dji_sec` CLI binary has F4 constant change) |
| `bootarea.img` / boot0 LK + M7 firmware, `normal.img`, `tos.img`, `scp.img` | separate hashes | changed | Sealed/encrypted (`IM*H` PRAK/TBIE; inner efuse layer for LK/kernel) → body diff **UNKNOWN**; `boot0` vs `boot1` plaintext header/date evidence only (`lk-boot-and-slot-fallback.md` §1) |
| Sparrow2 modem firmware | `/vendor/modem_firmware/sparrow2/` | **40 of 72 files changed** vs 0900; 32 unchanged. Changed: top-level `ap,bootarea,cp,dsp,l1c,scp`; `wa020/wa520/wa521/wa530`: `ap,cp,dsp,l1c,scp`; `za530_lite`/`za530_pro`: `ap,cp,dsp,ipc,l1c,pwr,scp`. Unchanged: `amt.bin`, NVRAM/IPC/pwr/share files as listed | Binary blobs; diff **UNKNOWN**; affects radio-die firmware at boot / SDRA switching; backup before boot |
| DSP vendor firmware | `firmware/dspf/dsp_bandwidth_fw/ss_dsp0.fw`, `ss_dsp1.fw` changed (hashes differ; same size 35,968 B) | binary blobs | **UNKNOWN** |

### 2.6 Configuration/property deltas with operational/security impact

| File (`root/etc/...` unless noted) | Change | Evidence / effect |
|---|---|---|
| `device_table.json` | `host_info.rndis0_ip`: `192.168.60.2` → `192.0.2.2` | Parser: `dji_sys` `sys_load_config_from_json` builds `rndis%d_ip` (`fw-1000 decomp:8778`), calls `sys_device_read_rndis_ipconfig @ Ghidra 0x199260` (`:33714-33750`), stores in `DAT_00295de8`; `device_sm_net_connect` uses it to configure `rndis0` (`fw-1000 decomp:31263,31371`; `sys_device_set_ip_for_general_net`). **Expected runtime effect on fw-1000: RNDIS device IP becomes `192.0.2.2`** (unless property `dji.sys.ip` is non-empty). Host scripts `tools/root/n3_auto_root.sh:45-48`, `tools/root/n3_reentry.sh:58`, `tools/duml/perma_root_fast.py` RCE transport hardcode `192.168.60.2`. USB ffs ADB should still enumerate, but host RNDIS route/ping/TCP-5555 assumptions break. **STATIC** chain; live effect **HYPOTHESIS** (not booted). |
| `dds.json` | `remote_peerlist` `192.168.100.4`→`192.0.2.4`; `local_whitelist` `192.168.100.3`→`192.0.2.3` | Parsed by `libduml_fastrtps.so` (`decomp:13356,13927,14014,14207`); binary itself unchanged. Effect on DDS discovery/whitelist **UNKNOWN/HYPOTHESIS**; likely build-time documentation-range IP sanitization, but could affect inter-process/network DDS. |
| `upgrade.json` | FTP `ip_addr`: `192.168.60.2` → `192.0.2.2` (only hunk) | `update-engine-repair.md` §3.1 noted this exception; FTP engineering pull path is config-gated/disabled (`enable_storage_upgrading=disable`), so likely inert; no new upgrade/verify bypass observed. |
| `dji.json` | `pwm_duty 30→55` (line 405); panel fan curve first band `fan 50→55` (line 428) | Thermal/fan policy only; no DUSS route or verify change. |
| `products.json` | Adds product code **289** (`name: wa030`, type `fpv`, `sdr_type 144`, `bvision 63`, certification `certify_c0 ver 0`, features `flight_record`) | New product support; explains new WA030/feature code in `libapp_util/libew_gls`; compatibility expansion, not a root path. |
| `hms_errorcode_list.txt`, `hms_errorcode_remap.txt`, `hms_errorcode_remap_level.txt` | Add error codes `0x16090022, 0x16090026, 0x1609002f, 0x16090031, 0x16090032, 0x1C00020C, 0x1D020005`; add remaps `0x1D020005→0x00131A0C` (level 2), `0x1C00020C→0x00131C23` (level 3) | Telemetry error table update; no security logic. |
| `etc/prop.default`, `build.prop`, `root_vendor/build.prop`, `root_vendor/default.prop` | Build `29024→32056`, date `Mar 25→Jun 9 2026`, host `…w99v2→…grzn9`, fingerprint/recovery_id updated; `ro.dji.build.version 10.00.59.41→10.00.62.24` | Build metadata; `ro.dji.build.version` matches fw-1000 2805 image `10.00.62.24`; expect env `dji.build.version` check after boot (writer not identified in diff). |
| `root_vendor/firmware/dspf/.../ss_dsp0.fw`, `ss_dsp1.fw` | Hashes changed | Binary firmware; UNKNOWN. |

### 2.7 Concrete offline diff checklist (what is done vs what still needs live/other tooling)

| # | Check | Result / status |
|---|---|---|
| 1 | `system`/`vendor` root tree file-level diff + file counts | **Done** (`REPLAY`): 94/1,432 system and 46/180 vendor files changed; no added/removed files |
| 2 | Init rc/services diff | **Done** (`STATIC`): identical |
| 3 | SELinux policy / contexts / vendor sepolicy diff | **Done** (`STATIC`): identical |
| 4 | `sys_perf_monitor` + hook scripts diff | **Done** (`STATIC`): `sys_perf_monitor` identical; `boot-adb.sh`/`usb_adb.sh` are in repo assets not in firmware root; hooks depend on `/blackbox`+`/data` which are separate partitions |
| 5 | `dji_blackbox` 19/31 whitelist char set + all gates (parse/special/async) | **Done** (`STATIC`/`REPLAY`): exact chars/rules and call sites identified; **live response code not verified on 1000** |
| 6 | `dji_sec` / `libdji_secure` etc. diff | **Done**: only one constant in `dji_sec` handler; other security libs identical; semantics of constant UNKNOWN |
| 7 | `dji_glasses` / `dji_sys` / changed daemons function diff | **Done** for named binaries (`STATIC`); `dji_sys` GPS gate F5; `dji_glasses` features F6; remaining daemons build/feature-only per decomp strings; kernel modules/`Image_k2` UNKNOWN |
| 8 | DUSS routes/dynamic commands | **Done**: `dji_sys` post-init registration identical including `0x54/0x10..12, 0x54/0x30`; no new DUSS route in configs; `dds.json` IP whitelist changed |
| 9 | Keys/certificates | **Done**: 14 vendor public keys + system otacerts + ECC key + logutil cfg + crypto/sec libs identical; **both vendor TA containers changed sealed** |
| 10 | Config/JSON/property diff | **Done**: table §2.6; RNDIS IP change is the key operational delta |
| 11 | `libduml_frwk` / `libupgrade_common` hardening | **Done** (`STATIC`): F2/F3 exact code checks |
| 12 | Kernel modules / `Image_k2` / encrypted `normal`/`bootarea`/TA payload diff | **Cannot do offline**: hashed and changed; payloads/TA sealed/encrypted (`UNKNOWN`) |
| 13 | Actual runtime behavior on fw-1000 (boot, whitelist reply code, RNDIS IP, hooks, TA version) | **Not executed**; requires operator-gated rehearsal below (`HYPOTHESIS` until tested) |
| 14 | `/res/keys` set and recovery L2 behavior on 1000 | **Cannot do offline** (inside encrypted normal ramdisk) (`lk-boot`/T05) |
| 15 | Verify current live slot_1/slot_2 drift vs archive | **Not re-run in T08**; last recorded live T05 2026-12-19 matches slot keys/build; fresh read-only baseline required before rehearsal |

---

## 3. Verified vs hypothesis summary

**Verified (static/replay):**
- Slot_1 `system` = fw-1000 OTA image (`266d9214…`, build 32056); env `slot_1.system_new_sha1` = `cdf32dc3…` computed from it; slot_2 `system_2` = 0900 build 29024 (`2e9f75e3…`) with env hashes `82c06636…`/`e10bc8e5…`.
- Slot_1 `normal`/`tos`/`scp` OTA payload prefixes exact; slot_1 `/vendor` differs in 7 top-level Sparrow2 files equal to fw-1000 `za530_lite` variant.
- `boot0` = fw-1000 OTA `bootarea.img` bit-exact (plus `im` marker at `0x3FFE00`), date `0x20260609`; `boot1` date `0x20260325`.
- `dji_blackbox` path whitelist exists only in 1000; exact allowed char set; parse/special/async gates; static error `0xd6`.
- `libduml_frwk` device_name whitelist exists only in 1000; exact allowed char set; guards event-track gzip shell command.
- `libupgrade_common` final_cmd bounds check added in 1000.
- `dji_sec` cid `0x01` response bytes `+0x11..+0x12` changed `29 3b` → `18 3e`.
- `dji_sys` GPS validity condition changed; dynamic command registrations unchanged.
- No init/SELinux/service/key changes; TA containers, 40/72 Sparrow2 modem files, 2 DSP firmwares, 54 kernel modules, encrypted boot/system components changed but payloads unknown.
- RNDIS IP config (`192.168.60.2`→`192.0.2.2`) is parsed by `dji_sys` for `rndis0`.

**Hypothesis (not yet exercised):**
- Booting slot_1/fw-1000 changes live RNDIS IP to `192.0.2.2`, breaking host 192.168.60.2 route/ping/TCP tools while USB ffs ADB still works if hooks fire.
- `sys_perf_monitor` hooks (byte-identical) will execute `/data/dji/boot-adb.sh` on fw-1000 and bring up root ADB as on 0900, provided hooks/scripts are correctly armed and `/data`/`/blackbox` survive (they are separate partitions). Not proven on fw-1000 and currently unarmed on the unit.
- fw-1000 19/31 response to injection is error `0xd6`; exact wire response not live-verified.
- Current hardware `EXT_CSD[179]` selects boot1/fw0900; selector is not measured in archive/live.
- TA/modem/kernel updates do not alter the anti-rollback/unrd path or boot outcome; **unknown and cannot be assumed**.
- Assistant 0900 downgrade works on N3 from fw-1000 and is not blocked by the updated TA/anti-rollback; **unverified (`EXTERNAL`/`HYPOTHESIS`)**.

---

## 4. Staged hazard-gated rehearsal runbook — **PLAN ONLY, DO NOT EXECUTE WITHOUT OPERATOR APPROVAL**

> **WARNING:** This section is a proposed procedure, not an authorization. It changes `env` and `EXT_CSD[179]`, reboots into a different LK/OS generation, closes the 19/31 host re-entry path, changes network config and TA/modem runtime, and has **no proven rollback from a failed fw-1000 boot**. Execute only after the operator explicitly approves, after a fresh verified backup, after a verified recovery path exists, and with exclusive hardware access (hazard H13). Do not run any command below as part of T08; T08 performed none.

### 4.1 Preconditions and hard NO-GO gates

| Gate | Requirement before proceeding | Why / evidence | Status now (archive/live record) |
|---|---|---|---|
| **G0 Authorization** | Explicit operator approval for this specific rehearsal (write env/EXT_CSD, physical power-cycle, boot slot_1/1000); exclusive device time; acceptance of residual brick risk | AGENTS.md §1; `n3-operational-hazards.md` H4/H13; no live slot switch/fw1000 boot ever exercised (`n3-explore-recovery-gaps.md` §6) | **NOT GIVEN / NO-GO** by default |
| **G1 Fresh backup + verify** | Fresh read-only backup of all 26 targets (esp. `env`, `boot0`, `boot1`, `system`/`system_2`, `vendor`/`vendor_2`, `blackbox`, `userdata`-config) with SHA256 manifest, plus local verification and UNR0 CRC check; preserve 2026-12-12 kit separately. Fix/avoid known `safe_restore` defects (G5 broken `androidboot.slot_suffix` parse, G9 misses `/system`/`/vendor`, G6 allows both boot partitions, G7 no UNR0 validation; T05 §2.4) before trusting gates | `rescue-matrix.md` §0; T05 §0/§2.4; `B/vendor_2` stale | **Not done in T08**; 2026-12-12 kit stale (`vendor_2` mods, `env` gen 5494) |
| **G2 Read current state** | Read-only baseline: `cat /proc/cmdline`, `getprop`, `unrd` full dump, `/proc/mounts`, `/dev/block/by-name`, `/dev/block/mirror`, `force_ro`, `/data/dji`, `/blackbox/system/sys_perf`, `dmesg`/logs. Read `EXT_CSD[179]` via a domain that can open `/dev/block/mmcblk0` (e.g. read-only `mmc_utils extcsd read` through already-proven `dji_services` 19/31 RCE with operator approval); record selected boot partition. Do not assume selector = 2 from slot_2 alone | T05 §1/§2.5: `su:s0` `mmc_utils` open denied; selector unknown; `/dev/block/mirror` inverse symlinks while slot_2 | **Not re-run**; last T05 LIVE 2026-12-19 baseline available |
| **G3 Re-entry/recovery proof** | Before booting 1000, have a **verified** way to restore control if 1000 fails/no root: (a) cold-boot-test the armed `sys_perf` hook + `/data/dji/boot-adb.sh`/`usb_adb.sh` on known-good 0900 and confirm root ADB returns without host 19/31 (new boot_id in `perma.log`); (b) ensure a `dji_services`-context rollback helper (or equivalent) can write env + EXT_CSD if 1000 boots without usable host transport — note `su:s0` cannot write env/EXT_CSD per SELinux (`selinux-and-injection.md` §1; T05 §2.6) and 19/31 is closed on 1000; (c) verify Assistant 0900 downgrade path or explicitly accept that it is unverified. **Do not rely on `n3_rescue.py rearm`** (writes literal `\;` filenames; T05 §2.2) | T05 gaps G-1/G-3/G-5/G-7/G-13; `n3-root-and-persistence.md`; `perma_root_fast.py`; `tools/rescue/assets/boot-adb.sh` | **NO-GO currently:** unit recorded unarmed, `/data/dji/boot-adb.sh` absent (cleaned stock 2026-12-18; T05 §1/persistence row), `n3_rescue.py slot switch`/`rearm` defective; Assistant downgrade untested |
| **G4 Persistence self-sufficiency** | On 0900, install `/data/dji/boot-adb.sh` + `/data/dji/usb_adb.sh` (from `tools/rescue/assets/` or `artifacts/permaroot/`), arm exactly 4 real hook filenames per dir in all 4 `/blackbox/system/sys_perf/{0..3}` using exact `;` names (`perma_root_fast.py` / `boot-adb.sh` names), remove `.tar.gz` archives from those dirs (T05 live: `sys_perf/0` had only `log.tar.gz`), verify 16 exact names byte-for-byte, ensure `/data/dji/perma_off` absent. Optionally arm `/data/sysmode/ac103_disable_shutdown`; note `keep_awake.sh` not N3-soak-tested. If using custom `/blackbox/system/odji/` copy as in `n3-next-rw-goals.md`, treat that one-line path change as a separate operator-gated change and retest on 0900 | `n3-root-and-persistence.md` §1/§3; `n3-permaroot-hunt.md`; `n3-next-rw-goals.md` §A; T05 §1/§2.2 | **Not in place now**; requires operator-approved writes to `/data`+`/blackbox` and a 0900 cold-boot rehearsal (requires reboot approval, not part of T08) |
| **G5 Slot/selector state consistent** | Env `boot.mode=none`, `force_ota=no`, counters 0, bind identity `boot_partition1.slot=1`, `boot_partition2.slot=2`; target slot_1 bootable/successful=1; other slot_2 bootable/successful **left 1** (so 0900 fallback remains marked bootable); no stale `/cache/recovery/command`; `boot.mode` not recovery. Confirm no `/data/dji/perma_off` | `lk-boot.md` §2/§4/§7; `update-engine-repair.md` §6/§7.5 | Archive/T05 baseline mostly matches; re-verify fresh |
| **G6 Hardware/power access** | Physical power-cycle access and USB isolation confirmed; know that `adb reboot`/`reboot` is LSM-denied from adb context on N3 (`rescue-matrix.md` §1/pending; T05 §2.5) — reboot requires physical power button/power cycle or approved `sys.powerctl` path; avoid `route_control` (H5) | `rescue-matrix.md`; `n3-operational-hazards.md` H5 | Required operator confirmation |
| **G7 No incompatible activity** | No other agent/session using device; no state-changing DUSS cids (H10/H11), no wms `0x1b` (H6), no `setprop dji.system_service 0` (H7), no RPMB/antirollback/efuse/license commands (H1/H2/H3/H8), no RF TX needed (H12) | `n3-operational-hazards.md` §1–2; T05 | In effect for runbook |

**If any gate is NO-GO: stop; do not proceed to Stage 4.**

### 4.2 Hazard register mapping for this rehearsal

| Hazard | Relevance to OTA rehearsal | Control |
|---|---|---|
| H1 RPMB, H2 anti-rollback write, H3 license | Do not touch; rollback/Assistant may read anti-rollback only. Current TEE read recorded `0xdc610000` (low byte 0) and image `anti_version=0` | Never invoke RPMB/antirollback/license write commands (`sec_comm` subcmd 5 etc.); treat RPMB as irreversible |
| H4 Boot images/partitions/`/system` | Rehearsal only flips env active flags and `EXT_CSD[179]`; it does **not** write `boot0`/`boot1` or system/vendor partitions. Risk is brick/bootloop with no AP BootROM/fastboot and no proven slot-switch recovery (G-1/G-3) | Keep slot_2 bootable/successful; keep boot1/boot0 backups; never write boot partitions or `/system`; no `bootarea update` |
| H5 USB transport | Do not use `route_control`, `00/8f`, `51/05` or burst `msg_send`; fw-1000 RNDIS IP changes to `192.0.2.2`, so host 192.168.60.2 scripts fail; USB ffs ADB is separate | Use direct USB adb/Pi; update host route to `192.0.2.2` only if network path needed; re-entry script `n3_reentry` only usable on 0900 with updated interface |
| H6 wms 0x1b | Never fire during rescue/rehearsal | Prohibited |
| H7 `dji.system_service 0` | Tears down USB gadget/requires physical power-cycle | Prohibited |
| H8 eFuse | Never invoke `efuse_pro` | Prohibited |
| H9 OP-TEE RPC starvation | Avoid malformed/unneeded TEE probes during rehearsal; if using TEE reads, background with timeout/log and check `ps` after | Minimal/no TEE probes |
| H10/H11 State-changing DUSS cids / sweeps | Do not fire; optional 19/31 probe is read-only-ish but on 0900 executes `df|grep`, on 1000 should reject; avoid sweeps | Only known-safe read-only probes with operator approval |
| H12 RF | New Sparrow2 modem firmware in fw-1000; booting slot_1 may initialize different radio firmware; no TX planned. Regulatory responsibility operator | No RF TX; do not change geo/SDR state; observe only |
| H13 Shared hardware | Serialize; verify no other captures/sessions | Exclusive window |

### 4.3 Stage plan (all commands illustrative/planned; **do not run without G0–G7**)

#### Stage 0 — Read-only baseline capture (no writes)
1. Run `python3 tools/rescue/n3_rescue.py detect` and host-side fresh backup per §4.1 G1; fix known `safe_restore` gates or use explicit independent verification; store backup timestamped separately from `B`.
2. Record read-only: `/proc/cmdline`, `getprop` (build/slot/usb), `unrd` full, `/proc/mounts`, `/dev/block/by-name`, `/dev/block/mirror` symlinks, `/sys/block/mmcblk0boot{0,1}/force_ro`, `/data/dji` ls, `/blackbox/system/sys_perf/{0..3}` ls, `perma.log`/`perma_off` absence, `mmc_utils extcsd read` via permitted domain (G2), `dji.build.version`, `startup_counter`.
3. Record hook baseline counts (currently expected 0 real hooks, `log.tar.gz` in dir 0 per T05 LIVE 2026-12-19). Save `unrd` raw to host; parse/verify UNR0 CRCs offline.
4. Confirm `EXT_CSD[179]` selected boot partition and bind table; if selector is not 2/boot1 or cannot be read, **STOP** (G2).

#### Stage 1 — Prepare fw-1000 persistence and recovery capability (on 0900; still no slot switch/reboot until separate approval)
1. Install `/data/dji/boot-adb.sh` and `/data/dji/usb_adb.sh` from repo assets (currently absent per stock cleanup/T05). Verify hashes.
2. Clean `/blackbox/system/sys_perf/{0..3}` of `.tar.gz` archives; arm 4 exact hook files per dir using correct literal `;` names:
   `ktop.log.999990{N};x=${PATH:0:1};sh ${x}data${x}dji${x}boot-adb.sh` (`N=1..4`) in dirs `0,1,2,3`; verify `ls` shows 16 exact names, 4/dir, no escaped backslashes.
3. Optional/separate gate: prepare a `dji_services`-context rollback mechanism (e.g., conditional code path in `/data/dji/boot-adb.sh` or a separate hook payload triggered by a marker file such as `/data/dji/rollback_to_0900`, capable of `unrd -s ...` + `mmc_utils bootpart enable 2 1 /dev/block/mmcblk0` inside `u:r:dji_services:s0`). **This is untested on N3**; if relied on as recovery, validate script syntax/host behavior and test the mechanism on 0900 without changing slot state (or explicitly accept risk with Assistant fallback). Note `unrd -d` ioctl `0x7582` is denied in `dji_services`; prefer `unrd -s`/flush and avoid delete; `slot_switched` is already absent.
4. Do not write `/vendor` or `/system`; optional `md_upgrade.zip` planting is not a recovery path (0x54/0x30 remains self-host-only unreachable, `n3-permaroot-hunt.md` §7) and is unnecessary for this rehearsal; avoid adding unverified state.
5. Stage operator-approved cold-boot test on 0900 (requires reboot approval, not T08): physically power-cycle 0900, wait for perma-root; confirm `perma.log` new boot, `perma_bootid` == `/proc/sys/kernel/random/boot_id`, hooks re-armed, ADB root returns, `usb_switched_<bootid>` marker, `sys.usb.state` includes adb. Only after this passes is the sys_perf hook path considered usable for the 1000 rehearsal. (T05 notes `reboot` denied from adb; use physical power-cycle per operator procedure.) If hooks fail, STOP and fix before any 1000 switch.
6. Confirm host awareness of fw-1000 RNDIS `192.0.2.2`; prepare host commands that use USB adb serial and/or update RNDIS route to `192.0.2.2` (do not rely on 192.168.60.2 scripts for 1000). Confirm Assistant downgrade option/PC availability and document that it is unverified (§4.3 Stage 5).

#### Stage 2 — Pre-switch gate (still on 0900)
1. Verify fresh backup + local hashes for `env`, `boot0`, `boot1`, `system` (slot_1), `vendor` (slot_1), `normal/tos/scp` slot_1; record `boot0`/`boot1` hashes (`664fdc90…`, `435cc087…`), env generations, selector readout.
2. Verify current env shape (`unrd`): `slot_2.status_active=1`, `slot_1.status_active=0`, both bootable/successful=1, `boot.mode=none`, `force_ota=no`, `crash_counter=0`, `wipe_counter=0`, `bootrom_change_num=0`, `slot_switched` absent, bind keys 1/2, no stale `/cache/recovery/command`.
3. Verify hooks (16 exact names), scripts present, `perma_off` absent, `sys_perf/0..3` no competing archives; record `/data/dji/perma.log` baseline and `boot_id`.
4. Confirm `dji_services` transport works on 0900 (read-only/probe or approved command) for pre-switch env/EXT_CSD writes; confirm the command domain can actually open `/dev/block/mmcblk0` and `/dev/unrd` for the planned writes (test with read-only queries first; do not write yet).
5. Stop conditions: any mismatch, any missing backup, no cold-boot perma-root proof, unknown EXT_CSD, or no accepted rollback → **NO-GO**.

#### Stage 3 — Switch env + hardware selector to slot_1/fw-1000 (writes; operator-approved only)
Intended change set (all writes in a domain allowed to write `/dev/unrd`/env and `/dev/block/mmcblk0`, e.g. `u:r:dji_services:s0` via approved 19/31 command wrapper on 0900; **not** plain `su:s0`, and **not** the defective `n3_rescue.py slot switch`):
```text
# illustrative only — DO NOT EXECUTE WITHOUT G0-G7
unrd -s boot.mode none
unrd -s force_ota no
unrd -s crash_counter 0
unrd -s wipe_counter 0
unrd -s bootrom_change_num 0
unrd -s boot_partition1.slot 1
unrd -s boot_partition2.slot 2
unrd -s slot_1.status_bootable 1
unrd -s slot_1.status_successful 1
unrd -s slot_1.status_active 1
unrd -s slot_2.status_active 0
# Leave slot_2.status_bootable=1 and slot_2.status_successful=1 intact for fallback.
```
Then hardware selector:
```text
# EXT_CSD[179] value 1 = boot from mmcblk0boot0 (fw-1000 LK), ack bit 0x40
mmc_utils bootpart enable 1 1 /dev/block/mmcblk0
```
Notes:
- **No boot partition content write is needed**: `boot0` already matches fw-1000 `bootarea.img`; `boot1` remains fw-0900. Do not run `mmc_utils bootarea update`, do not write `boot0`/`boot1`, do not toggle `force_ro` unless required by an approved tool path and restore `force_ro=1` afterward.
- **Order/readback:** env first, verify `unrd` (all keys, both copies/CRC if possible); then `mmc_utils bootpart enable 1 1`; read back `mmc_utils extcsd read /dev/block/mmcblk0 | grep -i part_config` and confirm Boot partition 1 / ack bits; verify `unrd` still shows `boot.mode=none`, slot_1 active=1, slot_2 active=0, bind identity. Check boot0/boot1 sha256 unchanged (where readable).
- **Pre-power-check:** While still live on 0900, verify the intended rollback write commands/domain are ready and can revert env (`slot_2.status_active=1`, `slot_1.status_active=0`, EXT_CSD value 2) if aborting before power-cycle. If aborting here, revert env + `mmc_utils bootpart enable 2 1 /dev/block/mmcblk0`, verify readback; no reboot needed until readbacks match.
- **Power-cycle:** use physical power-cycle (adb `reboot` is LSM-denied). Do not interrupt power after starting unless necessary; if boot hangs, follow rollback §4.3 Stage 5.
- Expected boot target: hardware boot partition 1 (`boot0`, fw-1000 LK) → cmdline `androidboot.slot_suffix=1` → slot_1 (`system` p13, build 32056) / `vendor` p15 (build 1000, with za530_lite top-level sparrow2 files). If boot instead lands on 0900/slot_2, record that outcome; do not repeat flip blindly.

#### Stage 4 — Boot acceptance & observability on fw-1000 (read-only observations; operator-monitored)

Allow enough time for boot and `sys_perf_monitor` hook (documented `sys_perf` runs around ~68 s in prior boot timeline; compressor release can be slow; boot-adb `LATE=1800`). Do not hammer `19/31` or send state-changing DUSS commands.

| Observability item | 0900 baseline (archive/T05) | Expected fw-1000 result / check | Failure action |
|---|---|---|---|
| USB enumeration | `2ca3:0020` stock composition, adb after boot-adb switch | Device enumerates; if hooks fire, `adb devices` shows serial with root (`adb shell id` uid=0, `u:r:su:s0`); hook path is the only expected re-entry on 1000 | If no ADB after reasonable wait: check `lsusb`, DUML presence; do not assume 19/31; go to rollback §4.3 Stage 5 |
| Build / slot | `ro.build.version.incremental=29024`, `ro.boot.slot_suffix=2`, `ro.bootimage.build.fingerprint …/29024`, `ro.vendor.build.fingerprint …/29024`, `ro.dji.build.version=10.00.59.41` | `32056`, `slot_suffix=1`, fingerprint `…/32056`, `ro.dji.build.version=10.00.62.24`; `/system` dm-0 ro; `/vendor` p15 ro (may be remounted rw transiently by sdrs_agent; verify final ro) | If mismatch: stop, capture logs, consider rollback |
| `perma.log` / boot_id / markers | Currently absent/unarmed (T05) | `/data/dji/perma.log` new `=== <date> boot-adb uptime=… ===`; `cat /proc/sys/kernel/random/boot_id` == `/data/dji/perma_bootid`; `/data/dji/usb_switched_<bootid>` exists; `/data/dji/perma_ok`; `getprop sys.usb.state=rndis,mass_storage,bulk,acm,adb` | If hook doesn't fire/root missing: no host re-entry on 1000 → rollback only |
| Hook counts / filenames | Unarmed now; 4 real hooks per dir expected | `for d in 0 1 2 3; do ls /blackbox/system/sys_perf/$d | grep -c 'ktop.log.99999'` → 4 (or consistent with rotation after boot); exact `;` names, no literal `\;`; no stray `.tar.gz`; log confirms rearm | If count 0/incorrect: root chain not self-sustaining; stop experiments / restore via rollback |
| `19/31` behavior | fw-0900: handler alive; benign probe `e8`; injection `00`/`e8` (LIVE) | fw-1000 whitelist: parse gate rejects path with shell metachars, `duss_event_resp_err(0xd6)` (STATIC); 19/31 injection must **not** yield `0x00`/`e8` execution; expect error (`0xd6` encoding; exact wire framing not live-verified) | If `0x00`/shell runs, whitelist unexpectedly bypassed — stop and do not use as transport; report |
| `safe_restore --auto` transport | works on 0900 via 19/31 dji_services fallback | **Does not work on 1000** (19/31 closed); do not attempt restore from 1000 relying on it | Use pre-approved rollback only |
| DUSS id map / handlers | `dji_sys` dynamic cmds 0x00/0x42, 0x54/10,11,12,30, 0x09/0xc0; `dji_sec` cid 0x01 31-byte response `00 12 … 29 3b 00 0a …` | Dynamic command registration unchanged statically; `dji_sec` cid 0x01 response bytes `+0x11..+0x12` now `18 3e` (wire bytes offset 18–19 of payload) instead of `29 3b`; keyrepo version field still populated | If handler returns unexpected/missing, capture and reassess |
| Env after successful boot | slot_2 active=1, slot_1 active=0, both bootable/successful=1, `dji.build.version=10.00.59.41`, `startup_counter` 572 (T05) | `unrd`: slot_1 active=1, bootable=1, successful=1 (platform `boot_control -m` marks current slot successful); slot_2 active=0, bootable=1, successful=1; `boot.mode=none`; `force_ota=no`; `crash_counter=0`; `wipe_counter=0`; `bootrom_change_num=0`; `slot_switched` absent; `lk_log_num=0`; `startup_counter` incremented by 1; `dji.build.version` expected 10.00.62.24 (verify writer behavior); `set_string=odji_probe2` may persist | Any unexpected slot flags / boot.mode → stop; assess rollback |
| `EXT_CSD[179]` readback | Unknown; expected 2/boot1 | Read via permitted domain: Boot partition 1 enabled (bits[5:3]=1, ack bit 6 set); if different, record | Mismatch → investigate; do not rewrite blindly |
| RNDIS IP / host tooling | `192.168.60.2` | Static config predicts `192.0.2.2` (unless `dji.sys.ip` set); USB adb ffs works; host RNDIS route/ping/TCP 5555 scripts must target `192.0.2.2` | Do not diagnose as brick if only 192.168.60.2 ping fails |
| Boot partitions | `boot0` `664fdc90…`, `boot1` `435cc087…`, `force_ro=1` | Expect unchanged (rehearsal writes no boot content); `force_ro=1` both | If changed/unreadable: stop, preserve evidence, backup restore only with operator approval |
| `/vendor` / `/data` / `/blackbox` | active `/vendor` stock 0900; `/data`+`/blackbox` persist | `/vendor` build 1000; sdrs_agent may rewrite top-level `sparrow2` files (normal runtime behavior); `/data/dji` scripts/logs persist; hooks in `/blackbox` persist | Backup drift expected for vendor; do not `safe_restore` live vendor without stop/approval |
| `dji_sec` TA / anti-rollback read | TEE read `0xdc610000` (recorded live 0900) | Updated TA loaded from `/vendor/ta/e91c9402…`; anti-rollback gate check behavior unknown; do not perform RPMB writes | Any irreversible prompt/unknown → STOP |

#### Stage 5 — Return to 0900 (rollback) — **two paths; both need pre-verification**

**Method A — planned root/hook path (preferred only if a `dji_services`-context helper is pre-armed and verified):**
Because root ADB on fw-1000 would be `u:r:su:s0` and SELinux denies `su:s0` env/block writes (`selinux-and-injection.md` §1; T05 §2.6), direct `unrd -s`/`mmc_utils` from adb shell is not a dependable rollback. If a `dji_services` payload is triggered by a marker via the sys_perf hook (G4/Stage 1.3), the helper should execute the equivalent of:
```text
# planned helper body in dji_services context — NOT EXECUTED
unrd -s boot.mode none
unrd -s force_ota no
unrd -s crash_counter 0
unrd -s wipe_counter 0
unrd -s bootrom_change_num 0
unrd -s boot_partition1.slot 1
unrd -s boot_partition2.slot 2
unrd -s slot_2.status_bootable 1
unrd -s slot_2.status_successful 1
unrd -s slot_2.status_active 1
unrd -s slot_1.status_active 0
mmc_utils bootpart enable 2 1 /dev/block/mmcblk0
```
Then verify env readback + `EXT_CSD` readback (Boot partition 2 enabled), set `sync`, physical power-cycle. Leave `slot_1.status_bootable/successful=1` (current archive baseline had both 1). On 0900 boot expect build `29024`, `slot_suffix=2`, env slot_2 active=1/slot_1 active=0, `boot.mode=none`, root/perma state as configured.
If the helper cannot be made reliable, **do not rely on Method A**.

**Method B — Assistant 0900 downgrade (documented fallback; unverified on N3):**
- Per project notes (`n3-next-rw-goals.md` §A step 5; `n3-config-survey-2026-12-19.md`), fallback is DJI Assistant 2 with the official 0900 package (`A/firmware-archive/V01.00.0900_zv300_dji_system.bin` / `A/zv300-0900/V01.00.0900_zv300_dji_system.bin`), with device upgrade config `antirollback=0 enforce=0` (live-read XML inside `zv300.cfg.sig`).
- Static anti-rollback observations: TEE read `0xdc610000` (high word matches enforcement `0xdc61`; low byte 0); observed bootarea images have `anti_version=0` at header `0x423`, so `0xdc61` check should pass (`current low >= image byte` 0>=0). However `/res/keys`/L2 signer set is unknown, recovery mode is untested (G-7/G-8), TA/AMT container is updated on 1000, and Assistant downgrade on N3 `0900→1000→0900` has **no local live-verified case** (`G-13`, `EXTERNAL` user report only for 1100→0900). Treat as **HYPOTHESIS/UNVERIFIED**; do not proceed with the rehearsal relying solely on it unless operator explicitly accepts that risk or it is verified on a sacrificial unit first.
- Operational Assistant steps: connect device USB to PC with DJI Assistant 2 (Consumer Drones) supporting N3/ZV300, select 0900 firmware package, follow Assistant prompts; do not use this to justify custom/unsigned images. Keep device powered/USB stable; do not interrupt. After completion, verify `ro.build.version.incremental=29024`, `slot_suffix=2`, env keys, root re-entry, and fresh backup/hash checks. (Exact Assistant UI/version not locally documented here; `EXTERNAL`/`HYPOTHESIS`.)

**Method C — physical/LK fallback (do not rely on):**
- Leaving slot_2 `status_bootable=1`/`status_successful=1` at the switch may let the encrypted fw-1000 LK's crash-counter fallback eventually return to slot_2 after repeated abnormal boots, but the threshold and precedence are inside the encrypted LK (`lk-boot-and-slot-fallback.md` §3/§8) and never live-tested. If slot_1/1000 hangs before USB/userspace and no root exists, this is not a deterministic recovery. Both boot partitions remain intact (boot0 fw1000, boot1 fw0900), and no AP BootROM/fastboot exists; do not corrupt/overwrite either. Never enter recovery (`boot.mode=recovery`) casually: leftover `boot.mode=recovery` causes a recovery loop with no in-recovery clear path (G-7).

#### Stage 6 — Post-rehearsal verification / evidence capture
1. After return to 0900, capture fresh read-only snapshot: `cat /proc/cmdline`, `getprop`, `unrd`, `/proc/mounts`, `mmc_utils extcsd read` via permitted domain, `force_ro`, `/blackbox/system/sys_perf` listings, `perma.log`, `/data/dji` listing.
2. Fresh backup + local verify; compare slot hashes against pre-run backups; note `/vendor` may legitimately drift via `dji_sdrs_agent`; ensure no `/vendor` left rw, `boot.mode=none`, no `/cache/recovery/command`, no stale rollback marker, `boot0`/`boot1` hashes unchanged.
3. Record run ID, firmware build/slot, hook counts, 19/31 reply, id map/dji_sec response bytes, env before/after, RNDIS IP, all deviations as `LIVE`/`HYPOTHESIS`; update `n3-operational-hazards`/recovery gap register if execution ever occurs.

---

## 5. Open questions / limits of this task

1. **No live execution:** none of the runbook, slot switch, environment writes, reboot, 19/31 probes, `mmc_utils`, or Assistant flows was executed in T08. All device-state statements marked LIVE are from cited prior reports/T05.
2. **Hardware `EXT_CSD[179]` value is unmeasured**; archive `excsd` capture failed with `open: Permission denied` from `su:s0`. A permitted-domain read is a mandatory gate.
3. **TA contents / kernel / bootarea / TOS / SCP / normal payloads are sealed/encrypted**; changed hashes do not reveal security behavior. `dji_sec` constant `0x3e18` semantics unknown.
4. **Kernel modules / `Image_k2` changed hashes were not decompiled/audited** in this pass; a full kernel diff requires kernel image plaintext (not available; `normal.img` encrypted).
5. **RNDIS IP functional effect is static inference** from `dji_sys` JSON parsing chain; not observed on a booted fw-1000.
6. **Assistant downgrade is not locally verified**; anti-rollback appears passable statically (`0xdc610000`, anti_version 0) but L2 `/res/keys`, recovery mode, and updated TA behavior are unverified; recovery gaps G-1/G-3/G-5/G-7/G-13 remain.
7. **No rollback script/helper was written or tested**; any `dji_services` rollback mechanism is a proposal requiring separate operator approval and host/device validation.

---

## 6. Primary source files

- `A/fw-1000/ota/{system.img,vendor.img,normal.img,bootarea.img,tos.img,scp.img}`, `A/fw-1000/ota/META-INF/com/google/android/{updater-script,update-binary}`
- `A/fw-1000/root/build.prop`, `A/fw-1000/root/etc/*`, `A/fw-1000/root/bin/*`, `A/fw-1000/root/lib64/*`, `A/fw-1000/root_vendor/*`
- `A/zv300-0900/{root,root_vendor,images,ota,decomp,decomp-rest}/*`
- `A/fw-1000/decomp/{dji_blackbox.c,dji_sec.c,dji_glasses.c,dji_sys.c,dji_amt.c,dji_arhome.c,dji_hms.c,dji_sdrs_agent.c,dji_gfsk_agent.c,dji_media_server.c,dji_media_player.c,libduml_frwk.so.c,libapp_util.so.c}` (and corresponding `A/zv300-0900/decomp/*`)
- `A/zv300-0900/decomp-rest/libupgrade_common.so.c`, `A/fw-1000/root/lib64/libupgrade_common.so` (disassembly)
- `findings/reversing/index/{fw-1000,zv300-0900}.csv.gz` (function hashes/sizes/addresses)
- `B/{env.img,system.img,system_2.img,vendor.img,vendor_2.img,normal.img,normal_2.img,boot0.img,boot1.img,manifest.json,metadata/*}`
- `A/blockpart-2026-12-05/{envA.img,envB.img}`
- `findings/root-and-security/{n3-next-rw-goals.md,update-engine-repair.md,lk-boot-and-slot-fallback.md,n3-root-and-persistence.md,n3-permaroot-hunt.md,n3-recovery-evidence.md,n3-operational-hazards.md,n3-explore-recovery-gaps.md,rescue-matrix.md,selinux-and-injection.md,ap-entry-surfaces.md}`
- `~/goggles-backup/n3-oracles-20261219/{trackR5-recovery.md,trackR7-readonly.md,trackD-permaroot.md}`; `~/goggles-backup/n3-findings-20261218.md`; `~/goggles-backup/n3-stock-vendor-0900/README.md`
- `tools/root/{n3_auto_root.sh,n3_reentry.sh,perma_root_fast.py,vendor_push.py}`, `tools/rescue/assets/{boot-adb.sh,usb_adb.sh}`, `tools/rescue/n3_rescue.py`, `tools/safe-restore/safe_restore.py`
