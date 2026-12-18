# ZV900 Ghidra Pass — Coverage & Key Functions

**Status:** baseline pass completed 2026-12-13; gap-closure pass 2026-12-17; vendor-variant, K2, inactive-slot build `10.00.79.45` and active-raw recovery pass 2026-12-18 (`STATIC` offline analysis).
The baseline pass indexed 148 programs (9 host E3T, 132 unique Pigeon rootfs ELFs,
7 G2 AP display ELFs) with Ghidra 12.2 (Java 21); the 6 raw ARM images were
summary/selected-C only and the 3 CEVA-X DSP images had no Ghidra processor.
The 2026-12-17 closure pass added the missing AP/display/priority/TA ELFs, full
raw-image indexes, retried failed functions and decoded the DSPs with the
external CEVA-X SDK. The 2026-12-18 late pass added the inactive slot 1 AP
rootfs (build `10.00.79.45`), the active-slot raw-only hidden files, the second
Pigeon build's changed rootfs ELFs/kernel/LK/RTOS, and decoded every unique
Pigeon X-image variant. Published:
[`zv900-0105-plus.csv.gz`](../reversing/index/zv900-0105-plus.csv.gz) —
**840 programs, 749,833 functions, 527,673 named, 0 failures**
(all 14 late empty hashes were recovered: 7 via debug-stripped/minimal
reanalysis and a Thumb TBH JumpTable override, 4 Pigeon RTOS functions via a
semantically equivalent redundant-branch NOP, and the final 3 (two busybox
wrappers, `sqlite3VdbeExec`) via a patched Ghidra 12.2 decompiler build with
targeted decompiler bugfix guards; see
[`../reversing/residual-functions.md`](../reversing/residual-functions.md)).

> **Safety:** fully offline. No USB/ADB, no flash, no vendor binaries or keys in
> the repository. Outputs live under `/tmp/opencode/zv900/ghidra_out/` on the
> bench machine.

---

## 1. Coverage

| Group | Files | Programs | Notes |
|---|---:|---:|---|
| Host E3T binaries | 9 | 9 | `dji_sys`, `dji_sdrs_agent`, `dji_blackbox`, `dji_amt`, `duss_shell`, `dji_mb_ctrl`, `libduml_frwk.so`, `libduml_hal.so`, `brload` |
| Pigeon rootfs ELFs | 132 | 132 | all unique ELFs: `dji_sys`, `dji_hdvt_gnd`, `dji_amt`, `dji_blackbox`, `duss_shell`, `dji_mb_ctrl`, `libduml_*`, `libdji_*`, kernel modules, system tools |
| G2 AP display ELFs (baseline) | 7 | 7 | pulled display set: `dji_glasses`, `libdisp_eng.so`, `libduml_fb.so`, `libduml_hal.so`, `libduml_media.so`, `libewplatform_unity.so`, `libwlm.so` |
| Raw ARM images | 6 | 6 in closure index | `TZOS`, `vmlinux` (decompressed zImage), `RTOS`, `M0IM`, `BLLK`, `BLFA` (0 funcs); summary pass 2026-12-13, full ExportIndex 2026-12-17 |
| DSP images | 3 | 0 Ghidra | `X164`, `X450`, `X451`: CEVA-X family DSP, no Ghidra processor; decoded/segmented offline with the external SDK ([`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md)) |
| **Baseline indexed total (2026-12-13)** | **148** | **148** | **117,761 functions / 87,899 named / 16 failed** |
| Full G2 AP `/system`+`/vendor` ELF set (closure) | 486 | 486 unique hashes covered | 91 were already in the earlier gap closure; **395 new ELFs** indexed in 4 batches (234,403 rows) |
| Pigeon vendor RTOS variants + K2 images (2026-12-18) | 15 | 15 | 12 new unique Pigeon RTOS variants (80,356 rows), `Image_k2.bin` (12,691), `ramdisk_k2_busybox` (3,142) |
| **Closure indexed total (2026-12-18, pre-slot1)** | **641** | **641** | **542,190 functions / 367,788 named / 13 documented failures** (+493 programs over baseline) |
| Active raw slot 2 AP (`p14`/`p16`) recovery | 506 ELF in raw slots | +1 new program | live `/system`+`/vendor` had 926 files / 486 ELF; raw adds 31 files (20 ELF). 19 ELFs hash-match slot-1 copies; active-only `system/xbin/su` indexed as `v19109_su` (50 rows, 0 failures) |
| Inactive slot 1 AP rootfs (`p13`/`p15`, build `10.00.79.45`) | 506 ELF | 155 new programs | 4 batches (`v13472_*`), **121,767 rows** (28,855 + 28,455 + 31,279 + 33,178); `v13472_sh:0x00111c78` was recovered by minimal full-body reanalysis (2026-12-18 late); remaining 351 ELF hashes already covered by active/baseline sets |
| Inactive Pigeon build (`10.00.79.45`) | 40 changed rootfs ELF + 4 raw/RTOS | 43 programs | changed rootfs ELFs 40 (`pigeon_13472_*`, 31,352 + 23,882 = 55,234 rows), old `pigeon_wm169_unit` RTOS (6,659), `pigeon_13472_vmlinux.bin` (23,502), `pigeon_13472_BLLK.bin` (431); `BLFA` 0 funcs. **85,826 rows**; retries recovered `adbd` and 5 `libLLVM` empties |
| **Final merged total (2026-12-18)** | **840** | **840** | **749,833 functions / 527,673 named / 0 failures** (+199 programs over pre-slot1 closure; residual passes recovered all 14) |

Raw load addresses: `TZOS` `0x1F600000`, `vmlinux` `0xC0008000`, `RTOS`
`0x10020000`, `M0IM` `0x0FFFC000`, `BLLK` `0xFAB80000`, `BLFA` `0xFABAE000`.
Ghidra reports the function addresses already rebased to those values.

### Key binaries and function counts

| Program | Language | Functions |
|---|---|---:|
| `normal_vmlinux.bin` | ARM:LE:32:v7 | 23,502 |
| `cp_RTOS.bin` | ARM:LE:32:v7 | 6,659 |
| `host_libduml_frwk.so` | AARCH64 | 2,981 |
| `host_dji_sys` | AARCH64 | 1,977 |
| `host_dji_sdrs_agent` | AARCH64 | 953 |
| `host_libduml_hal.so` | AARCH64 | 1,668 |
| `pigeon libduml_frwk.so` | ARM:LE:32:v8 | 3,210 |
| `pigeon dji_sys` | ARM:LE:32:v8 | 1,628 |
| `pigeon libduml_hal.so` | ARM:LE:32:v8 | 1,607 |
| `pigeon dji_hdvt_gnd` | ARM:LE:32:v8 | 944 |
| `pigeon dji_blackbox` | ARM:LE:32:v8 | 603 |
| `pigeon dji_amt` | ARM:LE:32:v8 | 308 |
| `pigeon duss_shell` | ARM:LE:32:v8 | 303 |
| `host_dji_blackbox` | AARCH64 | 585 |
| `host_dji_amt` | AARCH64 | 300 |
| `host_duss_shell` | AARCH64 | 253 |
| `pigeon dji_mb_ctrl` | ARM:LE:32:v8 | 126 |
| `normal_TZOS.bin` | ARM:LE:32:v7 | 1,174 |
| `bootarea_BLLK.bin` | ARM:LE:32:v7 | 431 |
| `cp_M0IM.bin` | ARM:LE:32:v7 | 15 |
| `pigeon_13472_vmlinux.bin` | ARM:LE:32:v7 | 23,502 |
| `pigeon_13472_system__lib__libLLVM.so` | ARM:LE:32:v8 | 23,882 |
| `v13472_libew_gls.so` | AARCH64 | 28,855 |
| `v13472_libFlightRecordEngine.so` | AARCH64 | 9,624 |
| `v19109_su` | AARCH64 | 50 |

---

## 2. Key functions recovered

The Ghidra summaries independently confirm the hand analysis in
[`pigeon-sdr-command-map.md`](../sdr/pigeon-sdr-command-map.md):

| Function | Program | Why it matters |
|---|---|---|
| `hdvt_sdr_debug_read` / `hdvt_sdr_debug_write` | Pigeon `dji_hdvt_gnd` | the SDR debug read/write surface (`SDR_AP_CMD_SDR_DEBUG_READ/WRITE`) |
| `hdvt_send_cmd_to_cp` | Pigeon `dji_hdvt_gnd` | the `0xFEEDFACE` AP→CP frame writer |
| `sys_run_cmd` / `popen_run_cmd` | Pigeon `dji_sys`, host `dji_sys`, `libduml_frwk` | command execution helpers (fixed/format strings in `dji_sys`) |
| `duss_event_register_dynamic_command` | Pigeon/host `dji_sys`, `libduml_frwk` | dynamic DUSS command registration |
| `amt_alloc_and_run_task_thread` | Pigeon/host `dji_amt` | AMT `cmdstr` → `popen` root-exec path |
| `log_expo_generate_todo_list` | host `dji_blackbox` | second-order filename→shell sink (`tar|pv|pigz`) |
| `boot_verify_init` | `bootarea_BLLK` | LK SE-LCS/partition gate |
| `duss_mb_create_route_table` | Pigeon services | route-table setup |
| `duss_event_send_sync` | Pigeon services / `duss_shell` | DUSS message send |
| `secure_debug` paths | Pigeon `dji_amt`/`dji_sec`/`dji_sys`, `libdji_secure` | AMT/factory auth |
| `sa_relay_init` / `sa_relay_task_entry` / `sa_relay_bulk_channel_deactive` | host `dji_sdrs_agent` | the die relay (liveview + bulk channels) |
| `sdrs_bulkmt_v2_channel_{active,read,write,parse}` | host `dji_sdrs_agent` | the bulk-multichannel v2 transport on the die interface |
| `sa_switch_multi_firmware` / `sa_relay_route_switch` | host `dji_sdrs_agent` | the boot-time `multi_type` firmware re-link + route switch |
| `duss_hal_gpio_set_value` / `duss_hal_gpio_set_direction` | host `dji_sdrs_agent` | the `gpio0` die reset that starts the BootROM/LK path |

---

## 3. Outputs and reproduction

Outputs (local, not committed):

```text
/tmp/opencode/zv900/ghidra_out/<program>.summary.txt   # program, functions, symbols, interesting strings
/tmp/opencode/zv900/ghidra_out/<program>.decomp.c      # selected decompiled functions
```

The reusable post-script is in [`tools/ghidra/ExportSummary.java`](../../tools/ghidra/ExportSummary.java).
The three input lists (`ghidra_host.list`, `ghidra_pigeon_key.list`,
`ghidra_pigeon_rest.list`) and the raw commands are in the bench scratch area;
the general form is:

```sh
JAVA_HOME=/usr/lib/jvm/java-21-openjdk \
PATH=/usr/lib/jvm/java-21-openjdk/bin:$PATH \
GHIDRA_OUT=/tmp/opencode/zv900/ghidra_out \
/opt/ghidra/support/analyzeHeadless /tmp/opencode/zv900/ghidra_proj host \
  -import $(cat ghidra_host.list) \
  -postScript ExportSummary.java -scriptPath tools/ghidra \
  -analysisTimeoutPerFile 300 -deleteProject
```

Raw ARM images use `-loader BinaryLoader -loader-baseAddr <addr> -processor
ARM:LE:32:v7` (see the raw script in the scratch area). The DSP images have no
matching Ghidra processor; they remain a static-data analysis target.

---

## 4. Limitations

- Ghidra's function count includes thunks/external stubs; it is a coverage
  metric, not a count of unique functions.
- The DSP images (`X164`, `X450`, `X451`) are CEVA-X family DSP code (see
  [`../dsp/README.md`](../dsp/README.md) for the ISA/tooling reference); no Ghidra
  language exists. They are imported as data only (or skipped).
- The host and Pigeon binaries are stripped; function names are Ghidra
  `FUN_*` except where dynamic symbols/strings identify a routine.
- The pass is offline; live behavior is in
  [`pigeon-zv900-architecture.md`](../sdr/pigeon-zv900-architecture.md) and the
  bench live-root notes.

---

## 5. Full function index (2026-12-13)

The narrative pass above exported only the first 60 functions per program
(`ExportSummary.py` caps at `count >= 60`), which is fine for reading hot
paths but useless as an index. A second, complete pass was run over the same
148 programs with `ExportIndex.java`:

- every function is decompiled (not just the first N), body normalised
  (comments and whitespace stripped) and hashed with SHA-256
- output: one row per function, `binary,addr,addr_hex,size,hash,name`
- project: `~/builds/ghidra-zv900/zv900index`, niced, ~2 h wall clock

| Metric | Value |
|---|---:|
| Programs | 148 |
| Functions | 117,761 |
| Named symbols (non-`FUN_*`/`thunk_*`) | 87,899 |
| Functions that failed to decompile | 16 (0.01 %) |
| Index size (gzip) | 5.9 MiB |

Largest trees: `libLLVM.so` 23,882 functions, `libduml_fastrtps.so` 7,450,
`simpleperf32` 6,696, `libicuuc.so` 4,001, `busybox` 3,894.

Published as
[`findings/reversing/index/zv900-0105.csv.gz`](../reversing/index/zv900-0105.csv.gz)
with the coverage table in [`findings/reversing/FUNCTION_INDEX.md`](../reversing/FUNCTION_INDEX.md).

**Scope warning:** this index covers **one release tree**, the live bench unit
build `10.00.81.84` (newer than the public `01.05` package build
`10.00.70.96`). It is not a per-release matrix: the public packages are
`UFIE`-sealed and contain no plaintext ELF at all (see
[`zv900-firmware-matrix.md`](zv900-firmware-matrix.md#catalog-wide-payload-scan--no-version-is-extractable-updated-2026-12-18)),
so versions other than the one on the unit cannot be indexed without the key.

---

## 6. Gap-closure pass (2026-12-17)

The closure pass is recorded in
[`zv900-decompilation-workplan.md`](zv900-decompilation-workplan.md) and
[`zv900-decompilation-gaps.md`](zv900-decompilation-gaps.md). Results:

- **12 missing pulled AP ELFs** indexed: the 7 update/firmware CLIs/libs, the
  AP `icc_chnl.ko`, `dji_arhome`, `test_icc2`, `libapp_util.so` and the 68 MB
  `libew_gls.so` (29,426 functions; one function retried with a 200 MB payload
  limit). All 27 previously pulled AP ELFs now have an index entry.
- **11 new G2 display/OMX/mdc ELFs** pulled from the live unit (the remaining
  `libdji_display.so`, `libwlm_liveview.so`, `app_liveview_pipe.json` are absent
  on the unit and recorded as missing), plus **55 priority AP ELFs** (7
  services + 48 kernel modules, 13,227 functions) indexed; an AP inventory of
  926 `/system`+`/vendor` files (324 libraries/modules) was recorded.
- **6 raw ARM images** fully indexed: `normal_TZOS.bin` (1,174), `normal_vmlinux.bin`
  (23,502), `cp_RTOS.bin` (6,659), `cp_M0IM.bin` (15), `bootarea_BLLK.bin` (431),
  `bootarea_BLFA.bin` (0 functions, data/stub).
- **Pigeon rootfs 16 failed functions:** 14 retried to non-empty hashes (longer
  timeout, larger decompile payload/bad-data limits); 2 remain deterministic
  Ghidra low-level failures documented with disassembly fallback:
  `pigeon_system__bin__simpleperf32` `0x001afdb4` `DecodeIITType` and
  `pigeon_system__xbin__busybox` `0x001228d0` `FUN_001228d0` (both were
  recovered later by the JumpTable override and patched Ghidra guard).
- **Pigeon TA** `vendor/ta/e91c9402-…ta` unwrapped to an ARM/Thumb ELF
  (`TZTA_embedded.elf`), analyzed with mixed-mode seed and indexed: 532
  functions, 0 empty hashes.
- **CEVA-X `X164`/`X450`/`X451`:** full disassembly listings, base/address
  decision (`base=0`, 18-bit branch-target canonicalization), line/cell
  segmentation and call/CFG candidate maps in
  [`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md).
- **Full AP `/system`+`/vendor` pull (2026-12-17, read-only):** all **926 regular
  files** (329 MiB, 166 symlinks) pulled and SHA-256 recorded; **486 unique ELF
  files** in the rootfs — 91 already covered, **395 new ELFs (117.9 MiB)**
  indexed in 4 balanced batches (62,445 + 52,897 + 55,526 + 63,535 =
  **234,403 rows**). 10 batch failures were retried: 3 recovered (`iotop`,
  `libLLVM_android.so`, `media-launch-1.0`), 7 remain deterministic Ghidra
  native/error cases documented with disassembly evidence. All 8 AP partitions
  (`boot0/1`, `scp` ×2, `tos` ×2, `normal` ×2, 136 MiB) were also pulled
  read-only; they are `PRAK`/`TBIE` sealed and no public TBIE key verifies their
  `plain_cksum`, so AP kernel/LK/ramdisk remain encrypted blobs.
- **Merged index:** [`findings/reversing/index/zv900-0105-plus.csv.gz`](../reversing/index/zv900-0105-plus.csv.gz)
  (**641 programs, 542,190 rows, 367,788 named, 13 empty hashes** = the 2 Pigeon,
  7 AP and 4 Pigeon RTOS-variant documented failures). Baseline `zv900-0105.csv.gz` remains unchanged.
- **Vendor Pigeon variants and K2 images (2026-12-18):** 13 unique `cp.img`
  variants in AP `/vendor/modem_firmware` decrypt with `TBIE-2020-02`; 12 new
  unique RTOS images indexed (80,356 rows; 4 deterministic failures), plus
  `Image_k2.bin` (12,691) and `ramdisk_k2_busybox` (3,142); see
  [`zv900-pigeon-variants.md`](zv900-pigeon-variants.md).
- **TRACE32 closed as no-go:** requires a license for disassembly/analysis; the
  free software only permits browsing. The external E420Z CEVA-X SDK remains
  the working decoder (`../dsp/tooling.md` §8).

---

## 7. Inactive slot 1 build `10.00.79.45` and active raw recovery (2026-12-18 late)

Read-only raw partition pulls recovered both AP slots and both Pigeon builds:

- **Slot 1 (`p13`/`p15`, build `10.00.79.45`, display build `13472`)**:
  506 unique AP ELFs, of which 155 new hashes were indexed as `v13472_*`
  in four batches (121,767 rows; `v13472_sh` `0x00111c78` `expand` was
  recovered in the late residual pass by minimal full-body analysis). All 40
  changed Pigeon rootfs ELFs were indexed as `pigeon_13472_*`
  (31,352 rows in the 39-file batch + 23,882 for `libLLVM.so`); the older
  `pigeon_wm169_unit` RTOS added 6,659 rows; `normal_vmlinux.bin` (kernel
  `4.9.130-rt125-g7603def9`) added 23,502 rows; `bootarea_BLLK` added 431;
  `bootarea_BLFA` is 128 B data (0 functions). RetrySingle recovered the
  deterministic empties in slot-1 Pigeon `adbd` (`0x0004c830`, 752 s) and
  `libLLVM` (the same five addresses as the active build; see bench
  `gap_run/out/slot1_pigeon_*_retry.log`).
- **Active raw slot 2 (`p14`/`p16`, build `10.00.81.84`, display build `19109`)**:
  957 regular files / 506 unique ELFs vs 926 / 486 from the live shell. The 31
  hidden files (20 ELF + 11 non-ELF) include `adbd`, `logd`, `vold`, `netd`,
  `servicemanager`, `tombstoned`, `su` and SELinux policy files; raw extraction
  shows 19 of the 20 ELFs are byte-identical to slot-1 files already indexed
  and only active `system/xbin/su` (`v19109_su`) is new (50 rows, 0 empty).
- **Merged index QA:** 840 programs, 749,833 rows, 527,673 named, **0 empty
  hashes** (0 duplicates, all hashes valid 64-char hex) after the residual
  passes. The final 3 rows (two byte-identical busybox wrappers and
  `libsqlite` `sqlite3VdbeExec`, size 1,244 → 55,152) were recovered with the
  patched Ghidra decompiler guards; see
  [`../reversing/residual-functions.md`](../reversing/residual-functions.md).
  Bench evidence: `gap_run/out/` reports/logs and `gap_run/in/slot{1,2}_raw_inventory.tsv`;
  device/OTA state is in
  [`zv900-device-images-and-partitions.md`](zv900-device-images-and-partitions.md).

