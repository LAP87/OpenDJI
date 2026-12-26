# Phase 6 offline targets: N3 1000/1100/1300 and G3 1400/1600

[Boot and recovery research](README.md) · [Runtime permissive surface](runtime-permissive-surface.md) ·
[Kernel module build chain](kernel-module-build-chain.md) ·
[Kernel export matrix](kernel-export-matrix.md) ·
[G3 build support](../firmware/g3-build-support-requirements.md) ·
[G3 storage/init offline](../firmware/g3-storage-init-offline.md)

| Field | Value |
|---|---|
| Devices / builds | N3 `e3t_zv300` fw `01.00.0900`/`29024`, `01.00.1000`/`32056`, `01.00.1100`/`35808` (live 2026-12-26) and `01.00.1300`/`38448` (live); G3 `e3t_zv902` fw `01.00.1400`/`32055` and `01.00.1600`/`38460`; G3 `01.00.1500`/`35808` no public artifact (ODJI-sd-builder metadata only) |
| Date | 2026-12-23 (offline, §6–§8); 2026-12-24 (§9–§10 live G3 `1600`/`1400` runtime-permissive/LSM; §11 N3 `1300` live; §12 N3 `1100` offline prep); 2026-12-25 (§13 N3 `1300` SDR parity/metrics; §12 N3 `1100` static closure: real `kheaders` probe, prep-script audit and host-tested corrections); 2026-12-26 (§12 N3 `1100` live Path A flash/boot/DCS-root/SELinux closure) |
| Method | Host-only offline extraction/read-only checks of archived firmware trees and `kheaders.ko`, compilation/ELF checks, source review and mocked unit tests; 2026-12-23 sessions ran a read-only audit and harmless `sys_perf` pivot on a G3 `1600` SD-OS boot (§6), then a stock **Enforcing** G3 `1600` carrier audit (DUML root ADB, read-only access matrix, harmless `sys_perf` pivot, two-domain `/vendor` write probe, raw vendor-slot reads, inactive-slice `dmslice` map and G3-built GPL v2 probe module load/unload, zram/cleanup; §7). On stock N3 `1000`/32056 Enforcing, root ADB was obtained through the DCS file-server tar path, fresh env/vendor backups were taken, and `n3_selinux.py --target n3-1000 status/enable/disable/restore` ran live with the `sys_perf` transport, dmslice, target slice and `ab32056` modules (§8). On 2026-12-24 a stock G3 `1600`/38460 Enforcing session (DUML `0x1b/0x07/0x64`, `/data/.g3_sd_boot_disabled` marker) ran the target-built `n3_selinux_mod` one-shot toggle through `n3_selinux.py` functions and live CLI `status` auto-detection, compared Enforcing vs Permissive LSM walls (ps/`/proc`, namespaces, SysV shm, DUSS abstract sockets, reboot/CAP_SYS_BOOT probe, proc/sysctl/dmesg/debugfs/zram, ptrace, backed-up `panic` write/restore), restored the slice/helper/marker and returned to `G3SDADB` SD OS (§9). After explicit user go-ahead for the 1400 audit, fresh slot-1 stock G3 `1600` backups (env, boot0/boot1, vendor p15/p16) were taken, `n3_rescue.py slot switch --slot 2` flipped env active slot + EXT_CSD boot bits, the unit booted stock **slot-2 1400/32055** with DUML root ADB and ran the full Enforcing audit + `ab32055` runtime-permissive toggle/LSM comparison + live CLI `status`, then `n3_rescue.py slot switch --slot 1`, marker removal and reboot restored/returned to `G3SDADB` SD OS (§10). The 2026-12-24 stock N3 `1300`/38448 session flashed slot 2 via the panic-mounted `update-binary` workaround, restored DCS root ADB and ran `status`/`enable`/`disable`/`restore` with `ab38448` modules (§11); the N3 `1100`/35808 offline prep is §12, and the 2026-12-25 N3 `1300` SDR parity/privileged-metrics session is §13. Earlier 0900/1000/G3 sessions did not flash or rewrite `/system`, `normal`, `vendor` or `boot0`/`boot1` content (only the documented env/EXT_CSD slot selection and inactive-slice/active-vendor temporary carrier were written and restored); the 2026-12-24 N3 `1300` validation (§11) did flash the slot-2 `system_2`/`vendor_2`/`normal_2`/`tos_2`/`scp_2` partitions and `bootarea.img` (boot2) via the OTA updater and restored `panic` byte-identically. On 2026-12-26 a fresh verified 21-partition backup was taken on N3 slot 2/`1300` (`boot_id` `9f422fb8…`), the live mirror aliases were confirmed (`mirror/*_2` → p13/p15/p11/p9/p7), and the busybox-awk `n3_1100_update.sh` Path A flash wrote inactive slot 1 (`system`/`vendor`/`normal`/`tos`/`scp`, boot0) and switched to it; slot 2/`1300` was preserved as fallback. Booted slot 1/`1100` (`35808`/`10.00.62.25`), restored root ADB via a fresh DCS tar and ran the full `n3_selinux --target n3-1100` closure; then switched back to slot 2/`1300` and restored slot 1 from the pre-1100 backup (see §12) |
| Evidence | **STATIC** / **REPLAY** artifact inspection and host tests; **LIVE** G3 `1600` SD-OS Permissive audit/pivot (§6), stock G3 `1600` Enforcing carrier audit/probe load (§7), stock N3 `1000` sys_perf/dmslice/module/restore validation + rollback (§8), stock G3 `1600` runtime-permissive toggle + Enforcing/Permissive LSM-wall comparison (§9), stock G3 `1400` slot-2 live audit/runtime-permissive/LSM/return (§10), stock N3 `1300` A/B flash/DCS root/runtime-permissive (§11), N3 `1100` Path A flash/boot/DCS-root/SELinux closure + return to `1300` (§12; evidence `/home/lenny/.opendji-safe/n3-workplan-20261226/`), and N3 `1300` SDR parity plus `dji_services` privileged metrics under Enforcing (§13; evidence `/home/lenny/.opendji-safe/n3-reground-20261225/1300-live/`) |
| Tools | `tools/root/n3_selinux.py`, `n3_selinux_build.sh`, `n3_selinux_mod.c`, `target_profiles.py`, `sys_perf_transport.py`, `tools/root/tests/test_n3_selinux*.py`; existing `tools/kernel/{build_kernel_module,dji_config_matrix,g3_storage_check}.py` |

## Summary

- Added target profiles for N3 `0900`/`1000`/`1100`/`1300` and G3 `1400`/`1600`
  ([`target_profiles.py`](../../tools/root/target_profiles.py)) pinning
  device, build, kernel vermagic, `dji_services` entry transport and
  `sys_perf_monitor` SHA-256. Both G3 `1600` and G3 `1400` are now live-enabled
  after the 2026-12-24 runtime-permissive toggle and Enforcing/Permissive
  LSM-wall comparisons (§9 and §10); N3 `1300`/`ab38448` is live-enabled after the
  2026-12-24 `status`/`enable`/`disable`/`restore` validation (§11), N3 `1000`
  after 2026-12-23 (§8), and N3 `1100`/`ab35808` is live-enabled after the
  2026-12-26 slot-1 boot and `status`/`enable`/`disable`/`restore` closure
  (§12). G3 `1500` has no public artifact/profile (only an
  `ODJI-sd-builder` metadata profile, no firmware included). The G3
  `1600` stock **Enforcing** carrier audit, `sys_perf` pivot, two-domain
  `/vendor` write, inactive-vendor-slice `dmslice` map and G3-built probe
  module load/unload are **LIVE** (§7), alongside the SD-OS Permissive audit
  (§6), runtime-permissive/LSM comparison (§9), and the slot-2 G3 `1400` live
  audit/runtime-permissive/LSM round trip (§10).
- [`n3_selinux_build.sh`](../../tools/root/n3_selinux_build.sh) now accepts
  `--target n3-0900|n3-1000|n3-1100|n3-1300|g3-1400|g3-1600` (vermagic from the verified
  `kheaders.ko` table), rejects conflicting `--vermagic`/`--stock-ko`, checks
  the emitted `.modinfo` vermagic when `readelf` is available, and offers
  `--modules-only` for offline module ABI builds without the dmslice binary or
  ext4 image.
- For N3 `1100`, [`n3_1100_update.sh`](../../tools/root/n3_1100_update.sh) and
  [`n3_1100_switch_slot1.sh`](../../tools/root/n3_1100_switch_slot1.sh) are
  offline-tested corrections for the archived prep scripts: `--yes` gate,
  all-five canonical mirror-alias and bind/EXT_CSD preflight, OTA/image
  SHA-256 checks, target pre-marked unbootable, panic/force_ro EXIT cleanup and
  post-update readback. Mocked host tests in
  [`test_n3_selinux_1100_update.py`](../../tools/root/tests/test_n3_selinux_1100_update.py)
  pass offline; `n3_1100_update.sh` was live-validated on Path A (slot 2/`1300`
  → inactive slot 1/`1100`, `rc=0`, `EXT_CSD=0x48`, panic restored) on
  2026-12-26 after adding `"$BUSYBOX" awk` (the `dji_services` shell has no
  standalone `awk`); `n3_1100_switch_slot1.sh` remains host-tested only
  because the live run used the updater's own slot activation + manual return
  (§12).
- [`sys_perf_transport.py`](../../tools/root/sys_perf_transport.py) implements
  the `dji_services` entry path for N3 `1000`+ without `dji_blackbox 19/31`,
  which is character-whitelisted from `1000` on and on G3 `1400`/`1600`. It
  encodes a short command into `ktop.log.*` hook filenames, writes four hooks
  into each of `/blackbox/system/sys_perf/{0..3}` through root ADB, waits for
  the resulting `u:r:dji_services:s0` TCP listener through a host-loopback
  `adb forward`, and removes only the 16 hook paths after arming/waiting and on
  failure.
- [`n3_selinux.py`](../../tools/root/n3_selinux.py) selects a target profile
  by immutable `ro.product.device` + `ro.build.version.incremental` (or an
  explicit `--target`), warns when the mutable runtime
  `dji.prop.external_version` differs (N3 `1000` live reported stale
  `01.00.09.00`), validates both built `.ko` `.modinfo` vermagics for
  `enable`/`disable` (before starting the transport and again before module
  load), supports `transport="sys_perf"` for the shell and dmslice install,
  and live-enables all six profiles — N3 `0900`/`1000`/`1100`/`1300` and G3
  `1400`/`1600` — after their runtime-permissive/LSM validations (§8/§11/§12,
  §9/§10). The stock G3 `1600` carrier audit is live (§7), N3 `1000` validation
  is live (§8), N3 `1300` live validation is §11, the G3 `1600`/`1400` runtime
  toggle/LSM comparisons are live (§9/§10), N3 `1100` live validation is §12,
  and G3 `1500` has no public artifact/profile (metadata only).
- Offline module builds succeeded for the original four plus N3 `1100`/`1300`
  (six targets) with matching vermagic, `struct module` layout and seven
  intended undefined exports; the real `kheaders.ko` cred-layout and
  real-header minimal-module probes passed for all six targets (N3 `1100`/
  `1300` verified 2026-12-25). The original
  offline phase touched no hardware; the 2026-12-23 follow-up sessions ran the
  live G3 SD-OS audit (§6), stock G3 Enforcing carrier probe (§7), and stock
  N3 `1000` sys_perf/dmslice/module validation (§8) with cleanup; the
  2026-12-24 sessions closed the G3 `1600` runtime-permissive/LSM comparison
  (§9), the G3 `1400` live audit/runtime-permissive/LSM comparison (§10),
  the N3 `1300` flash/permissive validation (§11), and the 2026-12-26 N3
  `1100` Path A flash/boot/SELinux live closure (§12); the 2026-12-25 N3
  `1300` SDR parity/privileged metrics are §13. G3 `1500`/`35808` has no public artifact/profile
  (only an
  `ODJI-sd-builder` metadata profile, no firmware included).

## 1. Target identities, kheaders and module builds

Archived raw `kheaders.ko` files (SHA-256):

| Target | Device / build | `kheaders.ko` path(s) | Size (B) | SHA-256 | `.modinfo` vermagic |
|---|---|---|---:|---|---|
| N3 `0900` | `e3t_zv300` / `29024` | `opendji-archive/artifacts/zv300-0900/root/lib/modules/kheaders.ko` | 3,912,808 | `e9bf59546c4cbdb1277d5154aa0647fa546c8df4eaa2c3960c04885e30c2ba6b` | `5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64` |
| N3 `1000` | `e3t_zv300` / `32056` | `opendji-archive/artifacts/fw-1000/root/lib/modules/kheaders.ko` (duplicate under `fw-1000/ota/artifacts/fw-1000/`) | 3,912,424 | `497bb991e6d818fb4b0ef4169328950cd068f65a75c19d0af4dfec2827476efd` | `5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64` |
| N3 `1100` | `e3t_zv300` / `35808` | `~/.opendji-safe/zv300/plaintext/01.00.1100/extracted/slot2/system/lib/modules/kheaders.ko` (from decrypted 1100 OTA) | 3,912,936 | `fcfc81ac3ca514024c86d72d689697aae54e91a5b1d01fc07750e55623189f4e` | `5.4.123-rt59-g9f5c230d0af7-ab35808 SMP preempt_rt mod_unload aarch64` |
| N3 `1300` | `e3t_zv300` / `38448` | `~/.hermes/cache/scratch/opencode/n3-1300-tee/extract1300/root/lib/modules/kheaders.ko` (from decrypted 1300 OTA) | 3,913,640 | `17bbf60d5d5975a66eb529c35c5d1db6928288757a973c20066c8ea427e9a481` | `5.4.123-rt59-g4d0cc6697013-ab38448 SMP preempt_rt mod_unload aarch64` |
| G3 `1400` | `e3t_zv902` / `32055` | `opendji-archive/artifacts/fw-1400zv902/root/lib/modules/kheaders.ko` | 3,912,920 | `8fb017b3d4775ed086400c4a84ce27c731e79a4f67e446ae18b4c3ad085451ce` | `5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64` |
| G3 `1600` | `e3t_zv902` / `38460` | `~/.opendji-safe/g3-1600-full/full/system/lib/modules/kheaders.ko` (identical copy at `.opendji-safe/g3-1600-full/system/lib/modules/kheaders.ko`) | 3,913,176 | `e0904337bc60b07ed22261394cd2a5c873d407137591373d2238aca70e5085a7` | `5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64` |

Build identities from `build.prop` and `vendor/default.prop`:

| Target | `ro.product.device` | `ro.build.version.incremental` | `ro.dji.build.version` | Runtime `dji.prop.external_version` |
|---|---|---|---|---|
| N3 `0900` | `e3t_zv300` | `29024` | `10.00.59.41` | `01.00.09.00` (live inventory) |
| N3 `1000` | `e3t_zv300` | `32056` | `10.00.62.24` | live 2026-12-23: `01.00.09.00` (stale runtime property; profile nominal `01.00.10.00`) |
| N3 `1100` | `e3t_zv300` | `35808` | `10.00.62.25` | live 2026-12-26: `01.00.09.00` (stale runtime property; profile nominal `01.00.11.00`) |
| N3 `1300` | `e3t_zv300` | `38448` | `10.00.67.15` | live 2026-12-24/25: `01.00.09.00` (stale runtime property; profile nominal `01.00.13.00`) |
| G3 `1400` | `e3t_zv902` | `32055` | `10.00.62.24` | `01.00.14.00` (documented live baseline) |
| G3 `1600` | `e3t_zv902` | `38460` | `10.00.67.17` | **absent** on live stock and SD-OS (2026-12-23, §6/§7); profile expects `01.00.16.00` for offline identity |

`dji.prop.external_version` is a mutable runtime property set by the upgrade
stack, not an offline `build.prop`/`default.prop` entry and not an immutable
build identifier: N3 `1000` live reported stale `01.00.09.00` while build
`32056` was running, and live stock/SD-OS G3 `1600` returned it empty.
`target_profiles.select()` and `n3_selinux.py` therefore key on
`ro.product.device` + `ro.build.version.incremental` (unique across the six
profiles) and warn when the runtime version differs. G3 `1600` and G3 `1400`
are live-enabled after the 2026-12-24 runtime-permissive/LSM comparisons
(§9/§10); G3 `1500`/`35808` has no public firmware/rootfs/`kheaders.ko` artifact;
local/archive checks found only the existing `ODJI-sd-builder` metadata
profile (no firmware included, rechecked 2026-12-24), so no build or profile
was added.

Header/config facts (the shared headers and `autoconf.h` agree within each
N3/G3 family; `utsrelease.h` and the `kheaders.ko` file hashes differ per build):

| Header | Hash / value |
|---|---|
| `include/linux/module.h` | `19c13f5f…` on all six |
| `include/linux/cred.h` | `69a321fd…` on all six |
| `include/linux/vermagic.h` | `851f8208…` on all six |
| `arch/arm64/include/asm/module.h` | `55218e04…` on all six |
| `include/generated/autoconf.h` | N3 `67e1eb21…`; G3 `1f9b97ae…` |
| `include/generated/utsrelease.h` | per-build: N3 `0900` `bb18b8fc…`, `1000` `c058a5a4…`, `1100` `b13ae717…`, `1300` `f8264199…`; G3 `1400` `199ca8e9…`, `1600` `693dbd61…` |

All six `kheaders.ko` header archives compile the real-header layout probe:
`sizeof(struct module)=0x380`, alignment 64, `name=0x18`, `init=0x188`,
`exit=0x330`, matching each target `kheaders.ko` `.gnu.linkonce.this_module`;
`struct cred` is 168 bytes with `usage` at offset 0 and `atomic_t.counter` at
offset 0 (`CONFIG_DEBUG_CREDENTIALS` and RANDSTRUCT absent). The same archive
lacks `Module.symvers`, `.config`, `auto.conf` and `scripts/`. The N3 `1100`
`autoconf.h`/module/cred headers are byte-identical to N3 `0900`/`1000`; the
real-header minimal-module build and the `struct cred` probe both passed against
the N3 `1100` `kheaders.ko` on 2026-12-25 (`tools/kernel/test_build_kernel_module.py`
and `tools/root/tests/test_n3_selinux_module.py` with `OPENDJI_KHEADERS_N3_1100`).

Module build outputs verified with the host clang 23.1.7 (Zig wrapper for the
static dmslice build) and optional `readelf` vermagic assertion:

| Target | Permissive `.ko` SHA-256 | Enforcing `.ko` SHA-256 |
|---|---|---|
| N3 `0900` | `379bdee6a1655b78b30c2c9c10633bb66ec75de481cfdcb7427d1ef20b1b9fc2` | `d8b838605e7255cfe5467722647a86a76d0cf1d6b289864b6fdf936f2e54639f` |
| N3 `1000` | `0cc819a749ec0792ccfd71b3b8465520989f0726f51ee3cf07e3af034b39493c` | `da2fc5bfdae6a7b97b36fd5459c235c8896e3b39d5bac96b9594a4aab5390a7e` |
| N3 `1100` | `82114b5db4ba1a9f54942c35b72c56bf95283c002ce4427902f72a8cd5606724` | `4f6efb9e79901e6afd6d976560005c451e9366505618c07efbb22d73c5c36041` |
| N3 `1300` | `3970ccf7d9e08ac69a660a29ee307015475d1b3b7591c1e7f452b9451743783b` | `d3c0ebdec860ee56ad485e8221a656b3fae620af676ca626f01c5b8980f9b001` |
| G3 `1400` | `2fd73289130d7ad20fdbdd88b331198711a4553102f02471ab94e9fb87a24b02` | `b4125c5675e82e3dbe0085a7c3ec83ab0b45c01d1e29184caa06d178373d2c89` |
| G3 `1600` | `031f0266edce86c10cb4c1490e425135fdf1af41a0427e617af9a7d055c83663` | `c7c35d944f86ef6c159e4419bdcceee42f56c22f7b0767ea879e9ed0e4a38181` |

All twelve `.ko` files are 3,504 B, carry `license=MIT`, `name=n3_selinux_mod`,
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

Embedded `autoconf.h` matrix (all six): `CONFIG_MODULE_SIG`,
`CONFIG_MODULE_SIG_FORCE` and `CONFIG_MODVERSIONS` are absent; `CONFIG_KPROBES=1`
and `CONFIG_DEBUG_FS=1`; `CONFIG_KPROBE_EVENTS`, `CONFIG_FTRACE`,
`CONFIG_TRACEPOINTS`, `CONFIG_TRACING`, `CONFIG_USB_MON`,
`CONFIG_BLK_DEV_IO_TRACE`, `CONFIG_BLK_DEV_RAM`, `CONFIG_BLK_DEV_LOOP`,
`CONFIG_STRICT_DEVMEM`, `CONFIG_IO_STRICT_DEVMEM`, `CONFIG_SECURITY_YAMA`,
`CONFIG_RT_GROUP_SCHED`, `CONFIG_DEBUG_CREDENTIALS` and RANDSTRUCT are absent.
`CONFIG_DJI_STRICT_MEM=1`, `CONFIG_SECURITY_SELINUX_DISABLE=1` and
`CONFIG_SECURITY_WRITABLE_HOOKS=1` are on all six. N3 additionally has
`CONFIG_DEVMEM_ADDR_LIMIT=1`, `CONFIG_RT_MON=1`, `CONFIG_RT_THROTTLE_MON=1`,
`CONFIG_OFFCPU_TRACE=1` and `CONFIG_LTCMON=1`; G3 has `CONFIG_ZRAM=1` instead
(no N3 zram). All six have no loop/brd driver.

SELinux CIL hashes and rules (**STATIC**):

| Target | `plat_sepolicy.cil` | `plat_pub_versioned.cil` | `vendor_sepolicy.cil` |
|---|---|---|---|
| N3 `0900`/`1000`/`1100` | `159cd277…` (byte-identical) | `33f381bc…` (identical) | `75e775b5…` (identical) |
| N3 `1300` | `159cd277…` (identical) | `33f381bc…` (identical) | `49525e0f…` |
| G3 `1400` | `159cd277…` | `33f381bc…` | `552e5c7c…` |
| G3 `1600` | raw file absent from extracted tree; report lists removed with `159cd277…` | `33f381bc…` | `eb249763…` |

- `dji_domain` includes `dji_services` in every target
  (`vendor_sepolicy.cil` line 2).
- `plat_pub_versioned.cil:4207` has
  `(allow dji_domain system_file_28_0 (system (module_load)))` in all six;
  N3 (`0900`/`1000`/`1100`/`1300`) and G3 `1400` also have the base
  `plat_sepolicy.cil:5657` allow.
- `su`/`su_28_0` has no `module_load` rule; only `module_request`.
- `su` has `system_data_file` file/dir `read write create ...` allows; static
  CIL review found no direct `proc_mounts`, `proc_kallsyms`, `proc_iomem` or
  `proc_version` allow. Live stock G3 `1600` `su` still read `/proc/mounts` and
  `/proc/self/mountinfo` while `/proc/kallsyms`/`/proc/iomem`/`/proc/version`
  were denied (§7), so treat `/proc/mounts` as readable and qualify by boot.
  `/blackbox(/.*)?` is `system_data_file` in all six `vendor_file_contexts`.
  N3 `1100`'s `plat_sepolicy.cil`, `plat_pub_versioned.cil`,
  `vendor_sepolicy.cil`, `vendor_file_contexts`, `precompiled_sepolicy`,
  `etc/file_contexts`, `etc/sepolicy.dbg` and `plat_sepolicy_vers.txt` (`28.0`)
  are byte-identical to N3 `1000`.

`sys_perf_monitor` and `dji_blackbox` (**STATIC**):

| Target | `sys_perf_monitor` SHA-256 | Sink | `dji_blackbox` SHA-256 | `19/31` |
|---|---|---|---|---|
| N3 `0900` | `85bd05f0…` | `busybox tar -zvcf %s/%s -C %s %s` + `system()` | `871171d9…` | open (no whitelist) |
| N3 `1000` | `85bd05f0…` (identical) | same binary/sink | `b95afb00…` | closed (`bb_misc_path_char_whitelist_check`) |
| N3 `1100` | `85bd05f0…` (identical) | same binary/sink | `3f1c91f2…` | closed static (same whitelist strings); not live-tested |
| N3 `1300` | `85bd05f0…` (identical) | same binary/sink | `3ecd80c5…` | closed static (same whitelist strings); not live-tested |
| G3 `1400` | `c3a570eb…` | same format string + `system()` | `db7319b5…` | closed (same whitelist) |
| G3 `1600` | `c3a570eb…` (identical) | same binary/sink | `32af0241…` | closed (same whitelist) |

All six `sys_perf_common.conf` files are 737 B
(`6f8bfd24…`): `enable=1`, `log_path=/blackbox/system/sys_perf`,
`log_flights_num=4`, `compress_threshold=3`, `period_ms=500`,
`log_rollback_period=60`. The init service is `sys_perf_log` with
`seclabel u:r:dji_services:s0` (`init.e3t.rc` hash `27a78ffe…` on all six).
The unquoted `system()` sink explains the existing perma-root hook behavior
and is the basis of the new transport; no live hook/transport execution was
done in this phase.

Storage: N3 `1000` OTA `vendor.img`
(`fw-1000/ota/vendor.img`, 150,990,848 B, SHA-256
`125bf541…`) has a bitmap-free all-zero 4 MiB slice at 124 MiB (same
`bb9f8df6…` zero-slice hash as N3 `0900` and the inspected G3 `1400` OTA
image). G3 `1600` raw `vendor`/`vendor_2` images were unavailable offline; the
2026-12-23 live stock G3 audit (§7) read both live slots read-only: active
`mmcblk0p15` (`38460` vendor) and inactive `mmcblk0p16` (`32055` vendor) are
144 MiB ext4 images whose 124 MiB slice is bitmap-unused and all-zero
(`bb9f8df6…`, start sector 253,952 / 8,192 sectors), with raw-image hashes in
§7. G3 `zram0` is configured as 150M lz4 swap priority 100 by
`product_config.sh` on both G3 builds; live stock `1600` confirmed it is active
swap (`/proc/swaps`), not a free carrier (§7).

## 3. Tool behavior and tests

`n3_selinux.py` changes:

- `--target` selects a profile; default auto-detects from the three properties.
  Unknown/mismatched targets fail before any transport or write. All six
  profiles — N3 `0900`/`1000`/`1100`/`1300` and G3 `1400`/`1600` — are
  live-enabled after their live closures (§8–§12). The non-live refusal path
  remains covered by a host test using a synthetic `live_selinux_tool=False`
  profile, and G3 `1500` has no public artifact/profile (only an
  `ODJI-sd-builder` metadata profile, no firmware included).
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
(the default listener filename is 83 bytes including the trailing `" #.9999"`
sort-index comment). The comment supplies a high parsed monitor index so hooks
sort after existing `ktop.log.*` logs; without it, archive names and unguarded
hook tails both resolve to index 0 in `extract_index_by_name` and can be
deleted before the compression band when the active flight directory is full.
It requires root ADB, checks the four flight dirs, arms 16 exact
`ktop.log.<index>;... #.9999` hooks, probes `uid=0` through the adb forward,
and removes the exact hook paths on success, timeout and failure. A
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

- 137 tests discovered at the original offline phase; after the 2026-12-24
  live-validation updates and the 2026-12-25 N3 `1100` static closure the
  `tools/root` suite (`test_n3_selinux*.py`) has 166 tests (165 OK + 1 optional
  real-`kheaders` skip by default).
- With all six real `kheaders.ko` paths supplied via `OPENDJI_KHEADERS_*`:
  `test_n3_selinux_module.py` 20/20 OK (including the per-target
  vermagic/layout compile test and the six-target cred-layout probe), and
  `tools/kernel/test_build_kernel_module.py` 7/7 OK (real extracted-header
  minimal builds for all six targets; N3 `1100`/`1300` added 2026-12-25).
- New tests cover target selection/mismatch, non-live-profile refusal
  (including N3 `1100` identity selection refused until `live_selinux_tool` is
  enabled), G3 `1400` and G3 `1600` live auto-selection with absent runtime
  version warnings, sys_perf hook
  encoding/85-byte monitor limit/arming/cleanup/adb-forward/timeout paths,
  cleanup-failure listener stop attempt, sys_perf stop without RCE, remote
  exit-marker parsing, target vermagic rejection, dmslice sys_perf
  install/cleanup (including rc-0 remount verification failure and unverified
  helper removal), `n3_selinux_build.sh --target/--modules-only/READELF`
  validation, and 19 mocked-root tests for the corrected N3 `1100` update and
  slot-switch scripts (`test_n3_selinux_1100_update.py`; refusal/cleanup/
  panic/force_ro/OTA-SHA/EXT_CSD paths; not live-tested).
- No hardware or device ADB/USB/network connections were used in this phase
  (the 2026-12-24 hardware session is separate, §9).

## 4. Live gates still open

1. **N3 `1000` (closed live 2026-12-23, §8):** `status`/`enable`/`disable`/
   `restore` ran end to end on stock build `32056` Enforcing through the
   `sys_perf` transport, `dmslice` install, the inactive p16 slice at 124 MiB
   and the `ab32056` modules; the slice was zeroed/verified, dmslice and stage
   removed, `/vendor` left `ro`, and hooks/listener/forward removed. The
   related Phase 5.1 SDR follow-up on N3 `1000` is also complete (2026-12-23):
   live LK dump of the distinct fw `1000` AP/L1C plaintext, verified
   `TARGET_N3_1000` hook profile, fresh-hook host16 daemon sync/async A/B and
   forced post-stream synchronous-command stall follow-up with stock restore
   and cleanup; see [N3 SDR baseline §9](../sdr/n3-sdr-baseline.md#9-live-n3-1000-radio-plaintext-hook-profile-and-daemon-async-ab-2026-12-23).
   The follow-up (§11 in [N3 SDR baseline](../sdr/n3-sdr-baseline.md#11-n3-1000-follow-up-quiet-ring-holdgaindc-pool-widen-ap8-and-cadence-2026-12-23)) closed N3 `1000`
   quiet-window/streaming ring, hold/gain/DC, pool widen/live route, ap8 and
   fine `gate-scan` cadence; N3 `1000` D-cache and live TX remain open. N3
   `1300` SDR parity and privileged metrics are §13 below.
2. **G3 `1600` (closed live 2026-12-23/24, §7 and §9):** the 2026-12-23 stock
   **Enforcing** audit (§7) closed the stock access matrix (`su` read/write
   denials; `/proc/mounts` readable), `sys_perf` pivot under Enforcing,
   two-domain `/vendor` flat-file write, inactive-vendor slice geometry/zero
   check, `dmslice` map, G3-vermagic `module_load` of a GPL v2
   `opendji_probe.ko` from a labelled ext4 image (plus negative
   `system_data_file` denial), stock active zram swap, and clean return to the
   SD OS. The 2026-12-24 session (§9) ran `n3_selinux.py` `status`/`enable`/
   `disable`/`restore` functions live with the target `ab38460` one-shot
   modules, closed the Enforcing vs Permissive LSM-wall comparison
   (ps/`/proc`, namespaces, SysV shm `0xDA000000`, DUSS abstract sockets,
   reboot/CAP_SYS_BOOT probe, proc/sysctl/dmesg/debugfs/zram, read-only ptrace,
   backed-up `panic` block write/restore), and verified live CLI `status`
   auto-detection with the absent runtime `dji.prop.external_version` warning.
   `g3-1600` is now live-enabled (`live_selinux_tool=True`); target identity
   uses device/build so the absent runtime property is only a warning.
3. **G3 `1400` (closed live 2026-12-24, §10):** the stock `1400`/32055
   slot-2 boot was audited after fresh env/boot0/boot1/p15/p16 backups and the
   documented `n3_rescue.py slot switch` env + EXT_CSD flip; `n3_selinux.py`
   `status`/`enable`/`disable`/`restore` with the target `ab32055` modules
   toggled Enforcing/Permissive and closed the LSM-wall comparison
   (ps/`/proc`, namespaces, SysV shm, DUSS connects, reboot/CAP_SYS_BOOT probe,
   proc/sysctl/dmesg/debugfs/zram, read-only ptrace, backed-up `panic`
   write/restore), live CLI `status` auto-detected `g3-1400`, and cleanup +
   slot-1 return restored the SD OS. `g3-1400` is now live-enabled
   (`live_selinux_tool=True`).
4. **G3 `1500`/`35808` (no public artifact):** no public G3 firmware package
   past `01.00.1400` is known; local archive checks (rechecked 2026-12-24)
   found no firmware, rootfs or `kheaders.ko`, only the existing
   `ODJI-sd-builder` metadata profile (`g3-35808.json`, no firmware included).
   No profile was added.
5. **G3 1600 policy caveat:** the extracted `full/system` tree lacks
   `plat_sepolicy.cil` (the report lists it as removed with the `159cd277…`
   hash). The `plat_pub_versioned.cil` and `vendor_sepolicy.cil` files that are
   present carry the `module_load` and `su` rules quoted above; live §7 and §9
   confirm the G3 `dji_services -> system_file module_load`, mounted-device
   refusal and `su` capability/access walls without the extracted raw
   `plat_sepolicy.cil`.
6. **N3 `1100` (live closure 2026-12-26, §12):** identity/tree hashes,
   real-`kheaders` module/cred probes, `ab35808` module rebuilds, ext4 labels,
   SELinux policy equality and corrected update/switch scripts are closed;
   `live_selinux_tool` is now `True` after the live slot-1 boot,
   `status`/`enable`/`disable`/`restore` closure (Enforcing, dmslice absent,
   slice zeroed/verified). LK plaintext radio parity, strict SDR bring-up,
   active-`pwr` read/restore, `19/31` and packaged-TA checks remain blocked by
   the missing host UART serial device and lack of a validated 1100 hook/radio
   profile; the minimal campaign returned to slot 2/`1300` and restored slot 1
   to `1000` (§12).

## 5. Reproduce the offline checks

```sh
# Build/verify both modules for any profile without dmslice or mke2fs:
tools/root/n3_selinux_build.sh --target n3-1000 --modules-only --out /tmp/odji-build

# Six-target real kheaders cred-layout and module-layout checks (paths as in the table):
OPENDJI_KHEADERS_N3_0900=<n3-0900-kheaders.ko> \
OPENDJI_KHEADERS_N3_1000=<n3-1000-kheaders.ko> \
OPENDJI_KHEADERS_N3_1100=<n3-1100-kheaders.ko> \
OPENDJI_KHEADERS_N3_1300=<n3-1300-kheaders.ko> \
OPENDJI_KHEADERS_G3_1400=<g3-1400-kheaders.ko> \
OPENDJI_KHEADERS_G3_1600=<g3-1600-kheaders.ko> \
python3 -m unittest tools/root/tests/test_n3_selinux_module.py \
  tools/kernel/test_build_kernel_module.py -v

# Existing archive helpers:
python3 tools/kernel/dji_config_matrix.py matrix \
  --build n3-0900=<n3-0900-kheaders.ko> --build n3-1000=<n3-1000-kheaders.ko> \
  --build n3-1100=<n3-1100-kheaders.ko> --build n3-1300=<n3-1300-kheaders.ko> \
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
  cover both outcomes. This was live-verified on the G3 SD-OS pivot and again on
  the stock G3 Enforcing pivot (§7) and N3 `1000` (§8).
- Limitations: SD-OS Permissive does not prove stock Enforcing `su`/`dji_services`
  policy, and SD-OS G3 lacks `dji.prop.external_version`; target identity now
  uses device+build, `g3-1600` and `g3-1400` were subsequently live-enabled in
  §9/§10. No G3 carrier/module load, dmslice install, vendor slice zero check,
  stock zram swap or LSM-wall comparison was performed in this SD-OS session;
  the stock Enforcing carrier audit/probe is separately recorded in §7, the
  runtime toggle/LSM comparisons in §9/§10. G3 `1600` raw `plat_sepolicy.cil`
  is absent from the extracted tree; G3 `1500` has no public artifact (only the
  `ODJI-sd-builder` metadata profile, no firmware included).
- Host checks after these changes: `test_n3_selinux*.py` 139 tests (138 OK + 1
  optional `kheaders` skip), `tools/rescue` 9 tests (added to CI),
  `tools/field/tests` 21 tests, `tools/kernel` 78 tests (22 skipped) and
  `check_docs.py` 198 Markdown files. Rescue tool fixes remain host-tested until
  the next N3 live session.

## 7. Stock G3 Enforcing carrier audit, vendor write and probe module load (LIVE, 2026-12-23)

| Field | Value |
|---|---|
| Device / build | G3 `e3t_zv902`, fw `01.00.16.00`/`38460`, kernel `5.4.123-rt59-g4d0cc6697013-ab38460`; active boot slot `1` (`androidboot.slot_suffix=1`, `androidboot.active=00010000`), `ro.boot.selinux=enforcing` |
| Boot / access | Stock internal-eMMC boot from the SD-OS (`G3SDADB`) state: DUML `target 0x1b`, `cmd_set 0x07`, `cmd_id 0x64`, payload `[0x01]` enabled root ADB at ~15 s (no SELinux permissive call), and `/data/.g3_sd_boot_disabled` was planted via root ADB at ~16.7 s so the Second Sight autoboot proxy stayed on stock. Root shell `uid=0 u:r:su:s0`. The marker was removed and the unit rebooted through the `sys_perf` `dji_services` shell (`busybox sync; busybox reboot -f`, `sys_boot` allowed), returning to `G3SDADB` SD OS (`init_rc=/sdsvc.x`, Permissive, `/vendor` on `mmcblk1p4` `ro`) |
| Method | Under a shared host `flock`, read-only ADB queries, harmless `sys_perf_transport` pivot (16 hooks, loopback-forwarded TCP shell), temporary two-domain `/vendor` flat-file write, read-only raw vendor-slot dumps, and an inactive-vendor-slice `dmslice` carrier + G3-built GPL v2 `opendji_probe.ko` load/unload. No `/system`, boot-chain, RPMB, env or `/vendor` write was left behind |
| Evidence | **LIVE** on stock G3 `1600` Enforcing. Raw logs, host-built probe artifacts and the 144 MiB `vendor_active_p15.img`/`vendor_inactive_p16.img` backups are outside the repository under `/home/lenny/.opendji-safe/g3-stock-carrier-audit-20261223/` (key logs: `su_baseline*.txt`, `sys_perf_stock_enforcing.txt`, `vendor_write_probe.txt`, `carrier_module_probe.txt`, `g3_storage_check.txt`, `final_stock_snapshot.txt`, `reboot_to_sd_os.txt`) |

**Read-only stock Enforcing access matrix (LIVE):**

- `su` (`uid=0 u:r:su:s0`): `CapInh=0`, `CapPrm=CapEff=CapBnd=0000003fffffffff`,
  `CapAmb=0`, `NoNewPrivs=0`, `Seccomp=0`; selinuxfs reads
  (`/sys/fs/selinux/enforce` and the `/sys/fs/selinux` directory) were denied.
  Readable: `getprop ro.boot.selinux=enforcing`,
  `/proc/cmdline` (`androidboot.selinux=enforcing`), `/proc/self/mountinfo`,
  `/proc/mounts`, `/proc/partitions`, `/proc/sys/kernel/kexec_load_disabled=0`,
  `/proc/sys/kernel/perf_event_paranoid=2`; `/data/local/odji` is `0777` and
  readable. Denied: `/proc/uptime`, `/proc/version`, `/proc/kallsyms`,
  `/proc/iomem`, `/proc/modules`, `/proc/swaps`,
  `/proc/sys/kernel/{modules_disabled,kptr_restrict,dmesg_restrict}`, `dmesg`,
  `/sys/kernel/debug`, `/sys/block/zram0/{disksize,comp_algorithm}`,
  `/dev/block/zram0` and `/data/local/tmp`. This corrects the earlier blanket
  note that `/proc/mounts` was denied to `su`: on this stock `1600` boot it was
  readable.
- `ps -A` from `su` could not `getattr` `dji_services` `/proc/<pid>` entries
  (`avc: denied { getattr } ... scontext=u:r:su:s0 tcontext=u:r:dji_services:s0
  ... permissive=0`), so it listed no `dji_*`/`sys_perf_monitor` processes (278
  lines, 0 matches), while the `dji_services` shell listed 23 matching `dji_*`/
  `sys_perf` processes including `dji_sys`, `dji_glasses`, `dji_media_server`,
  `dji_camera3` and `sys_perf_monitor`.
- `su` read `/dev/block/mmcblk0p16` read-only (one-block `dd` and the 4 MiB
  slice read/hash worked) but could not open `mmcblk0p16` read-write
  (`Permission denied`); `dji_services` read `/dev/block/mmcblk0p15` and `p16`
  and could open inactive `mmcblk0p16` plus its `vendor_2` alias read-write
  (`exec 3<>...` rc=0, no bytes written). Root ADB `adb push` to
  `/data/local/odji` worked in this context (the dmslice staging file and
  4 MiB probe image were pushed there; removed after use).

**Harmless `sys_perf` pivot, mounts and zram (LIVE):**

- The 16-hook pivot took ~42.7 s on the stock profile and returned a root TCP
  shell as `uid=0 u:r:dji_services:s0` with full capabilities,
  `getenforce=Enforcing`, `/sys/fs/selinux/enforce=1`, `policyvers=131`,
  `modules_disabled=0`, `kexec_load_disabled=0`, `kptr_restrict=0`,
  `dmesg_restrict=0`, `perf_event_paranoid=2`. In `dji_services`: `/proc/modules`
  listed loaded modules with addresses, `/proc/iomem` was readable,
  `/proc/kallsyms` still read 0 bytes, `/sys/kernel/debug` was mostly readable
  (only `wakeup_sources` denied), `dmesg` was readable. The shell wrote/read/
  removed `/data/local/odji/odji_stock_probe.txt` and
  `/blackbox/system/sys_perf/0/odji_probe`; hooks, TCP 4444 listener and host
  forward were removed.
- Stock `zram` is active swap, not a free carrier: `/proc/swaps` showed
  `/dev/block/zram0` `partition` size `153596` KiB, used `93696` KiB, priority
  `100`; `/sys/block/zram0/disksize=157286400`, `comp_algorithm=... [lz4]`,
  `size=307200`, and `/dev/block/zram0` existed. `/vendor` was `ro` on
  `/dev/block/mmcblk0p15` (17 top-level entries, `build.prop` `ec214126…`, proxy
  `gps.default.so` `7c9910f1…` and stock `gps.default.stock.so` `57a7043d…`);
  `/system` was `ro` on `/dev/block/dm-0`; `/dev/device-mapper` and
  `/dev/mapper/control` existed. `dji.prop.external_version` was **absent**;
  `ro.product.device=e3t_zv902`, `ro.build.version.incremental=38460`,
  `ro.dji.build.version=10.00.67.17`.
- Raw vendor slots read and preserved outside the repository: active p15
  `vendor_active_p15.img` 150,994,944 B SHA-256
  `f561be42b0ea20ce47b71b099880b1f677a5a56717e65e9902b8ff0c85a23675` (ext4
  36,864×4 KiB blocks, free 21,715 / 84.82 MiB, group-0 used 11,111, free tail
  from 46.0 MiB; `build.prop` fingerprint `38460`); inactive p16
  `vendor_inactive_p16.img` same size SHA-256
  `bc17ea35756e4940858d9b3e1ce0b86af04094313cbc21afdb29885c1abb20c3` (free
  22,552 / 88.09 MiB, group-0 used 10,302, free tail from 42.46 MiB; fingerprint
  `32055`, i.e. the older G3 `1400` vendor). Both are clean ext4 (UUID
  `57f8f4bc-abf4-655f-bf67-946fc0f9f25b`), and the 4 MiB slice at 124 MiB (start
  sector 253,952, 8,192 sectors) is bitmap-unused and all-zero in both
  (SHA-256 `bb9f8df61474d25e71fa00722318cd387396ca1736605e1248821cc0de3d3af8`).

**Carrier write and labelled-ext4 G3 module load (LIVE, stock Enforcing):**

- Two-domain `/vendor` write: `su` remounted `/vendor` `rw` (`rc=0`); the
  `dji_services` shell created, read back and removed `/vendor/odji_stock_probe.tmp`
  (30 B); `su` remounted `/vendor` `ro` (`ro_ok`). `/vendor` stayed `ro` with
  `build.prop` `ec214126…` and 17 entries; the raw active-slot backup was taken
  before the test.
- `dmslice`/carrier: installed `/vendor/n3_selinux_dmslice` (42,584 B, MD5
  `a912df799ae4f9bd53a09a2c2495f9e3`, SHA-256 `2859ad45…`) via the two-domain
  push; it refused mounted active `/dev/block/mmcblk0p15` and
  `/dev/block/by-name/vendor` (`is mounted, refusing`, rc=1). Inactive p16 slice
  at 124 MiB was read as all-zero, written with a 4,194,304 B `n3_selinux`-labelled
  probe ext4 image
  (`d1625268cdf3328a72654f7bcb44612d0474fe3562426a6c14d10d09193a9a24`) and
  SHA-256-verified. `dmslice` mapped `/dev/block/dm-1`; `dji_services` mounted it
  `ro,noload,nodev,nosuid` (`EXT4-fs (dm-1): mounted filesystem without journal.
  Opts: noload`), and the probe file appeared as
  `u:object_r:system_file:s0`.
- G3-built `opendji_probe.ko` (3,504 B, SHA-256
  `3063ce3ab6e4e94a6f94a0f8af7b7f361c19f0b855b39903b79b847cf089ad49`, GPL v2,
  vermagic `5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64`,
  zero undefined symbols) loaded from the labelled carrier as `dji_services`
  (`insmod_rc=0`): `/sys/module/opendji_probe` existed and `/proc/modules`
  showed `opendji_probe 16384 0 - Live ... (O)`; `rmmod_rc=0` removed both
  entries. The same file from `/data/local/odji/opendji_probe.ko`
  (`system_data_file`) was denied (`insmod: Permission denied`, rc=1; `avc:
  denied { module_load } ... tcontext=u:object_r:system_data_file:s0
  permissive=0`). Kernel taint stayed `4096` (already tainted at boot by stock
  out-of-tree modules).
- Cleanup: slice zeroed and read back as `bb9f8df6…`; `sha256sum
  /dev/block/mmcblk0p16` matched the pre-test backup `bc17ea35…`; dmslice, mount
  point, dm-1, staging image/probe files and `/vendor/odji_stock_probe.tmp` were
  removed; `/vendor` `ro` with 17 entries; no probe module; no TCP 4444 LISTEN,
  no hook files/host forward; marker removed and device returned to `G3SDADB`
  SD OS. `/system`, boot/RPMB/env and active-vendor content were not changed
  beyond the temporary `/vendor` files (original `build.prop` hash and 17-entry
  directory restored).

**Limitations / still open at this 2026-12-23 step:** G3 runtime-permissive
`n3_selinux.py enable`/`disable` (loading the `n3_selinux_mod` toggle itself)
and the LSM-wall comparison under Permissive (ps/shm/connect/reboot/block/
dmesg/ptrace) were closed live on 2026-12-24 (§9); G3 `1400` was not separately
audited live (the inactive vendor slot is a `32055` build); G3 `1500`/`35808`
has no public artifact (only an `ODJI-sd-builder` metadata profile, no
firmware included). `dji.prop.external_version` is absent on live G3 `1600`
stock and SD OS; target selection now keys device+build and warns on the absent
runtime property, and `g3-1600` is live-enabled after §9 (2026-12-24). Host
verification for this follow-up: G3 `opendji_probe.ko` built/verified with
`build_kernel_module.py`; probe image `e2fsck -fn` clean with
`security.selinux=u:object_r:system_file:s0`; docs/flow checks run after these
edits.


## 8. N3 1000 live validation (2026-12-23)

| Field | Value |
|---|---|
| Device / build | N3 `e3t_zv300`, build `32056`, Android 9, `ro.dji.build.version=10.00.62.24`, active slot `slot_suffix=1`, `androidboot.selinux=enforcing`, boot_id `12a92066-f075-45d4-8086-d1be31aeb16c` |
| Method | **LIVE** stock Enforcing N3 `1000` validation: DCS file-server/tar root entry (see [n3-permaroot-hunt §9](n3-permaroot-hunt.md#9-live-dcs-tar-traversal-root-entry-n3-1000-2026-12-23)), fresh env/vendor backups, `n3_selinux.py --target n3-1000 status/enable/disable/restore` with the `sys_perf` transport, one-shot `dji_services` capability/EXT_CSD capture, and post-run cleanup. No `/system`, boot, RPMB/OTP/efuse or persistent property writes; `/vendor` stayed `ro` except during the tool's remount for dmslice install/removal |
| Evidence | Raw logs and backups under `/home/lenny/.opendji-safe/n3-1000-live-20261223/{logs,backup}/` |

**Identity and preflight (LIVE):** `ro.product.device=e3t_zv300`,
`ro.build.version.incremental=32056`, `ro.build.display.id=e3t_zv300-userdebug 9
PD1A.180720.031 32056 test-keys`, `/proc/cmdline` `androidboot.slot_suffix=1`,
`androidboot.active=00010000`, `androidboot.selinux=enforcing`;
`dji.prop.external_version` is **stale `01.00.09.00`** (upgrade-stack runtime
property), while `/system/build.prop` md5 `e9cf9ace…` and `/vendor/build.prop`
md5 `92367153…`/SHA-256 `57552aca…` match build `32056`. Preflight backup:
active `mmcblk0p15` (fw1000 vendor, `ap.img=317344 B`, `l1c.img=647072 B`)
SHA-256 `7d1c8638…`, inactive `mmcblk0p16` SHA-256 `0bf9703e…` (matching the
earlier 19-partition N3 backup), fresh env image SHA-256 `d4b452fa…` (differs
from the older pre-flip backup `c0110441…`), `panic` `b1dcfe03…`; fresh EXT_CSD
read as `dji_services` (10,214 B, `PARTITION_CONFIG=0x48`,
`SEC_COUNT=0x00e90000`).

**Target-selection fix and live tool flow (LIVE):** the pre-fix tool rejected
the live device (`version='01.00.09.00'` vs expected `01.00.10.00`). Target
selection now keys `ro.product.device` + `ro.build.version.incremental` and
warns on runtime version mismatch; host tests in
`tools/root/tests/test_n3_selinux.py` cover stale and absent runtime versions
(94 tests OK in that file). Live `status` (64.3 s) returned `dji_services:
Enforcing`, `adb su: Enforcing (su read denied)`, `dmslice: absent`; `enable
--yes` (56.8 s) printed the stale-version warning and `SELinux: Permissive`;
`disable` (40.8 s) returned `SELinux: Enforcing`; `restore` (55.7 s) printed
`restored: vendor slice zeroed and verified, dmslice removed`; final `status`
(67.3 s) returned `Enforcing`/`dmslice absent`.

**`sys_perf` shell and dmslice/module evidence (LIVE):** the 16-hook pivot
started the loopback-forwarded `dji_services` shell in 36.7–40.7 s (one later
session 5.5 s). Shell: `uid=0(root) context=u:r:dji_services:s0`,
`CapInh=0`, `CapPrm=CapEff=CapBnd=0000003fffffffff`, `NoNewPrivs=0`,
`Seccomp=0`, `getenforce=Enforcing`, `enforce=1`, `policyvers=31`,
`modules_disabled=0`, `kexec_load_disabled=0`, `kptr_restrict=0`,
`dmesg_restrict=0`, `perf_event_paranoid=2`, `kallsyms=0 B`, `iomem=3277 B`,
`modules=19`, `dmesg=414,546 B`, `/sys/kernel/debug` 75 entries,
`ktop_enable=1`. After `enable`: `/vendor/n3_selinux_dmslice` 42,584 B mode
755 md5 `a912df799ae4f9bd53a09a2c2495f9e3`, `/vendor` `ro` 15 entries; inactive
p16 slice at 124 MiB SHA-256 `e5514f76…` (host `n3_selinux.img`), ext4 label
`n3_selinux`; `su` read `/sys/fs/selinux/enforce` = `0`, `getenforce`
`Permissive`; no module left loaded, no dm/mount/stage residue. After `disable`
`su` reads were denied again (Enforcing), dmslice/slice remained. After
`restore`: slice SHA-256 equals the all-zero 4 MiB hash
`bb9f8df61474d25e71fa00722318cd387396ca1736605e1248821cc0de3d3af8`, p16 raw
SHA-256 back to `0bf9703e…`, dmslice and stage absent, `/vendor` `ro` 14
entries, `build.prop` SHA-256 unchanged; active p15 raw SHA-256 changed to
`fa88004f…` from ext4 metadata create/delete of dmslice (entries/props
unchanged). Boot_id/slot/selinux unchanged; no `/system` writes.

**Cleanup (LIVE):** DCS files in `/data/export/{exported,exist,imported}`
removed (all empty), `/blackbox/upgrade/odji_{probe.txt,test.bin,stage.tar}`
removed, `/data/dji/b.sh` and lock removed, all `sys_perf` hooks removed
(0 remaining), no TCP 4444 listener, no `adb forward`, no dmslice/stage/slice
image; `/data/local/tmp/odji` was not staged for the Phase 6 SELinux flow
(it was later used and removed for the Phase 5.1 radio dump/A-B). Phase 5.1
SDR dry-run on this unit recorded distinct fw1000 radio images (`za530_lite`
`ap.img=317344 B` md5 `9c06b4b1…`, `l1c.img=647072 B` md5 `ceb95f5d…`);
that follow-up was then completed on 2026-12-23 with live LK plaintext dump,
`TARGET_N3_1000` hook profile, host16 daemon sync/async A/B and forced
post-stream stall follow-up, then stock radio restore and cleanup — see
[N3 SDR baseline §9](../sdr/n3-sdr-baseline.md#9-live-n3-1000-radio-plaintext-hook-profile-and-daemon-async-ab-2026-12-23).


**Rollback to `0900` slot 2 (LIVE, 2026-12-23):** after the SDR follow-up
tracks were exhausted, fresh env/boot backups and slot-2 verification preceded
the `dji_services` slot switch (`unrd` active/bootable/successful updates and
`mmc_utils bootpart enable 2 1 /dev/block/mmcblk0`), readback
`PARTITION_CONFIG=0x50`/boot bits 2, and dji_services reboot. Post-reboot
verified build `29024`/fw `01.00.09.00` slot 2 Enforcing, slot 2 active 1/1/1,
counters 0, `/vendor` `ro` 14 entries, internal radio `2ca3:1020` 5000M, no
dmslice/stage/TCP 4444/forward/hooks, and root ADB restored via `19/31` `e8` +
`boot-adb.sh`. The initial 16-hook transport attempt failed because
`sys_perf_monitor` sort/delete ordering dropped hook names that resolved to
index 0 when the active dir held 8 logs; the rollback used a single hook with
a `#.5` sort comment (live-verified), and `sys_perf_transport.py` gained a
`#.9999` tail (host-tested). Details and evidence:
[N3 SDR baseline §12](../sdr/n3-sdr-baseline.md#12-n3-1000--0900-rollback-and-sys_perf-hook-ordering-2026-12-23).

## 9. G3 1600 runtime-permissive toggle and LSM-wall comparison (LIVE, 2026-12-24)

| Field | Value |
|---|---|
| Device / build | G3 `e3t_zv902`, fw `01.00.16.00`/`38460`, kernel `5.4.123-rt59-g4d0cc6697013-ab38460`; active boot slot `1` (`androidboot.slot_suffix=1`, `androidboot.active=00010000`), `ro.boot.selinux=enforcing`; `dji.prop.external_version` absent |
| Boot / access | Stock internal-eMMC boot from `G3SDADB` SD OS; `/data/.g3_sd_boot_disabled` marker planted after DUML `target 0x1b`, `cmd_set 0x07`, `cmd_id 0x64`, payload `[0x01]` enabled root ADB; root shell `uid=0 u:r:su:s0`; harmless 16-hook `sys_perf` shell started in ~30.5 s as `uid=0 u:r:dji_services:s0` |
| Method | Under a shared host `flock`, the target-built `ab38460` one-shot modules/ext4 image and G3 `dmslice` were used through `n3_selinux.py` `cmd_status`/`cmd_enable`/`cmd_disable`/`cmd_restore` while keeping the same `sys_perf` shell; `su` and `dji_services` were probed under stock Enforcing and runtime Permissive (small NDK r27c dynamic PIE probes in `/data/local/odji/odji-perm` for SysV shm, DUSS abstract sockets, read-only ptrace, and non-restart `reboot()` permission checks). A fresh 16 MiB `mmcblk0p3` (`panic`) backup was written/restored/verified byte-exact; live `n3_selinux.py status` auto-detected `g3-1600`; cleanup removed helper/slice image/hooks/listener/forward/probes, removed the boot marker, and rebooted via the `dji_services` shell back to `G3SDADB` SD OS. No `/system`, boot-chain, RPMB, env, OTP/efuse, slot-switch or active-vendor content rewrite; no G3 `1400` boot |
| Evidence | **LIVE** stock G3 `1600` Enforcing + runtime Permissive. Raw logs/artifacts outside repo under `/home/lenny/.opendji-safe/g3-permissive-live-20261224/` (`logs/live_session.txt`, `logs/live_session_supplement.txt`, `logs/stock_boot_marker_race.log`, `logs/cli_status_g3_1600.txt`, `logs/reboot_to_sd_os.txt`; `build/`; `probes/`; `panic_p3_before.img`) |

**Build and tool flow (LIVE):**

- Host `n3_selinux_build.sh --target g3-1600` built both 3,504 B modules
  (`n3_selinux_permissive.ko` SHA-256 `031f0266…`, `n3_selinux_enforcing.ko`
  `c7c35d94…`; exact `ab38460` vermagic) and a 4,194,304 B ext4 image
  `a2c091e3…` with `security.selinux=u:object_r:system_file:s0` on `/` and both
  modules (`e2fsck -fn` clean). The live dmslice was built dynamically with NDK
  r27c (`cb714550…`, 10,256 B) because a `-static` NDK r27c build aborts on
  Android 9 with `executable's TLS segment is underaligned: alignment is 8 ...
  needs to be at least 64 for ARM64 Bionic`; it ran from `/vendor` as
  `dji_services` through `sys_perf` install.
- Baseline `cmd_status`: `dji_services: Enforcing`, `adb su: Enforcing (su
  read denied)`, `dmslice: absent`. `cmd_enable` installed
  `/vendor/n3_selinux_dmslice` via the two-domain `su` rw + `dji_services`
  copy/rename/chmod + MD5 verify path, mapped/wrote the inactive p16 slice at
  124 MiB (`/dev/block/dm-1`), mounted the labelled ext4 image, loaded
  `n3_selinux_permissive.ko` and printed `SELinux: Permissive`. dmesg:
  `n3_selinux_mod: module license 'MIT' taints kernel.`,
  `enforcing=0 old_enforcing=1 ... lsm=selinux res=1`,
  `received setenforce notice (enforcing=0)`; taint `4096 -> 4097`. No module
  remained loaded.
- `cmd_disable` loaded the enforcing module and printed `SELinux: Enforcing`;
  `dji_services` read `Enforcing`/`enforce=1`, `su` selinuxfs reads were denied
  again, and `reboot_probe` returned to `EPERM`; dmesg logged
  `enforcing=1 old_enforcing=0`. `cmd_restore` printed `restored: vendor slice
  zeroed and verified, dmslice removed`; final `cmd_status`: `Enforcing`,
  `adb su: Enforcing (su read denied)`, `dmslice: absent`.
- Live CLI `n3_selinux.py status --serial 987654321ABCDEF` auto-selected
  `g3-1600` with the `dji.prop.external_version=''` warning and printed
  `dji_services: Enforcing`, `adb su: Enforcing (su read denied)`, `dmslice:
  absent`; hooks/listener/forward were cleaned.

**Enforcing vs Permissive LSM-wall comparison (LIVE, same boot):**

| Surface | Stock Enforcing | Runtime Permissive |
|---|---|---|
| SELinux mode | `dji_services`: `getenforce=Enforcing`, `enforce=1`, `policyvers=31`; `su`: `getenforce`/selinuxfs reads denied | `su` and `dji_services`: `Permissive`, `enforce=0`, `policyvers=31`; AVCs logged with `permissive=1` |
| Capabilities / namespaces | `su` full `CapPrm=CapEff=CapBnd=0000003fffffffff`, `NoNewPrivs=0`, `Seccomp=0`; `/proc/1` vs `/proc/self` readlinks: `pid:[4026531836]`, `mnt:[4026531840]`, `user:[4026531837]` | Same full caps/no seccomp; `su` and `dji_services` list the same PIDs (`dji_sdrs_agent` 336, `sys_perf_monitor` 2249); no namespace change across the toggle |
| `ps -A` / `/proc` | `su` `ps -A` 279 lines, 0 `dji_`/`sys_perf` matches; `/proc/2249` `comm`/`attr`/`ls` denied; `dji_services` listed 23 matching `dji_*`/`sys_perf` processes | `su` `ps -A` 318 lines including `dji_*`/`sys_perf`; `/proc/2249/comm=sys_perf_monito`, attr `u:r:dji_services:s0` |
| SysV shm `0xDA000000` | `su` `shmget` denied (`EACCES`) for size 0 and 4,208,640; `dji_services` `/proc/sysvipc/shm` key `-637534208` shmid 0 size 4,208,640 nattch 23 | `su` `shmget` returns id 0, size 4,208,640, mode `0666`, uid 0, cpid 336, nattch 23; same existing segment as `dji_services` |
| DUSS abstract sockets | `su` saw 23 `/duss/mb/*` entries in `/proc/net/unix`; 8 attempted `connect()`s all `EACCES` | 8 attempted connects all `rc=0` `errno=0` (`0x1f06`, `0x1c07`, `0x1c05`, `0x1c06`, `0x1f00`, `0x1c03`, `0x1d02`, `0x1c04`) |
| Proc/sysctl/dmesg/debugfs/zram | `su` denied `/proc/uptime`, `/proc/version`, `/proc/kallsyms`, `/proc/iomem`, `/proc/modules`, `/proc/swaps`, `dmesg`, `modules_disabled`/`kptr_restrict`/`dmesg_restrict`, debugfs listing and zram sysfs/dev; `/proc/mounts`/partitions/cmdline, `kexec_load_disabled=0`, `perf_event_paranoid=2` readable | `su` reads uptime/version/iomem/modules/swaps/dmesg, sysctls (`modules_disabled=0`, `kptr_restrict=0`, `dmesg_restrict=0`, `kexec_load_disabled=0`, `perf_event_paranoid=2`), debugfs listing and zram (`157286400`, `lzo lzo-rle [lz4]`); `/proc/kallsyms` remains **0 bytes**; `/dev/mem` and `/dev/fmem` 4 KiB offset-0 reads returned `rc=0` in **both** modes (not a permissive-only difference; useful ranges untested) |
| Read-only `ptrace` | `su` attach to scratch `sleep` and `sys_perf_monitor` pid 2249 both `EACCES` | `su` attach/wait/getregset/peek/detach `rc=0` on scratch and pid 2249; target `sys_perf_monitor` alive after detach |
| Reboot / `CAP_SYS_BOOT` probe | `reboot_probe` (non-restart): bad magic `EPERM`, `CAD_ON` `EPERM`; CIL `su_28_0` lacks `capability sys_boot` (`dji_domain` has it) | bad magic `EINVAL` (permission passed, magic rejected), `CAD_ON` `rc=0`; no restart performed |
| Block write | `su` open `mmcblk0p3`/`p16` read-write denied (`Permission denied`); `su` could read `mmcblk0p3` 512 B | `su` open `p3`/`p16` rw `rc=0`; backed-up `p3` 512-byte zero write `rc=0` (first 512 B were already zero so no net content change); full 16 MiB `p3` restored from backup `080acf35…` and verified byte-exact |

**Final stock state before reboot (LIVE):** no `n3_selinux_mod` in `/proc/modules`;
taint `4097` until reboot; inactive p16 slice zero SHA-256 `bb9f8df6…`;
inactive p16 raw SHA-256 matched the pre-test backup `bc17ea35…`; `panic` p3
SHA-256 matched the fresh backup `080acf35…`; `/vendor` ro on
`/dev/block/mmcblk0p15` with 18 top-level entries and `build.prop`
`ec214126…`; no `/vendor/n3_selinux_dmslice`/tmp or `/data/dji/n3_selinux.img`
staging; helper and probes removed; hooks 0, TCP 4444 closed, no host forward;
marker removed, rebooted via `dji_services` `busybox sync; busybox reboot -f`,
and `G3SDADB` SD OS returned (`/sdsvc.x`, Permissive, `/vendor` on `mmcblk0p4`
ro). Active vendor raw p15 SHA-256 `ab609fa1…` differed from the older
2026-12-23 backup `f561be42…`; `/vendor/tinkerglass` (mtime `2026-12-23 23:53`,
before this session) was already present and not touched, and temporary dmslice
create/remove updates ext4 metadata; stock `build.prop` hash and vendor content
entries were unchanged.

**Limitations / still open:** single G3 `1600`/38460 unit; the G3 `1400` live
audit that was open at this step was completed in §10; G3 `1500`/`35808`
has no public artifact (local recheck 2026-12-24 found only the
`ODJI-sd-builder` metadata profile, no firmware included); actual `reboot`
under `su` was not executed (non-restart probe only); `/dev/mem` offset-0 read
was already allowed under Enforcing and does not establish any new memory-write
primitive; direct tmpfs/`system_data_file` `insmod` under G3 Permissive and a
passive GPL kprobe module were not tested. Host verification after the code
update: `tools/root` 144 tests (143 OK + 1 optional `kheaders` skip) at this
step (145 after §10); `check_docs.py` and flow checks run after these edits.

## 10. G3 1400 live audit, slot-2 runtime-permissive/LSM and slot-1 return (LIVE, 2026-12-24)

| Field | Value |
|---|---|
| Device / build | G3 `e3t_zv902`, fw `01.00.1400`/`32055`, `ro.dji.build.version=10.00.62.24`, Android 9; kernel `5.4.123-rt59-g9f5c230d0af7-ab32055` (`#4 SMP PREEMPT_RT Tue Jun 9 03:44:53 CST 2026`); active slot `2` (`androidboot.slot_suffix=2`, `/proc/device-tree/firmware_b/android/`), `ro.boot.selinux=enforcing`, `dji.prop.external_version` absent |
| Slot round trip | After explicit user go-ahead for the 1400 audit, stock `1600` slot-1 preflight backups were taken to `/home/lenny/.opendji-safe/g3-1400-audit-20261224/backup/`: `env.img` 16 MiB `b4cb49a8…`, `boot0.img` 4 MiB `772eab71…` (container date `0x20261019`), `boot1.img` 4 MiB `2182387e…` (date `0x20260609` = 1400 OTA `bootarea.img`), `vendor_p15.img` 144 MiB `dcca1d67…`, `vendor_p16.img` 144 MiB `bc17ea35…` (+ `manifest_1600_pre_switch.json`). `n3_rescue.py slot switch --slot 2 --yes` (through `sys_perf` `dji_services`) set env `slot_2.status_active=1`, `slot_1.status_active=0`, both bootable/successful `1`, and EXT_CSD `PARTITION_CONFIG=0x50` (boot partition bits `2`). Slot-2 system `mmcblk0p14` raw SHA-256 `49406225…` matched offline `fw-1400zv902/ota/system.img`; env `slot_2.system_new_sha1=c2b43fa9…` and ranges matched the 1400 OTA updater-script. Rebooted stock; DUML `0x1b/0x07/0x64` enabled root ADB. After the audit, `n3_rescue.py slot switch --slot 1 --yes` restored env/EXT_CSD (`PARTITION_CONFIG=0x48`, boot bits `1`), the marker was removed, and `dji_services` reboot returned to `G3SDADB` SD OS. No firmware/system/vendor/boot-area partitions were flashed or rewritten; only env/EXT_CSD slot selection and the documented temporary inactive-slice/helper carrier were written and restored. |
| Method | Stock slot-2 1400 read-only Enforcing audit; `ab32055` target-built one-shot module/ext4 image and G3 `dmslice` through `n3_selinux.py` `cmd_status`/`cmd_enable`/`cmd_disable`/`cmd_restore`; Enforcing vs Permissive probes as in §9; fresh 16 MiB `panic` p3 backup/write/restore; live CLI `status` auto-detection; slot-1 restore and cleanup |
| Evidence | **LIVE** stock G3 `1400` Enforcing + runtime Permissive + slot-2 round trip. Raw logs/backups outside repo under `/home/lenny/.opendji-safe/g3-1400-audit-20261224/` (`logs/preflight_1600.txt`, `logs/slot_switch_to_2.txt`, `logs/reboot_to_1400.log`, `logs/live_session_1400.txt`, `logs/live_session_1400_supplement.txt`, `logs/cli_status_g3_1400.txt`, `logs/slot_switch_back_to_1.txt`, `logs/reboot_to_sd_os_final.txt`; `backup/`; `build/`; `probes/`; `panic_p3_before.img`) |

**Identity, slot-state and stock Enforcing audit (LIVE):**

- Slot-1 pre-switch checks: p15 (1600 vendor) and p16 (1400 vendor) 124 MiB
  slices were all-zero `bb9f8df6…`; p15/p16 raw hashes `dcca1d67…`/`bc17ea35…`;
  `unrd` had `boot_partition1.slot=1`, `boot_partition2.slot=2`, slot-2
  system ranges/sha1 `c2b43fa9…`; `mmc_utils` is available as `/sbin/mmc_utils`
  through `dji_services` (`su` is denied opening `/dev/block/mmcblk0`).
- Slot-2 boot identity: `e3t_zv902` `32055`/`10.00.62.24`, slot `2`,
  `firmware_b`, Enforcing, root ADB `u:r:su:s0`, marker present; `/vendor` ro
  on `/dev/block/mmcblk0p16` (17 entries, `build.prop` `8ac06fe5…`);
  `sys_perf_monitor` `c3a570eb…`, busybox `24c3ee12…`, `sys_perf_common.conf`
  `6f8bfd24…` (same as 1600); kernel `...-g9f5c230d0af7-ab32055`.
- `su` had full `CapPrm=CapEff=CapBnd=0000003fffffffff`, `NoNewPrivs=0`,
  `Seccomp=0`; selinuxfs, `/proc/uptime|version|kallsyms|iomem|modules|swaps`,
  `dmesg`, `modules_disabled`/`kptr_restrict`/`dmesg_restrict`, debugfs and
  zram sysfs/dev were denied while `/proc/mounts`, `/proc/partitions`,
  `/proc/cmdline`, `kexec_load_disabled=0` and `perf_event_paranoid=2` were
  readable; `ps -A` had 278 lines and 0 `dji_`/`sys_perf` matches; `/proc/2260`
  was denied. `dji_services` via the 16-hook `sys_perf` shell (ready in 21.6 s)
  was `Enforcing`, `enforce=1`, `policyvers=31`, full caps/no seccomp; stock
  zram active swap `153596 KiB` used `83200 KiB` priority `100`; `/proc/sysvipc/shm`
  showed key `-637534208` shmid 0 size 4,208,640 cpid 345; `/proc/net/unix`
  listed 22 `/duss/mb/*` entries. `su` rw opens of `mmcblk0p3`/`p16` were denied
  (`Permission denied`) while `p3` 512 B read worked; `/dev/mem`/`/dev/fmem`
  4 KiB offset-0 reads returned `rc=0` in both modes.

**Runtime-permissive toggle and LSM wall on `1400` (LIVE):**

- `n3_selinux_build.sh --target g3-1400` produced `ab32055` modules
  `n3_selinux_permissive.ko` `2fd73289…` and `n3_selinux_enforcing.ko`
  `b4125c56…`, 4,194,304 B image `fd9e65ff…` (`e2fsck -fn` clean,
  `security.selinux=u:object_r:system_file:s0` on `/` and both modules), and
  the same dynamic NDK r27c dmslice `cb714550…` (10,256 B).
- Baseline `cmd_status`: `dji_services: Enforcing`, `adb su: Enforcing (su
  read denied)`, `dmslice: absent`. `cmd_enable` installed dmslice into active
  p16 `/vendor`, mapped/wrote inactive p15 slice at 124 MiB (`/dev/block/dm-1`),
  mounted the labelled image, loaded `n3_selinux_permissive.ko` and printed
  `SELinux: Permissive`; dmesg showed `n3_selinux_mod: module license 'MIT'
  taints kernel.`, `enforcing=0 old_enforcing=1 ... lsm=selinux res=1`, taint
  `4096 -> 4097`, no resident module.
- Enforcing -> Permissive comparison on the same boot: `su` `ps -A` 278 -> 316
  lines with `dji_*`/`sys_perf` visible and `/proc/2260` readable
  (`comm=sys_perf_monito`, attr `u:r:dji_services:s0`; same PIDs as
  `dji_services`; `/proc/1` vs `/proc/self` readlinks `pid:[4026531836]`,
  `mnt:[4026531840]`, `user:[4026531837]` under Enforcing, unchanged by the
  toggle); `shmget(0xDA000000)` went from `EACCES` to id 0 / 4,208,640 B /
  mode `0666` / cpid 345 / nattch 22 (matches `dji_services`
  `/proc/sysvipc/shm`); 22 `/duss/mb/*` entries, 0/8 connects under Enforcing
  -> 8/8 `rc=0` under Permissive (`0x1c07`, `0x1c05`, `0x1c06`, `0x1f00`,
  `0x1c03`, `0x1d02`, `0x1c04`, `0x1c01`); read-only ptrace attach to scratch
  and `sys_perf_monitor` pid 2260 went from `EACCES` to attach/wait/getregset/
  peek/detach `rc=0` (target alive); non-restart `reboot()` probe went from
  `EPERM` (bad magic and `CAD_ON`) to `EINVAL`/`CAD_ON rc=0` (no restart);
  `p3`/`p16` rw opens went from denied to `rc=0`, with a backed-up `p3`
  512-byte zero write `rc=0` and byte-exact 16 MiB restore (`080acf35…`; first
  512 B already zero); `dmesg`/`uptime`/`version`/`iomem`/`modules`/`swaps`/
  sysctls/debugfs/zram became readable while `/proc/kallsyms` stayed 0 bytes
  and `/dev/mem`/`/dev/fmem` offset-0 reads returned `rc=0` in both modes.
- `cmd_disable` returned `SELinux: Enforcing` (dmesg `enforcing=1
  old_enforcing=0`; `su` selinuxfs reads and rw opens denied again;
  `reboot_probe` `EPERM`); `cmd_restore` printed `restored: vendor slice
  zeroed and verified, dmslice removed`; live CLI `n3_selinux.py status`
  auto-detected `g3-1400` with the absent runtime property warning and printed
  `Enforcing`/`dmslice: absent`. `g3-1400` is now live-enabled
  (`live_selinux_tool=True`).

**Cleanup and return (LIVE):** p14 system raw SHA remained `49406225…`;
inactive p15 raw SHA matched the pre-switch backup `dcca1d67…` and its slice
read zero `bb9f8df6…`; active p16 raw SHA was `72378419…` at 1400 boot
(pre-test) and `782b8336…` post-test (boot/helper ext4 metadata drift), while
`build.prop` `8ac06fe5…` and 17 entries were unchanged; `panic` p3 matched
`080acf35…`; both p15/p16 slices read zero; no `n3_selinux_mod` in
`/proc/modules` (taint `4097` until reboot); no `/vendor/n3_selinux_dmslice`/
tmp or `/data/dji`/`/data/local/odji` staging; hooks 0, TCP 4444 closed, no
host forward; marker present. `n3_rescue.py slot switch --slot 1 --yes`
verified env active slot 1 / `slot_2.status_active=0` and EXT_CSD
`PARTITION_CONFIG=0x48` (boot bits 1); marker removed; `dji_services` reboot
returned `G3SDADB` SD OS (`/sdsvc.x`, Permissive, build `38460`, `/vendor` on
`mmcblk0p4` ro, no marker/listener/forward).

**Limitations:** single G3 unit; active p16 raw drift is ext4 metadata from
boot/temporary helper (content/`build.prop`/17 entries unchanged); actual
`su` reboot was not executed (non-restart probe only); `p3` first 512 B were
already zero; direct tmpfs/`system_data_file` `insmod` under G3 Permissive and
a passive GPL kprobe module were not tested; G3 `1500`/`35808` has no
public artifact (only the `ODJI-sd-builder` metadata profile, no firmware
included); G3 `1400` production kernel remains unavailable offline (only
`kheaders.ko`/`Image_k2`). Host verification: `tools/root` 145 tests (144 OK +
1 optional `kheaders` skip), `check_docs.py` and flow checks run after these
edits; backups retained outside the repository.

---

## 11. N3 1300 live validation: A/B flash, DCS root, permissive toggle (LIVE, 2026-12-24)

| Field | Value |
|---|---|
| Device / build | N3 `e3t_zv300`, 1300 OTA build `38448`, active slot 2, kernel `5.4.123-rt59-g4d0cc6697013-ab38448`, Enforcing |
| Evidence | `/home/lenny/.hermes/cache/scratch/opencode/n3-1300-tee/` logs `35-44`, pre-flash backups under `23-pre1300-backup/` |

**Flash (LIVE):** the 1300 2805 OTAZIP was decrypted/verified with the slot-1
1000 TA (`dji_fw_verify`), copied to `/data/odji_1300_ota.zip`, and verified
again by `dji_update_engine` (AOSP whole-file signature against `/res/keys`,
anti-rollback pass). `dji_update_engine` then failed at
`Can't run /tmp/update-binary (Permission denied)` because the extracted file
inherits `u:object_r:dji_services_tmpfs:s0` and `dji_services` has no
`execute` on that label (AVC denial confirmed; `boot.mode=recovery` reboot had
not started recovery either). Workaround: a host-built 8 MiB ext4 image
holding the OTA `update-binary` labelled `system_file` was written to the
backed-up `panic` partition, mounted read-only at `/dev/odji_mnt` as
`dji_services`, and run as `update-binary 3 <fd> /data/odji_1300_ota.zip`.
The updater wrote `system_2`/`vendor_2`/`normal_2`/`tos_2`/`scp_2` and
`bootarea.img` (boot2), verified all ranges, and saved the 1300 `slot_2`
hashes. The engine's post-success steps were replicated (`setBootForceRo`,
`slot_2.status_active/bootable=1`, `slot_1.status_active=0`,
`mmc_utils bootpart enable 2 1`); `PARTITION_CONFIG=0x50`. `panic` was
restored byte-identical (`b1dcfe03…`). After reboot: build `38448`, slot 2
active/bootable/successful `1/1/1`, slot 1 `0/1/1` fallback intact, root ADB
`u:r:su:s0` restored through DCS `odji1300a.tar` + sys_perf hooks (a reused
filename `odji1000.tar` returned `0xf2` on block upload; fresh name worked).

**Permissive (LIVE):** added `n3-1300` to `target_profiles.py` and
`n3_selinux_build.sh` with vermagic `...g4d0cc6697013-ab38448`; built both
modules with host clang and a labelled 4 MiB image (the 42,584 B Zig/musl
dmslice was reused; NDK r27 `-static` dmslice had `PT_TLS p_align=8` and was
rejected by Android 9 Bionic as underaligned). `n3_selinux.py status` ->
`Enforcing`/`dmslice absent`; `enable --yes` -> `SELinux: Permissive`,
`/sys/fs/selinux/enforce=0` readable from `su`; `disable --yes` ->
`SELinux: Enforcing`; `restore --yes` -> slice zeroed/verified, dmslice removed,
`/vendor` `ro` (`mmcblk0p16`, 14 entries). `test_n3_selinux.py` 94 tests OK;
`test_n3_selinux_module.py` 20 OK (1 optional kheaders skip). Runtime
`dji.prop.external_version` remains stale `01.00.09.00` (warned only).


---

## 12. N3 1100 preparation and live closure (offline 2026-12-24; live 2026-12-26)

| Field | Value |
|---|---|
| Build / kernel | `e3t_zv300` build `35808`, `ro.dji.build.version=10.00.62.25`, kernel `5.4.123-rt59-g9f5c230d0af7-ab35808` |
| Live boot (2026-12-26) | Slot 1 active `1/1/1`, boot_id `0d7d38c4-282e-4664-9318-281ac8236682`, `/vendor` p15 `ro` 14 entries, `Enforcing`, root ADB `u:r:su:s0` (DCS tar + sys_perf), mute loop alive / `pwm1` absent; slot 2/`1300` `0/1/1` fallback preserved; `EXT_CSD=0x48`; panic `b1dcfe03…`; boot `force_ro=1/1`; active `za530_lite` CP-NVRAM md5 `fbec5604f06d280626eb5e787d636b95` (drift from 1300 `8fc140d6…`), inactive `wa020` unchanged `1b66394c…` |
| Live evidence | `/home/lenny/.opendji-safe/n3-workplan-20261226/` (`10`–`25-*`, fresh pre-1100 21-partition backup under `backup/`, full update/status logs `16-1100-*`, SELinux closure `20`–`25-*`) |
| Artifacts | prep `/home/lenny/.hermes/cache/scratch/opencode/n3-1100-prep/README-1100-prep.md`; repo corrections `tools/root/n3_1100_update.sh`, `tools/root/n3_1100_switch_slot1.sh`; plaintext `~/.opendji-safe/zv300/plaintext/01.00.1100/` |
| Static closure (2026-12-25) | Re-verified OTA/tree hashes and diffs, real-`kheaders` cred/module probes, `ab35808` module rebuild hashes, ext4 labels, prep-script audit and host-mocked corrected scripts; no device, ADB, USB or RF access |

**Verified static identity and tree (2026-12-25):** the plaintext OTAZIP is
223,250,405 B (MD5 `db2407541af51501c5704a9d31290174`, SHA-256
`c40895cfe999b4a621c7891a46b322f4226d8eb83e546899131076480ef4640d`), matches
`zv300.cfg.sig` `md5_unsign`, and passes `unzip -t`; build `35808`
(`e3t_zv300-userdebug 9 PD1A.180720.031 35808 test-keys`,
`ro.dji.build.version=10.00.62.25`, 2026-08-20 17:42:44 CST). It was decrypted
on N3 build `32056` (slot 1) through that unit's `1000` TA
(`c724d1eb…`; see `fw_verify.log`); the packaged `1100` TAs were not
exercised. The tree has 1,266 system files (601 ELF, 166 symlinks,
374,780,643 B) and 180 vendor files (5 ELF, 17,855,554 B), with 0 added/removed
files vs `1000`; `1000`→`1100` changes 88 system files (82 ELF: `Image_k2`,
`dji_sys`, `dji_blackbox`, `dji_glasses`, `dji_sdrs_agent`, `dji_sec`,
`dji_wlm`, 54 modules, …) and 42 vendor files (no ELF: 36 Sparrow2 containers
including `bootarea.img`, both TAs, `ss_dsp0/1.fw`, vendor `build.prop`/
`default.prop`). No `1300`-only `dji_glasses_ic`/interconnect service exists.

**Kernel/modules/artifacts:** `kheaders.ko` is 3,912,936 B, SHA-256
`fcfc81ac3ca514024c86d72d689697aae54e91a5b1d01fc07750e55623189f4e`, vermagic
`5.4.123-rt59-g9f5c230d0af7-ab35808 SMP preempt_rt mod_unload aarch64`; its
`module.h`/`cred.h`/`vermagic.h`/`asm/module.h`/`autoconf.h` headers are
byte-identical to `1000` (`utsrelease.h` `b13ae717…`). The real-header minimal
module build and the `struct cred` probe both passed against this
`kheaders.ko` (module `sizeof=0x380`, align 64, `init=0x188`, `exit=0x330`;
cred 168 B, `usage` at 0, `atomic_t.counter` at 0, only `__put_cred` undefined).
`n3_selinux_build.sh --target n3-1100 --modules-only` reproduces the staged
`ab35808` modules (`n3_selinux_permissive.ko` SHA-256 `82114b5d…`,
`n3_selinux_enforcing.ko` `4f6efb9e…`, both 3,504 B, `license=MIT`,
`name=n3_selinux_mod`, exact vermagic). The 4,194,304 B `n3_selinux.img`
(`ad8bfff5…`) is clean ext4 labelled `n3_selinux` with `/` and both modules
`u:object_r:system_file:s0`; the 42,584 B `n3_selinux_dmslice` is SHA-256
`2859ad45…` / MD5 `a912df79…`. The 8,388,608 B `odji_ota_1100.img`
(`3b15dbca…`) is clean ext4 labelled `odji_ota`, `/` and `/update-binary`
`system_file`; the embedded `update-binary` (1,768,240 B, SHA-256
`799d02eb…`) is byte-identical to the OTA `update-binary` and to `1000`/`1300`.
`dji_fw_verify` (`136476ac…`), `libfw_util*.so`, `libteec.so`,
`check_secure_debug`, `adbd`, `dji_upgrade`, `dji_network`,
`dji_config_store` (`51bc2834…`/MD5 `9157f82f…`), `dji_update_engine`
(`335be8de…`), `boot_control` (`fd27a6df…`), `unrd` (`86acf49d…`),
`mmc_utils` (`a6125aaa…`) and `busybox` (`24c3ee12…`) match `1000`/`1300`;
`/xbin/su`, `/xbin/procmem` and `test-keys` remain. The updater script writes
`/dev/block/mirror/{system,vendor,normal,tos,scp}_2`, verifies hardcoded
`range_sha1`/`range_sha1_size`, stages `bootarea.img` to `/cache`, runs
`mmc_utils bootarea update`, and resets `boot.mode`/`force_ota`/
`crash_counter`/`wipe_counter`; it does not itself pre-mark the target
unbootable or flip `active`/`PARTITION_CONFIG`.

**SELinux/config/radio:** `sys_perf_monitor` (`85bd05f0…`),
`sys_perf_common.conf` (`6f8bfd24…`), `init.e3t.rc` (`27a78ffe…`),
`init/djiconfigstore.rc` (`7a581948…`) and the SELinux set (`plat_sepolicy.cil`
`159cd277…`, `plat_pub_versioned.cil` `33f381bc…` with
`(allow dji_domain system_file_28_0 (system (module_load)))` at line 4207,
`vendor_sepolicy.cil` `75e775b5…`, `vendor_file_contexts` `71df3f74…`,
`precompiled_sepolicy` `22670700…`, `etc/file_contexts` `14e24549…`,
`etc/sepolicy.dbg` `7856e8bc…`, `plat_sepolicy_vers.txt` `28.0`) are
byte-identical to `1000`; `sys_perf_monitor` retains the unquoted
`busybox tar -zvcf %s/%s -C %s %s` sink. `dji_blackbox` changed
(`3f1c91f2…`, 570,816 B) and still contains the whitelist check strings, so
`19/31` is expected closed but was not live-tested. `1100` OTA `bootarea.img`
is SHA-256 `f55eb004…` (1,127,904 B), `normal.img` `1f022de1…`, `tos.img`
`8f0c60c5…`, `scp.img` `9e8cb8ec…`; Sparrow2 vendor `bootarea.img` MD5
`41a3edcc…`; `za530_lite` `ap.img` MD5 `68351823…` (317,344 B) / `l1c.img`
`ba479e5d…` (647,072 B); packaged TAs MD5 `4c75affc…` (09db) /
`f6c5568f…` (e91c); no plaintext `1100` AP/L1C/L1C2/LK dump exists, so radio
plaintext parity is unproven. Static vendor `pwr.bin` files are 123,248 B with
three payloads: top-level default `02d8971c…`, A `00329298…`
(`wa020`, `wa521`, `wa530`, `za530_lite`, `za530_pro`), B `b7032c1c…`
(`wa520`), matching the static `1000`/`1300` OTA trees; the live `1100` active
block is untested ([pwr tables](../sdr/pwr-tables.md)).

**Prep-script audit (read-only):** the archived draft blocker list predates a
partial update to `n3-1100-prep/manualupdate1100.sh` (SHA-256 `46188006…`,
mtime 2026-12-25 18:08). That prep copy now canonicalizes both `want` and
`mirror/system_2` with `busybox readlink -f`, checks panic backup size, uses an
EXIT trap that restores panic and verifies its SHA-256, writes the ext4 image to
`panic`, and checks `mmc_utils` rc plus `PARTITION_CONFIG`. It still does not
check `vendor_2`/`normal_2`/`tos_2`/`scp_2`, does not restore `force_ro=1` in
the trap when the updater fails, has no SHA-256/size check of the OTA ZIP or
update-binary image (or equality of panic backup and current panic), accepts
any/empty `slot_suffix` as slot 1, has no bind/EXT_CSD/fallback/`slot_switched`
preflight, does not pre-mark target `status_bootable`/`status_successful=0`,
and leaves staging cleanup incomplete. `switch_slot1_reboot.sh` lacks
`boot.mode`/counter/bind/EXT_CSD checks, sets slot 1 successful regardless, and
reboots even when `mmc_utils` fails. `dcs_root_1100_pre.py`/`post.py` differ
only by fresh tar name (`odji1100pre.tar`/`odji1100post.tar`); `odji1100root.tar`
has 16 `#.9999` hooks + `b.sh` with unique lock `odji_adb_lock_1100prep` and
`odji_adb_done`, while legacy `odji1100.tar` still uses
`odji_adb_lock_1300test` and no `#.9999` suffix; the DCS uploader hard-codes USB
`3-2/devnum` and a single N3.

**Host-tested repo corrections (not live-tested):** `tools/root/n3_1100_update.sh`
requires `--yes` and adds strict slot/bind/EXT_CSD preflight, all-five
canonical mirror-alias checks, OTA/image SHA-256+size checks, 16 MiB panic
backup equality, target `bootable=0`/`successful=0` pre-mark, a single EXIT
cleanup that unmounts, restores panic + SHA and restores both `force_ro=1` +
readback, post-update env/mmc_utils/EXT_CSD readback with env/bootpart rollback
to the current slot on post-step failure, and a real-rc done marker;
it leaves target `successful=0` until first-boot `boot_control -m`, matching
`dji_update_engine`. `tools/root/n3_1100_switch_slot1.sh` requires `--yes`,
only allows slot 2→1 from a verified `1/1/1` slot 1 with identity bind and
`EXT_CSD 0x50`, and rolls env back without rebooting on bootpart failure.
Nineteen mocked-root tests in
`tools/root/tests/test_n3_selinux_1100_update.py` cover success for both slot
directions, refusals, mount/updater failure, panic/force_ro restoration,
panic-restore mismatch, and bootpart/EXT_CSD failure. No flash or update script
was executed against hardware.

**Live closure (2026-12-26):** on N3 slot 2/`1300` (`boot_id` `9f422fb8…`) a
fresh SHA-256-verified 21-partition backup (`1.8 GiB`, 297 s) was taken to
`/home/lenny/.opendji-safe/n3-workplan-20261226/backup/` (`gpt`, `env`,
`boot0`/`boot1`, `panic`, both slot chains, `cali`/`factory` raw). The five
live `mirror/*_2` aliases resolved to the inactive slot-1 partitions
`p13/p15/p11/p9/p7`; all preflight checks passed. The original script failed
before any write with `awk: not found`, so the live run used the same script
with `/system/xbin/busybox awk` (the repo script now uses `"$BUSYBOX" awk`;
19 mocked host tests pass). The Path A flash ran through the `dji_services`
sys_perf shell with `rc=0`: slot-1 `system/vendor/normal/tos/scp` and boot0
were written and verified, target marked active/bootable, `EXT_CSD=0x48`,
panic restored to `b1dcfe03…`, `force_ro=1/1`, staging removed. The unit
rebooted to slot 1/`1100` (`35808`, `10.00.62.25`, boot_id `0d7d38c4…`) with
slot 2/`1300` preserved as `0/1/1` fallback. Root ADB was restored via a fresh
DCS tar payload; `/vendor` mounted `ro` (p15) with 14 stock entries. The full
`n3_selinux.py --target n3-1100 --build .../selinux-build-n3-1100` sequence ran
live: status `Enforcing`/dmslice absent → enable `Permissive` → disable
`Enforcing` → restore (inactive p16 slice zeroed/verified, dmslice removed) →
final status `Enforcing`/dmslice absent, with mute loop alive and boot_id
unchanged. Slot/env post-check showed slot 1 `1/1/1`, slot 2 `0/1/1`,
`EXT_CSD=0x48`, panic `b1dcfe03…`, `force_ro=1/1`, `/vendor` p15 `ro` 14
entries. The campaign then switched back to slot 2/`1300` (`EXT_CSD=0x50`,
`boot_id` `9b0c9c8e…`), attempted the perma-root cold boot (failed on `1300`:
active `sys_perf` dir 3 cleared, prior dir 2 packed with the boot-adb hooks, no
execution in dirs 0/1; `boot_id` `c745904c…`, recovered via fresh DCS tar) and
verified the `perma_off` kill-switch guard live (`disabled` log within 42 s,
`perma_bootid` unchanged). It then restored the inactive slot 1 to the
pre-1100 `1000` backup (`system`/`vendor`/`normal`/`tos`/`scp` + `boot0`, raw
SHA-256 verified; `env` left live with slot 2 `1/1/1` and slot 1 `0/1/1`) and
finished stock `1300` slot 2 / `Enforcing` / `/vendor ro` 29 with Tinkerglass
intact, root ADB and mute loop alive; details are in the minimal campaign
workplan §10 and the 2026-12-26 log.

**Remaining `1100` validation (blocked):** LK AP/L1C/L1C2 plaintext dump, strict
SDR bring-up and active-`pwr` block read/write/restore require a host UART
serial device (`/dev/ttyUSB*`/`ttyACM*` absent) and a validated 1100 hook/radio
parity profile; `19/31` and packaged-TA checks were not run in the live window.
No extra device writes were made during preparation/static closure.

---

## 13. N3 1300 SDR parity, daemon A/B, pool/gate cadence and privileged metrics (LIVE, 2026-12-25)

| Field | Value |
|---|---|
| Device / build | N3 `e3t_zv300` build `38448` (fw `01.00.1300` generation), slot 2, Enforcing, root ADB `u:r:su:s0`, boot_id `36e65f83-0d24-421e-8b6d-29d40e4995a9`; internal radio `2ca3:1020` 5000M product C5 |
| Method | **LIVE** volatile `e3t_zv300_1300` bring-up with the shared `TARGET_N3_1000` hook (`s2_ap_hook_n3_1000.bin` 9,185 B; pool hook `s2_ap_hook_n3_1000_pool.bin` 9,685 B), quiet-window probe (30 samples), base scan/tune/bw/restore, hold/gain/DC restore (hold branch/clamp exact; checked gain/DC words), quiet-ring streaming/`demods8`, four fresh-hook host16 daemon sync/async arms + forced post-stream synchronous-command stall follow-up, pool widen/revert, `gate-scan 200`, antsurvey and privileged `dji_services` RT/IRQ/debugfs reads via the stock `sys_perf` transport; stock radio restore and staging cleanup |
| Evidence | Raw logs under `/home/lenny/.opendji-safe/n3-reground-20261225/1300-live/`: `02-quiet-probe.json`, `03-base-parity.log`, `04-hold-gain-dc.log`, `07-quiet-ring-streaming.log`, `08-antsurvey.log`, `11-pool-widen-live.log`, `ab/` (four arms, `stall-*`, `async-widen-1`, `17-gate-scan-n3-1300.txt`, `17-gate-scan-status.txt`, `bad-stop/`), `12`–`14` metrics/xHCI debugfs logs, `15-cleanup-radio.log`, `15-cleanup-final-state.txt`, `16-post-cleanup-readonly.txt` |

**Quiet window, base parity and hold/gain/DC (LIVE):** `quiet_window_probe.py`
with `ODJI_STAGE_DIR=/data/local/odji` returned `CONFIRMED`: `quiet`
`0x73340000..0x733bffff` 524,288 B had **0 changed bytes/0 pairs** while
`harqram0` 491,520 B moved 10,289,666 bytes over 29 pairs and old-ring
`shareram` 131,072 B moved 901,968 bytes/19 pairs. Strict `e3t_zv300_1300`
bring-up (no `--allow-size-mismatch`) installed the hook at `0x51000`, verified
`pre-patch 0x89c` `0004b990 00022d91`, expanded Band 4 (`0x08ec..0x0adf`),
reported `omc_hook ret=0 task_rc=0`, `usb0bulk10 OPEN OK base=0x50020000`, and
returned pre/post-agent `PONG` (`dump_dst=0x731d8000`). `ping`, `pool report`
(`cfg0=2048/5`, `can_widen=0`), `bw 4` (`reg=0x00040a00`), `tune 0xa36`
(`status=0`), `scan 0xa36 0x3c000` (`nsamp=16384`, `rms2=522.16`, `rms3=461.24`)
and `restore` (`status=0`, `scan_bw=0x00040a00`) matched the N3 1000 command
contract (`r32 0x5002005c` `0` -> `0x731d8000` after snapshot). Stock hold
words at `0x7302a6ec`/`0x7302f904` were `0xe027e146`/`0xfe1ff7fb`; the five
gain tables at `0x71276d58` stride `0x13c` were `0aec1900 06121e2d` (record 3
`06121e28`) and all eight DC words at `0x7120e4d4` stride `0x1c` were
`0x01000100`. `hold on` produced `branch=0xe11ae11b clamp=0xbf004608` and a
held scan (`nsamp=16384`, `rms2=1017.64`/`rms3=1043.60`); `hold off` restored
the exact stock words. `gain 44 slowdc` gave `tbl0_a=0x2c2c1900
tbl0_b=0x06121e2c` and `[0x7120e4d4]=0x00000100`; `gain stock` restored the
checked table/DC words byte-for-byte (explicit readback of table0, table3,
DC0, DC7) and `restore` returned `scan_bw=0x00040a00` with ping PONG.

**Quiet-ring streaming and `demods8` (LIVE):** `demods8 0x40000/0x80000/0x180000`
returned 262,144 B 4.26 MB/s, 524,288 B 4.25 MB/s, 1,572,864 B 4.38 MB/s.
`streamraw 0x100000 0x04 4 1 -` sync 1,048,576 B in 41.3 ms (24.21 MB/s);
async `8192×8` 39.5 ms (25.32 MB/s, `high_water=8`); `stream 0x100000 2 0 0 -`
1,048,576 B in 171.0 ms (5.84 MB/s). After streams ping reported
`dump_dst=0x73340000` and `r32 0x5002005c` pointed into the quiet ring
(`0x733b3870`/`0x733adea8`); `restore` status 0/`scan_bw=0x00040a00`.

**Daemon host16 A/B and stall follow-up (LIVE):** fresh bring-up before each
20 s arm; all four arms had `captures_short=0`, `captures_empty=0` and
`stall=0`; only `async-1`/`async-2` enabled the async path and both had 0
errors/fallbacks, `high_water=8` and exact `N×1,966,080` bytes.

| Arm | t17 captures_ok | loop_ms | in_mbps | cpu_busy/usb/demod | signal/link/cvbs |
|---|---:|---:|---:|---|---|
| sync-1 | 148 | 119 | 16.4 | 95/82/13 | -48/L1/C1 |
| async-1 | 140 | 113 | 17.2 | 94/81/13 | -73/L1/C0 |
| sync-2 | 140 | 124 | 15.7 | 95/80/15 | -97/L0/C0 |
| async-2 | 152 | 115 | 17.0 | 95/78/17 | -48/L1/C1 |

Final async call counts/bytes were 144/283,115,520 (`async-1`) and
156/306,708,480 (`async-2`); all canvas headers were `OSDR 640×360 mode 1
freq 5800 ant_sel 3` with `hsync_score=100`. Signal/video state varied between
arms; async did not reduce `cpu_usb` materially in these pairs (78–81 vs
80–82), and loop time was mixed at t7 before 113–115 ms vs 119–124 ms at t17.
Forced post-stream synchronous `set-mode digital` toggles progressed
`usb_calls=captures_ok` 4→7→28→31 with exact bytes 7,864,320→60,948,480,
`usb_errors/fallbacks/captures_short/captures_empty/stall=0`, `ps` showing
`D usb_start_wait_urb` only before the first digital toggle (normal blocking
wait while captures advanced) and `S hrtimer_nanosleep` after; post-stop ping
PONG. No 0900-style persistent stall reproduced.

**Pool widen and gate cadence (LIVE):** pool hook reported `can_widen=1`;
stock pool `2048/5`. Bench 1,966,080 B was sync 27.69/async 28.62 MB/s; after
`pool widen 16384` (all five caps 16,384) sync 92.73, async 8192×8 92.99 and
16384×8 92.34 MB/s; widened `streamraw` async 1,048,576 B/14.9 ms = 67.20 MB/s;
`pool revert` restored 2048/5 and bench async 28.28 MB/s. Widened async host16
arm: t7/t17/final `captures_ok` 104/256/264, `loop_ms` 62/59/65,
`in_mbps` 31.3/32.9/29.9, `cpu_busy/usb/demod` 90/69/21, 90/71/19, 91/68/23,
`usb_calls` 104/256/264 with exact bytes 204,472,320/503,316,480/519,045,120,
`high_water=8`, 0 errors/fallbacks, `stall=0`; `ps` caught a transient `D usb_start_wait_urb` at t17 while captures advanced (no stall), and pool was reverted after. `gate-scan
200` under widened async ran 200 samples in 13,622 ms (median sample dt 55 ms,
range 46–138 ms); `tools/gate_stats.py` Otsu reference c3 threshold 375,276,
21 rising edges, median period **518 ms** (core 445–1020 ms, lockstep
188/200, DMA zeros 0); high-burst clusters on `max(c0..c3) >200k` gave 25
clusters median 510 ms (linear fit ~526 ms), consistent with the G3 ~507 ms
cycle and N3 1000 ~510 ms fine cadence. Status at scan end: `loop_ms=74
in_mbps=26.2 cpu_busy=90 cpu_usb=64 cpu_demod=26 usb_calls=204
usb_bytes=401,080,320 captures_ok=204 stall=0`. `antsurvey 0xa36 n3` returned
singles rms0 139/143 and pair `0x0c` rms0/1 3977/4049 corr 288 sign +1 (a
notably strong live pair vs N3 1000's weak 290/290; raw observation only).

**Privileged RT/IRQ/debugfs metrics under stock Enforcing (LIVE, no runtime
permissive):** three temporary `sys_perf` `dji_services` shells (`uid=0
context=u:r:dji_services:s0`, kernel `5.4.123-rt59-g4d0cc6697013-ab38448 #4 SMP
PREEMPT_RT`, Enforcing) read the surfaces previously denied to root ADB `su`:
`sched_rt_runtime_us=950000`, `sched_rt_period_us=1000000` (95 %),
`sched_rt_latency_limit=15`, `sched_rt_pull_count=0`, `sched_rt_push_count=10`,
`sched_rt_thro_sig=37`, `sched_latency_ns=10000000`, `sched_min_granularity_ns=2250000`,
`sched_wakeup_granularity_ns=2000000`, `sched_migration_cost_ns=500000`,
`sched_nr_migrate=8`, `sched_rr_timeslice_ms=20`, `sched_child_runs_first=0`,
`sched_tunable_scaling=0`; `/proc/interrupts` (1 s delta: arch_timer
+5852 across CPUs; dwc3 IRQ11 +20; xhci-hcd:usb1 IRQ12 +214; mmc0 IRQ13 +235;
omc IRQ63 +311; c2d IRQ67 +96; h264enc IRQ70 +95; ddr_trace/SPI 0);
`/proc/softirqs`, `/proc/stat`, `/proc/modules` readable and `/proc/iomem`
3277 B; `/proc/kallsyms` 0 B; xHCI IRQ12 affinity `0-3` and all xHCI interrupts
observed on CPU0; CPUs 0–3 `1200000 kHz` `userspace`; debugfs `rtmon/enable=0`
(latency `enable=0 overtime=1000 pid=0 print_cn=3 prio=999`, runtime
`enable=0 dump_on=0 overtime=2000 pid=0 print_cn=3 prio=999`, `tick_check/enable=1`),
`offcpu_trace enable=0 pid_to_trace=0 threshold_ns=10000000`, and
`/sys/kernel/debug/usb/xhci/xhci-hcd.1.auto` register dumps (`reg-cap`,
`reg-op`, `reg-runtime`, `reg-ext-*`, `command-ring`/`event-ring`/`ports`
directories). xHCI `HCCPARAMS1=0x0220fe6c` has `MaxPSASize=0xf` (host
controller stream-array capability present) while the runtime device
descriptors still expose `MaxStreams=0`; `HCSPARAMS1=0x02000140` (64 slots, 1
interrupter, 2 ports), `USBCMD=5`, `CONFIG=0x40`, `IR0_IMOD=0xa0`.

**Cleanup and caveats (LIVE):** an initial ungraceful daemon kill (before the
runner switched to `set-mode digital` before `kill`) left the hook wedged
(`post_ping -75bulk IN`, then stock re-enumeration); it is preserved under
`ab/bad-stop/` and is not used for measurements. At final cleanup `restore`
returned status 0, `odji_analog_start.sh --stop` reset Sparrow2 to stock
`2-1 2ca3:1020 5000M C5`, `/data/local/odji` was removed, and verification
showed `/system`/`vendor` `ro` (`mmcblk0p16`, 29 entries, `build.prop`
SHA-256 `4169a1c4…`), boot_id/slot unchanged, Enforcing, stock `pwr.bin` md5
`00329298…`, no daemon/dmslice/stage/`adb forward`, 0 hooks and no TCP 4444
listener in `16-post-cleanup-readonly.txt` (the `15-cleanup-final-state.txt`
hook count 17 was a transient unrelated Tinkerglass `sys_perf` test process,
confirmed gone in the next read-only snapshot ~43 s later, `16-post-cleanup-readonly.txt`). N3 1300 D-cache live preflight/A-B was completed later on 2026-12-25 (`findings/sdr/m7-dcache.md` §2.6; `findings/sdr/n3-sdr-baseline.md` §14); N3 1000 D-cache and live TX remain open;
N3 1100 awaits live validation. The complete N3 1300 SDR evidence is in
[N3 SDR baseline §10](../sdr/n3-sdr-baseline.md#10-n3-1300-radio-plaintext-parity-bring-up-and-active-pwr-block-2026-12-25)
and [§13](../sdr/n3-sdr-baseline.md#13-n3-1300-sdr-parity-daemon-ab-poolgate-cadence-and-privileged-metrics-live-2026-12-25).


## 14. N3 persistence, OS and UI-mod static follow-up (HOST/STATIC, 2026-12-25)

**Scope:** offline/host changes only (no device, no adb, no writes); the live
sessions above remain the evidence baseline. **Changes:** `mods/api.h` now
implements `odji_state_dir()`/`odji_state_path()`/`odji_state_file()` with
`ODJI_STATE_DIR` + `/data/local/odji` fallback when `/data/local/tmp/odji` is
absent/denied; loader and active mods use the helpers. Host scripts accept
`ODJI_STATE_DIR`/`--dev-state`; `install_mods.py`, `odji_ctl.py` and
`odji_agent.sh` gained base64 root-shell push/configured persist blocks.
`vendor_push.py` selects `19/31` or the stock `sys_perf` dji_services shell
(`--transport auto|rce|sys_perf`), stages with base64 fallback when `adb push`
to `/data/dji` is denied, and parses both toybox and `/proc/mounts` options.
`safe_restore.py --auto` remains `19/31`-only (the `0x54/0x30` replacement is
still open). `perma_root_fast.py` now points at `tools/rescue/assets/` and
requires `--clear-kill-switch` to remove `perma_off`; `n3_rescue.py` now arms
the exact `ktop.log.9999901..04` names (fixing an extra `0` that would have
missed the `boot-adb.sh`/DCS hooks); `boot-adb.sh`/`mute-ui.sh`/`odji-ui.sh`
honor `ODJI_STATE_DIR` and fall back to `/data/local/odji`; `n3_auto_root.sh`
probes `19/31` and backs off when the handler is closed on 1000+.
`n3_sdos_preflight.py` adds a host-only staged-payload vs card `.n3-boot`
Image/`payload.sha256` drift check. **Tests:** mods `make test-host`,
`tools/root/tests` (`test_vendor_push.py`, `test_n3_persistence_static.py`),
`tools/rescue/test_n3_rescue.py`, `tools/kernel/test_n3_sdos_preflight.py`.
**Live gates still open:** pre-armed boot/kill-switch/OTA survival on `1000`
slot 1 and `1300` slot 2; `/data/dji` DCS residue cleanup audit; flat `/vendor`
mod bring-up on `0900` then `1300`; SD-OS cold-boot/kill/cancel/card-absent/
restore/eMMC delta; BackgroundRecord/DVR and `RecordStreamSink`; `1100` unit.
