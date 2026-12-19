# N3 Permaroot & Writable-Path Track — Plan & Risk Analysis (T09)

**Status:** read-only analysis and hazard-gated plan, 2026-12-19. **No device writes, no
reboots, no `setprop`, no RCE `system()` commands and no flashing were performed for this
document.** Only simple read-only `adb shell` queries were issued on the N3 through the Pi
host (`ssh root@<lab-pi> 'adb -s <adb-serial> shell …'`).

**Target:** Goggles N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`, active slot 2,
Android 9 / API 28, enforcing SELinux, dm-verity on `/system`). **Worktree:**
`research/n3-unexplored @ 08baaed`. **Note:** the local workstation also had a different
unit attached (`2ca3:0021`, `e3t_zv900`, fw `10.00.81.84`, build `19109`); all live
observations below are from the Pi-attached `e3t_zv300` only (H13 coordination).

## Evidence labels

| Label | Meaning |
|---|---|
| **LIVE** | Read-only observation on the N3 during this task (2026-12-19) or preserved live run explicitly cited with its date. |
| **PRESERVED-LIVE** | Recorded live by an earlier 2026-12-18/19 session in the cited finding/log, not re-run here. |
| **STATIC** | Direct binary/decomp/disassembly/policy/file evidence from the archived `zv300-0900` artifacts (and fw-1000 for cross-version comparison). |
| **EXTERNAL** | Third-party/out-of-tree live result (Raven / Tinkerglass / N3 Analog), not measured locally. |
| **HYPOTHESIS** | Inference not directly exercised; must be tested behind gates. |
| **DISPROVEN** | Scoped negative under the stated test conditions. |

Companion findings: [n3-permaroot-hunt](n3-permaroot-hunt.md),
[n3-root-and-persistence](n3-root-and-persistence.md),
[n3-next-rw-goals](n3-next-rw-goals.md),
[n3-duss-event-self-helper](n3-duss-event-self-helper.md),
[n3-operational-hazards](n3-operational-hazards.md),
[selinux-and-injection](selinux-and-injection.md),
[update-engine-repair](update-engine-repair.md),
[n3-property-gated-daemons](n3-property-gated-daemons.md),
[n3-explore-recovery-gaps](n3-explore-recovery-gaps.md),
[n3-explore-ota-1000](n3-explore-ota-1000.md),
[n3-explore-duss-cert-handlers](n3-explore-duss-cert-handlers.md),
[n3-explore-duss-state-audit](n3-explore-duss-state-audit.md),
[n3-explore-ta-remaining](n3-explore-ta-remaining.md),
[ap-entry-surfaces](ap-entry-surfaces.md), [rescue-matrix](rescue-matrix.md).
Preserved track reports: `~/goggles-backup/n3-oracles-20261219/trackD-permaroot.md`
(Track D), `trackR4-djisec-cmdmap.md`, `trackR6-certdispatcher.md`,
`trackR8-statechange.md`, `trackR9-logging.md`; host notes
`~/goggles-backup/n3-findings-20261218.md`; scratch prototypes `/tmp/opencode/sub2/`,
`/tmp/opencode/sub7/`.

---

## 0. Current state and bottom line

### 0.1 Live baseline (read-only, 2026-12-19)

Observed through the Pi on `e3t_zv300` (build `29024`, slot 2):

- `ro.boot.init_rc` is **empty**; `ro.boot.secure_debug=0`; `mp_state=production` in cmdline;
  `/vendor/default.prop` sha256 `fd8116d7cc98266f73ae2e769c375585d53356d6adc3fc894b1f0d402d463619`
  (210 B, stock), `/vendor` is `mmcblk0p16` (active `vendor_2`, slot 2) mounted **ro**.
- No `/vendor/tg_hook.rc`, `/vendor/tg_early.rc`, `/vendor/tg_early.so`, `/vendor/tg_boot.rc`
  or `/vendor/raven_boot.rc`; no `/blackbox/system/md_upgrade.zip`; no
  `/data/upgrade/temp.zip`; no `/data/dji/boot-adb.sh`, `perma.log` or `perma_off`.
  `/blackbox/system/sys_perf/{0..3}` contains stock logs only (`sys_perf/0/log.tar.gz`; no
  `ktop.log.*` hook files). `/cache/upgrade_test/` exists (`upgrade_info`,
  `upgrade_info_temp` are `EACCES` from `su:s0`, as expected).
- The unit is currently in the on-demand root state, **not** a cold-boot perma-root state:
  `sys.usb.config=rndis,mass_storage,bulk,acm,adb`, `service.adb.root=1`,
  `service.adb.tcp.port=5555`, `init.svc.adbd=running`; `dji.sec_service=1`,
  `dji.upgrade_service=1`, `dji.amt_service=1`; `adbd`/`dji_upgrade`/`dji_sec` running.
- No persistence is armed. Re-entry after a physical power-cycle still relies on the host
  `19/31` DUML RCE on fw 0900 (`tools/root/n3_reentry.sh`).

### 0.2 Bottom line

1. **`ro.boot.init_rc` hook via `/vendor/default.prop` is the earliest, highest-privilege
   boot hook, but only half of the 2026-12-18 result is live-proven.** What is live-proven:
   `ro.boot.init_rc=/vendor/tg_hook.rc` in `/vendor/default.prop` makes the DJI-forked init
   parse `/vendor/tg_hook.rc`, run an `LD_PRELOAD` carrier service in
   `u:r:dji_services:s0`, and capture `.init` at ~0.75 s before `free_initmem()` with zero
   eMMC writes. What is **not** live-proven: the Track D "init-domain rc `setprop`
   establishes `adb root` over TCP at every cold boot" idea. That is a strong
   static/hypothesis chain (init's `InitPropertySet` → `HandlePropertySet` with init
   credentials; `adbd` binds TCP when `service.adb.tcp.port` is set and skips
   `usb_init()` if `/dev/usb-ffs/adb/ep0` is absent), but it has not been run.
2. **Several claimed details in the Track D/next-goals text need correction** (see §1.2–§1.3, §2.4):
   - `rc setprop` does not "bypass SELinux entirely": init is allowed to set
     `property_type`, but `InitPropertySet` explicitly blocks `ctl.*` and
     `selinux.restorecon_recursive`; use the `start` builtin for services.
   - An OTA-surviving payload `.so` on `/data` with `LD_PRELOAD=/data/...` is
     **contradicted** by the policy/live evidence (`dji_services` cannot execute/map
     `.so` from `/data`/`system_data_file`); keep payload `.so` files on flat `/vendor`
     unless a live test disproves the policy.
   - The "no N3 `/vendor/lib64/gps.default.so` loader edge / orphaned" claim in
     `n3-root-and-persistence.md` §3 is **contradicted** by host-string/disassembly
     evidence (`libduml_hal.so` contains `/vendor/lib64/gps.default.so` at `0x3361b` and
     `dlopen` call sites; see §2.4).
3. **Major boot/writable vectors beyond the 2026-12-11 hunt:**
   - `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` stock saved-command loader
     (root shell at ~9.2 s, `u:r:start_dji_system:s0` per external live results; OTA-wiped;
     arming not yet executed locally).
   - `ctl.loadrc /vendor/<flat>.rc` init parse surface (external live; makes init parse a
     flat `/vendor` rc synchronously; an OTA-fragile persistence enabler).
   - `coredump_monitor` root-shell injection via `ro.dji.build.version` in
     `/vendor/default.prop` plus a planted `/blackbox/system/coredump/core.*` and
     `/data/local/tmp` script (static; missed by the earlier sweep).
   - `/vendor/lib64/gps.default.so` boot-loaded carrier (static + external reports; not
     locally live-booted).
   - `dji_upgrade` property start and `/cache/ota.zip` are **not** a root-exec shortcut:
     the upgrade center does not auto-scan `/cache/ota.zip` on property start, and
     unsigned packages still hit the recovery L2 signature + RPMB anti-rollback gate.
   - DUSS/TA state-changing handlers (dji_sec `0x32/0x36/0x74/0xe0/e2/e5`, dji_amt `0x36`,
     cert/license paths) yield no persistence/code-exec path found; they are hazards, not
     a perma-root route.
4. **No write is acceptable today under AGENTS.md §1 and the hazard register's standing
   rules** without a hazard-register entry, a static map, a verified recovery path and
   explicit operator authorization. The lowest-risk candidate to approve first is the
   marker-only `/cache/upgrade_test` test; all `/vendor` and `/system` edits remain H4
   boot-critical/partition writes and need the full gate sequence (§4–§5).

### 0.3 Vector overview

| Vector | Status | Survives reboot / OTA | Write surface | Gate verdict now |
|---|---|---|---|---|
| `ro.boot.init_rc` via `/vendor/default.prop` | Hook chain **PRESERVED-LIVE** (12-18); init-domain `setprop` + TCP root **STATIC/HYPOTHESIS** | Reboot yes / OTA **no** (`/vendor` replaced) | `/vendor` flat files + stock `default.prop` overwrite (boot-critical) | **No** — H4 + operator auth |
| `/cache/upgrade_test` saved command | Stock chain **LIVE** (kmsg 9.19 s) + static; arming not executed; external domain `start_dji_system` | Reboot yes / OTA **no** (wiped) | `/cache/upgrade_test/` three files (cache_file) | **No now**; best low-risk candidate after approval |
| `sys_perf` filename hooks | Recorded live cold boot 12-08/11/12; static analysis conflicts; unarmed now | Reboot yes / OTA yes (`sys_perf_monitor` byte-identical) | `/blackbox/system/sys_perf/{0..3}` + `/data/dji` | **No** — H4/H13 + operator auth |
| `coredump_monitor` version-property injection | **STATIC** strong; not live | Reboot yes / OTA **no** (`/vendor` edit) | `/vendor/default.prop` + `/blackbox/system/coredump/core.*` + `/data/local/tmp` | **No** — H4 boot-critical |
| `gps.default.so` loader carrier | **STATIC** edge; **EXTERNAL** cold starts; not locally live | Reboot yes / OTA **no** (`/vendor` edit) | modify stock `/vendor/lib64/gps.default.so` + flat `/vendor/b.so` | **No** — H4 boot-critical |
| `0x54/0x30` md-upgrade sink | Sink **STATIC + registered LIVE**; trigger unreachable; `odji_patch_bl` untested | Payload yes (OTA if `/blackbox` survives) / trigger no | `/blackbox/system/md_upgrade.zip`; in-process `dji_sys` patch | **No** — H4/H5 + ptrace blocker |
| `agent_internal_script_upgrade` | **STATIC** sink; transport not reconstructed | Payload `/data` yes / trigger no | `/data/upgrade/temp.zip` | **No** — no reachable trigger |
| `dji_upgrade` + `/cache/ota.zip` | Config parsed; no auto-pickup found; unsigned skipped L1 but L2 blocks | n/a | `/cache/ota.zip`, upgrade state | **No** — H1/H2/H4 |
| `/vendor` mods (`mod_sounds`, menu-inject, sdr-view) | Plan/host-tested only (menu-inject historical device test); not first RW test done | Reboot yes / OTA **no** | `/vendor` flat `.so` + `/data/local/tmp/odji` state | **No** — H4/H13 |
| DUSS/TA state-changing handlers | **STATIC + preserved-live**; no persistence path | n/a | TA/RPMB/license/whitelist/device-password state | **No** — H1/H2/H3/H9/H10/H11 |

---

## 1. `ro.boot.init_rc` hook via `/vendor/default.prop`

### 1.1 Exact mechanism and files (static; live-proven parts marked)

1. **Early mount/SELinux:** init first stage mounts `/system` (dm-verity `dm-0`) and
   `/vendor` (active slot 2 → `/dev/block/mmcblk0p16` = `vendor_2`, raw ext4) before policy
   load; policy is loaded from `/vendor/etc/selinux/precompiled_sepolicy` (`sub2` kmsg
   0.377–0.732 s; `n3-explore-recovery-gaps` §1; `init.mount.rc` symlink map).
2. **`/vendor/default.prop` is read before rc parsing:** DJI-forked init's
   `property_load_boot_defaults()` (`init @ 0x286570`) loads
   `/system/etc/prop.default` → `/prop.default` (fallback) → `/default.prop` →
   `/product/build.prop` → `/vendor/default.prop`, using `load_properties_from_file`
   (`0x286870`) with source context `u:r:vendor_init:s0` for `/vendor` paths. This runs
   before `LoadBootScripts()` (`0x258950`) (`/tmp/opencode/sub7/report.md` §1.2;
   `TRACK D` §Vector 1).
3. **`ro.boot.init_rc` is a `default_prop`:** it matches no specific `ro.boot.*` entry in
   `plat_property_contexts` (`* → default_prop` at line 94); `ro.*` is write-once,
   `vendor_init` is allowed to set `default_prop` (`allow vendor_init base_typeattr_333
   property_service set` CIL:11228; neverallow CIL:6331 excludes init/vendor_init). It is
   not set by cmdline/DT/prop files on the live N3 (`ro.boot.init_rc` empty).
4. **`LoadBootScripts` parses only the named file when non-empty:** DJI's fork has no
   `/vendor/etc/init`, `/product/etc/init` or `/odm/etc/init` branch. Stock parse list on
   N3 0900 is `/init.rc` (imports `/init.environ.rc`), `/init.devtmpfs.rc`, and the 29
   sorted files in `/system/etc/init` (no `/init.ueventd.rc` exists). The hook rc
   `/vendor/tg_hook.rc` imports those and last `/vendor/tg_early.rc`. Because imports are
   processed at `EndFile` (depth-first, after the current file body), the hook service and
   actions are registered after stock ones, preserving stock parse order.
5. **Hook service carrier:** `/vendor/tg_early.rc` defines a `disabled`, `oneshot`,
   `user root`, `group root` service using `/system/bin/dji_glasses` (or tiny
   `/system/bin/dji_kmsg`) with `setenv LD_PRELOAD /vendor/tg_early.so` and
   `setenv TG_EARLY 1`, started by `on early-init`. Both carrier binaries are
   `dji_services_exec`; init has read/parse allow on `vendor_file_type`
   (`plat_sepolicy.cil:8956-8957`), and the `init_28_0 dji_services_exec → dji_services`
   typetransition (`vendor_sepolicy.cil:1712`) puts the service in
   `u:r:dji_services:s0`, which can map/execute `vendor_file` (`vendor_sepolicy.cil:1493,1496,1699`).
6. **Flat files only, two-domain write mandatory:** `/vendor` is ext4 mounted ro;
   `su:s0` can `mount -o remount,rw /vendor` but is denied `vendor_file` writes
   (`neverallow`); `dji_services` can create/write/rename/unlink flat `/vendor/*` files
   but cannot create directories or write `/vendor/etc` (`vendor_configs_file`).
   `default.prop` must be overwritten **in place** (open/truncate existing inode) to keep
   owner/mode 0644 and label `vendor_file`.
7. **Stock file inventory:** stock `/vendor/default.prop` = 210 B, sha256 `fd8116d7…`,
   md5 `a7c2eaa8…`; modified file = stock + one comment + `ro.boot.init_rc=/vendor/tg_hook.rc`
   = 314 B, sha256 `b871b3f9…`, md5 `d07dd10d…` (`/tmp/opencode/sub7/default.prop.*`).
   Hook rc/so: `tg_hook.rc` 928 B `80a23ba2…`; `tg_early.rc` 529 B `a7e8924f…`;
   `tg_early_kmsg.rc` 726 B `5d390a7c…`; `tg_early.so` 7,576 B `93ecc17d…`.

### 1.2 What is live-proven (2026-12-18) vs static vs hypothesis

| Claim | Evidence class | Details |
|---|---|---|
| Appending `ro.boot.init_rc=/vendor/tg_hook.rc` to `/vendor/default.prop` makes init parse the hook rc and start the `LD_PRELOAD` service in `dji_services` | **PRESERVED-LIVE** 2026-12-18 | `n3-findings-20261218.md` §3; `/tmp/opencode/sub7/report.md`; kmsg carrier variant (`tg_early_kmsg.rc`) parsed at 0.600 s, `tg_early.rc` 0.619 s, service start 0.637 s, constructor 0.747–0.752 s; `free_initmem` at 1.843 s (~1.09 s margin); 589,824 B read from `/dev/fmem` `0xEB0000..0xF3FFFF`; 0 eMMC writes; stock restored byte-exact and verified twice. |
| Stock-preserving import list (`/init.rc`, `/init.devtmpfs.rc`, `/system/etc/init`, hook last) | **STATIC + host validation** | `sub7/report.md` §1.1/§1.5, `validate_host.py` 51/51; boot log parse list matches. |
| `/vendor/default.prop` load order, `vendor_init` context, `default_prop` allow | **STATIC** | Init decomp `init.selected.c` lines ~701/~714; CIL:8920, 11228, 6331; property contexts line 94. |
| `dji_services` flat vendor write / carrier `LD_PRELOAD` | **STATIC + manual live cleanup** | Policy `vendor_sepolicy.cil:1495-1496,1699`; manual cleanup/restore of 53 `/vendor` files verified 2026-12-18 (`n3-findings-20261218.md` §1); wrapper `vendor_push.py` never run live (§2.5). |
| Init-domain `setprop service.adb.root 1` / `service.adb.tcp.port 5555` / `start adbd` gives **TCP adb root at cold boot** | **STATIC + HYPOTHESIS — NOT LIVE** | Proposed in Track D §Vector 1; no boot test ran this action. Supporting static facts in §1.3; the 12-18 live test only ran a capture constructor and exited. |
| Payload `.so` can live on `/data` (Track D OTA-hardening suggestion) | **CONTRADICTED / HYPOTHESIS** | `selinux-and-injection.md` §1/§3: `dji_services` cannot `mmap`/`LD_PRELOAD` `.so` from `/data`/`system_data_file` (`CANNOT LINK EXECUTABLE ... Permission denied`; M2 test disproven 2026-12-02); the carrier here is `dji_services`. Keep `.so` flat on `/vendor` unless a live test proves a policy change. |
| `persist.sys.usb.config=adb` boot propagation brings up adbd | **DISPROVEN (scoped, live reboot)** | `n3-duss-raw-framing.md` §6 / log 2026-12-19: reboot test showed `persist.sys.usb.config=adb` alone does not start adbd; `setup_usb.sh` overwrites `sys.usb.config` to the production no-adb composition. |

### 1.3 What the new init-domain `setprop` idea requires (static audit)

- `ro.persistent_properties.ready` is a real property context
  (`persistent_properties_ready_prop`, `plat_property_contexts:104`). `load_persist_props`
  (`init @ 0x2873b0`) sets it to `"true"` at the end of `load_persist_props_action`
  (`0x2875c0`, string `0x20c45f`); Track D verified property triggers are enabled before
  that (`queue_property_triggers_action @ 0x259270`; flag at `0x41cbe4` set by
  `property_enable_triggers_action @ 0x25b5d0`).
- **`InitPropertySet` @ `0x284ad0`** (called by `do_setprop`) rejects `ctl.*` and
  `selinux.restorecon_recursive` outright (decomp `init.selected.c:16869-17020`), then
  calls `HandlePropertySet` with a source-context string and `ucred` of PID 1. The source
  context is init's; `allow init property_type (property_service (set))` (CIL:8920)
  covers `shell_prop`, `system_radio_prop`, `default_prop` (and `security_prop`; only
  `dji_domain` is covered by the `security_prop` neverallow CIL:5741). Thus
  `setprop service.adb.root 1` and `setprop service.adb.tcp.port 5555` inside an rc action
  are allowed by policy, but **`ctl.*` must not be set from rc** — use the `start`
  builtin for services.
- `service.adb.root` and `service.adb.tcp.port` are `shell_prop`
  (`plat_property_contexts:50-51`). `service.adb.root` is settable by `dji_services`
  (and not by `su`), which is why the on-demand chain uses the 19/31 RCE for it.
- `adbd` service is `/system/bin/adbd --root_seclabel=u:r:su:s0`, `disabled`,
  `seclabel u:r:adbd:s0` (`init.e3t.usb.rc:1-8`); `ro.debuggable=1`
  (`/system/etc/prop.default:8`). `service.adb.tcp.port=5555` is set at `init_usb2` in
  stock boot (`init.e3t.usb.rc:80`), but stock production `setup_usb.sh:133-148` sets
  `sys.usb.config` to `rndis,mass_storage,bulk,acm` (no adb), so stock never starts adbd.
  `adbd` decomp (`decomp-rest/adbd.c:410-470`): it calls `usb_init()` only if
  `access("/dev/usb-ffs/adb/ep0", 0) == 0`; otherwise it falls through to TCP port
  parsing (`service.adb.tcp.port` line 417, fallback `persist.adb.tcp.port` line 443)
  and installs the `tcp:<port>` listener. So starting `adbd` before `init_usb1` should
  still yield a TCP listener on `*:5555` (⚠️ decomp/static; not live-tested under the
  hook).
- **Timing/race caveat (HYPOTHESIS):** `ro.persistent_properties.ready=true` fires during
  the late-init chain before `on boot` queues `init_usb1`/`init_usb2` and `setup_usb.sh`;
  TCP listener setup should still work, but RNDIS (`192.168.60.2`) may not be up until
  later. `service.adb.root`/drop-privilege ordering in `adbd` is also decomp-ambiguous
  (the binary checks `service.adb.root` and calls `minijail_change_uid` only in the
  `"0"` branch); the safe live test is to set both properties and `start adbd`, then check
  `getprop` and `adb shell id` as `u:r:su:s0`.
- `/vendor` is raw ext4, not dm-verity; `/system` is dm-verity mode 2
  (`restart_on_corruption`, never write). The hook rc itself is parsed by init from
  `/vendor` (`vendor_file`); no `/vendor/etc/init` support exists.

### 1.4 Required partition writes, rollback, OTA behavior, hazards

- **Writes:** active `/vendor` (slot 2 `mmcblk0p16`) — add flat `/vendor/tg_hook.rc`,
  `/vendor/tg_early.rc`, `/vendor/tg_early.so` (0644; two-domain: `su` remount rw →
  `dji_services` temp+sync+rename → `su` md5 verify → ro), then overwrite existing
  `/vendor/default.prop` in place with stock+line; final `mount -o remount,ro /vendor`.
  This is a partition/boot-critical edit: **H4**.
- **Rollback:** restore stock `default.prop` **first** in place, verify sha256 `fd8116…`
  (210 B); only then delete the flat hook files; remount ro; physical power-cycle;
  verify stock boot. **Never delete the flat files before restoring `default.prop`** — a
  reboot with `ro.boot.init_rc` pointing at a missing file makes init load no stock rc
  (no USB/ADB). Host stock kit: `~/goggles-backup/n3-stock-vendor-0900/vendor_2.img`
  (sha256 `b906140b…`, xattrs preserved). Raw active-vendor partition restore is untested
  and `safe_restore.py` has broken G5 (`active_slot()` misses `androidboot.slot_suffix=`)
  and G9 (misses `/vendor` because mount source is `/dev/block/mmcblk0p16`), so file-level
  rollback is the only proven path (`n3-explore-recovery-gaps.md` §2.4/§4.3). No
  in-boot self-service restore exists if rc parsing breaks.
- **OTA:** both slots converge to the new build; `/vendor` is replaced, so the hook is
  **wiped on OTA** (does not survive). `/data` and `/blackbox` survive; `/cache` contents
  churn. `sys_perf_monitor` is byte-identical 0900↔1000 (`n3-explore-ota-1000.md` §2.1),
  so a separately armed `/blackbox` layer is the OTA insurance; `19/31` is closed on
  fw 1000+ (`bb_misc_path_char_whitelist_check @ 0x381f0`). Also on fw 1000 the RNDIS IP
  changes `192.168.60.2 → 192.0.2.2` (static T08; operational trap for host scripts/TCP
  5555), and there is no proven way back from a non-booting 1000 unit (NO-GO for OTA
  rehearsal).
- **Hazards/recovery:** H4 boot-critical `/vendor` write; H13 shared hardware; if the
  unit fails before USB/ADB, only physical power-cycle/hardware recovery remains; never
  leave `/vendor` rw over reboot; never write `/system`.

### 1.5 Minimal live test that would prove TCP adb root at boot (plan only — NOT RUN)

Two stages, in order; both need operator approval under H4/H13.

**Stage A — no `default.prop` edit, no reboot (`ctl.loadrc` runtime proof):**

Write a flat test rc via the two-domain push (e.g. `/vendor/odji_adb_test.rc`) with a
self-contained action; load it from init with `ctl.loadrc` (external live: this makes init
parse a flat `/vendor` rc synchronously; `ctl.loadrc` matches `ctl_default_prop`, settable
from `su` or `dji_services` — use the RCE lane if `su` is refused):

```
# /vendor/odji_adb_test.rc
on property:dji.odji.adbroot=1
    setprop service.adb.root 1
    setprop service.adb.tcp.port 5555
    start adbd
```

Trigger and verify (without changing USB config if possible; the current live unit
already has adbd running, so use a clean stock boot or stop/restart adbd only under the
same approval):

```sh
# host/Pi; illustrative, NOT RUN
adb push odji_adb_test.rc /data/dji/.odji_adb_test_rc
# su remount rw; dji_services RCE install flat file temp->sync->mv chmod 0644; su verify; remount ro
# trigger from su (or dji_services RCE if ctl.loadrc refused):
adb shell 'setprop ctl.loadrc /vendor/odji_adb_test.rc; setprop dji.odji.adbroot 1'
# expect:
adb shell 'getprop service.adb.root; getprop service.adb.tcp.port; getprop init.svc.adbd; id'
# host:
adb connect 192.168.60.2:5555
adb -s 192.168.60.2:5555 shell 'id; getprop service.adb.root; cat /proc/self/attr/current'
```

Success: `service.adb.root=1`, `service.adb.tcp.port=5555`, `init.svc.adbd=running`, TCP
connection gives `uid=0` in `u:r:su:s0`. This tests init-rc `setprop` + `start adbd` + TCP
listener on a running boot without touching `default.prop`; it does **not** prove cold
boot. **Cleanup:** delete `/vendor/odji_adb_test.rc` (two-domain rw/rm/ro), trigger a
stop/restore of adbd or physical power-cycle; verify stock.

**Stage B — full cold-boot proof (extends the 12-18 hook):**

Use the proven `tg_early_install.py` flow (staged flat files first, verified, modify
`default.prop` last, remount ro, physical power-cycle — `adb reboot` does not reboot N3):

```sh
# illustrative only, NOT RUN — from /tmp/opencode/sub7 (dry-run default)
python3 /tmp/opencode/sub7/validate_host.py
python3 /tmp/opencode/sub7/tg_early_install.py runtime-test --dry-run
python3 /tmp/opencode/sub7/tg_early_install.py install --dry-run --carrier kmsg
# actual run (requires --apply --i-own-this-device + operator gate):
#   python3 /tmp/opencode/sub7/tg_early_install.py install --apply --i-own-this-device --carrier kmsg
#   physical power-cycle; then pull: tg_early_install.py pull --apply --i-own-this-device
#   restore: tg_early_install.py restore --apply --i-own-this-device
```

Extend `/vendor/tg_early.rc` by an action that does not depend on `ctl.*` setprop, e.g.:

```
# in /vendor/tg_early.rc, after stock imports in tg_hook.rc
on property:ro.persistent_properties.ready=true
    setprop service.adb.root 1
    setprop service.adb.tcp.port 5555
    start adbd
```

(If this trigger fires too early for adbd/RNDIS, an alternative static candidate is a
later `on boot` or `on property:sys.usb.state=rndis,mass_storage,bulk,acm` action that
sets the two props and starts adbd; the stock `on property:sys.usb.config=…,adb` action
starts adbd plus a USB re-enumeration, which is H5-risky.) After a physical cold boot, wait
for RNDIS and verify `adb connect 192.168.60.2:5555` → `uid=0 u:r:su:s0`, plus kmsg
`Parsing file /vendor/tg_hook.rc`; then **restore stock `default.prop` first**, verify
`fd8116…`, delete flat hook files, remount ro, power-cycle, verify stock. Failure
criteria: no TCP root within the boot; malformed rc/no ADB → physical recovery only.

**Preconditions/gates for both stages:** H4 hazard entry + operator authorization; fresh
verified full backup; stock vendor kit on host/SD; `n3_rescue.py detect` +
`safe_restore.py verify`; `vendor_push.py --probe` semantics verified; no `perma_off`
surprise; H13 exclusive device access; never use `adb reboot`; no `/system` write.
**Currently not acceptable to run.**

---

## 2. Other boot and writable paths

### 2.1 `upgrade_test` saved-command trigger (`/cache/upgrade_test/`)

**Status:** stock loader chain **LIVE**-evidenced (kmsg) + **STATIC** verified; arming **not
executed** locally. Source in sibling worktree `shiny-otter @ 17d6454`:
`findings/root-and-security/n3-upgrade-test-trigger.md` and
`tools/rescue/arm_upgrade_test.py` (not present in this branch).

- **Stock chain:** init parses `/system/etc/init/upgrade_test.rc` (service disabled,
  oneshot, class core, root, group root). `product_config.sh:239` runs
  `start_upgrade_test.sh -r &` from `product_debug_config`; that runs
  `upgrade_test load_cmd &` at ~9.19 s (`n3-findings`/`sub2` kmsg 9.193939 s).
  `load_saved_cmd()` (`upgrade_test @ 0x10d1a0`) reads int tag `client_saved_cmd_size`
  from `/cache/upgrade_test/upgrade_info`, reads block
  `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD`, deletes both, appends `" &"`,
  requires `strstr(cmd, "upgrade_test")`, and calls `system(cmd)`.
- **Format (verified against `libupgrade_common` decomp):** `save_tags_to_nvm` writes
  `upgrade_tag:<name>\nvalue:<value>\n`; `upgrade_info_get_int_tag` parses the value as
  hex (`sscanf("%x")`); block path is `%sUP_INFO_BLK_%s` under base
  `/cache/upgrade_test/`. Files: `persist.sh` (payload), `upgrade_info`
  (`upgrade_tag:client_saved_cmd_size\nvalue:0x<len>\n`), and
  `UP_INFO_BLK_UP_TEST_SAVED_CMD` = `/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test`.
  `/bin/sh` (on dm-verity `/system`) reads the cache_file; SELinux forbids exec of
  `cache_file` (`neverallow domain cache_file (file execute)`), so the `sh` prefix is
  required. The loader deletes the tag+block after `system()` returns; the payload must
  re-arm from an orphaned background subshell (`sleep 8; ...; sync`).
- **Domain/write walls:** `su:s0` gets `EACCES` on `/cache/upgrade_test/upgrade_info`
  (live check again shows permission denied); working transport is `dji_services` via
  the 19/31 RCE (`dji_blackbox`, fw 0900 only). External live reports (Raven PR #86 /
  Tinkerglass N3 Analog) say the executed command runs as **`u:r:start_dji_system:s0`**;
  they also confirm `setprop ctl.loadrc /vendor/<name>.rc` makes init parse a flat
  `/vendor` rc synchronously (see §2.8). The exact domain/write behavior should still be
  measured locally from kmsg/AUDIT on first marker arming.
- **Tool/commands (illustrative, NOT RUN):**
  `tools/rescue/arm_upgrade_test.py --probe`;
  `tools/rescue/arm_upgrade_test.py --arm --backup-manifest <dir>/manifest.json --yes`
  (dry-run default; requires `--yes`, fresh backup manifest <24 h; marker payload only;
  stages via `adb push /data/dji/.odji_persist_stage` then 19/31 RCE installs the three
  files, `sync`, probes).
- **Static review issues in the arm tool:** (a) `check_foreign_trigger()` runs
  `rce_cmd("cat UP_INFO_BLK...")` and treats the returned payload as file contents, but
  the 19/31 RCE reply is only the `df|grep` status byte, not command stdout
  (`vendor_push.py:247-248`); it cannot reliably read a foreign trigger and may
  false-positive or miss one. Before arming, read the block by having `dji_services`
  copy it to `/data/dji/...` and `adb pull` (or another verified read lane), per H13
  external-trigger guard. (b) `rce_cmd` masks payload length to 8 bits and has no
  255-byte command check; keep commands short. (c) `n3-upgrade-test-trigger.md` itself
  says arming was not yet executed; our live `su` check cannot exclude a foreign trigger
  because `/cache/upgrade_test` is unreadable from `su`.
- **OTA/reboot:** survives reboot; `/cache` is wiped/churned by OTA/factory reset → does
  not survive OTA. Removing the three files reverts (via `dji_services`); an OTA/factory
  reset also removes it.
- **Hazards/gates:** writes `/cache` (cache_file; H4 broad partition/state-changing +
  H13); boot-time root command executes before UI (~9 s); marker-only payload is
  reversible and does not touch `/vendor`/`/system`/env/boot partitions, making it the
  **lowest-risk persistence experiment**, but still **not acceptable without operator
  authorization**, fresh backup, foreign-trigger read, and a physical power-cycle test.
  Recovery if the marker is bad: remove the three files from a live root session (or OTA/
  factory reset); no boot-partition brick risk.

### 2.2 `sys_perf` filename hooks (`/blackbox/system/sys_perf/{0..3}`)

**Status:** recorded **LIVE** cold-boot self-root (2026-12-08/11/12 per
`n3-root-and-persistence.md` §3, `rescue-matrix.md` §2, `n3-next-rw-goals.md` §A), but
**unresolved conflict with static analysis** and currently **not armed** (live check:
`sys_perf/0` has only `log.tar.gz`, no `ktop.log.*` hooks). No `/data/dji/boot-adb.sh`.

- **Mechanism:** `sys_perf_monitor` (root `dji_services`) builds
  `busybox tar -zvcf <dir>/<raw filename>` in its compressor (`sys_perf_monitor` decomp
  `compress_thread` @ lines 397-399); `perma_root_fast.py` plants filenames
  `ktop.log.9999901..04;x=${PATH:0:1};sh ${x}data${x}dji${x}boot-adb.sh` in all four dirs
  (4 files per dir because the compressor picks the `[count-4,count-3)` band); filenames
  contain `;` shell metacharacters; `boot-adb.sh` re-arms hooks and sets
  `service.adb.root`/`sys.usb.config`; kill switch `/data/dji/perma_off`.
- **Conflict:** `sub2/report.md` §4.3 decomp analysis says the active dir is
  removed/recreated at startup, old dir compressed with fixed `"."`, other dirs not
  scanned, and the first `ktop.log.` scan is ~68.6 s; it calls the historical all-4-dir
  cold-boot claim unresolved/contradicted. The earlier live records claim all-4-dir arming
  re-rooted a cold boot on 2026-12-08/11/12. Both are cited; **do not rely on sys_perf
  OTA insurance without a controlled cold-boot retest** (gated).
- **Tool bug:** `tools/rescue/n3_rescue.py rearm` double-escapes `;` inside single-quoted
  `touch` (`q = fname.replace(";", "\\;")` at line 371-372), creating literal `\;`
  filenames that the compressor will not execute; `verify` only greps count. Use
  `tools/duml/perma_root_fast.py` (dry-run default; `--yes`; root adb; writes
  `/data/dji/boot-adb.sh`, `/data/dji/usb_adb.sh` and 16 hook files) or fix rearm before
  any test. `perma_root_fast.py --config-redirect` is proposed/untested.
- **Preconditions/commands (illustrative, NOT RUN):**
  `python3 tools/duml/perma_root_fast.py` (dry run; verify hook names); then with
  approval `--yes`; backup fresh; clean stray `.tar.gz` from the 4 dirs first (they shift
  the compressor window); keep exactly 4 real hooks per dir; kill switch
  `touch /data/dji/perma_off`; physical power-cycle; verify `perma.log` new boot,
  `sys.usb.state` includes adb, root adb; then remove hooks/`perma_off` restore.
- **OTA/reboot:** `/blackbox` + `/data` survive OTA; `sys_perf_monitor` byte-identical
  0900↔1000; **statically intact on fw-1000** but unverified from boot; not a bootloop
  rescue (requires userspace). `19/31` re-entry closes on fw1000+, so any 1000 boot relies
  on this or a pre-armed `dji_services` helper.
- **Hazards/gates:** H4/H13; `/blackbox`/`/data` writes (not boot-critical); no
  `/vendor`/`/system`; kill switch; controlled cold-boot retest needed to resolve the
  static/live contradiction. **No write now** without operator authorization.

### 2.3 `coredump_monitor` version-property injection (missed by `n3-permaroot-hunt`)

**Status:** **STATIC** strong; not live-tested. Found by `sub2/report.md` §4.1; absent
from the 2026-12-11 hunt.

- **Wiring:** `/init.rc:567-578`: `service coredump_monitor /system/bin/coredump_monitor
  -p /blackbox/system/coredump -i 10 -n 10 -s 50`, disabled, root,
  `seclabel u:r:shell:s0`; property trigger `coredump_monitor.enable=1/0`;
  `product_config.sh:17-21` sets `coredump_monitor.enable=1` and creates
  `/blackbox/system/coredump` on every boot (service starts ~1.98 s, after
  `free_initmem`).
- **Sink:** `coredump_monitor.c:1026` reads `ro.dji.build.version`;
  filename sanitization (lines 1034-1061) allows only alphanumeric plus `- . / @ _`;
  `compress_file` sleeps ~2 s after main's 3 s sleep and at lines 1081-1085 builds
  `busybox tar -czvf %s.v%s.tar.gz %s` with the raw version property into `system()`.
  A modified `/vendor/default.prop` line
  `ro.dji.build.version=x;sh</data/local/tmp/p;#` plus
  `/blackbox/system/coredump/core.hook` and `/data/local/tmp/p` executes `sh` as root in
  `u:r:shell:s0` (~5.8-7 s if `coredump_monitor.enable=1` is also added to
  `default.prop`; ~7 s with the stock trigger).
- **Constraints/risks:** requires editing boot-critical `/vendor/default.prop` (same H4
  boot-critical write and rollback as §1) plus `/blackbox` and `/data/local/tmp` writes;
  runs in shell domain (root, can read/execute `/data/local/tmp` but not `dji_services`
  properties like `sys.usb.config`); payload should re-plant the core file or run in a
  background subshell because success unlinks the core; after `free_initmem`, so not
  useful for pre-free `.init` capture; OTA-fragile (`/vendor` edit wiped). **No write now**
  — H4; not a first choice vs the init hook.

### 2.4 `gps.default.so` loader carrier — correction to "orphaned"

**Status:** **STATIC** loader edge confirmed by host string check + `sub2/report.md` §4.2;
**EXTERNAL** cold-start reports (TamairNV/analog-n3, Tinkerglass PR #228 before #240);
not locally booted. **Correction:** `n3-root-and-persistence.md` §3 and
`n3-next-rw-goals.md` §B say `/vendor/lib64/gps.default.so` is orphaned with no loader
edge; that is contradicted by the archived `/system/lib64/libduml_hal.so`:
strings `Opening GNSS lib ...` (`0x222c4`) and `/vendor/lib64/gps.default.so`
(`0x3361b`), and `dlopen@plt` call sites at `0xdf374-0xdf380` / `0xdf674-0xdf680` reached
from `dji_sys` GNSS `duss_hal_device_open("/dev/gps_dev")` (`sub2` report §4.2;
`dji_sys.c:182948-183413,184890-184960,186989-187084`). Host check confirms the string and
stock `gps.default.so` md5 `3d16501de7a4ed0d7232eb4611dccd03` (130,936 B).

- **External carrier:** patch stock `/vendor/lib64/gps.default.so`'s 15-byte
  `DT_SONAME`/string slot (`gps.default.so`) to redirect via `/vendor/b.so` (reported
  patched MD5 `18512db0…`); flat `/vendor/b.so` constructor runs in `dji_sys`
  (`u:r:dji_services:s0`). This modifies a stock `/vendor` ELF and adds a flat vendor file;
  avoids creating new files in `/vendor/lib64` (new-file creation there is disputed).
- **Timing/risk:** stock `dji_sys` starts ~4.7 s and GNSS load is estimated ~6-7 s (or
  ~3-4 s with early `dji_system_service=1` property); after `free_initmem`, before
  `/cache/upgrade_test` (~9.2 s); exact N3 load time unobserved. Boot-critical vendor ELF
  modification; if corrupt, `dji_sys` fails/GNSS path affected; OTA-fragile; H4. **No write
  now**; lower priority than flat-file tests.

### 2.5 First `/vendor` RW test (`mod_sounds.so`), alternatives, `vendor_push.py`

**Status:** **plan only** (`n3-next-rw-goals.md` §B); `mod_sounds.so` is host-tested
v0.1.0 (`mods/mods/sounds/README.md`), built by `cd mods && make`; interposition verified
against N3 `fw 0900` `libapp_util.so`; `mods/make test-sounds` host test. No `/vendor`
mod file present live (stock vendor).

- **Why `mod_sounds` first:** PLT interposition of `buzzer_play`/`gs_buzzer_playback`
  via `LD_PRELOAD`, `sounds.mode=ui` mutes only ten navigation sounds while warnings
  remain audible; `health=0` by construction (no display hook), so it cannot trip the
  `health=1 && frames==0` loader `DISABLED` condition; `.so` is inert without marker/preload.
- **`vendor_push.py` flow:** `--probe` (read-only: adb root, `/vendor` mount source ro
  raw `mmcblk0p16`, 19/31 RCE alive, kill switches absent); `--push LOCAL /vendor/NAME.so
  --yes --i-own-this-device [--serial]`:
  1. `adb push LOCAL /data/dji/.vendor_push_stage` (as su; `/data/dji` is
     `system_data_file`, readable by `dji_services`; `/data/local/tmp` is
     `shell_data_file`, not readable from `dji_services`).
  2. `su`: `mount -o remount,rw /vendor`, verify `(rw`.
  3. `dji_services` via 19/31 RCE (`payload 01 02 00 len foo;<cmd>\0`): `cp stage
     /vendor/.<name>.vendor_push_tmp && sync && mv ... && chmod 755 ... && sync &&
     md5sum ... && rm -f stage`.
  4. `su`: verify md5, `mount -o remount,ro /vendor`, confirm ro.
  Dry-run is default; `--yes --i-own-this-device` required. **Static review cautions:**
  script has no `--rm`; no stock-file protection (destination only checked to be under
  `/vendor/`; calling it on stock `default.prop` would overwrite a boot-critical file);
  no 255-byte RCE command length check (payload length byte wraps for long filenames);
  RCE reply carries only the grep status byte, so md5 must be verified through adb.
  Two-domain flat write technique was manually proven by the 2026-12-18 cleanup; wrapper
  itself untested live.
- **Exact test plan (illustrative, NOT RUN):**
  ```sh
  cd mods && make test-sounds && make      # -> mods/build/mod_sounds.so
  python3 tools/root/vendor_push.py --probe --serial <n3-serial>
  python3 tools/root/vendor_push.py --push mods/build/mod_sounds.so \
      /vendor/mod_sounds.so --yes --i-own-this-device --serial <n3-serial>
  # state markers (su/root shell):
  # /data/local/tmp/odji/{mods.enabled,preload.list,sounds.mode}; sounds.mode=ui
  # reset state, remove DISABLED, relaunch dji_glasses with proven LD_PRELOAD harness
  ```
  Verify `loader.log` shows `mod loaded`, navigation sounds muted, warning still audible.
  **Rollback:** `touch /data/local/tmp/odji/DISABLED` + restart stock UI (the `.so` is
  inert without marker/preload); delete `/vendor/mod_sounds.so` only via the manual
  two-domain `su remount rw → dji_services rm → su remount ro` dance (no `--rm` in tool).
- **Alternatives from `n3-next-rw-goals.md` §B / mods docs:**
  - `menu-inject` native ODJI sidebar row: fw 0900/build 29024-gated; vtable/GOT patch
    on `libew_gls.so` objects; E420Z `n3mods.so` loader test path (`/vendor/n3mods.so` +
    `/vendor/menu_inject2.so`, `/data/local/tmp/n3mods.list` + opt-in marker). Historical
    on-device evidence 2026-12-03: vtable patch done, UI alive; visual confirmation open;
    medium-high risk (fw-specific object patch, never fully live-verified; `/vendor` files
    added).
  - `sdr-view`/analog overlay + `display-hook`: highest value/highest risk; `display-hook`
    is a health producer (`odji_health_frame`; `health=1 && frames==0` can trip loader
    `DISABLED`, the plausible cause of the current `DISABLED` state noted in
    `n3-next-rw-goals`); writes into 1920×1080 dmabufs; do not preload `display-hook`
    without a marker; RF receive-only policy applies to SDR path (H12).
- **Hazards/gates:** H4 partition write (H13 shared); `mod_sounds` cannot brick boot if
  flat new file + marker-gated, but the two-domain push and `/vendor` rw window are
  gated. **No write currently acceptable** without H4 entry/operator approval.

### 2.6 `dji_upgrade` property start + `/cache/ota.zip` unsigned package config

**Status:** service/config **STATIC + LIVE**; **not a root-exec/persistence path** found.
- **Service:** `/system/etc/init/dji_upgrade.rc`: `service dji_upgrade /system/bin/dji_upgrade
  -j /system/etc/upgrade.json -l DUSS63`, disabled, class core, root/group root;
  `on property:dji.upgrade_service=1 start dji_upgrade`, `=0 stop`. `product_config.sh:163`
  sets `dji.upgrade_service=1` on every non-charger boot. Live N3: property `1`,
  `init.svc.dji_upgrade=running`. Setting `1` while already `1` is a no-op; setting `0`
  SIGKILLs the root upgrade daemon (stop/start is state-changing).
- **Config correction:** `/system/etc/upgrade.json` (14,298 B fw0900) contains
  `need_set_upcenter_unsigned_package_name` state `enable` with
  `upcenter_unsigned_package_name=/cache/ota.zip` **and**
  `upgrade_core_layer_cfg/upgrade/upgrade center/upcenter_unsign_name=/cache/ota.zip`,
  plus `upgrade_sec_type=0`, `whitelist_upgrade_enable=0`,
  `upgrade_package_base_path=/blackbox/upgrade/`,
  `unsigned_package_saving_base_path=/data/upgrade/unsignimgs`,
  `upgrade_cfg_saving_path=/data/upgrade/`. Host grep across all extracted N3 0900/1000
  binaries found the string `need_set_upcenter_unsigned_package_name` **in no binary**
  (only the JSON and system image); the parsed key is `upcenter_unsign_name` in
  `libupgrade_init.so` `upgrade_json_parse_upgrade` (decomp line 2490, stored to
  `param_2+0x6d4`). Thus the earlier `n3-property-gated-daemons.md` §5 statement that the
  `need_set_upcenter_unsigned_package_name` key configures pickup is imprecise; the
  active config key is `upcenter_unsign_name`. `/cache/ota.zip` is absent live.
- **Flow:** `enable_storage_upgrading=disable` on N3; `upgrade_product_post_init` only
  calls `upgrade_storage_start` when that flag is set (decomp `libupgrade_product.so.c:7249-7265`),
  so no automatic storage scan on property start. The upgrade center must be driven by a
  request (DUSS V1 messages 0x83 request / 0x84 negotiate / 0x85 trigger from `dji_sys`
  swarm task or app/glass; full DUML/DUSS set/id map not reconstructed). If a signed/
  unsigned package is selected, `internal_upgrade_package_check` (`libupgrade_upgrade.so
  @ 0x42a40`) skips L1 for unsigned input ("Unsigned package, just copy to %s"), but
  recovery `dji_update_engine verify_package @ 0x144980` still enforces L2 (AOSP package
  signature against `/res/keys`) and RPMB anti-rollback, and `libeagle_md_up` can write
  `/cache/recovery/command` + `boot.mode=recovery` and reboot (`update-engine-repair.md`
  §2.2/§3.3/§5). `upgrade_test functest external_upgrade` is a root CLI that requests an
  upgrade from an arbitrary package path; the same update-engine L2/anti-rollback path is
  expected but was not independently verified (no bypass proven).
- **Commands (illustrative, NOT RUN):** `getprop dji.upgrade_service`;
  `setprop dji.upgrade_service 0|1` (state-changing; do not do); copying an OTA package
  to `/cache/ota.zip` would be a `/cache` partition write. **Hazards:** H4/H1/H2; an
  unsigned package accepted into the recovery path can boot-loop or fail signature/anti-
  rollback, and leftover `boot.mode=recovery` causes a recovery loop; `/cache` is
  writable but not a root surface. **No write acceptable now**; no root/persistence value
  proven.

### 2.7 `0x54/0x30` SWARM md-upgrade sink and event blockers

**Status:** sink **STATIC + registered LIVE on 0900**; **host trigger unavailable**.
- **Mechanism:** `dji_sys` `sys_platform_e1e_wm280_post_init` registers dynamic command
  set `0x54`, id `0x30` (`live disasm 0x116480`: `mov w1,#0x54; mov w2,#0x30`) →
  `sys_event_swarm_upgrade_control @ 0x215940` (payload session id at +0x14, action byte
  at +0x18). Action `0x00`: `swarm_fw_upgrade_task @ 0x215570` — unzips
  `/blackbox/dji_file_trans/trans_file/up_fw/ota.zip` to `/blackbox/upgrade/`, sends
  0x83/0x84/0x85 to upgrade center; action `0x01`: `swarm_md_upgrade_task @ 0x216030` —
  `system("busybox unzip -o /blackbox/system/md_upgrade.zip -d /blackbox/upgrade/")`,
  `chmod 755 /blackbox/upgrade/md_upgrade/upgrade_script.sh`,
  `system("/blackbox/upgrade/md_upgrade/upgrade_script.sh")` as root; action `0x02`: stop.
  Body hash `9a80a33d1a005446` (628 B) identical fw-0112→fw-1000; no signature/whitelist
  check in the sweep.
- **Blockers:** event host is **self-host `0x1c01`** (`dji_sys` local host), absent from
  the MB route table on the 00/89 shell. `duss_event_shell msg_send` uses
  `duss_event_send` (async router) and returns `-1007` for `target_machine=0x900`; with
  `target_machine=0x0` it returns `e0` or routes elsewhere; raw DUML `0x54/0x30` answers
  `e0`; no `SWARM:` log/md_upgrade execution (`n3-permaroot-hunt.md` §7). The framework
  exports `duss_event_send_self` (`libduml_frwk.so @ 0x1962b0`) and
  `duss_event_send_self_v2 @ 0x196370`; the missing primitive is an in-process/self-send
  route. `tools/root/odji_patch_bl.c` patches the 00/89 shell's direct `bl duss_event_send`
  at `libduml_frwk.so 0x1a850c` (`0x97ffaf75` → `0x97ffb769`, or `…b799`) with word checks,
  but it requires `PTRACE_ATTACH` on `dji_sys` from `dji_services`; plat CIL allows only
  self-ptrace for selected domains and `crash_dump → dji_domain` (CIL:5271-5272, 13200),
  and there is no `dji_domain → dji_domain ptrace` allow (`n3-duss-event-self-helper.md`;
  Track D §Vector 4). `su:s0` ptrace was already live-denied. Vendor CIL could
  theoretically grant it (not available locally) but plat evidence is strongly negative;
  a `check` mode via 19/31 RCE is the cheap gated test (it is an RCE `system()` command and
  ptrace, so not run here). **Note:** a T10 report was not present in the searched
  worktrees/archives at write time; the event blockers are as documented in
  `n3-permaroot-hunt.md` §7 and `n3-duss-event-self-helper.md` (cross-ref when T10 lands).
- **Second sink:** `agent_internal_script_upgrade` (`dji_agent @ 0x105e10`, root) opens
  `/data/upgrade/temp.zip` and `popen("busybox tar -xvf %s -C %s", ...)` then runs
  `upgrade.sh`; the `duss_file_trans` framing/host transport was not reconstructed, so no
  reachable trigger.
- **Commands (illustrative, NOT RUN):** build `tools/root/odji_patch_bl.c` as in
  `n3-duss-event-self-helper.md` (`clang --target=aarch64-linux-gnu -O2 -static -nostdlib
  -fno-stack-protector -fno-builtin -Wl,-e,_start -o /tmp/opencode/odji_patch_bl
  tools/root/odji_patch_bl.c`); `check` via 19/31 RCE:
  `python3 tools/duml/exp_blackbox_rce.py --cmd 'foo;/data/local/tmp/odji_patch_bl
  $(pidof dji_sys) check' --send --yes`; patch/restore are the same with `patch`/
  `restore` (see `n3-duss-event-self-helper.md` §Test plan). The check itself is an RCE
  `system()` command and ptrace attempt; not run.
- **OTA/risk:** payload `/blackbox/system/md_upgrade.zip` survives OTA and is the
  designated fw-1000+ replacement transport, but without a trigger it is dormant; planting
  it is a `/blackbox` write; patching `dji_sys` text is an in-process crash/power-cycle
  risk (H5). **No write/patch acceptable now.**

### 2.8 `ctl.loadrc` flat `/vendor` rc surface (EXTERNAL live)

- **Fact (EXTERNAL, 2026-12-18):** Raven PR #86 and TamairNV/analog-n3 both use
  `setprop ctl.loadrc /vendor/<name>.rc` from the `upgrade_test` saved command to make init
  parse a flat `/vendor` rc synchronously; their rc defines an init service running
  `/system/bin/dji_glasses` with `LD_PRELOAD=<flat /vendor bootstrap.so>`, which then
  `execv`s a boot script in `u:r:dji_services:s0` (`n3-upgrade-test-trigger.md` §7).
  `ctl.loadrc` matches `ctl_default_prop` (`plat_property_contexts:115` generic `ctl.`);
  `su` has allow on `ctl_default_prop` (CIL:10832). Unlike `ctl.start`/`ctl.stop` (which
  match `ctl_start_prop`/`ctl_stop_prop` and have no allow rule), `ctl.loadrc` is settable.
- **Significance:** it is an init rc parser surface without editing `default.prop`; it
  still requires flat `/vendor` files (dji_services write, H4) and a boot trigger to call
  it each boot (e.g. `upgrade_test` saved command or `sys_perf` payload), so it is an
  OTA-fragile enabler, not a new privilege class by itself. Static parse semantics and
  domain of the loaded service need the same RE/live verification as the init hook.

---

## 3. DUSS/TA and adjacent writable/exec paths (missed-path review)

### 3.1 Facts (static + preserved live): no persistence found, hazards confirmed

- **DUSS `dji_sec` (`0x1c04`) handler surfaces:** `cid 0x36` dispatches subcmd `3`
  anti-rollback write (`0x2b050`), `4` network/cert (`0x2a070`), `5` rpmb_clear
  (`0x2ac10`), `6` license_auth (`0x28b30`) (jump table `0x12143` = `00 12 06 0c`).
  `cid 0x32` activation (`0x27320`) includes subcmd `0x3f` type 0 RPMB area counter
  increment (irreversible), `0x38` reboot; `cid 0x74` device-password store; `0xe0/e1/e2`
  secure debug (0xe2 needs ≥180 B TA-signed auth to run `hook_after_debug_on`); `0xe5`
  DJICare (subcmd `0x12` persistent whitelist write). All are **state-changing hazards**
  (H1/H2/H3/H10), not boot/code persistence. The H11 cmd sweep was assessed with no
  persistent mutation; the only side effect was `cid 0xfa` `duss_event_log_control`
  setting process-local logging off in `dji_sec` (not persisted; root cause of R9
  `[SEC comm]` silence) (`n3-explore-duss-state-audit.md` §2-3).
- **Cert paths:** `cid 0x36` subcmd 4 selectors `0x00/0x01/0x02/0x10/0x20` (`0x12147`).
  Cert storage is normal-world files (`/factory_data/device.p12` for inferred id 1);
  `sec_cert_list_init`/`sec_cmd_comm_network_set_certs_list` are not imported by any
  pulled binary, so the cert-list global `0x6d260` is likely NULL in `dji_sec` (selectors
  `0x00/0x01/0x02/0x10` return `0xe3`); selector `0x20` works live (167 B device-secret
  oracle). Selector `0x00` re-invokes TA cmd 24 and writes `/tmp/cert_%p_%d.cert.tmp`;
  `0x01/0x02` are pure file reads (md5/path); selector `0x10` is a device-key RSA sign
  oracle if list/id 1 ready (raw TA cmd 25 still bad-params live); do not invoke.
  `dji_amt` also registers `cid 0x36` (`sys_amt_security @0xc2a0` →
  `dji_command_security_module_general @0xfc80`) with a **different** subcmd map,
  including OTP burn / lock subcmds `2/6` (forbidden; only subcmd 4 selector 0 certarg 1
  is a read-only certificate-binding check per `n3-explore-duss-cert-handlers.md` §3.4).
  Cert/license paths do not write boot/exec locations.
- **License path:** `cid 0x36` subcmd 6 (`0x28b30`) payload[4]=1 fetch, =3 enable/delete/
  get_state by payload[6]; delete does `remove(path)` on license files (irreversible),
  enable notifies peers; no path to boot or code execution; `/etc/ac_config.json` is a
  config reference, not a cert store. License state reads (TA cmd 95) are zero on this
  unit (no license provisioned).
- **TA paths:** TA1/T2 commands reachable via raw `/dev/tee0` from `su:s0`; no persistence
  found. TA2 cmd 2 is a verify oracle; cmd 1 previously returned `0xffff3024` and a
  following session wedge/reboot hazard H9 (do not retry); wrappers cmd 3/6 open a caller
  path `"wb"` and cmd 4 with `w5=1` appends the post-invoke buffer to a caller path — normal
  file writes only when a trusted caller supplies the path, not exposed as a boot path
  (`n3-explore-ta-remaining.md` §1). TA1 cmd 11/25/54/63 etc remain bad-params/sensitive;
  keyrepo pack not provisioned (cmd 65/67 `0xffffffff`).
- **Other services/configs:** `dji_config_store` DCS import `tar -xf` traversal is not
  host-controlled on the bus; `/data/export` empty; runs `dji_services` (no new
  capability). `dji_amt` factory marker files `/data/dji/cfg/in_factory*` /
  `/data/sysmode_factory` change mode, not code exec. `dji_sys` `/data/dji/time_record`
  in double-quoted command substitution is not shell-reparsed; `/data/duml_filter/
  dji_filter.cfg`, `/blackbox/wlm_mid_cfg.json` residual parser uncertainty (data/config
  only, no exec found). `dji_hms`, `dji_sdrs_agent`, `dji_amt`, `dji_config_store` negative
  results in `n3-permaroot-hunt.md` §6 stand. `/vendor/ta/*.ta` readable but boot TA load
  attempt fails and embedded TZOS TA is used; `/factory_data/device.p12` readable; no
  boot exec.

### 3.2 Hypotheses / open leads (clearly untested)

1. **`00/89 msg_send` directly to upgrade center `0x1c05`** with V1 request/negotiate/
   trigger messages (`0x83/0x84/0x85`) could drive the upgrade state machine without the
   blocked `0x54/0x30` event; the wire format/V1 handler table is unreconstructed
   (`update-engine-repair.md` §1). Even if reachable, unsigned packages still hit L2; test
   would be H4/H1/H2-gated and not a perma-root test.
2. **`cid 0xe2` secure-debug auth unlock** could run `hook_after_debug_on` (adb/uart/
   sepolicy callbacks inferred from `dji_sec` imports) if a valid TA-signed ≥180 B auth
   message exists; TA debug state is 0 and no vendor-signed message exists; `dev_info_
   reload_sepolicy` is inert (no init handler; `security_prop` unsettable) and
   `dev_info_enable_uart` is no-op on e3t. Hypothesis only; H10.
3. **Duplicate init service definitions:** `/init.rc` declares `dji_config_store` with
   `seclabel u:r:dji_services:s0`, while `/system/etc/init/djiconfigstore.rc` re-declares
   it without `seclabel` under a different trigger (`dji.configstore=1`); `dbus` service
   in `dbus.rc` has no explicit `seclabel` and `dbus-daemon` has no `_exec` label found.
   If duplicate/no-label resolution ever runs one in init's domain, that would be a
   privilege surface; Android init normally rejects/reuses the first service definition,
   and no live domain observation exists (`ps` from `su` hides `dji_*`).
   **HYPOTHESIS; read-only domain check via a less-confined lane before any use.**
4. **`/data/upgrade/unsignimgs/temp_0000.xml` / `/cache/upgrade_info` tags** are writable
   config/state; could manipulate upgrade state/`continue_upgrade` but there is no
   unsigned-install bypass and no code exec; would be a H4/H1/H2 hazard.
5. **TA1 keyrepo update pack (cmd 64)** / **TA2 cmd 4 streaming** are write/stateful TA
   surfaces not reachable from normal-world callers in the pulled artifacts; no boot
   persistence path shown; do not probe (H9/sensitive).

---

## 4. Hazard gates and "is any write acceptable now?"

### 4.1 Standing rules and hazard mapping

From [AGENTS.md](../../AGENTS.md) §1: owner-controlled hardware; RF receive-only; mod
manager must never flash firmware or write boot images, partitions or `/system`. From
[n3-operational-hazards.md](n3-operational-hazards.md) §2.1: **no state-changing operation
fires without a hazard-register entry, a static map of what it touches, an identified
recovery path, and explicit operator authorization**; probe hygiene requires timeout/log/
`ps` check (H9), serialized device access (H13), and re-entry via `n3_reentry.sh` if USB
drops (H5).

Relevant hazards:

- **H4** boot images/partitions/`/system` writes: bootloop/brick; no live recovery for
  AP boot failure; `safe_restore.py` G5/G9 defects; active `/vendor` raw restore untested.
- **H5** USB transport disruption (`route_control`, `00/8f`, `51/05`, `00/89 msg_send`
  bursts): observed twice; re-entry ~15 s via `n3_reentry.sh`; physical power-cycle only
  for reboot (`adb reboot` LSM-denied).
- **H6** wms factory-test event `0x1b`: never fire during rescue; `setenforce 0` + gadget
  drop behavior.
- **H1** RPMB writes / anti-rollback / TA cmd 84; **H2** anti-rollback write (DUSS subcmd
  3); **H3** license state (DUSS subcmd 6); **H8** efuse; **H9** OP-TEE RPC starvation
  (TA2 cmd 1 wedge/reboot); **H10** state-changing DUSS cids (`0x74`, `0x32`, `0xe0-e2`,
  `0xe5`, dji_amt `0x36`); **H11** sweep payload semantics; **H12** RF TX (receive-only
  in this worktree); **H13** shared hardware coordination.
- **Recovery limits:** `n3_reentry.sh` live-verified on fw 0900; full 26-target kit
  `~/goggles-backup/n3-20261212-full` verified, stock vendor kit
  `~/goggles-backup/n3-stock-vendor-0900`; slot switch/recovery entry/boot0-1 restore
  unexercised; `n3_rescue.py rearm` buggy (use `perma_root_fast.py`); fw 1000+ has no
  proven host recovery transport; no AP BootROM/fastboot path.

### 4.2 Per-path acceptability

| Path | Write target / class | Hazard IDs | Recovery status | Acceptable now? |
|---|---|---|---|---|
| `/vendor` `mod_sounds`/mods/`vendor_push.py` | flat `/vendor/*.so` (H4 partition/write window) + `/data` markers | H4, H13 | marker `DISABLED` + stock UI; file removal via two-domain; stock vendor kit | **No** — needs H4 entry + operator authorization; no stock file replacement; never leave rw |
| `ro.boot.init_rc` hook | flat `/vendor` rc/so + in-place `/vendor/default.prop` (boot-critical) | H4, H13 | restore `default.prop` first, verify hash, flat rm, physical power-cycle; stock kit; raw restore untested | **No** — not until Stage A runtime test passes + H4 approval |
| `coredump_monitor` injection | `/vendor/default.prop` + `/blackbox/core.*` + `/data/local/tmp` | H4, H13 | same default.prop restore; core/script cleanup; no bootloop if payload inert | **No** — boot-critical vendor edit |
| `gps.default.so` carrier | modifies stock `/vendor/lib64/gps.default.so` + `/vendor/b.so` | H4, H13 | restore stock gps file (md5 `3d16501d…`) + flat rm; boot-critical vendor ELF | **No** |
| `/cache/upgrade_test` arming | `/cache/upgrade_test/{persist.sh,upgrade_info,UP_INFO_BLK...}` (cache_file) | H4 (state-changing partition write), H13 | delete 3 files via `dji_services`; OTA/factory reset wipes; fresh backup; foreign-trigger check | **No now**; lowest-risk candidate for approval |
| `sys_perf` hook re-arm | `/blackbox/system/sys_perf/{0..3}` + `/data/dji` scripts | H4-lite/H13 | `perma_off` kill switch, delete hooks/scripts, cold-boot verify; conflict needs retest | **No now**; proven (recorded) but unverified now/unarmed |
| `dji.upgrade_service` property | `setprop 0/1` stops/starts root upgrade daemon | state-changing (not separately registered; H13) | restart property / reboot; no data write | **No** — avoid stopping upgrade daemon without approval; `1` is no-op if running |
| `/cache/ota.zip` + upgrade trigger | `/cache` file; potential OTA/recovery flow | H4, H1, H2 | L2 rejects unsigned; leftover `boot.mode=recovery` recovery-loop risk; no unsigned recovery path | **No** — no root value; brick/loop risk |
| `0x54/0x30` md-upgrade / `odji_patch_bl` | `/blackbox/system/md_upgrade.zip` + in-process `dji_sys` text patch | H4, H5 | physical power-cycle if `dji_sys` dies; word-checked restore; ptrace likely denied | **No** — no working trigger; untested patch |
| DUSS/TA state-changing handlers | TA/RPMB/license/whitelist/device-password/OTP | H1, H2, H3, H9, H10, H11 | mostly irreversible/unknown (RPMB, license delete, OTP) | **No** — read-only probes only; never fire |
| `ctl.loadrc` test rc | flat `/vendor` rc + init parse | H4 | delete flat rc; physical power-cycle; no stock file | **No** — needs H4 approval |
| Read-only adb / offline checks | none | n/a | n/a | **Yes** (allowed; no writes/setprops/RCE) |

**Answer:** under the current hazard register, **no write/mutation experiment on this list
is acceptable as-is**. Everything above is gated behind explicit operator authorization,
a hazard-register entry with static impact map, fresh verified backup/recovery path, and
H13 exclusive access. The only immediately allowed work is offline/read-only analysis and
simple read-only adb baseline checks.

---

## 5. Prioritized safe-next-experiment list with gates

Gate legend (all required unless marked informational):

- **G0** explicit operator authorization for the exact write/reboot and acceptance of
  residual risk (AGENTS §1; hazard register §2.1).
- **G1** hazard-register entry/static map + recovery path identified (H4/H5/H6/etc.).
- **G2** fresh full backup + local SHA-256/UNR0 verification, plus stock vendor kit on
  host/SD; `n3_rescue.py detect` + `safe_restore.py verify --complete`; `safe_restore`
  G5/G9 defects accounted for.
- **G3** exclusive device access / H13; read-only baseline of `/vendor`, `/data`,
  `/blackbox`, `/cache`, props, hook state captured before/after.
- **G4** no `/system` write, no bootloader/env/RPMB/TA write, no `dji.system_service 0`,
  no `route_control`/`00/8f`/`51/05` bursts, no wms `0x1b` event; physical power-cycle only
  (`adb reboot` denied).
- **G5** post-test readback/behavior verification + deterministic rollback, repeated
  stock-boot verification.

### P0 — Offline/read-only corrections (no device; do first)

1. **Fix/review `arm_upgrade_test.py` foreign-trigger read path** and document exact
   `upgrade_info`/block format; verify `libupgrade_common` tag parser/`UP_INFO_BLK` naming
   against decomp (already confirmed). Fix `n3_rescue.py rearm` `\;` bug or mark it
   unusable in favor of `perma_root_fast.py`; fix/avoid `safe_restore.py` G5/G9 defects
   before any restore; do not rely on `need_set_upcenter_unsigned_package_name` as a live
   parser key (use `upcenter_unsign_name`).
2. **Correct the repo claims** in downstream notes/README when editing is allowed:
   `/data`-hosted `LD_PRELOAD` for `dji_services` is policy-contradicted; `gps.default.so`
   loader edge exists (`libduml_hal.so` `0x3361b`); rc setprop is init-credential policy
   checked, not a blanket SELinux bypass; `sys_perf` live/static conflict and `n3_rescue`
   rearm bug; `dji_upgrade` `/cache/ota.zip` no auto-pickup.
3. **Offline test design review:** validate Stage A rc syntax/import semantics and adbd
   static path; prepare stock-restore manifests/hashes; write exact runbook checklists
   with rollback-first steps.

### P1 — Read-only live preflight (allowed now; simple adb reads only)

- Record current baseline: `id`, `getprop` (`ro.boot.init_rc`, `ro.boot.secure_debug`,
  `ro.build.version.incremental`, `ro.boot.slot_suffix`, `dji.*_service`, `sys.usb.*`,
  `service.adb.*`), `mount`, `/vendor/default.prop` sha256, `/vendor` listing, `/data/dji`,
  `/blackbox/system/sys_perf/*`, `/cache/upgrade_test` (expect EACCES), `/proc/cmdline`,
  `unrd` state (via permitted lane) and confirm no foreign trigger/hook by a readable lane
  when approved. **Do not run `vendor_push.py --probe` if its RCE `id` injection counts as
  an RCE `system()` command until that gate is approved** (our baseline used simple adb
  reads only).

### P2 — `upgrade_test` marker-only arming (lowest-risk persistence test; G0–G5)

- **Preconditions:** H4-lite/H13 authorization; fresh verified backup; read existing
  `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` through dji_services→`/data`→pull (or
  fixed guard) to exclude foreign trigger; `19/31` RCE alive on 0900; `/cache` free space;
  marker payload only (no SELinux/UI changes); physical power-cycle capability.
- **Commands:** fix/use `tools/rescue/arm_upgrade_test.py --probe`, then
  `--arm --backup-manifest <manifest.json> --yes` (stages 3 files via dji_services);
  `sync`; physical power-cycle; read `persist.log`, kmsg `try to reload the upgrade test`
  and `load cmd`, verify executing domain and re-arm; then disarm by deleting the three
  files via dji_services, `sync`, power-cycle, verify stock/absent.
- **Success:** marker executes once per boot ~9 s, re-arms for next boot; rollback leaves
  no files. **Failure:** no execution/denied cache write → record AVC, stop, clean up.

### P3 — `sys_perf` 4-dir re-arm controlled cold-boot test (G0–G5)

- **Preconditions:** fresh backup; H4-lite/H13; fix/avoid `n3_rescue.py rearm`; clean
  stray `log.tar.gz` files in `/blackbox/system/sys_perf/{0..3}`; use
  `perma_root_fast.py` (dry-run then `--yes`) to install `/data/dji/boot-adb.sh`,
  `usb_adb.sh` and exactly 4 literal-semicolon hook files per dir; keep
  `perma_off` absent; note conflict with `sub2` static analysis — the test resolves it.
- **Success:** after physical cold boot, `/data/dji/perma.log` new boot, `sys.usb.state`
  includes adb, `adb shell id` root `su:s0`, hooks re-armed; then arm `perma_off`/remove
  hooks for rollback and verify stock. **Failure:** no root/hook misfire → restore stock
  config files via backup; do not proceed to fw-1000/OTA rehearsal.

### P4 — `ctl.loadrc` init-domain `setprop` + TCP adb root runtime test (G0–G5)

- **Preconditions:** H4 authorization for flat `/vendor` test rc write; fresh backup; no
  `default.prop` change; `ctl.loadrc` lane available (external live); test on a clean
  stock boot or with controlled adbd stop/start; RNDIS host route `192.168.60.1/24` →
  `192.168.60.2`.
- **Commands:** push `/vendor/odji_adb_test.rc` (two-domain; 0644; verify md5; remount ro);
  `setprop ctl.loadrc /vendor/odji_adb_test.rc`; `setprop dji.odji.adbroot 1` (or trigger
  from dji_services); verify `getprop service.adb.root=1`,
  `service.adb.tcp.port=5555`, `init.svc.adbd=running`, `adb connect 192.168.60.2:5555`
  → `id` uid=0 `u:r:su:s0`; delete flat rc, restore adbd/stock, power-cycle.
- **Success:** TCP root ADB appears from an init rc action with no `default.prop` edit;
  failure → inspect `InitPropertySet`/AVC/kmsg, stop.

### P5 — Full `ro.boot.init_rc` cold-boot TCP adb root proof (G0–G5; only after P4 passes)

- **Preconditions:** P4 success; H4 boot-critical authorization; fresh backup; stock
  vendor kit; run `tg_early_install.py` staged flow (flat files first, verify hashes,
  default.prop last; `--carrier kmsg` preferred); extend hook rc with the
  `ro.persistent_properties.ready=true` action (or tested later trigger); keep stock
  restore path rehearsed; physical power-cycle only.
- **Success:** kmsg parses hook rc; `getprop service.adb.root=1`, `port=5555`; `adb
  connect 192.168.60.2:5555` gives root `u:r:su:s0` with no host trigger; then restore
  stock `default.prop` first (`fd8116…`), remove flats, remount ro, power-cycle, verify
  stock twice. **Failure/boot loop:** physical recovery only; restore stock vendor kit
  path (raw restore untested); stop.

### P6 — First `/vendor` RW mod test (`mod_sounds.so`; G0–G5)

- **Preconditions:** H4 authorization; fresh backup + stock vendor kit; build/host test
  `mods/build/mod_sounds.so`; `vendor_push.py --probe` (gated RCE id) confirms root/vendor
  ro/RCE; destination `/vendor/mod_sounds.so` absent; do not touch stock files; keep
  `/vendor` rw window short and always remount ro.
- **Steps:** `--push mods/build/mod_sounds.so /vendor/mod_sounds.so --yes
  --i-own-this-device`; write `/data/local/tmp/odji/{mods.enabled,preload.list,sounds.mode=ui}`;
  reset state; remove `DISABLED`; relaunch `dji_glasses` with proven LD_PRELOAD harness;
  verify `loader.log` `mod loaded`, navigation silent, warning audible; rollback
  `touch DISABLED` + stock UI; manual two-domain rm of `/vendor/mod_sounds.so`; remount
  ro; power-cycle; verify stock vendor hash/list.
- **Do not** put `display-hook` in `preload.list` without marker; do not use
  `menu-inject`/`sdr-view` in the same session (higher-risk fw-specific/overlay paths).

### P7 — Optional harder hook alternatives (only if P5 is ruled out; G0–G5)

- `coredump_monitor` `ro.dji.build.version` injection (requires default.prop edit +
  `/blackbox` core + `/data` script; shell domain; static only).
- `gps.default.so` loader carrier (stock vendor ELF patch + flat `/vendor/b.so`; external
  cold-start reports, local live unverified; high boot-critical risk).
- Neither is a first choice; both require H4 boot-critical gates, full backup and stock
  restore verification first.

### P8 — Parked / never without new evidence and separate approval

- `/cache/ota.zip` unsigned-package upgrade or any recovery/BCB trigger (H1/H2/H4).
- `0x54/0x30` `md_upgrade.zip` planting or `odji_patch_bl` `dji_sys` text patch/check via
  RCE (H4/H5; ptrace policy negative; T10 mapping pending).
- `agent_internal_script_upgrade` `/data/upgrade/temp.zip` (no transport).
- `dji.upgrade_service` 0/1 toggles (state-changing), `dji.system_service 0` (H7),
  `route_control`/`00/8f`/`51/05` bursts (H5), wms factory event `0x1b` (H6), any
  RPMB/anti-rollback/license/OTP/efuse/TA write (H1/H2/H3/H8/H9/H10/H11), any `/system`
  or boot-partition write (H4), any RF TX (H12 — receive-only in this worktree).

---

## 6. Open questions / evidence gaps

- **Current foreign trigger state:** `/cache/upgrade_test` is EACCES from `su` on live N3;
  cannot exclude a foreign saved command without a `dji_services` read lane (RCE/system is
  gated). `arm_upgrade_test.py`'s RCE-based guard is broken for reading stdout.
- **T10 event-sink report:** not present in the searched worktrees/archives at write time;
  re-check when available; current `0x54/0x30` blockers are from `n3-permaroot-hunt.md` §7
  and `n3-duss-event-self-helper.md`.
- **`sys_perf` cold-boot conflict:** recorded live all-4-dir success 12-08/11/12 vs `sub2`
  static analysis (active dir cleared, first scan ~68.6 s); current unit unarmed; needs
  controlled retest.
- **`adbd` cold-boot behavior under init-action:** static decomp shows TCP listener can
  start without `/dev/usb-ffs/adb/ep0`; exact ordering with `load_persist_props`/`init_usb1`
  and root-privilege handling has not been live-tested.
- **`ctl.loadrc` semantics:** external live projects use it; local static RE of the init
  property handler/parse path not completed in this task; check synchronous parse and
  domain behavior before relying on it.
- **Recovery gates:** `safe_restore` G5/G9 defects, `n3_rescue.py` rearm bug, slot switch/
  recovery/boot0-1 restore untested, raw active-vendor restore untested; any P2–P8 approval
  must account for these.
- **Coredump/gps carriers:** only static/external evidence; exact N3 timing and boot
  impact unmeasured.
- **TA/DUSS state-changing paths:** static/preserved-live; no normal-world persistence
  found; `dji_amt` `0x36` OTP/lock subcmds and TA write commands remain sensitive and
  unprobed.
