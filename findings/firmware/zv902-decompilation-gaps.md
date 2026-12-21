# Goggles 3 (ZV902) — decompilation coverage audit and gap list

**Date:** 2026-12-17 · **Evidence:** STATIC (offline artifact audit; no device access).
**Scope:** local G3 firmware artifacts for releases `01.00.0029`, `0100`, `0200`,
`0300`, `0900`, `1000`, `1300`, and `1400`, plus the live-only `01.00.16.00`
build `38460` finding set. **Method:** read-only audit of the extracted
system/vendor trees, Ghidra sweep exports, inventories, OTA/SoC containers,
Sparrow2 radio images, standalone firmware blobs, published indexes and Frida
state.

**Definition used here:** a program is *fully decompiled* only when every
function has a non-empty normalized decompiled body in the Ghidra export. A
binary marked `.done` with failed functions, an analysed/imported-only image,
or a summary/string pass is **not** counted as full decompilation.

Local bench paths used below (set `ARC` to the extracted firmware artifact tree
and `SAFE` to the local safekeeping directory):

```sh
export ARC=${ARC:?set to the local extracted G3 artifact tree}
export G3FULL=$ARC/g3-full
export G3MATRIX=$ARC/g3-matrix
export FW1400=$ARC/fw-1400zv902
export SAFE=${SAFE:-$HOME/.opendji-safe}
```

Raw audit files from this pass:

```text
$SAFE/g3-decomp-audit-2026-12-17/SUMMARY.md
$SAFE/g3-decomp-audit-2026-12-17/g3_failed_functions.csv
$SAFE/g3-decomp-audit-2026-12-17/g3_failed_functions_unique.csv
```

---

## 0. Closure progress (2026-12-18; updated 2026-12-20)

**Evidence:** STATIC (offline Ghidra runs; no device access).

| Item | Result |
|---|---|
| Stale `g3-matrix` JSON indexes (`0029`–`0300`) | Regenerated 2026-12-18 from completed exports |
| Disk-full-corrupted older `g3-matrix` exports (2026-12-12/13 incident) | 120 export logs across `0029` (26), `0100` (34), `0200` (59), `0300` (1) had `Enheten är full` errors; 91 exports were restored byte-for-byte from clean same-SHA sibling releases, and 29 with no clean sibling were cleanly re-exported with full analysis/`ExportDecomp` (e.g. `fw-0200` `libaaa.so` 5,582/5,581 rows → 6,175/6,174, `libapp_util.so` 8,837/8,837 → 8,838/8,838, `libc++_shared.so` 0100 1,946/1,944 → 2,165/2,165). Originals preserved in `/home/lenny/.opendji-safe/g3-gap-2026-12-20/older-g3matrix-diskfull-originals.tar.gz` |
| Remaining failed rows after repair (2026-12-20) | 138 rows across 8 releases recovered: 121 in `0029`–`1300` + 17 in `fw-1400`; 88 from fw-1400/N3/residual donor bodies, 42 via targeted `ResidualRetry` jobs (including older `libLLVM_android.so` `visit` 44 B via a full-analysis project and `libaaa.so` 0200 `init_lens_parameters`), 8 from same-SHA sibling bodies. All `index.csv` `ok=1` rows match `decomp.c` headers; **all 8 G3 releases now have 0 failed rows** (4,153,305 functions / 6,758 binaries; rebuilt JSONs in `artifacts/g3-matrix/index`, before/after counts in `/home/lenny/.opendji-safe/g3-gap-2026-12-20/g3-matrix-index-{before,after}/`) |
| Unreadable `bin/secilc`, `bin/logd`, `xbin/su` in `0029`–`1300` | Decompiled with zero failures: `secilc` 851 functions, `logd` 643 (two variants), `su` 50 (two variants); outputs and inventory entries added to all seven releases |
| 14 ELF32 ARM binaries per release | Decompiled once for the identical binaries and copied to all 8 releases; residual failures `iotop` `0x0008faec` `FUN_0008faec` (7,434 B) and `xbin/busybox` `0x001292ec` `FUN_001292ec` (96 B) recovered from byte-identical N3 bodies and applied to every release plus the fw-1400 export tree (2026-12-20) |
| G3 CEVA-X DSP plaintext images | Record-container correction 2026-12-20 (`../dsp/g3-verification.md`, `../dsp/g3-segmentation.md`): all ten plaintext G3 `dsp_BLLK` are DJI CEVA record containers (32-byte headers; 66–91 records); type-1 code reassembled at logical addresses — main `0x0` plus byte-identical 1,312 B loader at `0x73340000` (SHA-256 `35eb2ce4…`), type-2 data separate. Record-aware `1400` (66 records): 89,936 code cells / 75,212 linear entries = 21,857 recognized + 53,355 unknown `.cells` (6,350 `nop`); 1,975 calls (1,841 in-code + 134 out-of-code), 1,728 branches, 113 loops, 323 returns, 673 stack ops; 361 in-code primary targets (253 linear-recognized / 103 linear-unknown / 5 vector stubs) + 1,329 branch-only + 56 out-of-code targets, 15 vector stubs. Targeted decode 258/361 recognized; bit-14 fallback resolves 10 (93 undecodable); unknown cells form 11,196 distinct record-aware run patterns (top `F800` 2,551, `8737 E01E` 1,551, `3C81` 1,074, `CFEA` 797, `873A 49E6` 796), top-150 55.9% verified width 1/2; width rule on 145,386 one-cell + 14,050 two-cell entries across ten variants has 0 violations (`1400`: 15,688/1,473/0); `wv` gives 19 complete / 263 partial / 74 undecodable / 5 other (1,218 insns + 533 opaque), `wr` gives 83/265/8/5 (4,947 insns, 933 steps/1,867 cells; traversal segment-aware incl. 9 loader primaries/variant); 56 `dsp` plaintexts across `ddd-*`/`g3-1400-live`/`zv902-*` parse as record containers = 21 unique hashes (10 covered + 9 historical G3-layout with byte-identical main code/1-byte type-2 diffs + 2 N3-layout), all loader SHA-256 identical. The 1600 radio closure (`zv902-1600-radio.md` §3) adds **3 new G3 DSP record containers** (`universal`/`wa030`/`wa530`; 66 records = 44 type-1 / 21 type-2, 2/6 segments, main 173,056/173,056/172,800 B, shared 1,312 B loader `e3335f60…` at `0x73340000` — distinct from the `35eb2ce4…` loader of the eight 1400-lineage 1600 payloads — and `universal`/`wa030` differ only by one type-2 data byte at logical `0x549C`; 87,184/87,184/87,056 code cells, 51,947/51,947/51,860 unknown) = **13 current G3 DSP payloads** (10 primary + 3 new) plus 9 historical G3-layout + 2 N3-layout; 1600 boundary-v2/primary-v2 and the N3 record-aware recount are closed offline (`../dsp/g3-dsp-boundary-v2.md` §4, `../dsp/n3-live-verification.md` §4). Motif follow-up (`../dsp/g3-motif-encodings.md`): `0x3Dxx` packet-header grammar solved (15,469/15,469 starts), `F4xx`–`FBxx` packet-control label retired (`F8xx`/`F9xx` 4-cell prefixes, `F5xx`/`F6xx`/`F7xx`/`FBxx` ordinary 2/3-cell), `8FEA` operand layout validated on 2,313 occurrences, `8737`/`873A` epilogue/prologue fields candidate-only, `3C81` strongly supported `SQ.modlci lci0-1`, `4C0B` operand-only (0 starts), extension-only cells identified. Boundary-width v2 (`../dsp/g3-dsp-boundary-v2.md`): refined top2=11 parser tiles 10/10 segments exactly (0 truncation), absorbs 37,414 extension cells, unknown runs -22.8% to 86,768; B3C8 second cell solved as src_bank/src_index + regA/regB VU registers (92.7% preceding-setup match); heuristic v2 traversal upper bound 3,451 complete / 0 barrier primaries (165,326 insns; plain 2-cell top2=3 default unproven); full function bodies, CFG semantics and execution still open. Earlier flat-file-offset DSP figures are superseded |
| Sparrow2 G3 `1400` ARM radio cores + LK (Ghidra) | AP 1,707 / CP 2,687 / CP2 437 / L1C 976 / L1C2 1,207 / SCP 190 / LK 414 rows (**7,618 rows, 0 empty hashes**); merged with the 859-program system/vendor closure into additive `zv902-1400-plus.csv.gz` (`../firmware/zv902-decompilation-closeout.md`). CP2 re-indexed 2026-12-20 at corrected base `0x733CA000` (`cp_CP2.ini`; earlier `0x73078000` was wrong); 54 body hashes/names changed and `FUN_733d11f4` recovered with `GHIDRA_MAX_BADDATA=100000` |
| `fw-1400` residual Ghidra failures | 17/17 substantive `fw-1400` system/vendor failures recovered (14 via fresh no-analysis import + analysis-off `ResidualRetry`; `libLLVM_android.so` 0x00ad5af8 via the fully analyzed g3-full project; 3 via byte-identical N3 hashes `busybox`/`iotop`/`simpleperf`); all body hashes independently recomputed; only 1 empty hash remains (non-code `.rodata` false positive in x86-64 `usr/bin/busybox`) |
| Radio variants + older bootloaders (2026-12-20) | All 56 unique non-DSP ARM radio payloads in `zv902-*`/`ddd-*` deduplicated (43 `zv902-*` variant payloads + 7 `ddd-*` bootloader LKs; 50 new programs, 53,891 rows) plus corrected live CP2; 51 payload sweep, 54,328 rows, 3 CP2 failures recovered with `GHIDRA_MAX_BADDATA=100000`; initial radio coverage 57 programs / 61,509 rows / 0 empty hashes |
| Historical `ddd-*` radio ARM payloads (2026-12-20) | Full plaintext dedupe found **117 unique G3 core payloads = 96 ARM non-DSP + 21 DSP** (21 ap, 36 cp, 37 l1c, 2 scp; 1 zero-byte bogus `ddd-0029/l1c` excluded; 16 non-empty `ddd-0029` core files independently re-decrypted and matched). Remaining **47 unindexed historical `ddd-*` ARM payloads** (11 `ap_BLLK`, 11 `cp_BLLK`, 7 `cp_CP2`, 11 `l1c_BLLK`, 7 `l1c_L1C2`) Ghidra-indexed: **59,882 rows, 174 named, 0 empty/failures** (1 CP2 residual recovered with `ResidualRetry`/`GHIDRA_MAX_BADDATA=100000`). Combined published `zv902-1400-plus.csv.gz`: **966 programs / 689,598 rows / 522,548 named / 1 documented empty hash**, 0 collisions; total radio coverage **104 programs / 121,391 rows**; manifests/projects at `/home/lenny/.opendji-safe/g3-gap-2026-12-20/historical-radio/` |
| CP LK full bodies + raw MCU/GFSK firmware (2026-12-20) | **LK:** all **414/414** function bodies exported from the existing read-only `g3_1400__lk_BLLK.bin` Ghidra project to `findings/reversing/raw/g3-maskrom/decompiled/` (`0x<addr>_<name>.c`; 414/414 normalized body hashes match the index CSV; 0 failures/empty; the 7 older `ddd-*` bootloader LK projects were also exported read-only: 2,885/2,885 bodies, 0 failures/empty, all hashes match, 3 distinct release sets, 1,113 union bodies, 7 shared by all seven). **Raw ARM Thumb MCUs** Ghidra-indexed with 64-hex body hashes: `gnssmodem.bin` @`0x50000` **644 rows**, `wcnmodem.bin` @`0x100000` **4,064 rows**, GFSK `1403` @`0x1000` **346 rows** (base corrected from `.ini` `0`; reset/vector/literal-to-AES evidence) = **5,054 rows, 0 failures/empty** (fallbacks 1 GNSS + 4 WCN); published in `findings/reversing/raw/g3-mcu/index.csv.gz` |
| G3 `01.00.16.00` full tree (2026-12-20) | G3 upgraded via DJI Assistant 2 to build 38460 / DJI 10.00.67.17; full `/system` + `/vendor` pulled read-only with root ADB (`/home/lenny/.opendji-safe/g3-1600-full/full/`, 2,156 canonical files / 745,300,213 B; 1,007 ELF files → 840 unique SHA-256). Delta vs 1400: 1,920 unchanged, 213 changed (133 ELF + 80 non-ELF), 23 new (2 ELF + 21 non-ELF), 32 removed; **135 changed/new unique ELF binaries** (77 AArch64 ET_DYN + 58 ET_REL `.ko`) Ghidra-decompiled: **136,274 rows, 136,274 ok, 0 failures, 0 empty hashes** (13 reused partial + 122 new; 4 timeouts recovered via ResidualRetry). Iris6 13/13 byte-identical to 1400; DSPF 6/6 changed; sparrow2 122 files = 49 unchanged/53 changed/20 new (`universal`, `wa030`), root == `za530_pro`; TA 2 changed; known-hash checks 39/39; see `zv902-1600-full.md` and `reversing/index/fw-1600-full.csv.gz` |
| SoC/TEE/DSPF/DSP blocker closeout (2026-12-20) | Offline audit of the four open blocks: all **23/23** blocked SoC/bootarea/TA/DSPF containers (`normal`/`tos`/`scp`/`bootarea`, TAs, DSPF) parse and pass keyless `encr_cksum` verification; six published o-gs `TBIE` keys fail `plain_cksum`; prior 320-candidate search (1,280 attempts) has 0 checksum passes. All remain key/TEE/OTP-blocked inner layers (`bootarea` has a parsed outer `IM*H` at `+0x400` plus inner SoC-keyed layer). DSP: 1600 new payload boundary/primary-v2 analyses and N3 record-aware recount closed offline; full DSP bodies/CFG remain open. See [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md) and [`data/zv902-blockers-closeout.csv`](data/zv902-blockers-closeout.csv) |
| G3 crash kernel + ramdisk (`Image_k2`, `ramdisk_k2`) | 1400 `Image_k2` (G3-specific AArch64 crash kernel, base `0xffffffc010080000`) indexed: **17,154 rows, 0 failures**; 1600 `Image_k2` also indexed (**17,154 rows, 0 failures/empty**; 161 changed bytes vs 1400, 0 in function bodies, 35,923 kallsyms symbols identical, 7 string-only body changes; published `fw-1600-image-k2.csv.gz`, System.map in `zv902-1600-image-k2.md`); ramdisk identical to 1400/N3, x86-64 `usr/bin/busybox` indexed 2,929 rows / 1 documented non-code `.rodata` false positive |
| Older vendor partitions (`0029`–`1300`) | Seven vendor images rebuilt from `vendor.new.dat` + v4 transfer lists (`sdat4img.py`) and extracted (`root_vendor/`); 1,339 files inventoried, 19 unique vendor ELF hashes: 18 byte-identical to the 1400 corpus, one new old `bin/iriscfg` (`0029`/`0100`/`0200`) Ghidra-indexed as `g3_vendor_0029__iriscfg` (59 rows, 0 failures); final G3 plus tag **966 programs, 689,598 rows, 522,548 named, 1 documented empty hash** (after residual recovery, radio-variant sweep and 47 historical-radio programs) |

Updated per-release totals after the 2026-12-20 repair/recovery and
`build_index.py --base artifacts/g3-matrix` rebuild (binary count = decompile
directories; `build_index.py` omits zero-row dirs, and `fw-0200` now includes
`sgdisk` and `test_audio` after repair, giving 836 binaries):

| Version | Binaries | Functions ok / rows | Failed rows |
|---|---:|---:|---:|
| `fw-0029zv902` | 835 | 506,792 / 506,792 | 0 |
| `fw-0100zv902` | 835 | 506,804 / 506,804 | 0 |
| `fw-0200zv902` | 836 | 507,742 / 507,742 | 0 |
| `fw-0300zv902` | 845 | 513,874 / 513,874 | 0 |
| `fw-0900zv902` | 849 | 521,566 / 521,566 | 0 |
| `fw-1000zv902` | 849 | 521,787 / 521,787 | 0 |
| `fw-1300zv902` | 850 | 526,675 / 526,675 | 0 |
| `fw-1400zv902` | 859 | 548,065 / 548,065 | 0 |

Compared with the pre-repair totals, the 2026-12-20 recovery adds **4,753 ok
functions** (+3,912 previously missing rows in repaired exports + 841
previously failed rows); total system rows are now **4,153,305** across 6,758
binaries with 0 failed rows.

The audit snapshot in §§1–9 records the pre-closure state; remaining gaps
listed there are open unless marked closed here or inline.

---

## 1. Executive summary

| Area | What exists | Fully decompiled/indexed | Gap |
|---|---|---|---|
| G3 system AArch64 ELF, 8 releases | `g3-matrix` sweeps for `0029`–`1300`, `g3-full` for `1400` | All 8 releases repaired/rebuilt 2026-12-20: **4,153,305 ok / 4,153,305 rows, 0 failed rows**, 6,758 binaries; `fw-1400` export tree also has all 17 recovered bodies | No known failures; older-release JSONs rebuilt locally (`artifacts/g3-matrix/index`), not published as CSV |
| Missing/unreadable ELF | 3 root-owned ELF files in `0029`–`1300` | Present and covered in 1400 only | **`bin/secilc`, `bin/logd`, `xbin/su` missing from inventory/decompile for 7 releases** — closed 2026-12-18 |
| 32-bit ARM ELF | 14 ELF32 files per release | Included for all 8 releases; residual `iotop`/`busybox` bodies recovered from byte-identical N3 binaries (2026-12-20) | Closed; 0 failed rows |
| Nested AP code | `root/bin/Image_k2`, `root/bin/ramdisk_k2.img` | Crash kernel indexed 17,154 rows/0 fail; ramdisk x86-64 busybox indexed 2,929 rows (2026-12-20) | Closed except documented non-code `.rodata` false positive `0x004d2065` |
| Production kernel / SoC containers | `ota/normal.img`, `tos.img`, `scp.img`, `bootarea.img`; local `g3-normal-1400.img`; radio `bootarea.img` 1400/1600 | Headers/chunk tables parsed (`pigeon_unpack list`); keyless `encr_cksum` verified 7/7 audit rows | Payloads key/TEE/OTP-blocked: `normal`/`tos`/`scp` use the SoC-generation `TBIE` key; `bootarea` has a parsed outer `IM*H` at `+0x400` plus an inner SoC-keyed layer; production kernel not decrypted/decompiled (see [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md)) |
| Vendor partition | `fw-1400` `root_vendor`; older vendor images rebuilt and extracted 2026-12-20 | 8 unique AArch64 vendor ELFs covered; 3 more are duplicates of system copies; older vendor ELFs 18/19 already covered + old `iriscfg` indexed | Closed 2026-12-20; radio and Iris6 analyzed; TAs/DSPF are key-blocked `IM*H` containers, CPLD is a non-code bitstream (see [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md)) |
| Sparrow2 radio | 102 files / 64 unique hashes in 1400 `root_vendor` across 9 variants; 117 unique G3 core plaintexts in `SAFE/decrypted-all` (96 ARM non-DSP + 21 DSP); **1600 radio closure 2026-12-20:** 60/60 IM*H containers decrypted (12 dirs, 86 chunks, 0 failures), 68 unique plaintexts = 48 existing + 4 FreeFPV + 20 new (17 ARM + 3 DSP) | **All 104 unique 1400-lineage non-DSP ARM payloads indexed: 121,391 rows, 0 empty hashes** = 7 live cores/LK + 43 `zv902-*` variant payloads + 7 `ddd-*` bootloader LKs + 47 historical `ddd-*` payloads (11 ap, 18 cp incl. CP2, 18 l1c incl. L1C2), **plus 17 new 1600 ARM payloads: 23,589 rows / 45 named / 0 empty** (3 residuals recovered; 0 collisions) = **121 ARM radio programs / 144,980 rows**; 1600 `universal`/`wa030` new variants, `wa530` changed (all add `L1C3` `0x731D8000`), root/`za530_pro` + 6 variants equal 1400 plaintexts; 13 current G3 DSP plaintexts (10 primary + 3 new 66-record 44/21 containers) plus 9 historical G3-layout containers parsed as DJI CEVA record containers and type-1 code segmented with CEVA-X SDK (`../dsp/g3-verification.md`, `../dsp/g3-segmentation.md`, `../dsp/g3-motif-encodings.md`, `../firmware/zv902-1600-radio.md`) | **DSP function bodies/CFG open** (no Ghidra processor; record-aware `1400` has 103/361 primary entries undecodable at first cell, 93 after bit-14, 74 after width-aware traversal; 19 complete / 263 partial `wv` bodies); LK per-function `.c` closed (414/414 exported); `bootarea.img` outer container parsed as `IM*H` at `+0x400` (`encr_cksum` verified; inner keyed layer blocked); older release `za530_pro` is a ciphertext duplicate of `g3-1400-live` (dedupe, not missing) |
| Other G3 firmware | GFSK `1403`, CPLD `2803`/`cpld.bit`/`top.bin`, GNSS `gnssmodem.bin`, WCN `wcnmodem.bin`, 6 `dspf` files, 13 Iris6 files, 2 TEE TAs | GNSS `gnssmodem.bin` (644 rows @`0x50000`), WCN `wcnmodem.bin` (4,064 rows @`0x100000`), GFSK `1403` (346 rows @`0x1000`) Ghidra-indexed = **5,054 rows, 0 failures/empty** (`findings/reversing/raw/g3-mcu/`); `dspf`/TEE/SoC containers parsed with chunk tables; **Iris6 `.fw` format parsed** (13 files / 10 unique hashes: 9 OCP packet streams = 317 packets byte-exact + 4 raw ccf3 block files, misc-info layout confirmed by kernel logs; `zv902-iris6-firmware.md`) | CPLD is a non-code bitstream; `dspf`/TEE inner-layer payloads remain key/TEE/OTP-blocked (headers/chunk tables parsed and `encr_cksum` verified; see [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md)); Iris6 kernel driver parser internals not local |
| G3 `01.00.16.00` (build 38460) | Full tree obtained 2026-12-20 via DJI Assistant upgrade + root ADB pull (`/home/lenny/.opendji-safe/g3-1600-full/full/`): 2,156 canonical files (1,898 system + 258 vendor), 745,300,213 B, 1,007 ELF files (840 unique hashes) + 129 IM*H/container blobs | **135 changed/new ELFs Ghidra-decompiled: 136,274 rows, 0 failures/empty hashes** (77 ET_DYN + 58 `.ko` ET_REL; 122 newly decompiled + 13 reused partial); 1,920 paths unchanged vs 1400; 213 changed (133 ELF + 80 non-ELF), 23 new (incl. `interconnect_service`/`interconnect_test` and radio variants `universal`/`wa030`), 32 removed; Iris6 13/13 identical; DSPF 6/6 changed; sparrow2 49 unchanged/53 changed/20 new; 39/39 known-hash checks pass (`zv902-1600-full.md`, `reversing/index/fw-1600-full.csv.gz`) | Unchanged files covered by 1400 index (14 unchanged ARM32 ELFs byte-identical to 1400, covered by the 1400 index; not re-exported); `Image_k2` changed raw kernel non-ELF (analyzed separately in `zv902-1600-image-k2.md`); DSPF/TAs key-blocked (headers parsed, `encr_cksum` verified; see [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md)) |
| G3 `01.00.16.00` Sparrow2 radio (2026-12-20) | 60/60 IM*H/TBIE `.img` containers across 12 dirs decrypted into 86 chunks (0 failures, both checksums verified); 62 files skipped by the offset-0 TBIE sweep; 68 unique plaintexts = 48 existing + 4 FreeFPV + **20 new (17 ARM + 3 DSP)** | New 17-program raw ARM/Thumb Ghidra index: **23,589 rows, 45 named, 0 empty/failures** (3 `l1c_L1C2` residuals recovered with `GHIDRA_MAX_BADDATA=100000`; 0 collisions); `universal`/`wa030` new variants and `wa530` changed, all add `L1C3` (`0x731D8000`), no new SCP; 11 unique 1600 DSP payloads parse as record containers, 3 new (`universal`/`wa030`/`wa530`) = 66 records (44 t1/21 t2, 2/6 segments); published `reversing/index/zv902-1600-radio-new.csv.gz` and `dsp/data/g3-dsp-1600-record-analysis.csv` (`zv902-1600-radio.md`) | Radio containers fully decrypted/verified; DSP function bodies/CFG still open (1600 new payload boundary-v2/primary-v2 metadata in `../dsp/g3-dsp-boundary-v2.md`; N3 record-aware recount closed in `../dsp/n3-live-verification.md`); 62 files skipped by the offset-0 TBIE sweep (61 SDRH config/NVRAM + `bootarea.img` whose `IM*H` container sits at `+0x400` and whose inner keyed payload remains blocked; `encr_cksum` verified) |
| G3 `01.00.16.00` `Image_k2` crash kernel (2026-12-20) | Changed raw ARM64 kernel 5,212,168 B, SHA-256 `18698d64…`; diff vs 1400 = **161 bytes / 24 ranges** (banners/UTS/vermagic, build-id note, empty-initramfs cpio mtimes), **0 bytes in function bodies** | Full kallsyms recovered: **35,923 symbols identical to 1400** (0 add/remove/address change; 16,833/17,154 Ghidra entries mapped; System.map published); Ghidra raw index **17,154 rows, 0 failures/empty**; vs 1400 17,147 identical hashes and **7 string-literal-only changed bodies**; published `reversing/index/fw-1600-image-k2.csv.gz` (`zv902-1600-image-k2.md`) | No functional/crashdump/driver/DJI code change; production kernel remains inside encrypted `normal.img` (key-blocked; see [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md)) |
| Public indexes | `findings/reversing/index/fw-1400zv902.csv.gz`; additive `zv902-1400-plus.csv.gz` (2026-12-20, updated); `fw-1600-full.csv.gz` / `fw-1600-partial.csv.gz`; `zv902-1600-radio-new.csv.gz`; `fw-1600-image-k2.csv.gz`; rebuilt `g3-matrix/index/*.json` (local); `findings/reversing/raw/g3-mcu/index.csv.gz` | 845 programs/509,400 named rows in original; plus index **966 programs / 689,598 rows / 522,548 named / 1 empty hash**; full 1600 ELF index **135 programs / 136,274 rows** (partial 13 programs / 17,042 rows); 1600 new-radio index **17 programs / 23,589 rows**; 1600 Image_k2 index **17,154 rows**; raw MCU index 5,054 rows; g3-matrix 8-release JSONs total 4,153,305 functions | No published CSV for `0029`–`1300` system partitions; full 1600 published as `fw-1600-full.csv.gz`; 1400-lineage radio payloads are in the additive plus index; 1600 new radio payloads are in `zv902-1600-radio-new.csv.gz`; 1600 crash kernel in `fw-1600-image-k2.csv.gz` |
| Frida / dynamic | No G3 Frida scripts, logs, hooks or traces | n/a | **Zero G3 Frida coverage**; live G3 work used ADB/DUML/shell/mods |

---

## 2. System-partition coverage per release

Audit baseline snapshot (before the 2026-12-18 closures in §0):

`artifacts/g3-matrix/fw-<ver>zv902` (`0029`–`1300`) and
`artifacts/g3-full/fw-1400zv902` (linked from `g3-matrix`) contain one directory
per unique ELF with `index.csv`, `decomp.c`, and `.done`.

| Version | Binaries | Functions ok / rows | Real code failures (`size > 1`) | 1-byte stubs | Index JSON status |
|---|---:|---:|---:|---:|---|
| `fw-0029zv902` | 818 | 486,354 / 486,521 | 123 | 44 | **stale** — 763 bins / 293,875 funcs in JSON |
| `fw-0100zv902` | 818 | 486,363 / 486,381 | 16 | 2 | **stale** — 716 bins / 229,277 funcs |
| `fw-0200zv902` | 819 | 485,107 / 485,664 | 288 | 269 | **stale** — 710 bins / 222,521 funcs |
| `fw-0300zv902` | 828 | 494,237 / 494,254 | 17 | 0 | **stale** — 408 bins / 186,174 funcs |
| `fw-0900zv902` | 832 | 501,929 / 501,946 | 17 | 0 | complete |
| `fw-1000zv902` | 832 | 502,150 / 502,167 | 17 | 0 | complete |
| `fw-1300zv902` | 833 | 507,038 / 507,055 | 17 | 0 | complete |
| `fw-1400zv902` | 845 | 529,974 / 529,989 | 15 | 0 | complete |

Totals across the eight releases: **3,993,977 rows, 3,993,152 ok, 825 failed
(739 unique binary/address/function entries)**. The published
`findings/reversing/index/fw-1400zv902.csv.gz` has **509,400 rows**, not the
529,974 ok functions in the Ghidra export: `publish_index.py` sets
`symbols_only = len(binaries) > 100` and omits generated placeholder names
(`FUN_`, `thunk_`, `switchD_`, …), dropping 20,574 functions at audit time in
addition to the 15 failed rows. This contradicts the function-index claim that
placeholders are kept so the table is complete.

**Closure update (2026-12-18):** the stale index JSONs were regenerated on
2026-12-18 before and again after the recovered/ELF32 entries were added.
Final JSON-indexed counts are `fw-0029` 835/505,972, `fw-0100` 835/505,981,
`fw-0200` 834/504,725, `fw-0300` 845/513,855, `fw-0900` 849/521,547,
`fw-1000` 849/521,768, `fw-1300` 850/526,656, and `fw-1400` 859/548,048.
The `fw-0200` JSON has 834 rather than 836 programs because `sgdisk` (1 failed
function, no body) and `test_audio` (0 functions) have no decompiled bodies and
`build_index.py` omits empty programs.

---

## 3. Failed `fw-1400` functions (15)

| Binary | Address | Function | Size (B) |
|---|---:|---|---:|
| `libLLVM_android.so` | `0x0066c3bc` | `visit` | 160 |
| `libLLVM_android.so` | `0x00ad5af8` | `visit` | 44 |
| `libaaa.so` | `0x00283364` | `init_lens_parameters` | 21,724 |
| `libapp_util.so` | `0x000d0a64` | `_GLOBAL__sub_I_DDSTopicsData.cpp` | 11,680 |
| `libclang_rt.ubsan_standalone-aarch64-android.so` | `0x0012d458` | `parse_type` | 30,392 |
| `libclang_rt.ubsan_standalone-aarch64-android.so` | `0x0013cf18` | `parse_expression` | 244 |
| `libduml_fastrtps.so` | `0x0022adf4` | `acked_changes_set` | 1,684 |
| `libew_gls.so` | `0x007f96bc` | `DuMenuItemsItemCollection_MenuItemDataByEnum` | 988 |
| `libopencv_java3.so` | `0x00a9ca40` | `stereoCalibrate` | 26,100 |
| `libopencv_java3.so` | `0x00d9baf4` | `FUN_00d9baf4` | 4,796 |
| `libsqlite.so` | `0x00042a60` | `sqlite3VdbeExec` | 1,400 |
| `media-launch-1.0` | `0x00106318` | `_GLOBAL__sub_I_MediaParseLaunch.cpp` | 25,892 |
| `omx_playertest` | `0x00138be0` | `main` | 1,472 |
| `sh` | `0x00111c78` | `expand` | 11,780 |
| `simpleperf` | `0x00314834` | `__cxx_global_var_init.1` | 53,336 |

**Closure update (2026-12-20):** all 15 rows in this table plus the two
ELF32 residual failures (`iotop` 0x0008faec and `xbin/busybox` 0x001292ec) are
recovered in `zv902-1400-plus.csv.gz` (17/17; hashes recomputed from saved C
bodies, 0 mismatches). Thirteen were recovered by fresh no-analysis imports
with `ResidualImportPrep.java`/`ResidualRetry.java` and the decompiler
`analysis` group disabled (`GHIDRA_MAX_BADDATA=100000`);
`libLLVM_android.so` 0x00ad5af8 was recovered from the existing fully analyzed
`g3-full/projects/fw-1400zv902__libLLVM_android.so` project (95.7 s); the
three ELF32 failures reuse byte-identical N3 recovered hashes. Only the
x86-64 ramdisk `usr/bin/busybox` `.rodata` false positive remains empty.
Older-release `g3-matrix` indexes were repaired and re-swept on 2026-12-20
(see §0): all recurring and release-specific failures below are now recovered
and all 8 releases have 0 failed rows.

### Recurring failures across releases

`libLLVM_android.so::visit` (one or two variants), `libaaa.so::init_lens_parameters`,
`libclang_rt.ubsan…::parse_type` / `parse_expression`,
`libduml_fastrtps.so::acked_changes_set`,
`libew_gls.so::DuMenuItemsItemCollection_MenuItemDataByEnum`,
`libopencv_java3.so` (`stereoCalibrate`, `FUN_00d9baf4`, and `FUN_008a8630` /
`recoverPose` in `0300`–`1300`), `libsqlite.so::sqlite3VdbeExec`,
`media-launch-1.0::_GLOBAL__sub_I_MediaParseLaunch.cpp`,
`omx_playertest::main`, `sh::expand`,
`simpleperf::__cxx_global_var_init.1`, and from `0900`
`libapp_util.so::_GLOBAL__sub_I_DDSTopicsData.cpp`.

### Release-specific extra failing binaries (real code, `size > 1`)

| Release | Extra failing binaries with counts |
|---|---|
| `0029` | `libdcam_cs_storage_mgr.so` (26), `libdcam_cs_storage_mgr_server.so` (68), `wpa_cli` (15), `libexif.so` (1) |
| `0100` | `libMediaStorageManager.so` (1), `libdcam_stream_share_client.so` (2) |
| `0200` | `libmediafile.so` (131), `lib_eigen.so` (72), `libfw_util_ca.so` (30), `libtinyalsa.so` (15), `libdcam_cs_topmode_common_hyperlapse.so` (9), `test_dmp` (4), `libdcam_shooter_video_quick_shot.so` (3), `libdcam_protobuf_metadata.so` (2), `libdcam_reawb_stream_filter.so` (2), `libeis.so` (2), `tc358749.ko` (2), `libdcam_reawb_auto_lsc_stream_filter.so` (1), `libOmxThumbNailGen.so` (1), `libwpa_helper.so` (1), `sgdisk` (1) |
| `0300` | `lib_frog_hal.so` (1), extra `libaaa.so::ae_update_stat_cfg_by_wh_outter_e3f` (1), extra `libopencv_java3.so` functions |
| `0900`–`1300` | No extra binaries beyond the recurring set (17 rows each) |

The complete per-function failure lists are the two CSV files in
`$SAFE/g3-decomp-audit-2026-12-17/`.

---

## 4. ELF files omitted from the sweep

### 4.1 Unreadable root-owned ELF in `0029`–`1300`

`inventory_full.py` silently skips files it cannot open. In every release
`0029`–`1300`, these three AArch64 ELF files are root-owned and unreadable to
the sweep user, so they have **no inventory row, no decompile directory and no
index entry**:

| File | ELF type | Size (B) |
|---|---|---:|
| `bin/secilc` | AArch64 shared object | 340,320 |
| `bin/logd` | AArch64 shared object | 203,040 |
| `xbin/su` | AArch64 setuid shared object | 68,400 / 68,408 |

All three are present and decompiled in `fw-1400`.

**Closure update (2026-12-18):** readable copies were made and the three ELFs
were Ghidra-decompiled with zero failures: `secilc` (851 functions), `logd`
(643 functions; two variants), and `su` (50 functions; two variants). Outputs
and inventory entries were added to `fw-0029`–`fw-1300`.

### 4.2 32-bit ARM ELF (14 per release)

`inventory_full.py` requires 64-bit ELF (`EI_CLASS == 2`), so these were skipped
in every release during the audit (names as present in `fw-1400`):
`bin/blkparse`, `bin/blktrace`, `bin/btt`, `bin/bulk`, `bin/iostat`,
`bin/iotop`, `bin/mpstat`, `bin/pidstat`, `bin/sadc`, `bin/sadf`, `bin/sar`,
`bin/schedtool`, `bin/trace-cmd`, `xbin/busybox`.

**Closure update (2026-12-18):** all 14 identical ELF32 binaries were imported
with the ARM 32-bit processor and exported, then copied into all eight release
directories and added to the inventories. Residual failures: `iotop`
`0x0008faec` `FUN_0008faec` (7,434 B) and `xbin/busybox` `0x001292ec`
`FUN_001292ec` (96 B).

**Closure update (2026-12-20):** both residual ELF32 failures are filled in the
G3 `1400` plus index with the published N3 recovered body hashes (SHA-256
verified byte-identical binaries: `iotop` `70d36fc2…`, `busybox`
`40b4ae29…`). The older-release `g3-matrix` indexes were repaired and
rebuilt on 2026-12-20; both residual ELF32 functions now have bodies in all
eight releases.

---

## 5. Nested code and non-ELF system files

**Closure update (2026-12-20):** `Image_k2` was imported into Ghidra (17,154
rows, 0 failures) and `ramdisk_k2.img` was classified; the x86-64 busybox was
indexed from its byte-identical N3 copy (2,929 rows, 1 documented `.rodata`
false positive). The 1600 `Image_k2` was likewise indexed (17,154 rows, 0
failures/empty; 161-byte metadata-only diff vs 1400; 35,923 identical kallsyms
symbols; 7 string-literal-only body hashes changed) — see
[`zv902-1600-image-k2.md`](zv902-1600-image-k2.md). See
`../firmware/zv902-decompilation-closeout.md`.

- **`root/bin/Image_k2`** (5,212,168 B): raw ARM64 Linux Image (the kexec crash
  kernel, not an ELF). Indexed in Ghidra on 2026-12-20 (17,154 rows, 0
  failures); the 1600 image is indexed separately in
  `../reversing/index/fw-1600-image-k2.csv.gz` (17,154 rows, 0 failures/empty;
  kallsyms System.map in `data/zv902-1600-image-k2-System.map.gz`).
- **`root/bin/ramdisk_k2.img`** (1,717,613 B): gzip+cpio archive not unpacked by
  the sweep. Contents include:
  - `/bin/busybox`: 32-bit ARM, byte-identical to `/xbin/busybox`;
  - **`/usr/bin/busybox`** (972,400 B): **x86-64 ELF**, dynamically linked
    glibc — indexed on 2026-12-20 via the byte-identical N3 copy (2,929 rows;
    one non-code `.rodata` false positive at `0x004d2065`);
  - `/etc/init.d/rcS`, `/etc/inittab`, `/etc/fstab`, `/etc/profile`,
    `verity_key` (scripts/data).
- **Production kernel** is inside encrypted `normal.img` (see §6.3); `Image_k2`
  is only the crash kernel.
- Data/scripts outside Ghidra scope: the system tree contains 262 `.sh`, 34
  `.rc`, 396 `.json`, 5 `.fbs` flatbuffer schemas, 29 `.wav`, 23 `.bin`
  (IQ/calibration/data), SELinux CIL, etc.

---

## 6. Vendor, OTA and SoC firmware gaps

### 6.1 Older release vendor partitions

`fw-0029`–`fw-1300` sweeps cover `system.new.dat`/`root` only. The
`vendor.img` files (150,994,944 B each) in
`artifacts/firmware-archive/ddd-2026-12-07/V01.00.xxxx/vendor.img` had invalid
ext4 superblocks and were never extracted or Ghidra-swept.

**Closure update (2026-12-20):** all seven vendor images were rebuilt from
`vendor.new.dat` + `vendor.transfer.list` with `sdat4img.py` into
`artifacts/fw-<ver>zv902/vendor_fixed.img`, extracted with `debugfs rdump` to
`root_vendor/`, and inventoried (1,339 files; manifest in
`/home/lenny/.opendji-safe/g3-gap-2026-12-20/vendor_inventory.tsv`). Of 19
unique vendor ELF hashes, 18 are byte-identical to already-indexed 1400 system
or vendor binaries; the one new old-vendor ELF `bin/iriscfg` (0029/0100/0200)
was decompiled (59 rows) and folded into `zv902-1400-plus.csv.gz` as
`g3_vendor_0029__iriscfg`. See `zv902-decompilation-closeout.md` for the
per-release vendor table. For `fw-1400`, `root_vendor` has 11 unique AArch64
ELFs including the 8 `lib64` libraries and 3 `npidevice` duplicates of system
copies; all are covered in the 1400 closure.

### 6.2 Sparrow2 radio images

`fw-1400/root_vendor/modem_firmware/sparrow2/` has 102 files / 64 unique
SHA-256 across the root files and 9 variants: `wa020`, `wa140`, `wa233`,
`wa520`, `wa521`, `wa530`, `wm1695`, `za530_lite`, `za530_pro`.

**Closure update (2026-12-20):** all 57 unique non-DSP ARM radio payloads
across the live `1400` set, the nine `zv902-*` variants and the seven older
`ddd-*` bootloader LKs are Ghidra-indexed: 61,509 rows, 0 empty hashes
(50 new variant/bootloader programs = 43 unique `zv902-*` variant payloads +
7 `ddd-*` bootloader LKs, 53,891 rows; live `1400` = 7 programs / 7,618 rows).
The manifest (51 deduplicated payloads, source refs, bases, SHA-256) is at
`/home/lenny/.opendji-safe/g3-gap-2026-12-20/variants/p5_variants_manifest.json`.
CP2 overlays use the `.ini` address (`0x73078000` or `0x733CA000`; live `1400`
was corrected from `0x73078000` to `0x733CA000`, changing 54 hashes/names), and
three CP2 failures (`0x733d11f4`, `0x733d11f0`) were recovered with
`GHIDRA_MAX_BADDATA=100000`. See
`../firmware/zv902-decompilation-closeout.md` for per-group counts.

**Historical `ddd-*` closure (2026-12-20):** a full dedupe of `decrypted-all`
counts 117 unique G3 core payloads = 96 ARM non-DSP + 21 DSP. The 47 historical
`ddd-*` ARM payloads not covered by the 57-program sweep (11 `ap_BLLK`, 11
`cp_BLLK`, 7 `cp_CP2`, 11 `l1c_BLLK`, 7 `l1c_L1C2`) were Ghidra-indexed:
59,882 rows, 174 named, 0 empty/failures (1 CP2 residual recovered). Combining
with the 57 prior programs gives 104 radio programs / 121,391 rows and a
published plus index of 966 programs / 689,598 rows / 522,548 named / 1
documented empty hash; evidence/manifests are in
`/home/lenny/.opendji-safe/g3-gap-2026-12-20/historical-radio/`.

**G3 `1600` radio closure (2026-12-20):** the full 1600 Sparrow2 tree
(`/home/lenny/.opendji-safe/g3-1600-full/full/vendor/modem_firmware/sparrow2/`)
has 12 directories (`root` + 11 variants). All **60/60** IM*H/TBIE `.img`
containers decrypted into 86 chunks with both DJI checksums verified and 0
failures (62 files skipped by the offset-0 TBIE sweep: 61 SDRH config/NVRAM
files and `bootarea.img`, whose `IM*H` container sits at `+0x400`). The 86 chunks dedupe to
**68 unique plaintexts** = 48 existing `decrypted-all/` + 4 known FreeFPV +
**20 new unique (17 ARM/Thumb + 3 DSP)**. Payload equivalence: `root` ==
`za530_pro` == 1400-live; `wa020`/`wa140`/`wa233`/`wa520`/`wa521`/`wm1695`/
`za530_lite` equal their 1400 `zv902-*` plaintexts (containers re-encrypted);
`universal` and `wa030` are new variants and `wa530` changed (all three add
`L1C3` at `0x731D8000`; `universal`/`wa030` share one `L1C3` hash, `wa530`
differs in 2 bytes). The 17 new ARM payloads were raw-Thumb Ghidra-indexed:
**23,589 rows, 45 named, 0 empty hashes/failures** (3 initial `l1c_L1C2`
`Bad instruction count exceeded` rows recovered with `ResidualRetry` +
`GHIDRA_MAX_BADDATA=100000`; 0 collisions with `zv902-1400-plus`), published as
[`../reversing/index/zv902-1600-radio-new.csv.gz`](../reversing/index/zv902-1600-radio-new.csv.gz).
Total current radio ARM coverage is **121 programs / 144,980 rows** (104
1400-lineage + 17 new 1600). All 11 unique 1600 DSP payloads parse as record
containers; the 3 new 1600 DSPs (`universal` `8d99e0f3…`, `wa030` `6ac04c65…`,
`wa530` `14475f08…`) have 66 records (44 type-1 / 21 type-2, 2/6 segments),
main 173,056/173,056/172,800 B and a shared 1,312 B loader at `0x73340000`
(`e3335f60…`; distinct from the 1400-lineage `35eb2ce4…` loader). See
[`zv902-1600-radio.md`](zv902-1600-radio.md),
[`../dsp/data/g3-dsp-1600-record-analysis.csv`](../dsp/data/g3-dsp-1600-record-analysis.csv)
and local evidence `/home/lenny/.opendji-safe/g3-1600-full/radio-analysis/`.

- Radio-layer decryption is solved: `SAFE/decrypted-all` holds 261 unique
  verified plaintexts across the G3 lineage (52 `ap`, 51 `cp`, 52 `dsp`,
  52 `l1c`, 48 `scp`, 6 `bootloader`).
- **Audit baseline (superseded by the 2026-12-20 closure update above):** no
  radio core had a complete Ghidra function index; only targeted
  analyses/decompilations existed (L1C/L1C2/AP/LK, band table, RXDFE, TXDFE).
- Radio LK (`g3-lk.bin` / `bootloader_BLLK`): `functions.csv` lists 414
  functions; **closed 2026-12-20:** all 414 `.c` bodies were exported to
  `findings/reversing/raw/g3-maskrom/decompiled/` from the existing read-only
  Ghidra project (every normalized hash matches the 414-row index CSV; 0
  failures/empty). The plus index carries all 414 rows plus the seven older
  `ddd-*` bootloader LKs (their projects also exist for export).
- `dsp` is a CEVA-X-family vendor DSP (`dsp_BLLK`); Ghidra has no processor for
  it. The 13 current G3 plaintext `dsp_BLLK` files (10 primary + 3 new 1600
  variants) plus 9 historical G3-layout containers are DJI CEVA record
  containers; their record-aware type-1 code segmentation and
  primary-function/unknown-pattern maps are reported in
  `../dsp/g3-segmentation.md` and `zv902-1600-radio.md` §3, but full function
  bodies/CFG and execution remain open.
- **Audit baseline (superseded by the 2026-12-20 closure update above):**
  `scp` (Cortex-M0-class) and the remaining AP/CP/L1C/L1C2 cores were not fully
  decompiled; only selected variants had targeted analysis.
- Radio `root_vendor/modem_firmware/sparrow2/bootarea.img` (131,072 B) has a
  custom 0x400 outer head (SHA-256 `eb6e573e…`, identical across 1400 OTA,
  1400 radio and 1600 radio `bootarea.img`) followed by an
  `IM*H`/`PRAK`/`TBIE` container at `+0x400`. Its header/chunk table and
  keyless `encr_cksum` are parsed/verified; the encrypted payload/inner keyed
  layer remains blocked (see [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md)).

### 6.3 OTA/SoC containers and top-level modules (`fw-1400`)

| File | Size (B) | Status |
|---|---:|---|
| `ota/normal.img` | 30,196,960 | `IM*H` v2 `PRAK`/`TBIE`, 24 chunks (`KERN`, `KN01`–`KN16`, `LRFS`, `LDTB`, `DTB2`–`DTB6`, loads `0x80000`–`0x4140000`, `plain_cksum 0x4af015c5`, `encr_cksum 0x7560d1e9` verified); production kernel not decrypted/decompiled (SoC-generation key-blocked) |
| `SAFE/g3-normal-1400.img` | 33,554,527 | `IM*H` v2 `PRAK`/`TBIE`, 25 chunks (`KERN`, `KN01`–`KN17`, `LRFS`, `LDTB`, `DTB2`–`DTB6`, `plain_cksum 0x4877130b`, `encr_cksum 0x1805442a` verified); payload key-blocked |
| `ota/tos.img` | 516,480 | `IM*H` v2 `PRAK`/`TBIE`, 2 chunks (`LATF` @`0x3ee00000`, `TZOS` @`0x3f000000`, `plain_cksum 0xafb614e0`, `encr_cksum 0x16c735e8` verified); payload key-blocked/not decrypted |
| `ota/scp.img` | 81,952 | `IM*H` v2 `PRAK`/`TBIE`, 1 chunk (`BLM0` @`0xf5e00000`, `plain_cksum 0xb8253b3c`, `encr_cksum 0x70c729cf` verified); payload key-blocked/not decrypted |
| `ota/bootarea.img` | 1,173,344 | outer 0x400 head + `IM*H` at `+0x400` (`TBLD`/`bootloader`, parsed 221,952 B: `BLLK` `0x36000` @`0xfffb0000`, `BLFA` `0x80` @`0xfffea000`, `plain_cksum 0xf0343270`, `encr_cksum 0x5946a634` verified); inner keyed layer not decrypted |
| `zv902_1403_v48.00.00.84_…fw_1403.bin` | 67,652 | raw ARM Thumb GFSK MCU (SP `0x20005678`, reset `0x1214`; `.sig` `GFSKT` chunk `0x10844`); Ghidra-indexed **346 rows @ `0x1000`** (base corrected from `.ini` `0`; reset/vector/literal-to-AES evidence), 0 failures/empty — `../reversing/raw/g3-mcu/` |
| `zv902_2803_v22.11.11.52_…fw_2803.bin` | 145,944 | CPLD bitstream (`CPLD` chunk `0x23a18`; `top.bin` differs in 75,719 bytes); not software |

### 6.4 Other `root_vendor` firmware substructures (`fw-1400`)

| Substructures | Count / size | Status |
|---|---:|---|
| `firmware/dspf/ss_dsp0.fw`, `ss_dsp1.fw`, `*_no_EC.fw`, `dsp_bandwidth_fw/*` | 6 files, 9,472,704 B | `IM*H` v2 `DIMG`/`PRAK`/`TBIE` chunks parsed and `encr_cksum` verified (see metadata below); inner payload key-blocked |
| `firmware/iris/*.fw` (`iris6.fw`, `iris6_ccf1..3.fw`, `p11/p12/p26_iris6_ccf1b..3b.fw`) | 13 files (10 unique), 639,324 B | **format parsed:** 9 OCP packet streams (32-byte header + payload; 317 packets byte-exact) + 4 raw `ccf3` 7×114-byte block files; misc-info tail decoded and confirmed by kernel dmesg; `iriscfg` generator constants documented — see `zv902-iris6-firmware.md` |
| `connectivity/firmware/gnssmodem.bin` | 594,725 B | raw ARM Thumb vector table (SP `0xa4b08`, reset `0x53c2d`); Ghidra-indexed **644 rows @ `0x50000`**, 0 failures/empty — `../reversing/raw/g3-mcu/` |
| `connectivity/firmware/wcnmodem.bin` | 947,120 B | raw ARM Thumb vector table (SP `0x1a0aa0`, reset `0x100319`, Cortex-M4 strings); Ghidra-indexed **4,064 rows @ `0x100000`**, 0 failures/empty — `../reversing/raw/g3-mcu/` |
| `ta/09db16c0-…ta`, `ta/e91c9402-…ta` | 2 files, 487,680 B | `IM*H` v2 `TZTA`/`PRAK`/`TBIE`, parsed chunk metadata (`djita`/`teeta`), `encr_cksum` verified; inner payload key-blocked |
| `cpld.bit`, `top.bin`, `zv902_2803_…bin` | 3 bitstreams | Lattice LIF-MD6000 CPLD bitstream, not code |
| `wl_strm/*.bin` | ~40 small files | stream/test data, not code |

Older vendor images additionally contain 7 “other key layer” containers per
release (`djita`, `teeta`, `dspimage` ×5) that are not decrypted or decompiled.
Raw MCU/GFSK indexes (`gnssmodem`, `wcnmodem`, `fw_1403`; 5,054 rows, 0
failures/empty) are published in `../reversing/raw/g3-mcu/index.csv.gz`.

**Parsed container metadata (2026-12-20):** `pigeon_unpack.py list` now confirms
the chunk tables for the remaining G3 containers:

- Radio `bootarea.img` (131,072 B) contains `IM*H` at `+0x400` (`TBLD`,
  `plain_cksum 0x60f8d0d8`, parsed 87,872 B: `BLLK` `0x15430` @`0x61100000`,
  `BLFA` `0x80` @`0x57000`, `encr_cksum 0xf86e7f8f` verified); the 1600
  root/variant file keeps the same `0x400` head and layout but has
  `plain_cksum 0xddaf6766` (`encr_cksum 0x0b75a542` verified); older releases
  differ; payloads remain inner-key blocked.
- `dspf` is `IM*H` v2 `DIMG`/`PRAK`/`TBIE`: `ss_dsp0.fw`/`ss_dsp1.fw` (each
  4,385,120 B, 6 chunks `DATE`×3, `CODE`, `DATI`, `CODI`, `plain_cksum
  0xcc748e89`/`0x4287d689`, dated 20260609; `ss_dsp0` checksum matches fw-1300);
  `*_no_EC.fw` (315,264 B, 5 chunks); `dsp_bandwidth_fw/ss_dsp0/1.fw` (35,968 B,
  `plain_cksum 0x84d51242`, date 20230911, checksum/date match N3).
- TEE TAs are `IM*H` v2 `TZTA`/`PRAK`/`TBIE`: `09db16c0-…ta` (`djita`, payload
  202,688 B, `plain_cksum 0xbfc256a7`, 2023-07-17, `fw_util` TA commands 0–6)
  and `e91c9402-…ta` (`teeta`, payload 283,776 B, `plain_cksum 0x3d519b1f`,
  2025-04-11, keyrepo/AMT TA commands `0x40`–`0x43`); G3/N3 checksums match,
  only encrypted bytes/nonces differ. 1400 vs 1600 G3 TAs differ only in the
  384-byte signature region (payload and `encr_cksum` identical). Prior N3
  closure tested 320 unique candidate 16-byte keys in 1,280 attempts against 4
  targets with 0 checksum passes; this audit additionally verified all six
  published o-gs `TBIE` keys fail G3 `plain_cksum`. These inner-layer payloads
  remain blocked on SoC-generation key/TEE/OTP/keyrepo material rather than
  missing parsing; see [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md).
- Iris6 `firmware/iris/*.fw` (13 files, 8 unique hashes, e.g. `iris6.fw`
  57,284 B, `*_ccf1b.fw` 141,568 B) are raw Pixelworks-format blobs (`29 00 00
  00 …`), not `IM*H`; `cpld.bit` is a Lattice LIF-MD6000 bitstream (design
  `lcd_prj_impl1.ncd`, 2022-02-14), not code.

---

## 7. G3 `01.00.16.00` (build 38460)

**Full closure (2026-12-20):** G3 was updated via DJI Assistant 2 to build
`38460` / DJI `10.00.67.17` (`Mon Oct 19 14:45:31 CST 2026`) and the complete
`/system` + `/vendor` tree was pulled read-only with root ADB to
`/home/lenny/.opendji-safe/g3-1600-full/full/` (canonical 2,156 files =
1,898 system + 258 vendor; 745,300,213 B; duplicate `system/vendor` copy
excluded). Inventory: 1,007 ELF files → 840 unique SHA-256 (928 ET_DYN + 7
ET_EXEC AArch64, 58 ET_REL `.ko`, 14 unchanged ARM32); 129 IM*H/container
blobs. Delta vs 1400: 1,920 unchanged (incl. 163 materialized symlinks), 213
changed (133 ELF + 80 non-ELF), 23 new (2 ELF + 21 non-ELF), 32 removed.
**135 changed/new unique ELF binaries** (77 AArch64 ET_DYN + 58 ET_REL `.ko`;
incl. new `interconnect_service` 853 rows and `interconnect_test` 996 rows)
were Ghidra-decompiled: **136,274 rows, 136,274 ok, 0 failures, 0 empty
hashes** (13 reused from the partial set, 122 newly decompiled; 4 initial 90 s
timeouts recovered with ResidualRetry/maxbaddata) — published as
[`../reversing/index/fw-1600-full.csv.gz`](../reversing/index/fw-1600-full.csv.gz).
Known-hash checks 39/39 pass; Iris6 13/13 byte-identical to 1400; DSPF 6/6
changed (all retain 1400 `plain_cksum`; main 4 re-encrypted, bandwidth pair
header/signature-only); sparrow2 radio 122 files = 49 unchanged / 53 changed /
20 new (`universal`, `wa030`), root == `za530_pro`; both TEE TAs changed only in
the 384-byte signature region (payload/checksums identical); 11 vendor ELFs
unchanged. Non-ELF deltas include `build.prop`, `dji.json` (+164 leaves, new
`interconnect_service`), `app_liveview_pipe.json` bitRate 10M→20M, changed
`bootarea.img` (`plain_cksum` changed, inner keyed payload blocked) and changed
raw `system/bin/Image_k2` (analyzed: 161 metadata-only changed bytes, 0
function-body bytes; 35,923 identical kallsyms symbols; Ghidra index 17,154
rows / 0 failures, 7 string-only body changes; `fw-1600-image-k2.csv.gz`,
System.map published). Full details:
[`zv902-1600-full.md`](zv902-1600-full.md),
[`zv902-1600-image-k2.md`](zv902-1600-image-k2.md),
[`zv902-1600-radio.md`](zv902-1600-radio.md) and local reports under
`/home/lenny/.opendji-safe/g3-1600-full/`.
**Remaining:** 1,920 unchanged paths covered by the 1400 index; 14 unchanged
ARM32 ELFs byte-identical to 1400 (covered by the 1400 index; not re-exported);
key/TEE/OTP-blocked inner layers of SoC `normal`/`tos`/`scp`/`bootarea`, TAs and
DSPF remain distinct from missing work (headers/chunk tables parsed and keyless
`encr_cksum` verified; radio containers fully decrypted/indexed). Exact blocker
audit: [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md).

---

## 8. Frida / dynamic coverage

No G3 Frida scripts, hooks, logs or traces exist in the repository or local
artifacts. Locally installed Frida tooling lists only local, N3
(`e3t_zv300`), GDB remote stub and local socket devices; no G3 is connected and
no `frida-server` process is running. Dynamic G3 evidence in the project comes
from ADB/DUML/shell/mods, not Frida. Static closure does not depend on Frida;
if dynamic coverage becomes a requirement, it is a separate device-gated task.

---

## 9. Recommended workplan inputs

1. (Done 2026-12-18) Re-run `tools/rev/build_index.py --base artifacts/g3-matrix`
   to fix the four stale JSON indexes.
2. (Done 2026-12-18; ELF32 residuals filled 2026-12-20 in all 8 releases) Add
   readable copies/access for `bin/secilc`, `bin/logd`, `xbin/su` for
   `0029`–`1300`, and add a 32-bit ARM Ghidra pass for the 14 excluded ELFs per
   release.
3. (Done 2026-12-20; 1600 delta done 2026-12-20) Import `Image_k2` and
   index/extract `ramdisk_k2.img` (including the unique x86-64 busybox);
   1600 `Image_k2` indexed (17,154 rows, 0 failures/empty; 161 metadata-only
   bytes, 35,923 kallsyms symbols identical, 7 string-only body diffs).
4. (Done 2026-12-20) Extract and inventory `vendor.img` for `0029`–`1300`.
5. (ARM radio done 2026-12-20; 1600 radio closed 2026-12-20; DSP record-aware
   segmentation + motif encoding work done 2026-12-20; bodies open) Produce
   full per-function exports/classification for Sparrow2
   AP/CP/CP2/L1C/L1C2/L1C3/SCP/LK across variants (**121 ARM programs, 144,980
   rows**: 104 1400-lineage = 57 initial incl. live/LK/variants/bootloaders + 47
   historical `ddd-*`, plus 17 new 1600 payloads / 23,589 rows; LK 414/414 `.c`
   bodies exported), and continue CEVA-X SDK decoding of the record-aware G3
   `dsp_BLLK` type-1 code segments beyond
   primary-function/unknown-pattern/motif maps toward function bodies/CFG
   (Ghidra has no CEVA-X processor).
6. (Done 2026-12-20) Obtained full G3 `01.00.16.00` `/system` + `/vendor` tree
   via DJI Assistant upgrade + root ADB pull and swept it: 135 changed/new ELFs,
   136,274 rows, 0 failures/empty in `../reversing/index/fw-1600-full.csv.gz`,
   documented in [`zv902-1600-full.md`](zv902-1600-full.md); its Sparrow2 radio
   images were also decrypted/deduped/indexed (`../reversing/index/zv902-1600-radio-new.csv.gz`,
   17 programs / 23,589 rows) and the 3 new DSP containers recorded in
   [`zv902-1600-radio.md`](zv902-1600-radio.md).
7. (Done 2026-12-20: closeout audit) Verified encrypted/inner-layer blockers
   (`normal`/`tos`/`scp`/`bootarea`, `dspf`, TEE TAs) are key/TEE/OTP-blocked
   rather than missing parsing; all 23 audit containers parse and pass keyless
   `encr_cksum`, six public o-gs `TBIE` keys fail `plain_cksum`, and prior
   key-search is 0/1,280. See [`zv902-blockers-closeout.md`](zv902-blockers-closeout.md).
8. (Done 2026-12-20) Repair all 120 disk-full-affected older exports (91 clean
   same-SHA sibling restores, 29 clean re-exports), recover the 138 remaining
   failed rows, and rebuild all 8 `g3-matrix` JSON indexes (0 failed rows).
