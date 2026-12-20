# G3 CEVA-X DSP record-container segmentation and control-flow map (2026-12-20)

**Evidence:** STATIC (offline disassembly and analysis of decrypted G3
`dsp_BLLK` images with the external CEVA-X SDK; no device access).
**SDK revision:** `E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm` commit `71dff17`.

This continues [`g3-verification.md`](g3-verification.md): it parses the DJI CEVA
record container of each plaintext G3 `dsp_BLLK` image, reassembles the type-1
program-memory segments at their logical addresses, decodes them with the G3 SDK
and maps control flow, primary function candidates and boundary traversal for the
ten primary G3 images (the live `1400`/`1600` image and nine decrypted
`zv902-*` variant images; nine additional historical G3-layout containers in
`ddd-*` are covered in §6).

> **Correction (2026-12-20):** the earlier revision of this page treated
> `dsp_BLLK` as a flat 16-bit image at raw file offsets. That sweep included the
> 32-byte record headers and anchored the 16-byte line reversal at file offset 0
> instead of each type-1 segment start, so its addresses, instruction texts and
> counts were wrong. It is superseded by the record-aware results below; the old
> flat-file figures are kept only in the local evidence directories for audit.
> The old flat-file numbers for `g3-1400-live` (45,889 recognized entries, 66,924
> unknown cells, 1,972 calls, 353 primary targets) are replaced by **21,857
> recognized entries, 53,355 unknown cells, 1,975 calls and 361 in-code primary
> targets**. The record-aware loader segment at `0x73340000` also corroborates the
> SDK cold-boot loader address.

Local raw outputs (listings, calls, functions, primary and width analyses) and
reproduction scripts are preserved outside the repository at
`/home/lenny/.opendji-safe/g3-dsp-2026-12-20/` (`record-analysis/`,
`record-primary/`, `analyze_g3_dsp_records.py`,
`analyze_g3_dsp_records_primary.py`, `record_unknown_runs.py`). Legacy flat-file
outputs remain under the earlier subdirectories for provenance.

## 1. Container format and record-aware method

Each plaintext G3 `dsp_BLLK.bin` is a deterministic DJI CEVA record container:
every non-terminal record has a 32-byte little-endian header — `type`, `size`,
`address` and five zero reserved words — followed by `size` payload bytes; a
type-0 terminator record at EOF closes the file. Both the local parser and the
external FreeFPV `tools/ceva_record_container.py` accept all ten images with no
trailing bytes and zero reserved words.

- **Type-1 records are program memory.** Contiguous type-1 records are coalesced
  by logical address. Every variant has two type-1 segments: the **main** segment
  at `0x00000000` and a **loader** segment at `0x73340000` (1,312 bytes, one
  record) whose bytes are identical in all ten variants (SHA-256
  `35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3`).
  For `g3-1400-live` the main segment is 178,560 bytes (`0x0`–`0x2B980`, 44
  records); the reset path calls into the loader at `0x733403C2`.
- **Type-2 records are data space.** They are not decoded as instructions. For
  `g3-1400-live` there are 20 type-2 records in five coalesced segments
  (73,056 bytes total): `0x00000000` (4,096 B, 1 record), `0x00002400`
  (12,480 B, 4), `0x00015200` (29,856 B, 8), `0x0007F000` (4,096 B, 1) and
  `0x733EF000` (22,528 B, 6). The larger ~358–359 KiB variants carry 48–49
  type-2 records (193,344–193,376 B) in six segments.
- **Decoding:** each coalesced type-1 segment payload is unpacked as 16-bit
  little-endian memory-order cells, line-reversed per 16-byte line relative to
  the segment start, and passed to
  `cevax.disassemble(cells, base=segment_address, show_nops=True)`. Unknown SDK
  encodings are printed as `.cells`; zero words decode as the valid
  `SC.adds r0,#0,#0` instruction and are reported separately as zero-decoded.

## 2. Per-variant summary

Machine-readable tables: [`data/g3-dsp-variants.csv`](data/g3-dsp-variants.csv)
(record layout, code coverage, control flow, loader) and
[`data/g3-dsp-primary-summary.csv`](data/g3-dsp-primary-summary.csv)
(primary-function and traversal metrics).

### 2.1 Record container and code coverage

| Variant | Size (B) | Records (T1/T2) | Type-1 B (main+loader) | Type-2 B / segs | Code cells | Linear entries | Recognized | Unknown `.cells` | `nop` | Zero cells |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `g3-1400-live` | 255,040 | 66 (45/20) | 179,872 (178,560+1,312) | 73,056 / 5 | 89,936 | 75,212 | 21,857 | 53,355 | 6,350 | 3,189 |
| `zv902-base` | 357,824 | 90 (41/48) | 161,600 (160,288+1,312) | 193,344 / 6 | 80,800 | 67,427 | 19,393 | 48,034 | 4,846 | 2,966 |
| `zv902-wa020` | 254,368 | 66 (45/20) | 179,168 (177,856+1,312) | 73,088 / 5 | 89,584 | 74,937 | 21,769 | 53,168 | 6,324 | 3,158 |
| `zv902-wa140` | 358,176 | 90 (41/48) | 161,952 (160,640+1,312) | 193,344 / 6 | 80,976 | 67,571 | 19,421 | 48,150 | 4,851 | 2,963 |
| `zv902-wa233` | 358,176 | 90 (41/48) | 161,952 (160,640+1,312) | 193,344 / 6 | 80,976 | 67,571 | 19,421 | 48,150 | 4,851 | 2,963 |
| `zv902-wa520` | 357,824 | 90 (41/48) | 161,600 (160,288+1,312) | 193,344 / 6 | 80,800 | 67,427 | 19,393 | 48,034 | 4,846 | 2,966 |
| `zv902-wa521` | 359,008 | 91 (41/49) | 162,720 (161,408+1,312) | 193,376 / 6 | 81,360 | 67,935 | 19,471 | 48,464 | 4,852 | 2,980 |
| `zv902-wa530` | 255,168 | 66 (45/20) | 180,000 (178,688+1,312) | 73,056 / 5 | 90,000 | 75,256 | 21,872 | 53,384 | 6,354 | 3,186 |
| `zv902-wm1695` | 359,040 | 91 (41/49) | 162,752 (161,440+1,312) | 193,376 / 6 | 81,376 | 67,940 | 19,480 | 48,460 | 4,855 | 2,982 |
| `zv902-za530_lite` | 255,040 | 66 (45/20) | 179,872 (178,560+1,312) | 73,056 / 5 | 89,936 | 75,212 | 21,857 | 53,355 | 6,350 | 3,189 |

Every image has 15 vector-table `SQ.brr` stubs (identical addresses/targets, see
§2.4) and the same loader decoded metrics: 442 entries, 291 recognized, 151
unknown `.cells`, 10 calls, 21 branches and 8 returns. Two size classes remain
obvious:

- **~254–255 KiB images** (`g3-1400-live`, `wa020`, `wa530`, `za530_lite`):
  177,856–178,688 B of main code, ~89.6–90.0k code cells, ~21.8–21.9k
  recognized entries, ~1.96–1.98k calls and 360–361 in-code primary targets.
- **~358–359 KiB images** (`base`, `wa140`, `wa233`, `wa520`, `wa521`,
  `wm1695`): 160,288–161,440 B of main code, ~80.8–81.4k code cells, ~19.4–19.5k
  recognized entries, ~1.86–1.88k calls and 343 in-code primary targets, plus a
  much larger type-2 data space (193,344–193,376 B across six segments).

### 2.2 Control transfer, function targets and loader (`g3-1400-live`)

- Code segments: 89,936 cells; 75,212 linear entries; 21,857 recognized entries
  consuming 36,581 cells; 53,355 unknown `.cells`; 6,350 `nop`; 3,189 raw zero
  cells; 859 zero-decoded entries (`SC.adds r0,#0x0,r0`).
- Control flow: **1,975 calls** (`1,962 call_abs` + `13 call_rel`), **1,728
  branches** (`1,688 br_rel` + `40 br_abs`), **113 loops** (`SQ.bkrep`), **323
  returns**, and **673 stack push/pop** instructions.
- Call targets: **346 unique in-code call targets**; 1,841 in-code call refs and
  **134 call refs outside the type-1 code segments** (27 unique out-of-image
  targets). Out-of-image targets are treated as decode artifacts, not real
  external calls.
- Function-target table: 1,746 targets total — **361 in-code primary
  call/vector candidates**, **1,329 in-code branch-only targets**, and **56
  out-of-code targets** (27 with call/vector refs, 29 with other refs). Before
  in-code filtering, 388 targets have call/vector refs (361 in-code + 27
  out-of-image).
- Vector table: 15 `SQ.brr` stubs in `0x0`–`0x2FF` (15 in every variant):
  `0x00→0x2D0`, `0x20→0x20` (self), `0x40→0x5E4`, `0x60→0x5E8`, `0x80→0x6484`,
  `0xC0→0xC0` (self), `0x100→0x100` (self), `0x140→0x68A6`, `0x180→0x68AA`,
  `0x1C0→0x1C0` (self), `0x200→0x5EC`, `0x240→0x618`, `0x280→0x644`,
  `0x2C0→0x2C0` (self) and `0x2E4→0x322,?prg0` (predicated). The reset target
  `0x2D0` starts with unknown `.cells` (`F9CC FCA3 8731 8146`), then `nop`,
  `.cells C9D4 C420 3943`, `nop`, and the predicated branch at `0x2E4` to `0x322`;
  the bootstrap at `0x30A`/`0x312` calls `0x486E`, the loader at `0x733403C2`,
  and `0x4684`.
- Loader segment (`0x73340000`, 1,312 B): 442 entries, 291 recognized, 151
  unknown `.cells`, 10 calls, 21 branches, 8 returns; identical SHA-256 across
  all ten images.

### 2.3 Superseded flat sweep versus record-aware (`g3-1400-live`)

| Metric | Superseded flat-file sweep | Record-aware |
|---|---:|---:|
| Container parse | none (raw file offsets) | 66 records (45 type-1 / 20 type-2 + terminator) |
| Program address space | raw file offsets incl. 32-byte headers | 2 type-1 segments: `0x0` (178,560 B) + `0x73340000` (1,312 B) |
| Code cells | 127,520 (whole file) | 89,936 (type-1 only) |
| Recognized entries | 45,889 | 21,857 |
| Unknown `.cells` | 66,924 | 53,355 |
| Calls | 1,972 | 1,975 |
| In-code primary candidates | 353 | 361 |
| Top hub `0x2824E` entry decode | `.cells 8452` | `.cells F802` |
| Reset/vector layout | `0x20→0x2F0` (shifted by header) | `0x00→0x2D0`, `0x20→0x20`, ... |

The hub decode texts changed because the old sweep was misaligned by the 32-byte
record header and per-record payload boundaries; the call-ref counts of the top
hubs remain nearly identical (`0x2824E` 181, `0xAD36` 162, `0xAD4A` 161, `0x1CB8`
149, `0x1BA6` 145), confirming they are real control-flow targets.

## 3. Primary-function classification and boundary analysis (record-aware)

Follow-up pass over the ten type-1 code segments: every in-code primary candidate
was decoded independently at its exact logical cell with
`cevax.decode(logical_cells, addr // 2, addr)`, then a targeted CFG traversal from
the entry followed fallthrough, call fallthrough, predicated branch targets +
fallthrough, unconditional branch targets and loop targets. Calls are recorded as
edges without descending into callees; unknown `.cells` stop the path. Two
traversal variants are reported:

- **`wv` (width-verified only, no resync):** unknown 16-bit non-control leads
  (`bits15:14=00/01`, excluding `0x3Dxx` and SQ-unit `0x3xxx`) are consumed as
  1-cell opaque instructions, and unknown 32-bit non-control leads
  (`0x8000`–`0xBFFF`, excluding SQ-unit `0x9xxx`) as 2-cell opaque instructions;
  control/SQ/wide-ambiguous unknowns remain barriers.
- **`wr` (width-aware + resync):** the same width rule, plus at an unresolved
  barrier an optimistic 1–4-cell resync to the next recognized linear entry start;
  this is an upper bound, not verified decoding.

### Per-variant primary-function summary

File: [`data/g3-dsp-primary-summary.csv`](data/g3-dsp-primary-summary.csv).
Columns: primary = in-code primary entries (call/vector, excluding out-of-image
targets); vector = self-branch vector stubs; lin rec/unk = linear-decoded entry
recognized / unknown; mid = mid-linear entries; targeted rec/unk = exact-cell
targeted decode; b14 = bit-14 fallback resolved / still undecodable; `wv` and
`wr` body counts are complete / partial-barrier / entry-undecodable / other;
`insns/opaque/cells` are sums; `steps/skipped` are resync work.

| Variant | Primary | Vector | Lin rec | Lin unk | Mid | Targeted rec/unk | b14 res/und | `wv` body C/P/U/O | `wv` insns/opq/cells | `wr` body C/P/U/O | `wr` insns/opq | `wr` steps/skipped |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `g3-1400-live` | 361 | 5 | 253 | 103 | 0 | 258 / 103 | 10 / 93 | 19/263/74/5 | 1,218 / 533 / 962 | 83/265/8/5 | 4,947 / 1,838 | 933 / 1,867 |
| `zv902-base` | 343 | 5 | 237 | 101 | 0 | 242 / 101 | 10 / 91 | 20/247/71/5 | 1,116 / 464 / 837 | 81/250/7/5 | 4,715 / 1,677 | 907 / 1,797 |
| `zv902-wa020` | 360 | 5 | 253 | 101 | 1 | 258 / 102 | 10 / 92 | 19/263/73/5 | 1,219 / 534 / 963 | 84/264/7/5 | 4,956 / 1,841 | 938 / 1,879 |
| `zv902-wa140` | 343 | 5 | 238 | 100 | 0 | 243 / 100 | 10 / 90 | 21/246/71/5 | 1,119 / 463 / 835 | 82/248/8/5 | 4,707 / 1,675 | 898 / 1,772 |
| `zv902-wa233` | 343 | 5 | 238 | 100 | 0 | 243 / 100 | 10 / 90 | 21/246/71/5 | 1,119 / 463 / 835 | 82/248/8/5 | 4,707 / 1,675 | 898 / 1,772 |
| `zv902-wa520` | 343 | 5 | 237 | 101 | 0 | 242 / 101 | 10 / 91 | 20/247/71/5 | 1,116 / 464 / 837 | 81/250/7/5 | 4,715 / 1,677 | 907 / 1,797 |
| `zv902-wa521` | 343 | 5 | 238 | 100 | 0 | 243 / 100 | 10 / 90 | 19/247/72/5 | 1,115 / 459 / 828 | 81/249/8/5 | 4,692 / 1,670 | 900 / 1,774 |
| `zv902-wa530` | 361 | 5 | 252 | 104 | 0 | 257 / 104 | 10 / 94 | 20/263/73/5 | 1,229 / 537 / 966 | 85/264/7/5 | 5,007 / 1,856 | 954 / 1,911 |
| `zv902-wm1695` | 343 | 5 | 238 | 99 | 1 | 244 / 99 | 10 / 89 | 20/247/71/5 | 1,115 / 459 / 828 | 81/249/8/5 | 4,691 / 1,675 | 897 / 1,765 |
| `zv902-za530_lite` | 361 | 5 | 253 | 103 | 0 | 258 / 103 | 10 / 93 | 19/263/74/5 | 1,218 / 533 / 962 | 83/265/8/5 | 4,947 / 1,838 | 933 / 1,867 |

### `g3-1400-live` classification detail

The 361 in-code primary targets (352 in the main segment plus 9 in the loader
segment; all ten variants include 9 loader primaries, 90/3,501 aggregate) split
into:

- **253 linear-recognized entries** whose linear first mnemonic is not `.cells`;
- **103 linear-unknown entries** whose linear first mnemonic is `.cells`;
- **5 self-branch vector stubs** (`0x20`, `0xC0`, `0x100`, `0x1C0`, `0x2C0`);
- **0 mid-linear entries** in this record-aware alignment (all primary targets land
  on linear decodes; the earlier flat sweep's 67 mid-linear entries were an
  artifact of header-shifted decoding).

(Only `zv902-wa020` and `zv902-wm1695` have one mid-linear primary each, 2/3,501
aggregate; both are counted in the table above.) Loader primaries are traversed
within the loader segment's own address range; their 9 bodies per variant are no
longer collapsed into the "other" bucket.

Targeted decoding recognizes **258 / 361** primary entries and leaves **103**
undecodable `.cells`. The bit-14 parallel-mask fallback (`cell & ~0x4000` retried
when the cell is unknown) resolves **10** primary entries: `0x2F00`
(`4001→|| SC.adds r1,#0x0,r0`), `0x5418`/`0x549A`/`0x5838`/`0x5944`/`0x5982`/
`0x59A8`/`0xDE06` (`F390→|| SC.adds …`), `0x1D520` (`4400→|| SC.adds r0,#0x4,r0`)
and `0x20FD8` (`4401→|| SC.adds r1,#0x4,r0`), leaving **93** entries undecodable at
the first cell.

Call graph: **1,975 call edges** total — **1,841 in-code call refs** (all target
primary entries; 346 unique targets: 337 main + 9 loader) and **134 out-of-code
call refs** (27 unique out-of-image targets). The in-code calls split by segment
as main→main 1,829, main→loader 2, loader→loader 9, loader→main 1. **988 / 1,841**
in-code call refs (53.7%) target the 103 entries whose first cell is still
undecodable. **346 / 361** primary entries have call in-degree > 0; the 15
zero-in-degree entries are the 5 self-branch vector stubs, the reset target
`0x2D0` and 9 vector-table targets (`0x322`, `0x5E4`, `0x5E8`, `0x5EC`, `0x618`,
`0x644`, `0x6484`, `0x68A6`, `0x68AA`) that are reached only through the vector
table rather than by direct call.

Top in-code call/vector targets for `g3-1400-live` (full per-variant tables in
local `record-analysis/<variant>/dsp_bllk_record_calls.csv` and
`record-primary/<variant>/dsp_bllk_record_primary.csv`):

| Target | Call refs | Linear entry | Targeted decode | `wv` body (status / insns / opaque / barriers) | `wr` body (status / insns / opaque / steps / skipped / barriers / calls / returns) |
|---|---:|---|---|---|---|
| `0x2824E` | 181 | `.cells F802` | `.cells F802` | entry_undecodable / 0 / 0 / 1 | complete / 5 / 3 / 3 / 6 / 0 / 0 / 1 |
| `0xAD36` | 162 | `.cells 5C94` | `.cells 5C94` | partial / 1 / 2 / 1 | partial / 8 / 2 / 3 / 6 / 1 / 0 / 0 |
| `0xAD4A` | 161 | `.cells 3CF0` | `.cells 3CF0` | entry_undecodable / 0 / 0 / 1 | partial / 4 / 0 / 1 / 2 / 1 / 0 / 0 |
| `0x1CB8` | 149 | `nop` | `nop` | partial / 1 / 0 / 1 | partial / 13 / 6 / 8 / 16 / 1 / 0 / 0 |
| `0x1BA6` | 145 | `.cells 89D4` | `.cells 89D4` | partial / 2 / 1 / 1 | partial / 4 / 2 / 1 / 2 / 1 / 0 / 0 |
| `0x71AA` | 57 | `LS0.push lr` | `LS0.push lr` | partial / 4 / 4 / 1 | partial / 35 / 15 / 7 / 15 / 2 / 2 / 1 |
| `0x11CB0` | 46 | `nop` | `nop` | partial / 2 / 0 / 1 | partial / 2 / 0 / 0 / 0 / 1 / 0 / 0 |
| `0x12230` | 41 | `.cells 8DCB` | `.cells 8DCB` | partial / 1 / 1 / 1 | partial / 1 / 1 / 0 / 0 / 1 / 0 / 0 |
| `0x57E` | 33 | `LS0.push lr` | `LS0.push lr` | partial / 6 / 2 / 1 | partial / 6 / 2 / 0 / 0 / 1 / 0 / 0 |
| `0x11F30` | 25 | `nop` | `nop` | partial / 1 / 0 / 1 | partial / 1 / 0 / 0 / 0 / 1 / 0 / 0 |

For comparison, the old flat-file sweep reported different hub entry texts
(`0x2824E` `.cells 8452`, `0xAD36` `.cells D1FF`, `0xAD4A` mid-linear) and
optimistic resync bodies up to 20 instructions; the record-aware `wr` traversal
still recovers substantial bodies (`0x71AA` 35 insns, `0x1CB8` 13, `0xAD36` 8)
while `0x2824E` reaches only 5 recognized instructions with 5 opaque cells.

### Cross-variant primary-target comparison

File: [`data/g3-dsp-primary-overlap.csv`](data/g3-dsp-primary-overlap.csv).
Three variant pairs have **identical in-code primary-candidate address sets** and
their images differ by exactly one byte in a type-2 payload:

- `g3-1400-live` = `zv902-za530_lite` (361/361; file byte `0x3059C`, `0xBC` vs
  `0xBA`, type-2 data address `0x54BC`);
- `zv902-base` = `zv902-wa520` (343/343; file byte `0x2BCDC`, `0x89` vs `0xCA`,
  type-2 data address `0x53FC`);
- `zv902-wa140` = `zv902-wa233` (343/343; file byte `0x2BE3C`, `0x8F` vs `0x86`,
  type-2 data address `0x53FC`).

`zv902-wa521` and `zv902-wm1695` share 275/411 primary addresses (Jaccard
0.6691); all other cross-group pairs share 0.2367–0.4473. Every variant has the
same 15 vector-table stubs and the same 5 self-branch stubs.

Per-function rows for all ten variants (3,501 rows) are in
[`data/g3-dsp-primary-functions.csv.gz`](data/g3-dsp-primary-functions.csv.gz);
local per-variant analysis and call-graph files are under
`/home/lenny/.opendji-safe/g3-dsp-2026-12-20/record-analysis/` and
`record-primary/`.

## 4. Unknown-cell patterns, width-rule validation and boundary traversal (record-aware)

### Repeated unknown `.cells` patterns

Across the ten type-1 code segments there are **11,196 distinct aggregated
linear-sweep unknown-run patterns**. Per variant there are 10,733–11,988 unknown
runs (3,056–3,217 length-1 runs, 7,677–8,771 runs of length ≥2, maximum run
length 179 cells); the unknown-run cell totals equal the code unknown-cell counts
in §2 (53,355 for `g3-1400-live`). The top 150 aggregated patterns are in
[`data/g3-dsp-unknown-runs.csv`](data/g3-dsp-unknown-runs.csv): 28,162
occurrences, of which 56 patterns / 9,636 occurrences are verified 2-cell, 39 /
6,110 verified 1-cell, 37 / 6,570 unresolved wide and 18 / 5,846 unresolved
control; **15,746 / 28,162 (55.9%)** of the top-150 occurrences have a verified
width of 1 or 2. Top motifs (occurrences summed over all ten variants; `1400`
count in parentheses):

| Pattern | Total | Variants | `g3-1400-live` | Verified width | Context / external X1622 hint |
|---|---:|---:|---:|---:|---|
| `F800` | 2,551 | 10 | 267 | **4 cells** | `F8xx`/`F9xx` 4-cell prefix family; **not** packet-control (X1622 label retired) |
| `8737 E01E` | 1,551 | 10 | 161 | **2 cells** | epilogue-like; immediately before `LS0.pop lr` / `SQ.ret`; X1622 `LS0.ld{b,u} (r0)+#0x18,s0l` |
| `3C81` | 1,074 | 10 | 107 | **1 cell** | strongly supported `SQ.modlci lci0-1` (loop setup context + X1622 exact hint) |
| `CFEA` | 797 | 10 | 80 | unresolved | bits 15:14 = `11`; bit-14-set sibling of `8FEA`; relation/mnemonic open |
| `873A 49E6` | 796 | 10 | 79 | **2 cells** | prologue-like; right after `LS0.push lr`; X1622 `LS0.ld{b} (r0)+#-0x16,modu2h` |
| `8FEA` | 770 | 10 | 76 | **2 cells** | operand model validated (sub-op/accumulator/immediate); X1622 `A.L` family hint |
| `C728` / `C72C` | 737 / 585 | 10 | 71 / 62 | unresolved | bits 15:14 = `11`; X1622 `undef 0x8728…` / `undef 0x872C…` |
| `3D09 C9D2` | 584 | 10 | 60 | **header (1) + 4-cell body** | `0x3Dxx` packet header `B=4` for low6=9; `C9D2 …` is body, not a 2-cell instruction |
| `3BFE` / `3BFC` | 550 / 523 | 10 | 55 / 50 | extension-only | 0 parsed starts for `3BFE` (and near-0 for `3BFC`); extensions of wide instructions, not standalone |
| `3820` | 450 | 10 | 45 | extension-only | 0 parsed starts in `1400`; extension cell of a wide instruction |
| `B3C8` | 434 | 10 | 47 | **2 cells** | candidate register/class fields; X1622 `LS1.st{b}` hint only |
| `8DFA` | 430 | 10 | 43 | **2 cells** | X1622 `undef 0x8DFA0300` |
| `89D6` | 428 | 10 | 43 | **2 cells** | X1622 `A.M0.cmp{dw,u,eq} a0,#0x0,pra0` |
| `3D0A` / `3D08` | 410 / 312 | 10 | 41 / 31 | **header + body** | `0x3D0A` low6=0x0A -> `B=6`; `0x3D08` -> `B=2`; headers land on next parsed start |

Record-aware counting shifts the occurrence counts and example addresses
relative to the superseded flat sweep (`F800` 2,575→2,551, `8737 E01E`
1,547→1,551, `CFEA` 802→797; example address `0x7EC`→`0x7CC` and
`0x494`→`0x474`). Two old top-150 patterns drop out (`1000` and `4000`, which
never form standalone unknown runs in the record-aware decode) and are replaced
by `CDDE` and `CDFA` (50 occurrences each). All top-150 examples resolve to
`g3-1400-live` logical addresses, except loader pattern `8DC2 2708` at
`0x733400D8` (the same loader is present in every variant). These linear-sweep
runs mix genuine 1/2-cell motifs, `0x3Dxx` packet headers plus body cells, and
extension cells of wide instructions; they are not all standalone instructions.
See [`g3-motif-encodings.md`](g3-motif-encodings.md) for the boundary-parsed
reclassification (solved `0x3Dxx` formula, extended `F4xx`–`FBxx`, validated
`8FEA` operands and extension-only cells); the linear-run table in
`data/g3-dsp-unknown-runs.csv` is annotated accordingly.

### Bit-14 parallel-mask fallback

The record-aware bit-14 retry (clear bit 14 on an otherwise unknown cell and
decode as `|| …`) resolves **10 / 361** in-code primary entries in
`g3-1400-live` (93 remain undecodable; 10 in every variant, 100 / 3,501
aggregate) and the resolved entries are listed in §3. It is still a candidate
decode, not proof of a G3 `||` packet bit, and is reported separately from the
SDK baseline.

### Width-rule validation

Across all ten G3 type-1 code segments, every instruction recognized by the
device-tested SDK forms obeys the lead-width rule with **zero violations**:

| Lead bits / range | Decoded entries (10 variants) | SDK width | Violations |
|---|---:|---:|---:|
| bits 15:14 = `00` or `01` (`0x0000`–`0x7FFF`) | 145,386 | 1 cell (16-bit) | 0 |
| bits 15:14 = `10` (`0x8000`–`0xBFFF`) | 14,050 | 2 cells (32-bit) | 0 |
| bits 15:14 = `11` (`0xC000`–`0xFFFF`) | 44,498 (3,822 2-cell + 644 3-cell + 40,032 4-cell) | ambiguous | n/a |

The 145,386 + 14,050 + 44,498 counts sum to 203,934 recognized linear entries
across the ten type-1 code segments. For `g3-1400-live` alone the validated counts
are **15,688 one-cell** and **1,473 two-cell** SDK-decoded entries (plus 4,696
unconstrained `11`-lead entries), 0 violations (old flat-file counts 16,327/1,475
were computed over raw file offsets). The rule matches the XC4500 endpoint-closure
proof in the external FreeFPV research (`bit15=1` → 2-cell walk between clean
returns), but the local validation is against the G3 SDK forms.

The boundary-parsed follow-up in [`g3-motif-encodings.md`](g3-motif-encodings.md)
resolves what the lead-width table leaves ambiguous: `0x3Dxx` is a packet header
with `B = 2*(low6&7)+((low6>>3)&7)+1` body cells (`low6 = header & 0x3F`, total
bytes `2*(B+1)`), verified on 15,469/15,469 starts; `F4xx`–`FBxx` is **not**
packet-control in G3 (`F8xx`/`F9xx` are 4-cell prefix instructions; `F5xx`/`F6xx`/
`F7xx`/`FBxx` ordinary 2/3-cell instructions); `8FEA` has a validated second-cell
operand layout (`bits13:12` sub-op, `bits11:8` accumulator, immediate from
`bits15:14`+`bits7:0`) and `CFEA` is its bit-14-set sibling. `8737 E01E`, `873A
49E6/69E6` remain verified 2-cell; `3C81` is 1-cell (`SQ.modlci lci0-1` strongly
supported); `4C0B` is never an instruction start (operand/extension only);
`3BFE`/`3BFC`/`3800`/`3801`/`3820` etc. are extension-only cells, not standalone
instructions. External X1622 TRACE32 table hints are recorded only as external
family evidence: the same word can decode differently on G3 and X1622 (e.g.
`0x5C10` is `LS0.pop lr` in the G3 SDK but `LS0.modr (r1)+#0x0` in X1622;
`0x0515` is `SC.adds r5,#0x5,r1` in the G3 SDK vs `SC.cmps{eq} r5,#-0x6,prg0` in
X1622), so they are not adopted as G3 mnemonics.

### Width-aware CFG traversal

For `g3-1400-live`, the verified-width traversal (`wv`) yields **19 complete /
263 partial / 74 entry-undecodable / 5 other** bodies with **1,218 recognized
instructions** and **533 opaque unknown instructions** (962 cells) consumed using
verified widths. Adding optimistic resync for remaining control/SQ/wide-ambiguous
cells (`wr`) yields **83 complete / 265 partial / 8 entry-undecodable / 5 other**
bodies (the 5 other are the 5 vector self-branch loops; all 9 loader primaries are
traversed within the loader segment's own range), **4,947 recognized
instructions**, **1,838 opaque instructions** (3,225 cells), **933 resync steps /
1,867 skipped cells**, 564 calls and 126 returns. All ten variants follow the same
pattern (see table in §3). `wr` is an optimistic upper bound; skipped cells may be
multi-cell instructions or data, so complete/partial body counts are not proof of
exact function boundaries.

## 5. Limits and next static steps

- This is disassembly/segmentation, targeted-entry analysis, verified-width
  opaque traversal and resync, not C decompilation or execution. The record-aware
  SDK baseline has **103 / 361** `g3-1400-live` in-code primary entries
  undecodable at the first cell (93 with bit-14 fallback); width-aware traversal
  lowers this to 74 (8 with optimistic resync), but treats verified-width unknown
  instructions as opaque non-control instructions, which is an assumption, not a
  decoded mnemonic.
- `bits15:14=11` unknown leads (`0xC000`–`0xFFFF`) remain width-ambiguous
  (44,498 SDK-decoded entries use 2/3/4-cell forms in SDK forms, unconstrained by
  the two-bit lead rule); boundary parsing in
  [`g3-motif-encodings.md`](g3-motif-encodings.md) resolves `0x3Dxx` as a packet
  header+body grammar (15,469/15,469 verified) and retires the `F4xx`–`FBxx`
  packet-control label (`F8xx`/`F9xx` 4-cell prefixes; `F5xx`/`F6xx`/`F7xx`/`FBxx`
  ordinary 2/3-cell instructions), but top2=11 widths remain partly heuristic and
  extension cells must be absorbed into owners. The X1622 public hints are
  external and cannot replace G3 validation.
- Zero-filled cells decode as the valid `SC.adds r0,#0,#0` instruction and are
  traversed like any other instruction; e.g. the reset entry `0x2D0` `wr` body
  counts 134 recognized instructions including 85 zero-decoded ones, and the
  loader entry `0x73340000` `wr` body is 144 instructions (85 zero-decoded).
  Those counts are upper bounds that include padding/data decoded as code.
  Traversal is segment-aware:
  all 9 loader primaries per variant are traversed within the loader segment;
  `other=5` in every variant is the 5 self-branch vector loops. The record-aware
  bit-14 fallback resolves 100 / 3,501 primary entries aggregate (10 per variant).
- Next static steps: refine the top2=11 boundary-width rule using extension cells
  and absorb extension cells into owner instructions; recover `B3C8` low-byte
  fields and the `8737`/`873A` offset/direction fields; keep `3C81`/`8FEA` as
  externally hinted/structurally supported decodings pending a hardware or
  simulator probe; map vector/entry stubs to API symbols; then attempt an
  offline load/entry model for the SDK's `0x73340000` cold-boot loader (now
  confirmed as the container's type-1 loader segment). The 1600 new-payload
  boundary-v2/primary-v2 extension is reported in
  [`g3-dsp-boundary-v2.md`](g3-dsp-boundary-v2.md) §4; the N3 record-aware
  recount is closed in [`n3-live-verification.md`](n3-live-verification.md) §4.

## 6. Historical G3 `dsp_BLLK` containers in `ddd-*` (2026-12-20)

A sweep of all `dsp.*_BLLK.bin` / `dsp_BLLK.bin` files under the decrypted
archive (`ddd-*`, `g3-1400-live`, `zv902-*`; 17 populated directories) found
**56 files / 21 unique SHA-256 plaintexts**. All 56 parse strictly as DJI CEVA
record containers, all 21 plaintexts match the `plain_cksum` in their original
`IM*H` header and word-sum, and all share the identical 1,312-byte loader
segment at `0x73340000` (SHA-256 `35eb2ce4…1b6bf3`). The 21 unique images are:

- **10 covered G3 variants** (the ten primary images analyzed in §§1–5);
- **9 additional G3-layout historical images** from `ddd-0029`/`0200`/`0300`/
  `1000`/`1300`;
- **2 N3-layout historical images** (`b93d31aa…` and `d915d3c2…`, 244,800 B,
  64 records, main 168,160 B) that differ from the N3 live plaintext `b1b0892e…`
  by one byte at `0x2DD9C`; they are excluded from G3 metrics. Thus the
  "11 additional historical" images are **9 G3 + 2 N3-layout**, not 11 G3.

Every one of the 9 historical G3 images has **byte-identical main type-1 code
and loader** to one or more covered variants and differs from it by **exactly
one byte in a type-2 data payload** (low byte of a 32-bit word); its primary
target set is identical (Jaccard 1.0000) and its decoded metrics exactly match
its covered code twin(s). They therefore add no new code targets or unknown-code
patterns—only single-byte type-2 data differences:

| Historical G3 variant | Covered main-code twin(s) | Full diff | Diff file / logical type-2 addr | Historical byte vs covered |
|---|---|---:|---|---|
| `ddd-0029-0d7af21c` | `zv902-wa140`, `zv902-wa233` | 1 B | `0x2BE3C` / `0x53FC` | `0x88` vs `0x8F`, `0x86` |
| `ddd-0029-1d1d54c8` | `zv902-wa140`, `zv902-wa233` | 1 B | `0x2BE3C` / `0x53FC` | `0x81` vs `0x8F`, `0x86` |
| `ddd-0029-a2669fd4` | `zv902-base`, `zv902-wa520` | 1 B | `0x2BCDC` / `0x53FC` | `0x8B` vs `0x89`, `0xCA` |
| `ddd-0200-af1fa124` | `zv902-base`, `zv902-wa520` | 1 B | `0x2BCDC` / `0x53FC` | `0xA3` vs `0x89`, `0xCA` |
| `ddd-0300-ff369dfe` | `zv902-wm1695` | 1 B | `0x2C19C` / `0x541C` | `0xDA` vs `0xE2` |
| `ddd-0300-c9a3bb4d` | `zv902-wa521` | 1 B | `0x2C17C` / `0x541C` | `0x76` vs `0x77` |
| `ddd-0300-4f2c97fe` | `zv902-wa521` | 1 B | `0x2C17C` / `0x541C` | `0x48` vs `0x77` |
| `ddd-1000-66d7afe8` | `zv902-wa020` | 1 B | `0x302CC` / `0x54AC` | `0x47` vs `0x3D` |
| `ddd-1300-16177832` | `g3-1400-live`, `zv902-za530_lite` | 1 B | `0x3059C` / `0x54BC` | `0x66` vs `0xBC`, `0xBA` |

Per-variant rows for the 9 historical G3 images are in
[`data/g3-dsp-historical-summary.csv`](data/g3-dsp-historical-summary.csv) and
the relationship/diff map in
[`data/g3-dsp-historical-variants.csv`](data/g3-dsp-historical-variants.csv).
Aggregate over the 9 images: 3,122 in-code primary targets (2,216 targeted
recognized / 906 unknown), lead-width rule 127,821 one-cell / 12,457 two-cell /
0 violations, `wv` 10,252 decoded instructions (4,298 opaque), `wr` 42,822
decoded instructions (15,398 opaque; 8,178 resync steps / 16,197 skipped cells,
heuristic), 11,076 distinct unknown-run patterns (top-150 occurrences 55.86%
verified width 1/2). Scripts and full per-variant outputs are preserved at
`/home/lenny/.opendji-safe/g3-dsp-2026-12-20/historical/`.

## 7. G3 `01.00.16.00` radio additions (2026-12-20)

Offline decryption of the pulled G3 `01.00.16.00` Sparrow2 radio tree added
**three new G3 DSP `dsp_BLLK` record containers** (`universal`, `wa030`,
`wa530`), bringing the current-G3 covered set from 10 to **13** (plus the 9
historical G3-layout and 2 N3-layout containers from §6). All 11 unique 1600
DSP payloads parse completely as record containers; 8 are the existing
1400/live variants and 3 are new:

| Variant | Size (B) | SHA-256 | Records | t1/t2 recs | t1/t2 bytes | t1/t2 segs | Main | Loader | Code cells | Recognized | Unknown cells |
|---|---:|---|---:|---|---|---|---|---|---:|---:|---:|
| `universal` (1600) | 251,680 | `8d99e0f34c9b73ece0d9acc8e20936a1750542ec97ac876a39ac17b866675a8d` | 66 | 44/21 | 174,368/75,200 | 2/6 | `0x0` 173,056 B | `0x73340000` 1,312 B | 87,184 | 20,794 | 51,947 |
| `wa030` (1600) | 251,680 | `6ac04c653be94873f4457c80835dd385d9ab211206452fd281ea00a9df56c168` | 66 | 44/21 | 174,368/75,200 | 2/6 | `0x0` 173,056 B | `0x73340000` 1,312 B | 87,184 | 20,794 | 51,947 |
| `wa530` (1600) | 251,392 | `14475f0814585d3032fba5b7b4c930118693ab95981dcf99b97f2b8cc71284d2` | 66 | 44/21 | 174,112/75,168 | 2/6 | `0x0` 172,800 B | `0x73340000` 1,312 B | 87,056 | 20,762 | 51,860 |

The new 1600 66-record family differs from the existing 66-record family
(`g3-1400-live`: 45/20 records, 179,872/73,056 B, 2/5 segments): one record
moves from data to code and there is a sixth type-2 segment; main code is
~5.5 KiB smaller. `universal` and `wa030` have distinct SHA-256 but
byte-identical main code (`sha256 df620043…`) and loader; they differ by exactly
one byte in type-2 data at logical `0x549C` (`0x70` vs `0x88`, segment `0x2400`
offset 12,444). `wa530` has distinct main code (`eea1a361…`) and 128 fewer
type-1 bytes and slightly different control-flow counts (calls 2,021, branches
1,668, returns 320 vs 2,021/1,669/323 for universal/wa030).

**Loader correction:** the three new 1600 payloads carry a shared 1,312 B
loader at `0x73340000` with `sha256 e3335f60a530…` (10 bytes different from the
`35eb2ce4190d…` loader shared by the eight 1400-lineage 1600 payloads; same
decoded metrics: 442 entries / 291 recognized / 151 unknown; 10 calls / 21
branches / 8 returns). All keep the same 15 vector stubs.

Record-analysis fields for the new payloads (these include out-of-code primary
candidates): 392 (universal/wa030) or 391 (wa530) `primary_call_or_vector`
targets, 1,283/1,282 branch-only, 56 out-of-code, 257/255 entry-start decoded
with 107 unknown and 28/29 missing. In-code primary targets are 364 / 364 / 363
(5 vector stubs each); boundary-v2/primary-v2 metadata (heuristic upper bound,
see [`g3-dsp-boundary-v2.md`](g3-dsp-boundary-v2.md) §4) gives targeted
entry recognized 257/257/255, unknown 107/107/108, bit-14 resolved 11/11/11
(undecodable 96/96/97), width rule 14,736/14,736/14,707 one-cell +
1,408/1,408/1,408 two-cell (0 violations), and `wv == wr` complete 359/359/358
+ 5 self-branch `other` bodies each (17,242/17,242/17,278 decoded instructions;
28,973/28,973/29,126 opaque instructions). Full tables:
[`data/g3-dsp-1600-record-analysis.csv`](data/g3-dsp-1600-record-analysis.csv)
(with per-variant `main_code_sha256`/`loader_sha256`),
[`data/g3-dsp-1600-boundary-v2.csv`](data/g3-dsp-1600-boundary-v2.csv) and
[`data/g3-dsp-1600-primary-v2.csv`](data/g3-dsp-1600-primary-v2.csv). Per-variant
SDK exports remain under local
`/home/lenny/.opendji-safe/g3-1600-full/radio-analysis/dsp/`.

