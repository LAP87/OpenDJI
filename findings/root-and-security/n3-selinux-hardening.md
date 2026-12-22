# `n3_selinux` Phase 2.1 hardening

Host-side hardening and offline verification of the runtime SELinux permissive
tool (`tools/root/n3_selinux.py`, `n3_selinux_mod.c`, `n3_selinux_dmslice.c`)
following the [PR #92 review follow-ups](runtime-permissive-surface.md#7-pr-92-code-review-follow-ups-static-code-check).

| Field | Value |
|---|---|
| Devices / builds | Target N3 `e3t_zv300`, fw `01.00.0900`, build `29024`; header/config cross-checks on N3 `1000` and G3 `1400`/`1600` `kheaders.ko` |
| Date | 2026-12-22 |
| Method | **STATIC/REPLAY** host-side source review, header extraction, AArch64 freestanding compile, ELF inspection and unit tests (mocked shell/socket/device boundaries); `qemu-arm`/strings inspection of the extracted N3 busybox binary; **LIVE** smoke test on one N3 `0900`/29024 currently booted in the SD-card OS (see §6). No `/system`, partition, vendor or eMMC writes were made. |
| Limitations | The live smoke test ran in the SD-card OS's permissive `su:s0` context, not stock Enforcing `dji_services`; no ext4-image module load, `vendor_slot_inactive`/`dmslice_is_installed` live check, spare-SD Linux-FS partition, panic carrier, vold/USB attach_pc or Enforcing AVC test was performed. The unit rebooted back into the SD-card OS (active custom/raven vendor setup; eMMC hidden), so stock `0900` was not reachable without changing concurrent work. Android NDK `aarch64-linux-android28-clang` was not installed; dmslice host compile and a Zig `aarch64-linux-musl` static build were used instead. TCP 4444 remains an unauthenticated all-interface root listener while the tool runs because the target busybox `nc` lacks `-s` (see §4). |
| Sources | `tools/root/n3_selinux_mod.c`, `tools/root/n3_selinux_build.sh`, `tools/root/n3_selinux_dmslice.c`, `tools/root/n3_selinux_dmslice_lib.h`, `tools/root/n3_selinux.py`; tests under `tools/root/tests/`; four archived `kheaders.ko` files; extracted N3 `0900` `root/xbin/busybox` (`2,033,320` B, SHA-256 `24c3ee12a59ce8688791accd51c6b745b14b86f3f7668a52e2f5a13c5e2af45d`). |

Evidence labels follow [Reading the evidence](../README.md#reading-the-evidence).
All results below are **STATIC/REPLAY** host evidence unless marked otherwise.

## 1. Summary

| Area | Change | Verification |
|---|---|---|
| `n3_selinux_mod.c` credential cleanup | Replaced the one-shot `struct cred` leak with `n3_put_cred()`: inline usage decrement on offset 0, then `__put_cred()` only when usage reaches zero; `put_cred` is never declared/called | Real-header layout probe across four `kheaders.ko` targets; AArch64 compile has inline `ldaxr`/`stlxr` + `dmb` and exactly the intended undefined exports; host mock-kernel tests cover all paths |
| `n3_selinux_mod.c` error checks | `prepare_kernel_cred` failure returns `-ENOMEM`; `filp_open` decodes `PTR_ERR`; `kernel_write` errors/short writes checked; `filp_close` errors checked; `revert_creds` + `n3_put_cred` always run; success still returns `-ECANCELED` | Host mock-kernel tests for success, open/write/close errors, short write, positive close, missing cred, refcount decrement |
| `n3_selinux_dmslice.c` mount guard | `/proc/self/mountinfo` parsed strictly and compared by `st_rdev` major:minor; unreadable/malformed tables refuse the map (fail closed) | 175 C checks (gcc/clang, UBSan/ASan) include aliases, mismatch, malformed/truncated lines, unreadable mount table |
| `n3_selinux_dmslice.c` alignment/parsing | `_Alignas(struct dm_ioctl)` buffer + static layout assertions; strict decimal/hex `strtoull` replacement with overflow/trailing/sign rejection; `BLKGETSIZE64` range check; bounded target params/layout validation; dm name validation | 175 C checks + `-Wcast-align`/`-Wpedantic` host compile |
| `n3_selinux.py` slot/install checks | Strict `vendor_slot_inactive()` (two distinct absolute targets, one exact `/vendor` mount, denied/stderr/ambiguous/missing rejected); `dmslice_is_installed()` uses exact `test -f -a -x` | 56 Python unit tests |
| `n3_selinux.py` remote shell/remount | `services_shell_run()` sends `exec 2>&1` first so remote stderr is returned; `mount_vendor_ro()` checks return code/stderr and verifies `ro` from mount info, warning on failure/rw/unverifiable state | Mocked shell/socket tests for stderr, timeout, warnings and cleanup |
| `n3_selinux.py` disable/restore | `cmd_disable()` checks host-built image SHA-256 in addition to ext4 label; `cmd_restore()` no longer returns early when dmslice is absent — it still inspects/zeroes its own slice, refuses foreign data, removes the staged image and deletes dmslice only if installed | Unit tests for all present/absent/foreign/SHA-mismatch cases |
| TCP 4444 | Busybox `nc` v1.26.2 lacks `-s <bind-address>`, so the listener remains all-interface and is documented as residual exposure; stop now uses `pkill -9 -f 'nc -ll -p 4444'; exit` with RCE fallback | Offline busybox help/strings; unit tests for stop/fallback |
| CI | `tools/root/tests/test_n3_selinux*.py` (host, dmslice C wrapper, module build/ELF/behavior) wired into `.github/workflows/test.yml` | Locally 75 tests, 1 optional kheaders test skipped by default; 17/17 module tests with all four real `kheaders.ko` set |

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
  verifies its own label even when dmslice is already absent, refuses foreign
  data without writes, removes `IMAGE_STAGE`, and only remounts `/vendor` rw /
  deletes dmslice when dmslice is installed.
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
  **75 tests OK (1 optional kheaders test skipped)**; with all four
  `OPENDJI_KHEADERS_*` variables set, the 17 module tests include all four real
  `cred.h`/layout checks and pass.
- `python3 -m unittest discover -s tools/root/tests -p 'test_n3_selinux.py' -v`:
  **56 tests OK** (host unit tests); dmslice wrapper: **2 tests OK**; module
  tests: **17 tests OK** (1 skipped by default).
- `tools/root/n3_selinux_build.sh` end-to-end packaging was exercised with a
  host-clang `CC_DEVICE` wrapper for the static dmslice path; both ARM64 `.ko`
  files (3,504 B each) carried N3 `0900` vermagic, the correct `__this_module`
  layout/relocations and only the seven intended non-GPL undefined symbols, and
  the 4 MiB ext4 image carried the `system_file` label.
- Existing offline suites (mods/tests, apps, tools/kernel, tools/duml,
  tools/pigeon, mods/host, sdr) were run during the agent verification and
  passed.

Remaining live checks: stock N3 `0900` Enforcing `dji_services` access to
`/proc/self/mountinfo` and raw block `BLKGETSIZE64`, ext4-image `module_load`
under Enforcing, dedicated 4 MiB Linux-FS partition on a spare microSD,
`panic` carrier and vold/USB `attach_pc`. The partial Phase 2.2 smoke results
are in §6. TCP 4444 exposure cannot be bound to USB with the stock busybox
`nc`; document/stop it explicitly after every run.

## 6. Phase 2.2 live smoke test (partial)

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

**Not tested / blocked:** stock Enforcing `dji_services` ext4-image
`module_load`, direct ext4-image carrier under Enforcing, dedicated Linux-FS-GPT
partition on a spare microSD, `panic` carrier (eMMC hidden in SD OS),
`vold`/`usb attach_pc`, and the full hardened `n3_selinux.py` flow. These
remain Phase 2.2 follow-ups when a stock `0900` unit and spare card are
available. TCP 4444 was not started in this smoke test.
