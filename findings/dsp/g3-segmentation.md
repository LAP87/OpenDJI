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

## 3. Limits and next static steps

- This is disassembly/segmentation, not C decompilation or execution; unknown
  `.cells` in code lines remain the main decoding gap.
- The code/data boundary is "through the last control-flow instruction line";
  embedded data/constant pools inside that span remain classified as
  `code_unknown` where decoding fails.
- Next static steps: extend the disassembler for repeated unknown cells and
  targeted function-entry decoding; compare function targets across the 10
  variants; map the vector/entry stubs to the surrounding API symbols; then
  attempt an offline load/entry model for the SDK's `0x73340000` cold-boot
  sequence.
