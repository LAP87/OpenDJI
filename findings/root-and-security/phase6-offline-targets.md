# Phase 6 offline targets: N3 1000 and G3 1400/1600

[Boot and recovery research](README.md) · [Runtime permissive surface](runtime-permissive-surface.md) ·
[Kernel module build chain](kernel-module-build-chain.md) ·
[Kernel export matrix](kernel-export-matrix.md) ·
[G3 build support](../firmware/g3-build-support-requirements.md) ·
[G3 storage/init offline](../firmware/g3-storage-init-offline.md)

| Field | Value |
|---|---|
| Devices / builds | N3 `e3t_zv300` fw `01.00.0900`/`29024` and `01.00.1000`/`32056`; G3 `e3t_zv902` fw `01.00.1400`/`32055` and `01.00.1600`/`38460`; G3 `01.00.1500`/`35808` artifact absent |
| Date | 2026-12-23 |
| Method | Host-only offline extraction/read-only checks of archived firmware trees and `kheaders.ko`, compilation/ELF checks, source review and mocked unit tests; an added 2026-12-23 session ran a read-only audit and harmless `sys_perf` pivot on a G3 `1600` SD-OS boot (§6). No stock Enforcing G3 carrier/module test or N3 `1000` live test was run |
| Evidence | **STATIC** / **REPLAY** artifact inspection and host tests; **LIVE** G3 `1600` SD-OS Permissive audit/pivot (§6), not stock G3 Enforcing |
| Tools | `tools/root/n3_selinux.py`, `n3_selinux_build.sh`, `n3_selinux_mod.c`, `target_profiles.py`, `sys_perf_transport.py`, `tools/root/tests/test_n3_selinux*.py`; existing `tools/kernel/{build_kernel_module,dji_config_matrix,g3_storage_check}.py` |

## Summary

- Added target profiles for N3 `0900`/`1000` and G3 `1400`/`1600`
  ([`target_profiles.py`](../../tools/root/target_profiles.py)) pinning
  device, build, kernel vermagic, `dji_services` entry transport and
  `sys_perf_monitor` SHA-256. G3 profiles are build/offline-only and live
  G3 commands remain refused; the G3 `1600` SD-OS read-only audit and harmless
  `sys_perf` pivot are **LIVE** (§6), while the stock Enforcing G3 carrier
  audit is still open.
- [`n3_selinux_build.sh`](../../tools/root/n3_selinux_build.sh) now accepts
  `--target n3-0900|n3-1000|g3-1400|g3-1600` (vermagic from the verified
  `kheaders.ko` table), rejects conflicting `--vermagic`/`--stock-ko`, checks
  the emitted `.modinfo` vermagic when `readelf` is available, and offers
  `--modules-only` for offline module ABI builds without the dmslice binary or
  ext4 image.
- [`sys_perf_transport.py`](../../tools/root/sys_perf_transport.py) implements
  the `dji_services` entry path for N3 `1000`+ without `dji_blackbox 19/31`,
  which is character-whitelisted from `1000` on and on G3 `1400`/`1600`. It
  encodes a short command into `ktop.log.*` hook filenames, writes four hooks
  into each of `/blackbox/system/sys_perf/{0..3}` through root ADB, waits for
  the resulting `u:r:dji_services:s0` TCP listener through a host-loopback
  `adb forward`, and removes only the 16 hook paths after arming/waiting and on
  failure.
- [`n3_selinux.py`](../../tools/root/n3_selinux.py) now selects a target
  profile from `ro.product.device`, `dji.prop.external_version` and
  `ro.build.version.incremental` (or an explicit `--target`), validates both
  built `.ko` `.modinfo` vermagics for `enable`/`disable` (before starting the
  transport and again before module load), supports `transport="sys_perf"`
  for the shell and dmslice install, and continues to refuse live G3
  operations until the G3 read-only carrier audit.
- Offline module builds succeeded for all four targets with matching vermagic,
  `struct module` layout and seven intended undefined exports; the real
  `kheaders.ko` cred-layout test passed for all four targets. No hardware was
  touched and live N3 `1000`/G3 checks remain gated below.

## 1. Target identities, kheaders and module builds

Archived raw `kheaders.ko` files (SHA-256):

| Target | Device / build | `kheaders.ko` path(s) | Size (B) | SHA-256 | `.modinfo` vermagic |
|---|---|---|---:|---|---|
| N3 `0900` | `e3t_zv300` / `29024` | `opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko` | 3,912,808 | `e9bf59546c4cbdb1277d5154aa0647fa546c8df4eaa2c3960c04885e30c2ba6b` | `5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64` |
| N3 `1000` | `e3t_zv300` / `32056` | `opendji-archive/artifacts/fw-1000/root/lib/modules/kheaders.ko` (duplicate under `fw-1000/ota/artifacts/fw-1000/`) | 3,912,424 | `497bb991e6d818fb4b0ef4169328950cd068f65a75c19d0af4dfec2827476efd` | `5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64` |
| G3 `1400` | `e3t_zv902` / `32055` | `opendji-archive/artifacts/fw-1400zv902/root/lib/modules/kheaders.ko` | 3,912,920 | `8fb017b3d4775ed086400c4a84ce27c731e79a4f67e446ae18b4c3ad085451ce` | `5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64` |
| G3 `1600` | `e3t_zv902` / `38460` | `~/.opendji-safe/g3-1600-full/full/system/lib/modules/kheaders.ko` (identical copy at `.opendji-safe/g3-1600-full/system/lib/modules/kheaders.ko`) | 3,913,176 | `e0904337bc60b07ed22261394cd2a5c873d407137591373d2238aca70e5085a7` | `5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64` |

Build identities from `build.prop` and `vendor/default.prop`:

| Target | `ro.product.device` | `ro.build.version.incremental` | `ro.dji.build.version` | Runtime `dji.prop.external_version` |
|---|---|---|---|---|
| N3 `0900` | `e3t_zv300` | `29024` | `10.00.59.41` | `01.00.09.00` (live inventory) |
| N3 `1000` | `e3t_zv300` | `32056` | `10.00.62.24` | profile expects `01.00.10.00` (release-number inference; no live `1000` record) |
| G3 `1400` | `e3t_zv902` | `32055` | `10.00.62.24` | `01.00.14.00` (documented live baseline) |
| G3 `1600` | `e3t_zv902` | `38460` | `10.00.67.17` | `01.00.16.00` (documented live baseline) |

`dji.prop.external_version` is a runtime property set by `libupgrade_product.so`,
not an offline `build.prop`/`default.prop` entry. `target_profiles.select()`
requires all three properties to match; the build incremental is the offline
verified identity, so a mismatch fails closed rather than loading a
different-build module. G3 `1500`/`35808` has no firmware/rootfs/`kheaders.ko`
artifact (only an `ODJI-sd-builder` metadata profile), so no build or profile
was added.

Header/config facts (the shared headers and `autoconf.h` agree within each
N3/G3 family; `utsrelease.h` and the `kheaders.ko` file hashes differ per build):

| Header | Hash / value |
|---|---|
| `include/linux/module.h` | `19c13f5f…` on all four |
| `include/linux/cred.h` | `69a321fd…` on all four |
| `include/linux/vermagic.h` | `851f8208…` on all four |
| `arch/arm64/include/asm/module.h` | `55218e04…` on all four |
| `include/generated/autoconf.h` | N3 `67e1eb21…`; G3 `1f9b97ae…` |
| `include/generated/utsrelease.h` | per-build (`bb18b8fc…`, `c058a5a4…`, `199ca8e9…`, `693dbd61…`) |

All four `kheaders.ko` header archives compile the real-header layout probe:
`sizeof(struct module)=0x380`, alignment 64, `name=0x18`, `init=0x188`,
`exit=0x330`, matching each target `kheaders.ko` `.gnu.linkonce.this_module`;
`struct cred` is 168 bytes with `usage` at offset 0 and `atomic_t.counter` at
offset 0 (`CONFIG_DEBUG_CREDENTIALS` and RANDSTRUCT absent). The same archive
lacks `Module.symvers`, `.config`, `auto.conf` and `scripts/`.

Module build outputs verified with the host clang 23.1.7 (Zig wrapper for the
static dmslice build) and optional `readelf` vermagic assertion:

| Target | Permissive `.ko` SHA-256 | Enforcing `.ko` SHA-256 |
|---|---|---|
| N3 `0900` | `379bdee6a1655b78b30c2c9c10633bb66ec75de481cfdcb7427d1ef20b1b9fc2` | `d8b838605e7255cfe5467722647a86a76d0cf1d6b289864b6fdf936f2e54639f` |
| N3 `1000` | `0cc819a749ec0792ccfd71b3b8465520989f0726f51ee3cf07e3af034b39493c` | `da2fc5bfdae6a7b97b36fd5459c235c8896e3b39d5bac96b9594a4aab5390a7e` |
| G3 `1400` | `2fd73289130d7ad20fdbdd88b331198711a4553102f02471ab94e9fb87a24b02` | `b4125c5675e82e3dbe0085a7c3ec83ab0b45c01d1e29184caa06d178373d2c89` |
| G3 `1600` | `031f0266edce86c10cb4c1490e425135fdf1af41a0427e617af9a7d055c83663` | `c7c35d944f86ef6c159e4419bdcceee42f56c22f7b0767ea879e9ed0e4a38181` |

All eight `.ko` files are 3,504 B, carry `license=MIT`, `name=n3_selinux_mod`,
`depends=`, `import_ns=VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver`,
the exact target vermagic, `.gnu.linkonce.this_module` size `0x380`/align 64
with relocations at `0x188`/`0x330`, the required arm64 placeholder sections,
and exactly seven undefined non-GPL exports (`__put_cred`,
`prepare_kernel_cred`, `override_creds`, `revert_creds`, `filp_open`,
`filp_close`, `kernel_write`). Full builds produced 4,194,304 B ext4 images
with `security.selinux=u:object_r:system_file:s0` on `/` and both modules; image
hashes vary between runs because `mke2fs` embeds a new UUID/timestamp, while the
module ELF hashes above are stable.

## 2. Config, CIL and sys_perf offline verification

Embedded `autoconf.h` matrix (all four): `CONFIG_MODULE_SIG`,
`CONFIG_MODULE_SIG_FORCE` and `CONFIG_MODVERSIONS` are absent; `CONFIG_KPROBES=1`
and `CONFIG_DEBUG_FS=1`; `CONFIG_KPROBE_EVENTS`, `CONFIG_FTRACE`,
`CONFIG_TRACEPOINTS`, `CONFIG_TRACING`, `CONFIG_USB_MON`,
`CONFIG_BLK_DEV_IO_TRACE`, `CONFIG_BLK_DEV_RAM`, `CONFIG_BLK_DEV_LOOP`,
`CONFIG_STRICT_DEVMEM`, `CONFIG_IO_STRICT_DEVMEM`, `CONFIG_SECURITY_YAMA`,
`CONFIG_RT_GROUP_SCHED`, `CONFIG_DEBUG_CREDENTIALS` and RANDSTRUCT are absent.
`CONFIG_DJI_STRICT_MEM=1`, `CONFIG_SECURITY_SELINUX_DISABLE=1` and
`CONFIG_SECURITY_WRITABLE_HOOKS=1` are on all four. N3 additionally has
`CONFIG_DEVMEM_ADDR_LIMIT=1`, `CONFIG_RT_MON=1`, `CONFIG_RT_THROTTLE_MON=1`,
`CONFIG_OFFCPU_TRACE=1` and `CONFIG_LTCMON=1`; G3 has `CONFIG_ZRAM=1` instead
(no N3 zram). All four have no loop/brd driver.

SELinux CIL hashes and rules (**STATIC**):

| Target | `plat_sepolicy.cil` | `plat_pub_versioned.cil` | `vendor_sepolicy.cil` |
|---|---|---|---|
| N3 `0900`/`1000` | `159cd277…` (byte-identical) | `33f381bc…` (identical) | `75e775b5…` (identical) |
| G3 `1400` | `159cd277…` | `33f381bc…` | `552e5c7c…` |
| G3 `1600` | raw file absent from extracted tree; report lists removed with `159cd277…` | `33f381bc…` | `eb249763…` |

- `dji_domain` includes `dji_services` in every target
  (`vendor_sepolicy.cil` line 2).
- `plat_pub_versioned.cil:4207` has
  `(allow dji_domain system_file_28_0 (system (module_load)))` in all four;
  N3 and G3 `1400` also have the base `plat_sepolicy.cil:5657` allow.
- `su`/`su_28_0` has no `module_load` rule; only `module_request`.
- `su` has `system_data_file` file/dir `read write create ...` allows and
  `su` has no `proc_mounts`, `proc_kallsyms`, `proc_iomem` or `proc_version`
  allow. `/blackbox(/.*)?` is `system_data_file` in all four
  `vendor_file_contexts`.

`sys_perf_monitor` and `dji_blackbox` (**STATIC**):

| Target | `sys_perf_monitor` SHA-256 | Sink | `dji_blackbox` SHA-256 | `19/31` |
|---|---|---|---|---|
| N3 `0900` | `85bd05f0…` | `busybox tar -zvcf %s/%s -C %s %s` + `system()` | `871171d9…` | open (no whitelist) |
| N3 `1000` | `85bd05f0…` (identical) | same binary/sink | `b95afb00…` | closed (`bb_misc_path_char_whitelist_check`) |
| G3 `1400` | `c3a570eb…` | same format string + `system()` | `db7319b5…` | closed (same whitelist) |
| G3 `1600` | `c3a570eb…` (identical) | same binary/sink | `32af0241…` | closed (same whitelist) |

All four `sys_perf_common.conf` files are 737 B
(`6f8bfd24…`): `enable=1`, `log_path=/blackbox/system/sys_perf`,
`log_flights_num=4`, `compress_threshold=3`, `period_ms=500`,
`log_rollback_period=60`. The init service is `sys_perf_log` with
`seclabel u:r:dji_services:s0` (`init.e3t.rc` hash `27a78ffe…` on all four).
The unquoted `system()` sink explains the existing perma-root hook behavior
and is the basis of the new transport; no live hook/transport execution was
done in this phase.

Storage: N3 `1000` OTA `vendor.img`
(`fw-1000/ota/vendor.img`, 150,990,848 B, SHA-256
`125bf541…`) has a bitmap-free all-zero 4 MiB slice at 124 MiB (same
`bb9f8df6…` zero-slice hash as N3 `0900` and the inspected G3 `1400` OTA
image). G3 `1600` raw `vendor`/`vendor_2` images are unavailable offline, so
its 124 MiB slice remains unverified. G3 `zram0` is configured as 150M lz4
swap priority 100 by `product_config.sh` on both G3 builds; it is not a free
carrier.

## 3. Tool behavior and tests

`n3_selinux.py` changes:

- `--target` selects a profile; default auto-detects from the three properties.
  Unknown/mismatched targets fail before any transport or write. G3 profiles
  return a build/offline error; live G3 is not enabled.
- For `enable`/`disable`, before starting the transport and again inside the
  command, it verifies both `n3_selinux_permissive.ko` and
  `n3_selinux_enforcing.ko` exist and their `.modinfo` vermagic matches the
  selected profile (and that the image exists). `status`/`restore` do not load
  a module and skip that artifact check.
- For `transport="sys_perf"` (N3 `1000`), `services_shell_start()` arms hooks
  and sets a loopback `adb forward` endpoint; `services_shell_stop()` uses the
  TCP shell kill and removes only the forward, without a `19/31` fallback.
  `dmslice_install()` uses a `dji_services` TCP shell copy with su remount
  rw/verify/md5, removes the temporary/staged files and any unverified
  installed helper on failure or MD5 mismatch, and attempts the read-only
  remount in every exit path instead of `vendor_push.rce_cmd`.
- `services_shell_checked()` appends an exit marker to remote TCP commands so
  write/copy failures are not silently accepted.

`sys_perf_transport.py` encodes `/` as `${x}` after `x=${PATH:0:1}` (the
existing perma-root hook pattern), keeps no slash or `.tar.gz` in the filename,
and caps hook filenames at 85 bytes: `sys_perf_monitor` formats the sink into a
256-byte buffer as `"busybox tar -zvcf %s/%s -C %s %s"`, which is
`85 + 2*len(filename)` bytes for the `/blackbox/system/sys_perf/<N>` dirs
(the default listener filename is 82 bytes after the parentheses were
dropped). It requires root ADB, checks the four flight dirs, arms 16 exact
`ktop.log.9999901..04` hooks, probes `uid=0` through the adb forward, and
removes the exact hook paths on success, timeout and failure. A
`cleanup_hooks` failure after the listener is ready is fatal and attempts to
stop the verified TCP listener; the timeout/cleanup warning notes that hooks or
a listener may remain until removed or rebooted. The listener is still the same
stock unauthenticated `busybox nc -ll -p 4444 -e /system/bin/sh` root shell
exposed on all device interfaces until TCP stop or reboot; the host forward
binds loopback only. An `adb forward` rc-0 warning on stderr is accepted as long
as stdout is one valid port number, avoiding a leaked forward.

Tests run offline:

```sh
python3 -m unittest discover -s tools/root/tests -p 'test_n3_selinux*.py' -v
```

- 137 tests discovered: 136 OK + 1 optional real-`kheaders` skip by default.
- With all four real `kheaders.ko` paths supplied via `OPENDJI_KHEADERS_*`:
  20/20 module tests OK (including the new per-target vermagic/layout compile
  test and the four-target cred-layout probe).
- New tests cover target selection/mismatch/G3 refusal, sys_perf hook
  encoding/85-byte monitor limit/arming/cleanup/adb-forward/timeout paths,
  cleanup-failure listener stop attempt, sys_perf stop without RCE, remote
  exit-marker parsing, target vermagic rejection, dmslice sys_perf
  install/cleanup (including rc-0 remount verification failure and unverified
  helper removal), and `n3_selinux_build.sh --target/--modules-only/READELF`
  validation.
- No hardware or device ADB/USB/network connections were used in this phase.

## 4. Live gates still open

1. **N3 `1000`**: no unit on fw `1000` is attached, so none of the sys_perf
   transport, shell, dmslice install or `ab32056` module load was executed live.
   A later live run needs explicit hardware/firmware approval, a backup/`safe_restore`
   kit and confirmation that the pre-armed N3 `1000` perma-root/root-ADB path is
   active. The tool first reads the inactive slot and refuses foreign slice
   data; `restore` is required before OTA/downgrade or leaving the bench.
2. **G3 `1400`/`1600` (stock Enforcing carrier audit still open):** live
   `n3_selinux.py` still refuses G3. On 2026-12-23 a G3 `1600`/38460 SD-OS boot
   (Permissive, `androidboot.init_rc=/sdsvc.x`) was audited read-only and the
   harmless `su`→`/blackbox/system/sys_perf` hook pivot was executed live (§6):
   root capabilities, sysctls, mounts, `/blackbox` write behavior and the
   `u:r:dji_services:s0` shell were confirmed on that image. Still open on a
   stock **Enforcing** G3: `su` read denials (`/proc/mounts`, `dmesg`), carrier
   write permission without Permissive, a G3-vermagic `module_load` from a
   labelled ext4 image, vendor slice geometry (G3 `1600` raw images and live
   inactive slot state remain unverified; G3 `1400` OTA slice is zero but the
   live slot could differ), stock `zram` swap, and the LSM-wall comparison.
   G3 `1500`/`35808` still lacks an artifact.
3. **G3 1600 policy caveat:** the extracted `full/system` tree lacks
   `plat_sepolicy.cil` (the report lists it as removed with the `159cd277…`
   hash). The `plat_pub_versioned.cil` and `vendor_sepolicy.cil` files that are
   present carry the `module_load` and `su` rules quoted above.

## 5. Reproduce the offline checks

```sh
# Build/verify both modules for any profile without dmslice or mke2fs:
tools/root/n3_selinux_build.sh --target n3-1000 --modules-only --out /tmp/odji-build

# Four-target real kheaders cred-layout test (paths as in the table):
OPENDJI_KHEADERS_N3_0900=<n3-0900-kheaders.ko> \
OPENDJI_KHEADERS_N3_1000=<n3-1000-kheaders.ko> \
OPENDJI_KHEADERS_G3_1400=<g3-1400-kheaders.ko> \
OPENDJI_KHEADERS_G3_1600=<g3-1600-kheaders.ko> \
python3 -m unittest tools/root/tests/test_n3_selinux_module.py -v

# Existing archive helpers:
python3 tools/kernel/dji_config_matrix.py matrix \
  --build n3-0900=<n3-0900-kheaders.ko> --build n3-1000=<n3-1000-kheaders.ko> \
  --build g3-1400=<g3-1400-kheaders.ko> --build g3-1600=<g3-1600-kheaders.ko>
python3 tools/kernel/g3_storage_check.py <vendor.img> ...
```

## 6. G3 SD-OS read-only audit and sys_perf pivot (LIVE, 2026-12-23)

| Field | Value |
|---|---|
| Device / build | G3 `e3t_zv902`, fw `01.00.16.00`/`38460`, kernel `5.4.123-rt59-g4d0cc6697013-ab38460` |
| Boot | SD OS (`androidboot.init_rc=/sdsvc.x`, `enforcing=0 androidboot.selinux=permissive`, `getenforce=Permissive`, `enforce=0`); root ADB `uid=0` in `u:r:su:s0` |
| Method | Read-only ADB queries and a harmless 16-hook `sys_perf_transport` pivot with a `u:r:dji_services:s0` marker and `/blackbox/system/sys_perf/0` probe, under a shared host hardware lock; no `/system`, internal-eMMC, `/vendor`, zram or module writes |
| Evidence | **LIVE** on G3 `1600` SD-OS Permissive. Not a stock G3 Enforcing carrier test |

**Read-only audit (LIVE, SD-OS):**

- `su`: `CapInh=0000000000000000`, `CapPrm=CapEff=CapBnd=0000003fffffffff`,
  `CapAmb=0`, `NoNewPrivs=0`, `Seccomp=0`; `modules_disabled=0`,
  `kexec_load_disabled=0`.
- Only SD-card partitions were present (no internal eMMC controller): `/`,
  `/data`, `/cache`, `/blackbox`, `/cali` and `/factory_data` on `mmcblk1p2`
  (the initial boot in the same session enumerated the SD card as `mmcblk0`;
  after a reboot it enumerated as `mmcblk1`), `/vendor` read-only on
  `mmcblk1p4`. `/proc/kallsyms` read 0 bytes; `/proc/iomem` (64 B),
  `/proc/mounts`, `dmesg` and `/sys/fs/selinux/enforce` were readable under
  Permissive, so these are not stock Enforcing deny results.
- `/dev/zram0`, `/dev/block/zram0` and active swap were absent in the SD-OS
  boot; `dmesg` showed the built-in `zram_init` initcall returning 0, and the
  SD-OS init profile does not run stock `product_config.sh`. Stock G3 `zram`
  swap remains untested.
- `sys_perf_monitor` (`c3a570ebd94bf75de9a61260c04fa0c6739057ca83d3d34075d990ca86573e35`)
  ran as `u:r:dji_services:s0`; `/system/xbin/busybox` (v1.26.2,
  `24c3ee12a59ce8688791accd51c6b745b14b86f3f7668a52e2f5a13c5e2af45d`) was on
  the service `PATH` and `/system/etc/sys_perf_common.conf` matched
  `6f8bfd24…`; `/blackbox/system/sys_perf/{0..3}` existed.

**Harmless `su` → `/blackbox` → `sys_perf` pivot (LIVE, SD-OS):**

- Root ADB (`su`) armed the 16 exact hook names in `{0..3}`; the monitor hook
  pass fired in about 8.6 s and the resulting TCP shell (host-loopback
  `adb forward`) returned `uid=0(root) ... context=u:r:dji_services:s0`. Inside
  that shell: `CapPrm=CapEff=CapBnd=0000003fffffffff`, `NoNewPrivs=0`,
  `Seccomp=0`, `getenforce=Permissive`, `enforce=0`, `modules_disabled=0`,
  `kexec_load_disabled=0`.
- The `dji_services` shell wrote a marker under `/data/local/odji/` (read back
  by `su`, then removed) and created/removed `/blackbox/system/sys_perf/0`
  probe file successfully. Cleanup verified: hooks absent, no port 4444
  listener or `nc` process, no host forward, audit directory removed, `/vendor`
  still `ro`; no `/system` or eMMC writes.
- The stock busybox `nc -ll -e` path on this image drops the reply if the client
  half-closes immediately after sending, so `sys_perf_transport` and
  `n3_selinux.services_shell_run` now send a `printf '__ODJI_DONE__\n'` marker
  and read without `shutdown(SHUT_WR)`. On timeout the transport now attempts
  `stop_remote_listener` and reports whether it stopped a listener; host tests
  cover both outcomes. This was live-verified on the G3 SD-OS pivot; N3 `1000`
  and stock G3 Enforcing remain live-pending.
- Limitations: SD-OS Permissive does not prove stock Enforcing `su`/`dji_services`
  policy, and SD-OS lacks `dji.prop.external_version`, so `n3_selinux.py` profile
  detection fails closed. No G3 carrier/module load, dmslice install, vendor
  slice zero check, stock zram swap or LSM-wall comparison was performed; live
  G3 commands stay refused. G3 `1600` raw `plat_sepolicy.cil`/vendor images and
  G3 `1500` remain absent offline.
- Host checks after these changes: `test_n3_selinux*.py` 139 tests (138 OK + 1
  optional `kheaders` skip), `tools/rescue` 9 tests (added to CI),
  `tools/field/tests` 21 tests, `tools/kernel` 78 tests (22 skipped) and
  `check_docs.py` 198 Markdown files. Rescue tool fixes remain host-tested until
  the next N3 live session.
