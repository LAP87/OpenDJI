# Goggles N3 (ZV300) — decompilation coverage audit and gap inventory

**Date:** 2026-12-17 · **Baseline:** `ZV300 01.00.0900` build `29024`, cross-checked
against the `01.00.1000` OTA (`fw-1000`). **Method:** offline audit of the extracted
system/vendor trees, the Ghidra sweep exports, the backup partitions, the OTA
containers and the live-dumped Sparrow2 plaintexts. No device access.

**Definition used here:** a program is *fully decompiled* only when every function has a
non-empty normalized decompiled body (C body or body hash). A legacy concatenated C
file without per-function `ok`/hash status, a summary pass, or a linear disassembly is
not counted as full decompilation.

Bench layout used below:

```sh
export ARC=/path/to/opendji-archive/artifacts
export N3=$ARC/zv300-0900
export RADIO=$ARC/sparrow2-plaintext
export BACKUP=/path/to/goggles-backup/n3-20261212-full
```

---

## 0. Closeout status (2026-12-17)

All tasks P0–P9 in [`zv300-decompilation-workplan.md`](zv300-decompilation-workplan.md)
were executed. Final report: [`zv300-decompilation-closeout.md`](zv300-decompilation-closeout.md).
Merged index tag (new file, baseline untouched):
[`findings/reversing/index/zv300-0900-plus.csv.gz`](../reversing/index/zv300-0900-plus.csv.gz)
— **647 programs, 506,559 function rows, 506,558 non-empty hashes, 1 documented empty-hash row** (a non-code `.rodata` false positive in `usr/bin/busybox`). Post-closeout deep dives: [`zv300-post-closeout-deep-dives.md`](zv300-post-closeout-deep-dives.md).

| Gap | Closeout outcome |
|---|---|
| 11 canonical failed functions (+ fw-1000 extra) | All 11 canonical P1 failures recovered: 2 in the initial retry (`libew_gls.so` `DuMenuItemsItemCollection_MenuItemDataByEnum`, `media-launch-1.0` `_GLOBAL__sub_I_MediaParseLaunch.cpp`) plus 9 in the residual pass (`out/p_residual_failures_report.md`); the fw-1000 `libapp_util.so` extra was also recovered separately. |
| 16 legacy-only ELF:er | All 16 Ghidra-indexed (18,081 rows, 0 empty hashes): `iotop` recovered in the 64-hex re-export and legacy `busybox` `FUN_001292ec` recovered in the residual pass. Legacy address coverage complete (`out/p1/qa_p1.txt`). |
| Nested ramdisk x86-64 busybox / scripts | 580/580 entries classified; x86-64 `usr/bin/busybox` indexed (2,929 rows; 0 code failures). Its one empty row `0x004d2065` is a false positive in `.rodata` at ASCII `"root login%s"`, not code. ARM32 busybox duplicate matches `root/xbin/busybox`. |
| `Image_k2` crash kernel + ramdisk | Raw ARM64 indexed at `0xffffffc010080000`: 17,232 rows, 0 empty hashes; ramdisk 580/580 (`out/p2_report.md`). |
| AP production kernel/rootfs | Live read-only dump of production kernel indexed: 32,146 rows, 0 empty hashes (failure recovered in residual pass); rootfs `/init` (4,171 rows / 0 empty) and `/sbin/init_part` (1,226 / 0 empty) recovered and indexed (`out/p3_report.md`). |
| AP `boot0/1`, `normal`, `tos`, AP `scp` encrypted | **External key/hardware blocker**: inner-layer encrypted (BLLK/BLFA/M7FW, KERN/KN/LRFS/DTB, TZOS/LATF, BLM0); no plaintext route found; hashes and attempted paths recorded in `out/p3_report.md`. |
| `gnssmodem.bin`, `wcnmodem.bin` | Indexed (626 rows and 3,823 rows, 0 empty hashes after residual recovery) in `out/p4_report.md` and `out/p_residual_failures_report.md`. |
| `ss_dsp0/1.fw`, `djita.ta`, `teeta.ta` | **External key/hardware blocker**: N3-generation TBIE key required; 320 unique candidates / 1,280 tests failed `plain_cksum`; expanded local/public search found no keyrepo image or newer key; live fw_util TA verified only signed-only `.fw.sig` containers and returned `0xffff000a`/zeroed output for encrypted targets (`out/p4/blockers.tsv`, `out/tbie_keysearch_report.md`, `out/keysearch2_report.md`, `out/live_tbie_report.md`). |
| 30 encrypted Sparrow2 variant containers | All 7 N3 variants recovered as volatile-LK plaintext (48 chunks, 48/48 verified sizes/hashes, `out/p5_report.md`); no flash/NVM/OTP writes; radio restored to stock `2ca3:1020`. |
| Sparrow2 N3 AP/CP/CP2/L1C/L1C2/SCP/LK | 42 clean ARM index CSVs (36 unique payloads + 6 alias copies, incl. N3 LK), 41,609 unique-payload rows, 0 empty hashes; N3 LK independently indexed at `0x61100000` (415 rows). Clean kickoff-skip captures (2026-12-18) resolve the earlier checksum mismatch: **35/35 containers and 48/48 chunks match `plain_cksum`**; clean CP2/SCP rows re-indexed (`out/p5_report.md`, `out/p5_qa.json`, `out/p5_clean_capture_report.md`, `out/p5_clean_reindex_report.md`). |
| Sparrow2 BootROM/mask-ROM | **External hardware blocker** (SWD/JTAG needed): `2ca3:0040` download-only, read commands unresponsive; not claimed as covered (`out/p5_report.md` P5d, `findings/sdr/sparrow2-maskrom-and-bootrom.md`). |
| CEVA-X N3 + variant DSPs | All 7 variants re-analyzed as typed 32-byte record containers: 592,688 true type-1 code cells, 495,052 entries; SDK baseline 142,441 recognized entries (240,077 cells), deep-dive #2 extends to 146,845 recognized instruction entries / 248,127 cells and classifies 11,007 `0x3Dxx` packet-header metadata cells, leaving 333,554 `.cells` (-19,057 / -5.41 % vs SDK 352,611); 0 parcel-alignment violations, 0 vector-check failures, external code at `0x73340000`; raw P6 totals superseded (`out/p6_deep2_report.md`, `out/p6_retry2/`, `out/p6_deep_report.md`). |
| SDRH / non-ELF / data | Manifest 1,444 rows + 10 live rootfs rows = 1,454; 1,612/1,612 paths covered, 603 unique ELF, 840 non-ELF, 36 SDRH files / 134 sections parsed (`out/p0_report.md`, `out/p7_report.md`). |
| Frida / dynamic | Explicitly out of scope for static closure; zero N3 Frida traces/scripts (`out/p8_report.md`). |
| Docs/index/QA | New tag + QA logs (`out/p9_report.md`, `out/p9_summary.json`, `out/p9_allowed_failures.tsv`); docs updated; no vendor binaries/keys/decrypted firmware in git. |

**Hash-format note:** canonical AP baseline rows were rehashed from `decomp.c` to the
same 64-hex SHA-256 normalized-body convention used by the new Ghidra exports; the
P1 legacy/nested projects were also re-exported with that convention. The 1 empty-hash
row in the merged tag is the non-code `.rodata` false positive in `usr/bin/busybox`,
listed in `out/p9_allowed_failures.tsv` with its evidence note.

---

## 1. Executive summary

| Area | What exists | Fully decompiled/indexed | Gap |
|---|---|---|---|
| AP userland ELF (`system.img`, `vendor.img`) | 771 ELF paths, **603 unique SHA-256** | Canonical `n3-full/zv300-0900`: **587** binaries, 381,558 functions, **381,547 ok / 11 failed (9 binaries)**; legacy `decomp`+`decomp-rest`: 601 unique ELF | **11 canonical failed functions**; **16 ELF:er only in legacy pass** (14 ELF32 + 2 small ELF64), not in canonical `n3-full`/index |
| Nested AP code | `root/bin/Image_k2` (ARM64 crash kernel), `root/bin/ramdisk_k2.img` (gzip cpio) | `Image_k2`: none. `ramdisk_k2.img`: `bin/busybox` ARM32 duplicate of `root/xbin/busybox` (legacy C exists); `usr/bin/busybox` is a unique **x86-64 ELF** (972,400 B) with no decompilation | `Image_k2` not decompiled/indexed; unique x86-64 busybox not indexed; ramdisk scripts are readable source |
| AP boot chain / kernel / TEE / SCP | `boot0/1`, `normal(/2)`, `tos(/2)`, `scp(/2)`, `fw-1000/ota/bootarea.img` | Container headers/chunks catalogued only | Payloads are inner-layer encrypted (`bootloader` BLLK/BLFA, `M7FW`, `KERN`+`KN01..KN16`+`LRFS`+DTBs, `LATF`+`TZOS`, AP `BLM0` 81,344 B); **not decompiled** |
| SoC vendor firmware | `gnssmodem.bin`, `wcnmodem.bin`, `ss_dsp0/1.fw`, `djita.ta`, `teeta.ta` | None of these entered the ELF pass | Two raw ARM Thumb MCU images not imported; two `dspimage` and two `TZTA` containers encrypted/not unpacked |
| Sparrow2 radio (N3) | 7 variant sets (root + `wa020`, `wa520`, `wa521`, `wa530`, `za530_lite`, `za530_pro`), 36 core containers + SDRH data | Only live `za530_lite` 5 core images + radio LK/BLFA plaintext exist (`sparrow2-plaintext`); **no full Ghidra decompilation of any N3 radio core** | AP, CP+CP2, L1C+L1C2, SCP not fully decompiled; DSP unsupported by Ghidra and only partially decoded; N3 radio LK only byte-diffed against G3; 30 core containers encrypted; BootROM/mask-ROM not dumped |
| CEVA-X DSPs | N3 `dsp_bllk.bin` 244,800 B + per-variant DSPs; G2 `X164`/`X450`/`X451` tooling shared | N3: 122,400 cells, 108,360 decoded entries, 44,270 recognized entries, 64,090 unknown `.cells`, 25,217 zero cells; code/data boundary not classified | **Zero decompilation**; external E420Z SDK works as disassembler; TRACE32 evaluation blocked by portal login / possible CEVA-X front-end license |
| Non-ELF / data substructures | Scripts, JSON/RC, SELinux policies, SDRH blobs, partition images, `wl_strm`, keys, `tzdata` | Reviewed/classified; no code | Mostly data/config; `amt.bin`/`pwr.bin`/`ipc.bin`/NVRAM are SDRH data; policy blobs not decompiled |
| Frida / dynamic | No N3 Frida scripts, agents, traces or logs in repo/bench | n/a | **Zero Frida coverage**; live work used `LD_PRELOAD`, `s2_ap_hook`, DUML/blackbox, LK console and read-only probes |

**Documentation discrepancy:** `findings/firmware/decompilation-map.md` says
"601 ELF:er decompilerade (335,189 funktioner)". That is the older pass:
`decomp`+`decomp-rest` contains 601 unique ELF hashes and does **not** contain
`gps.default.so` or `unicore_fw_load`. The canonical `n3-full/zv300-0900` sweep has
**587 binaries / 381,558 function rows / 11 failed**, and 16 ELF:er exist only in the
legacy pass. Union of both passes covers 603 unique ELF:er from `root`/`root_vendor`;
including the nested x86-64 busybox gives 604 unique ELF files in the image.

---

## 2. AP userland — exact ELF gaps

### 2.1 Canonical `n3-full/zv300-0900`: 11 failed functions

Each has `ok=0` in `artifacts/n3-full/zv300-0900/<binary>/index.csv` and **no function
body** (`// ==== FUNC ...`) in `decomp.c`.

| Binary | Address | Function | Size (B) |
|---|---:|---|---:|
| `gps.default.so` | `0x0011e370` | `xmodemsend` | 1,960 |
| `libLLVM_android.so` | `0x00ae82b0` | `runOnFunction` | 9,976 |
| `libLLVM_android.so` | `0x00b75970` | `convertStackObjects` | 2,840 |
| `libduml_fastrtps.so` | `0x00346540` | `acked_changes_set` | 1,520 |
| `libduml_fastrtps.so` | `0x0056a5f0` | `readFromCDRMessage` | 3,520 |
| `libew_gls.so` | `0x060ffc00` | `DuMenuItemsItemCollection_MenuItemDataByEnum` | 127,852 |
| `media-launch-1.0` | `0x00128be0` | `_GLOBAL__sub_I_MediaParseLaunch.cpp` | 25,412 |
| `omx_playertest` | `0x0013a1c0` | `main` | 1,480 |
| `sh` | `0x0011aa70` | `expand` | 11,032 |
| `simpleperf` | `0x00314834` | `__cxx_global_var_init.1` | 53,336 |
| `unicore_fw_load` | `0x001047f0` | `xmodemsend` | 1,960 |

`fw-1000` has the same 11 plus one extra: `libapp_util.so` `0x0036f440`
`_GLOBAL__sub_I_DDSTopicsData.cpp`, 10,552 B (12 failed in 10 binaries; `fw-1000`
`n3-full` total 384,893 rows, 384,881 ok).

### 2.2 16 ELF:er only in legacy `decomp-rest` (not in canonical `n3-full`)

`inventory_full.py` in the sweep requires ELF64 and size >= 4,096 B.

**14 ELF32 (ARM):** `root/xbin/busybox`; `root/bin/schedtool`, `sadc`, `sadf`,
`blktrace`, `blkparse`, `btt`, `iotop`, `bulk`, `mpstat`, `iostat`, `pidstat`,
`trace-cmd`, `sar`.

**2 small ELF64:** `root/lib64/ld-android.so` (3,544 B; legacy C has 0 functions) and
`root/lib64/libWorkModeSimulator.so` (3,848 B; 3 functions in legacy C).

All 16 have legacy Ghidra C in `artifacts/zv300-0900/decomp-rest/`, but no per-function
`ok`/hash index and no entry in `findings/reversing/index/zv300-0900.csv.gz`.

### 2.3 Nested code not covered by the ELF pass

- **`root/bin/Image_k2`** — 5,212,168 B, raw ARM64 Linux kernel Image, kexec crash
  kernel (`Linux version 5.4.123-rt59-g9f5c230d0af7-ab29024`, build `#3`, 2026-03-25).
  Not ELF, not in `n3-full`, no Ghidra project/index.
- **`root/bin/ramdisk_k2.img`** — 1,717,613 B gzip cpio, 580 entries:
  - `bin/busybox` 2,033,320 B ARM32, SHA-256 identical to `root/xbin/busybox` (legacy
    `decomp-rest/busybox.c` covers it);
  - `usr/bin/busybox` 972,400 B **x86-64** ELF, unique, not in `root`/`root_vendor`
    inventory, not decompiled (x86-64 build artifact; not executable on N3 ARM64);
  - readable scripts `etc/init.d/rcS`, `etc/inittab`, `etc/profile`, `etc/fstab`;
    `verity_key` data. `root/bin/start_dji_system_k2.sh` is also readable source.

---

## 3. AP boot chain, kernel, TEE and AP-SCP — encrypted and not decompiled

| Image(s) | Container / chunks | Evidence | Gap |
|---|---|---|---|
| `BACKUP/boot0.img`, `boot1.img`, `fw-1000/ota/bootarea.img` | custom 0x60 head + `IM*H`; image 1 `bootloader`: `BLLK` `0x348F8` (215,288 B) @ `0xFFFB0000` + `BLFA` `0x80` (128 B) @ `0xFFFEA000`; image 2 `M7firmware`: `M7FW` `0x53377` (340,855 B) @ `0xF2600000` | `boot0` = fw-1000 LK (date 2026-06-09), `boot1` = fw-0900 LK (date 2026-03-25); outer PRAK/TBIE scram unwraps but payload entropy ~8.0, inner layer efuse-keyed | LK body, BLFA and M7 firmware **not plaintext / not decompiled** |
| `BACKUP/normal.img`, `normal_2.img`, `fw-1000/ota/normal.img` | `IM*H` `normal`/`TKRN`, 23 chunks: `KERN` + `KN01`..`KN16` (production kernel), `LRFS` (11,067,648 B ramdisk), `LDTB`, `DTB`, `DTB2`..`DTB4` | `file`: DJI firmware update PRAK/TBIE; chunk payload entropy ~8.0 | Production Linux kernel, initramfs and DTBs **not decompiled** |
| `BACKUP/tos.img`, `tos_2.img`, `fw-1000/ota/tos.img` | `IM*H` `tos`/`TKRN`: `LATF` 37,136 B + `TZOS` 478,688 B | PRAK/TBIE, payload entropy ~8.0 | TrustZone OS **not decompiled** |
| `BACKUP/scp.img`, `scp_2.img`, `fw-1000/ota/scp.img` | `IM*H` `scp`/`TSCP`: `BLM0` 81,344 B @ `0xf5e00000` | PRAK/TBIE, payload entropy ~8.0 | AP-side SCP **not decompiled**; distinct from Sparrow2 radio SCP `scp_blm0` (46,188 B) |

Related source `root/bin/Image_k2` is the separate kexec **crash** kernel, not the
production kernel above.

---

## 4. SoC vendor firmware blobs

| File | Size (B) | Format / evidence | Gap |
|---|---:|---|---|
| `root_vendor/connectivity/firmware/gnssmodem.bin` | 593,878 | Raw ARM Thumb firmware; vector table SP `0x000a3f08`, reset `0x00053c2d`; strings `GNSS_18BL_ W20.44.3`, `eic_hal.c`, `timer_drv.c` | Not imported/decompiled |
| `root_vendor/connectivity/firmware/wcnmodem.bin` | 947,120 | Raw ARM Thumb firmware; vector table SP `0x001a0f50`, reset `0x00100319`; strings `WCN_VER`, `task_monitor_pm.c`, `nvic_fault.c`; load base needs confirmation | Not imported/decompiled |
| `root_vendor/firmware/dspf/dsp_bandwidth_fw/ss_dsp0.fw` | 35,968 | `IM*H` `dspimage`/`DIMG`, encrypted; chunks `DATE`/`DATE`/`DATI`/`CODI` @ `0xf00a8000`/`0xf0053010`/`0xf00a0000`/`0xf0080000` | Not decrypted/decompiled |
| `root_vendor/firmware/dspf/dsp_bandwidth_fw/ss_dsp1.fw` | 35,968 | Same `DIMG` container | Not decrypted/decompiled |
| `root_vendor/ta/09db16c0-873b-4fed-b87ea5d2b86293a2.ta` | 203,296 | `IM*H` `djita`/`TZTA`, encrypted, date 2023-07-17 | Not decrypted/decompiled |
| `root_vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` | 284,384 | `IM*H` `teeta`/`TZTA`, encrypted, date 2025-04-11 | Not decrypted/decompiled |

---

## 5. Sparrow2 radio — N3-specific gaps

### 5.1 Plaintext available (live N3 dump)

`artifacts/sparrow2-plaintext/` (from live N3 `0900`; matches `za530_lite` variant):

| Component | Files | Size (B) |
|---|---|---:|
| Radio LK | `lk_bllk.bin`, `lk_blfa.bin` | 87,088 + 128 |
| AP (Cortex-M7 FreeRTOS) | `ap_bllk.bin` | 330,212 |
| CP + CP2 overlay | `cp_bllk.bin`, `cp_seg1.bin` | 431,892 + 8,888 |
| L1C + L1C2 overlay | `l1c_bllk.bin`, `l1c_seg1.bin` | 322,636 + 297,332 |
| DSP (CEVA-X) | `dsp_bllk.bin` | 244,800 |
| SCP (Cortex-M0) | `scp_blm0.bin` | 46,188 |
| AP data dumps | `ap_data_20000000.bin`, `ap_data_61001800.bin` | 45,976 + 262,144 |

None of the ARM cores (AP, CP/CP2, L1C/L1C2, SCP) has a full Ghidra
decompilation/index. Only targeted strings/disassembly analyses exist; for L1C there is
a raw linear disassembly (`/path/to/scratch/tmp-archive/n3_l1c.dis`, ~9.2 MB).

### 5.2 Cores and architectures not covered

| Component | Status |
|---|---|
| AP (`ap_bllk.bin`, base `0x400`, Cortex-M7) | No full Ghidra decompilation; targeted analysis only |
| CP + CP2 (`cp_bllk.bin`/`cp_seg1.bin`, M-profile; base mapping needs confirmation) | No full Ghidra decompilation |
| L1C + L1C2 (`l1c_bllk.bin`/`l1c_seg1.bin`, M-profile) | No full Ghidra decompilation; raw disassembly exists, no function index/C |
| Radio SCP (`scp_blm0.bin`, Cortex-M0 @ `0x5FFEC000`) | Strings/console analysis only; no full Ghidra decompilation |
| Radio DSP (`dsp_bllk.bin`, CEVA-X) | Ghidra has no processor; E420Z disassembler only partially covers: 44,270 recognized entries / 122,400 cells, 64,090 unknown `.cells`, 25,217 zero cells; code/data boundary unclassified; **no decompilation, no execution** |
| Radio LK (`lk_bllk.bin`, `lk_blfa.bin`, base `0x61100000`) | Ghidra pass `findings/reversing/raw/g3-maskrom/` was run on **G3** `g3-lk.bin`; N3 LK only byte-compared (1,254 B differ / 1.4%, G3 144 B longer; selected efuse/AES regions byte-identical). No independent full N3 LK decompilation. |
| BootROM/mask-ROM | Not dumped; BootROM `2ca3:0040` only implements download handshake; mask ROM unreachable without SWD/JTAG. No decompilation possible from current artifacts |

### 5.3 Encrypted N3 radio variant containers

`N3/root_vendor/modem_firmware/sparrow2/` contains 7 variant sets:

```text
root (sparrow2/)  wa020  wa520  wa521  wa530  za530_lite  za530_pro
```

Each set has 5 core containers (`ap.img`, `cp.img`, `dsp.img`, `l1c.img`, `scp.img`);
root also has `bootarea.img` (radio LK container). Total: 35 core containers + 1
bootarea.

- Live unit matches **`za530_lite`** (live pulled `dsp.img` SHA-256
  `bcf07066…` = `za530_lite/dsp.img`); only its 5 core plaintexts and the radio
  LK/BLFA were dumped live.
- Remaining **6 sets × 5 = 30 encrypted core containers** are not decrypted/decompiled:
  root (`ap/cp/dsp/l1c` date 2023-12-15, `scp` 2023-03-28), `wa020`, `wa520`, `wa521`,
  `wa530`, `za530_pro`.
- Prior `/path/to/scratch/decrypted-all/n3arch-*` and `fw1000-*` attempts are
  **not valid coverage**: every entry is `verified:false` / wrong-generation key with
  chunk checksum mismatch.

### 5.4 SDRH data blobs (not code, reviewed)

`amt.bin` (428,128 B; dense/sparse calibration payload, section id `0x21` per G3
analysis), `pwr.bin` (123,248 B; 15 × 8 KiB power tables), `ipc.bin` (608/816/864 B;
IPC queues), `cp_nvram.bin` (1,120 B), `rf_nvram.bin` (10,336 B), `share_info.bin`
(80 B). They are data, not decompilation targets, but must be accounted for in the
manifest and format notes.

---

## 6. CEVA-X / tooling status

- Local E420Z SDK:
  `references/repos/E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm`
  (commit `4f6afae`), Python 3.8+ stdlib only; `tests/test_sdk.py` →
  `simulated 10 examples / OK` (verified 2026-12-17).
- AUR: `trace32` `2020_02_000121039-1` is orphaned, out-of-date 2023-03-27,
  `REQUIRES MANUAL DOWNLOAD`, depends on `qt4`, `libjpeg6-turbo`, `openmotif`;
  `python-lauterbach-trace32-rcl` 1.1.6-1, `python-lauterbach-trace32-pystart`
  0.7.0-1, `python-lauterbach` 0.0.3-1 exist; no `ceva-x`/`cevax`/`trace32-ceva`
  package.
- Lauterbach supports CEVA-X (`X16xx`, `X1/X2`, `BX/XC/XM`) per
  `/supported-platforms/architectures/ceva-x`, but the product catalog lists a
  **CEVA-X Front-End floating license** and an **AutoFocus II Trace Probe for CEVA-X**.
- Lauterbach portal downloads (`portal.lauterbach.com/downloads/...`) require
  Keycloak login; the Directus `metadata_software_downloads` collection returns 403
  unauthenticated. No TRACE32 archive could be downloaded without an account.

---

## 7. Non-ELF, config and data inventory (reviewed; no code)

- `root/`: 341 JSON, 196 shell scripts, 30 RC, 29 WAV, XML/conf/prop/CIL/Python
  scripts, zoneinfo `tzdata`, test image data, `etc/sepolicy.dbg`, `otacerts.zip`,
  public keys, `etc/firmware/regulatory.db`.
- `root_vendor/`: SELinux CIL/compiled policy, `wl_strm/*.bin` stream parameter blobs,
  board config INI files, public keys, `NOTICE.xml.gz`, `modem_firmware/sparrow2`
  SDRH data listed in §5.4.
- Backup data partitions: `gpt`, `env`, `panic`, `factory`, `factory_raw`, `cali`,
  `cali_raw1/2`, `meta_raw`, `blackbox`, `cache`, `userdata`, `media`, `upgrade`
  (ext4/exfat/UNR0/GPT data); `system`/`vendor` contents are extracted into the ELF
  inventory; `system_2`/`vendor_2` are slot mirrors.
- Non-ELF code-bearing files are only `Image_k2`, `ramdisk_k2.img` (one unique ELF),
  the raw MCU blobs and encrypted containers listed above.

---

## 8. Frida / dynamic coverage

No N3 Frida scripts, agent binaries, traces or hit-lists exist in the repo or bench
scratch. Dynamic work on N3 used `LD_PRELOAD` mods, `s2_ap_hook`, DUML/blackbox
commands, `/dev/ttyS1` LK console and read-only probes. Therefore every N3 component
has **zero documented Frida coverage**; static closure does not depend on Frida.
