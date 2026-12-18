# G2 (ZV900) device partitions, slot images and local OTA state

**Date:** 2026-12-18 · **Evidence:** LIVE (read-only pulls from the bench G2),
STATIC (offline extraction/hash comparison)
**Device/build:** `e3t_zv900`, `ro.dji.build.version=10.00.81.84`,
`ro.build.display.id=... 19109`, active `slot_suffix=2`, root shell
`uid=0(root)` `u:r:su:s0`, USB `2ca3:0021` (USB config `uvc,bulk,adb`).
No partition or firmware writes were performed; raw pulls used `adb exec-out dd`.

## 1. Partition map and pull status

The device has 24 GPT partitions plus the two 4 MiB hardware boot partitions.
The active slot is slot 2 (`mmcblk0p14` system_2, `p16` vendor_2; `p12` normal_2,
`p10` tos_2, `p8` scp_2); slot 1 (`p13`, `p15`, `p11`, `p9`, `p7`) is the
previous bootable build **10.00.79.45** (`13472`).

| Partition | Size | Filesystem / format | Pull / analysis |
|---|---:|---|---|
| `p1` `gpt` | 16 MiB | GPT (primary + backup) | Raw image pulled (16 MiB, `EFI PART`); no code |
| `p2` `env` | 16 MiB | `UNR0` key/value store + LK log ring | Raw image pulled; matches live `unrd` state; LK strings visible |
| `p3` `panic` | 16 MiB | kexec kpanic minidump + console | Raw image pulled; contains the 5,820,416 B ELF core from `kpanic_minidump.tar.gz` at offset `0x200`, followed by console text |
| `p4` `factory` (`/factory_data`) | 16 MiB | ext4, 6 used files | Raw image pulled; board/device IDs, `speaker.cali`, `device.p12` (per-device credential, not reproduced), flags; no ELF |
| `p5` `cali` | 16 MiB | ext4, 13 used files | Raw image pulled; SDR Pigeon NVRAM (`pigeon_current_type=wm169`, per-variant `rta7_nvram_r2.bin`, `amt.bin`, `rf_nvram.bin`) and Wi-Fi `softmac.bin`; no ELF |
| `p6` `meta_raw` | 16 MiB | raw | Raw image pulled; all zero |
| `p7` `scp`, `p8` `scp_2` | 16 MiB each | `PRAK`/`TBIE` sealed | Pulled earlier; no public key opens them |
| `p9` `tos`, `p10` `tos_2` | 16 MiB each | `PRAK`/`TBIE` sealed | Pulled earlier; no public key opens them |
| `p11` `normal`, `p12` `normal_2` | 32 MiB each | `PRAK`/`TBIE` sealed | Pulled earlier; no public key opens them |
| `p13` `system` (slot 1) | 512 MiB | ext4, build `13472`/`10.00.79.45` | Raw pulled; extracted: **826 files / 500 ELF** |
| `p14` `system_2` (slot 2) | 512 MiB | ext4, build `19109`/`10.00.81.84` | Raw pulled; extracted: **837 files / 505 ELF** |
| `p15` `vendor` (slot 1) | 256 MiB | ext4, build `13472`/`10.00.79.45` | Raw pulled; extracted: **125 files / 6 ELF** |
| `p16` `vendor_2` (slot 2) | 256 MiB | ext4, build `19109`/`10.00.81.84` | Raw pulled; extracted: **120 files / 1 ELF** |
| `p17` `factory_raw` | 16 MiB | `UNR0` header | Raw pulled; sparse/backup data, no code |
| `p18` `cali_raw1` | 8 MiB | `UNR0`/`P_HASH` header | Raw pulled; sparse calibration backup, no code |
| `p19` `cali_raw2` | 8 MiB | `UNR0`/`alps_cali_*` header | Raw pulled; sparse calibration backup, no code |
| `p20` `cache` | 256 MiB | ext4, ~224 KiB used | Raw image pulled (256 MiB, verified size); recovery logs also pulled read-only (`/cache/recovery/last_log`, `last_kmsg`, `last_install`, `last_locale`) |
| `p21` `blackbox` | 4 GiB | ext4 runtime logs/crash artifacts | Inspected read-only listing; not raw-pulled (mutable logs/tombstones; `kpanic_minidump*.tar.gz`, `kpanic_console`, `kpanic_threads` copied for forensics) |
| `p22` `userdata` | 512 MiB | ext4 mutable user data | Not raw-pulled; `/data` contents inspected read-only |
| `p23` `upgrade` (`/blackbox/upgrade`) | 512 MiB | ext4 upgrade files | Three files in `part_b/` pulled (227 MiB total); `part_a/` and `debugimgs/` empty; raw image not needed |
| `p24` `media` | ~288 MiB | exFAT user media | Not raw-pulled; inspected read-only (empty mount) |

Hashes of the pulled raw partition images and extracted files are recorded on
the bench (`zv900/g2_ap_partitions/sha256sums.txt`); binaries and per-device
credentials are not committed.

## 2. Both AP slot images and the live-mount visibility gap

The two system/vendor pairs are complete ext4 images:

- **Slot 1 (`p13`/`p15`, `10.00.79.45`, display build `13472`)** — the inactive
  slot, matching the public `01.10.0000` module version. Raw pull/extraction
  gives 951 regular files and 166 symlinks; **506 unique ELF files**.
- **Slot 2 (`p14`/`p16`, `10.00.81.84`, display build `19109`)** — the active
  slot. Raw pull/extraction gives 957 regular files and 166 symlinks; **506
  unique ELF files**.

The earlier live `/system`+`/vendor` tree (`g2_ap_full`) contained 926 regular
files / 486 ELFs. Comparison with the raw active-slot image shows the live tree
is a strict subset: **31 files (20 ELFs + 11 non-ELF) were not reachable from
the live shell**, including `system/bin/adbd`, `blkid`, `dhcpcd-6.8.2`,
`e2fsck`, `e2fsdroid`, `lmkd`, `logcat`, `logd`, `make_f2fs`, `mke2fs`, `netd`,
`servicemanager`, `sgdisk`, `sload_f2fs`, `test_hal_storage`, `tombstoned`,
`vold`, `vold_prepare_subdirs`, `wait_for_keymaster`, `system/xbin/su`, and
SELinux policy/mapping files. Direct `ls` of e.g. `/system/bin/adbd` from the
live `u:r:su:s0` shell returns `Permission denied`, while `debugfs` on
`p14_system_2.img` reads the files normally.

Coverage of those recovered active-slot files:

- 19 of the 20 active-slot ELFs are byte-identical (same SHA-256) to files in
  slot 1 and are already covered by the slot-1 index batches.
- One ELF is active-only: `system/xbin/su` (68,400 B, SHA-256
  `a20462d04dac…`), distinct from the slot-1 `su`. It was indexed as
  `v19109_su`: 50 functions, 0 empty hashes. The slot-1 `su` (`v13472_su`, also
  50 functions) shares 49 function hashes with `v19109_su` and differs in one
  function (each has one slot-unique hash).
- All 11 active-slot non-ELF extras are byte-identical to slot-1 files already
  hash-recorded.
- Cross-build normalized-hash comparison (`gap_run/scripts/cross_build_diff.py`,
  69 changed AP ELFs whose active build maps to an existing indexed program;
  `gap_run/out/cross_build_ap_diff.tsv`) finds 44,866 shared function hashes,
  8,309 slot-1-only and 8,356 slot-2-only hashes. Largest churn is in
  `libFlightRecordEngine.so` (9,624/9,630 functions, 4,631 shared),
  `libduml_frwk.so`, `linker64`, `libduml_util.so` and `dji_glasses`; the
  Pigeon `libLLVM.so` pair differs in only 31 bytes outside function bodies.

## 3. Environment, recovery and panic state

- **`p2`/live `unrd`:** both slots bootable/successful, active slot 2,
  `boot_partition1.slot=1`, `boot_partition2.slot=2`, `boot.mode=none`,
  `force_ota=no`, `crash_counter=0`, `bootrom_change_num=0`,
  `dji.build.version=10.00.81.84`. The `env` partition also carries LK log
  records and the `v2.3.0_2025-02-26_12-25-58-47ed052` LK build string.
- **Recovery log (`/cache/recovery/last_log`):** records an A/B OTA install on
  `2025-06-01 16:47` from `dji_update_engine --update_package=/cache/ota.zip`:
  `target_build: 19109`, `bytes_written_system_2: 244318208`,
  `bytes_written_vendor_2: 121061376`, writes/verifies of `normal`, `tos`,
  `scp` into the inactive slot and `mmc_utils bootarea update` to Boot 2,
  ending in `OTA UPGRADE (A/B) INSTALL SUCCESS!!` and
  `[AB_OTA] Success switch to slot 2 and boot partition 2 !`. The slot-1
  `unrd` snapshot in this log still shows build `10.00.79.45`, confirming the
  slot transition.
- **`p3` `panic`:** the partition begins with 512 zero bytes and then a
  standard ARM64 ELF core (`ET_CORE`, 64 program headers; 9 `PT_LOAD`
  segments, including a `0x514000`-byte segment at `0xffffff8008ea0000`, low
  entropy kernel rodata/data with trace-event format strings and the kernel log
  buffer). It is byte-identical to the extracted payload of
  `/blackbox/system/kpanic_minidump.tar.gz` (SHA-256 `6ef7020a2c6e…`); the rest
  of the partition holds `kpanic_console` text (e.g. repeated
  `icc1.1[ipcm_eoi,237]<err> ERR: should not reach here 1!`). The captured OOM
  trace is on kernel `4.9.130-rt125-gcc9451ce` (built 2025-02-26), task
  `SDRS DEV RX tas` PID 10109. This is a crash-forensics artifact, not a full
  kernel image or executable firmware.

## 4. Local OTA package on `/blackbox/upgrade/part_b`

The upgrade partition retains the package used to install the active slot:

| File | Size (B) | SHA-256 | Notes |
|---|---:|---|---|
| `zv900.cfg.sig` | 3,200 | `0f396ade3dab4121…` | plaintext XML; `<firmware formal="01.12.0000">`, module `2803` CPLD `34.08.30.02` (164,128 B) and module `2805` `ZV900_E3T` `10.00.81.84` (232,292,512 B) |
| `zv900_2805_v10.00.81.84_20250226.pro.fw.sig` | 232,292,512 | `667f88772869611a…` | `IM*H` v2 `PRAK`/`UFIE` sealed; same build as the active slot 2 |
| `zv900_2803_v34.08.30.02_20220830.pro.fw.sig` | 164,128 | `58e193e9736427a0…` | `IM*H` v2 `PRAK`/`UFIE` sealed CPLD module |

This confirms the bench unit's **`01.12.0000`** package identity for
`10.00.81.84`, which is not in the public 11-package catalog; the public
`01.10.0000` package is the same module version as the inactive slot 1
(`10.00.79.45`). Both `2805` and `2803` payloads remain `UFIE`-sealed; the
active-slot code was covered from the live unit/raw slot image, not from the
encrypted package. Recovery logs and upgrade logs are kept on the bench
(`g2_ap_cache_logs/`, `g2_ap_upgrade_logs/`).

## 5. Limitations

- `p7`–`p12` (SCP/TOS/NORMAL) and the two vendor `.ta` containers remain
  encrypted/opaque with no public key.
- `p21` (`blackbox`), `p22` (`userdata`) and `p24` (`media`) are mutable
  runtime/user partitions; they were inspected read-only but not copied whole
  to avoid unrelated user data and multi-GiB logs.
- Shared bench activity restarted the host ADB server and reset the G2 USB
  connection at 17:02–17:03 CET; a first `p20` raw pull was truncated
  (`171073536` of `268435456` B) and was retried to completion after the device
  returned (`57d31a88b25be77d…`). Recovery logs were unaffected.
- `p3` is a minidump of selected pages and log buffer, not a complete memory
  image; it does not yield the full kernel text.
