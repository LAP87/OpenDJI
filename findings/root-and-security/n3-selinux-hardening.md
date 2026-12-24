# `n3_selinux` hardening and Phase 2.2 live validation

Host-side hardening, offline verification and live validation of the runtime
SELinux permissive tool (`tools/root/n3_selinux.py`, `n3_selinux_mod.c`,
`n3_selinux_dmslice.c`) following the [PR #92 review follow-ups](runtime-permissive-surface.md#7-pr-92-code-review-follow-ups-static-code-check).

| Field | Value |
|---|---|
| Devices / builds | Target N3 `e3t_zv300`, fw `01.00.0900`, build `29024`; header/config cross-checks on N3 `1000` and G3 `1400`/`1600` `kheaders.ko` |
| Date | 2026-12-22 |
| Method | **STATIC/REPLAY** host-side source review, header extraction, AArch64 freestanding compile, ELF inspection and unit tests (mocked shell/socket/device boundaries); `qemu-arm`/strings inspection of the extracted N3 busybox binary; **LIVE** Phase 2.2 validation on stock N3 `0900`/29024 Enforcing `dji_services` (2026-12-22, after removing the persistent SD-OS autoboot; §6.2) and an earlier partial SD-OS permissive `su:s0` smoke test (§6.1). `/system` was not written and existing active-slot contents were not overwritten; `enable` adds a flat `/vendor/n3_selinux_dmslice` helper and writes the inactive vendor slot's free slice, both cleaned by `restore`. |
| Limitations | The full hardened flow and ext4 `module_load` are live on stock N3 `0900` Enforcing; stock G3 `1600` and slot-2 G3 `1400` Enforcing carrier audits on 2026-12-23/24 validated `dmslice` mapping, probe/one-shot module loads and the target `ab38460`/`ab32055` runtime-permissive toggle/LSM-wall comparisons ([Phase 6 §7](phase6-offline-targets.md), [§9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24), [§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)); the spare-microSD Linux-FS partition/direct mount, `panic` carrier and vold/USB `attach_pc` remain untested/open, and G3 `1500`/`35808` has no public firmware artifact (only an `ODJI-sd-builder` metadata profile, no firmware included). The 4 MiB slice write and temporary `/vendor` helper persist until `restore`; the live sessions ended with both cleaned and verified. Android NDK `aarch64-linux-android28-clang` was not installed in the earlier hardening session; host-clang built the modules and a Zig `aarch64-linux-musl` wrapper built static dmslice (the 2026-12-24 G3 sessions built only dmslice with NDK r27c dynamic PIE because NDK r27c `-static` aborts on Android 9 with underaligned TLS; modules were host-clang). TCP 4444 remains an unauthenticated all-interface root listener while the tool runs because the target busybox `nc` lacks `-s` (see §4); it was verified closed after each live command. Live one-shot module loads leave taint `4097` until reboot. |
| Sources | `tools/root/n3_selinux_mod.c`, `tools/root/n3_selinux_build.sh`, `tools/root/n3_selinux_dmslice.c`, `tools/root/n3_selinux_dmslice_lib.h`, `tools/root/n3_selinux.py`, `tools/root/vendor_push.py`; tests under `tools/root/tests/`; four archived `kheaders.ko` files; extracted N3 `0900` `root/xbin/busybox` (`2,033,320` B, SHA-256 `24c3ee12a59ce8688791accd51c6b745b14b86f3f7668a52e2f5a13c5e2af45d`). |

Evidence labels follow [Reading the evidence](../README.md#reading-the-evidence).
All results below are **STATIC/REPLAY** host evidence unless marked otherwise.

## 1. Summary

| Area | Change | Verification |
|---|---|---|
| `n3_selinux_mod.c` credential cleanup | Replaced the one-shot `struct cred` leak with `n3_put_cred()`: inline usage decrement on offset 0, then `__put_cred()` only when usage reaches zero; `put_cred` is never declared/called | Real-header layout probe across four `kheaders.ko` targets; AArch64 compile has inline `ldaxr`/`stlxr` + `dmb` and exactly the intended undefined exports; host mock-kernel tests cover all paths |
| `n3_selinux_mod.c` error checks | `prepare_kernel_cred` failure returns `-ENOMEM`; `filp_open` decodes `PTR_ERR`; `kernel_write` errors/short writes checked; `filp_close` errors checked; `revert_creds` + `n3_put_cred` always run; success still returns `-ECANCELED` | Host mock-kernel tests for success, open/write/close errors, short write, positive close, missing cred, refcount decrement |
| `n3_selinux_dmslice.c` mount guard | `/proc/self/mountinfo` parsed strictly and compared by `st_rdev` major:minor; unreadable/malformed tables refuse the map (fail closed) | 175 C checks (gcc/clang, UBSan/ASan) include aliases, mismatch, malformed/truncated lines, unreadable mount table |
| `n3_selinux_dmslice.c` alignment/parsing | `_Alignas(struct dm_ioctl)` buffer + static layout assertions; strict decimal/hex `strtoull` replacement with overflow/trailing/sign rejection; `BLKGETSIZE64` range check; bounded target params/layout validation; dm name validation | 175 C checks + `-Wcast-align`/`-Wpedantic` host compile |
| `n3_selinux.py` slot/install checks | Strict `vendor_slot_inactive()` (two distinct absolute targets, one exact `/vendor` mount, denied/stderr/ambiguous/missing rejected); `dmslice_is_installed()` uses exact `test -f -a -x` | 64 Python unit tests |
| `n3_selinux.py` remote shell/remount | `services_shell_run()` sends `exec 2>&1` first so remote stderr is returned; `mount_vendor_ro()` checks return code/stderr and verifies `ro` from mount info, warning on failure/rw/unverifiable state | Mocked shell/socket tests for stderr, timeout, warnings and cleanup |
| `n3_selinux.py` disable/restore | `cmd_disable()` checks host-built image SHA-256 in addition to ext4 label; `cmd_restore()` always inspects/zeroes its own slice, refuses foreign data without writing the slice and cleans the staged image; when dmslice is absent it temporarily installs the host-built helper from `--build` inside the guarded block, removes it in `finally` even on install/read/foreign failures, reports `dmslice is not installed`, and preserves the original error if cleanup also fails | Unit tests for present/absent/foreign/SHA-mismatch, temp-install failure, cleanup failure/error preservation and deletion verification; live stock Enforcing flow and simulated partial-cleanup recovery (§6.2) |
| `vendor_push.py` RCE payload | `rce_cmd()` encodes first and rejects client commands over 254 bytes (including `foo;`) instead of wrapping the one-byte length field; the flat `/vendor` push script was shortened to 200 bytes (204 with the prefix) while md5 verification and staging cleanup stay over adb | Boundary/multibyte unit tests; live two-domain dmslice install in §6.2 |
| TCP 4444 | Busybox `nc` v1.26.2 lacks `-s <bind-address>`, so the listener remains all-interface and is documented as residual exposure; stop now uses `pkill -9 -f 'nc -ll -p 4444'; exit` with RCE fallback | Offline busybox help/strings; unit tests for stop/fallback; live host TCP connect refused after each command |
| CI | `tools/root/tests/test_n3_selinux*.py` (host, dmslice C wrapper, module build/ELF/behavior) wired into `.github/workflows/test.yml` | Locally 83 tests discovered, 82 OK with 1 optional kheaders test skipped by default; 17/17 module tests (83/83 total) with all four real `kheaders.ko` set |

## 2. Module credential layout and cleanup

Direct extraction from the four target `kheaders.ko` archives shows the same
`include/linux/cred.h` (SHA-256 `69a321fd17bb63134516ec414825b230f3b12307aa00b23da5e1252e675d01e1`)
on N3 `0900`/`1000` and G3 `1400`/`1600`:

- `put_cred()` is `static inline` and does `validate_creds(cred)`,
  `atomic_dec_and_test(&cred->usage)`, then `__put_cred(cred)`.
- `atomic_t` is `struct { int counter; }`; `CONFIG_DEBUG_CREDENTIALS`,
  `CONFIG_GCC_PLUGIN_RANDSTRUCT` and `RANDSTRUCT_PLUGIN` are absent on all four
  builds, so `__randomize_layout` does not reorder `struct cred`.
- Real-header clang layout probe on all four targets: `sizeof(struct cred) == 168`,
  align 8, `offsetof(struct cred, usage) == 0`, `sizeof(usage) == 4`,
  `offsetof(atomic_t, counter) == 0`. The probe's only undefined symbol is
  `__put_cred`.
- N3 `0900` production export matrix: `__put_cred`, `prepare_kernel_cred`,
  `override_creds`, `revert_creds`, `filp_open`, `filp_close` and `kernel_write`
  are all non-GPL `__ksymtab` exports; `put_cred` is not exported. `__put_cred`
  has no namespace and `kernel_write` uses the VFS import namespace
  ([kernel export matrix](kernel-export-matrix.md)).

`n3_selinux_mod.c` now calls `__put_cred` only after an inline
`__atomic_fetch_sub` (and full barrier) makes the old usage value `1`; it uses
`-mno-outline-atomics` in `n3_selinux_build.sh` so no outline-atomic helpers are
referenced. `n3_init()` returns `-ECANCELED` after a successful one-byte write
(preserving insmod's expected `"Operation canceled"`), and returns the actual
negative error for credential allocation, `filp_open`, `kernel_write`, short
write or `filp_close` failures. Cleanup (`revert_creds` + `n3_put_cred`) runs on
every path after `override_creds`.

## 3. `dmslice` hardening

`n3_selinux_dmslice.c` includes pure helpers from
[`n3_selinux_dmslice_lib.h`](../../tools/root/n3_selinux_dmslice_lib.h) so the
same logic is host-testable without device-mapper headers:

- Mount guard reads `/proc/self/mountinfo`; each line's field 3
  `major:minor` is parsed strictly and compared with `st_rdev` of the target
  block device. Unreadable, empty, truncated, malformed or control-byte lines
  return an error and the map is refused. Path-string comparison is gone, so
  bind mounts and symlink aliases are detected by device identity.
- Buffer is `static _Alignas(struct dm_ioctl) unsigned char buf[BUFSZ]` with
  static assertions for `dm_ioctl`/`dm_target_spec` alignment, header/target
  fit and target type size.
- Sector parsing accepts only nonempty decimal digits or `0x`/`0X` hex without
  signs/whitespace/trailing garbage and rejects overflow; zero length,
  `start + len` overflow and ranges beyond `BLKGETSIZE64 / 512` are rejected.
  Opening the raw block device or querying `BLKGETSIZE64` failure is fatal (fail
  closed).
- dm names are validated (nonempty, fits `DM_NAME_LEN`, no `/`, whitespace or
  control characters); target parameters use bounded formatting; layout
  validation checks `data_start`/`data_size`/`next` before `DM_TABLE_LOAD`.

Verification: `test_n3_selinux_dmslice.c` reports `ok: 175 checks` under gcc and
clang, including UBSan/ASan and `-Wcast-align`/`-Wpedantic` builds;
`test_n3_selinux_dmslice.py` adds 2 host unittest cases (compile/run wrapper and
host compile of `n3_selinux_dmslice.c`). Android NDK clang was unavailable, so
the static Android binary build itself was not executed offline.

## 4. Python tool hardening and residual TCP 4444 exposure

- `vendor_slot_inactive()` now fails closed on `/proc/mounts` exceptions,
  nonzero return codes, stderr, empty/malformed tables, missing/duplicate slot
  links, same targets, ambiguous or missing `/vendor` mounts, and non-exact
  alias sources (for example `/dev/block/by-name/vendor`).
- `dmslice_is_installed()` uses `test -f <path> -a -x <path>` and treats any
  nonzero/error/exception as absent; it no longer matches an `ls` substring.
- `services_shell_run()` prepends `exec 2>&1` so remote command stderr is
  returned over the socket; socket close/timeout behavior is preserved.
- `mount_vendor_ro()` checks the remount return/stderr, verifies `/vendor`
  options via `/proc/mounts` (fallback `mount` output) and prints explicit
  `WARNING:` lines when remounting fails, `/vendor` stays `rw`, or mount info
  cannot be read; cleanup never raises from this check.
- `cmd_disable()` requires both the `n3_selinux` label and the host-built image
  SHA-256 before loading the enforcing module.
- `cmd_restore()` always inspects the inactive vendor slice: it zeroes and
  verifies its own label, refuses foreign data without writing the slice,
  removes `IMAGE_STAGE`, and always removes dmslice in a `finally` cleanup
  (also after install, read or foreign-data failures) so a failed run cannot
  leave the helper behind. The cleanup runs every step independently; it
  preserves the original slice error (printing a warning if cleanup also
  fails) and raises only if a successful restore's cleanup fails. If dmslice is
  already absent, `restore` requires the host-built `n3_selinux_dmslice` from
  `--build`, temporarily installs it through the two-domain push inside the
  guarded block to map and inspect the slice, then removes it again and reports
  `dmslice is not installed`; a missing host helper still removes the staged
  image before failing.
- `vendor_push.rce_cmd()` encodes the client command first and rejects it when
  it exceeds 254 bytes (including the `foo;` prefix); `push()` uses a shortened
  200-byte script (204 with prefix) for dmslice and keeps md5
  verification/staging cleanup on the adb path.
- `services_shell_stop()` sends `pkill -9 -f 'nc -ll -p 4444'; exit` and falls
  back to the blackbox RCE path if TCP or `pkill` fails.

**TCP 4444:** offline inspection of the extracted N3 `0900`
`root/xbin/busybox` (BusyBox v1.26.2, SHA-256 above) shows
`nc [-iN] [-wN] [-l] [-p PORT] [-f FILE|IPADDR PORT] [-e PROG]` with no
`-s <bind-address>` option. The code therefore keeps the existing listener and
documents the unauthenticated uid-0 all-interface exposure until reboot if the
host crashes mid-run. A toybox `netcat` `-s` option exists in the extracted
image but switching transports is untested and not claimed. Treat TCP 4444 as
an open root listener and stop it explicitly.

## 5. Verification and remaining live checks

- `python3 -m unittest discover -s tools/root/tests -p 'test_n3_selinux*.py' -v`:
  **83 tests discovered, 82 OK (1 optional kheaders test skipped)**; with all
  four `OPENDJI_KHEADERS_*` variables set, the 17 module tests include all four
  real `cred.h`/layout checks and **83/83 pass**.
- `tools/root/tests/test_n3_selinux.py`: **64 tests OK** (host unit tests);
  dmslice wrapper: **2 tests OK**; module tests: **17 discovered (16 OK + 1
  optional kheaders test skipped by default; 17/17 with real headers)**.
- `tools/root/n3_selinux_build.sh` end-to-end packaging was exercised with host
  clang and a Zig 0.15.2 `aarch64-linux-musl` `CC_DEVICE` wrapper: static
  dmslice 42,584 B, both ARM64 `.ko` files 3,504 B each with N3 `0900`
  vermagic, correct `__this_module` layout/relocations and exactly the seven
  intended non-GPL undefined symbols (`__put_cred` on zero refcount, not
  `put_cred`), and a 4,194,304 B ext4 image labelled `n3_selinux` with
  `security.selinux=u:object_r:system_file:s0` on both modules.
- Existing offline suites (mods/tests, apps, tools/kernel, tools/duml,
  tools/pigeon, mods/host, sdr) were run during the agent verification and
  passed.

Live checks completed on stock N3 `0900`/29024 Enforcing (2026-12-22): full
`status`/`enable`/`disable`/`restore`, `dmslice` mountinfo/`BLKGETSIZE64` and
mounted-device refusal as `dji_services`, one-shot ext4-image `module_load`,
resident GPL v2 no-op module load/unload from the labelled ext4 carrier, and
negative `module_load` tests from tmpfs and `/data/local/odji` (§6.2).

Remaining live checks: dedicated 4 MiB Linux-FS partition on a spare microSD
(direct mount and vold behavior), `panic` carrier, vold/USB `attach_pc` and the
passive kprobe module/N3 extended surface (G3 `1500`/`35808` has no public
artifact; metadata profile only);
G3 `1600`/`1400` Enforcing probe/toggle module loads (2026-12-23/24,
[Phase 6 §7](phase6-offline-targets.md)), the G3 `1600`/`1400`
runtime-permissive toggles and Enforcing/Permissive LSM-wall comparisons
including capability/proc/dmesg/iomem/kallsyms/ptrace/backed-up block write
(2026-12-24, [Phase 6 §9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
[§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24))
are completed live. TCP 4444 exposure cannot be bound to USB with the stock
busybox `nc`; stop and verify closure after every run.

## 6. Phase 2.2 live validation

### 6.1 Earlier partial smoke on N3 SD-card OS (permissive)

**Device / build:** N3 `e3t_zv300`, `ZV300 01.00.0900`, build `29024`, kernel
`5.4.123-rt59-g9f5c230d0af7-ab29024`. The unit was booted in the SD-card OS
(`androidboot.init_rc=/sdsvc.x`, `androidboot.selinux=permissive`, only
`mmcblk0` from `f9304000.dwsd0`, `/vendor` on `mmcblk0p4`; `getenforce` =
`Permissive`). A reboot returned to the same SD-card OS rather than stock; no
attempt was made to alter the active custom/Raven vendor setup or hidden
internal eMMC. No spare microSD/card reader was attached.

**Evidence (LIVE, scoped to the SD-OS permissive context):**

- `tools/kernel/build_kernel_module.py` built the minimal GPL v2 no-op
  `opendji_probe.ko` from N3 `0900` `kheaders.ko` (3,504 B, vermagic
  `...-ab29024`, zero undefined symbols).
- `adb push` to `/tmp/opendji_probe.ko` (tmpfs) then `insmod` returned `rc=0`;
  `/sys/module/opendji_probe` existed and `/proc/modules` showed
  `opendji_probe 16384 0 - Live ... (O)`. `rmmod opendji_probe` returned
  `rc=0` and `/sys/module/opendji_probe` and the `/proc/modules` entry
  disappeared. Taint stayed `4096` (out-of-tree). No crash.
- The hardened one-shot `n3_selinux_permissive.ko` was compiled with the Phase
  2.1 freestanding flags and N3 `0900` vermagic (3,504 B; undefined symbols
  exactly the seven intended non-GPL exports, including `__put_cred`, not
  `put_cred`). `insmod /tmp/n3_selinux_permissive.ko` printed `Operation
  Canceled` and returned `rc=1` as designed; no `n3_selinux` module stayed in
  `/proc/modules`; `/sys/fs/selinux/enforce` remained `0` (`Permissive`); no
  crash. Taint became `4097` (out-of-tree + proprietary MIT license).
- The hardened `n3_selinux_dmslice` was built as a static
  `aarch64-linux-musl` binary with Zig 0.15.2 (42,584 B; NDK unavailable) and
  pushed to `/tmp`. On a mounted partition (`/dev/block/mmcblk0p2`, 0+8192
  sectors) it printed `/dev/block/mmcblk0p2 is mounted, refusing` and returned
  `rc=1`; zero length and an out-of-range 131072+1 slice were rejected `rc=2`;
  a valid read-only map of an unmounted 4 MiB slice of `/dev/block/mmcblk0p1`
  (`0+8192` sectors) printed `dev 254:0 ro` with `rc=0`, and `remove` returned
  `rc=0` (second remove failed as expected with `No such device or address`).
  The dm node disappeared, the binary was removed from `/tmp`, and no writes to
  the mapped slice were made. `dmesg` showed permissive=1 AVC denials for
  `su:s0` on `/tmp` exec/map and `/dev/device-mapper`, confirming the test was
  not an Enforcing `dji_services` validation.

**Not tested in this partial smoke (superseded for stock Enforcing by §6.2):**
stock Enforcing `dji_services` ext4-image `module_load`, direct ext4-image
carrier under Enforcing, dedicated Linux-FS-GPT partition on a spare microSD,
`panic` carrier (eMMC hidden in SD OS), `vold`/`usb attach_pc`, and the full
hardened `n3_selinux.py` flow. TCP 4444 was not started in this smoke test.

### 6.2 Stock N3 `0900` Enforcing validation (2026-12-22)

This run used the same N3 `e3t_zv300` (`01.00.0900`/29024, kernel
`5.4.123-rt59-g9f5c230d0af7-ab29024`) booted from stock internal eMMC:
`androidboot.selinux=enforcing`, empty `ro.boot.init_rc`, root ADB
`uid=0 u:r:su:s0`, active `/vendor` on `/dev/block/mmcblk0p16` (`vendor_2`)
mounted `ro`, inactive vendor slot `/dev/block/by-name/vendor` ->
`/dev/block/mmcblk0p15`, and `dji_services` reachable through the `19/31`
blackbox RCE. A verified 26-target `safe_restore` backup was present
(`verify --complete` all targets present); the inactive vendor slot's 4 MiB
slice at 124 MiB was all-zero in the backup (SHA-256
`bb9f8df61474d25e71fa00722318cd387396ca1736605e1248821cc0de3d3af8`, start
sector 253,952, length 8,192 sectors).

**Reaching stock (autoboot removal, before Phase 2.2).** The unit had a
persistent SD-OS autoboot carrier on the stock eMMC:

- flat `/vendor/n3sd.so` (6,640 B, SHA-256
  `b3d91eec9c5dbf148cbf3cbb4645fbeb552185a6c8470ad125d5782a85377a84`),
  `/vendor/n3sd_boot.rc` (828 B,
  `d64c32616354d2cf7f5d27c5c1d57ba0c3bd97536e353002a10e5ae7b57641c0`) and
  `/vendor/n3sd_autoboot.sh` (15,164 B,
  `c424fa6b2d91ae9a063421cf4505cb9a440bdb6d6042a42ada8e0fc0910886fd`);
- `/cache/upgrade_test` saved-command trigger
  (`UP_INFO_BLK_UP_TEST_SAVED_CMD` 104 B, SHA-256
  `a90925fd6a821b7b0aacc48057f982ad71b102f99d4ba6e50e354c1df9db6379`;
  `upgrade_info` 45 B, SHA-256
  `67d7fbc9fccace1ed13ae63b099b5ef14680ad1c4d01bd52301d13f7364a27b1`).
  The trigger loaded the rc via `ctl.loadrc`; the rc service preloaded
  `n3sd.so` into `dji_glasses` and ran the script in `dji_services`, which
  re-armed the trigger and kexec'd the SD-card payload. `/vendor/default.prop`
  and `/vendor/build.prop` were already stock (`fd8116d7...`/`0a3d7e1a...`).

The hook files, cache trigger files and `/data/dji/n3sd_autoboot.log` were
copied to a host-side backup before removal. As `su` (SELinux `su:s0` cannot
read `/cache/upgrade_test`), the cache files were copied/verified through a
`dji_services` shell. The flat vendor files were removed as `dji_services`
after `su` remounted `/vendor` rw, then `/vendor` was remounted and verified
`ro`; `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` and `upgrade_info`
were truncated to zero bytes and the temp file removed via `dji_services`.
`/data/dji/n3sd_autoboot.off` was left as a kill marker. The SD card carries
`/.n3-boot/DISABLED` on N3ROOT as an additional guard. Two subsequent stock
boots came up with ADB off, empty `ro.boot.init_rc`, `/vendor` `ro` with its
14 stock top-level entries, no `n3sd*` files, and
`/data/dji/n3sd_autoboot.log` unchanged (SHA-256
`d6de46c1aefd056428351e5cf785470d78705415474ced6a71e23594247d63ed`; no new
`start ctx` lines), confirming the trigger was not re-armed and the autoboot
script did not run. `/system`, RPMB/boot partitions and raw boot/system slot
partitions were not written; active `/vendor` was modified only to remove the
autoboot hook files and later hold the temporary `n3_selinux_dmslice` helper,
ending at its stock 14-entry `ro` state.

**Host artifacts (REPLAY/STATIC host build, no NDK).** Built from the repository sources
with host clang and a Zig 0.15.2 `aarch64-linux-musl` `CC_DEVICE` wrapper:
`n3_selinux_dmslice` 42,584 B, SHA-256
`2859ad451133623a4640ba3c99c0a35b19287ca3fb89886ed0b604cee7caf2f8`;
`n3_selinux_permissive.ko` and `n3_selinux_enforcing.ko` 3,504 B each, SHA-256
`379bdee6a1655b78b30c2c9c10633bb66ec75de481cfdcb7427d1ef20b1b9fc2` and
`d8b838605e7255cfe5467722647a86a76d0cf1d6b289864b6fdf936f2e54639f`;
4,194,304 B `n3_selinux.img` (label `n3_selinux`, UUID
`965ed19c-daab-4477-a0ea-3624e45cb4eb`, SHA-256
`8f21484c6d9e5ab475ccf0022fa18b212ad52d73431989e7bbf10275c7a6791f`). Both
modules carried the N3 vermagic
`5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64`, the
seven intended non-GPL undefined symbols including `__put_cred`, and
`security.selinux=u:object_r:system_file:s0`; `e2fsck -fn` was clean. A second
4 MiB carrier image (`052c3866bb89f9412a27c58b29fd2d6cde60f396c2e35a731d509f74bf18db36`)
contained the GPL v2 no-op `opendji_probe.ko` (3,504 B, SHA-256
`5e104c52a44dba491fd221b9bd7d4cc90221a77f08b7d1f4e28cf8b1ec0f57be`, zero
undefined symbols) labelled `system_file`.

**Evidence (LIVE, stock Enforcing `dji_services`):**

- `n3_selinux.py status` baseline: `dji_services: Enforcing`,
  `adb su: Enforcing (su read denied)`, `dmslice: absent`.
- `n3_selinux.py enable --yes` installed `/vendor/n3_selinux_dmslice` through
  the two-domain push (host/device md5 `a912df799ae4f9bd53a09a2c2495f9e3`),
  wrote the 4 MiB image into `/dev/block/mmcblk0p15` at 124 MiB only after the
  all-zero slice check, mapped/mounted it `ro,noload,nodev,nosuid` as
  `dji_services`, and printed `SELinux: Permissive`. `status` then showed both
  `dji_services: Permissive` and `adb su: Permissive`, `dmslice: installed`.
  `dmesg` recorded `EXT4-fs (dm-1): mounted filesystem without journal. Opts:
  noload`, `n3_selinux_mod: module license 'MIT' taints kernel` and
  `enforcing=0 old_enforcing=1 ... res=1`; no `n3_selinux*` module remained in
  `/sys/module`, taint was `4097`, and `/vendor` was `ro`.
- `n3_selinux.py disable` printed `SELinux: Enforcing`; `status` returned
  `dji_services: Enforcing`, `adb su: Enforcing (su read denied)`,
  `dmslice: installed`; `dmesg` recorded `enforcing=1 old_enforcing=0 ...
  res=1`; no module stayed loaded and `/vendor` stayed `ro`.
- `dmslice` checks as `dji_services` under Enforcing: mapping the unmounted
  inactive-slot slice (`/dev/block/mmcblk0p15 253952 8192`, `ro`) returned
  `dev 254:1 ro` (`rc=0`) and `remove` returned `rc=0`, leaving only the stock
  `dm-0` system device; mapping mounted `/dev/block/mmcblk0p16` and the alias
  `/dev/block/by-name/vendor_2` returned `is mounted, refusing` (`rc=1`) with
  no dm device created. This exercises `/proc/self/mountinfo` `st_rdev`
  matching, `BLKGETSIZE64` and dm ioctls in the stock Enforcing domain.
- `n3_selinux.py restore` with dmslice installed printed `restored: vendor
  slice zeroed and verified, dmslice removed`, left `/vendor` `ro` and removed
  the slice image. **Bug found live:** a second `restore` with dmslice already
  absent failed with `dm-linear map failed: ... /vendor/n3_selinux_dmslice:
  not found`, because `vendor_slice_read()` needs dmslice to map the slice
  even when `restore` had removed it; the unit tests had mocked `vendor_slice_read`
  and missed this. Fixed `cmd_restore()` to require the host-built dmslice from
  `--build` only when absent, temporarily install it through the two-domain
  push inside the guarded block, inspect/zero/verify the slice, and remove it
  in `finally` (including on install/read/foreign-data errors; every cleanup
  step runs and an original slice error is not masked by a cleanup failure).
  The fix was live-tested on clean state (idempotent restore: temp helper
  installed, slice inspected as zero, helper removed, output `restored: vendor
  slice zeroed and verified, dmslice is not installed`) and on a simulated
  partial cleanup (`enable` -> `disable` -> manually removed
  `/vendor/n3_selinux_dmslice` leaving the image in the slice -> restore
  detected label `n3_selinux`, zeroed/verified the slice, removed the temporary
  helper and returned the same message); the clean restore was re-run after
  the final cleanup refactor with the same result. Final state:
  `dmslice: absent`, `/vendor` `ro` with 14 entries, stock prop hashes intact.
- Resident no-op module from the labelled ext4 carrier under Enforcing: with
  the probe-bearing image enabled and `disable` returning Enforcing,
  `dji_services` mapped/mounted the slice and `insmod
  /dev/n3_probe_mnt/opendji_probe.ko` returned `rc=0`; `/sys/module/opendji_probe`
  existed and `/proc/modules` showed `opendji_probe 16384 0 - Live ... (O)`;
  `rmmod opendji_probe` returned `rc=0` and both entries disappeared; unmount
  and dmslice `remove` returned `rc=0`. No `/system` or raw boot/system-slot
  writes (active `/vendor` only held the temporary helper during the run), no
  crash, taint remained `4097`.
- Negative `module_load` paths under Enforcing as `dji_services`: `/tmp` is
  writable by `dji_services` (a copy there got label
  `u:object_r:dji_services_tmpfs:s0`; `su` itself was denied tmpfs dir write),
  and `/data/local/odji/opendji_probe.ko` got
  `u:object_r:system_data_file:s0`. `insmod` from both paths returned
  `Permission denied` (`rc=1`), with `avc: denied { module_load }` entries
  (`permissive=0`) for `dji_services_tmpfs` and `system_data_file`; no module
  loaded. Test files were removed (the `/tmp` copy via `dji_services`).
- Every `n3_selinux.py` run stopped its TCP 4444 listener; host connection
  attempts failed after `status`, `enable`, `disable`, `restore`, and the
  manual `dji_services` checks. Final state after all live checks:
  `dji_services: Enforcing`, `adb su: Enforcing (su read denied)`,
  `dmslice: absent`, `/vendor` `ro`, no staged `/data/dji/n3_selinux.img`, no
  `/dev/n3_selinux_mnt`, no `n3_selinux*`/`opendji_probe` module; taint `4097`
  until reboot.

**Also fixed during Phase 2.2:** `vendor_push.rce_cmd()` encodes the client
command and rejects it over 254 bytes (including the `foo;` prefix) instead of
wrapping the one-byte length field; the flat `/vendor` push script was
shortened from 283 bytes (287 with prefix; it had worked live but exceeded the
documented protocol limit) to 200 bytes (204 with prefix), with md5
verification and staging cleanup remaining on the adb path. The shortened push
was live-verified by the fixed restore's temporary dmslice install.

**Not tested / remaining at this Phase 2.2 step:** spare microSD dedicated
Linux-FS-GPT partition and its direct-mount/vold behavior (no spare card/reader
attached), `panic` partition carrier (not exercised; `restore`/backup gates
remain), vold/USB `attach_pc` and passive kprobe/resident functional module;
G3 `1500`/`35808` has no public artifact (metadata profile only). The earlier
2026-12-22 Phase 2.2 session did not test
`su` raw block writes or `su` capabilities under the PR #92 toggle; those and
the G3 `1600`/`1400` runtime toggles and LSM-wall comparisons were subsequently
covered on G3 `1600`/`1400` 2026-12-24 ([Phase 6
§9](phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
[§10](phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)),
after the G3 `1600` Enforcing probe module load on 2026-12-23 ([Phase 6
§7](phase6-offline-targets.md)).
