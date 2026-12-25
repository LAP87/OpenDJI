# CEVA-X static decoder coverage and remaining blockers (2026-12-25)

**Scope:** STATIC/OFFLINE only. No device, ADB, loader, debug probe or live DSP
execution was used. Covers all seven N3/ZV300 Sparrow2 `dsp_BLLK` record
containers and the local G2 Pigeon `X164`/`X450`/`X451` images/listings.
Evidence labels: **STATIC** (decoder/static analysis), **HYPOTHESIS**
(generalized encoding rule not device-executed in this pass), **EXTERNAL**
(third-party SDK/licence/report), **LIVE** (referenced from earlier runs only).

**Evidence roots:** `$GAP` is the local ZV300 gap-run scratch tree
(`out/p6_retry2/`, `listings/cevax_retry2/`, `plaintext/p5/`);
`$GAP900` is the local ZV900 gap-run scratch tree (`out/ceva/`,
`out/ceva_variants/`, `listings/ceva/`, `listings/ceva_variants/`).
No vendor binaries, keys or decrypted firmware are committed to this repository.

**Tooling:** [`tools/dsp/ceva_x_static.py`](../../tools/dsp/ceva_x_static.py)
implements the documented extension tiers and imports an external E420Z SDK
checkout only through its public API (AGPL-3.0, not vendored). Host tests are
in [`tools/dsp/test_ceva_x_static.py`](../../tools/dsp/test_ceva_x_static.py).

---

## 1. N3 baseline preserved

The 2026-12-18 record-container deep dive remains the baseline; its values are
not silently replaced:

| Metric (7 N3 variants) | Prior baseline (2026-12-18) |
|---|---:|
| Type-1 code cells | 592,688 |
| Recognized instruction entries / cells | 146,845 / 248,127 |
| Metadata entries / cells (`0x3Dxx` packet headers) | 11,007 / 11,007 |
| Instruction-unrecognized cells | 344,561 |
| Remaining `.cells` after metadata | 333,554 (56.28 % of code cells) |
| SDK-recognized entries / cells | 142,441 / 240,077 |
| Boundary QA | 19/19 aggregate checks true; 0 extension-alignment violations; 83 mid-entry refs; 1,151 out-of-image refs |

Evidence: [`tooling.md`](tooling.md) §8,
[`../firmware/zv300-post-closeout-deep-dives.md`](../firmware/zv300-post-closeout-deep-dives.md) §4,
`$GAP/out/p6_retry2/p6_retry2_summary.tsv`, `p6_retry2_qa.json`,
`p6_retry2_compact.json`, per-variant `p6_retry2_unknown_cells.csv`, and
`$GAP/listings/cevax_retry2/<variant>/`.

---

## 2. Upstream SDK audit: 4f6afae vs 71dff17

Two local external E420Z SDK checkouts were compared:

| Checkout | Commit | Forms / exact fixed encodings |
|---|---|---:|
| Older baseline used for the prior N3 listings | `4f6afae` (2026-12-15) | 54 forms / 85 fixed |
| Newer `Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm` checkout | `71dff17` (2026-12-16) | 58 forms / 79 fixed |

The newer commit replaces six exact CPM fixed encodings with generalized
`SC.out{dw,cpm}`/`SC.in{dw,cpm}` forms and adds a simulator post-increment
check. Pure-SDK decode across all seven N3 variants changes from
**142,441 entries / 240,077 recognized cells** to **142,553 entries / 240,301
recognized cells** (+112 / +224).

Those 112 added entries are **exactly** the 112 non-SDK entries already promoted
by deep-dive #2 (`generalized_sc_out` 91 + `generalized_sc_in` 21; 2 cells
each). Every one of the 112 addresses maps to that tag, none remains `.cells`,
and total audit coverage is unchanged. **STATIC:** the newer SDK independently
corroborates the existing generalized CPM rule; it adds no further N3 coverage
and no top unknown-family form. The simulator change does not affect static
decoder counts.

Evidence: two local SDK checkouts and `git log`/`diff`; `$GAP` deep-dive
generalized TSVs; re-run of SDK decode over the seven N3 containers.

---

## 3. New conservative static extension: `parallel_vector_form`

### 3.1 Rule and evidence tier

Deep-dive #2 deliberately excluded 56 candidates (8 per N3 variant) whose
bit-14-cleared form matched an SDK 2-cell form in the 3-cell extension families
`VB.vadd16`/`vsub16`/`vadd32`/`vsub32`/`vand`/`vxor` and `LS0.vstdw`, because
bit 14 is also the extension indicator for their SDK 3-cell variants.
Re-audit of those candidates shows the 3-cell reading is structurally excluded:

- Every candidate is at a true 16/32-bit parcel head with bits 15+14 set.
- Clearing bit 14 decodes as a valid 2-cell SDK form (all `B < 8` / 2-cell
  operand fields).
- The following cell is **not** the documented extension cell:
  `0x3808` for `VB.*` ALU 3-cell forms, or `0x3E00..0x3E03` for
  `LS0.vstdw`/`vstdw{8dw,concat}` 3-cell forms. The next cell is instead a new
  parcel head (or, in one case, the recognized 1-cell `0x0276` `SC.adds`).
- One candidate per variant (`FFE4 195F`) currently leaves `0x195F` decoded as
  a non-parcel-start 1-cell `S.or a15,a5` artifact; promoting the 2-cell form
  removes that artefact exactly like the existing `parallel_form` proof.

**Rule (STATIC/HYPOTHESIS):** for a parcel-head cell with bits 15+14 set, clear
bit 14; if the SDK decodes a 2-cell form in one of the listed 3-cell extension
families and the next cell is not that family's documented extension cell,
emit `|| <SDK text>` as a 2-cell `parallel_vector_form` entry. The SDK decoder is
still tried first and this rule never overrides an SDK decode. Semantics follow
the SDK form plus the documented bit-14 packet-continuation rule; they were not
executed on N3 in this pass.

### 3.2 Candidate sequences (8 per variant, 56 total)

| Cells (execution order) | Next cell | Cleared 2-cell SDK decode | Note |
|---|---:|---|---|
| `FFE4 D37E` | `87A8` | `VB.vsub16{8op} vi11[0],vi2[0],vi9[0]` | next parcel head |
| `FFE4 535F` | `87A8` | `VB.vadd16{8op} vi10[0],vi3[0],vi9[0]` | next parcel head |
| `FFE4 403E` | `E751` | `VB.vadd16{8op} vi1[0],vi2[0],vi0[0]` | next parcel head |
| `FFE4 535F` | `C7A8` | `VB.vadd16{8op} vi10[0],vi3[0],vi9[0]` | second occurrence |
| `FFE4 66BE` | `E751` | `VB.vadd16{8op} vi5[0],vi6[0],vi3[0]` | next parcel head |
| `FFE4 557D` | `872C` | `VB.vadd16{8op} vi11[0],vi1[0],vi10[0]` | next parcel head |
| `FFE4 195F` | `C7A9` | `VB.vadd32{8op} vi10[0],vi3[0],vo0[0]` | removes 1 SDK `S.or` operand artefact |
| `C7C1 4000` | `0276` | `LS0.vstdw{8dw} vi8[0],(r0)` | `0276` remains recognized `SC.adds` |

All eight sequences are byte-identical across the seven variants (shared code
blocks). They add 56 entries / 112 cells; 7 pre-existing SDK entries (one per
variant) are operand-cell artifacts inside the promoted entries.

### 3.3 Coverage after the new tier

Prior baseline counts remain the comparison baseline; the audit tier adds
`parallel_vector_form`:

| Variant | Code cells | Prior rec. entries / cells | Audit rec. entries / cells | New entries | Unknown cells prior → audit | Remaining `.cells` audit | Mid-entry refs |
|---|---:|---:|---:|---:|---:|---:|---:|
| `za530_lite` | 84,736 | 20,912 / 35,484 | 20,919 / 35,499 | 8 | 47,630 → 47,615 | 47,615 | 13 |
| `root` | 80,976 | 20,024 / 33,928 | 20,031 / 33,943 | 8 | 45,527 → 45,512 | 45,512 | 12 |
| `wa020` | 89,584 | 22,379 / 37,533 | 22,386 / 37,548 | 8 | 50,482 → 50,467 | 50,467 | 11 |
| `wa520` | 81,360 | 20,075 / 33,999 | 20,082 / 34,014 | 8 | 45,809 → 45,794 | 45,794 | 12 |
| `wa521` | 81,360 | 20,075 / 33,999 | 20,082 / 34,014 | 8 | 45,809 → 45,794 | 45,794 | 12 |
| `wa530` | 89,936 | 22,468 / 37,700 | 22,475 / 37,715 | 8 | 50,667 → 50,652 | 50,652 | 10 |
| `za530_pro` | 84,736 | 20,912 / 35,484 | 20,919 / 35,499 | 8 | 47,630 → 47,615 | 47,615 | 13 |
| **Total** | **592,688** | **146,845 / 248,127** | **146,894 / 248,232** | **56** | **333,554 → 333,449** | **333,449** | **83** |

- Recognized instruction entries **+49 net** (56 new entries, 7 non-slot-start
  SDK entries removed); recognized cells **+105 net** (248,127 → 248,232;
  41.88 % of code cells). Unknown `.cells` **333,449** (−105; 56.26 % of code
  cells). Metadata remains 11,007 (1.86 %).
- Tag entries after audit: `sdk` 141,989; `generalized_sc_out` 91;
  `parallel_fixed` 205; `parallel_form` 2,443; `parallel_vector_form` 56;
  `generalized_sc_in` 21; `generalized_vlbf_field` 886;
  `generalized_modlci` 1,203; `packet_header` 11,007; `unknown` 333,449.
- **QA preserved:** 0 extension-alignment violations; all 452 lost SDK entries
  (445 prior + 7 new) are non-slot-start cells inside extended entries; mid-entry
  refs stay 13/12/11/12/12/10/13 (83 total); out-of-image refs stay 1,151;
  vector-stub targets 14/14; packet headers 0 nested; all unknown `VB.vlbf`
  field bytes even; the 19 prior aggregate QA checks remain true; cell account
  `248,232 + 11,007 + 333,449 = 592,688`.
- Host verification: `tools/dsp/test_ceva_x_static.py` passes 7/7 tests locally
  (6 synthetic + 1 optional integration test using the external SDK and the
  seven plaintext containers; 43 s). The integration test asserts the aggregate
  totals above and 8 `parallel_vector_form` entries per variant.
- **STATIC/HYPOTHESIS boundary:** `parallel_vector_form` is a conservative
  decoder extension, not device-executed semantics. The prior 333,554 count is
  retained as the 2026-12-18 baseline.

---

## 4. Remaining `.cells` families and precise blockers

After the audit tier there are **333,449 `.cells`** across the seven N3
variants (11,116 distinct cell values; the top 100 values account for 124,577
cells / 37.4 %, and the top 20 for 52,064 / 15.6 %; the prior baseline had
11,121 distinct values). Top unresolved values:

| Cell | Count | Cell | Count | Cell | Count | Cell | Count |
|---|---:|---|---:|---|---:|---|---:|
| `F800` | 4,097 | `3801` | 3,619 | `F6CF` | 3,242 | `3BFE` | 2,944 |
| `B3C8` | 2,843 | `CFEA` | 2,796 | `CDEC` | 2,755 | `C72E` | 2,698 |
| `C72A` | 2,661 | `873A` | 2,558 | `C728` | 2,479 | `F6C0` | 2,388 |
| `8737` | 2,317 | `8720` | 2,271 | `E01E` | 2,179 | `B390` | 2,154 |
| `E72A` | 2,121 | `C72C` | 2,044 | `3800` | 1,991 | `89E6` | 1,907 |

These are **cell occurrences in the 1-cell unknown fallback**, not a clean
opcode histogram. They fall into structural groups:

- **4-cell/F8xx prefix fragments:** `F800` 4,097 (unknown 4-cell `F8xx hi op pay`
  families whose opcode cells do not match the SDK's `SC.mov`/`S.mov`/
  `SQ.br*` formulas). Nested unknown 4-cell windows remain possible.
- **Operand/extension cells of missing multi-cell forms:** `3801` 3,619,
  `3BFE` 2,944, `3800` 1,991, `3BFF` 1,896, `3BFC` 1,689, `3BFD` 1,308,
  `3E01` 1,241, `381F` 820, etc. Many appear immediately after an unknown
  32-bit parcel or at the third-cell position of missing 3-cell forms; naming
  them without the parent family's length/field layout would misdecode
  operands and can regress mid-entry targets.
- **Missing 2-cell opcode families:** `B3C8`/`B3C9`/`B3CB`/`B3C0`/`B3E8`
  (`B3xx` SC/LS-like variants; only `B3B4/B3B5/B3B8/B3B9/B3D4/B3D8/B3E0/B3EC`
  are SDK-known); `CFEA`, `CDEC`/`CDED`, `C72E`/`C72A`/`C728`/`C72C`/`C73A`/
  `C7DC` (LS0/LS1/vector load-store and scalar families absent from the SDK);
  `873A`/`8737`/`8720`/`8738`; `F6CF`/`F6C0`/`F6C3`/`FFF2`; `E01E` (mostly the
  payload half of `8737 E01E`), `E72A`/`E728`; `B390`; `89E6`/`89D6`/`C9D2`;
  `8DEC`/`8FEA`/`F390`/`8DCB`/`8DF4`.
- **Known-family payloads that fail SDK field masks:** `8720`/`8738` loads and
  stores with nonconforming payload bits; `89E6` M0 payloads with bits
  outside the SDK `add`/`sub` variants; `8DEC` 4-cell `S.mov` payload fragments;
  `B390`/`F390` nonconforming two-cell forms; `B3EC` (`modp`/`modpb` fixed only
  `000D`/`0031`; other payloads have no derivable layout); `B3D4` (`SC.tsts`
  only `03A9`); `B3E0` (`SC.lbf` only `001C`/`000A`/`00C8`); `FFF4`/`BFF4`
  (`VB.vmova` fixed forms only); `5Cxx` 1-cell family (only `5C90` push lr and
  `5C10` pop lr are device-tested; 103 other values remain unknown).
- **External oracle conflict:** public X1622/XC4500 TRACE32-derived tables
  suggest names for some cells (for example `8DCB` `S.extract`, `8DF4`
  `S.inc/dec`, `89D2/89D4/89D6` `M0.cmp`), but that profile conflicts with
  N3/XC4500 device-tested SDK encodings in the LS/SC/M0 space. Those hints
  remain **EXTERNAL/HYPOTHESIS** and are not promoted; only `0x3C81` and the
  `0x3Dxx` slot-count formula were used as explicitly tagged hypotheses.

**Why no further top-family extension is safe offline:** there are no local
authoritative bit layouts for these forms; their cell occurrences include
operand/extension cells from unrecognized 2/3/4-cell instructions, so choosing
a length or mnemonic from histograms would be guessing and can shift parcel
alignment. The SDK itself states that unknown cells print `.cells XXXX`; Ghidra
has no CEVA-X processor, and TRACE32/CEVA-X front-end licences are unavailable
locally (manual download, portal Keycloak login, separately licensed product).

---

## 5. G2 Pigeon X164/X450/X451 audit

Local Pigeon data exists: full baseline listings under
`$GAP900/listings/ceva/p6_X{164,450,451}_base0_full.lst` and all 12 variants
under `$GAP900/listings/ceva_variants/`, with per-image segment/CF/top-unknown
artifacts under `$GAP900/out/ceva/` and `out/ceva_variants/`.

- **STATIC baseline inventory (all 14 unique image sets / 42 images):** 16,316,000
  cells, 5,373,194 unknown `.cells` (32.9 %), 7,138,320 likely-code-group cells
  of which 4,819,881 unknown (67.5 %). Active `X164`/`X450`/`X451` are the
  canonical `cp_X164.bin` (995,808 B, SHA-256 `b08e0adb…`), `cp_X450.bin`
  (827,584 B, `d032e6cc…`), `cp_X451.bin` (477,344 B, `2af384be…`).
- **Extended audit on the three active images** (same rules as §3):

| Image | Baseline rec. entries / cells | Audit rec. entries / cells | Metadata cells | Unknown cells baseline → audit | `parallel_vector_form` |
|---|---:|---:|---:|---:|---:|
| `X164` (X1643) | 226,514 / 248,976 | 226,744 / 249,521 | 169 | 248,928 → 248,214 | 0 |
| `X450` (XC4500_0) | 303,860 / 323,927 | 304,772 / 325,632 | 1,775 | 89,865 → 86,385 | 6 |
| `X451` (XC4500_1) | 179,456 / 192,120 | 179,932 / 192,947 | 999 | 46,552 → 44,726 | 1 |
| **Total active 3** | **709,830 / 765,023** | **711,448 / 768,100** | **2,943** | **385,345 → 379,325** | **7** |

  Active-three tags after audit: `sdk` 709,639; `parallel_form` 1,179;
  `parallel_fixed` 44; `parallel_vector_form` 7; `generalized_sc_out` 45;
  `generalized_sc_in` 12; `generalized_vlbf_field` 173; `generalized_modlci`
  349; `packet_header` 2,943. Unknown cells fall by 6,020; recognized cells rise
  by 3,077 and metadata adds 2,943. The baseline active-three count includes
  raw-zero `SC.adds` entries by the SDK convention; zero/padding is separated
  in the Pigeon segmentation artifacts, not in decoder counts.
- **Shared blockers:** all 40 top N3 unknown families appear in Pigeon
  baseline code-unknown CSVs. Top active Pigeon unknown values include `X164`
  `0A0A` fill 3,268, `CDEC` 2,704, `8793` 2,667, `9790` 2,453, `3BFE` 2,429;
  `X450` `C72A` 1,668, `3BFF` 1,265, `B3C8` 1,196, `3BFE` 1,063, `C72E` 1,022;
  `X451` `8720` 499, `CDEC` 486, `F800` 478, `C72A` 406, `F6CF` 395. The missing
  forms are common to N3 and Pigeon; Pigeon listings add no new bit layouts and
  no Ghidra processor or live G2 DSP test was performed. The `X164/X450/X451`
  live/DDR/TCM behavior remains a hardware track item.

---

## 6. Completion status and external requirements

**Offline-complete (STATIC/HOST):**

- Seven-variant N3 typed record-container analysis with baseline plus audit
  extension totals, tags, QA and reproducible host tests.
- Upstream SDK `4f6afae`→`71dff17` coverage comparison (new SDK adds no N3
  coverage beyond existing generalized CPM rules).
- Pigeon baseline inventory confirmation and extended audit of the three active
  images; shared unknown-family blocker list.
- Exact blocker classification for the remaining 333,449 `.cells` and for the
  unpromoted known-payload/field cases (`B3EC`/`B3D4`/`B3E0`/`FFF4`/`BFF4`/
  `5Cxx` and the external X1622 profile conflict).

**Unsolved static blockers:**

- No authoritative local bit layouts or upstream SDK decoder forms for the top
  unknown families (`F800`, `3801`, `F6CF`, `3BFE`, `B3C8`, `CFEA`, `CDEC`,
  `C72E`, `C72A`, `873A`, etc.); no safe field generalization from local
  contexts alone.
- Full extended audit of all 42 Pigeon images (baseline all 42 and extended
  active 3 are recorded; remaining 39 images have baseline listings/stats only).
  A Ghidra SLEIGH processor for CEVA-X is absent.

**Hardware / external requirements (not attempted here):**

- **Live DSP debug/execution:** a licensed CEVA-X debugger/ISA front-end
  (TRACE32 with CEVA-X architecture/licence and probe, or CEVA-X toolchain) or
  an approved loader path. The stock TBIE container key is not available
  offline (320 unique candidates / 1,280 attempts, 0 pass as of 2026-12-18; no
  keyrepo image); direct `fw_util_load`/secured-memory probing previously
  triggered OPTEE panics and must not be repeated without the approved stock
  path. The stock `dsp_dma_test` path cannot reach the DSP because
  `/dev/dsp_core0..7` do not exist.
- **Device version-register read:** `SC.mov version,rN` (`0x4500131F` in the
  third-party report) has not been read on N3; requires live DSP execution or
  debug access.
- **Bus-alias/remapping check:** the N3 container entry/chunk address
  `0x73200000` and external code record `0x73340000` are static metadata; any
  DSP-side bus-alias remapping or TCM caching remains unverified without live
  execution (the G2 `X164` TCM channel-cache observation is **LIVE** from a
  separate track, not an N3 measurement).
- **Pigeon live test:** G2 `X164`/`X450`/`X451` loader/memory map and runtime
  behavior remain untested; no device work was done in this static pass.
