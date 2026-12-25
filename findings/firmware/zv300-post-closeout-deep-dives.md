# ZV300 (N3) post-closeout deep dives — 2026-12-17

**Baseline:** `ZV300 01.00.0900` build `29024` (cross-check `fw-1000` / `01.00.1000`).
**Scope:** follow-up deep dives after the initial static closeout: residual failed
functions, Sparrow2 checksum verification, live OP-TEE `fw_util` TA/keyrepo probing,
offline key-search, and a corrected CEVA-X record-container analysis.
**Evidence labels:** STATIC · LIVE · EXTERNAL · HYPOTHESIS · SUPERSEDED.
**Scratch evidence root:** `/path/to/scratch/zv300/gap_run` (`$GAP`).
No vendor binaries, keys or decrypted firmware were committed to the repository.

---

## 1. Residual allowed-failure recovery (Ghidra)

The initial closeout index had 15 allowed empty-hash rows. A targeted retry pass
recovered **14 of 15** with real Ghidra C bodies, 64-hex SHA-256 hashes using the
same normalization as `ExportIndexRetry` (block/line comments stripped, whitespace
collapsed), saved bodies, and linear disassembly.

| Result | Detail |
|---|---|
| Recovered | `gps.default.so` `0x11e370` `xmodemsend`; `libLLVM_android.so` `0xae82b0` `runOnFunction` and `0xb75970` `convertStackObjects`; `libduml_fastrtps.so` `0x346540` `acked_changes_set` and `0x56a5f0` `readFromCDRMessage`; `omx_playertest` `0x13a1c0` `main`; `sh` `0x11aa70` `expand`; `simpleperf` `0x314834` `__cxx_global_var_init.1`; `unicore_fw_load` `0x1047f0` `xmodemsend`; legacy `busybox` `0x1292ec` `FUN_001292ec`; `production_kernel_Image.bin` `0xffffffc010790ecc`; `gnssmodem.bin` `0x55084`; `wcnmodem.bin` `0x10ab14`; `wa530__cp_CP2.bin` `0x733d11f4` |
| Remaining allowed row | `usr/bin/busybox` `0x004d2065` `FUN_004d2065` — **non-code false positive**: address lies in `.rodata` (file offset `0xd2065`) at ASCII `"root login%s"`; Ghidra's function is a decode of string bytes, not executable code |
| `fw-1000` extra | `libapp_util.so` `0x36f440` `_GLOBAL__sub_I_DDSTopicsData.cpp` recovered separately outside the N3 `0900` merged index |
| Key techniques | `currentaction\|decompile\|analysis\|off` (avoiding decompiler rule-group failures), `stackvars\|off` + `GHIDRA_MAX_BADDATA=100000` for `RuleStoreVarnode` range errors, `GHIDRA_MAX_BADDATA=100000` for `wa530` bad-flow, fresh `-import -noanalysis` + targeted function creation for `omx_playertest`, `sh`, `simpleperf`, `libLLVM_android.so`, `fw-1000 libapp_util.so` |
| QA | 14/14 staged hashes are 64 lowercase hex and match a fresh recomputation from saved bodies; keys/sizes/names match the canonical allowed rows; body/disasm paths exist |
| Updated index | **647 programs / 506,559 rows / 506,558 non-empty hashes / 1 documented empty row** (the `.rodata` false positive, explicitly labeled `FALSE_POSITIVE_NON_CODE` in `out/p9_allowed_failures.tsv`; final clean P5 merge 2026-12-18) |

Evidence: `out/p_residual_failures_report.md`, `out/p_residual/qa.json`,
`out/p_residual/staged_status.tsv`, `out/p_residual/staged_recovered_allowed.csv`,
`out/p_residual/bodies/`, `out/p_residual/disasm/`, `index/p_residual_retry/`,
`scripts_residual/`.

---

## 2. Sparrow2 N3 `plain_cksum` deep dive (historical; resolved 2026-12-18)

> **SUPERSEDED — resolution 2026-12-18:** the 29/48-chunk mismatch below was caused
> by CP/L1C/SCP core execution after LK decryption. Patching the LK `tbb` kickoff
> table bytes (`0x6110bcc8` CP, `0x6110bcc9` AP, `0x6110bccf` L1C, `0x6110bcd2` SCP)
> to `0x57` skips core kickoff while preserving `Verify success`. Clean CP2/SCP
> captures were re-indexed and now **35/35 containers and 48/48 chunks match
> `plain_cksum`**. See [P5 clean capture report] — evidence in
> `out/p5_clean_capture_report.md`, `out/p5_plaintext_manifest_clean.tsv`,
> `out/p5_checksum_clean_verify.tsv`, `out/p5_clean_reindex_report.md` and the
> updated `out/p5_qa.json` / `out/p9_qa.json`.

All 48 recovered plaintext chunks have verified sizes and SHA-256 values, but the
container `plain_cksum` (LE 32-bit per-chunk word sum with zero padding) matched only
**22/35 containers (29/48 chunks)** before the clean kickoff-skip capture:

- Matching: all AP 7/7, all L1C 7/7 (two chunks each), all DSP 7/7, root CP 1/1.
- Mismatching: **13/35 containers (19/48 chunks)**:
  - all 7 SCP `BLM0` payloads (46,188 B in 6 variants, 57,552 B in wa520);
  - the CP2 chunk in all 6 multi-chunk CP containers.

Cause: live volatile-RAM dumps were taken after LK staging/runtime modification, not a
checksum-algorithm or container-layout error.

- **SCP:** comparing against same-header G3/TBIE reference plaintexts in the local
  decrypted corpus shows only a small exact set of patched words:
  - 46,188-B `BLM0`: 35 changed words / 64 bytes; delta `0x1019d` equals the header
    mismatch.
  - wa520 57,552-B `BLM0`: 37 changed words / 76 bytes; delta `0x4fb91` equals the
    header mismatch.
  - Replacing the patched words with the reference restores the header checksum.
- **CP2:** for `wa020` and `wa530`, live BLLK matches the genuine build and
  `header − BLLK_live` equals the G3 reference CP2 checksum; the first 19,892 B
  (`wa020`) / 54,472 B (`wa530`) of CP2 match the reference byte-for-byte, while the
  tail (3,768 B / 5,388 B) is rewritten/unpacked in RAM (entropy drops and zero density
  rises); the live-minus-reference delta equals the header mismatch exactly.
- `za530_lite`, `za530_pro`, `wa520`, `wa521`: no exact-size G3 CP2 reference; BLLK
  matches build dates, expected CP2 checksums were computed, and live CP2 tails show the
  same runtime-modification signature. Exact original bytes cannot be reconstructed
  offline without the N3 key/reference.
- `_sum32` was validated against 287 unique G3/TBIE reference containers (391 chunks,
  104 multi-chunk, all padding zero); all N3 container layouts/offsets/sizes and
  encrypted payload digests are structurally consistent. Alternative endian/padding/
  concatenation/XOR/encrypted-sum hypotheses all failed.

**Coverage wording:** 48/48 live plaintext chunks recovered with verified sizes/SHA-256;
after the 2026-12-18 clean kickoff-skip capture, `plain_cksum` is verified for **48/48
chunks (35/35 containers)** and all CP2/SCP index rows are re-indexed from clean
container payloads. The earlier runtime-modified live dumps are preserved as evidence.
No key/flash mutation was performed.

Evidence: `out/p5_checksum_deep_report.md`, `out/p5_checksum/` (`deep_checksum.py`,
`p5_checksum_summary.tsv`, `scp_diff.tsv`, `cp2_diff.tsv`, `g3_validation_summary.txt`,
`deep_checksum_data.json`), updated `out/p5_report.md` and `out/p5_qa.json`.

---

## 3. Live N3 OP-TEE `fw_util` / keyrepo / key-search deep dive

### 3.1 Platform facts from the connected N3

Live device tree (`/sys/firmware/fdt`, 165,929 B) shows `dji,e3t` with:

- `firmware { optee { compatible = "linaro,optee-tz"; method = "smc"; } }`
- `arm,cryptocell-712-ree@f811a000`
- `tzasc@f5f00000` and reserved regions `sec_rsv@3ba00000`,
  `icc_rsv_mem@3bc00000`, `dsp@3be00000`, `atf@3ee00000`, `tzos@3f000000`
- no Linux `nvmem`/efuse device; only an `efuse_power` regulator node.

No key material was found in `/system`, `/vendor`, `/factory_data` (device.p12 is the
device identity bundle), `/cali`, `/data`, `/blackbox` or accessible scratch paths.

### 3.2 fw_util TA protocol and UUIDs

Offline decompilation (`libfw_util_ca.so`, `libfw_util.so`, `dji_fw_verify`,
`libdji_fw_verify_util.so`, `libupgrade_upgrade.so`, `libamt_util.so`) established:

- **fw_util TA:** UUID `09db16c0-873b-4fed-b87ea5d2b86293a2`, on-disk
  `/vendor/ta/09db...ta`, container name `djita`, type `TZTA`. `libfw_util_ca.so`
  opens a fresh TEEC session for each command and uses commands 0–6:
  - 0 `fw_util_verify`, 1 `fw_util_load`, 2 `fw_util_verify_load2ion`,
    3 `fw_util_verify_init`, 4 `fw_util_verify_update`, 5 `fw_util_verify_final`,
    6 `fw_util_verify_init_ext`.
- **keyrepo/AMT TA:** UUID `e91c9402-64a0-470f-88e7bf5d3c606b6a`, on-disk
  `/vendor/ta/e91c...ta`, container name `teeta`, type `TZTA`; `libamt_util.so`
  uses TEEC commands `0x40` update pack, `0x41` read pack version, `0x42` read key,
  `0x43` get key length. Key names are strings `<32` chars; the second argument is an
  inline selector/version.
- `dji_fw_verify` CLI maps `-n` name, `-c` chunk, `-o` output, `-v` key1, `-V`
  version (but `-D/--symkey_ver` is parsed and ignored; both version slots of
  command 6 receive `-V`), `-d` key2.
- Backup `upgrade.img`/OTA `.fw.sig` modules are signed-only IM*H v2 (`PRAK`, empty
  `enc_key`): module IDs `0000` (`CNFG` XML 2,752 B), `1403` (`GFSK` 87,512 B),
  `2805` (zip 222,052,747 B). `libupgrade_upgrade.so` calls
  `dji_fw_verify -n <id> -c <id> -o <out> '<file>'`.

### 3.3 Live TA tests (read-only, owned device)

- **Signed-only containers verified/decrypted successfully:**
  - `zv300.cfg.sig` → 2,752 B XML, MD5 `8e62715e729c76249ba5ef08e1069225`,
    sum32 = header `plain_cksum` `0x4d41a548`.
  - `1403.fw.sig` → 87,512 B plaintext, MD5 `9e2d3733e01957b48de0023076f7d69e`,
    sum32 = header `plain_cksum` `0x1a0abfdc`.
- **TBIE-encrypted targets produced no plaintext:**
  - `djita.ta`/`teeta.ta` without `-c`: `verify pass` rc 0 but output is exactly zeros
    (202,680 B / 283,752 B); with `-c TZTA`: command 4 returns `0xffff000a`
    (`TEE_ERROR_BAD_PARAMETERS`/NOT_SUPPORTED) and wipes the buffer.
  - `ss_dsp0.fw`/`ss_dsp1.fw` are multi-chunk (4 chunks) and rejected by TA command 4
    (`0xffff000a`); `dji_fw_verify_load2mem` rejects them client-side with `0xff000013`.
  - `normal.img` (23 chunks), `tos.img` (2), `scp.img` (1), `bootarea.img` (2 chunks)
    and `boardinfo`/`M7firmware` slices likewise give `0xffff000a` or zero-filled
    output.
  - Explicit `-v/-V/-d/-D` key selection always failed at command 6 with `0xffff0006`
    (`TEE_ERROR_BAD_PARAMETERS`); 25/25 PRAK/TBIE generation/version combinations
    failed, as did generation-name sweeps.
- **Keyrepo TA:** `dji_keyrepo_read_pack_version` returned `0xffffffff` (TEEC origin
  4), consistent with `dji_sec` logging `there is no keyrepo image` and keyrepo
  version `00.00.0000`.
- **DSP loader path:** `dsp_dma_test` cannot reach the TA because `/dev/dsp_core0..7`
  do not exist and the default ION heap 29 fails allocation.
- **Safety:** direct `cmd1` `fw_util_load` on `ss_dsp0.fw` triggered two OPTEE
  panics/device resets (`SW OPTEE panic`); do not repeat without the stock DSP
  preparation path. Reading TZASC-protected `0x3ba00000` via `/dev/fmem` also caused a
  reset; avoid `sec_rsv`/`atf`/`tzos` physical reads.

### 3.4 Key-search results (offline + upstream check)

- No keyrepo/keypack image found in N3 backup partitions (`factory`, `cali`, `env`,
  `cache`, `upgrade`, `panic`, `meta_raw`, `gpt`), raw UNR0 stores, OTA/firmware
  archives, `system`/`vendor`/`userdata`, `blackbox`, or local reference repos.
- A plaintext G2 Pigeon keyrepo TA (same keyrepo UUID, decrypts with public
  `TBIE-2020-02`, `plain_cksum` passes `0x3089e709`) shows keyrepo packs are stored
  via `TEE_UNRD_*`/RPMB-backed secure storage under tag `key_repo`, with `%s-V%02d`
  entries, PRAK verification, anti-rollback/product checks, and CRC/export checks.
- **156 unique 16-byte key candidates × 4 N3 targets = 624 tests, 0 PASS**
  (`ss_dsp0.fw`, `ss_dsp1.fw`, `djita.ta`, `teeta.ta`), including all local public
  symmetric keys and broad literal sweep.
- **Expanded search (2026-12-18; late scan completed 2026-12-19):** 164 new 16-byte
  candidates × 4 targets = **656 additional tests, 0 PASS**; cumulative **320 unique
  candidates / 1,280 attempts / 0 PASS**. The broad local scan covered **6,152,634
  files** and found **1,249 raw `IM*H` hits** (307 text/parse false positives; 942
  valid rows / 697 unique valid containers), with **0 JSON `IM*H` containers, 0
  keyrepo-named files and no keyrepo image/pack**. Only 43 valid rows were outside
  known roots, all already-known scratch/archive material; the lone `UNUSUAL-NAME`
  hit is the known N3 `1300` `2805`/`ZV30` UFIE cache module.
- Public check: `o-gs/dji-firmware-tools` still has only 6 TBIE keys (`2018-07`–`2021-08`),
  2 TKIE, 6 UFIE and zero FCIE; 546 forks enumerated, 469 `dji_imah_fwsig.py` files
  parsed with 0 new 16-byte keys; `UFIE-RAPTOR` remains censored; public N3 firmware
  listings end at `01.00.1300` (no 1400–1800). Newer local/old public keys
  (`IAEK-2022-11-29`, `PRAK-2021-09`, `PRAK-2020-04`, `PUEK-2017-09`, `SLAK-2025-08`,
  `dji-ftpd`, `spray-system`) do not decrypt these containers.
- Remaining blocker: the N3-generation TBIE key is not present in any offline artifact
  or public source found; it is most likely TEE/OTP/efuse/RPMB-derived, or a
  factory-provisioned keyrepo pack absent on this unit.

Evidence: `out/fw_util_protocol_report.md`, `out/fw_util_analysis/test_matrix.tsv` /
`test_matrix.md`, `out/live_tbie_report.md`, `out/tbie_keysearch_report.md`,
`out/keysearch/`, `out/keysearch2_report.md`, `out/keysearch2/`, `out/live_tbie_report.md`,
`out/live_tbie/`, `live_tools/tbie_hook.*`, `live_tools/tbie_probe.*`,
`live_tools/fwdec2.*`, `plaintext/live_n3/e3t.dts`.

---

## 4. CEVA-X DSP record-container correction (supersedes raw P6 totals)

The earlier P6 pass treated each `dsp_BLLK` plaintext as flat program memory and
disassembled the 32-byte record headers and type-2 data records as code cells. The
corrected analysis shows each `dsp_BLLK` is a **typed record container**:

- 32-byte little-endian record headers `{type, size, load_addr, 0,0,0,0,0}`:
  type 1 = code, type 2 = data, type 0 = zero-length terminator.
- Type-1 main code payloads are contiguous from true PMEM address `0`; every variant
  also has a **previously missed identical type-1 external code record at
  `0x73340000`, size `0x520`** (1,312 B / 656 cells; byte-identical SHA-256
  `35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3`), called from
  main at `0x312`/`0x350` and calling back at `0x2D0`/`0x46CC`.
- True vector table is at PMEM `0x0..0x2C0`; all 14 vector stubs decode and all
  targets land on decoded entry starts. The previous `0x64A4`/`0x68CA` key-check
  failures were raw-offset artifacts; corrected checks have **0 failures**.
- Type-2 records contain strings, zero pages and coefficient tables; **0 strong code
  signatures** and no hidden code. One 2-cell chance `SQ.brr` decode in
  `wa520`/`wa521` data caused the old code-span extension.

Corrected true type-1 code totals (7 variants):

| Metric | Corrected value |
|---|---:|
| Type-1 code cells | **592,688** |
| Decoded code entries | **495,052** |
| Recognized entries | **142,441** (240,077 cells) |
| Unknown `.cells` entries/cells | **352,611** (59.50 % of code cells) |
| NOP entries / raw zero cells | 37,403 / 21,440 |
| External segment (per variant) | 656 cells, 451 entries (282 recognized / 169 unknown) |
| Deep-dive #2 recognized instruction entries / cells | **146,845 / 248,127** (+4,404 / +8,050 vs SDK; +4,108 / +7,458 vs prior extended) |
| Instruction-unrecognized cells | 344,561 |
| Packet-header metadata cells (`0x3Dxx`) | 11,007 (separate from mnemonics) |
| Remaining `.cells` after extensions + metadata | **333,554** (56.28 % of code cells; -19,057 / -5.41 % vs SDK unknown) |
| Extension tags | `parallel_form` 2,443; `generalized_sc_out` 91; `parallel_fixed` 205; `generalized_sc_in` 21; `generalized_vlbf_field` 886; `generalized_modlci` 1,203; `packet_header` 11,007 |
| Boundary QA | 0 parcel-alignment violations; mid-entry target refs unchanged per variant (13/12/11/12/12/10/13; 83 total); 1,151 out-of-image refs unresolved; all 19 aggregate QA checks true |

Raw P6 totals (1,037,600 container cells; 940,025 decoded; 492,546 recognized; 447,479
unknown) and the prior record-container extended totals (142,737 recognized / 352,019
unknown cells) are retained as superseded baselines. Deep-dive #2 promotes conservative
slot-aligned extensions: 2,443 `parallel_form` entries (SDK 2-cell forms with bit-14
cleared, excluding 3-cell extension families), `SC.in` field variants (21), `VB.vlbf`
unknown field placeholders (886), `SQ.modlci 0x3C81 -> lci0-1` (1,203; 92.3 % local
context), and 11,007 `0x3Dxx` packet-header metadata cells. All 445 SDK entries removed
relative to pure SDK were non-slot-start operand artefacts inside new 2-cell entries;
no slot-start SDK instruction was lost. The remaining top unknown families
(`F800`, `3801`, `F6CF`, `3BFE`, `B3C8`, etc.) have no safe SDK form match.

Evidence: `out/p6_deep2_report.md`, `out/p6_retry2/p6_retry2_summary.tsv`,
`out/p6_retry2/p6_retry2_qa.json`, `listings/cevax_retry2/<variant>/`,
`scripts/p6_deep2_analyze.py`; baseline record-container artifacts
`out/p6_deep_report.md`, `out/p6_retry/`, `listings/cevax_retry/`,
`scripts/p6_deep_analyze.py`.

### 4.1 2026-12-25 static audit addendum

A bounded offline audit re-checked the 56 candidates previously excluded from
the bit-14 `parallel_form` rule and the newer upstream SDK checkout:

- **Audit extension (STATIC/HYPOTHESIS):** 56 `parallel_vector_form` entries
  (8 per variant / 112 cells) in the `VB.*`/`LS0.vstdw` 3-cell extension
  families, where the following cell is not the documented extension cell
  (`0x3808` / `0x3E00..0x3E03`). This removes 7 non-slot-start SDK operand
  artefacts and takes recognized instruction coverage to **146,894 entries /
  248,232 cells**, leaving **333,449 `.cells`** (-105 vs 333,554; 56.26 % of
  code cells). Metadata remains 11,007; all 452 lost SDK entries are
  non-slot-start cells inside extended entries; 0 alignment violations; mid-entry
  refs (83), out-of-image refs (1,151), vector checks and prior 19 aggregate QA
  checks remain unchanged.
- **Upstream SDK check:** newer checkout `71dff17` adds generalized CPM forms
  covering exactly the existing 112 `SC.in`/`SC.out` entries (142,441→142,553
  pure-SDK entries; 240,077→240,301 cells); no additional N3 coverage.
- **Pigeon:** local `X164`/`X450`/`X451` listings/images were audited; active
  three baseline 16,316,000-cell / 42-image inventory confirmed and the three
  active images extended to 711,448 recognized entries / 768,100 cells,
  379,325 unknown `.cells`; shared missing-form blockers remain.

Details and exact evidence paths: [`../dsp/static-coverage-audit.md`](../dsp/static-coverage-audit.md),
[`../dsp/tooling.md`](../dsp/tooling.md) §8,
[`tools/dsp/`](../../tools/dsp/README.md).

---

## 5. Open blockers after deep dives

1. **TBIE-encrypted AP boot chain** (`boot0/1`, `normal`, `tos`, AP `scp`): no plaintext
   route; TA rejects encrypted multi-chunk containers; key TEE/efuse/RPMB-backed.
2. **N3 TBIE key for `ss_dsp0/1.fw` + `djita.ta`/`teeta.ta`:** 320 unique candidates /
   1,280 tests, 0 pass; no keyrepo image; no newer public key found; remains external
   key/hardware blocker.
3. **Sparrow2 BootROM/mask-ROM:** hardware blocker (SWD/JTAG).
4. **P5 checksum:** resolved 2026-12-18 by clean kickoff-skip capture; all 35/35
   containers and 48/48 chunks now match `plain_cksum` (earlier runtime-modified dumps
   preserved as historical evidence).
5. **CEVA-X:** 333,554 `.cells` remained after the 2026-12-18 extensions
   (344,561 instruction-unrecognized cells); the 2026-12-25 static audit adds 56
   `parallel_vector_form` entries (112 cells) and leaves **333,449 `.cells`**;
   TRACE32/licence blocked (see [`../dsp/static-coverage-audit.md`](../dsp/static-coverage-audit.md)).
6. **Frida/dynamic:** out of scope; no N3 Frida artifacts.

A 2026-12-20 LIVE evaluation of the permissive SD-card OS (`androidboot.selinux=permissive`,
`enforce=0`) found that SELinux permissive mode exposes more AP-side proc/debugfs/files
and lifts capability restrictions, but does not reduce blockers 1–4 or 6; see
[SD-card OS SELinux permissive evaluation](n3-sd-os-selinux-permissive.md).
