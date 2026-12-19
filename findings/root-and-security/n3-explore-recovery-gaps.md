# N3 Recovery Capability Matrix & Gap Analysis (T05 / R5)

**Date:** 2026-12-19 · **Device:** Goggles N3 (ZV300 / E3T, fw `01.00.0900`, build `29024`) ·
**Worktree:** `research/n3-unexplored` @ `08baaed` · **Scope:** recovery paths only; no device writes,
no flash, no slot changes, no reboot.

**Purpose.** Verify every documented N3 recovery path against the tools, tests and READMEs in this
checkout, identify failure modes that have no verified recovery path, list what has never been
exercised, and propose an ordered safe verification plan/runbook.

**Method.** Offline source/doc reading (including `~/goggles-backup/n3-oracles-20261219/trackR5-recovery.md`),
host-side replay tests against recorded artifacts and source, and simple read-only adb queries on the N3
via `ssh root@<lab-pi>`. No writes of any kind were made to the device; no partitions, slots, env
keys or boot modes were changed.

## Evidence labels

| Label | Meaning in this document |
|---|---|
| **LIVE** | Read-only adb command executed on the N3 during this review (via the Pi, 2026-12-19). |
| **REPLAY** | Host-side deterministic execution/test against recorded artifacts, source or fixtures (no device writes). |
| **STATIC** | Source, doc, test or decompiled-artifact reading. Claims previously recorded as live in project docs but **not re-run here** are tagged `STATIC (recorded live <date>, not re-run)`. |
| **HYPOTHESIS** | Inference from the above that was not directly exercised. |
| **EXTERNAL** | Third-party or out-of-tree reports (e.g. E420Z, issue #1). |

---

## 0. Executive verdict

1. **No complete AP-level recovery after an AP boot failure has been demonstrated anywhere in the
   project record.** `findings/root-and-security/n3-recovery-evidence.md` §"Conclusions by claim"
   states this explicitly; this review found no later evidence that changes it. Everything below the
   Android/userspace layer (bootloop, slot corruption, bad LK, both-copies-bad env, dead gadget before
   userspace) remains **untested or unrecoverable** in practice. `[STATIC]`
2. **Only these paths are verified today (some only by earlier recorded live runs, not re-run here):**
   - fw-0900 session root re-entry from stock no-ADB via DUML `19/31` RCE (`LIVE` read-only session
     present now; entry chain `STATIC (recorded live 2026-12-18/19)`; closed on fw ≥1000).
   - Read-only backup, local backup verification, and the `dji_services` raw write transport
     (`LIVE` local verify of the saved 26-target kit and `REPLAY` offline selftest; live write path
     only `STATIC (recorded live 2026-12-12, commit 33d27a2)` and not re-run in this review).
   - Volatile Sparrow2 die BootROM → LK entry (`STATIC (recorded live 2026-12-06/18)`) — rescues the
     radio die only, requires a live AP with root adb, and does not flash firmware.
3. **Several safety gates in the main restore tool are ineffective on the live N3:**
   - `safe_restore.py` **G5 never fires live** because `active_slot()` looks for a token starting
     `slot_suffix=`, while the real kernel cmdline contains `androidboot.slot_suffix=2`. It returns
     `unknown`, and the active-slot guard is skipped. `[REPLAY]`/`[LIVE]` cmdline evidence.
   - `safe_restore.py` **G9 misses `/system` and `/vendor`** because mounts show `/dev/block/dm-0`
     and `/dev/block/mmcblk0p16`, while the gate compares only the exact string
     `/dev/block/by-name/<name>`. `[REPLAY]`/`[LIVE]`.
   - `safe_restore.py` **G6 does not prevent writing both `boot0` and `boot1` in one run** and does
     not check the hardware boot selector (`EXT_CSD[179]`). `[REPLAY]`/`[STATIC]`.
   - `safe_restore.py` **G4 has no SKU/model check** despite the name "SKU/model guard"; it only
     checks partition existence and size. `[STATIC]`
4. **`n3_rescue.py rearm` writes the wrong hook filenames** (`\;` literal backslashes inside
   single-quoted `touch` arguments) instead of the semicolon filenames used by
   `perma_root_fast.py`, `boot-adb.sh` and the compressor. `[REPLAY]` A cold boot after a `rearm`
   from this checkout therefore has no verified self-root path. The current unit also has **no
   persistence armed** — root adb is up now from an on-demand chain, not from `sys_perf` hooks.
5. **`n3_rescue.py slot switch` and `recovery` cannot work as written from adb root (`u:r:su:s0`).**
   They run `unrd -s` and `mmc_utils bootpart` through `adb shell` (the `su` domain), which SELinux
   denies block-device write/open (`LIVE`: `mmc_utils extcsd read /dev/block/mmcblk0` → `open:
   Permission denied`). The tool ignores command failures, prints a success line and returns 0.
   `recovery` additionally calls `reboot recovery`, which is LSM-denied on N3, never clears
   `boot.mode`, and its dry-run note about the recovery exit condition is inverted. `[LIVE]`/`[STATIC]`.
6. **`safe_restore.py` current backup integrity behavior fails 13 of the 16 historical host-only
   tests** recovered from commit `1c9fd0a` (absent from this branch): 11 failures, 2 errors. Missing
   partitions are silently skipped and can produce an empty "backup complete" manifest; snapshot
   read failure still exits 0; `--no-reread` still marks the image `stable: true`; empty-manifest
   `verify` exits 0; no `last_backup` state exists. `[REPLAY]`
7. **fw-1000+ has no proven host recovery transport.** `19/31` is whitelisted closed; the
   designated `0x54/0x30` md-upgrade sink is self-host-only and unreachable from the event shell;
   `odji_patch_bl.c` is untested. The unit's inactive slot_1 already carries a staged fw-1000
   generation and boot0 carries the fw-1000 LK, so booting/failing over to that slot would leave
   only the (currently unarmed, buggy-rearm) perma-root path. `[STATIC]`
8. **Only `panic` rehearsal and inactive `vendor`/`system` raw writes are reported as live-proven;
   `boot0`/`boot1` restore, `env` restore, slot switches, recovery mode, mass-storage LUN,
   config-file restore and all AP brick recoveries remain unexercised.** `[STATIC]`/`[REPLAY]`

---

## 1. Live read-only baseline (2026-12-19, via Pi)


| Item | Observation | Label |
|---|---|---|
| Session | `adb -s <adb-serial>`; `uid=0(root)` context `u:r:su:s0`; `ro.build.version.incremental=29024` | **LIVE** |
| USB | `sys.usb.config` / `sys.usb.state` = `rndis,mass_storage,bulk,acm,adb`; `init.svc.adbd=running` | **LIVE** |
| Slot | `androidboot.slot_suffix=2`; `unrd`: `boot.mode=none`, `slot_2.status_active=1`, `slot_1.status_active=0`, both `status_bootable/successful=1`; `boot_partition1.slot=1`, `boot_partition2.slot=2`; `crash_counter=0`, `bootrom_change_num=0`, `slot_switched` absent, `lk_log_num=0`; `dji.build.version=10.00.59.41` | **LIVE** |
| Extra env key | `unrd` shows `set_string = odji_probe2` (also present in `n3-20261212-full/env.img`); not in the documented 30-key inventory; harmless residue but shows arbitrary keys and raw env backups carry it | **LIVE** |
| Persistence | `/data/dji/perma.log` and `/data/dji/perma_off` absent; `/blackbox/system/sys_perf/0` contains only `log.tar.gz` (no `ktop.log` hooks). Root adb is currently on-demand, **not** perma-root | **LIVE** |
| Block nodes | `/dev/block/by-name/env -> mmcblk0p2`, `system -> p13`, `system_2 -> p14`, `vendor -> p15`, `vendor_2 -> p16` | **LIVE** |
| `force_ro` | `/sys/block/mmcblk0boot0/force_ro=1`, `mmcblk0boot1/force_ro=1` | **LIVE** |
| Mounts | `/dev/block/dm-0 /system ro`; `/dev/block/mmcblk0p16 /vendor ro` (active `vendor_2`); `/dev/block/by-name/{userdata,blackbox,cali,cache,factory,upgrade,media}` mounted `rw`; `/dev/block/vold/sdcard0` mounted `rw` at `/mnt/media_rw/sdcard0` | **LIVE** |
| `mmc_utils` | `which mmc_utils` → `/sbin/mmc_utils`; `mmc_utils extcsd read /dev/block/mmcblk0` → `open: Permission denied` from `su:s0`; `getenforce` also denied from `su:s0` | **LIVE** |
| `/dev/block/mirror` | Directory exists, mode `drwx------ root root`, with symlinks **inverse** to `/dev/block/by-name` while running slot_2: `mirror/system -> by-name/system_2`, `mirror/system_2 -> by-name/system`, same swap for `vendor`, `normal`, `scp`, `tos`. Creation/update logic and target-slot semantics are not documented | **LIVE** |
| Pi host interface | `enx8e0ec050fac6` is the Pi's RNDIS/USB interface; `n3_reentry.sh` hardcodes `enx3a2d05735b35` | **LIVE** |

Note: `n3-recovery-evidence.md`'s earlier live USB media test used the removable **microSD/exFAT**
volume (host remount), not internal `/data` or raw userdata. `[STATIC]`

---

## 2. Capability matrix by recovery path

### 2.1 RCE → adb root re-entry (`19/31`)

**Tools:** `tools/duml/exp_blackbox_rce.py`, `tools/root/n3_reentry.sh`, `tools/root/n3_auto_root.sh`,
`tools/rescue/assets/boot-adb.sh`, `tools/rescue/assets/usb_adb.sh`, `tools/root/vendor_push.py`.

| Aspect | Documented claim | Verified in this review | Gaps / risks | Label |
|---|---|---|---|---|
| `19/31` chain on fw 0900 | `exp_blackbox_rce.py` probe + `--cmd 'foo;setprop ...'` gives root ADB (~5–15 s); `n3_reentry.sh` automates via Pi | Code present; live session currently root with the exact composition; entry chain itself was previously live-verified 2026-12-18/19 | Not re-executed here (would transmit/write). fw 1000+ closed by `bb_misc_path_char_whitelist_check @ 0x381f0`; fw 1100 profile differs. Requires DUML bulk interface alive; useless if gadget dead | **LIVE** (session), **STATIC** (chain/fw limits) |
| `n3_reentry.sh` | "re-establish adb root after reboot" | Script requires `SSH_PI`/`PI_HOST`; DUML tool path hardcoded `/tmp/duml_tool`; probes then injects regardless of probe result; no busy `0xd7` handling; no fw check | Step 6 hardcodes RNDIS iface `enx3a2d05735b35`, but Pi currently has `enx8e0ec050fac6`, so the nc-shell fallback route fails. `reboot` from adb is LSM-denied; physical power-cycle required. Dry-run/gating only partial (`--yes` inside RCE cmd) | **LIVE** (iface), **STATIC** |
| `n3_auto_root.sh` | Host daemon polls USB and fires RCE + `sh /data/dji/boot-adb.sh` | Script logic static; excludes G3/O4 by product; uses sudo `ip`; rate-limited 25 s | Never recorded as a running daemon; depends on `19/31` fw 0900; assumes `/data/dji/boot-adb.sh` already exists; `rndis_route` hardcodes 192.168.60.2 and ignores G3-only names only | **STATIC** |
| `boot-adb.sh` / `usb_adb.sh` | v2 scripts re-arm hooks before guards; `usb_adb.sh force` cycles UDC; kill switch `perma_off`; auto-revert on failure | Assets present; hook naming in `boot-adb.sh` is correct (double-quoted, `\${...}`, literal `;`); `usb_adb.sh` has force path | `usb_adb.sh force` itself never recorded live standalone; 2–3 s dropout by design; if adbd dead it does not help; `boot-adb.sh` only useful if a hook fires or run from a live root context | **STATIC** |
| Current unit state | Rescue-matrix standing procedure says `rearm --yes` before experiments | **No persistence armed**; root works only while current boot lasts | After any reboot/root loss, only Pi/host `19/31` RCE can restore root (fw 0900), and it cannot recover a bootloop | **LIVE** |
| fw 1000+ transport | `0x54/0x30` md-upgrade sink designated replacement; `odji_patch_bl.c` helper | Static sink map; `duss_event_shell msg_send` cannot route to self-host `0x1c01` (`-1007`/`e0`); `0x54/0x30` raw DUML returns `e0`; `odji_patch_bl.c` has no live run | **No proven transport on fw 1000+.** Also `ptrace` on `dji_services` is SELinux-restricted per `selinux-and-injection.md`; patch path may be denied; if `dji_sys` dies fallback is power-cycle only | **STATIC** |

### 2.2 Boot persistence (`sys_perf` hooks / `rearm` / early hook)

| Aspect | Documented claim | Verified in this review | Gaps / risks | Label |
|---|---|---|---|---|
| `sys_perf` cold-boot self-root | 4 hooks in all `0..3` dirs; `perma_root_fast.py` arms exact filenames; `boot-adb.sh` re-arms before guards | Earlier recorded live 2026-12-08/11/12 | Requires `/blackbox` intact and boot to userspace (`sys_perf_monitor`/`dji_sys`); useless against bootloop or `/blackbox` corruption; current unit unarmed | **STATIC** (recorded live, not re-run) |
| `n3_rescue.py rearm` | Push assets + arm all 16 hooks (`--yes`); verify readback | Code **wrong filename**: lines 369–372 do `q = fname.replace(";", "\\;")` then `touch '…/{q}'` inside single quotes → literal filename with `\;` (host shell test confirmed). `perma_root_fast.py:119` and `boot-adb.sh:44` create literal `;` names | The 16 files are not the filenames the compressor executes; `armed += 1` counts attempts even if `touch` fails; no `mkdir -p /data/dji`; no `.tar.gz` cleanup; `verify` only checks `grep -c ktop.log` > 0, so the bogus filenames pass that count; `--against` is only mtime freshness, not partition hashes (docstring line 22–23 overstates) | **REPLAY** (`test`), **STATIC** |
| `n3_rescue.py verify` | "post-recovery health check: root adb, services, hook files, optional `--against` partition-hash comparison"; README says backup freshness | Code checks root, `dji_sys/dji_glasses/adbd`, hook count > 0, kill switch; `--against` calls `backup_fresh()` = manifest mtime < 24 h | No hash/coverage check; a corrupt manifest with fresh mtime returns `ok` (`REPLAY`); does not check `/data/dji/usb_adb.sh`; does not verify 16 hook filenames; no DUML check | **REPLAY**/`STATIC` |
| Early hook `/vendor/default.prop` → `ro.boot.init_rc` | Live full boot test 2026-12-18; restored stock | Not re-run; stock `default.prop` hash recorded; stock vendor kit exists | Experimental persistence/attack vector, not a recovery tool. Damaging `/vendor/default.prop` is a brick vector; active `vendor_2` raw restore is untested; two-domain `vendor_push.py` wrapper not run live (manual cleanup 2026-12-18 was) | **STATIC** |

### 2.3 `rescue_die.py` / Sparrow2 BootROM (die only)

| Aspect | Documented claim | Verified in this review | Gaps / risks | Label |
|---|---|---|---|---|
| Volatile BootROM → LK | Stop `dji_sdrs_agent`, `gpio0` pulse → `2ca3:0040`, `brload` stock die `bootarea.img` → LK `18d1:d00d` (`eagle-fpga`); die UART console; restore via `setprop dji.sdrs_agent_service 1` | Code in `rescue_die.py` + `sdr/sparrow2_lk_dump.py`; earlier recorded live 2026-12-06 and `--dry-run` 2026-12-18 | **Die-only, not AP.** Requires live AP with root adb (`preflight` uid=0) and `dji_sdrs_agent`; cannot work if AP is dead/no adb. Non-dry-run performs state changes (stop service, gpio pulse, brload) **without a `--yes` gate** — running the script with no args immediately acts; only `--dry-run` is inert. `--status` flag is parsed but never used. It does **not** flash stock die firmware (RAM-only brload); "interactive owner confirmation" for flashing in its docstring has no code behind it. Does not rescue AP bootloop/fastboot (AP fastboot entry unknown; no AP BootROM USB path) | **STATIC** (recorded live, not re-run) |

### 2.4 `safe_restore.py` backup / verify / restore / rehearse

**Host-only tests run now:** `selftest` → `OK` (`REPLAY`); full 26-target kit `verify --complete` →
all targets present, image hashes match manifest (`REPLAY`, 7,826,550,784 B sum); stock vendor kit
`verify` → image ok (`REPLAY`). No live read/write to device.

#### Gate-by-gate reality (docstring / README vs source)

| Gate | Documented rule | Actual source behavior | Verdict | Label |
|---|---|---|---|---|
| G1 | `--write` required; default dry-run | Present in `gates()` lines 879–880; selftest tests it | Effective | **REPLAY** |
| G2 | Image SHA-256 matches manifest | Present lines 885–887; selftest tests it | Effective | **REPLAY** |
| G3 | Image size == live partition size | Present lines 888–894 | Effective | **REPLAY** |
| G4 | "device map contains partition and sizes match (SKU/model guard)" (docstring line 27) | Only existence/size (`m.size`, `m.exists` lines 888–896); **no model/SKU, hardware, `device` manifest comparison** | **Label overstates; no SKU guard** | **STATIC** |
| G5 | Target not running active slot (cmdline `slot_suffix`), unless `--allow-active-slot` | `active_slot()` lines 424–433 checks `tok.startswith("slot_suffix=")`, but live cmdline has `androidboot.slot_suffix=2` → returns `unknown`; guard skipped lines 907–912. Replayed with recorded cmdline: `active_slot='unknown'`; `gates(..., boot0)` and `gates(..., boot1)` both return `[]`. Selftest masks this by writing a synthetic `slot_suffix` file in map mode | **Broken live; active-slot protection absent** | **REPLAY** (recorded cmdline) + **LIVE** (cmdline) |
| G6 | `boot0`/`boot1` require `--allow-bootloader`; README hard rule "restore one, never both" | Gate requires flag only (lines 897–900). No check for one-at-a-time; `cmd_restore` loops requested names; both `boot0`+`boot1` pass gates together. No check of `EXT_CSD[179]` hardware selection; `slot_of` maps boot0→slot1/boot1→slot2 (software slot), not the actual selected boot partition. `force_ro` toggling paths present (su via adb shell; services via RCE) but never live-exercised on boot partitions | **Incomplete; both/in-use LK write possible** | **REPLAY**/`STATIC` |
| G7 | `env` requires `--allow-env` | Flag check present lines 901–903. No UNR0 validation, no quiesce of `/dev/unrd`/daemons, no post-write CRC/header check, no slot/EXT_CSD reconciliation; raw 16 MiB copy while live may race and can carry stale keys (`set_string` etc.) | Flag only; recovery untested | **STATIC** |
| G8 | `rpmb` refused always; unknown targets refused | Present lines 904–906; condition refuses `rpmb` and non-GPT/unknown names. Selftest final message claims `G8` tested, but selftest has no G8 assertion | Effective by code; not in selftest | **STATIC** |
| G9 | Target not mounted rw | `mounted_rw()` lines 412–422 compares exact mount source to `/dev/block/by-name/<name>`. Live mounts use `/dev/block/dm-0` for `/system` and `/dev/block/mmcblk0p16` for `/vendor`; replay with `rw` on those lines returned `mounted_rw('vendor_2')=False`, `mounted_rw('system_2')=False`. By-name mounts for `/data`, `/blackbox`, `/cali`, `/cache`, `/factory`, `/upgrade`, `/media` are detected (`userdata=True`) | **Ineffective for system/vendor slots** (the ones that matter during boot remount); `media` is actually mounted rw live, contradicting `write_restore_md` line 713 "media is not mounted on N3" | **REPLAY** + **LIVE** |
| Post-write | Readback SHA-256, one retry, on mismatch "DO NOT REBOOT" | `_restore_one` lines 918–943; yes, no rollback of previous bytes; interrupted write leaves partial target | Present, but no rollback/incomplete-state recovery | **STATIC** |

#### Backup / verify / transport reality

| Area | Finding | Label |
|---|---|---|
| Backup scope | `--all` = 26 targets (24 GPT + boot0/boot1), `--snapshot-live` = single-read for 5 data parts; `verify --complete` passes local full kit; manifest/metadata present. `collect_metadata` captures `extcsd.txt` = `open: Permission denied` (from `su`), `lk_log_*.bin` = 23-byte text `unrd_get_length failed` (error string written as binary logs) | **REPLAY**/`LIVE` (metadata) |
| Backup integrity edge cases | Historical `test_backup_integrity.py` (from commit `1c9fd0a`, absent from this branch) run against current `safe_restore.py`: **16 tests → 3 passed, 11 failed, 2 errors**. Current code silently skips missing requested partitions and can report `backup complete + double-verified` with an empty/partial manifest; snapshot read failure exits 0; `--no-reread` sets `stable=True`; `verify` with empty manifest returns 0; `last_backup`/`in_progress` state does not exist; missing source during resume can hide behind old image | **REPLAY** |
| Verify | Local `--complete` good; `--complete-recovery` expects 21 (`ALL_PARTS` 26 − 5 data) while argparse help line 1210 says "22 boot-critical targets"; `verify --live` skips snapshots and volatile mirrors; no manifest-device check vs current device; does not validate metadata files | **REPLAY**/`STATIC` |
| Write transport | `--auto` probes `su` with `dd count=0`, falls back to `dji_services` 19/31 RCE (`vendor_push.rce_cmd`) chunked through `/data/local/tmp`; marker `/blackbox/system/safe_restore_rc`; `--via-services` forces it. On fw 1000+ this RCE is closed and no replacement (`0x54/0x30`) is implemented | **STATIC** |
| Live write proof | Docs/commit 33d27a2 claim `rehearse --yes --auto` on `panic` and 144 MiB inactive `vendor` + 624 MiB inactive `system` with readback matches. `n3-recovery-evidence.md` says no internal-storage writes occurred in the 2026-12-12 review; current review performed none | **STATIC** (recorded live, not re-run) |
| Rehearse | Only `REHEARSE_SAFE={"panic"}` accepted; dry-run without `--yes`; test rejects `boot0`; selftest covers map-mode rehearse | Restricted correctly; live transport not re-tested here | **STATIC**/`REPLAY` |
| Selftest coverage | Selftest validates map-mode G1,G2,G3,G5,G6,G7 and `--complete`; **no G4, G8, G9, live-cmdline-G5, boot0+boot1 pair, env content, mount-alias or snapshot tests**; final string still advertises `G8` | Coverage gap; masks live bugs | **REPLAY**/`STATIC` |

### 2.5 Slot A/B fallback and `crash_counter`

| Aspect | Documented | Reality | Label |
|---|---|---|---|
| LK auto-fallback | LK bumps `crash_counter`/per-slot `status_crashcounter`, past a threshold prints `The current slot%d is unbootable, change slot` → switches slot, sets `slot_switched`; userspace clears counters each healthy boot (`dji_e3t_platform_config.sh:274-280`, `boot_control -m`) | Only framework strings from plaintext radio LK + live env dumps. LK body doubly encrypted (TBIE + efuse layer); **threshold unreadable**; whether LK honors `status_bootable` vs `status_successful` and how `slot_suffix` is composed unknown; increment site unverified; never live-tested with an induced bootloop | **STATIC** |
| Counter state live | `crash_counter=0`, `bootrom_change_num=0`, `slot_switched` absent; `startup_counter` int32 raw `3c 02 00 00` (~572), grows per boot | `LIVE` read-only; does not prove LK increments on failure | **LIVE** |
| Manual slot switch | `n3_rescue.py slot switch --slot <good> --yes` = unrd status flips + `mmc_utils bootpart enable <1|2> 1`; manual procedure in `lk-boot-and-slot-fallback.md` §7.1 | **Never exercised live as a switch** (`n3-findings-20261218.md` §2; `n3-stock-vendor-0900/README.md`). Tool problems: runs from `su:s0` (block write / unrd_flush denied per `selinux-and-injection.md` and live `mmc_utils` open denial); ignores `unrd`/`mmc_utils` return codes; hardcodes `SLOT_HW={"1":1,"2":2}` ignoring bind table; does not check `EXT_CSD[179]` or target slot validity; does not back up env first; only prints `slot_1.status_active` readback even when switching to 2; no automatic power-cycle (and `reboot` is denied) | **LIVE** (SELinux support), **STATIC** |
| Hardware selector read | `mmc_utils extcsd read` expected to show `PARTITION_CONFIG` | Live from `su:s0`: `open: Permission denied`; `n3_rescue.py slot show` redirects stderr to `/dev/null` and prints "(mmc_utils unavailable)", masking the denial. Current selected boot partition (`boot0` vs `boot1`) is therefore **unknown** from normal adb root | **LIVE**/`STATIC` |
| Bind table | identity 1→1, 2→2 live-verified | Live `boot_partition1.slot=1`, `boot_partition2.slot=2`; but boot0 contains fw-1000 LK while device runs fw-0900 build; which hw partition actually booted is not confirmed in this review | **LIVE** (keys), **HYPOTHESIS** (mapping implication) |

### 2.6 UNR0 `env`: dual copy, repair, both copies bad

| Aspect | Documented | Reality | Label |
|---|---|---|---|
| Format/read selection | `UNR0` copy A @0, B @0x800000; highest generation wins; ties→A; erased loses to formatted; header/item CRC; bad item rejects whole copy | Static RE of `libunrd read_context @ 0x4900` + live env dumps; `unrd` read live shows 30+ keys; copy generations not re-read raw here | **STATIC**/`LIVE` read |
| Single bad copy | Other copy serves | Static/read-side; acceptable | **STATIC** |
| Single bad key | `unrd -d`/`-s` + flush; avoid `-c/--clear_all` (drops LK logs/calibration handoffs) | `su:s0` is denied `blk_file:write` on `mmcblk0p2` (`-13`) and `unrd_flush`; `dji_services` allowed block write but its `/dev/unrd` allowx excludes `0x7582` (`unrd_delete` denied). Thus **neither domain is shown to support all `unrd -d`+flush operations**; no live `unrd -s` or `-d` was run in this review (state-changing) | **STATIC** (recorded live SELinux), **HYPOTHESIS** for exact CLI failure |
| Both copies bad | libunrd yields "context empty"/error; userspace falls back to raw EXT_CSD for boot partition and treats missing `boot.mode` as not-none (recovery loop); kernel `/dev/unrd` write behavior into both-bad store **unknown** (inside encrypted kernel); offline UNR0 rebuild + raw dd proposed; `safe_restore restore env --allow-env` proposed | No tool/parser in repo builds or validates UNR0; `safe_restore` G7 flag only; raw env restore untested; if env corruption prevents Linux boot there is no live session to run dd, and no AP BootROM/fastboot — **true brick edge**. `unrd -r/-c` behavior in both-bad store untested | **STATIC**/`HYPOTHESIS` |
| Raw env restore | `safe_restore.py restore env --allow-env --write --auto` | Never live-tested; G7 doesn't quiesce `/dev/unrd` or validate CRCs; active-slot/EXT_CSD consistency not reconciled; would restore `set_string=odji_probe2` and old sha1 history | **STATIC** |

### 2.7 Embedded recovery mode, L2 `/res/keys`, anti-rollback, `/dev/block/mirror`

| Aspect | Documented | Reality | Label |
|---|---|---|---|
| Entry | `unrd -s boot.mode recovery` + `reboot recovery` (or `/cache/recovery/command` with `--update_package`); `n3_rescue.py recovery` | Static decomp of `dji_update_engine` (AOSP recovery embedded, no DUML; misc/BCB absent; env boot.mode live path; UE finish_recovery checks `unrd -g boot.mode | grep none` and reboots if not none). **Never live-tested on N3.** `n3_rescue.py recovery` writes env via `su` (likely denied like above), calls `adb shell reboot recovery` which is LSM-denied, and its note is inverted ("reboots out unless boot.mode != none" — actually reboots if `boot.mode != none`); it never clears `boot.mode` | **STATIC**/`LIVE` (reboot denial recorded prior) |
| Recovery loop | Leftover `boot.mode=recovery` causes reboot loop | Static UE:2749–2769. Entering recovery without a package that resets `boot.mode=none` appears to trap the unit in recovery loop; no documented in-recovery way to clear it (only updater-script tail resets it) | **HYPOTHESIS** (high confidence from static) |
| L2 signature | `verify_package @ 0x144980` loads `/res/keys`, whole-file RSA/EC verify; unsigned/custom images rejected; no bypass found | `/res/keys` lives in encrypted `normal.img` ramdisk; key set unreadable offline; updater-script says `userdebug/test-keys` but exact enrolled keys unknown; **never live-tested** (no unsigned/signed package presented; recovery not entered). `n3_root_probe.sh` checks `/res/keys` in normal boot only | **STATIC** |
| Anti-rollback | `dji_upgrade_get_unrd` is TEE TA `02941ce9-…`, RPMB-backed; enforced if `(val>>16)==0xdc61`; image byte @ header 0x423; observed images `anti_version=0` so gate inert | Live TA read recorded `0xdc610000` in `n3-tee-amt-ta.md` (not re-run here); static gate. No live downgrade/signed-package test | **STATIC** (recorded live read) |
| `/dev/block/mirror` | Inactive-slot aliases used by updater; creation unknown; pending live check | **Live directory exists** with inverse-of-by-name symlinks while running slot_2 (`mirror/system_2 -> by-name/system`). It closes "does it exist?" but not "how does updater select target?"; live OTA/SD/sideload never run | **LIVE** (existence/map), **STATIC** (semantics unknown) |
| Package path | Must be `/cache` or `/data`, not `/blackbox`; SD card or `adb sideload`; minadbd ~300 s timeout | Static from `recovery.fstab`/UE; not live-tested; no signed package install test | **STATIC** |

### 2.8 `boot0` / `boot1` restore

| Aspect | Documented | Reality | Label |
|---|---|---|---|
| Gate/flow | `safe_restore restore boot0 --write --allow-bootloader --auto`; G6 gate and `force_ro` toggle; golden padded fw-1000 hash `0fe184d5…`; boot0 live `664fdc90…` differs only by 2-byte `im` at `0x3FFE00`; boot1 `435cc087…` | **Never live-exercised** ("deliberately not exercised"; write path only claimed proven on `panic` + inactive vendor/system). G6 allows both partitions in one run; G5 broken/based on software slot; `force_ro` sysfs write via su/services untested; no check that target is not selected by `EXT_CSD[179]`; no live readback of boot partitions; no proof `su` can open sysfs/`dji_services` can write sysfs. Manual `cat > /dev/block/mmcblk0bootX` needs block write domain (`su` denied per SELinux; RCE `dji_services` untested for these nodes) | **STATIC**/`REPLAY` (gate gaps) |
| Self-heal | `mmc_utils bootarea update` rewrites inactive hw partition with 11 retries + md5 readback; OTA `boot_control -e` scrubs last 512 B of both | Static decomp only; never run live; requires EXT_CSD selection 1/2; no live proof; `boot_control -e` semantics only marker scrub, not full erase | **STATIC** |
| Dual-LK loss | Both boot0+boot1 dead = no software recovery; no AP BootROM/fastboot; Sparrow2 BootROM is die-only | Static; remains true; no known AP recovery path | **STATIC** |

### 2.9 Mass-storage LUN / USB file-transfer

| Aspect | Documented | Reality | Label |
|---|---|---|---|
| Surface | vold `attach_pc` when file-transfer mode active (GUI Assistant/app or vold socket root); guarded by `persist.dji.storage.exportable`; host mounts "major storage" volume | Static decomp (`vold` identical fw-0900/1000). **Never live-mapped**: exact exported block node (raw `/dev/block/by-name/userdata` vs `/data/media` backing vs dm device), FBE state unknown; `ap-entry-surfaces.md` says "full userdata rewrite (emulated internal storage)" while `n3-recovery-evidence.md` live test was removable exFAT SD volume (63,864,537,088 B), not `/data`; trackR5 flags the same ambiguity | **STATIC**/`HYPOTHESIS` |
| Recovery use | Potential host-raw access to plant `boot-adb.sh`/markers or restore `/data` when LUN is active | No tool; requires GUI/file-transfer mode active on device; host mount/unmount test only on SD; physical power-loss untested; wrong-target/FBE risk; useless from stock boot (LUN only when `attach_pc` set) | **STATIC** |

### 2.10 Config/file-level restore and `/vendor` tools

| Aspect | Documented | Reality | Label |
|---|---|---|---|
| File pushes | Pulls in `live-survey/` (`ms_setting.json`, `us.db`, `us_factory.db`, `us_uav.db`, `nfz.db`, `zv300.cfg.sig`, etc.); manual adb push + md5 | Files exist; **never live-restored**. No restore tool. SQLite files owned by running services — stop/start ordering unmapped; `zv300.cfg.sig` is signed (`PRAK`, cannot re-sign), restore must be byte-exact; `temp_0000.xml` regenerated at boot. `userdata.img`/`blackbox.img` are stale single-read snapshots from 2026-12-12 and raw full-partition restore destroys newer data + G9 blocks mounted rw; no unmount procedure documented | **STATIC**/`LIVE` (files) |
| `vendor_push.py` | Two-domain `/vendor` flat file push (su remount rw → dji_services write temp/rename/chmod → su verify/remount ro); `--probe` read-only | Manual equivalent (`/vendor` cleanup to stock, default.prop hash) recorded live 2026-12-18; **wrapper tool never run live**; no `--rm`; flat files only; cannot mkdir; never `/vendor/etc`; writes via RCE only, no fw1000 replacement | **STATIC** |
| Stock `/vendor` kit | `n3-stock-vendor-0900/vendor_2.img` byte-exact stock (sha256 `b906140b…`), xattrs preserved; restore needs `--allow-active-slot --auto`; dry-run only checked | Local `verify` image ok; **actual active-slot raw write never performed**; G5 bug means active guard wouldn't fire without flag anyway; `/vendor` mounted from `/dev/block/mmcblk0p16` ro, G9 doesn't detect it if rw; restore depends on Android/DUML alive | **REPLAY** (kit integrity), **STATIC** |
| `patch_dji_json.py` | Offline patcher for `duss_shell` config; `--selftest` | Not run here; static; diagnostic surface, not brick recovery | **STATIC** |

### 2.11 Operational helpers / diagnostics

| Tool | Finding | Label |
|---|---|---|
| `keep_awake.sh` | Captures `/sys/class/typec_usb_0/typec_usb/otg_state`, rewrites every 2 s, arms `/data/sysmode/ac103_disable_shutdown`; N3 node/soak not recorded (node confirmed live on G3 only) | **STATIC** |
| `die_status.py` | `--selftest` passes offline (recorded N3/G3 bytes); read-only DUML queries to die; not run live here | **REPLAY** |
| `n3_rescue.py lk-logs` | Reads `unrd -g lk_log_num`/`unrd -l lk_log_i`; metadata `lk_log_*.bin` from backup are 23-byte error text (`unrd_get_length failed`), not binary logs; no live LK logs present (`lk_log_num=0`); reaper logs `/blackbox/system/lk_log_*.log` not present | **REPLAY**/`LIVE` |
| `n3_rescue.py matrix` | Stale relative to `rescue-matrix.md`: says modes 5/7 "pending agent"; mode 6 recommends `restore normal --write (--allow-active-slot)` (writing an active kernel partition from a live session); mode 10 tells to capture `/dev/ttyS1` as if AP UART (it is the die console; AP UART unknown) | **STATIC** |
| `n3_rescue.py detect` | Read-only USB/adb/DUML classification; `NO-USB` recipe mentions `/dev/ttyS1` stage; does not classify die-healthy/AP-dead (`2ca3:1020` alone falls to UNKNOWN-USB) | **STATIC** |

---

## 3. Audit of `rescue-matrix.md` failure modes (12 modes + 3b = 13 rows)

| # | Mode | Documented recovery | Status in this review | Exact gap / no-path cases | Label |
|---|---|---|---|---|---|
| 1 | Stock, ADB off, boots fine | `exp_blackbox_rce.py` (0900) / `0x54/0x30` (1000+) / `adb_enable.py` (G3) / `n3_auto_root.sh` | fw 0900 chain recorded live; current session matches; `n3_auto_root.sh` untested as daemon | fw 1000+ no working host trigger; DUML dead/gadget stuck no entry; `19/31` closed on 1000+; 1100 separate | **LIVE**/**STATIC** |
| 2 | Root lost after reboot | Armed hooks self-root; else `rearm --yes` | Hooks recorded live 2026-12-11/12; **current unit unarmed**; `rearm` broken filenames | After reboot, depends on host/Pi `19/31` (fw 0900 only) or fixing rearm; reboot LSM-denied => physical power-cycle; bootloop before userspace => no path | **LIVE**/**REPLAY** |
| 3 | ADB on, gadget stuck / MI4 missing | `sh /data/dji/usb_adb.sh force` (UDC re-cycle, auto-revert) | Procedure static; `usb_adb.sh force` not recorded live standalone | Requires working root adb; 2–3 s drop; if adbd dead does not help; no tool integration; `detect` recipe assumes root | **STATIC** |
| 3b | G3 `acm,adb` composition, adbd dead | Power-cycle returns stock composition (G3-specific) | G3 live observation 2026-12-11; N3 has no `acm,adb` trigger and `/data/wifi_factory` branch dead | Not an N3 recovery path; N3 partial composition lacks root path | **STATIC** (recorded live G3) |
| 4 | UI dead, ADB/DUML alive | Restart `dji_glasses` via `setprop dji.glasses_service 0/1`; `keep_awake.sh` + `ac103_disable_shutdown` | Neither live-tested in this review; keep-awake node confirmed G3 only | Never stop `dji.system_service`; idle suspend ~5 min kills USB; no automated UI restart tool; if dji_sys stopped gadget drops and needs power-cycle (H7) | **STATIC** |
| 5 | Boot loop, one slot bad | LK auto-fallback (crash_counter) or `n3_rescue.py slot switch` | **No end-to-end path verified.** Auto-fallback static/unknown threshold; manual switch never live-exercised and tool broken under su + hardcoded identity | If active slot bad and device bootloops before adb, no live session to run switch; LK auto-fallback threshold/status semantics unknown; switching to stale slot_1 carries fw-1000 profile with no transport; G5/G6 defects | **STATIC**/`REPLAY` |
| 6 | Both slots bad | Embedded recovery (SD/sideload) or manual slot rewrite | Static chain only; recovery entry/exit never live-tested; package must be signed and in `/cache` or `/data` | Needs intact LK + env + working recovery entry; `n3_rescue.py recovery` cannot reboot/write env; recovery-loop trap if no package resets `boot.mode`; unsigned/custom system images blocked by L2; `/res/keys` unknown; manual rewrite needs live session (not available if both slots bad) | **STATIC** |
| 7 | One LK dead (`boot0` XOR `boot1`) | Other hw partition; restore dead partition from session booted by good LK; `mmc_utils bootarea update` self-heal from recovery OTA | Static procedure + backup images; **live restore deliberately not exercised** | If EXT_CSD selects the dead partition, unit may hang before any session; no AP BootROM/fastboot to force the other; no live proof of block-write/force_ro; G6 pair gap; both LK dead unrecoverable | **STATIC** |
| 8 | `env` corrupt | Single key `unrd -s/-d`; rebuild minimum set/`unrd -r`; avoid `-c`; both bad → offline UNR0 rebuild + dd or `safe_restore env --allow-env` | Read-side dual-copy static + live dumps; writes not tested; `su` denied unrd_flush; both-bad driver behavior unknown; no UNR0 tool | If env corruption blocks boot, no session to repair; offline rebuild untested; `-d`/flush domain split (su vs dji_services); raw env restore quiesce/CRC absent; true brick edge | **STATIC**/`HYPOTHESIS` |
| 9 | Radio die dead (no `2ca3:1020`) | `rescue_die.py` BootROM after AP-driven `gpio0` pulse; AP independent of die | Earlier recorded live 2026-12-06/18; dry-run only recorded 2026-12-18 | Requires live AP root adb; RAM-only LK load, no flash; `--status` dead; no `--yes` gate; cannot help if AP dead; AP UART/fastboot/AP BootROM unknown | **STATIC** (recorded live) |
| 10 | No USB at all, unit powered | Hardware teardown/UART; capture boot reason; panic dump readable next live session | No host-side path; AP UART unknown; `/dev/ttyS1` is die console; panic dump only after next userspace boot | Highest severity; no recovery path at all if no USB and AP hung/corrupt; hardware flashing out of scope; note no-USB could be idle suspend (power-cycle with USB attached) or AP/gadget fail | **STATIC** |
| 11 | Interrupted OTA | Power-cut matrix A–E: active slot survives; recovery-loop risk case E cleared with `unrd -s boot.mode none` | Static code-path verification only; **no live power-cut test**; update readback prints "update ok" on mismatch; crash_counter threshold unreadable | Case E trap: if unit enters recovery loop with `boot.mode=recovery`, clearing requires access (updater tail or root session); no tool clears boot.mode; fw1000 transport missing; never interrupt live flash | **STATIC** |
| 12 | Post-exploit cleanup | Delete `/blackbox/system/md_upgrade.zip`, `/data/upgrade/temp.zip`, `/data/upgrade/upgrade.sh`; touch `perma_off` | Manual only; no cleanup tool; not exercised in this review | Leftover `md_upgrade.zip`/temp.zip is root-exec persistence; `perma_off` disables boot-adb (and then root lost on reboot unless RCE); stock cleanup 2026-12-18 recorded separate | **STATIC** |

---

## 4. Tool vs documentation discrepancies (exact)

| Tool / file | Claim | Actual | Evidence |
|---|---|---|---|
| `safe_restore.py:424-433` | G5 active-slot guard via cmdline `slot_suffix` | Looks for `slot_suffix=`, real token is `androidboot.slot_suffix=2`; returns `unknown`; G5 skipped | **REPLAY** on recorded cmdline; **LIVE** cmdline |
| `safe_restore.py:412-422` | G9 target not mounted rw | Exact string compare `/dev/block/by-name/<name>`; `/system` is `dm-0`, `/vendor` is `mmcblk0p16`; returns False if those are rw | **REPLAY**/`LIVE` mounts |
| `safe_restore.py:27,891-896` | G4 SKU/model guard | Only existence + size; no model/device check | **STATIC** |
| `safe_restore.py:897-900`, `946-958` | G6 bootloader gate; "restore one, never both" | Flag only; both `boot0` and `boot1` pass gates together; no EXT_CSD check | **REPLAY**/`STATIC` |
| `safe_restore.py:713` | "`media` is not mounted on N3" | Live and backup metadata show `/dev/block/by-name/media` mounted rw at `/mnt/media_rw/emulated` | **LIVE** |
| `safe_restore.py:1210` | `--complete-recovery` asserts 22 boot-critical targets | Actual expected set = 21 (26 − 5 data); matches docs' 21 count | **REPLAY** |
| `safe_restore.py:610-616` | Binary `lk_log_*.bin` capture in metadata | Writes 23-byte `unrd_get_length failed` error text as `.bin` when key absent | **REPLAY** |
| `safe_restore.py` selftest line 1143-1144 | `selftest: OK … (G1,G2,G3,G5,G6,G7,G8)` | No G4/G8/G9 assertions; G5 only map-mode synthetic file | **REPLAY**/`STATIC` |
| `safe_restore.py` vs `n3-recovery-evidence.md` | "All 16 integrity tests … passed" | Historical tests not in checkout; recovered from `1c9fd0a` fail 13/16 against current script (11 failures, 2 errors) | **REPLAY** |
| `n3_rescue.py:369-372` | Arm 16 hooks | Escapes `;` to `\;` inside single quotes → wrong filenames; `armed` counts attempts not successes | **REPLAY** (shell filename test) |
| `n3_rescue.py:22-23,413-417` | `--against` partition-hash comparison (docstring) | Only `backup_fresh()` mtime <24 h; corrupt fresh manifest returns `ok` | **REPLAY**/`STATIC` |
| `n3_rescue.py:487-501` | `slot switch` writes env+EXT_CSD and reports state written | Runs in `su:s0`; block write/unrd_flush denied; ignores rc; hardcoded identity; readback only `slot_1.status_active`; no env backup; no EXT_CSD read | **STATIC**/`LIVE` |
| `n3_rescue.py:514` | "recovery reboots out unless boot.mode != none" | Inverted: `finish_recovery` returns only if `boot.mode == none`; otherwise reboots (recovery loop) | **STATIC** |
| `n3_rescue.py:523` | `reboot recovery` entry | `reboot` from adb context LSM-denied on N3; `sys.powerctl` reboot done via `dji_services` in prior session | **STATIC** (recorded live) |
| `n3_rescue.py:550-571` | `matrix` current | Stale "pending agent" entries; dangerous mode 6 advice; die-UART `/dev/ttyS1` conflated with AP UART | **STATIC** |
| `n3_rescue.py:457-459` | `slot show` EXT_CSD via `mmc_utils` | `mmc_utils extcsd read` fails `open: Permission denied` from su live; stderr hidden; prints unavailable | **LIVE** |
| `n3_reentry.sh:58` | RNDIS nc fallback | Hardcodes `enx3a2d05735b35`; Pi has `enx8e0ec050fac6` | **LIVE** |
| `rescue_die.py:70-71` | `--status` readback | Parsed but never referenced; non-dry-run has no `--yes` gate; docstring implies flashing confirmation code that does not exist | **STATIC** |
| `safe_restore README.md:121-128` | recovery status table | Correctly says boot0/boot1 untested, env partial, AP in bootloop slot switch not exercised; however `bootchain-ab-and-recovery.md` link target moved (check_docs maybe); status remains accurate | **STATIC** |
| `tools/rescue/README.md:34` | "sha256s in rescue-matrix doc" | No boot-adb/usb_adb sha256s found in rescue-matrix.md | **STATIC** |

---

## 5. Failure modes with no verified recovery path (gap register)

Ordered by severity. "No verified path" means no live end-to-end recovery case exists in the project record and/or the tool path is defective.

| ID | Failure mode | Why no verified recovery | Label |
|---|---|---|---|
| G-1 | **AP bootloop / corrupted active `system` or `vendor`** with no live root session | Slot switch (needed to boot repaired slot) never live-exercised; `n3_rescue.py slot switch` fails under `su` and has no EXT_CSD/bind checks; LK auto-fallback threshold/status semantics unknown; recovery mode entry untested | **STATIC**/`REPLAY` |
| G-2 | **Both slots unbootable** (both `system`/`normal` pairs corrupt) | Depends on embedded recovery entry (untested; tool can't enter) and L2 signed package; `/res/keys` unknown; no live recover case; manual rewrite needs live session that doesn't exist | **STATIC** |
| G-3 | **Selected hw boot partition (`boot0`/`boot1`) corrupt in a way that hangs before USB** | No AP BootROM/fastboot; cannot change EXT_CSD[179] without a live AP; boot0/boot1 restore never live-tested; both LK dead unrecoverable | **STATIC** |
| G-4 | **`env` both copies bad** (or driver refuses writes) | Kernel `/dev/unrd` both-bad write behavior unknown; offline UNR0 rebuild has no tool/test; raw env restore untested and likely unavailable if boot fails -> true brick edge | **STATIC**/`HYPOTHESIS` |
| G-5 | **fw 1000+ (or 1100) unit needing host re-entry** | `19/31` whitelist closed; `0x54/0x30` self-host unreachable; `odji_patch_bl.c` untested and ptrace may be SELinux-denied; current slot_1/boot0 carries fw-1000 generation | **STATIC** |
| G-6 | **No USB / gadget dead before userspace** (AP hung, broken USB composition, no adb and no DUML) | Host-side entries all require enumeration; AP UART unknown; `/dev/ttyS1` is die console; hardware only | **STATIC** |
| G-7 | **Bootloop after entering recovery mode without installing a package** | `boot.mode=recovery` is only cleared by updater tail or live root command; no tool clears it; `finish_recovery` reboots while not none; recovery-loop trap | **HYPOTHESIS** (from static UE) |
| G-8 | **Recovery-mode install of custom/unsigned images** | L2 `/res/keys` verification never bypassed; key set unreadable; only device backup/OTA-signed images allowed; live L2 test never run | **STATIC** |
| G-9 | **Corrupted `/data` config/SQLite or `zv300.cfg.sig`** | No automated file-restore tool; live restore never tested; service ordering unmapped; cfg signature can't be re-signed; 2026-12-12 raw data snapshot stale/single-read | **STATIC** |
| G-10 | **Active `/vendor` partition damage** | File-level cleanup only manually proven; `vendor_push.py` wrapper untested; stock `vendor_2` raw active restore untested; G5/G9 defective; `/vendor` mounts from mmcblk0p16 not by-name | **STATIC**/`REPLAY` |
| G-11 | **Radio die corrupted and AP dead/no root adb** | `rescue_die.py` requires live AP root adb and only volatile brload; cannot rescue if AP dead; die fastboot flash not implemented in tool | **STATIC** |
| G-12 | **Mass-storage LUN recovery of `/data` or bootstrapping root from file-transfer mode** | Export node/FBE unknown; only SD exFAT host remount tested; `attach_pc` precondition; no tool | **STATIC**/`HYPOTHESIS` |
| G-13 | **Post-OTA downgrade / anti-rollback conflict** | RPMB anti-rollback gate active (0xdc61 high word); package images anti_version=0; no live signed-package or downgrade test; recovery L2 key set unknown | **STATIC** |
| G-14 | **Current unit root loss after reboot** (immediate operational gap) | No hooks armed now; `rearm` writes wrong filenames; until fixed, recovery from a cold boot depends on Pi/host `19/31` fw-0900 chain and a non-bootlooping unit | **LIVE**/`REPLAY` |

---

## 6. What has never been exercised (verified from records)

- Live **slot switch**: `unrd` status flip + `mmc_utils bootpart enable` + physical power-cycle,
  either direction; booting slot_1/fw-1000; bind table swap.
- Live **LK auto-fallback** after induced abnormal boots; `crash_counter` increment/threshold;
  `status_successful` vs `status_bootable` precedence; LK-generated `slot_suffix` semantics.
- Live **`boot0`/`boot1` restore** (or any block write to them), `force_ro` toggling, boot0/boot1
  readback hash after write; `mmc_utils bootarea update` self-heal; `boot_control -e` scrub.
- Live **`env` restore** (raw or key-by-key), `unrd -s/-d/-r/-c` from both `su` and `dji_services`
  domains, both-copies-bad behavior, offline UNR0 rebuild validation.
- Live **recovery mode entry/exit**, `adb sideload`, SD apply-update, L2 unsigned rejection, signed
  package install, `/res/keys` inspection, `/dev/block/mirror` updater writes, leftover
  `boot.mode=recovery` behavior.
- Live **`safe_restore.py` active-slot override** and active `vendor_2` stock-kit write; live
  `--auto` fallback transport on the current unit state; `rehearse` re-confirmation after 2026-12-12.
- Live **fw-1000+ transport** (`0x54/0x30` md-upgrade trigger, `odji_patch_bl.c`, `temp.zip` sink),
  fw-1100 behavior.
- Live **mass-storage LUN** file-transfer mode: exported block node, FBE, host raw RW on internal
  userdata, physical unplug/power-loss behavior (only SD exFAT host remount was tested).
- Live **config-file/SQLite restore**, service restart ordering, signed cfg restore, `vendor_push.py`
  wrapper write/restore, stock vendor kit actual write.
- Live **OTA power-cut matrix** (A–E); live crash/kexec panic recovery workflow; LK log recovery
  (`lk_log_*` binary extraction; currently error text in metadata).
- Live **AP fastboot/UART** / AP BootROM presence; AP recovery after boot failure (none known).
- Live **`keep_awake.sh` soak** >10 min on N3; idle-suspend countermeasure.
- Live **`rescue_die.py` non-dry-run** re-run after 2026-12-18 (only dry-run recorded) and die
  firmware flashing path (not implemented).

---

## 7. Prioritized safe verification plan / runbook (no live writes, no boot/slot changes)

This runbook deliberately contains **no device writes, no reboot, no slot/boot-mode changes**.
All device access is read-only over adb via the Pi. Write drills are listed separately in §8 as
operator-gated future work.

### Phase 0 — Host-only fixes + regression tests (safe; no device)

1. **`safe_restore.py` G5**: parse `androidboot.slot_suffix=<1|2>` (and accept
   `ro.boot.slot_suffix`); add selftest fixture using the recorded real cmdline string
   (from `metadata/cmdline.txt`) and assert `gates()` blocks active-slot `vendor_2`, `system_2`,
   `normal_2`, and `boot1` when running slot 2; assert `--allow-active-slot` still overrides.
2. **`safe_restore.py` G9**: resolve mount sources via `/proc/self/mountinfo` major:minor or
   `realpath`/dm mapping; match `/system` (`dm-0`) and `/vendor` (`mmcblk0p16`) as mounted; add
   replay test using recorded `metadata/mounts.txt` with rw flip on `/system`/`/vendor`. Also make
   `mounted_rw` cache refresh per partition/restore or document cache lifetime.
3. **`safe_restore.py` G6**: refuse requests containing both `boot0` and `boot1` in one invocation;
   require a read-only source of `EXT_CSD[179]`/hardware boot partition before allowing a bootloader
   write (fail closed if unknown); add tests for the pair and for selected-LK protection.
4. **`safe_restore.py` backup integrity**: restore the historical `test_backup_integrity.py` +
   `media_roundtrip.py` into `tools/safe-restore/tests/` (or equivalent); implement its expected
   behaviors (fail on missing requested partitions / explicit empty selection; snapshot read
   failure is not complete; `--no-reread` must not claim `stable: true`; `last_backup` status /
   in-progress handling; empty manifest `verify` fails; missing source during resume/refresh does
   not hide behind old files); fix selftest to actually test G4/G8/G9 and print truthful coverage;
   fix `--complete-recovery` help count (21).
5. **`n3_rescue.py rearm`**: remove the `\\;` escaping and build the exact filename used by
   `perma_root_fast.py` and `boot-adb.sh`; add a host test that compares the generated `touch`
   filename byte-for-byte to `perma_root_fast.HOOK_NAME`; count only verified files; clean stale
   `.tar.gz` archives; `mkdir -p /data/dji`; make `verify` check 16 exact names and verify script
   hashes; replace `--against` mtime-only check with local `safe_restore verify <dir> --complete`
   (and report stale/invalid rather than `ok`); update docstring.
6. **`n3_rescue.py slot switch` / `recovery`**: stop running `unrd -s`/`mmc_utils` as `su`; route
   through `dji_services` (19/31 RCE) or refuse when context lacks block/unrd write; check every
   command rc and read back both slots + EXT_CSD; back up `env` (and `boot0`/`boot1` hashes) before
   any mutation; derive hardware mapping from bind keys instead of `SLOT_HW`; update
   `slot show` to report the SELinux denial instead of masking as "unavailable" and read
   EXT_CSD via a working domain; remove `reboot recovery` from `recovery` (print physical
   power-cycle procedure and mandatory `boot.mode=none` clear); fix inverted note; add host-side
   command-plan tests with a fake adb. Refresh `MATRIX` text or make it read the doc.
7. **`n3_reentry.sh`**: autodetect the RNDIS interface (or env var) instead of hardcoded
   `enx3a2d05735b35`; make DUML tool path configurable; abort/retry on probe failure and handle
   busy `0xd7`; clearly print fw-0900-only and physical-power-cycle requirements.
8. **`rescue_die.py`**: implement or remove `--status`; add explicit `--yes`/confirmation gate for
   any non-dry-run action; correct docstring about flashing (no flash code exists); keep
   `--dry-run` as the only safe default.

### Phase 1 — Read-only live baseline via Pi (safe)

1. `ssh root@<lab-pi> 'adb devices -l'` and read-only shell queries to record: `id`,
   `getprop` (build, slot suffix, usb state), `/proc/cmdline`, `/proc/mounts`, `unrd -g` keys
   (including `boot.mode`, slot keys, counters), `/dev/block/by-name` links, `force_ro` values,
   `/dev/block/mirror` links, `/data/dji` and `/blackbox/system/sys_perf` listings.
2. Read EXT_CSD[179] read-only through a domain that can open `/dev/block/mmcblk0` (e.g. a
   read-only `mmc_utils extcsd read` launched as `dji_services` over the already-proven
   `19/31` RCE command, with operator approval since it is a DUML command). Record the selected
   boot partition; do not write it.
3. Run host-side integrity checks that do not touch the device:
   - `python3 tools/safe-restore/safe_restore.py verify ~/goggles-backup/n3-20261212-full --complete`
     (passed this review: all 26 targets, hashes match manifest).
   - `python3 tools/safe-restore/safe_restore.py verify ~/goggles-backup/n3-stock-vendor-0900`
     (passed: `vendor_2` image ok).
   - `python3 tools/safe-restore/safe_restore.py selftest` (passed; note coverage gaps above).
4. Optional read-only live drift check of boot-critical hashes (no writes) only after confirming
   USB stability and backup; do not launch long reads if the unit is near idle-suspend.

### Phase 2 — Replay and gate validation (safe)

1. Run the fixed host test suites from Phase 0 (G1–G9, backup integrity, rearm filename, slot
   command plan, selftest) and record pass/fail.
2. Replay G5/G9/gate tests against `~/goggles-backup/n3-20261212-full/metadata/{cmdline,mounts}.txt`;
   acceptance: G5 blocks active slot; G9 flags rw `/system`/`/vendor`; G6 refuses boot0+boot1 pair.
3. Validate hook generation byte-for-byte against `perma_root_fast.py` and `boot-adb.sh`; acceptance:
   no `\` before `;`, 16 exact hook names under all four dirs, verify reports exact count.
4. Review `n3_rescue.py matrix` against `rescue-matrix.md`; acceptance: no pending-agent text,
   no active-slot advice, no die-UART-as-AP-UART claim.

### Phase 3 — Read-only dry-run tools (safe; no `--yes`, no `--write`, no `--send`)

1. `python3 tools/rescue/n3_rescue.py matrix` (offline).
2. `python3 tools/rescue/n3_rescue.py slot switch --slot 1` (dry-run only; no `--yes`).
3. `python3 tools/rescue/n3_rescue.py recovery` (dry-run only; no `--yes`).
4. `python3 tools/safe-restore/safe_restore.py restore ~/goggles-backup/n3-stock-vendor-0900
   --partitions vendor_2` (dry-run; must report G1 and, after G5/G9 fixes, G5/G9 as appropriate —
   do not run with `--write`).
5. `python3 tools/safe-restore/safe_restore.py rehearse ~/goggles-backup/n3-20261212-full` (no `--yes`;
   dry-run only).
6. `python3 tools/safe-restore/rescue_die.py --help` / review only; do not run without `--dry-run`
   (and note preflight needs root adb).

### Phase 4 — Read-only recovery-readiness checklist before any future write experiment

- Fresh 26-target backup verified with `verify --complete` and a successful live write-path
  rehearsal (operator-gated; not part of this no-write runbook).
- Corrected `rearm` verified to create exact hook names (host test); hooks actually present on
  device if persistence is wanted; `verify` confirms 16 exact hooks + script hashes.
- Selected hardware boot partition (`EXT_CSD[179]`) known and recorded; bind table matches.
- At least one proven re-entry path survives a reboot: fw-0900 `19/31` from Pi/host, and
  perma-root armed (after fix) or accepted loss of root.
- `boot.mode=none`, no leftover `/cache/recovery/command`, no `/data/dji/perma_off` unless intended.
- Physical power-cycle access available; `reboot` must not be relied on from adb.

---

## 8. Operator-gated future write experiments (NOT authorized in this review)

Carried from `trackR5-recovery.md` §3 and updated with this audit; all require explicit operator
approval, fresh backup, and preferably a sacrificial/second unit:

- **E1 re-run `rehearse` on `panic`** after fixes to reconfirm transport on the current unit
  (low risk, only panic bytes rewritten; no brick vector).
- **E2 config-file restore drill** in `/data` (low–medium; service ordering; avoid signed cfg).
- **E3 idle-suspend soak** with `keep_awake.sh` (low; writes sysfs/marker).
- **E4 recovery entry/exit drill** only after establishing a way to ensure `boot.mode=none`
  (else recovery-loop trap; medium).
- **E5 live slot switch** only after fixing `n3_rescue.py`/using `dji_services`, with fresh env/
  backup and a plan for stale slot_1/fw-1000; medium-high; currently the largest gap (G-1).
- **E6 inactive boot-partition restore rehearsal** only after fixing G5/G6/force_ro handling and
  confirming EXT_CSD; never touch the selected LK; validate readback hash.
- **E7 mass-storage LUN mapping** while in file-transfer mode; pin exported node/FBE before
  writing; medium.
- **E8 `odji_patch_bl` + md-upgrade trigger** for fw-1000+ transport; high risk (ptrace/text
  patch; `dji_sys` death fallback physical power-cycle); sacrificial unit recommended.
- **E9 env both-copies-bad behavior** on sacrificial unit only; high/unsafe on working unit.
- **E10** active-slot system/vendor writes, dual-LK writes, RPMB, wms factory event `0x1b`
  during rescue — unsafe; do not test (existing iron rules).

---

## 9. Commands run in this review (host-side/replay)

| Command / test | Result | Label |
|---|---|---|
| `python3 tools/safe-restore/safe_restore.py selftest` | `selftest: OK` (coverage caveats noted) | **REPLAY** |
| `python3 tools/safe-restore/safe_restore.py verify ~/goggles-backup/n3-20261212-full --complete` | all 26 targets present; image hashes match manifest (7,826,550,784 B total) | **REPLAY** |
| `python3 tools/safe-restore/safe_restore.py verify ~/goggles-backup/n3-stock-vendor-0900` | `vendor_2: image ok` | **REPLAY** |
| Historical `test_backup_integrity.py` (from commit `1c9fd0a`) against current `safe_restore.py` in temp dir | 16 tests: 3 passed, 11 failed, 2 errors | **REPLAY** |
| Replay `safe_restore.active_slot()` on recorded `metadata/cmdline.txt` | `'unknown'`; tokens include `androidboot.slot_suffix=2` | **REPLAY** |
| Replay `mounted_rw()` with recorded mounts + rw on `/system`/`/vendor` | `vendor_2=False`, `system_2=False`, `userdata=True` | **REPLAY** |
| Replay `gates()` with `active_slot='unknown'`, `--allow-bootloader` | `boot0` and `boot1` both return no gate failures | **REPLAY** |
| Replay `n3_rescue.backup_fresh()` on corrupt fresh manifest / 48 h old manifest | `ok` / `stale (48.0 h old)` | **REPLAY** |
| Host shell filename test of `n3_rescue.py` rearm quoting | created literal `ktop.log.9999901\;x=…` filename | **REPLAY** |
| `python3 tools/rescue/n3_rescue.py matrix` / `slot switch --slot 1` dry-run | prints matrix / dry-run; no `--yes` | **REPLAY** |
| `python3 tools/root/adb_enable.py` dry-run; `die_status.py --selftest` | selftest vectors pass; dry-run packet only | **REPLAY** |
| Read-only Pi adb queries (see §1) | baseline recorded; no writes | **LIVE** |

*No device writes, flashes, slot/boot-mode changes or reboots were performed in this review.*
