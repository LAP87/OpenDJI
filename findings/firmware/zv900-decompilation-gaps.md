# Goggles 2 (ZV900) — decompilation coverage audit and gap list

**Date:** 2026-12-17 (audit) · **Updated:** 2026-12-18 (slot 1, raw active slot and second Pigeon build) · **Evidence:** STATIC/offline initial audit of the published function index, the
Ghidra bench inputs/outputs/logs, the pulled G2 AP sets, and the decrypted Pigeon
images; closure addendum added read-only G2 AP pulls (no writes to the unit).

**Definition used here:** a program is *fully decompiled* only when every function
has a non-empty normalized decompiled-body hash in
[`findings/reversing/index/zv900-0105.csv.gz`](../reversing/index/zv900-0105.csv.gz).
Analysed/imported-only, summary-only and selected-function C dumps are **not**
counted as full decompilation. The index stores hashes, not full C bodies; the
`.decomp.c` files are capped at 60 selected functions per program.

> **Closure addendum (2026-12-17, updated 2026-12-18):** the gaps below were worked through by
> [`zv900-decompilation-workplan.md`](zv900-decompilation-workplan.md). The merged
> result is [`findings/reversing/index/zv900-0105-plus.csv.gz`](../reversing/index/zv900-0105-plus.csv.gz):
> **840 programs, 749,833 function rows, 527,673 named, 0 empty hashes** (0
> duplicates; every row has a valid Ghidra-normalized body hash). All 14 late
> empty hashes were recovered: slot-1 Pigeon `adbd`/`libLLVM` and slot-1 `sh`
> by retries/minimal reanalysis, `simpleperf32` `DecodeIITType` by a Thumb TBH
> JumpTable override, `astronotify`/`ubsan` `parse_type`/`parse_expression` by
> debug-stripped reanalysis, the 4 Pigeon RTOS variants by a semantically
> equivalent redundant-branch NOP, and the last 3 (two busybox wrappers and
> `libsqlite` `sqlite3VdbeExec`) with patched Ghidra decompiler guards; see
> [`../reversing/residual-functions.md`](../reversing/residual-functions.md) for
> per-function evidence and alternative r2/r2ghidra/manual analysis, and
> [`zv900-pigeon-variants.md`](zv900-pigeon-variants.md).
> Both AP slots were pulled as raw ext4 images and extracted: active slot 2
> (`p14`/`p16`, build `10.00.81.84`) has **957 files / 506 ELF** (the live
> `/system`+`/vendor` shell pull saw 926/486; 31 hidden files = 20 ELF + 11
> non-ELF), and inactive slot 1 (`p13`/`p15`, build `10.00.79.45`) has **951
> files / 506 ELF**. The 19 hidden active ELFs that match slot-1 hashes are
> covered via the slot-1 batches; active-only `v19109_su` (50 rows), all 155
> new slot-1 AP ELFs (121,767 rows; slot-1 `sh` recovered in the residual pass), and all 40 changed
> slot-1 Pigeon rootfs ELFs (55,234 rows) plus Pigeon `normal_vmlinux` (23,502),
> `BLLK` (431), old `wm169_unit` RTOS (6,659) are indexed. The 27 originally
> pulled AP ELFs, 11 display/OMX/mdc ELFs, 55 priority AP ELFs, 1 TA ELF and 6
> active raw ARM images (5 with functions; BLFA 0) remain covered.
> The 8 encrypted AP partitions (`boot0/1`, `scp`, `tos`, `normal` slots) stay
> `PRAK`/`TBIE` sealed (no public key); `X164`/`X450`/`X451` (all 14 unique
> Pigeon X-image sets, including the inactive-slot old `wm169_unit`) are
> decoded/segmented with the external CEVA-X SDK in
> [`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md); remaining DSP
> unknown-cell/decoder limits are explicit blocked coverage in
> [`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md) §9. Device partition,
> env/panic, recovery-log and local `01.12.0000` package evidence is in
> [`zv900-device-images-and-partitions.md`](zv900-device-images-and-partitions.md).
> All non-ELF firmware/rootfs data files are hash-recorded; they are not code
> decompilation targets. **TRACE32 is a no-go** (license required for
> disassembly). The detailed audit below is retained as the historical starting
> snapshot.

---

## 1. Executive summary

| Area | What exists | Fully indexed/decompiled | Gap |
|---|---|---:|---|
| G2 AP display pull (`g2_display`) | 8 ELF + 7 JSON/RC files | 7 of 8 ELF (duplicate `libduml_hal.so` also in host set) | **`libew_gls.so`** (67,977,952 B) never imported |
| G2 AP host pull (`host_*`, `brload`, `dji_sdrs_agent`) | 16 unique ELF (incl. duplicate `libduml_hal`) | 9 unique hashes represented by 9 indexed `host_*` programs (10 programs incl. duplicate) | **7 update/version CLIs/libs** not indexed |
| Other pulled G2 AP (`headtrack/g2_live`) | 5 unique ELF (3 new + 2 duplicates) | 0 new | **4 new vendor ELF** (`dji_arhome`, `libapp_util.so`, AP `icc_chnl.ko`, `test_icc2`) not indexed |
| **All pulled G2 AP ELF** | **27 unique ELF / 81,123,240 B** | **15 unique hashes** represented by 16 indexed programs (one duplicate `libduml_hal.so` hash) | **12 unique ELF / 76,116,096 B (72.6 MiB) missing** |
| G2 AP OTA packages | 11 public releases (`01.01`–`01.13`) | 0 plaintext ELF | All 11 `2805` modules are `PRAK`/`UFIE`; no public key; per-release AP code cannot be extracted |
| G2 AP rootfs/kernel not pulled | unknown size | only the 27 pulled ELFs above | Rest of `/system`, `/vendor`, AP kernel/modules, APKs/odex, services not pulled or decompiled |
| Pigeon rootfs | 132 unique ELF + 137 symlinks + 51 non-ELF files | **132/132 ELFs indexed: 104,112 functions; 16 failed** | 16 failed functions; 51 non-ELF files/data not decompiled |
| Pigeon raw ARM images | 6 raw images (5 with code) | summaries + at most 10 selected functions each; **not in index** | **31,781 functions** only analysed/partially exported |
| Pigeon CEVA-X DSP images | `X164`, `X450`, `X451` | 0 functions | **Not decompiled at all**; Ghidra import failed (`Unsupported language: DATA:LE:32:default`) |
| Pigeon data chunks | `LDTB`, `SHRI`, `PHYS`, `RFNV`, bootarea `PL*I`/`BDIF` | n/a | not code, not decompiled |
| Frida / dynamic | no G2 Frida scripts, logs or hooks in repo/bench | n/a | G2 has **zero Frida coverage**; live work used LD_PRELOAD mods and raw Pigeon hooks |

### Index totals actually measured

`zv900-0105.csv.gz`: **148 programs, 117,761 function rows, 16 without hash.**

| Group | Programs | Functions | Named | Empty hash (failed decompile) |
|---|---:|---:|---:|---:|
| G2 AP display (`g2_*`) | 7 | 4,969 | 4,899 | 0 |
| Host E3T (`host_*`) | 9 | 8,680 | 8,416 | 0 |
| Pigeon rootfs (`pigeon_*`) | 132 | 104,112 | 74,584 | 16 |
| **Total** | **148** | **117,761** | **87,899** | **16** |

---

## 2. G2 AP / E3T side — gaps

### 2.1 Pulled AP ELF files missing from the Ghidra input/index

`ghidra_in` contains 148 files matching the 148 indexed programs. These 12 unique
pulled AP ELF files have **no** matching program in `ghidra_in`, `ghidra_index`,
or `zv900-0105.csv.gz` (verified by SHA-256 against `ghidra_in`):

| File | Size (B) | Source / role | Evidence |
|---|---:|---|---|
| `libew_gls.so` | 67,977,952 | Embedded Wizard UI application; AArch64, `.gnu_debugdata`, 34,282 dynsym entries | `g2_display/system/lib64/`; `ghidra_g2disp*.log` only reports `[libew_gls.so] -> not found in project` |
| `libapp_util.so` | 2,518,080 | Shared app logic (`HeadTrackManager`, recorder/buzzer, etc.); AArch64, `.gnu_debugdata` | `headtrack/g2_live/`; only targeted hand snippets exist, no full index |
| `icc_chnl.ko` | 2,449,408 | **AP** AArch64 kernel module (has `.symtab`/debug info); distinct from Pigeon 32-bit `icc_chnl.ko` (665,840 B, indexed) | `headtrack/g2_live/` |
| `test_icc2` | 254,568 | AP vendor ICC test binary; AArch64 stripped PIE, `.gnu_debugdata` | `headtrack/g2_live/` |
| `dji_arhome` | 283,056 | AP service (`dji_arhome` domain); AArch64 stripped PIE, `.gnu_debugdata` | `headtrack/g2_live/` |
| `host_dji_update_engine` | 1,883,408 | A/B OTA / recovery engine | Local bench pull; also cited in firmware matrix |
| `host_boot_control` | 404,672 | A/B boot slot CLI | Local bench pull |
| `host_dji_upgrade` | 71,480 | Upgrade center daemon | Local bench pull |
| `host_dji_fw_verify` | 68,552 | Firmware signature CLI | Local bench pull |
| `host_libfw_util.so` | 68,248 | Firmware verification library | Local bench pull |
| `host_libfw_util_ca.so` | 68,112 | TEE-backed firmware verification library | Local bench pull |
| `host_unrd` | 68,560 | UNR0 env CLI | Local bench pull |

Notes:
- The 7 `host_*` update files are **G2 copies** and are not byte-identical to
  the N3 `fw-1000` files used in the existing update-engine write-ups. The
  G2-specific decompilation is missing even where N3 behaviour is documented.
- `dji_sys` and `libduml_hal.so` in `headtrack/g2_live/` and
  `g2_display/system/lib64/` are byte-identical duplicates of already indexed
  `host_host_dji_sys` / `host_host_libduml_hal.so`; `research/dji_blackbox.g2`
  is a duplicate of `host_dji_blackbox`.
- `icc_probe` / `icc_probe.c` in `headtrack/g2_live/` are our own helper, not
  vendor G2 code.

### 2.2 Pulled G2 AP non-ELF files (not decompiled)

- `g2_display/system/etc/`: `gui/zv90x_gui_disp.json`, `recorder_cfg.json`,
  `zv90x_app_liveview_pipe.json`, `zv90x_latency_first_lvpipe.json`,
  `zv90x_latency_first_gdc_lvpipe.json`, `zv90x_lcdcwb_pipe.json`,
  `init/dji_glasses.rc` (analysed manually, not code).
- `headtrack/g2_live/`: `dji.json`, `plat_pub_versioned.cil`,
  `vendor_sepolicy.cil` (config/policy text).
- Other live AP pulls: `dji_sdrs_agent`, `brload`, `start_dji_system.sh`,
  `dji.json`, `amt.bin`, `rf_nvram.bin` are either indexed ELF or data.

### 2.3 Known G2 AP components not pulled at all (therefore not decompiled)

A local read-only puller names these additional display/liveview libraries
but they were **absent from the pulled manifest** (two are absent on the unit):

```
libdji_display.so
libwlm_liveview.so
libOmxMdcSource.so
libOmxMdcSenderSink.so
libmdcclient.so
libmdcserver.so
libmdcbuffer.so
libOmxMdc.so
libOmxCore.so
libOmxGraph.so
libWorkModeLiveview.so
libOmxWlVdecSource.so
libOmxLcdcWBSource.so
```

The AP sepolicy domain list (`headtrack/g2_live/vendor_sepolicy.cil`) also shows
these G2 service domains; only `dji_glasses`, `dji_sys`, `dji_amt`,
`dji_blackbox`, `dji_sdrs_agent`, `dji_upgrade` (pulled but unindexed), `dji_arhome`
(pulled but unindexed) have any pulled ELF, and the others have none:

```
dji_agent dji_amt dji_arhome dji_asr dji_audio dji_blackbox dji_camera3
dji_charger dji_display dji_dsp dji_ftpd dji_glasses dji_gui_on_disp0
dji_gui_on_disp1 dji_hms dji_kmsg dji_lte dji_media_server dji_ml dji_nn_server
dji_perception dji_sdrs_agent dji_sec dji_sw_uav dji_sys dji_upgrade
dji_vtwo_sdk dji_wlm dji_wms_ac103 modem_ddr_load start_dji_camera
start_dji_system sys_perf_monitor
```

Beyond that, the entire remaining AP `/system` and `/vendor` rootfs (Android
framework/system libs, HALs, APKs/odex, native services), the AP boot image and
the other AP kernel modules have never been pulled into the G2 offline set, so
they are not decompiled and cannot even be enumerated from the packages.

### 2.4 AP release coverage

The 11 public ZV900 packages `01.01.0000`–`01.13.0000` all carry the AP module
as `IM*H v2 auth=PRAK enc=UFIE`; none of the six public UFIE keys decrypts it
and a catalog-wide scan found zero plaintext ELF headers. Therefore the index
covers **the two builds present on the bench unit's slots** (active
`10.00.81.84` and inactive `10.00.79.45`; the latter matches the public
`01.10.0000` module version and was recovered from `p13`/`p15`, not from the
sealed package). Other public releases remain unindexed and cannot be
extracted without the key (the bench unit's unlisted `01.12.0000` package is retained in
`/blackbox/upgrade/part_b`; see
[`zv900-device-images-and-partitions.md`](zv900-device-images-and-partitions.md)).

---

## 3. Pigeon die — gaps

### 3.1 Indexed rootfs ELFs: all 132 covered except 16 failed functions

All 132 unique Pigeon rootfs ELF files are in the index (104,112 function rows,
74,584 named, 16 empty hashes). Coverage note: the real `system/bin/toolbox` was
imported under alias `pigeon_system__bin__iftop` (same SHA-256), and
`system/bin/toybox` under `pigeon_system__bin__uname` (same SHA-256); the 137
rootfs symlinks are aliases to toybox (114), toolbox (21), or `../init` (2).

The 16 functions that did **not** decompile (empty body hash):

| Binary | Address | Size | Name |
|---|---:|---:|---|
| `pigeon_sbin__adbd` | `0x0004c830` | 14,208 | `FUN_0004c830` |
| `pigeon_system__bin__simpleperf32` | `0x000cd280` | 47,558 | `__cxx_global_var_init.1` |
| `pigeon_system__bin__simpleperf32` | `0x0019935c` | 26 | `destroyConstant` |
| `pigeon_system__bin__simpleperf32` | `0x001aee44` | 80 | `getAttributes` |
| `pigeon_system__bin__simpleperf32` | `0x001afdb4` | 34 | `DecodeIITType` |
| `pigeon_system__bin__simpleperf32` | `0x001b8f14` | 586 | `handleChangedOperand` |
| `pigeon_system__bin__simpleperf32` | `0x001b9b90` | 30 | `uniquify` |
| `pigeon_system__bin__simpleperf32` | `0x001baee0` | 14 | `deleteAsSubclass` |
| `pigeon_system__bin__simpleperf32` | `0x001bb7e8` | 34 | `eraseFromStore` |
| `pigeon_system__bin__simpleperf32` | `0x001c54b4` | 32 | `addOrSubtractSpecials` |
| `pigeon_system__lib__libLLVM.so` | `0x001c55e4` | 3,300 | `processFunctionBeforeCalleeSavedScan` |
| `pigeon_system__lib__libLLVM.so` | `0x00242278` | 210 | `printInstruction` |
| `pigeon_system__lib__libLLVM.so` | `0x00337874` | 112 | `FUN_00337874` |
| `pigeon_system__lib__libLLVM.so` | `0x005fb33c` | 10,976 | `FUN_005fb33c` |
| `pigeon_system__lib__libLLVM.so` | `0x0060e720` | 22 | `FUN_0060e720` |
| `pigeon_system__xbin__busybox` | `0x001228d0` | 96 | `FUN_001228d0` |

### 3.2 Pigeon rootfs non-ELF substructures (51 files, not decompiled as code)

| Class | Count | Files |
|---|---:|---|
| Shell scripts (`system/bin/*.sh`) | 23 | `add_bin_header.sh`, `aging_test.sh`, `ap_dummy_cmd.sh`, `check_clk_config.sh`, `console_hb.sh`, `defconfig_shell.sh`, `dji_setup_uart.sh`, `dji_state_pro.sh`, `ip_set_test.sh`, `lib_test.sh`, `lib_test_cases.sh`, `modem_info.sh`, `pigeon_state_pro.sh`, `setup_route.sh`, `setup_usb.sh`, `setup_usb_serial.sh`, `start_dji_system.sh`, `test_ddr.sh`, `test_emmc.sh`, `test_mp_stage.sh`, `test_rf.sh`, `tombstone_agent.sh`, `vendorsetup.sh` |
| Init/RC | 6 | `init.rc`, `init.environ.rc`, `init.pigeon.usb.configfs.rc`, `init.trace.rc`, `init.usb.rc`, `ueventd.rc` |
| SELinux/context/policy | 8 | `file_contexts`, `property_contexts`, `seapp_contexts`, `service_contexts`, `selinux_version`, `sepolicy`, `system/etc/sepolicy.dbg`, `verity_key` |
| Props/JSON/config | 10 | `default.prop`, `fstab.pigeon`, `system/build.prop`, `system/etc/{device_table.json,dji.json,ftp.conf,mkshrc,sdrs_offline_log.cfg,udhcpd_rndis.conf}`, `wlm_cfg.json` |
| Other binaries/data | 4 | `res/keys`, `system/bin/tee_helloworld` (0 B), `system/usr/share/zoneinfo/tzdata`, `vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (175,328 B `IM*H`; **not unpacked or decompiled**) |

### 3.3 Raw ARM images: analysed in a summary pass, but excluded from the full index

`ghidra_raw.log` shows a separate `ExportSummary.java` pass with a `-deleteProject`
raw project; none of these six programs appears in `zv900-0105.csv.gz` or
`ghidra_index/`. Each has a summary and only **up to 10 selected decompiled
functions** in `*.decomp.c` (not all functions exported/hashed):

| Program | Size (B) | Load VA | Summary function count | Selected C functions | Gap |
|---|---:|---:|---:|---:|---|
| `normal_TZOS.bin` | 334,688 | `0x1F600000` | 1,174 | 10 | no full function index/decomp |
| `normal_vmlinux.bin` | 17,424,384 | `0xC0008000` | 23,502 | 10 | no full function index/decomp |
| `cp_RTOS.bin` | 3,633,668 | `0x10020000` | 6,659 | 10 | no full function index/decomp |
| `cp_M0IM.bin` | 6,112 | `0x0FFFC000` | 15 | 10 | no full function index/decomp |
| `bootarea_BLLK.bin` | 154,076 | `0xFAB80000` | 431 | 10 | no full function index/decomp |
| `bootarea_BLFA.bin` | 128 | `0xFABAE000` | 0 | 0 | data/no functions |

Total originally not indexed in these raw images: **31,781 functions** (summary
counts; all six active-build images were fully indexed in the 2026-12-17
closure). `normal_KERN.bin` is the compressed zImage (not separately decompiled;
`normal_vmlinux.bin` is its decompressed result). The inactive slot 1 Pigeon
build adds a second `normal_vmlinux.bin` (23,502 rows), `bootarea_BLLK.bin`
(431 rows), `bootarea_BLFA.bin` (128 B, 0 functions), and older
`pigeon_wm169_unit` `cp_RTOS.bin` (6,659 rows), all indexed on 2026-12-18.

### 3.4 CEVA-X DSP images: zero code decompilation

No Ghidra processor exists for these; the attempted DATA-language import failed
for all three (`InvalidInputException: Unsupported language: DATA:LE:32:default`,
rc=1 in `ghidra_raw.log`). No functions were analysed, indexed or decompiled by
Ghidra; all **14 unique Pigeon X-image sets** (13 active plus the inactive-slot
old `wm169_unit`) are now decoded/segmented/CF-mapped with the external SDK
(see [`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md) §7–8):

| Image | Size (B) | Load VA | Core | Status |
|---|---:|---:|---|---|
| `cp_X164.bin` | 995,808 | `0x12804000` | X1643 DSP | 0 functions; only static header/word statistics and preliminary hand ISA check |
| `cp_X450.bin` | 827,584 | `0x12A04000` | XC4500_0 DSP | 0 functions |
| `cp_X451.bin` | 477,344 | `0x12C04000` | XC4500_1 DSP | 0 functions |

### 3.5 Non-code Pigeon chunks/metadata (not decompiled)

- `bootarea.img`: `PL*I` (`0x2c000`, `0x320` B) and `boardinfo`/`BDIF`
  (`0x2d000`/`0x2d0c0`) data; plus the 0x400 wrapper/head blobs.
- `normal_LDTB.bin` device tree (32,340 B; converted to DTS for inspection,
  not decompiled code).
- `cp.img`: `SHRI` (56 B), `PHYS` (8,192 B), `RFNV` (65,536 B) data; `info.img`
  `SHRI` (56 B).
- Pigeon rootfs `vendor/ta/*.ta` (IM*H Trusted Application container) and
  `sepolicy`/`sepolicy.dbg` compiled policy blobs.

---

## 4. Frida / dynamic coverage

There are **no G2/ZV900 Frida scripts, hooks or capture artifacts** in the repo
or bench scratch areas (an unrelated `frida-server` exists under
an unrelated local project; the only Frida scripts in the repo are third-party
reference repos for G3/other devices). G2 live work used:

- Pigeon: `sdr/pigeon_rta7_hook.c`, `pigeon_iq_tx.c`, `pigeon_sdr_daemon.c`,
  `pigeon_patch_analog.py`, `pigeon_bringup.py` (only RTA7 IQ path / AP0 FM
  path / `CMD_SET_NF` slots, not general code tracing).
- AP: `mods/mods/g2-video0` + `mod_display_hook` (display plane push only),
  `tools/root/zv900_ssid_root.py` (root vector), headtrack `icc_probe` /
  `test_icc2` (ICC channel tests).

So no G2 binary has Frida-based dynamic decompilation/trace coverage; any
runtime verification is limited to those few paths. All other components are
static-only (or not analysed at all).

---

## 5. Documentation discrepancies found during audit

- `zv900-ghidra-pass.md` headline says "147 programs, 139,550 functions"; the
  actual published index has **148 programs, 117,761 functions** (the raw 6
  images are not in the index; old summary files include duplicate/old program
  names).
- The same document's scope warning names `V01.05 / 10.00.70.96`, while the
  bench unit is `10.00.81.84`; the indexed artifacts are from the live unit
  tree, not `10.00.70.96`.
- `g2_display/manifest.tsv` has 8 ELF entries, but the Ghidra index contains
  only 7 `g2_*` programs: `libew_gls.so` was pulled but never imported (its
  name appears only as an unresolved external dependency in the Ghidra logs).
- `zv900-ghidra-pass.md` calls the pass "full", but it omits the six raw ARM
  images from the function index (summary/selected C only), the 12 pulled AP
  ELFs, the three DSP images and the unpulled AP surface.

---

## 6. Prioritized closing list

1. Import and `ExportIndex` the 12 pulled AP ELFs (start with `libew_gls.so`,
   `libapp_util.so`, AP `icc_chnl.ko`, `dji_arhome`, update/fw-verify cluster).
2. Run the full `ExportIndex` pass on `TZOS`, `vmlinux`, `RTOS`, `M0IM`,
   `BLLK`, `BLFA` (31,781 functions currently summary-only).
3. Retry/annotate the 16 failed functions (timeout / `DecompileOptions` /
   manual decomp; `libLLVM` two large functions are the biggest).
4. Pull the unpulled AP rootfs/kernel and the 13 named display/OMX/mdc libs;
   inventory all AP services and modules.
5. Use CEVA-X decoder/assembler (or build a Ghidra processor) for
   `X164`/`X450`/`X451`; unpack Pigeon `vendor/ta/*.ta`.
6. If Frida is a requirement, add G2 Frida instrumentation; currently there is
   no G2 Frida coverage at all.
