# Goggles 3 1400/1600 storage and init offline check

Offline, read-only check of G3 `1400`/`1600` vendor-image free space at 124 MiB,
zram init configuration, partition/mount clues, and N3 `1000` artifact
availability; G3 `1500` has no public package (metadata only).

**Related:** [G3 build support requirements](g3-build-support-requirements.md)
· [ZV902 firmware matrix](zv902-firmware-matrix.md)
· [1600 SD OS live validation](zv902-1600-sdos-live.md)
· [Runtime permissive surface](../root-and-security/runtime-permissive-surface.md)
· [Runtime permissive via a labelled module](../root-and-security/selinux-and-injection.md)
· [G3 live surface scan](../sdr/sparrow2-g3-live-surface-scan.md)
· [LK boot and slot fallback](../root-and-security/lk-boot-and-slot-fallback.md)

| Field | Value |
|---|---|
| Device / builds | G3 `e3t_zv902`: fw `01.00.1400` / build `32055`; fw `01.00.1600` / build `38460`. Older G3 `01.00.0029`–`01.00.1300` checked as context. N3 `e3t_zv300` fw `01.00.1000` / build `32056` checked for artifact availability. G3 `01.00.1500` / build `35808`: no public firmware artifact known; only an `ODJI-sd-builder` metadata profile (no firmware included). |
| Date | 2026-12-22 (offline phase); 2026-12-23 live stock G3 follow-up (§6); 2026-12-24 G3 `1600`/`1400` runtime-permissive toggles and `1500` public/metadata recheck |
| Method | **STATIC** host-side read-only inspection: SHA-256, ext4 superblock/group descriptor/block bitmap parsing, direct slice hashing, `debugfs`/`dumpe2fs`/`e2fsck -fn` read-only queries, text search of extracted init/config/SELinux files, and file inventories. Recorded logs are cited as **REPLAY**. The original offline phase used no ADB, USB, network, device state or artifact writes and mounted nothing. A 2026-12-23 live stock G3 `1600` Enforcing follow-up read both live vendor slots read-only and ran a backed-up inactive-slice `dmslice` + G3 `opendji_probe.ko` load/unload (§6, [Phase 6 §7](../root-and-security/phase6-offline-targets.md)). The 2026-12-24 stock G3 `1600` session ran `n3_selinux.py status`/`enable`/`disable`/`restore` on the inactive p16 slice + helper, restored the slice/raw hash, and returned to the SD OS ([Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)); the 2026-12-24 slot-2 `1400` session repeated the audit/toggle on inactive p15 after a backed-up env/EXT_CSD slot switch and returned to slot 1 ([Phase 6 §10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). |
| Sources | `opendji-archive/artifacts/` (`fw-1400zv902`, older `fw-*zv902`, `firmware-archive/ddd-2026-12-07`, `fw-1000`, `g3-1400`), `~/.opendji-safe/` (`g3-1600-full`, `g3-1600-live`, `g3-sdos-live-20261220`, `zv300/gap_run`, `g3-stock-carrier-audit-20261223`), `ODJI-sd-builder`, `second-sight-38460`, `OpenDJI/references/repos/earlynerd/second-sight`, and `goggles-backup`. |
| Limitations | The original offline phase had no G3 `1600` raw vendor/vendor_2 image; the 2026-12-23 live stock G3 read both slots read-only: active `mmcblk0p15` is build `38460` (`f561be42…`), inactive `mmcblk0p16` is the older build `32055`/`1400` (`bc17ea35…`), and both have a bitmap-free all-zero 124 MiB slice (§6). Stock zram active swap was confirmed read-only; carrier reuse remains untested. The G3 `1400` OTA file is 4096 B shorter than its superblock size (missing one free tail block). G3 `1500`/`35808` has no public firmware artifact (local checks found only the `ODJI-sd-builder` metadata profile, no firmware included), and N3 `1000` plaintext kernel/export tables were not found in the inspected locations. |
| Helper | [`tools/kernel/g3_storage_check.py`](../../tools/kernel/g3_storage_check.py) and [`tools/kernel/test_g3_storage_check.py`](../../tools/kernel/test_g3_storage_check.py) reproduce the ext4/slice checks read-only. |

Evidence labels follow [Reading the evidence](../README.md#reading-the-evidence).

## 1. Vendor images, 124 MiB slice and partition context

### 1.1 G3 1400 raw vendor image

The G3 `1400` OTA extraction has a valid raw ext4 image at
`opendji-archive/artifacts/fw-1400zv902/ota/vendor.img`
(150,990,848 B; there is no `vendor_fixed.img` in `fw-1400zv902`). Its raw
geometry is 4 KiB blocks, 36,864 blocks (144 MiB declared by the superblock),
two groups of 32,768 blocks, 9,216 inodes and 8,930 free inodes.

| Artifact | Size (B) | SHA-256 | Free blocks (MiB) | Group 0 used / free tail start | 124 MiB slice (4 MiB) |
|---|---:|---|---:|---|---|
| `fw-1400zv902/ota/vendor.img` (G3 1400) | 150,990,848 | `ae420acc6a31e3c2112bf63ceaa09cccbd76d803f48e1ba45007b6fc7f86c5b7` | 22,342 (87.27) | 10,427 used (0–40.73 MiB); tail from 40.73 MiB | all-zero, bitmap used 0, SHA-256 `bb9f8df6…` |
| `fw-1300zv902/vendor_fixed.img` (G3 1300) | 150,994,944 | `4242ff0c21fe1e42d0268dcde4095bd5e83dcd397507b875c81617c9cabbaadd` | 22,392 (87.47) | 10,377 used; tail from 40.54 MiB | all-zero, bitmap used 0, same hash |
| `fw-1000zv902/vendor_fixed.img` (G3 1000) | 150,994,944 | `01b751c893cf12b94dd95a4b2382b888c9175cf47b65ea15beacb8fb679c6bc4` | 22,881 (89.38) | 9,888 used; tail from 38.62 MiB | all-zero, bitmap used 0, same hash |
| `fw-0900zv902/vendor_fixed.img` (G3 0900) | 150,994,944 | `a0bf47c0e547e0d3582c1c991fe2de04820fb6db116196bfbcc0e1a67b929692` | 23,349 (91.21) | 9,420 used; tail from 36.79 MiB | all-zero, bitmap used 0, same hash |
| `fw-0300zv902/vendor_fixed.img` (G3 0300) | 150,994,944 | `aa70af29e49c5261e3213e295805a8ca1daad7c525822ca462cfd8f4b3bc9d3b` | 23,441 (91.57) | 9,328 used; tail from 36.43 MiB | all-zero, bitmap used 0, same hash |
| `fw-0200zv902/vendor_fixed.img` (G3 0200) | 150,994,944 | `db02f354f6506bbf593ae7dfe762504ce446b7662a39cea2046b54dfb6325493` | 24,895 (97.25) | 7,874 used; tail from 30.75 MiB | all-zero, bitmap used 0, same hash |
| `fw-0100zv902/vendor_fixed.img` (G3 0100) | 150,994,944 | `3421c56e83255a5574a16c7896030a5832c3a5dd1879a865e35a7d5ed1d7ccf2` | 24,895 (97.25) | 7,874 used; tail from 30.75 MiB | all-zero, bitmap used 0, same hash |
| `fw-0029zv902/vendor_fixed.img` (G3 0029) | 150,994,944 | `0f3321f4131e14c5bd2685adc25b8a0345c55e3976eca6af9eb7c1f358742a9a` | 24,895 (97.25) | 7,874 used; tail from 30.75 MiB | all-zero, bitmap used 0, same hash |

The 4 MiB slice hash is the SHA-256 of 4 MiB of zeros:
`bb9f8df61474d25e71fa00722318cd387396ca1736605e1248821cc0de3d3af8`.
All eight inspected G3 vendor images (the `1400` OTA image and the older
`vendor_fixed.img` set) share this layout; group 0 is blocks `0..32767`
(0–128 MiB), and the 124 MiB slice is blocks `31744..32767` (bytes
130,023,424..134,217,727), exactly the last 4 MiB of block group 0.

Evidence on `fw-1400zv902/ota/vendor.img`:

- `debugfs -R "testb 31744"`, `testb 32767` and `testb 36863` report
  `not in use`; `testb 32768` reports `marked in use` (group 1 starts at
  128 MiB). Journal inode 8 occupies blocks `33075..34098`
  (129.2–133.2 MiB), outside the slice.
- `dd if=.../vendor.img bs=1M skip=124 count=4 status=none | sha256sum` returns
  `bb9f8df61474d25e71fa00722318cd387396ca1736605e1248821cc0de3d3af8`.
- `e2fsck -fn` reports the superblock is 36,864 blocks while the extracted
  file is 36,863 physical blocks (150,990,848 B = 150,994,944 − 4,096). The
  missing block is block 36863, which the bitmap marks free; both `1400` and
  `1300` also show an inode-bitmap padding warning from image generation. The
  slice at 124 MiB is fully present and verified.
- The older `ddd-2026-12-07/*/vendor.img` files are not standard-mountable
  at offset 0: all seven inspected ones have the ext4 magic at offset 1012
  instead of 1024 (`file` reports `data`). The `vendor_fixed.img` files and
  the `1400` OTA `vendor.img` have the superblock at the normal offset 1024.

`tools/kernel/g3_storage_check.py` output (read-only):

```text
$ python3 tools/kernel/g3_storage_check.py \
    opendji-archive/artifacts/fw-1400zv902/ota/vendor.img \
    opendji-archive/artifacts/fw-1300zv902/vendor_fixed.img
.../fw-1400zv902/ota/vendor.img: size=150990848 sha256=ae420acc... blocks=36864 block_size=4096 free=22342 (87.27 MiB) shortfall=4096 slice@124MiB zero=True bitmap_used=0 sha256=bb9f8df6...
  group0: used=10427 free_tail=22341 blocks from 40.73 MiB
.../fw-1300zv902/vendor_fixed.img: size=150994944 sha256=4242ff0c... blocks=36864 block_size=4096 free=22392 (87.47 MiB) shortfall=0 slice@124MiB zero=True bitmap_used=0 sha256=bb9f8df6...
  group0: used=10377 free_tail=22391 blocks from 40.54 MiB
```

### 1.2 G3 1600 raw vendor images: not found

No raw G3 `1600` `vendor` or `vendor_2` partition image was found in the
inspected locations:

- `~/.opendji-safe/g3-1600-full/` (`full/vendor` and
  `full/system/vendor` are extracted trees, not images),
- `~/.opendji-safe/g3-1600-live/`,
- `~/.opendji-safe/g3-1600-port/`,
- `~/.opendji-safe/g3-sdos-live-20261220/` and
  `g3-1600-2026-12-20/`,
- `opendji-archive/artifacts/` (including `firmware-archive`,
  `fw-*zv902`, `g3-*`, `vendor-backup-2026-12-05`).

The available extracted trees are close in size but cannot substitute for
ext4 allocation metadata:

| Tree | Files (regular) | Sum of file sizes (B) | MiB |
|---|---:|---:|---:|
| G3 `1400` `fw-1400zv902/root_vendor` | 238 | 51,981,016 | 49.57 |
| G3 `1600` `g3-1600-full/full/vendor` | 258 | 56,322,985 | 53.71 |

`full/vendor/build.prop` (`ec214126d43eb01cbf921dd7503adce5a806d1b9ba96843ab7f4ff23bd9411c7`)
matches the live-extracted `g3-1600-live/extracted/vendor_build.prop`; the
`full/system/vendor` copy is identical to `full/vendor`. That establishes the
trees' contents, not free-block placement, block-group bitmaps, or bytes at
124 MiB. **STATIC:** the `1600` 124 MiB slice free/zero state is unknown offline.

### 1.3 Partition sizes, slots and mount-layout clues

From extracted metadata (all **STATIC**; hashes match between `1400` and
`1600` where noted):

- `root/etc/mount/init.mount.rc` and `full/system/etc/mount/init.mount.rc`
  (SHA-256 `4b5346a79275137284d74718a9131e780c0d5dc04e17e8b096eeeb08fd6a1c4e`)
  creates symlinks: `mmcblk0p13 -> system`, `p14 -> system_2`,
  `p15 -> vendor`, `p16 -> vendor_2`, and `p20..p24` for cache/blackbox/
  userdata/upgrade/media.
- The live G3 `1400` cmdline shows `androidboot.slot_suffix=2`
  (`androidboot.active=00010000`); its live `mount.txt` shows
  `/dev/block/mmcblk0p16` mounted on `/vendor` (and `/system` on `dm-0`).
  Thus on that `1400` boot the active slot-2 vendor is `p16` (`vendor_2`);
  `p15` (`vendor`) is the inactive vendor slot under this naming. The
  `1600` live extract also carried `ro.boot.slot_suffix=2` in the older docs,
  but the 2026-12-23 live stock G3 `1600` boot showed
  `androidboot.slot_suffix=1` (`androidboot.active=00010000`) with `/vendor` on
  `mmcblk0p15` (`38460` vendor) and inactive `p16` holding a `32055`/`1400`
  vendor; slot suffix is not fixed per build and must be checked live (§6).
- `fw-1400zv902/root_vendor/etc/fstab.e3t` and
  `g3-1600-full/full/vendor/etc/fstab.e3t`
  (`757ce6df4cf1b6cb55e167b244c91016bec699ba0c077452d263ffa8e754ba7e`)
  list `/data`, `/blackbox`, `/cali`, `/cache`, `/factory_data`,
  `/blackbox/upgrade`, media and SD vold entries. They contain no swap entry
  and no `/vendor` entry; `/vendor` is mounted as raw ext4 separately
  (`/dev/block/mmcblk0p16` in the live `1400` mount).
- `g3-1600-full/full/system/etc/recovery.fstab` uses
  `/dev/block/mirror/vendor_2` for `/vendor` and
  `/dev/block/mirror/system_2` for `/system`.
- `fw-1400zv902/ota/META-INF/com/google/android/updater-script` targets
  `/dev/block/mirror/system_2`, `/dev/block/mirror/vendor_2`,
  `/dev/block/mirror/normal_2`, `tos_2` and `scp_2`; the vendor update is a
  `block_image_update` against `/dev/block/mirror/vendor_2`. Its zero-range
  `range_sha1` check includes the endpoint range `32256..32768`
  (126–128 MiB) and `10427..10939`; the extracted `vendor.img` is zero across
  the full free tail, as verified in §1.1.
- The ext4 images declare `36,864 × 4096 = 150,994,944 B = 144 MiB`, which
  strongly indicates 144 MiB vendor partitions, but no GPT dump or sysfs
  partition-size capture of G3 `mmcblk0p15`/`p16` was found in these offline
  artifacts to confirm the GPT byte sizes independently. `cmdline` carries
  only `ptn_panic`/`ptn_media`, not `ptn_vendor`. The 2026-12-23 live stock
  `1600` `/proc/partitions` showed `mmcblk0p15` and `p16` each `147,456` KiB
  (144 MiB), matching the ext4 block count (§6).
- The `1400` and `1600` vendor trees differ in content/build props, but only
  the `1400` OTA image and older G3 packages provide ext4 geometry metadata
  offline; `1600` has no raw image or package metadata in the inspected paths.
  OTA `vendor.img` is the package image for the target slot, not a raw dump of
  the live active `p16` or the live inactive `p15`; the inactive slot may
  hold an older build or be changed by runtime/OTA state. The existing N3
  findings also note that `dji_sdrs_agent` remounts `/vendor` read-write at
  boot ([2026-12-12-to-15](../log/2026-12-12-to-15.md)); whether G3 does the
  same is not measured here, and live vendor content can differ from the OTA
  image.

**Carrier implication (STATIC, completed live in §6):** for G3 `1400` and older
G3 vendor images, a 4 MiB slice at 124 MiB fits the same `dm-linear` geometry
used by `n3_selinux.py` (start sector `124 × 2048 = 253,952`; `8,192` sectors;
`1,024` 4 KiB blocks) and is free/all-zero in those images. For G3 `1600` and
for the live inactive slot, the 2026-12-23 live stock G3 read-only follow-up
verified the same free/all-zero slice on both active p15 (`38460`) and
inactive p16 (`32055`) and mapped/loaded a G3 probe module from the inactive
slice (§6). The tool has G3 build profiles and the `sys_perf` transport;
`g3-1600` and `g3-1400` are live-enabled after the 2026-12-24 runtime-permissive/LSM-wall
validations ([Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24),
[§10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24));
target identity uses device + build and absent runtime `dji.prop.external_version`
only warns; `19/31` remains closed on G3 `1400`/`1600` (see
[runtime-permissive-surface §4](../root-and-security/runtime-permissive-surface.md#4-goggles-3-applicability)
and [Phase 6 §7](../root-and-security/phase6-offline-targets.md)).

## 2. G3 1400/1600 zram init: actual config and SELinux policy

**Result (STATIC):** G3 `1400` and `1600` do not merely carry generic AOSP
SELinux zram types; their stock `/system/bin/product_config.sh` explicitly
configures `/dev/block/zram0` as a 150 MiB lz4 swap device with priority 100
during `start_dji_system` boot setup. The zram block is identical in both
builds.

| Item | G3 1400 | G3 1600 | Evidence |
|---|---|---|---|
| `init.e3t.rc` service `start_dji_system /system/bin/start_dji_system.sh` | present, line 42, hash `27a78ffe…` | present, line 42, hash `27a78ffe…` | SHA-256 identical; live `stock_init.rc` line 422 starts `start_dji_system` |
| `start_dji_system.sh` | hash `768ade92…`; sources `product_config.sh` line 9; calls `boot_config misc` line 30 | hash `768ade92…`; same | both files byte-identical |
| `product_config.sh` | hash `00de97f5…`; `product_misc_config()` lines 212–223 | hash `7e0547e7…`; same function lines 213–224; only diff is `setprop dji.interconnect_service 1` | diff and hashes; live extracted `stock_configs/product_config.sh` matches `7e0547e7…` |
| zram commands | `reset`, `comp_algorithm=lz4`, `swappiness=100`, `disksize=150M`, `mkswap /dev/block/zram0`, `swapon -p 100 /dev/block/zram0` | identical | lines 214–220 / 215–221 |
| Stock root init scripts | `init*.rc` at root are not present in the OTA-extracted `fw-1400zv902/root` tree | `~/.opendji-safe/g3-1600-live/extracted/stock_root/stock_init.rc`, `.devtmpfs.rc`, `.environ.rc` are present; they contain no zram commands themselves | 1600 `stock_init.rc` line 422 starts the service; 1400 service declaration is in `/system/etc/init/init.e3t.rc` |
| SELinux | `plat_file_contexts:120` and `vendor/etc/file_contexts:85`: `/dev/block/zram[0-9]* -> ram_device`; `plat_sepolicy.cil:237-243` genfscon `sysfs_zram*`; `vendor_sepolicy.cil:2426` `allow start_dji_system sysfs_zram_28_0 (file (... write ...))` | `vendor/etc/file_contexts:85`; `plat_pub_versioned.cil:1206-1211`; `vendor_sepolicy.cil:2492` same `start_dji_system` allow | generic AOSP types (`sysfs_zram`, `sysfs_zram_uevent`, `proc_swaps`, `swap_block_device`) plus vendor `start_dji_system` allow |

Exact zram block (`product_config.sh`, both builds):

```text
product_misc_config()
{
    # enable zram
    echo 1 > /sys/block/zram0/reset
    echo lz4 > /sys/block/zram0/comp_algorithm
    echo 100 > /proc/sys/vm/swappiness
    echo 150M > /sys/block/zram0/disksize
    mkswap /dev/block/zram0
    swapon -p 100 /dev/block/zram0

    echo 1 > /sys/kernel/debug/ion/stat-show-disable
}
```

Call chain (`STATIC`): `init.e3t.rc` declares `service start_dji_system
/system/bin/start_dji_system.sh` (line 42); `stock_init.rc` starts it on boot
(line 422); `start_dji_system.sh` sources `product_config.sh` (line 9) and
calls `boot_config misc` (line 30) with no `bootmode` guard around
`product_misc_config`. The `bootmode` checks in `product_config.sh` are in
`product_module_config`/`product_service_config`, not in `product_misc_config`.

SELinux interpretation:

- The `/dev/block/zram[0-9]*` label and `sysfs_zram`, `sysfs_zram_uevent`,
  `proc_swaps` and `swap_block_device` types are standard AOSP/Android policy
  types; they do not by themselves prove device setup.
- The stock script above **is** actual setup. The policy also explicitly
  allows `start_dji_system` read/write/create/append/map on `sysfs_zram_28_0`
  (`1400` `vendor_sepolicy.cil:2426`, `1600` `:2492`) and `dji_domain` on
  `proc_swaps`.
- Not settled offline: `/dev/block/zram0` node creation and its `ram_device`
  block-device permission under Enforcing. No explicit
  `allow start_dji_system ram_device_28_0 (blk_file ...)` appeared in the
  inspected CIL (explicit `ram_device` allows visible are for `init`,
  `kernel`, `shell`, `start_dji_camera` and `vold`). Whether `mkswap` and
  `swapon` succeed under Enforcing, and the actual `/proc/swaps` and
  `/sys/block/zram0/*` state, require a live read-only check.
- **REPLAY:** a recorded G3 `1600` SD-OS boot dmesg
  (`~/.opendji-safe/g3-sdos-live-20261220/session1/dmesg.txt:1154-1155`)
  shows `initcall zram_init+0x0/0x160 returned 0 after 22 usecs`. That
  confirms the built-in zram initcall on that boot, not the stock swap setup.
  The existing embedded-config check has `CONFIG_ZRAM=1` built-in on G3
  `1400`/`1600` and absent on N3 `0900`/`1000` ([runtime-permissive-surface
  §2](../root-and-security/runtime-permissive-surface.md#2-surface-audit-verified-versus-hypotheses)).

**Carrier implication (STATIC/HYPOTHESIS):** stock init assigns zram0 to swap
(150 MiB, lz4, priority 100) and resets it on every boot (pending the live
Enforcing-state check above), so it is not an unused free carrier. Reusing it
for a module/ext4 carrier would require live teardown/reconfiguration of
stock swap and loses persistence on reboot; the stock `product_misc_config`
block would also reset zram0 on the next boot. No runtime zram test was
performed here.

## 3. Offline artifact availability

### 3.1 G3 1500 / 35808 (no public artifact)

Searched `opendji-archive/artifacts/{firmware-archive,fw-*zv902,g3-*,ota-cache}`,
`~/.opendji-safe` (modest depth), `ODJI-sd-builder`,
`second-sight-38460`,
`OpenDJI/references/repos/earlynerd/second-sight`, and
OpenDJI worktrees.

| Item | Availability |
|---|---|
| OTA package `V01.00.1500_zv902_dji_system.bin` | Not present in the public G3 archive: the eight public G3 packages run through `01.00.1400` (live `1600` is build `38460`). `firmware-archive` has G3 `01.00.1400` plus the older `ddd-2026-12-07` set through `01.00.1300`; no `1500` package or extracted `fw-1500zv902` tree was found. |
| `kheaders.ko` for build `ab35808` | Not found in public or local archives. All local `kheaders.ko` files are for other builds (N3 `ab29024`/`ab32056`, G3 `ab32055`/`ab38460`, etc.). |
| G3 1500 vendor/vendor_2 or `system.img`/OTA image | Not present in the public G3 archive and not found in local searches. |
| Reference metadata only | `ODJI-sd-builder/profiles/g3-35808.json` (SHA-256 `2bd9952fe451b5e573da692be98681c7134cae4e6a54a9cf14879dccd68d5c24`) records `firmware_version=01.00.1500`, `build_incremental=35808`, `kernel_release=5.4.123-rt59-g9f5c230d0af7-ab35808`, and states `"source": "earlynerd/second-sight (MIT) — build pins adapted as metadata; no firmware included"`. Its pinned `product_config_sha256` is `00de97f5…`, the same value as the G3 `1400` `product_config.sh`; this is a profile pin, not a local G3 `1500` binary. |

**Public release check / rechecked 2026-12-24:** no public G3
`01.00.1500`/`35808` OTA package is known; the public G3 archive has eight
packages through `01.00.1400` and the live `1600` capture is build `38460`. A
local archive search again found no `1500` OTA package, vendor/system image or
`kheaders.ko`; only the existing `ODJI-sd-builder/profiles/g3-35808.json`
metadata profile remains. That profile includes no firmware and its
`product_config_sha256` pin matches G3 `1400`, so no build/profile was invented
from it.

**Conclusion:** G3 `1500`/`35808` kernel vermagic/ABI, policy, init and vendor
free-space checks remain unverified because no public firmware artifact exists
locally or is known; only the `ODJI-sd-builder` metadata profile exists. A
public package, local firmware dump or read-only live check on a `1500` unit
would be needed. This matches the existing [G3 build support
requirements](g3-build-support-requirements.md#what-this-means-for-a-1400-or-1600-profile).

### 3.2 N3 1000 kernel/export artifacts

| Item | Path / status |
|---|---|
| N3 1000 OTA package | Present: `opendji-archive/artifacts/firmware-archive/V01.00.1000_zv300_dji_system.bin` (222,412,800 B, SHA-256 `bcece3f22a24ef3d0d1eb2fbc57fa8687c3a176458e6250ade26ee46b631040b`; verified in `firmware-archive/MANIFEST.json`). |
| Extracted N3 1000 tree | Present: `opendji-archive/artifacts/fw-1000/` (`root`, `root_vendor`, `ota`; build 32056, `e3t_zv300`). |
| N3 1000 `kheaders.ko` | Present: `opendji-archive/artifacts/fw-1000/root/lib/modules/kheaders.ko` (3,912,424 B, SHA-256 `497bb991e6d818fb4b0ef4169328950cd068f65a75c19d0af4dfec2827476efd`; vermagic `5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64`). Headers/config only; no `Module.symvers`. |
| N3 1000 OTA kernel container | Present but encrypted: `.../fw-1000/ota/normal.img` (29,458,400 B, SHA-256 `29faa3e79d6eb4080aece0c9d47d9db3641e89b59832bcebcab6a91852621a0f`; `file`: `DJI firmware update (auth PRAK, enc TBIE)`, `IM*H` header at 0x0). No plaintext N3 1000 kernel image found. |
| N3 1000 vendor images | `fw-1000/ota/vendor.img` (150,990,848 B, SHA-256 `125bf541b56d3fe1f62bd3535e35c738bcff717f75bc0086ad994a0113901883`, ext4) and `fw-1000/ota/v_up.img` (150,994,944 B, SHA-256 `19d17b0a86f4f60c7a4ebf817871543662e519794259a5d22f8fe015941ce962`, ext4). |
| N3 1000 plaintext kernel/export tables | Not found. The only local plaintext production kernel is N3 `0900`/build `29024`: `~/.opendji-safe/zv300/gap_run/plaintext/p3/production_kernel_Image.bin` (29,839,360 B, SHA-256 `f4d5fb7034a3098978cb05f72668cb3d1e87e75060dc811f93b2d9cbc4180e6e`; `Linux version 5.4.123-rt59-g9f5c230d0af7-ab29024`). The export-table counts in [runtime-permissive-surface §3.2](../root-and-security/runtime-permissive-surface.md#32-kheadersko-and-full-kallsyms) are for that N3 `0900` image only. `goggles-backup/n3-20261212-full` is also N3 `0900`/build `29024`, not `1000`. |

**Conclusion:** N3 `1000` offline has `kheaders.ko` (vermagic/config) and
userland/OTA metadata, but **no plaintext kernel image or verified export-table
artifact** in the inspected locations. Confirming N3 `1000` exports would need
a plaintext kernel capture (for example a read-only live `/dev/fmem` or
equivalent) or decryption of its OTA `normal.img`.

## 4. Explicit unknowns and follow-ups

1. **G3 1600 124 MiB slice — RESOLVED live 2026-12-23 (§6):** active p15
   `38460` (`f561be42…`) and inactive p16 `32055` (`bc17ea35…`) were read
   read-only; both are 144 MiB ext4 images with a bitmap-free all-zero 4 MiB
   slice at 124 MiB (`bb9f8df6…`, start sector 253,952, 8,192 sectors).
2. **G3 1400/1600 live slots — PARTIAL:** live stock `1600` slot 1 was audited
   (`/vendor` active p15 `38460`; inactive p16 `32055`/`1400` vendor; vendor
   `build.prop` hash `ec214126…` active) and returned to the SD OS after the
   carrier probe; the 2026-12-24 stock G3 `1600` session then ran the
   runtime-permissive `status`/`enable`/`disable`/`restore` flow and LSM-wall
   comparison, restored the p16 slice/raw hash, and returned to the SD OS
   ([Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24)).
   The 2026-12-24 slot-2 `1400` audit then took fresh env/boot0/boot1/p15/p16
   backups, switched env/EXT_CSD to slot 2, verified active p16 1400 vendor
   and kernel `ab32055`, ran the Enforcing audit + `ab32055` runtime toggle/LSM
   comparison + restore on inactive p15, switched back to slot 1 and returned to
   the SD OS ([Phase 6 §10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24));
   `g3-1400` and `g3-1600` are both live-enabled in `n3_selinux.py`; absent
   runtime `dji.prop.external_version` only warns and identity uses device +
   build ([Phase 6 offline targets §7](../root-and-security/phase6-offline-targets.md)).
3. **Zram runtime — RESOLVED read-only live 2026-12-23 (§6):** stock G3 `1600`
   Enforcing `/proc/swaps` showed `/dev/block/zram0 partition 153596 KiB, used
   93696 KiB, priority 100`; `/sys/block/zram0/disksize=157286400`,
   `comp_algorithm=... [lz4]`, `size=307200`, `/dev/block/zram0` present. It is
   active swap; do not reconfigure without a separate reversible test plan.
4. **G3 1500/35808:** no public firmware artifact is known; only the
   `ODJI-sd-builder` metadata profile (reference pins, no firmware) exists
   locally. A public package/live `1500` unit would be needed.
5. **N3 1000 exports:** no plaintext kernel/export table offline; capture or
   decrypt separately if N3 `1000` symbol licensing/export data is needed.
6. **dm-linear on G3 — RESOLVED live 2026-12-23 (§6):** `dmslice` mapped the
   inactive G3 `1600` p16 slice at 124 MiB, refused the mounted active p15 and
   `vendor` alias, mounted a `n3_selinux` ext4 image read-only, and loaded/unloaded
   a G3-built GPL v2 probe module under stock Enforcing; slice zeroed/verified
   and inactive raw SHA matched the backup.

## 5. Reproduced verification commands

```text
$ python3 -m unittest -v tools/kernel/test_g3_storage_check.py
test_ext4_geometry_and_truncation ... ok
test_rejects_non_ext4 ... ok
test_zeros_sha256_matches_hashlib ... ok
Ran 3 tests in 0.577s — OK

$ sha256sum \
  opendji-archive/artifacts/fw-1400zv902/ota/vendor.img \
  opendji-archive/artifacts/fw-1000/root/lib/modules/kheaders.ko \
  ~/.opendji-safe/g3-1600-full/full/system/lib/modules/kheaders.ko
ae420acc6a31e3c2112bf63ceaa09cccbd76d803f48e1ba45007b6fc7f86c5b7  .../fw-1400zv902/ota/vendor.img
497bb991e6d818fb4b0ef4169328950cd068f65a75c19d0af4dfec2827476efd  .../fw-1000/root/lib/modules/kheaders.ko
e0904337bc60b07ed22261394cd2a5c873d407137591373d2238aca70e5085a7  .../g3-1600-full/full/system/lib/modules/kheaders.ko

$ dd if=.../fw-1400zv902/ota/vendor.img bs=1M skip=124 count=4 status=none | sha256sum
bb9f8df61474d25e71fa00722318cd387396ca1736605e1248821cc0de3d3af8  -

$ LC_ALL=C e2fsck -fn .../fw-1400zv902/ota/vendor.img
The filesystem size (according to the superblock) is 36864 blocks
The physical size of the device is 36863 blocks
...
.../fw-1400zv902/ota/vendor.img: 286/9216 files (0.0% non-contiguous), 14522/36864 blocks

$ debugfs -R "testb 31744" .../fw-1400zv902/ota/vendor.img
Block 31744 not in use
$ debugfs -R "testb 32767" .../fw-1400zv902/ota/vendor.img
Block 32767 not in use
$ debugfs -R "testb 32768" .../fw-1400zv902/ota/vendor.img
Block 32768 marked in use
$ debugfs -R "testb 36863" .../fw-1400zv902/ota/vendor.img
Block 36863 not in use

$ debugfs -R "stat <8>" .../fw-1400zv902/ota/vendor.img
EXTENTS: (0-1023):33075-34098
```

SELinux/config searches were run read-only with `grep -RIn` over the
`fw-1400zv902/root`, `fw-1400zv902/root_vendor`,
`g3-1600-full/full/{system,vendor}`, and `g3-1600-live/extracted` trees,
excluding binary files; the exact matched lines and hashes are recorded in
§2–§3.

## 6. Live stock G3 1600 follow-up (LIVE, 2026-12-23)

Read-only stock G3 `e3t_zv902`/38460 Enforcing audit (slot `1` active, root ADB
via DUML `0x1b/0x07/0x64`, no permissive call; [Phase 6 §7](../root-and-security/phase6-offline-targets.md)):

- **Active vendor slot p15:** 150,994,944 B raw image SHA-256
  `f561be42b0ea20ce47b71b099880b1f677a5a56717e65e9902b8ff0c85a23675`;
  36,864×4 KiB blocks, free 21,715 (84.82 MiB), group-0 used 11,111, free tail
  from 46.0 MiB; clean ext4 UUID `57f8f4bc-abf4-655f-bf67-946fc0f9f25b`;
  `build.prop` `ec214126…` (fingerprint build `38460`); `/vendor` mounted
  read-only; top-level 17 entries (includes `g3_sd_boot`, proxy `gps.default.so`
  `7c9910f1…` 4,408 B and `gps.default.stock.so` `57a7043d…` 33,680 B).
- **Inactive vendor slot p16:** 150,994,944 B raw image SHA-256
  `bc17ea35756e4940858d9b3e1ce0b86af04094313cbc21afdb29885c1abb20c3`;
  free 22,552 (88.09 MiB), group-0 used 10,302, free tail from 42.46 MiB; clean
  ext4; `build.prop` `8ac06fe5…` fingerprint build `32055` (G3 `1400` vendor),
  stock `gps.default.so` `57a7043d…` and no `g3_sd_boot`.
- **Slice and carrier:** both slots have a bitmap-unused, all-zero 4 MiB slice
  at 124 MiB (start sector 253,952, 8,192 sectors; zero SHA-256
  `bb9f8df61474d25e71fa00722318cd387396ca1736605e1248821cc0de3d3af8`).
  `dmslice` was temporarily installed, mapped p16's slice, refused mounted
  p15/`vendor`, wrote a 4 MiB `n3_selinux` probe image (`d1625268…`), mounted it
  read-only (`dm-1`) and loaded/unloaded G3-built GPL v2 `opendji_probe.ko`
  (`3063ce3a…`, vermagic `ab38460`, on-disk `system_file` label) as
  `dji_services` under Enforcing; negative load from `/data/local/odji` was
  denied. Cleanup zeroed/verified the slice, matched `sha256sum
  /dev/block/mmcblk0p16` to the backup `bc17ea35…`, removed the helper/mount/dm
  and returned `/vendor` to `ro`.
- **Zram:** active swap confirmed as above; no reconfiguration/write test.
- Raw logs/backups: `/home/lenny/.opendji-safe/g3-stock-carrier-audit-20261223/`
  (`vendor_active_p15.img`, `vendor_inactive_p16.img`, `g3_storage_check.txt`,
  `carrier_module_probe.txt`).
