# Goggles 2 (ZV900) — workplan to close all decompilation gaps

**Status:** completed 2026-12-17; extended 2026-12-18 for vendor Pigeon variants/K2, inactive slot-1 build `10.00.79.45`, raw active slot and all Pigeon DSP variants (`STATIC`; P7 Frida not required)
**Companion gap inventory:** [`zv900-decompilation-gaps.md`](zv900-decompilation-gaps.md)
**Rule:** everything below is offline unless a task explicitly says *device-gated*.
For device-gated tasks: no flash/OTP/efuse/RPMB writes, no TX/PA/TXDFE, keep the
Pigeon die stock and use the existing read-only puller guards.

**Execution result:** P0–P6, P8 and P9 completed (P4 ran read-only against the connected
G2 `e3t_zv900`); P7 (Frida) was explicitly optional and not required for static
closure. Output: [`../reversing/index/zv900-0105-plus.csv.gz`](../reversing/index/zv900-0105-plus.csv.gz)
— **840 programs, 749,833 functions, 527,673 named, 0 failures**
(including the active 926-file live AP `/system`+`/vendor` pull + raw slot 2
recovery to 957 files/506 ELFs, inactive slot 1 951 files/506 ELFs, both Pigeon
builds' changed ELFs/kernel/LK/RTOS, 12 new Pigeon RTOS variants, `Image_k2.bin`
and `ramdisk_k2_busybox`, and all 14 unique CEVA-X X-image sets decoded; the
late residual passes recovered all 14 empties).
Bench evidence is under the bench scratch tree (`zv900/gap_run/`: `out/*_report.md`,
`out/*.log`, `index/`, `listings/`, `scripts/`, `proj/`).

---

## 0. Definition of done

The workplan is complete when **all** of these are true:

- [x] All **27 originally pulled G2 AP ELF** files (plus the 11 new display/OMX/mdc
      and 55 priority AP ELFs = **93 unique pulled AP ELFs**) are in the function index.
- [x] All **6 raw Pigeon ARM images** are in the index with a non-empty body hash
      per function (31,781 functions across the 5 code images; `bootarea_BLFA.bin`
      has 0 functions and is recorded as data/stub).
- [x] The **16 failed Pigeon rootfs functions** are either decompiled or recorded
      with a concrete non-decompilable/disassembly fallback note: **14 hashes added,
      2 deterministic Ghidra low-level failures documented with disassembly fallbacks**
      (`simpleperf32:0x001afdb4`, `busybox:0x001228d0`). The full AP pull added 10
      batch failures: 3 recovered by targeted retry (`iotop`, `libLLVM_android.so`,
      `media-launch-1.0`), **7 remain documented** (`busybox:0x001292ec`,
      `libsqlite.so:0x0003fccc`, `astronotify:0x0010d838`/`0x0011d2f8`,
      `libclang_rt.ubsan...:0x0012d458`/`0x0013cf18`, `sh:0x00111c78`) — total
      **13 documented empty hashes** at that checkpoint (4 additional 100-byte
      Pigeon RTOS-variant functions: `wa140:0x100af840`, `wa233:0x100af274`,
      `wa520:0x100afaec`, `za530:0x100afaec`); all 13 plus the Pigeon pair were
      subsequently recovered in P10 (final 0 empty hashes).
- [x] All pulled/known G2 AP display/OMX/mdc libraries are pulled (11 new ELFs
      pulled; `libdji_display.so`, `libwlm_liveview.so`, `app_liveview_pipe.json`
      explicitly missing on the unit) and indexed; AP `/system`+`/vendor` inventory
      manifest (926 files, 324 `.so`/`.ko`) exists; **all 926 files pulled** (486
      unique ELFs; 91 covered + 395 new indexed in 4 batches), 55 priority ELFs
      indexed; 8 AP block partitions pulled read-only and documented as
      `PRAK`/`TBIE`-sealed (no public key).
- [x] `X164`, `X450`, `X451` have complete line/cell classifications, saved
      disassembly listings, code/data split and a call/CFG map
      ([`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md)).
- [x] Pigeon non-ELF substructures are accounted for: `vendor/ta/*.ta` unwrapped
      and its embedded ARM/Thumb ELF indexed (532 funcs), 51 non-ELF files
      classified, `sepolicy`, scripts, `LDTB`, `SHRI`/`PHYS`/`RFNV`, bootarea
      `PL*I`/`BDIF` documented.
- [x] A merged, reproducible index exists alongside the baseline
      (`zv900-0105-plus.csv.gz`, **840 programs / 749,833 functions / 527,673 named /
      0 failures**); docs/counts are corrected (`zv900-0105.csv.gz` is
      148 programs / 117,761 functions, not 147/139,550; bench build `10.00.81.84`)
      and no vendor blobs/keys enter the repo.
- [x] P9 (2026-12-18 late): inactive slot 1 (`p13`/`p15`, build `10.00.79.45`)
      pulled/extracted (951 files / 506 ELF; 155 new ELFs indexed in 4 batches,
      plus 40 changed Pigeon rootfs ELFs, Pigeon vmlinux/BLLK/old `wm169_unit`
      RTOS); active raw slot 2 (`p14`/`p16`) recovered 31 live-hidden files
      (20 ELF, 19 covered by slot-1 hashes, active-only `v19109_su` indexed);
      all 14 unique Pigeon X-image sets decoded with the external SDK.
- [x] Frida conditional: **not required** for static closure and not executed;
      no G2 Frida scripts/traces were added (dynamic coverage remains via existing
      LD_PRELOAD mods/raw hooks only).

---

## 1. Workspace and conventions

Use the bench scratch tree, not the repository, for binaries, outputs and
Ghidra projects:

```sh
export W=<bench-scratch>/zv900
export HT=<bench-scratch>/headtrack/g2_live
export DISP=$W/g2_display/system
export GAP=$W/gap_run
mkdir -p "$GAP"/{in,index,proj,out,listings}
export JAVA_HOME=/usr/lib/jvm/java-21-openjdk
export PATH="$JAVA_HOME/bin:$PATH"
export GHIDRA=/opt/ghidra/support/analyzeHeadless
```

- Use the **existing** `$W/ghidra_scripts/ExportIndex.java`; add a copy to
  `tools/ghidra/` in the repo if the script is to be maintained there.
- Never overwrite `findings/reversing/index/zv900-0105.csv.gz` until the new
  merged index passes QA. Write a new tag (e.g. `zv900-0105-plus`) first.
- Every input gets a row in `$GAP/in/manifest.tsv`:
  `name,size,sha256,source_path,arch,origin`.
- Deduplicate by SHA-256 before importing (`dji_sys` and `libduml_hal.so`
  appear in more than one pull; `libduml_hal.so` is already duplicated under
  `host_host_libduml_hal.so` and `g2_libduml_hal.so`).

---

## 2. Task breakdown

### P0 — Inventory, dedupe and script freeze (0.5 h, offline)

1. Build `$GAP/in/manifest.tsv` for all 27 pulled AP ELFs + 132 Pigeon rootfs
   ELFs + 6 raw ARM images + 3 DSP images.
2. Deduplicate the 27 AP ELFs by SHA-256; record aliases.
3. Copy `$W/ghidra_scripts/ExportIndex.java` (and `DecompSelected.java` if
   needed) into `tools/ghidra/` in the repo.
4. Snapshot the current baseline: `sha256sum zv900-0105.csv.gz`.

**Done:** manifest has one canonical path per unique binary; baseline hash saved.

---

### P1 — Index the 12 missing pulled G2 AP ELF files (2–8 h, offline)

Inputs (exact missing set from the gap audit):

```text
libew_gls.so             67,977,952 B   $DISP/lib64/
libapp_util.so            2,518,080 B   $HT/
icc_chnl.ko (AP)          2,449,408 B   $HT/  [AArch64 module]
dji_arhome                  283,056 B   $HT/
test_icc2                   254,568 B   $HT/
host_dji_update_engine     1,883,408 B   $W/
host_boot_control           404,672 B   $W/
host_dji_upgrade             71,480 B   $W/
host_dji_fw_verify           68,552 B   $W/
host_libfw_util.so           68,248 B   $W/
host_libfw_util_ca.so        68,112 B   $W/
host_unrd                    68,560 B   $W/
```

Split into two batches so a failure in the 68 MB UI does not block the rest:

**P1a — 11 small/medium files (~8 MB total):**

```sh
GHIDRA_INDEX_OUT="$GAP/index/ap_small" "$GHIDRA" "$GAP/proj" ap_small \
  -import \
    "$HT/libapp_util.so" \
    "$HT/icc_chnl.ko" \
    "$HT/dji_arhome" \
    "$HT/test_icc2" \
    "$W/host_dji_update_engine" "$W/host_boot_control" \
    "$W/host_dji_upgrade" "$W/host_dji_fw_verify" \
    "$W/host_libfw_util.so" "$W/host_libfw_util_ca.so" "$W/host_unrd" \
  -scriptPath "$W/ghidra_scripts" \
  -postScript ExportIndex.java \
  -analysisTimeoutPerFile 3600
```

**P1b — `libew_gls.so` (68 MB, run alone, allow overnight):**

```sh
# optional symbol enrichment: extract the Android mini-debug-info before import
objcopy --dump-section .gnu_debugdata=/tmp/g2_ew_mini.xz \
  "$DISP/lib64/libew_gls.so"
file /tmp/g2_ew_mini.xz   # decompress with xz/lzma if it is compressed mini-ELF
```

```sh
GHIDRA_INDEX_OUT="$GAP/index/ap_ew" "$GHIDRA" "$GAP/proj" ap_ew \
  -import "$DISP/lib64/libew_gls.so" \
  -scriptPath "$W/ghidra_scripts" \
  -postScript ExportIndex.java \
  -analysisTimeoutPerFile 14400
```

- Give Ghidra enough heap for the 68 MB binary (≥8 GB; set JVM max heap /
  `MAXMEM` before launch if the default is lower).
- If analysis times out, save the project and resume instead of deleting it;
  use `-noanalysis` + analyze script / `-process` on the next run.
- Optionally enrich Ghidra symbols from the decompressed mini-debug ELF with a
  small post-script; keep the original binary hash in the manifest.

**Done:** 12 CSV files exist; every row has non-empty `hash` (or a recorded
failure list); total function counts logged; CSVs merged into `$GAP/index/ap_gap.csv`.

---

### P2 — Full index for the 6 raw Pigeon ARM images (2–6 h, offline)

The first pass deleted its projects and only wrote summaries + up to 10
selected functions. Re-import with the **full index** script:

Run **one raw image per invocation** (the loader options differ per file):

```sh
run_raw_index() {
  name="$1"; file="$2"; base="$3"; timeout="${4:-7200}"
  GHIDRA_INDEX_OUT="$GAP/index/raw" "$GHIDRA" "$GAP/proj" "raw_$name" \
    -import "$file" \
    -loader BinaryLoader -loader-baseAddr "$base" \
    -processor ARM:LE:32:v7 \
    -scriptPath "$W/ghidra_scripts" \
    -postScript ExportIndex.java \
    -analysisTimeoutPerFile "$timeout"
}
run_raw_index TZOS    "$W/dec/normal_TZOS.bin"    0x1F600000 3600
run_raw_index vmlinux "$W/dec/normal_vmlinux.bin" 0xC0008000 7200
run_raw_index RTOS    "$W/dec/cp_RTOS.bin"        0x10020000 3600
run_raw_index M0IM    "$W/dec/cp_M0IM.bin"        0x0FFFC000 1800
run_raw_index BLLK    "$W/lkout/bootarea_BLLK.bin" 0xFAB80000 3600
run_raw_index BLFA    "$W/lkout/bootarea_BLFA.bin" 0xFABAE000 1800
```

Practical notes:
- Keep the per-image projects (do not pass `-deleteProject`) until the CSV is
  verified, so a timeout can be resumed.
- `normal_vmlinux.bin` (23,502 functions) and `cp_RTOS.bin` (6,659) are the
  big jobs; run niced (`nice -n 19 ionice -c3`).
- `bootarea_BLFA.bin` has 0 functions; record it as zero-function data, not a
  failure.

**Done:** CSV rows cover ~31,781 functions across the 5 code images; zero empty
hashes or an explicit failure list; merged into `$GAP/index/raw_gap.csv`.
(Optional if literal C bodies are wanted: add an `ExportAllC.java` streaming
one `.c` per program; estimate tens of GB for `vmlinux` + the AP set.)

---

### P3 — Retry the 16 failed Pigeon functions (1–3 h, offline)

Files/functions:
- `pigeon_sbin__adbd`: `0x0004c830` (14,208 B)
- `pigeon_system__bin__simpleperf32`: 9 functions (largest 47,558 B)
- `pigeon_system__lib__libLLVM.so`: 5 functions (largest 10,976 B)
- `pigeon_system__xbin__busybox`: `0x001228d0` (96 B)

Steps:
1. Re-run `ExportIndex` on only these four programs with a much longer
   per-function decompile timeout (e.g. 600–1200 s instead of 120 s) and
   `-analysisTimeoutPerFile 3600`.
2. If still empty, try alternative `DecompileOptions` (disable
   parameter-ID simplification or lower max instructions temporarily) in a
   small `RetryFailed.java`.
3. Final fallback for an intractable function: record disassembly/control-flow
   evidence in the findings and mark it explicitly as a known Ghidra failure
   rather than an empty row in the merged index.

**Done:** all 16 addresses have either a non-empty hash or a documented
disassembly note; no silent empty-hash rows remain.

---

### P4 — Pull and index the missing AP surface (device-gated, 1–3 h)

Only after confirming guard state (`ro.product.device=e3t_zv900`,
`dji.sdrs_agent_service=1`, no Pigeon BootROM/LK `2ca3:0040`/`18d1:d00d`):

1. Dry-run then run the updated display puller into scratch (the updated
   puller is in the main OpenDJI checkout:
   `tools/g2/pull_display.sh`):
   ```sh
   tools/g2/pull_display.sh --dry-run
   tools/g2/pull_display.sh --out "$W/g2_display_full"
   ```
   This targets the 13 named missing libs (`libdji_display.so`,
   `libwlm_liveview.so`, `libOmxMdcSource.so`, `libOmxMdcSenderSink.so`,
   `libmdcclient.so`, `libmdcserver.so`, `libmdcbuffer.so`, `libOmxMdc.so`,
   `libOmxCore.so`, `libOmxGraph.so`, `libWorkModeLiveview.so`,
   `libOmxWlVdecSource.so`, `libOmxLcdcWBSource.so`) plus the manifest files.
2. Read-only AP inventory (no writes to `/system`/`/vendor`):
   ```sh
   adb shell 'find /system /vendor -type f 2>/dev/null' > "$GAP/out/ap_files.txt"
   adb shell 'find /system/lib64 /vendor/lib64 -name "*.so" -o -name "*.ko" 2>/dev/null' \
     > "$GAP/out/ap_libs.txt"
   ```
3. Pull priority AP service/kernel files to scratch (hash-recorded):
   `dji_agent`, `dji_media_server`, `dji_wlm`, `dji_sec`, `dji_gfsk_agent`,
   `dji_display`, `dji_dsp`, remaining AP `.ko` modules, AP kernel/boot if
   readable. Add every pulled ELF to the P1 index pipeline.
4. Re-run P1/P2-style indexing over the newly pulled ELF set.

**Done:** updated display pull report lists every target as pulled or explicitly
`MISSING` on the unit; `ap_files.txt`/`ap_libs.txt` exist; every pulled ELF is
indexed. If no device is available, close this task as **blocked** in the gaps
report rather than pretending it is covered.

---

### P5 — Pigeon non-ELF / data substructures (1–2 h, offline)

1. Try `tools/pigeon/pigeon_unpack.py list/extract` on
   `rootfs/vendor/ta/e91c9402-64a0-470f-88e7bf5d3c606b6a.ta` (IM*H container);
   if it unwraps to ARM/Thumb ELF, add it to the Ghidra index; if the key is
   unavailable, record container header/key family.
2. Document/parse `sepolicy` + `sepolicy.dbg`, the 23 shell scripts, JSON/rc
   configs, `LDTB` (DTS already generated), `PHYS`, `RFNV`, `SHRI`, bootarea
   `PL*I`/`BDIF`.
3. Add format/offset notes to the architecture doc; no decompiler needed for
   non-code data.

**Done:** every one of the 51 rootfs non-ELF files and the Pigeon data chunks is
either processed into a documented format or explicitly marked opaque.

---

### P6 — CEVA-X DSPs (`X164`, `X450`, `X451`) (1–2 days, offline)

**Tool reality check (2026-12-17):**
- Correction: Lauterbach **TRACE32 requires a license for disassembly and
  analysis**; the free software only allows browsing around. **No-go for this
  project** (evaluation closed 2026-12-17). AUR context: `trace32`
  `2020_02_000121039-1` is orphaned/out-of-date (2023), “REQUIRES MANUAL
  DOWNLOAD” and expects `TRACE32_R_2020_02_000121039.tar.xz`;
  `python-lauterbach-trace32-rcl`, `python-lauterbach-trace32-pystart` and
  `python-lauterbach` exist; there is no `ceva-x`/`cevax`/`trace32-ceva` package.
- TRACE32 is not a usable CEVA C decompiler here; the external E420Z SDK
  remains the working decoder.
- The OpenDJI reference SDK **is already checked out locally** in the main
  OpenDJI checkout at
  a local `references/repos/E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm` checkout
  (AGPL-3.0, Python 3.8+ standard library, latest local commit `4f6afae`), with
  `cevadis.py`, `cevasm.py`, `cevax/` and docs. **No new download is required
  to start.** It is N3/G3-verified, and the docs already note a G2 X164 spot
  check decodes into the same instruction vocabulary/reset-stub style. If it
  is missing on another machine:
  `git clone https://github.com/E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm.git`.
- Keep the AGPL tool external in `references/` (or a separate checkout); do
  **not** copy its code into the MIT repo. If an update is wanted:
  `git -C <local-checkout>/references/repos/E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm pull --ff-only`
  and re-run `python3 tests/test_sdk.py` (`simulated 10 examples / OK`).

**Baseline already measured with the local tool (base 0, `show_nops=True`):**

| Image | Cells (16-bit) | Decoded entries | Recognized entries | `.cells` unknown | `nop` |
|---|---:|---:|---:|---:|---:|
| `cp_X164.bin` | 497,904 | 475,442 | 226,514 | 248,928 | 18,965 |
| `cp_X450.bin` | 413,792 | 393,725 | 303,860 | 89,865 | 15,048 |
| `cp_X451.bin` | 238,672 | 226,008 | 179,456 | 46,552 | 4,523 |

Unknown cells include data/constants/padding and unsupported encodings; they
are not all missing instructions.

**P6 tasks:**

1. **Address/map confirmation (0.5 h):** run `cevadis.py --base 0` and the
   documented Pigeon load bases (`0x12804000`, `0x12A04000`, `0x12C04000`) and
   compare branch/reset-stub plausibility; record which base is execution-order
   vs memory-order in `findings/dsp/`.
2. **Full listing export (0.5 h):** write listings for all three images to
   `$GAP/listings/`; generate per-image stats (cells, recognized, unknown, nop,
   zero cells, first/last non-empty regions).
3. **Code/data segmentation (0.5 day):** classify 16-byte lines by zero/padding
   patterns, entropy, string/pool detection, vector-table stubs and branch
   targets; separate real code from constants/data and quantify remaining
   unknown **code** cells.
4. **Control-flow/function map (0.5 day):** find function candidates from
   `SQ.call`/`SQ.callr`/`SQ.brr`/vector table entries; produce a per-image CSV
   (`addr,cells,mnemonic,target`) and a call graph. Compare `X450` vs `X451`
   (the two XC4500 instances) and record shared/differing regions.
5. **Close encoding gaps (optional/iterative):** collect unique `.cells` in
   code regions; map them against `findings/dsp/isa.md`/vendor patterns; if new
   encodings are needed, extend the **external** SDK fork or upstream it (AGPL),
   not the MIT repo. Re-run listings and stats.
6. **TRACE32 evaluation — CLOSED: no-go (license required):**
   - License check 2026-12-17: TRACE32 requires a license to use for
     disassembly/analysis; the free software only allows browsing around. It
     is therefore not usable for the CEVA-X decode task. AUR `trace32` is old
     orphaned packaging; documented in `findings/dsp/tooling.md` §8.
   - The external E420Z CEVA-X SDK remains the working decoder. A licensed
     CEVA toolchain (if ever obtained) could serve as a second decoder later.
7. **Ghidra integration decision:** there is no SLEIGH processor. Do not block
   the DSP track on writing one. Option A (cheap): import as DATA and annotate
   line/cell comments from the listing via a Ghidra script. Option B (later):
   write a minimal SLEIGH processor for decoding/callgraph. Option C (if
   licensed): validate with CEVA toolchain.
8. **Optional G2 live confirmation:** only if a read-only G2 Pigeon path is
   available later; the current G2 finding is that `X164` caches its channel in
   private TCM, so channel changes require LK reload — do not touch TX/PA.

**Done:** three full listings + per-image stats + code/data masks + call/CFG
maps exist; every cell is classified as recognized code, known data/padding, or
an explicit unknown encoding; any Ghidra gap is stated clearly.

---

### P7 — Frida / dynamic coverage (device-gated, only if required; 2–4 h)

No G2 Frida scripts/hooks/logs exist today. If Frida is a hard requirement:

1. Download the matching `frida-server` Android arm64 release into scratch,
   push to `/data/local/tmp/frida-server`, run temporarily as root, and remove
   it after the session; no `/system` changes. (Keep the AP rooted state and
   Pigeon stock; verify guard state first.)
2. Prioritize hooks against the biggest static-only surfaces:
   - `libew_gls.so` (EW UI callbacks/widgets)
   - `libapp_util.so` (headtrack, recorder, buzzer)
   - `dji_glasses`, `dji_arhome`, `dji_sys`, `dji_media_server`, update cluster
3. Record entry/return traces + function hit-lists to validate Ghidra names and
   arguments; flag unhit functions as not dynamically covered.
4. Pigeon (ARMv7 Android 6, watchdog constraints): only if needed, prefer
   existing raw hooks/bounded commands; do not insert long pauses.

**Done:** a trace log + per-target hit-list and a "dynamically untested" list.
If Frida is not required, mark this task explicitly out of scope for static
closure (do not pretend it is covered).

---

### P8 — Merge, QA and publish (1 h)

1. Merge `ap_gap.csv` + `raw_gap.csv` + retried Pigeon rows + any new AP pulls
   with the baseline into `findings/reversing/index/zv900-0105-plus.csv.gz`.
2. QA:
   ```sh
   zcat findings/reversing/index/zv900-0105-plus.csv.gz | wc -l
   zcat findings/reversing/index/zv900-0105-plus.csv.gz | awk -F, 'NR>1 && $5==""' | wc -l
   ```
   Expected: all previously missing programs present, function counts match
   logs, empty-hash count = only explicitly documented failures (target 0).
3. Update `zv900-ghidra-pass.md`, `findings/reversing/FUNCTION_INDEX.md` and
   `zv900-decompilation-gaps.md` with the new counts, corrected build/version
   (`10.00.81.84`, not `10.00.70.96`) and closed/open checklist.
4. Confirm no vendor binaries/keys entered git (`git status`, `git diff --stat`).

---

## 3. Gap-to-task checklist

| Gap from audit | Task |
|---|---|
| `libew_gls.so` (68 MB) + 11 other pulled AP ELF | P1 |
| 6 raw ARM images (31,781 functions) | P2 |
| 16 failed Pigeon functions | P3 |
| 13 named display/OMX/mdc libs + AP rootfs/kernel/services | P4 |
| Pigeon `vendor/ta/*.ta`, 51 non-ELF rootfs files, data chunks | P5 |
| `X164`, `X450`, `X451` CEVA-X DSPs | P6 |
| No G2 Frida traces | P7 (optional/device-gated) |
| Docs/counts/version mismatch + merged index | P8 |

## 4. Suggested order / effort

1. **Now, offline (no device):** P0 → P1a → P2 → P1b (overnight) → P3 → P5 → P6.
2. **When bench unit is available and guard passes:** P4 (then feed new ELFs
   back into P1 pipeline).
3. **Only if required:** P7.
4. Always finish with P8.

---

## P9 — Inactive slot 1, raw active slot and second Pigeon build (2026-12-18 late)

Completed offline/read-only (bench reports in `zv900/gap_run/out/`):

1. **Raw AP slot pulls:** active slot 2 `p14`/`p16` and inactive slot 1
   `p13`/`p15` were pulled with `adb exec-out dd` (read-only), extracted with
   `debugfs`, and hash-inventoried (`gap_run/in/slot{1,2}_raw_inventory.tsv`).
   Active raw: 957 files / 506 ELF (vs live 926 / 486); 31 live-shell-hidden
   files (20 ELF + 11 non-ELF) recovered, 19 ELF hashes match slot 1 and
   active-only `system/xbin/su` became `v19109_su` (50 rows, 0 empty). Slot 1:
   951 files / 506 ELF; 155 new unique AP ELF hashes indexed as `v13472_*` in
   four batches (121,767 rows; `v13472_sh:0x00111c78` recovered in P10).
2. **Pigeon slot 1 build:** active vs inactive chunk comparison (`pigeon_unpack.py
   extract`): only `pigeon_wm169_unit` CP differs; `normal_LRFS` has 40 changed
   ELFs (`pigeon_13472_*`, 31,352 + 23,882 rows), kernel `normal_vmlinux` adds
   23,502, `bootarea_BLLK` 431, `bootarea_BLFA` 0, old `wm169_unit` RTOS 6,659.
   Targeted retries recovered `adbd:0x0004c830` (752 s) and five `libLLVM`
   empties; both Pigeon builds' 132 rootfs ELFs are covered.
3. **Pigeon DSP variants:** all 14 unique X164/X450/X451 image sets (13 active
   variants plus inactive old `wm169_unit`) decoded/segmented/CF-mapped with the
   external E420Z SDK; aggregate `gap_run/out/ceva_variants_summary.tsv`.
4. **Device partition/OTA evidence:** `env`, `panic` (kpanic ELF core),
   `factory`, `cali`, `cache` recovery logs, `upgrade` files (`zv900.cfg.sig`,
   `2803` CPLD, `2805` 10.00.81.84 package), `blackbox` kpanic artifacts and
   `p1` GPT pulled/analyzed; documented in
   [`zv900-device-images-and-partitions.md`](zv900-device-images-and-partitions.md).
5. **Final QA:** merged index is **840 programs, 749,833 rows, 527,673 named,
   0 empty hashes** after P10 (all 14 recovered; final 3 via patched Ghidra
   decompiler guards); baseline `zv900-0105.csv.gz` remains unchanged.

---

## P10 — Residual-function recovery and alternative decompilation (2026-12-18 late)

Completed for the 14 empty-hash functions (full details:
[`../reversing/residual-functions.md`](../reversing/residual-functions.md)):

1. **Recovered 7 Ghidra hashes:** `astronotify` + `libclang_rt.ubsan` `parse_type`
   and `parse_expression` (debug-stripped copies, byte-identical `.text`);
   `pigeon_system__bin__simpleperf32` `DecodeIITType` (Thumb TBH 37-case
   JumpTable override); `sh` + `v13472_sh` `expand` (mini-debug-stripped full
   body analysis). Updated index sizes for the previously truncated rows.
2. **Recovered 4 more Pigeon RTOS hashes:** NOP of two redundant branch
   instructions (`cmp r5,#0` + `beq` whose branches both execute `r0=r5`) in a
   Ghidra-only copy gives full decompilation (`scripts/RecoverRtos.java`).
3. **Final 3 recovered with patched Ghidra decompiler guards:** the two
   byte-identical busybox wrappers (out-of-range constant LOAD/STORE guard in
   `RuleLoadVarnode`/`RuleStoreVarnode`, root cause ARM `swi` not clobbering
   `r0`) and `libsqlite` `sqlite3VdbeExec` (`INT64_MIN / -1` SDIV/SREM guard
   plus full 55,152-address body and three `JumpTable.BasicOverride`s at
   `0x3ff78`/`0x43dfc`/`0x48f4c`). Index empty hashes **0**. Alternative r2
   outputs remain in `gap_run/out/altdecomp/`; patched source diffs in
   `gap_run/scripts/ghidra_decompiler_*.patch`.
4. **CEVA-X gaps:** all 14 unique X-image sets decoded/segmented; remaining
   unknown-cell/decoder limits recorded as explicit blocked coverage in
   [`../dsp/g2-ceva-x-images.md`](../dsp/g2-ceva-x-images.md) §9; encrypted
   `p7`–`p12` and two TA containers remain opaque.
