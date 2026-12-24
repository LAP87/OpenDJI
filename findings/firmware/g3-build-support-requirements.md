# Goggles 3 build support: what a second OS target needs per build

Build/release catalog: [ZV902 firmware matrix](zv902-firmware-matrix.md).

Reference: [`earlynerd/second-sight`](https://github.com/earlynerd/second-sight)
builds an SD-card operating system for the Goggles 3 and pins one retail build
(`35808` / firmware `01.00.1500`). Extending it to another build means
re-deriving the values in its `constants.py`. This note records which of those
values are stable across builds and which are not, measured read-only on a G3
running a different build.

## Measured unit

| Property | Value |
|---|---|
| `ro.build.version.incremental` | `32055` |
| `ro.build.display.id` | `e3t_zv902-userdebug 9 PD1A.180720.031 32055 test-keys` |
| Kernel release (`uname -r`) | `5.4.123-rt59-g9f5c230d0af7-ab32055` |
| `KERNEL_VERSION_PREFIX` equivalent | `#4 SMP PREEMPT_RT ` |

The kernel release carries the Android incremental build as its `-ab` suffix, so
the release string, not the firmware version, identifies the build a profile
belongs to. The prefix (`#4 SMP PREEMPT_RT `) matched the 35808 constant
exactly.

## Values that are identical to the 35808 profile

These hashes matched the second-sight 35808 constants byte for byte, so a new
build reuses them unchanged:

| File | SHA-256 |
|---|---|
| `/vendor/lib64/gps.default.so` | `57a7043d91e83775ac792c641e122f5cfc61703ce01225d068bc6d34dda79cfe` |
| `/vendor/firmware/iris/iris6.fw` | `a5a14e1fc1f9fd01f16e4c93bdabfe1fe9faac8921e5c823d728418145c3d858` |
| `/vendor/firmware/iris/p11_iris6_ccf1b.fw` | `2c3328904409f90765f0ea8fed4af3956f6b170647e19873112b4f1119afd6fb` |
| `/vendor/firmware/iris/p11_iris6_ccf2b.fw` | `2f67c4ec82d27c6b8700b235831b911074ef91000263ad8b8cb469ecd91b4f2e` |
| `/vendor/firmware/iris/p11_iris6_ccf3b.fw` | `85833ca56484c91f2539bb3d38b683d4fd4f3ebb2dc2cad149610e021e3495a7` |
| `/system/bin/product_config.sh` | `00de97f581aecf7b2b7c7442598a0fbc0582495d32ee2590966dd0a543e47c5b` |
| `/system/etc/dji.json` | `3d2858884dfb10e2d3d1f7af6b85f9204efb5ca7f8b6c819c4bdd85277eded95` |
| `/vendor/etc/fstab.e3t` | `757ce6df4cf1b6cb55e167b244c91016bec699ba0c077452d263ffa8e754ba7e` |
| `/system/etc/media_storage_conf.json` | `4c43620bcf1b32832ce7c59a4eaa2e914e6e073c8e9edb14d7e9935460e9d709` |

Thirteen init files in `/system/etc/init` also matched the 35808 table
unchanged: `dji_camera3`, `dji_charger`, `dji_ftpd`, `dji_glasses`,
`dji_media_player`, `dji_media_server`, `dji_system`, `init.e3t`, `init.log`,
`logd`, `servicemanager`, `tombstoned`, `vold`.

The build additionally ships init files that the 35808 table does not list
(`dji_hms`, `dji_sec`, `dji_upgrade`, `djiconfigstore`, `init.boot`,
`init.e3t.usb`, `irisdbgd`, `lmkd`, `logtagd`, `netd`, `upgrade_test`,
`wait_for_keymaster`), so a profile must be built from the full set present on
the target, not from the 35808 list.

## Values that differ per build

| Item | 32055 |
|---|---|
| `/vendor/build.prop` | `8ac06fe5bff90fc2151eca48d609d835ec4889034d4958b1e278bd7036118984` |
| `/system/build.prop` | `03c88a2cc7c0857f559827c21969c3485eeafff4cc15f25b961336497f1dfcf7` |
| Kernel release suffix | `-ab32055` |

## Values that could not be read on this unit

The root shell on this build is confined by DJI's LSM, which denied:

- `/proc/version`, `/proc/kallsyms`, `/proc/iomem`, `dmesg`, `getenforce`
- `/init.rc`, `/init.devtmpfs.rc`, `/init.environ.rc`
- `/dev/mem` reads return a constant `0x67` fill rather than physical memory

The kernel partition (`/dev/block/by-name/normal`) is readable but holds the
same `IM*H` container with `enc_key=TBIE` as the OTA package; the key in hand
does not decrypt it (chunk checksum mismatch), so the kernel image itself is not
available this way either.

Consequently these 35808 constants still have no derivation path on a unit in
this state:

- `INIT_OFFSET`, `INIT_PHYS_START`, `INIT_SIZE`, `INIT_TEXT_SIZE`
  (`_sinittext`/`_einittext` live in the kernel image)
- `KERNEL_IMAGE_SIZE`
- `STOCK_INIT_TEXT_SHA256`, `STOCK_SYSTEM_MAP_SHA256`, `STOCK_FDT_SHA256`
- `STOCK_INIT_BIN_SHA256`, `STOCK_LOGO_SHA256`, `STOCK_ROOT_FILES` (root
  `init*.rc`), `STOCK_EARLY_MOUNT_RC_SHA256`

`STOCK_VENDOR_BUILD_PROP_SHA256` is readable — it is the `/vendor/build.prop`
value above.

## What this means for a 1400 or 1600 profile

Roughly three quarters of a profile is available read-only from a stock unit:
the identity values, every `/system` and `/vendor` file hash that does not live
behind the init or kernel boundary, and the module list.

The remaining quarter is exactly the set that needs either the kernel image or
SELinux turned permissive. The permissive route is no longer a hardcoded
`selinux_state` patch: PR #92's N3 `0900` tool uses a one-shot kernel module
that writes `/sys/fs/selinux/enforce` through exported credential/file symbols,
loaded from a `system_file`-labelled ext4 image. It is live-verified on N3
`0900`/`29024`, N3 `1000`/`32056`, G3 `1600`/`38460` and G3 `1400`/`32055`
(runtime-permissive toggles + LSM-wall comparisons, 2026-12-24; [Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
[§10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
The module still depends on the target build's vermagic, `struct module` ABI
and a `dji_services` module-load transport. See
[Runtime SELinux permissive surface](../root-and-security/runtime-permissive-surface.md).

Offline checks of extracted G3 `1400` (`32055`) and `1600` (`38460`) firmware
trees (static; live 2026-12-23 stock G3 `1600` follow-up is below) show:

- Both builds ship `kheaders.ko` (`5.4.123-rt59-g9f5c230d0af7-ab32055` for 1400,
  `5.4.123-rt59-g4d0cc6697013-ab38460` for 1600), and their embedded
  `autoconf.h` has no `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE` or
  `CONFIG_MODVERSIONS`. The headers archive includes `include/linux/module.h`
  and `include/generated/autoconf.h` but not `Module.symvers`.
- `plat_pub_versioned.cil` is byte-identical to N3 `0900`/`1000` in both G3
  builds and G3 `1400`'s `plat_sepolicy.cil` is also byte-identical; the G3
  `1600` extracted tree lacks `plat_sepolicy.cil` as a raw file (the full-tree
  report lists it as removed with the same `159cd277…` hash).
  `dji_domain` (which includes `dji_services`) still has the
  `system_file_28_0` `module_load` allow. `su` has no `module_load` rule but can
  write `system_data_file` (`/blackbox` is `system_data_file`), and G3
  `sys_perf_monitor` retains the static unquoted `tar` sink; a
  `su`→`sys_perf`→`dji_services` bootstrap was subsequently validated live on
  stock G3 `1600` on 2026-12-23 (below; [Phase 6 §7](../root-and-security/phase6-offline-targets.md)).
- Phase 6 added offline build profiles and the sys_perf hook transport
  scaffold for G3 `1400`/`1600` (and N3 `1000`), plus exact vermagic builds for
  all four targets. Live `n3_selinux.py` now live-enables both `g3-1600` and
  `g3-1400` after the 2026-12-24 runtime-permissive toggle/LSM-wall
  validations ([Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
  [§10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
  Target identity uses device + build and absent runtime
  `dji.prop.external_version` only warns; the stock G3 `1600` carrier path,
  `sys_perf` pivot and `/proc/mounts` readability were live-validated on
  2026-12-23 (below). See
  [Phase 6 offline targets](../root-and-security/phase6-offline-targets.md).
  The N3 `1000` path uses the same `sys_perf` transport and does not need
  `19/31`; G3 `1500`/`35808` has no public firmware artifact (rechecked
  2026-12-24: only the `ODJI-sd-builder` metadata profile, which includes no
  firmware), so its kernel release and policy are unverified and no profile was
  added.
- On the 2026-12-23 stock G3 `1600` Enforcing boot, `su` was denied
  `dmesg`/`klogctl`, `/proc/iomem`, `/proc/kallsyms`, `/proc/uptime`,
  `/proc/version`, `/proc/modules`, `/proc/swaps` and selinuxfs reads
  (`/sys/fs/selinux/enforce`/directory), but could read
  `/proc/mounts`/`/proc/self/mountinfo`, `/proc/partitions` and `/proc/cmdline`
  and had full capabilities; `dji_services` via the harmless `sys_perf` pivot
  confirmed `Enforcing`, the two-domain `/vendor` write, inactive-vendor
  `dmslice` map and G3-built GPL v2 `opendji_probe.ko` load/unload (negative
  `system_data_file` load denied). The G3 `1600` runtime-permissive toggle
  (`status`/`enable`/`disable`/`restore`) and Enforcing/Permissive LSM-wall
  comparison were live-validated on 2026-12-24 ([Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24));
  the G3 `1400` slot-2 live audit, `ab32055` runtime toggle/LSM comparison and
  slot-1 return were also completed on 2026-12-24 ([Phase 6 §10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)).
  G3 `1500`/`35808` has no public artifact/profile (metadata only; §7/§9/§10 of
  [Phase 6 offline targets](../root-and-security/phase6-offline-targets.md)).
  G3 `/vendor` is raw ext4 (`mmcblk0p16` on a slot-2 boot; the 2026-12-23 slot-1
  boot mounted `mmcblk0p15`) and `/system` is dm-verity (`dm-0`). The G3 `1400`
  OTA `vendor.img` and older G3 `vendor_fixed.img` images have a bitmap-clean
  all-zero 4 MiB slice at 124 MiB; live G3 `1600` reads on 2026-12-23 confirmed
  both active p15 (`38460`) and inactive p16 (`32055`) have the same free-zero
  slice, so zram (`150M` lz4 swap, live active swap) is not a free carrier
  ([G3 storage/init offline](g3-storage-init-offline.md)).
- G3 `1400`/`1600` `kheaders.ko` headers compile a real-header GPL v2 module
  with `struct module` `0x380`/`init` `0x188`/`exit` `0x330` and target vermagic
  ([module build chain](../root-and-security/kernel-module-build-chain.md)); G3
  `1600` production export tables are verified (5,418 non-GPL / 4,707 GPL-only)
  and G3 `1400`/`1600` `Image_k2` exports are identical, but the G3 `1400`
  production kernel is unavailable offline
  ([kernel export matrix](../root-and-security/kernel-export-matrix.md)).

Breaking the profile circle therefore still needs one of:

1. the TBIE key for the kernel container on that build, or
2. a permissive/boot-state change on the unit that lifts the LSM confinement.
   N3 `0900`/`1000` have a working module route; G3 `1600` and G3 `1400` have
   live-validated per-target module builds, `dji_services` carrier paths and
   runtime-permissive toggle/LSM-wall comparisons (2026-12-23/24, [Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
   [§10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)),
   while G3 `1500`/`35808` has no public artifact (metadata only); or
3. the build's kernel image obtained from another source.

Until a route from (1)–(3) is validated for the build, a `1400`/`1500`/`1600`
profile can be assembled with the file hashes and identity fields, but cannot be
completed or validated. `kheaders.ko` supplies headers/config/vermagic, not the
kernel image, init-region constants or a completed profile.
