# N3 Rescue Matrix — Failure Modes, Entry Paths & Recovery

**Status:** ⚠️ living document (v2: slot/env machinery integrated from
[`lk-boot-and-slot-fallback.md`](lk-boot-and-slot-fallback.md), entry surfaces from
[`ap-entry-surfaces.md`](ap-entry-surfaces.md); the unrd read path + G3 mode-3b power-cycle
live-verified on the bench G3 2026-12-11) · **Purpose:** make rw experiments safe — for
every way a Goggles N3 (E3T `zv300`) can stop answering, "which ways in remain, and how do
we restore?".
**Tools:** [`tools/rescue/n3_rescue.py`](../../tools/rescue/n3_rescue.py)
(`detect` / `backup` / `rearm` / `verify` / `slot show|switch` / `recovery` / `lk-logs` / `matrix`)
and [`tools/safe-restore/safe_restore.py`](../../tools/safe-restore/safe_restore.py)
(`backup --all` / `verify --complete` / `restore` / `rehearse` / `selftest`).

**Iron rules (from the findings):**
- `/dev/block/mmcblk0rpmb` is write-once — never written by any tool here.
- `/system` is dm-verity `restart_on_corruption` — never written.
- `boot0`/`boot1` + `env` are the brick vectors — only
  [`safe_restore.py`](../../tools/safe-restore/safe_restore.py) writes them (gates G6/G7).
- Never stop `dji_sys` (`setprop dji.system_service 0`) over a live link — it tears down the
  USB gadget and needs a physical power-cycle (2026-12-06 finding).
- **Never fire the wms factory-test event (`0x1b`, vcom_v3) during a rescue on N3** — it
  runs `setprop sys.usb.config none` first (gadget drops off the bus) before the (on N3
  dead) `acm,adb` setprop; on a marginal unit that looks like a new brick. Its real gains
  on N3 are `setenforce 0` + a running `dji_engpc` (ap-entry-surfaces §2 row 6).

---

## 0. Standing safety procedure (before ANY rw experiment)

1. `python3 tools/rescue/n3_rescue.py detect` — record the healthy baseline.
2. `python3 tools/rescue/n3_rescue.py backup --all --snapshot-live --out <date>-full` —
   every GPT partition (`gpt`, `env`, factory/cali/meta/panic/scp/tos, both A/B slots,
   data) + `boot0`/`boot1`, read-only. `--skip-mounted` takes the faster boot-critical
   kit (≈1.95 GiB) without the four rw-mounted data partitions. Live-verified 2026-12-12.
3. `python3 tools/rescue/n3_rescue.py rearm --yes` — writes the boot-hook files. ⚠️ **Cold-boot
   re-root via these hooks is UNVERIFIED on main** (see caution below): do not rely on it as
   your only way back in. `verify` reports presence and flags known-inert names, but cannot
   confirm execution.
4. Only then run the experiment; keep the backup dir until the unit has rebooted cleanly
   twice.
5. Re-check drift before relying on the kit: `safe_restore.py verify <dir> --complete --live`.
   `vendor`/`vendor_2`/`cali`/`cali_raw1` are written at boot by `dji_sdrs_agent`'s
   `sa_switch_multi_firmware` (rw remount → firmware re-link → NVRAM copy → ro remount);
   the tool waits for write quiescence, but the live comparison is authoritative.
6. Restores run through `dji_services`, not `su`: under enforcing SELinux `su:s0` is
   denied block-device writes. `safe_restore.py restore ... --auto` probes and falls
   back to the `dji_blackbox` `19/31` RCE (fw 0900), chunking the image through
   `/data/local/tmp`; `--via-services` forces it. Live-verified on inactive `vendor`
   (144 MiB) and `system` (624 MiB). On fw 1000+ `19/31` is closed — the `0x54/0x30`
   md-upgrade sink is the replacement transport.

> **⚠️ Caution — hook persistence unverified (review finding C2, cross-exam CONFIRMED, 2026-12-27):**
> Whether `sys_perf_monitor` executes the hook filenames that `rearm` writes cannot be
> confirmed from the host, and it has **not** been verified for the exact files written on
> main. The historical "fully live-verified" cold-boot observation (mode 2 below) is
> attributed to other arming paths, not to `rearm`'s own output — treat cold-boot re-root
> as **not armed** until proven by a physical power-cycle on the specific unit+firmware.
> `rearm`/`verify` now state this explicitly and flag known-inert (backslash-escaped)
> filenames. The underlying unquoted-filename execution in `sys_perf_monitor` is a
> candidate vulnerability for **responsible disclosure to DJI**.

## 1. Entry surfaces (what is reachable, per state)

Full inventory with evidence: [`ap-entry-surfaces.md`](ap-entry-surfaces.md). Summary:

| Surface | Precondition | Context | UI dead? | ADB dead? | Capability |
|---|---|---|---|---|---|
| adb (USB ffs) | `sys.usb.config` contains `adb` | shell → `u:r:su:s0` with `service.adb.root=1` (`ro.debuggable=1`) | ✅ | — | full root once booted |
| adb (TCP 5555 via RNDIS) | adbd running at all — `service.adb.tcp.port=5555` is set unconditionally at `init_usb2` before adbd can ever start | same | ✅ | ✅ (USB-less, needs RNDIS) | full root |
| DUML MI4 (`0x04`/`0x85`, `2ca3:0020`) | stock composition | host client | ✅ | ✅ | session root: `19/31` (fw 0900 **only** — whitelist closes it on 1000+), `0x54/0x30` md-upgrade (all N3 builds), G3 `07/60..65`; `duss_event_shell` `00/89` (`msg_send`, no `/bin/sh`) |
| mass_storage LUN | vold `attach_pc` (file-transfer mode) guarded by `persist.dji.storage.exportable` (default 1) | host PC mounts the "major storage" volume | ⚠️ needs the mode to have been active | ⚠️ | **raw RW on the exported userdata volume** — plant `boot-adb.sh`, markers, restore `/data` |
| `unrd` env KV | live root session (`/sbin/unrd`/`/system/bin/unrd`, ✅ CLI verified live on G3 2026-12-11: `-S`, `-g`, `-s`, `-d`, `-r`, `-c`, `-i`, `-b`, `-p`) | root shell | ✅ | — | slot/env surgery, counter resets, `boot.mode` |
| `mmc_utils` | live root session (`/sbin/mmc_utils`) | root shell | ✅ | — | `bootpart enable` (EXT_CSD[179]), `bootarea update` (self-heal), `extcsd read` |
| embedded recovery | `unrd -s boot.mode recovery` + `reboot recovery` (env path; **no** `misc`/BCB on N3) | AOSP recovery inside `dji_update_engine` | ✅ | ✅ | `adb sideload`, **Apply update from SD card**, wipe_data/cache |
| LK logs | env items `lk_log_1..5` (+ reaped copies in `/blackbox/system/lk_log_*.log`) | offline parse or live `unrd` | ✅ | ✅ | post-mortem: last 5 LK boots' logs without UART |
| Sparrow2 die (`2ca3:1020`) | AP alive (die hangs off the goggles' own xHCI; always relayed by the AP) | host-side | — | — | die console/fastboot (SDR surface) |
| die BootROM (`2ca3:0040`) | `gpio0` pulse **by the AP** (`rescue_die.py`) | host-side | ✗ AP dead → ✗ | ✗ | die flash rewrite (die-only rescue) |
| UART (`/dev/ttyS1` = die; AP UART ⚠️ unknown) | physical wiring | — | ✅ | ✅ | observation |

**No-root adbd paths: none** — stock production units never start adbd; every working path
to ADB is post-code-exec. The `/data/wifi_factory` branch in `setup_usb.sh` is **dead code
on N3** (mksh tokenizes `[-f` as a command name) and N3's rc has no `acm,adb` trigger at
all; `persist.sys.usb.config=adb` ships in `prop.default` but has no consumer. G3 differs:
it has the `acm,adb` trigger (that is toolya's path) and the branch matters there.

**G3-specific rescue caveats (live, 2026-12-11, `g3-mb-route-map.md`):**
- `reboot` from the adb context is **denied** on the G3 (LSM wall: `adb reboot`,
  `/system/bin reboot`, `setprop sys.powerctl` all fail even as `u:r:su:s0`) — every
  procedure above that ends in `reboot` needs a **physical power-cycle** on a G3.
- DJI services run in LSM-hidden domains on the G3 (`ps -A` shows none, MB shm returns
  EACCES from `su:s0`) — adb-root env/slot/`unrd` surgery still works (plain kernel
  ioctls/files), but duss/MB-level surfaces reachable from an N3 root shell are NOT
  reachable the same way on a G3.

## 2. Failure modes → recovery

| # | Mode (host view) | Ways in | Recovery | Risk / notes |
|---|---|---|---|---|
| 1 | Stock, ADB off, boots fine (`2ca3:0020`) | DUML session root | N3 fw 0900: `exp_blackbox_rce.py`. N3 fw 1000+: `0x54/0x30` md-upgrade (zip planted in `/blackbox/system/` beforehand). G3 1400: `adb_enable.py`. Host daemon: `n3_auto_root.sh` (N3) | 19/31 chain is closed on fw 1000+ (parse + async whitelist gates) |
| 2 | Root lost after reboot | `sys_perf` hooks (self-root at boot ⚠️ UNVERIFIED for `rearm`'s own files — §0 caution) | host-assisted re-root; `rearm --yes` writes hooks (⚠️ UNVERIFIED — §0 caution) | ⚠️ **Historical claim — NOT verified for `rearm`'s own output on main (see §0 caution).** Original note (N3, 2026-12-11/12): rearm → physical power-cycle → hook fired in the new boot (`perma.log`, new `boot_id`, `usb_switched` marker) → unit up with root adb + DUML, no host action. `reboot` stays denied from the adb context on BOTH units (N3: "Success" printed, LSM blocks the act) — end every recovery procedure with a physical power-cycle. Kill switch: `/data/dji/perma_off` |
| 3 | ADB on but gadget stuck / MI4 missing | adb root if alive | `sh /data/dji/usb_adb.sh force` (UDC re-cycle, auto-revert) | 2-3 s USB dropout by design |
| 3b | **G3 in `acm,adb` composition, adbd dead** (`2ca3:0020`, interfaces `[0,1,2]`, no adb, no DUML) | none over USB | **power-cycle** — adb composition persists only while powered; stock composition returns (unless `/data/wifi_factory` exists — dead branch on N3, live on G3) | ✅ observed live 2026-12-11: replug restored 8-interface + DUML (`detect` classifies it) |
| 4 | UI dead, ADB/DUML alive | adb root | restart `dji_glasses` (`setprop dji.glasses_service 0` then `1`); arm `keep_awake.sh` + `/data/sysmode/ac103_disable_shutdown` | never touch `dji.system_service`; idle suspend kills USB after ~5 min without GUI input |
| 5 | Boot loop, one slot bad | LK auto-fallback machinery: `crash_counter` bumped per abnormal boot; LK switches slot past its threshold (⚠️ threshold unreadable — LK doubly encrypted) and sets `slot_switched`; userspace clears the counters on every successful boot (`dji_e3t_platform_config.sh:274-280`) | live session: `n3_rescue.py slot switch --slot <good> --yes` = unrd status flip + `mmc_utils bootpart enable <1|2> 1` (EXT_CSD[179]: 1→boot0, 2→boot1, +0x40 ack) — then reboot | EXT_CSD ↔ node mapping verified in both `dji_update_engine` and `mmc_utils` decomp; keep the `boot_partition{1,2}.slot` bind identity (1→1, 2→2 live-verified) |
| 6 | Both slots bad | recovery (7.2a) or manual slot rewrite | `unrd -s boot.mode recovery` + `reboot recovery` → SD install / `adb sideload` writes the inactive slot via `/dev/block/mirror/*`; package must live under `/cache` or `/data` (**not** `/blackbox` — absent from `recovery.fstab`, `ensure_path_mounted` fails); or re-flash inactive partitions from backup + the AB_OTA tail | recovery's L2 (`verify_package` + RPMB anti-rollback via TEE TA) accepts only genuine signed packages; needs intact boot0/boot1 + env; else mode 8/10 |
| 7 | One LK dead (`boot0` XOR `boot1`) | the other hw partition | from the session booted via the good LK: restore the dead partition (`cat bootarea.img > /dev/block/mmcblk0boot<X>` + zero-pad to 4 MiB; golden sha256 of the padded fw-1000 package `0fe184d5…`), then `mmc_utils bootpart enable <good> 1` | OTA path self-heals: with EXT_CSD on the healthy partition, `mmc_utils bootarea update` rewrites the dead one (11 retries + md5 readback); the OTA / `boot_control -e` scrubs the last 512 B of BOTH partitions (the `im` marker) |
| 8 | `env` corrupt | dual-copy UNR0: highest generation wins, ties → A, erased loses to formatted | tiered: (1) single key → `unrd -s`/`-d`; (2) mangled-but-parseable → snapshot first (`dd env`), then rebuild the minimum working set (`lk-boot-and-slot-fallback.md` §7.3b) or `unrd -r` — **avoid `-c/--clear_all`** (drops LK logs + calibration hand-offs); (3) both copies bad → offline UNR0 rebuild + `dd` (gen N / N−1), or `safe_restore restore env --allow-env` when a matching backup exists (also restores the `system_*_sha1` history) | both copies bad: LK + kernel-driver behavior ⚠️ unreadable — the true brick edge; each `unrd` set+flush is a generation-bumped, alternating-copy commit (crash-atomic-ish, driver ⚠️) |
| 9 | Radio die dead (no `2ca3:1020`) | die BootROM after AP-driven `gpio0` pulse | `rescue_die.py` (BootROM → LK → flash) | AP independent of the die; die rescue proven |
| 10 | No USB at all, unit powered | nothing on the bus | hardware-level: teardown/UART; capture boot reason; post-mortem later: `panic` (p3) holds kexec crash-kernel dumps (`Image_k2` via `dji_crashdump.sh`) readable from the next live session | highest severity |
| 11 | Interrupted OTA | verified power-cut matrix (`update-engine-repair.md` §6): target slot is marked unbootable **before** any write, EXT_CSD/env flip only after updater success → the active slot survives a cut at every stage | (A) cut during transfer → reboot normally, restart the upgrade; (B) cut mid-flash → boots the OLD slot, upcenter retries/aborts per `fail_repeat`; (C) env flipped, EXT_CSD not → hardware still boots the old partition, UE resyncs ("repeat ota upgrade detected"); (D) cut during `bootarea update` → old LK still selected, re-run completes the other partition; (E) leftover `boot.mode=recovery` → **recovery-loop risk**, clear with `unrd -s boot.mode none` | never interrupt a live flash — the MD5 readback prints "update ok" even on mismatch; retry bookkeeping = `crash_counter` (LK threshold ⚠️ unreadable) |
| 12 | Post-exploit cleanup | adb root | delete `/blackbox/system/md_upgrade.zip`, `/data/upgrade/temp.zip`, `/data/upgrade/upgrade.sh`; `perma_off` if the hooks should stay silent | reverse of the n3-permaroot-hunt vector |

## 3. Post-recovery verification

`python3 tools/rescue/n3_rescue.py verify --against <backup-dir>` — root adb, the three
critical services, hook presence + known-inert name scan (execution UNVERIFIED), kill
switch, backup freshness. `slot show` reads the full
env slot state (live-verified). Partition-level certainty:
`safe_restore.py verify <dir> --complete --live` (all 26 targets) and a live write-path
proof with `safe_restore.py rehearse <dir> --yes` (writes the exact `panic` bytes back and
verifies the readback; no brick vector touched).

## 4. Pending

- LK internals (crash_counter threshold, fastboot entry, `im`/`BDIF` semantics) — needs the
  inner-layer key or a live LK dump (`lk-boot-and-slot-fallback.md` §8).
- AP UART / AP fastboot presence (encrypted body; no AP btloader PID in any `/etc` config).
- Mass-storage LUN: exact exported block node + FBE state (needs a live file-transfer session).
- `/res/keys` identity (recovery L2 signer set) and the kernel-side `/dev/unrd` +
  `/dev/block/mirror/*` drivers (encrypted kernel).
- Live restore of `boot0`/`boot1` (deliberately not exercised: the write path is proven on
  `panic`, and the gate + `force_ro` handling is in place; restoring the active LK copy is
  a last-resort operation).
- The `0x54/0x30` md-upgrade trigger: the sink is registered on fw 0900, but the event is
  self-host (`0x1c01`); `duss_event_shell msg_send` cannot route to it (`-1007`/`e0`) and a
  raw DUML set answers `e0`. Needs `duss_event_send_self` or a loopback route. The
  `sys_perf` hooks remain the intended perma-root mechanism (⚠️ execution UNVERIFIED for
  `rearm`'s own output on main — see §0 caution).
