# G3 CEVA-X DSP static segmentation and control-flow map (2026-12-20)

**Evidence:** STATIC (offline disassembly and line-classification of decrypted G3
`dsp_BLLK` images with the external CEVA-X SDK; no device access).
**SDK revision:** `E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm` commit `71dff17`.

This continues [`g3-verification.md`](g3-verification.md): it classifies every
16-byte program-memory line, separates the code region through the last
control-flow instruction, and extracts control-transfer/function-candidate maps
for the ten available G3 `dsp_BLLK` images (the live `1400`/`1600` image and nine
decrypted `zv902-*` variant images).

Method: `cevax.disassemble(cells, base=0, show_nops=True)` with 16-bit
little-endian memory-order cells and the 16-byte line-reversal rule. Line
classes are heuristic (`code`, `code_unknown`, `data`, `data_table`, `string`,
`sparse_data`, `zero_padding`, `nop_padding`, `header`, `vector_stub`,
`vector_padding`). Unknown `.cells` entries include data embedded in the code
span and unsupported encodings; they are not all undecodable instructions.
Local raw outputs (listings, line TSV, calls, function candidates, CFG summaries
and unknown-cell counts) are preserved outside the repository at
`/home/lenny/.opendji-safe/g3-dsp-2026-12-20/`.

## 1. Per-variant summary

Machine-readable table: [`data/g3-dsp-variants.csv`](data/g3-dsp-variants.csv).

| Variant | Size (B) | Cells | Recognized entries | Unknown cells | Code end | Code / code-unknown lines | Data/string/table lines | Calls | Primary function candidates |
|---|---:|---:|---:|---:|---|---:|---:|---:|---:|
| `g3-1400-live` | 255,040 | 127,520 | 45,889 | 66,924 | `0x2C440` | 8,600 / 2,626 | 2,047 | 1,972 | 353 |
| `zv902-base` | 357,824 | 178,912 | 104,042 | 61,511 | `0x27C60` | 7,857 / 2,224 | 2,021 | 1,860 | 336 |
| `zv902-wa020` | 254,368 | 127,184 | 45,819 | 66,730 | `0x2C180` | 8,577 / 2,606 | 2,047 | 1,957 | 354 |
| `zv902-wa140` | 358,176 | 179,088 | 104,075 | 61,620 | `0x27DC0` | 7,876 / 2,227 | 2,021 | 1,880 | 336 |
| `zv902-wa233` | 358,176 | 179,088 | 104,075 | 61,620 | `0x27DC0` | 7,876 / 2,227 | 2,021 | 1,880 | 336 |
| `zv902-wa520` | 357,824 | 178,912 | 104,042 | 61,511 | `0x27C60` | 7,857 / 2,224 | 2,021 | 1,860 | 336 |
| `zv902-wa521` | 359,008 | 179,504 | 104,151 | 61,933 | `0x2B220` | 8,002 / 2,255 | 1,918 | 1,880 | 338 |
| `zv902-wa530` | 255,168 | 127,584 | 45,903 | 66,940 | `0x2C4C0` | 8,613 / 2,622 | 2,047 | 1,976 | 355 |
| `zv902-wm1695` | 359,040 | 179,520 | 104,161 | 61,929 | `0x280E0` | 7,949 / 2,203 | 2,025 | 1,880 | 337 |
| `zv902-za530_lite` | 255,040 | 127,520 | 45,889 | 66,924 | `0x2C440` | 8,600 / 2,626 | 2,047 | 1,972 | 353 |

Two size classes are obvious:

- **~254–255 KiB images** (`g3-1400-live`, `wa020`, `wa530`, `za530_lite`):
  code ends around `0x2C180..0x2C4C0`, ~45.8–45.9k recognized entries,
  ~1.96–1.98k calls, 353–355 primary function targets.
- **~358–359 KiB images** (`base`, `wa140`, `wa233`, `wa520`, `wa521`,
  `wm1695`): code ends earlier around `0x27C60..0x2B220`, ~104.0–104.2k
  recognized entries, ~1.86–1.88k calls, 336–338 primary function targets,
  and a much larger zero/data region (85.8k zero cells vs ~25.3k).

For `g3-1400-live` (`255,040 B`, SHA-256
`7d2e69901d2ea85a7e6bfcfff617315cd75fb29d950b46d2159a30ed77adef61`):

- 127,520 cells; 112,813 decoded entries; 45,889 recognized entries;
  66,924 unknown `.cells`; 6,350 `nop`; 25,340 raw zero cells.
- Code region through `0x2C440` (181,312 B): 8,600 `code` lines (68,800 cells)
  and 2,626 `code_unknown` lines (21,008 cells); data/string/table lines 2,047;
  zero-padding lines 2,617; trailing zero bytes after last non-empty line
  (`0x3DC00`): 2,096.
- Unknown cells split: 53,455 in code/code-unknown lines, 13,469 in
  data/padding/header lines.
- Control flow in the code region: 1,972 calls, 1,841 branches/loops,
  323 returns, 673 stack push/pop; 339 unique in-code call targets,
  3,289 target refs landing at entry starts, 355 mid-linear-entry, 168
  out-of-image, and 1 target line in the data region (`0x39AB0`, 1 ref).
- Function candidates: 1,700 targets total: 353 primary call/vector candidates
  (286 at linear entry starts, 67 mid-entry), 1,346 branch-only targets,
  1 out-of-code target; confidence high 286, medium 67, low 1,346,
  spurious/data-target 1.

## 2. Control-flow observations

The top in-code call targets for `g3-1400-live` (full per-variant tables in the
local CFG outputs) are:

| Target | Call refs | Decode at target |
|---|---:|---|
| `0x2824E` | 181 | `.cells 8452` |
| `0xAD36` | 162 | `.cells D1FF` |
| `0xAD4A` | 161 | mid `M0.sub a5,a1,a5` |
| `0x1CB8` | 149 | `.cells 4C0B` |
| `0x1BA6` | 145 | `.cells DA00` |
| `0x71AA` | 57 | `.cells C990` |
| `0x11CB0` | 46 | `nop` |
| `0x12230` | 41 | `.cells 3801` |
| `0x57E` | 32 | `SC.mov a3,r3` |
| `0x11F30` | 25 | mid `\|\| SQ.brr{nt,ext,ds4} 0x12000,?prg0` |

Several high-ref targets land on `.cells` or mid-linear-entry positions:
linear decoding desynchronises around unknown-length encodings, so these
targets identify real control-flow destinations but cannot yet be expanded to
complete function bodies without a decoder with fuller instruction coverage.
Out-of-image call targets (e.g. `0x154541C8` with 88 refs in the `1400` image)
are treated as decode/unknown-encoding artifacts, not real external calls.

All ten variants pass 31/33 key checks: the 14 vector stubs (`0x20`→`0x2F0`,
IRQ `0x80`→`0x608`, self-branches at `0x40/0xE0/0x120/0x1E0/0x2E0`, etc.),
`0x2C0` zero slot, and the early entry sequence `0x304..0x342`. The same two
linear-decode landing checks fail in every variant: `0x64A4` falls inside the
entry at `0x64A0` and `0x68CA` inside `0x68C6`, an expected consequence of
unknown-length encodings in the linear sweep.

## 3. Primary-function classification and boundary analysis (2026-12-20)

Follow-up pass over the same ten segmented images: every primary candidate
(`candidate_class=call_or_vector`) was decoded independently at its exact
logical cell with `cevax.decode(logical_cells, addr // 2, addr)`, then a
targeted CFG traversal from the entry followed fallthrough, call fallthrough,
predicated branch targets + fallthrough, unconditional branch targets and loop
targets; calls were recorded as edges without descending into callees, and
`.cells` unknown cells stopped the path. Basic blocks are counted over decoded
instructions. Call-graph "owner windows" are a heuristic because unknown cells
prevent exact body boundaries: each call site is attributed to the nearest
preceding primary entry, and out-of-code calls are kept separate.

### Per-variant primary-function summary

File: [`data/g3-dsp-primary-summary.csv`](data/g3-dsp-primary-summary.csv)
(the same CSV also carries the bit-14 and resync columns described in §4).
`mid` shows targeted-decode-resolved / total mid-linear entries; `body`
shows complete / partial (unknown barrier) / entry-undecodable / vector-loop
stubs.

| Variant | Primary | Vector+reset | Linear recognized | Linear unknown | Mid resolved/total | Body complete/partial/undecodable/loop | Decoded insns / BB | Call refs → primary / out-of-code | Owner→primary edges | Undecodable call refs |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `g3-1400-live` | 353 | 6 | 103 | 177 | 35 / 67 | 5 / 133 / 210 / 5 | 294 / 178 | 1,832 / 140 | 1,008 | 1,250 |
| `zv902-base` | 336 | 6 | 101 | 164 | 29 / 65 | 7 / 123 / 201 / 5 | 283 / 163 | 1,728 / 132 | 952 | 956 |
| `zv902-wa020` | 354 | 6 | 104 | 177 | 33 / 67 | 5 / 132 / 212 / 5 | 294 / 174 | 1,824 / 133 | 1,009 | 1,206 |
| `zv902-wa140` | 336 | 6 | 92 | 166 | 29 / 72 | 5 / 116 / 210 / 5 | 258 / 152 | 1,748 / 132 | 956 | 1,002 |
| `zv902-wa233` | 336 | 6 | 92 | 166 | 29 / 72 | 5 / 116 / 210 / 5 | 258 / 152 | 1,748 / 132 | 956 | 1,002 |
| `zv902-wa520` | 336 | 6 | 101 | 164 | 29 / 65 | 7 / 123 / 201 / 5 | 283 / 163 | 1,728 / 132 | 952 | 956 |
| `zv902-wa521` | 338 | 6 | 105 | 159 | 32 / 68 | 5 / 132 / 196 / 5 | 300 / 176 | 1,748 / 132 | 972 | 999 |
| `zv902-wa530` | 355 | 6 | 103 | 178 | 35 / 68 | 5 / 133 / 212 / 5 | 282 / 176 | 1,835 / 141 | 1,010 | 1,252 |
| `zv902-wm1695` | 337 | 6 | 104 | 160 | 30 / 67 | 5 / 129 / 198 / 5 | 295 / 172 | 1,748 / 132 | 970 | 1,015 |
| `zv902-za530_lite` | 353 | 6 | 103 | 177 | 35 / 67 | 5 / 133 / 210 / 5 | 294 / 178 | 1,832 / 140 | 1,008 | 1,250 |

### `g3-1400-live` classification detail

The 353 primary candidates split into:

- **103 linear-recognized entries** (`entry_cells > 0`, first linear mnemonic
  not `.cells`),
- **177 linear-unknown entries** whose first linear mnemonic is `.cells`,
- **67 mid-linear entries** (`entry_cells = 0`); targeted decoding resolves
  **35** to recognized instructions and leaves **32** `.cells`. Examples:
  `0xAD4A` (linear mid `M0.sub a5,a1,a5` → targeted
  `SC.adds r5,#0x5,r1`) and `0x11F30` (linear mid
  `|| SQ.brr{nt,ext,ds4} 0x12000,?prg0` → targeted
  `|| SQ.brr{nt,ds4} 0x12004,?prg0`). These mid-linear decodes are candidate
  entry decodes, not proof that the linear sweep is aligned.
- **5 self-branch vector stubs** (`0x40`, `0xE0`, `0x120`, `0x1E0`, `0x2E0`)
  and the **reset entry `0x2F0`** (`.cells F9CC`).

In total, targeted decoding recognizes **143 / 353** primary entries and leaves
**210** undecodable (`177` linear unknown + `32` unresolved mid + reset).
The CFG traversal produces **5 complete decoded paths** (all trivial
`SQ.ret` / `LS0.pop lr` routines), **133 partial paths** that hit an unknown
`.cells` barrier after at least one instruction, **210 entry-undecodable**,
and **5 vector self-branch loops**; no traversal hit the 20,000-instruction
cap. Across decoded bodies: 294 instructions, 178 basic blocks, 21 call sites,
6 returns, 372 unknown-cell barriers; longest decoded body 16 instructions
(`0x400`).

Call graph (1,972 call edges total): **1,832** in-code calls target primary
entries, **140** target out-of-code/out-of-image addresses (decode/external-bus
artifacts), and 0 in-code calls target non-primary/branch-only entries (by
construction all in-code call targets are primary). There are **1,008** unique
heuristic owner→primary edges (1,091 owner→callee edges), 258 primary windows
contain call sites and 95 have none; median primary window is 220 B (max
9,796 B). **339 / 353** primary entries have call in-degree > 0; the 14
zero-in-degree entries are the 5 self-branch vector stubs, reset, and 8
vector-target/stub entries (`0x604`, `0x608`, `0x60C`, `0x638`, `0x664`,
`0x64A4`, `0x68C6`, `0x68CA`; the last two are the known vector landing
checks). **1,250 of 1,832** in-code call references (68.2%) target entries
whose first cell is still undecodable.

Top in-code primary hubs:

| Target | Call refs | Linear entry | Targeted decode | Body status |
|---|---:|---|---|---|
| `0x2824E` | 181 | `.cells 8452` | `.cells 8452` | entry_undecodable / 0 |
| `0xAD36` | 162 | `.cells D1FF` | `.cells D1FF` | entry_undecodable / 0 |
| `0xAD4A` | 161 | mid `M0.sub a5,a1,a5` | `SC.adds r5,#0x5,r1` | partial / 1 insn |
| `0x1CB8` | 149 | `.cells 4C0B` | `.cells 4C0B` | entry_undecodable / 0 |
| `0x1BA6` | 145 | `.cells DA00` | `.cells DA00` | entry_undecodable / 0 |
| `0x71AA` | 57 | `.cells C990` | `.cells C990` | entry_undecodable / 0 |
| `0x11CB0` | 46 | `nop` | `nop` | partial / 1 insn |
| `0x12230` | 41 | `.cells 3801` | `.cells 3801` | entry_undecodable / 0 |
| `0x57E` | 32 | `SC.mov a3,r3` | `SC.mov a3,r3` | partial / 2 insn |
| `0x11F30` | 25 | mid `|| SQ.brr{nt,ext,ds4} 0x12000,?prg0` | `|| SQ.brr{nt,ds4} 0x12004,?prg0` | partial / 1 insn |

### Cross-variant primary-target comparison

File: [`data/g3-dsp-primary-overlap.csv`](data/g3-dsp-primary-overlap.csv).
Three variant pairs have **identical primary-candidate address sets** and
their images differ by exactly one byte, in the data region outside the code
end:

- `g3-1400-live` = `zv902-za530_lite` (353/353; byte `0x3059C`);
- `zv902-base` = `zv902-wa520` (336/336; byte `0x2BCDC`);
- `zv902-wa140` = `zv902-wa233` (336/336; byte `0x2BE3C`).

`zv902-wa521` and `zv902-wm1695` share 265/410 primary addresses (Jaccard
0.646); all other cross-group pairs share 0.22–0.43. Every variant has the
same 14 zero-in-degree pattern (5 vector self-branches + reset + 8
vector-target/stub entries) and the same set of 5 vector self-branch stubs.

Per-function rows for all ten variants (3,434 rows) are in
[`data/g3-dsp-primary-functions.csv.gz`](data/g3-dsp-primary-functions.csv.gz);
local per-variant analysis and heuristic owner-window call-graph files are in
`/home/lenny/.opendji-safe/g3-dsp-2026-12-20/<variant>/`
(`dsp_bllk_primary_analysis.csv`, `dsp_bllk_primary_callgraph.csv`), with the
reproduction script at
`/home/lenny/.opendji-safe/g3-dsp-2026-12-20/analyze_g3_dsp_functions.py`.

## 4. Unknown-cell patterns, bit-14 fallback and resync-aware traversal (2026-12-20)

### Repeated unknown `.cells` patterns

Across the ten images there are **11,536 distinct linear-sweep unknown-run
patterns**; per variant there are 10,851–12,111 unknown runs (3,148–3,314
length-1 runs, 7,703–8,797 runs of length ≥2, maximum run length 179 cells).
The top 150 aggregated patterns are in
[`data/g3-dsp-unknown-runs.csv`](data/g3-dsp-unknown-runs.csv). Top motifs
(occurrences summed over all ten variants; `1400` count in parentheses):

| Pattern | Total | Variants | `g3-1400-live` | Likely context |
|---|---:|---:|---:|---|
| `F800` | 2,575 | 10 | 269 | F8xx long-instruction prefix / payload in odd contexts |
| `8737 E01E` | 1,547 | 10 | 161 exact 2-cell runs (304 including runs) | repeatedly immediately before `LS0.pop lr` / `SQ.ret` epilogues (290/304 matches) |
| `3C81` | 1,074 | 10 | 107 | single-cell unknown, SQ-family vicinity |
| `CFEA` | 802 | 10 | 82 | single-cell unknown |
| `873A 49E6` | 796 | 10 | 79 | right after `LS0.push lr` prologues in 153/159 matches |
| `8FEA` | 770 | 10 | 76 | single-cell unknown |
| `C728` | 737 | 10 | 71 | single-cell unknown (bit-14/parallel-like) |
| `C72C` | 585 | 10 | 62 | single-cell unknown |
| `3D09 C9D2` | 584 | 10 | 60 | includes documented `0x3Dxx` VLIW packet-header family |
| `3BFE` | 554 | 10 | 55 | single-cell unknown |
| `3D08 5C84` | 83 | 10 | 9 | `0x3Dxx` packet-header family |

These motifs are consistent with missing instruction forms (prologue/epilogue
2-cell forms, parallel-bit variants and packet-control cells), not random
padding; however none is assigned a mnemonic here without an encoding source.

### Bit-14 parallel-mask fallback

`cevax.decode` enforces bit 14 (`0x4000`) = 0 in most `FORMS` masks even though
the ISA uses bit 14 as a packet/parallel marker. A conservative fallback retries
an otherwise-unknown cell with `cell & ~0x4000` and marks the result `|| …`:

- resolves **4/353** primary entries in `g3-1400-live` (2–5 per variant):
  `0x137C8` `.cells DE80` → `|| SQ.mov a4,lci0`, `0x1ABC0` `.cells F390` →
  `|| SC.adds r0,#0xC,r3`, `0x21D90` `.cells F390` → `|| SC.adds r0,#0x11,r4`,
  `0x224C6` `.cells F390` → `|| SC.adds r6,#0x18,r7`;
- reduces `g3-1400-live` entry-undecodable from 210 to **206**, raises decoded
  body instructions from 294 to **310** and partial bodies from 133 to 137
  (vector loops unchanged at 5);
- does **not** resolve the five top hubs: `8452` has bit 14 clear, while
  `D1FF`→`91FF`, `4C0B`→`0C0B` and `DA00`→`9A00` remain `.cells`.

This fallback is still a candidate decode; a set bit 14 in an unknown cell can
also belong to an unmodelled encoding, so it is reported separately from the
SDK-baseline columns.

### Resync-aware CFG traversal

To measure how far the five hub bodies extend once unknown cells are bridged,
the traversal was extended with `resync=True`: at an unknown `.cells` cell it
skips an unknown run of **1–4 cells** to the next recognized linear-sweep entry
start and continues, recording `resync_steps` and `resync_skipped_cells`; paths
that still find no recognized cell within the window remain barriers. This is
an **optimistic resync upper bound**, not verified decoding: skipped cells may
be multi-cell instructions or data.

| Variant | Exact undecodable | Bit-14 undecodable | Resync complete / partial / undecodable / other | Resync insns / BB | Steps / skipped cells | Resync calls / returns |
|---|---:|---:|---:|---:|---:|---:|
| `g3-1400-live` | 210 | 206 | 79 / 201 / 68 / 5 | 2,876 / 389 | 1,168 / 2,356 | 250 / 104 |
| `zv902-base` | 201 | 198 | 80 / 170 / 81 / 5 | 2,596 / 360 | 996 / 1,978 | 229 / 99 |
| `zv902-wa020` | 212 | 207 | 78 / 201 / 70 / 5 | 2,714 / 368 | 1,099 / 2,235 | 231 / 104 |
| `zv902-wa140` | 210 | 208 | 80 / 166 / 85 / 5 | 2,510 / 333 | 980 / 1,963 | 222 / 98 |
| `zv902-wa233` | 210 | 208 | 80 / 166 / 85 / 5 | 2,510 / 333 | 980 / 1,963 | 222 / 98 |
| `zv902-wa520` | 201 | 198 | 80 / 170 / 81 / 5 | 2,596 / 360 | 996 / 1,978 | 229 / 99 |
| `zv902-wa521` | 196 | 193 | 79 / 182 / 72 / 5 | 2,811 / 400 | 1,120 / 2,240 | 263 / 103 |
| `zv902-wa530` | 212 | 208 | 78 / 202 / 70 / 5 | 2,892 / 390 | 1,192 / 2,419 | 252 / 104 |
| `zv902-wm1695` | 198 | 195 | 78 / 178 / 76 / 5 | 2,772 / 384 | 1,105 / 2,212 | 249 / 102 |
| `zv902-za530_lite` | 210 | 206 | 79 / 201 / 68 / 5 | 2,876 / 389 | 1,168 / 2,356 | 250 / 104 |

For the five top `g3-1400-live` hubs, resync extends the bodies as follows
(each still leaves one unknown barrier):

| Hub | Exact / bit-14 entry | Exact insns | Resync insns | Resync calls / returns | Resync steps / skipped cells |
|---|---|---:|---:|---:|---:|
| `0x2824E` | `.cells 8452` | 0 | 20 | 3 / 1 | 12 / 24 |
| `0xAD36` | `.cells D1FF` | 0 | 18 | 0 / 0 | 14 / 27 |
| `0xAD4A` | `SC.adds r5,#0x5,r1` (mid-linear) | 1 | 15 | 0 / 0 | 11 / 22 |
| `0x1CB8` | `.cells 4C0B` | 0 | 1 | 0 / 0 | 1 / 1 |
| `0x1BA6` | `.cells DA00` | 0 | 5 | 1 / 0 | 4 / 8 |

Across all 353 `g3-1400-live` primary entries, **244/353** bodies use at least
one resync step: decoded instructions rise from 294 (310 with bit-14 fallback)
to **2,876**, complete bodies from 5 to **79**, partial bodies from 133 to
**201**, and entry-undecodable from 210 to **68** (+5 vector loop bodies); 250
calls and 104 returns become reachable. The same pattern holds across all ten
variants (resync instructions 2,510–2,892; complete 78–80, partial 166–202,
undecodable 68–85).

## 5. Limits and next static steps

- This is disassembly/segmentation, targeted-entry analysis and optimistic
  resync, not C decompilation or execution; unknown `.cells` in code lines
  remain the main decoding gap. The SDK-baseline view has 210/353
  `g3-1400-live` primary entries undecodable at the first cell (206 with the
  generic bit-14 fallback); the 79 complete/201 partial bodies in the resync
  table are upper-bound coverage, not verified function boundaries.
- The code/data boundary is "through the last control-flow instruction line";
  embedded data/constant pools inside that span remain classified as
  `code_unknown` where decoding fails. Owner windows, mid-linear targeted
  decodes and resync bridges are candidate/heuristic results.
- Next static steps: recover concrete encodings for the dominant missing motifs
  (`8737 E01E` epilogue-like 1,547 occurrences, `873A 49E6` prologue-like 796,
  `3D09 C9D2`/`3D49 C9D2` packet-header-like 794, `873A 69E6` 184) and validate
  bit-14 masking against device examples; then replace resync placeholders
  with verified instruction lengths, map vector/entry stubs to API symbols, and
  attempt an offline load/entry model for the SDK's `0x73340000` cold-boot
  sequence.
