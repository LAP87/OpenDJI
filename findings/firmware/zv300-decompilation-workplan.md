# Goggles N3 (ZV300) — workplan to close all decompilation gaps

**Status:** completed 2026-12-17 (P0–P9 executed; results in [`zv300-decompilation-closeout.md`](zv300-decompilation-closeout.md))
**Companion gap inventory:** [`zv300-decompilation-gaps.md`](zv300-decompilation-gaps.md)
**Baseline:** `ZV300 01.00.0900` build `29024`; cross-checked against `01.00.1000`
(`fw-1000`).
**Rule:** everything is offline unless a task is explicitly marked *device-gated*.
Device-gated work is read-only or volatile RAM-only: no flash/OTP/efuse/RPMB writes,
no TX/PA/TXDFE activation, no persistent `/system` or `/vendor` modification, and the
existing safe-restore/root guard procedures apply. Never copy vendor binaries, keys or
decrypted firmware into the repository.

---

## 0. Definition of done (100 % coverage)

A closed N3 audit means **every code-bearing artifact in the image is accounted for**
in `$GAP/manifest.tsv` and has one of these explicit outcomes:

1. **Ghidra-decompiled/indexed:** every function has a non-empty normalized body hash
   and body in the scratch export; failed functions have either a successful retry or
   a documented disassembly/fallback note. This includes all 603 unique ELF:er in
   `root`/`root_vendor`, the nested crash-ramdisk ELF, and raw ARM programs
   (`Image_k2`, Sparrow2 AP/CP/CP2/L1C/L1C2/SCP/LK, `gnssmodem`, `wcnmodem`).
2. **Non-Ghidra ISA fully classified:** every CEVA-X DSP cell/line is classified as
   recognized code, known data/padding, or explicit unknown encoding, with saved
   full listings, code/data masks and call/CFG maps.
3. **Plaintext/decrypted and analyzed, or externally blocked with proof:** encrypted
   containers (`boot0/1`, `normal`, `tos`, `scp`, `ss_dsp*`, `*.ta`, remaining
   Sparrow2 variants) are either extracted through a lawful offline/live route and
   analyzed, or recorded with container/chunk hashes, attempted routes and the exact
   hardware/licence blocker. A blocked item is never reported as decompiled.
4. **Non-code data accounted for:** scripts, configs, SELinux policy, SDRH blobs,
   filesystem images, keys and data tables are classified in the manifest with format
   notes; no opaque code-bearing file remains unexamined.
5. **Index/QA published:** a new merged tag (e.g. `zv300-0900-plus.csv.gz`) contains
   all indexed programs with counts and zero unexplained empty hashes;
   `decompilation-map.md`, `zv300-firmware-matrix.md`, `findings/reversing/README.md`
   and `findings/dsp/tooling.md` carry corrected counts and closed/open status.
6. **Frida (only if explicitly required):** an N3 AP trace run and per-target hit-list
   exist, or the task is explicitly recorded as out of scope. Static 100 % coverage
   does not depend on Frida.

Acceptance checks:

```sh
export ARC=/path/to/opendji-archive/artifacts
export N3=$ARC/zv300-0900
export RADIO=$ARC/sparrow2-plaintext
export BACKUP=/path/to/goggles-backup/n3-20261212-full
export W=/path/to/scratch/zv300
export GAP=$W/gap_run
mkdir -p "$GAP"/{in,index,proj,out,listings,logs,scripts}

# 1. every file in root/root_vendor appears once in the manifest (path or SHA alias)
# 2. all unique ELF hashes have a program row or explicit duplicate/alias row
# 3. every code-bearing container/raw image has an analysis or blocker record
# 4. merged index QA: no empty hash rows unless listed in allowed_failures.tsv
zcat findings/reversing/index/zv300-0900-plus.csv.gz |
  awk -F, 'NR>1 && $5==""' | wc -l   # must equal the documented failure count
```

---

## 1. Workspace, tooling and conventions

Use bench scratch for binaries, outputs, projects and decrypted material:

```sh
export ARC=/path/to/opendji-archive/artifacts
export N3=$ARC/zv300-0900
export RADIO=$ARC/sparrow2-plaintext
export BACKUP=/path/to/goggles-backup/n3-20261212-full
export OTA=$ARC/fw-1000/ota
export W=/path/to/scratch/zv300
export GAP=$W/gap_run
export JAVA_HOME=/usr/lib/jvm/java-21-openjdk
export PATH="$JAVA_HOME/bin:$PATH"
export GHIDRA=/opt/ghidra/support/analyzeHeadless
export CEVA=references/repos/E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm
```

- Existing N3 sweep scripts live in the archive tree:
  `/path/to/opendji-archive/tools/rev/` (`inventory_full.py`,
  `run_matrix.sh`, `ghidra_scripts/ExportDecomp.java`) and the export format is in
  `$ARC/n3-full/zv300-0900/` (`index.csv`, `decomp.c`).
- Copy any maintained Ghidra script into `tools/ghidra/` in the repo; keep the
  existing `ExportDecomp.java` compatible and add a hash-export script (e.g.
  `ExportIndex.java`/`ExportIndexAll.java`) that writes a normalized body hash per
  function and a failure list.
- Deduplicate by SHA-256 before import. Record aliases (e.g. `root/xbin/busybox` ==
  `ramdisk_k2/bin/busybox`; `root/bin/mkexfat` symlink to `mkexfatfs`; `root/vendor`
  symlink to `/vendor`).
- Every input gets a manifest row:
  `name,size,sha256,arch,origin,class,code_status,notes`.
- Never overwrite `findings/reversing/index/zv300-0900.csv.gz`; publish a new tag
  after QA. Keep the baseline hash:

```sh
sha256sum findings/reversing/index/zv300-0900.csv.gz > "$GAP/out/baseline.sha256"
```

---

## 2. Task breakdown

### P0 — Inventory, manifest, classification and script freeze (0.5 day, offline)

1. Build `$GAP/in/manifest.tsv` for:
   - all 771 ELF paths / **603 unique ELF SHA-256** under `$N3/root` and
     `$N3/root_vendor` (arch, E_TYPE, size, path aliases);
   - the nested `root/bin/ramdisk_k2.img` contents and its unique x86-64
     `usr/bin/busybox`;
   - all non-ELF files in `root`/`root_vendor` (scripts/configs/policies/SDRH/TA/DSP/
     `wl_strm`/keys/data) with class tags;
   - every backup partition in `$BACKUP` and every image in `$OTA`
     (`bootarea`, `normal`, `tos`, `scp`, `system`, `vendor`, `compatibility`);
   - all 36 Sparrow2 radio containers across the 7 variant sets plus their SDRH files.
2. Confirm the exact baseline audit counts in `$GAP/out/baseline_counts.txt`:
   - canonical `n3-full/zv300-0900`: 587 binaries, 381,558 rows, 11 failed;
   - legacy `decomp`+`decomp-rest`: 601 unique ELF hashes (16 not in canonical;
     `gps.default.so` and `unicore_fw_load` only in canonical);
   - union 603 unique ELF in `root`/`root_vendor`; + nested x86-64 busybox = 604;
   - encrypted/blocked code inventory: 4 AP container families, 2 raw MCUs, 2
     `dspimage`, 2 TAs, 30 Sparrow2 core containers, BootROM/mask-ROM.
3. Copy/adapt scripts:
   - `ExportDecomp.java` from archive to maintainable `tools/ghidra/`;
   - add `ExportIndexAll.java` / `RetryFailed.java` if body hashes and failure
     handling are not already provided by the G2 tooling;
   - a manifest builder + QA checker.
4. Verify baseline hashes of existing decomp outputs; record any mismatch in
   `$GAP/out/baseline_discrepancies.md`.

**Done:** manifest has one canonical row per unique artifact/alias; zero
unclassified code-bearing entries; baseline hashes and counts saved.

---

### P1 — Close AP userland ELF gaps and nested code (1–2 days, offline)

**P1a — Retry the 11 canonical failed functions (and `fw-1000` extra):**

Inputs from §2.1 of the gap inventory. Re-run each affected binary with:
- longer per-function decompile timeout (600–1200 s vs the old 90 s limit);
- `-analysisTimeoutPerFile 3600`; keep the Ghidra project so it can be resumed;
- optional alternative decompiler options (`RetryFailed.java`: disable parameter-ID
  simplification / cap instructions) and, if still failing, a saved disassembly +
  control-flow note in `$GAP/out/failed_functions.md`.

```sh
GHIDRA_INDEX_OUT="$GAP/index/p1_retry" "$GHIDRA" "$GAP/proj/p1_retry" p1_retry \
  -process <program> \
  -scriptPath "$GAP/scripts" \
  -postScript RetryFailed.java
```

Record every target with `addr,name,size,ok,hash,fallback_note`.

**P1b — Bring the 16 legacy-only ELF:er into the canonical pass/index:**

- 14 ELF32 (`root/xbin/busybox`, `root/bin/{schedtool,sadc,sadf,blktrace,blkparse,`
  `btt,iotop,bulk,mpstat,iostat,pidstat,trace-cmd,sar}`) — import with
  `ARM:LE:32:v7` Thumb loader at the ELF image base; retain symbol names from existing
  `decomp-rest/*.c`.
- 2 tiny ELF64 (`root/lib64/ld-android.so`, `root/lib64/libWorkModeSimulator.so`) —
  lower the inventory min-size or import explicitly; document that `ld-android.so`
  has 0 recovered functions.
- Produce body-hash rows for all of them in the new index and record the legacy-file
  provenance.

**P1c — Nested crash-ramdisk ELF:**

- Extract `root/bin/ramdisk_k2.img` into scratch (gzip cpio, 580 entries):
  - map `bin/busybox` → `root/xbin/busybox` alias (legacy C already covers it);
  - record `usr/bin/busybox` (x86-64, 972,400 B) as a unique non-N3-executable build
    artifact; either index it in a separate x86-64 program row or mark it
    `non_target_arch` with hash and evidence — it must not remain unexamined;
  - archive/copy the readable scripts (`rcS`, `inittab`, `profile`, `fstab`) and
    classify them as source, not decompilation targets.

**P1d — Reproducible merged AP index:**

```sh
# merge existing baseline rows + P1a/P1b/P1c rows (dedupe by binary+addr, keep SHA)
python3 "$GAP/scripts/merge_index.py" \
  --base findings/reversing/index/zv300-0900.csv.gz \
  --add "$GAP/index/p1_retry" --add "$GAP/index/p1_legacy" \
  --out "$GAP/index/zv300-0900-plus-partial.csv.gz"
```

**Done:** 11 (+ fw-1000 extra) failures resolved or documented; all 16 legacy ELF:er
and nested x86-64 busybox accounted for in the index/manifest; zero empty hashes
outside documented failures.

---

### P2 — Crash kernel `Image_k2` and ramdisk (1–2 days, offline)

1. Parse the `Image_k2` header (`root/bin/Image_k2`, 5,212,168 B; ARM64 Linux Image,
   `Linux version 5.4.123-rt59-g9f5c230d0af7-ab29024`). Record magic/`text_offset`,
   entry, image_size and load base; reconcile with the kernel command line
   (`crashkernel=12M`, `Image_k2` kexec target).
2. Import as raw ARM64 binary into Ghidra (one project, no `-deleteProject` until
   verified). Use the ARM64 loader with the header-confirmed base; validate entry/vector
   and string xrefs before accepting analysis.
3. Export full function index + normalized body hashes + C body (or streaming C file);
   record function count, failures, memory map, key `kpanic`/`kexec`/`dji_crashdump`
   routines and `Image_k2`-specific drivers/strings (`kpanic_part_init`,
   `start_dji_system_k2.sh` path, etc.).
4. Fully classify `ramdisk_k2.img` (already extracted in P1c): every entry/symlink/
   script/ELF; verify `Image_k2` + ramdisk are the complete kexec crash-kernel pair and
   that no other nested code exists. Record hashes and the x86-64 busybox status.
5. If `normal.img` is later decrypted in P3, diff `Image_k2` against the production
   kernel to identify omitted drivers (e.g. `/dev/unrd`, mirror devices) and note the
   boundary.

**Done:** `Image_k2` has a complete function index/C export or concrete failed-function
list; every ramdisk entry is classified; no nested code is unaccounted for.

---

### P3 — AP boot chain, production kernel, TEE and AP-SCP (device-gated, 1–3 days)

**P3a — Offline container completion (do first):**

- Parse and hash every chunk of:
  - `boot0.img`, `boot1.img`, `$OTA/bootarea.img` (`bootloader` `BLLK`/`BLFA` +
    `M7firmware` `M7FW`; 2 images per boot partition + `PL*I`/`BDIF`);
  - `normal.img`, `normal_2.img`, `$OTA/normal.img` (`KERN`, `KN01`–`KN16`, `LRFS`,
    `LDTB`, `DTB`, `DTB2`–`DTB4`);
  - `tos.img`, `tos_2.img`, `$OTA/tos.img` (`LATF`, `TZOS`);
  - `scp.img`, `scp_2.img`, `$OTA/scp.img` (`BLM0`, 81,344 B).
- Reconcile A/B slots (`boot0` fw-1000 date 2026-06-09 vs `boot1` fw-0900 date
  2026-03-25) and verify the encryption-layer conclusion. Try only documented/public
  key families against the outer PRAK/TBIE layer; record negative results rather than
  guessing inner keys.

**P3b — Read-only live acquisition on an N3 bench unit (only with rooted session and
existing safe-restore guard):**

1. Use the existing root workflow (`tools/root/n3_auto_root.sh`,
   `tools/safe-restore/`) without writing any partition; verify identity
   `e3t_zv300`/`01.00.0900`.
2. Dump AP DRAM read-only via the documented N3 `/dev/mem` path (`/dev/mem` readable
   on N3; `00000000-3b9fffff` system RAM) to scratch, with hashes and ranges. Search
   the dump for the production kernel text/data (ARM64 signatures, `Linux version`,
   `dji,kpanic`, `/dev/unrd`, `/dev/block/mirror` strings), reconstruct a raw/ELF
   image and import it with ARM64 Ghidra. Also look for the in-RAM initramfs/DTB and
   recover boot config/keys (`/res/keys`) if present.
3. Try read-only kernel interfaces (`/proc/kallsyms`, `/proc/iomem`, `/sys/kernel`,
   debugfs, `dji_fulldump`/crashdump paths) for the production kernel layout and
   module addresses; record every denied or unavailable interface.
4. For `M7firmware`, `bootloader` LK (`BLLK`/`BLFA`), TZOS and AP-SCP: attempt only
   read-only acquisition routes (live RAM windows during boot if accessible, UART
   console/crash logs, vendor read-only debugfs/DUML paths, existing recovery dumps).
   Do not unlock JTAG/secure debug, burn fuses, or write boot partitions.
5. If a payload cannot be obtained, write a blocker record per chunk with container
   hash, chunk metadata, tried routes, exact error/denial and required external
   hardware/licence. Do not mark it decompiled.

**P3c — Analysis if plaintext is obtained:**

- Import each recovered ARM/Thumb/AArch64 raw image at the base confirmed by vector
  table/load mapping; index all functions + body hashes; map boot chain, M7 firmware,
  TZOS, AP-SCP, production kernel and ramdisk; cross-check boot slot/UNR0 logic against
  existing `findings/root-and-security/lk-boot-and-slot-fallback.md` and
  `update-engine-repair.md`; correct any inferred claims that become decidable.

**Done:** every chunk in the four AP container families is either decompiled/indexed
from plaintext or has a signed-off blocker record; production kernel and boot chain
status is unambiguous; no partition was modified.

---

### P4 — SoC vendor MCU, DSP-firmware and TAs (1–2 days, offline-first)

1. **`gnssmodem.bin`** (593,878 B, raw ARM Thumb):
   - confirm vector table/link base (`SP=0x000a3f08`, reset `0x00053c2d`; base 0
     candidate), import as `ARM:LE:32:v7` raw binary in Ghidra, export full index +
     body hashes/C + memory map/strings (`GNSS_18BL_`, `eic_*`, timers, busmonitor).
2. **`wcnmodem.bin`** (947,120 B, raw ARM Thumb):
   - derive the load base from the vector table/entry (reset candidate `0x00100319`;
     test base candidates such as `0x00100000` against branch/reset plausibility),
     record mapping, then Ghidra full index/C/map/strings (`WCN_VER`, `nvic_fault.c`,
     `task_monitor_pm.c`, pseudo-ATC).
3. **`ss_dsp0.fw` / `ss_dsp1.fw`** (each 35,968 B, `IM*H` `dspimage`/`DIMG`):
   - document header/chunks (`DATE`/`DATE`/`DATI`/`CODI`, addresses);
   - attempt only known/public container keys; if still opaque, try read-only live
     retrieval from the corresponding Eagle DSP memory window (if safely readable via
     AP `/dev/mem`) and verify checksums;
   - if decrypted, identify ISA/loader format and produce disassembly/analysis or
     document why it is data-only.
4. **`djita.ta` / `teeta.ta`** (203,296 / 284,384 B, `IM*H` `TZTA`):
   - parse container metadata/chunks; try public/known key families;
   - inspect any read-only live AP/vendor interface for TA loading/metadata, without
     invoking secure debug unlocks;
   - if not decryptable, record opaque-container proof; if a plaintext ELF/ARM TA is
     obtained, add to Ghidra index with its TEE ABI/strings documented.

**Done:** manifest status for all six files; raw MCUs fully indexed/decompiled;
encrypted files decoded+analyzed or explicitly hardware/key-blocked with hashes.

---

### P5 — Sparrow2 N3 radio: all variants, cores and LK (2–5 days; offline + device-gated)

**P5a — Offline catalog of all N3 radio containers:**

- Enumerate all 7 variant sets under `$N3/root_vendor/modem_firmware/sparrow2/` and
  verify the 35 core containers + `bootarea.img`; hash every container/chunk, record
  IM*H metadata (name/type/date/version/load addresses, `BLLK`/`L1C2`/`CP2`/`BLM0`).
- Record that live `za530_lite` plaintexts and radio LK/BLFA exist in `$RADIO`, and that
  `.opendji-safe/decrypted-all/n3arch-*` / `fw1000-*` are invalid wrong-key outputs
  (`verified:false`).
- Parse/document SDRH data: `amt.bin` (section structure/tables), `pwr.bin` (15×8 KiB
  tables), `ipc.bin` (queues), `cp_nvram.bin`, `rf_nvram.bin`, `share_info.bin`.

**P5b — Device-gated live extraction of the remaining 30 core containers:**

- Reuse the proven volatile N3 LK staging path (`sdr/sparrow2_lk_dump.py` /
  `s2_ap_bringup.py`, `mb 0x6110bcc9 0x57` non-jump patch, fastboot flash into RAM,
  read back via LK console/UART): stage each stock signed variant image from
  `$N3/root_vendor/.../{ap,cp,dsp,l1c,scp}.img`, dump plaintext to `$W/plaintext/<variant>/`,
  verify `plain_cksum` and record SHA-256. Never write flash/OTP/radio NVM; restore
  stock by `setprop dji.sdrs_agent_service 1` or power cycle. If a variant cannot be
  staged, record exact blocker and reason.
- Also capture radio LK/BLFA if not already matching `$RADIO/lk_bllk.bin`; record
  parity against G3 LK.

**P5c — Full Ghidra coverage of every recovered ARM radio image:**

For each variant set, import one raw image per invocation, preserving projects until
verified; validate load bases from vector tables and branch targets before accepting:

| Core | Candidate base / notes |
|---|---|
| AP `ap_BLLK` | header entry/load `0x400`; validate vector/reset |
| CP `cp_BLLK` + `cp_CP2` | header entry `0x70000000`; validate link vs runtime alias; separate CP2 base from chunk metadata |
| L1C `l1c_BLLK` + `l1c_L1C2` | header entry `0x71000000`; separate L1C2 base from chunk metadata |
| SCP `scp_BLM0` | chunk load `0x62000000` per container vs SRAM `0x5FFEC000` runtime; derive/record mapping |
| Radio LK `bootarea` `BLLK`/`BLFA` | `0x61100000` / `0x57000`; import N3 LK independently (remove reliance on G3 surrogate) |
| AP data dumps | `ap_data_20000000.bin`, `ap_data_61001800.bin` — classify data/tables, no decompiler needed |

Export index/body hashes/C (or streaming C per program) and produce per-core function
counts, named symbols, strings, MMIO/xref summary and cross-variant diff. Check all
failed functions and document fallbacks.

**P5d — BootROM/mask-ROM closeout:**

- Record that BootROM `2ca3:0040` is download-only and mask-ROM is not reachable via
  LK/console; cite `findings/sdr/sparrow2-maskrom-and-bootrom.md`.
- Mark as external hardware blocker (SWD/JTAG or in-silicon read primitive required),
  with attempted tests and exact results; do not claim coverage.

**Done:** all recoverable N3 radio variant images plaintext and indexed; AP, CP/CP2,
L1C/L1C2, SCP and N3 LK independently Ghidra-decompiled or failures documented;
BootROM/mask-ROM blocker recorded; SDRH data documented.

---

### P6 — CEVA-X DSP images (N3 `dsp_bllk` + all variant DSPs) (1–2 days, offline)

Use the local E420Z SDK as primary free path (verified 2026-12-17:
`python3 tests/test_sdk.py` → `simulated 10 examples / OK`):

```sh
export CEVA=references/repos/E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm
# run from the external AGPL checkout; never copy its code into the MIT repo
```

1. **Address/map confirmation (0.5 h):** run `cevadis.py --base 0` and the
   container-declared load/entry bases for N3 `dsp_BLLK` variants (live `900` container
   chunk address `0x73200000`; earlier notes mention `0x20730000` — reconcile against
   header `entry`/chunk `address` for each variant). Record execution-order vs
   memory-order mapping and reset/vector plausibility in `findings/dsp/`.
2. **Full listing export (0.5 h):** for every recovered N3 DSP image write full
   listings to `$GAP/listings/cevax/` and per-image stats: cells, decoded entries,
   recognized entries, unknown `.cells`, `nop`, raw zero cells, first/last non-empty
   regions. Baseline for `za530_lite` `dsp_bllk.bin` is in
   `findings/dsp/n3-live-verification.md` (122,400 cells; 108,360 decoded; 44,270
   recognized; 64,090 unknown; 25,217 zero).
3. **Code/data segmentation (0.5 day):** classify 16-byte lines using zero/padding
   patterns, entropy, string/pool detection, vector-table stubs and branch targets;
   separate code from constants/data and quantify remaining unknown **code** cells.
4. **Control-flow/function map (0.5 day):** find function candidates from
   `SQ.call`/`SQ.callr`/`SQ.brr`/vector entries; produce per-image CSV
   (`addr,cells,mnemonic,target`) and call graph; compare variants (including G2
   X164/X450/X451 if the same tooling is used).
5. **Encoding gaps (optional/iterative):** collect unique `.cells` in code regions;
   map against `findings/dsp/isa.md`/vendor patterns; extend the **external** E420Z
   fork/upstream (AGPL) if new encodings are needed; rerun listings/stats.
6. **TRACE32 evaluation (free software, licensed hardware/possibly licensed
   architecture front-end):**
   - Download current TRACE32 Linux x86_64 directly from Lauterbach, not the stale AUR
     `trace32` recipe (AUR `2020_02_000121039-1` is orphaned/out-of-date and requires
     manual `TRACE32_R_2020_02_000121039.tar.xz` + `qt4`/`libjpeg6-turbo`/`openmotif`).
   - **Portal note:** `portal.lauterbach.com/downloads/...` is behind Keycloak login and
     `metadata_software_downloads` returns 403 without auth; if no account/archive is
     available, record this as a tooling blocker and keep E420Z as primary.
   - If the archive is available, inspect `ARCH`/architecture modules for
     CEVA-X/CEVA-XC (`Ceva X16xx`, `X1/X2`, `BX/XC/XM` are listed by Lauterbach), test
     offline raw loading and disassembly without probe at the confirmed N3/G2 bases,
     and record the exact TRACE32 version and whether CEVA-X front-end requires the
     separately licensed product (`1 User Floating License CEVA-X Front-End`).
   - If working, use as second decoder/ground truth against E420Z `cevadis`; record
     agreement/disagreement per image. Do not block the DSP track on this test.
7. **Ghidra integration decision:** no SLEIGH processor exists; do not block on writing
   one. Cheap path: import as DATA and annotate line/cell comments from listings via a
   Ghidra script. Later: minimal SLEIGH processor or licensed CEVA toolchain validation.
8. **G2 parity:** share the same CEVA-X listing/segmentation/CFG tooling with the G2
   `X164`/`X450`/`X451` workplan; no device TX/PA work.

**Done:** three full listings + per-image stats + code/data masks + call/CFG maps exist
for every recovered N3 DSP image; every cell classified as recognized code, known
data/padding, or explicit unknown encoding; TRACE32 verdict/blocker recorded in
`findings/dsp/tooling.md`.

---

### P7 — Non-ELF and data-substructure accounting (0.5–1 day, offline)

1. Complete the non-ELF manifest from P0:
   - `root`: 341 JSON, 196 shell scripts, 30 RC files, WAV/XML/conf/prop/CIL/Python,
     `tzdata`, `regulatory.db`, `otacerts.zip`, keys, `sepolicy.dbg`;
   - `root_vendor`: SELinux CIL/compiled policy, `wl_strm/*.bin` H.264/H.265 stream
     parameter blobs, board INI configs, public keys, `NOTICE.xml.gz`, SDRH data;
   - backup data partitions (`gpt`, `env`, `panic`, `factory`, `factory_raw`, `cali`,
     `cali_raw1/2`, `meta_raw`, `blackbox`, `cache`, `userdata`, `media`, `upgrade`) and
     `system_2`/`vendor_2` mirrors.
2. For every non-code class write a short format note or point to the existing finding
   (`sparrow2-architecture.md` SDRH §, `g2-analog`/display docs, SELinux findings);
   parse headers enough to prove data vs code.
3. For SDRH blobs (`amt.bin`, `pwr.bin`, `ipc.bin`, `cp_nvram`, `rf_nvram`,
   `share_info`) record sections, sizes, checksums and table counts; note any fields
   not yet decoded.
4. Verify no compressed archive (`.zip`, `.gz`, `.xz`, `.br`, `.img`) hides additional
   ELF/code beyond `ramdisk_k2.img`; list all archive contents.

**Done:** every non-ELF file has a class/format record; no unexamined code-bearing
container or archive remains.

---

### P8 — Frida / dynamic coverage (device-gated, only if explicitly required)

No N3 Frida scripts/logs exist today. If dynamic validation is a hard requirement:

1. Verify `e3t_zv300` identity, rooted session, and no persistent modifications; push a
   matching temporary `frida-server` to `/data/local/tmp` and remove it after the
   session.
2. Instrument priority AP targets (`libew_gls.so`, `dji_glasses`, `libapp_util.so`,
   `dji_sys`, `dji_media_server`, `dji_wlm`, `dji_sdrs_agent`, update/security CLIs);
   record entry/return traces and per-target function hit-lists; validate Ghidra names
   and arguments; mark unhit functions as dynamically untested.
3. Non-AP components (BootROM, LK, TEE, AP kernel, Sparrow2 Cortex-M cores, CEVA-X DSP,
   GNSS/WCN MCUs) cannot use Frida; record them as static/hardware-only and do not
   claim Frida coverage. Prefer existing `s2_ap_hook`, DUML, LK console and read-only
   probes where dynamic evidence is needed.
4. If Frida is not required, mark the task explicitly out of scope for static closure.

**Done:** trace log + per-target hit-list and dynamic-untested list, or explicit
out-of-scope marker.

---

### P9 — Merge, QA, publish and final report (1 day)

1. Merge all outputs into a new index tag, never overwriting the baseline:
   - AP userland rows (canonical + P1 legacy/nested);
   - `Image_k2` and any recovered raw ARM/ARM64/AArch64 programs (P2/P3/P4/P5);
   - CEVA-X listings/CFG are separate DSP artifacts + summary table in findings (not
     forced into the ARM function CSV unless a hash format is defined);
   - explicit allowed-failure rows for any function that could not be decompiled.
2. QA:
   - manifest coverage: every path/hash classified;
   - index: no empty hash unless in `allowed_failures.tsv`; count matches export logs;
   - cross-check counts against §1 baseline; update `zv300-decompilation-gaps.md`
     checkboxes;
   - verify no vendor binaries/decrypted firmware/keys entered git:
     `git status --short`, `git diff --stat`.
3. Update documentation:
   - `findings/firmware/decompilation-map.md` (correct 601/335,189 vs 587/381,558 +
     failures + union counts);
   - `findings/firmware/zv300-firmware-matrix.md` (coverage pointers/status);
   - `findings/reversing/README.md` (new N3 plus tag counts, notes);
   - `findings/dsp/tooling.md` (E420Z verification, TRACE32 portal/licence findings,
     N3 DSP coverage);
   - `findings/README.md` index row/link;
   - optionally `CHANGELOG.md`.
4. Produce final closeout report listing:
   - counts and coverage percentages per class,
   - all external blockers (BootROM/mask-ROM, TEE/AP boot-chain key or hardware limits,
     TRACE32 portal/licence, any unreachable device-gated variant),
   - all explicit fallback disassembly notes,
   - whether dynamic/Frida scope was in or out.

**Done:** new merged index + QA logs + updated docs; every gap in the checklist is
either closed or has a documented blocker; final coverage report committed without
vendor artifacts.

---

## 3. Gap-to-task checklist

| Gap from [`zv300-decompilation-gaps.md`](zv300-decompilation-gaps.md) | Task |
|---|---|
| 11 canonical failed functions (+ fw-1000 extra) | P1a |
| 16 legacy-only ELF:er (14 ELF32 + 2 small ELF64) | P1b |
| Nested ramdisk unique x86-64 busybox / duplicate ARM32 busybox / scripts | P1c, P2 |
| `Image_k2` ARM64 crash kernel | P2 |
| AP `boot0/1` LK + BLFA + M7FW encrypted | P3 |
| AP `normal` production kernel + ramdisk + DTBs encrypted | P3 |
| AP `tos` TZOS + `LATF` encrypted | P3 |
| AP `scp` BLM0 encrypted | P3 |
| `gnssmodem.bin`, `wcnmodem.bin` raw ARM MCU | P4 |
| `ss_dsp0/1.fw`, `djita.ta`/`teeta.ta` encrypted | P4 |
| Sparrow2 N3 AP/CP/CP2/L1C/L1C2/SCP plaintext not decompiled | P5c |
| Sparrow2 N3 radio LK only G3-surrogate / BLFA | P5c |
| 30 encrypted Sparrow2 variant containers across 6 sets | P5a, P5b |
| Sparrow2 BootROM/mask-ROM unreachable | P5d |
| CEVA-X N3 DSPs + variant DSPs, TRACE32 evaluation | P6 |
| SDRH / scripts / config / policies / partition data | P7 |
| Frida / dynamic coverage | P8 (only if required) |
| Docs counts/index/version mismatch and merged QA | P0, P9 |

---

## 4. Suggested order and effort

1. **Offline now:** P0 → P1 → P2 → P4 (raw MCUs/containers) → P7 → P6 (E420Z path,
   TRACE32 when archive/account available).
2. **When an N3 bench unit with rooted read-only session is available:** P3 and P5b,
   then feed recovered plaintexts into P5c/P4/P6.
3. **Only if explicitly required:** P8 (Frida).
4. Always finish with P9.

Rough effort: P0 0.5 d; P1 1–2 d; P2 1–2 d; P3 1–3 d; P4 1–2 d; P5 2–5 d; P6 1–2 d;
P7 0.5–1 d; P8 2–4 h if required; P9 1 d. Total ~9–18 working days excluding external
hardware/licence waits.

---

## 5. Closeout status (2026-12-17)

- [x] **P0** — manifest/alias/classification QA PASS (`out/p0_report.md`, `out/p0_qa_summary.json`); 1,444 rows + 10 live rootfs rows = 1,454; 1,612/1,612 paths covered; 603 unique ELF.
- [x] **P1** — all 11 canonical failed functions recovered (2 initial + 9 residual retry); 16 legacy-only ELF:er indexed (18,081 rows, 0 empty hashes); nested ramdisk 580/580 classified + x86-64 busybox indexed (2,929 rows; sole empty row is a non-code `.rodata` false positive); QA `errors=0` (`out/p1_report.md`, `out/p1/qa_p1.txt`, `out/p_residual_failures_report.md`).
- [x] **P2** — `Image_k2` raw ARM64 indexed (17,232 rows, 0 empty hashes); ramdisk 580/580 (`out/p2_report.md`).
- [x] **P3** — production kernel dumped read-only and indexed (32,146 rows, 1 documented failure); rootfs `/init` (4,171 rows) + `/sbin/init_part` (1,226 rows) indexed; reserved memory windows scanned; AP boot chain (`boot0/1`, `normal`, `tos`, AP `scp`) recorded as **external key/hardware blocker** (`out/p3_report.md`).
- [x] **P4** — `gnssmodem.bin` (626 rows) + `wcnmodem.bin` (3,823 rows) indexed with 0 empty hashes after residual recovery; `ss_dsp0/1.fw` and both TAs remain **external N3 TBIE-key blocker** (320 unique candidates / 1,280 tests 0 pass; no keyrepo image; expanded local/public search found no newer key; live TA returns no plaintext for encrypted targets) (`out/p4_report.md`, `out/tbie_keysearch_report.md`, `out/keysearch2_report.md`, `out/live_tbie_report.md`).
- [x] **P5** — all 7 N3 Sparrow2 variants extracted as plaintext (48/48 chunks, volatile LK staging, stock radio restored); 42 clean ARM index CSVs (36 unique payloads + 6 aliases), 41,609 unique-payload rows, 0 empty hashes; N3 LK indexed at `0x61100000` (415 rows). Clean kickoff-skip capture (2026-12-18) resolves checksum mismatch: **35/35 containers / 48/48 chunks match `plain_cksum`** (`out/p5_report.md`, `out/p5_clean_capture_report.md`, `out/p5_clean_reindex_report.md`). BootROM `2ca3:0040`/mask-ROM external hardware blocker (`out/p5_report.md` P5d).
- [x] **P6** — all 7 CEVA-X DSPs re-analyzed as typed record containers: 592,688 true type-1 code cells, SDK baseline 142,441 recognized entries, deep-dive #2 146,845 recognized instruction entries / 248,127 cells + 11,007 `0x3Dxx` metadata cells -> 333,554 `.cells` remaining, hidden external code at `0x73340000`, 0 alignment/key failures; TRACE32 blocked (`out/p6_deep2_report.md`, `out/p6_retry2/`, `out/p6_deep_report.md`).
- [x] **P7** — 840 non-ELF paths classified; 36 SDRH files / 134 sections parsed; ramdisk/archives/OTA accounted (`out/p7_report.md`).
- [x] **P8** — Frida/dynamic explicitly out of scope; zero N3 Frida artifacts (`out/p8_report.md`).
- [x] **P9** — merged tag `findings/reversing/index/zv300-0900-plus.csv.gz`: **647 programs / 506,559 rows / 506,558 non-empty hashes / 1 documented non-code empty row** (`usr/bin/busybox` `.rodata` false positive); residual retry recovered 14/15 allowed failures; QA/closeout report + docs updated (`out/p9_report.md`, `out/p9_summary.json`, `out/p9_allowed_failures.tsv`, `out/p9_qa.json`, `zv300-decompilation-closeout.md`, `zv300-post-closeout-deep-dives.md`).

**Post-closeout deep dives (2026-12-17):** [zv300-post-closeout-deep-dives.md](zv300-post-closeout-deep-dives.md) — residual function recovery (14/15 + fw-1000 extra), Sparrow2 checksum resolution (clean kickoff-skip capture: 35/35 containers / 48/48 chunks match `plain_cksum`; earlier 29/48 audit preserved as historical), live OP-TEE fw_util TA protocol/keyrepo/key-search tests (320 candidates / 1,280 tests, 0 pass; signed-only `.fw.sig` verification works), CEVA-X typed record-container correction with hidden external code at `0x73340000`, and deep-dive #2 decoder extensions (333,554 `.cells` remaining).
