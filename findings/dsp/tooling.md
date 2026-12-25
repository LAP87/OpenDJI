# CEVA-X Assembler, Disassembler and Simulator

Source: `docs/ASSEMBLER.md`, `cevasm.py`, `cevadis.py`, `cevax/` of the reference SDK.
The tools are standard-library Python 3.8+; the reference tree is the runnable copy (AGPL).
This page records the syntax, layout rules, coverage and limitations so OpenDJI can use the
formats without importing the code.

---

## 1. Source syntax

```text
// a comment (also ';;' starts one)
label:                       // a label on its own line
SC.mov #0x40,r5              // one instruction per line; '#' starts an immediate
S.mov #0x1B,modg ; nop       // ';' separates instructions on one line
.align                       // pack layout: start a new 16-byte line
.cells 3CA0 3CA0             // raw cells in execution order
.mem 3CA0 3CA0               // raw cells in memory order (as a memory dump shows them)
nop                          // 3CA0
halt                         // 3007: branch to itself
```

- Immediates are decimal or `0x` hex. Negative shift counts can be written `#-3` or
  `#0xFFFFFFFD`.
- Branch/call/loop targets are labels or absolute addresses.

## 2. Layouts

| Layout | Behaviour |
|---|---|
| `line` (default) | One instruction per 16-byte line. It runs last in its line, after NOPs, so every instruction is followed by at least four NOP packets. Slow but safe: hides most latencies and the hardware-loop tail rule |
| `pack` | Instructions back to back in execution order. An instruction never straddles a line; the rest of a line is filled with NOPs. You schedule the NOPs yourself |
| `.align` | Forces a new 16-byte line in `pack` layout |
| `--base ADDR` | Program-memory address of the image's first byte. Absolute branches/calls use it; assemble for the address the code will run from |

## 3. CLI tools

```text
python cevasm.py SOURCE.s [-o OUT.bin] [--hex] [--list]
                           [--layout line|pack] [--base ADDR] [--allow-loop-tail]
python cevasm.py -e "INSTR; INSTR; ..." [options]
python cevadis.py IMAGE.bin [--base ADDR] [--start OFF] [--length N] [--all]
python cevadis.py --hex "CELL CELL ..."              # cells in memory order
```

- Image format: 16-bit little-endian cells in memory order from offset 0, padded to whole
  lines.
- `cevasm.py` exits with an error if a hardware loop breaks the tail rule unless
  `--allow-loop-tail`.
- `cevadis.py` hides NOP-only rows unless `--all`. Addresses are execution-order (logical)
  addresses — the ones branches use.
- `--start` must be a multiple of 16 (whole lines).

Example listing format:

```text
00000008  F800 0000 B3B4 0805  SC.mov #0x40,r5
00000018  F800 0000 8DEC 1100  S.mov #0x0,a1
0000004E  3CA0                 nop
0000006C  9E80 089F            SQ.mov a2,lci0
```

## 4. Encoder coverage

**Formula-based forms (every operand value):**

- `SC.mov #imm32,REG` / `SC.mov{12} #imm12,REG` (r, g, s, mod, modu, sp);
  `SC.mov aN,sp`; `S.mov[{u}] #imm32,aN`; `S.mov #imm16,modg`;
  `S.cmp{eq} aN,#0x0,prP`.
- `SQ.mov aN,lci0`, `SQ.bkrep lci0,LABEL`, `SQ.br{t|nt[,dsN]} ADDR[,?PRED]`,
  `SQ.call{t[,dsN]} ADDR`, `SQ.brr`/`SQ.callr` (2-cell short and 4-cell signed `{..,ext}`
  PC-relative), optional leading `|| ` for the VLIW parallel bit `0x4000` on extended forms.
- Predicated stores `LS0.st{dw} aY,(rN)[+],?PRED`; `M0.mpy[{su|us|uu}]`.
- `VB.vadd16/vsub16/vadd32/vsub32/vxor/vand{8op}` and `VB.vshift{8op,ar|lg}` on any
  vi/vo registers; `VB.vlbf #imm,vps0|vmsn0|vsatmod|vrndx|vrndv`.

**Instruction forms with operand fields (`data/ceva-x-forms.csv`):**

```text
LS0.ld{dw} (r),a   (r)+,a          LS0.ld{dw,u} (r),a   (r)+,a
LS0.st{dw} a|r|g,(r)   a|r|g,(r)+
M0.add / M0.sub  a,a,a   a,#imm,a  M1.add / M1.sub  a,a,a
M0.mac  aNl|h,aNl|h,a              M0.mpy{2b}  aNl|h,aNl|h,a
M0.abs{dw} a,a    M0.neg a,a       S.and / S.or / S.xor  a,a
S.shift{dw,ar|lg} a,#imm,a         SC.adds r,#imm,r
SC.cmpzs{eq|neq} r,PRED            SC.mov a,r|g   r|g,r|g   S.mov a,a
LS0.vlddw{8dw} (r)|(r)+|(r)+s0,vi  (r)+s0,vo     LS1.vlddw{8dw} (r)|(r)+s0,vi
LS0.vstdw{8dw} vi,(r)|(r)+s0       vo,(r)+s0
VB.vfill{8op,dw} vc,vi             VB.vmovi #imm,vc
VA.vmpyxp{8op,conj} vi,vi,vi
```

**Exact encodings that ran on hardware (`data/ceva-x-fixed-encodings.csv`, 85 entries):**
core-register access (`SC.in/out{dw,cpm}`, `SC.tsts{bit}`, `SC.mov modp|modpb,rN`),
interrupt control (`SQ.dint`, `SQ.eint`, `SQ.set #0x3F,imask`, `SQ.rst #0x0F,ipendt`),
`SQ.ret`, `LS0.push lr`, `LS0.pop lr`, `SQ.modlci lci0<<1+1`, `SC.lbf` (vux, stride0,
stride1), `VB.vmova` forms, `VA.vmpy` forms and `LS0.vstdw{8dw,concat}`.

**Anything else:** `.cells` / `.mem`. The disassembler decodes all of the above and prints
`.cells XXXX` for unknown cells.

## 5. Python API (reference tree)

```python
import cevax
cevax.encode(text, pc=0, labels=None)     # -> [cells], execution order; raises EncodeError
cevax.decode(cells, i=0, pc=0)            # -> (text, ncells) at cells[i]
prog = cevax.assemble(src, layout="line", base=0)
prog.mem          # {memory byte offset: cell}
prog.listing      # [(logical offset, cells, text)]
prog.labels       # {name: logical offset}
prog.loop_problems
cevax.image(prog)                         # memory-order cells
cevax.disassemble(cells, base=0, show_nops=False)   # -> [(address, cells, text)]
cevax.lmap(addr)                          # memory <-> execution-order address in a line
```

- `assemble` also accepts `layout="pack"` and `pad`.
- The disassembler handles `F8xx` 4-cell instructions, 2-cell extensions, vector forms and
  unknown cells. `disassemble` takes memory-order cells whose first cell is at `base`
  (16-byte aligned) and emits logical addresses.

## 6. Simulator (`cevax/sim.py`)

`X(mem).run(lines, layout="line"|"pack")` runs single-issue scalar code with layout timing
(`pack`: one source line = one packet; `line`: each instruction after its line's NOPs).

Supported:

- 32-bit semantics, labels, `SQ.bkrep` loops, absolute branches `SQ.br{nt|t} LABEL[,?PRED]`.
- Every register read checked against the safe latencies in [`pitfalls.md`](pitfalls.md) §4;
  an early read raises `XErr` instead of silently using the old value. The safe distances
  flag some device-proven tight code (`13_loop_width.s`).
- Loop rules are checked too.
- Covers common scalar instructions (moves, add/sub, mac/mpy, shifts, logic, compares,
  loads/stores) and the 64-byte vector load/store. Other instructions raise
  `XErr("not simulated: ...")`.
- Memory is a dict of 32-bit words by byte address; unset words read as `0x5A5A5A5A`.

Example:

```python
from cevax.sim import X
src = open("examples/10_sum.s").read().splitlines()
mem = {0x63100 + 4 * i: i + 1 for i in range(8)}
x = X(mem).run(src, layout="line")
print([hex(mem[0x40 + 4 * i]) for i in range(8)], x.packets)
```

The SDK's `tests/test_sdk.py` checks: every example assembles, disassembles back to its own
text and reassembles to the same image; formula sweeps round-trip; the simulator runs the
10 scalar examples it covers and gets their expected words. We ran this test suite on
2026-12-15: `simulated 10 examples / OK`.

## 7. Self-test coverage and gaps

Source-stated status:

- Encoder covers schema scalar instructions, main vector loads/stores/ALU and exact vector
  encodings that ran on hardware.
- Disassembler prints `.cells XXXX` for unknowns.
- **Getting code onto the DSP is outside the scope of the SDK.** You need your own way to
  load program memory and start the core.
- Results in docs are tagged [device] or [encoding]; unmarked text is "best reading of the
  evidence".

See [`n3-live-verification.md`](n3-live-verification.md) for how much of the live N3 image
this decoder resolves today (it deliberately prints `.cells` for unknown encodings and
data-table regions).

## 8. N3 CEVA-X DSP coverage and tooling status (2026-12-18, corrected)

All seven N3 Sparrow2 radio DSP images (`root`, `wa020`, `wa520`, `wa521`, `wa530`,
`za530_lite`, `za530_pro`) were extracted to plaintext with volatile live LK staging
(and the archived live `za530_lite` dump), verified against their container
`plain_cksum` and BLLK chunk size, and analyzed with the E420Z SDK. The post-closeout
deep dives corrected the container model: each `dsp_BLLK` plaintext is a **typed record
container** (32-byte headers `{type,size,load_addr,zeros}`; type 1 = code, type 2 = data,
type 0 = terminator), not flat program memory. Earlier raw-container totals (1,037,600
cells / 447,479 unknown) are superseded because they included record headers and type-2
data cells.

| Area | Corrected result (true type-1 code payloads) |
|---|---:|
| Code cells (7 variants) | 592,688 |
| Decoded code entries | 495,052 |
| SDK baseline recognized entries / cells | 142,441 / 240,077 |
| Deep-dive #2 recognized instruction entries / cells | **146,845 / 248,127** (+4,404 / +8,050 vs SDK) |
| Instruction-unrecognized cells | 344,561 |
| Packet-header metadata cells (`0x3Dxx`) | 11,007 (separate from mnemonics) |
| Remaining `.cells` after extensions + metadata | **333,554** (56.28 % of code cells; -19,057 / -5.41 % vs SDK unknown 352,611) |
| 2026-12-25 audit recognized instruction entries / cells | **146,894 / 248,232** (+49 / +105 vs deep-dive #2; adds `parallel_vector_form` 56 entries / 112 cells; loses 7 non-slot-start SDK operand artefacts) |
| Remaining `.cells` after 2026-12-25 audit | **333,449** (56.26 % of code cells; -105 vs deep-dive #2; see [`static-coverage-audit.md`](static-coverage-audit.md)) |
| NOP / raw zero cells | 37,403 / 21,440 |
| External code record | identical type-1 record at `0x73340000`, size `0x520` (656 cells; 282 recognized / 169 unknown per variant) |
| Extension tags | `parallel_form` 2,443; `generalized_sc_out` 91; `parallel_fixed` 205; `generalized_sc_in` 21; `generalized_vlbf_field` 886 (placeholder fields); `generalized_modlci` 1,203; `packet_header` 11,007; `parallel_vector_form` 56 (2026-12-25 audit) |
| Type-2 data | 0 strong code signatures; 2 chance control decodes in repeated data tables |
| Vector/key checks | 0 failures (true vector stubs at PMEM `0x0..0x2C0`; earlier `0x64A4`/`0x68CA` failures were raw-offset artifacts) |
| Boundary consistency | Mid-entry target refs unchanged per variant: 13/12/11/12/12/10/13 (83 total) out of ~3,700 control targets; 1,151 out-of-image refs flagged unresolved |
| Alignment QA | 0 parcel-alignment violations; all 445 pure-SDK entries removed relative to SDK were non-slot-start operand artefacts inside new 2-cell extensions; all 452 lost SDK entries after the audit remain non-slot-start cells inside extended entries; all 19 aggregate QA checks true |

Variant artifacts: deep-dive #2 listings `listings/cevax_retry2/<variant>/`, aggregate
`out/p6_retry2/p6_retry2_summary.tsv` / `p6_retry2_qa.json`, report
`out/p6_deep2_report.md`, script `scripts/p6_deep2_analyze.py`; baseline record-container
artifacts remain in `listings/cevax_retry/`, `out/p6_retry/`, `out/p6_deep_report.md`;
original raw-container artifacts remain in `listings/cevax/` and `out/p6_report.md`.
Notable relations: `za530_pro` differs from `za530_lite` by 1 byte at `0x2DD9C`;
`wa520` vs `wa521` by 1 byte at `0x2C17C`.

Promoted rule tiers (details in `out/p6_deep2_report.md` and
[`static-coverage-audit.md`](static-coverage-audit.md)):
- SDK/device-tested inheritance: generalized `SC.out{dw,cpm}` (91 entries) and exact
  fixed-encoding parallel-bit variants (205 entries).
- SDK-encoded 2-cell form/fixed bit-14 variants: 2,443 `parallel_form` entries (4,886
  cells), strictly parcel-aligned; 56 candidates in 3-cell extension families excluded.
- 2026-12-25 audit tier: 56 `parallel_vector_form` entries (112 cells; 8 per variant)
  in those 3-cell extension families where the next cell is not the documented
  extension cell (`0x3808` for `VB.*` ALU, `0x3E00..0x3E03` for `LS0.vstdw`),
  reclassifying them as 2-cell bit-14 parallel forms; 7 non-slot-start SDK operand
  artefacts are removed (see audit page for the 8 sequences and QA proof). The newer
  upstream SDK checkout (`71dff17`) generalizes the same 112 `SC.in`/`SC.out` entries
  already in the prior tier, so it adds no N3 coverage beyond those tags.
- Locally validated generalized hypotheses: `SC.in` field variants (21 entries),
  `VB.vlbf` unknown field bytes as explicit placeholders (886 entries), and
  `SQ.modlci` `0x3C81 -> lci0-1` (1,203 entries; 92.3 % next to `SQ.mov ...,lci0`).
- Metadata: `0x3Dxx` VLIW packet headers (11,007 cells; zero nested headers).

Remaining top unknown families after the audit (`F800` 4,097, `3801` 3,619,
`F6CF` 3,242, `3BFE` 2,944, `B3C8` 2,843, …) have no SDK form match and are
documented with exact structural blockers in
[`static-coverage-audit.md`](static-coverage-audit.md) §4.

Tooling conclusion: the E420Z SDK (`references/repos/E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm`)
is the primary free path; `python3 tests/test_sdk.py` passes (`simulated 10 examples /
OK`, commit `4f6afae`; newer `71dff17` adds generalized CPM forms). The 2026-12-25
static audit helpers and host tests are in [`tools/dsp/`](../../tools/dsp/README.md);
they import the external SDK via path and do not copy it. TRACE32 is not usable: the
AUR package is an old orphaned manual download, the Lauterbach portal requires Keycloak
login, and the CEVA-X Front-End is a separately licensed product (no local archive).
Ghidra has no CEVA-X processor, so DSP coverage is reported as classified CEVA-X
listings/CFG rather than ARM function rows.
