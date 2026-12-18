# N3 CEVA-X DSP Observations (2026-12-18)

**Evidence:** STATIC (offline disassembly of the seven N3 Sparrow2 `dsp_BLLK` plaintexts
with the external reference SDK; no new device access in this pass), plus the earlier
read-only live N3 pull in [`n3-live-verification.md`](n3-live-verification.md).
**SDK revision:** `E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm` commit `71dff17` (2026-12-16).

This page records the N3 side of the CEVA-X DSP observations: the seven N3-generation
`dsp` variants, their record-container structure, SDK `71dff17` disassembly coverage for
both raw `BLLK` and true type-1 code payloads, the corrected PMEM vector table, and the
N3/G3 status of the reference author's device observations. It accompanies
[`n3-live-verification.md`](n3-live-verification.md) (the live N3 `01.00.0900` pull) and
the ISA/tooling notes in [`README.md`](README.md).

---

## 1. N3 plaintext images

All seven variant sets under the N3 `root_vendor/modem_firmware/sparrow2/` set were
extracted to plaintext with volatile live LK RAM staging (`za530_lite` from the archived
live `0900` dump) and verified against their container size and `plain_cksum` (all 7 DSP
containers / 7 DSP chunks matched; see the archive P5 manifest). The seven plaintexts are
unique:

| Variant | `dsp_BLLK` bytes | SHA-256 | Records | Type-1 main bytes | Type-1 ext bytes | Type-2 data bytes |
|---|---:|---|---:|---:|---:|---:|
| `za530_lite` | 244,800 | `b1b0892e62a2e37c89ad0a27ac0712d62c9768349c77e50bdd41ea90cf156eda` | 64 | 168,160 | 1,312 | 73,280 |
| `root` | 358,176 | `e18a769776f12389efb46748a97fcfada173f4227d60e94c2fcffad546648f8a` | 90 | 160,640 | 1,312 | 193,344 |
| `wa020` | 254,368 | `c45a18042934a6b78a93e01092244170a481e81872e2d55a11f2cf4a10bf6260` | 66 | 177,856 | 1,312 | 73,088 |
| `wa520` | 359,008 | `bb91ddd745435206b5faac8a2e3e5ff576c73cfc810e6c319eb2bd2bd8917a37` | 91 | 161,408 | 1,312 | 193,376 |
| `wa521` | 359,008 | `0d00a054e84ca4a7f620116b8a8873ba083034c124fcd4eded393589dd13d7a5` | 91 | 161,408 | 1,312 | 193,376 |
| `wa530` | 255,040 | `bdbc2fdc2b4c89998b5879843d531dd9a76ca2353246e291c5da907f01d7067f` | 66 | 178,560 | 1,312 | 73,056 |
| `za530_pro` | 244,800 | `e443a37964090be6b67d808b44149026a46f6a8cfb3e8ab4655bce3d549fc75c` | 64 | 168,160 | 1,312 | 73,280 |

Notable relations: `za530_pro` differs from `za530_lite` by one byte at `0x2DD9C`;
`wa520` and `wa521` differ by one byte at `0x2C17C`. All seven variants also carry an
**identical external type-1 code record** at load address `0x73340000`, size `0x520`
(1,312 B / 656 cells), SHA-256
`35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3`.

## 2. `dsp_BLLK` is a typed record container, not flat program memory

Each `dsp_BLLK` starts with a 32-byte little-endian record header
`{type, size, load_addr, 0,0,0,0,0}` and continues with `size` payload bytes:

- `type = 1`: code (load address in the header; main code records are contiguous from
  load address `0`; the last type-1 record is the shared `0x73340000` external segment).
- `type = 2`: data (strings, zero pages, coefficient tables; no strong code signatures).
- `type = 0`, `size = 0`: terminator at EOF.

Record counts per variant (`type 1 / type 2 / type 0`): `za530_lite` 43 / 20 / 1,
`root` 41 / 48 / 1, `wa020` 45 / 20 / 1, `wa520` 41 / 49 / 1, `wa521` 41 / 49 / 1,
`wa530` 45 / 20 / 1, `za530_pro` 43 / 20 / 1. The live N3 `0900` image
(`za530_lite`) has 64 records totalling 244,800 B.

Consequence: disassembling the whole `BLLK` as flat cells includes 32-byte record headers
and type-2 data cells, shifting logical addresses by `+0x20` (two 16-byte lines) and
inflating both recognized and zero-cell counts. Flat decode is useful only as a
cross-check of the same raw-file method used for the G3 images; true program-memory
analysis must use the type-1 payloads at their header `load_addr`.

## 3. SDK `71dff17` disassembly coverage

Method: `cevax.disassemble(cells, base=0, show_nops=True)` from SDK commit `71dff17`.
Recognized entries include zero-filled words decoded as `SC.adds r0,#0,r0`; the separate
zero-cell column shows how much of that count is padding/data, not code.

### 3.1 Raw `dsp_BLLK` as flat cells (record headers + type-2 included)

| Image | Cells | Decoded entries | Recognized entries | Cells consumed | Unknown `.cells` | `nop` | Zero cells | Zero decoded entries | Other recognized entries |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `za530_lite` (live N3 `0900`) | 122,400 | 108,344 | 44,286 | 58,342 | 64,058 | 5,087 | 25,217 | 23,003 | 16,196 |
| `root` | 179,088 | 165,695 | 104,076 | 117,469 | 61,619 | 4,851 | 85,782 | 83,661 | 15,564 |
| `wa020` | 127,184 | 112,549 | 45,819 | 60,454 | 66,730 | 6,324 | 25,331 | 23,012 | 16,483 |
| `wa520` | 179,504 | 166,084 | 104,151 | 117,571 | 61,933 | 4,852 | 85,819 | 83,684 | 15,615 |
| `wa521` | 179,504 | 166,084 | 104,151 | 117,571 | 61,933 | 4,852 | 85,819 | 83,684 | 15,615 |
| `wa530` | 127,520 | 112,813 | 45,889 | 60,596 | 66,924 | 6,350 | 25,340 | 23,012 | 16,527 |
| `za530_pro` | 122,400 | 108,344 | 44,286 | 58,342 | 64,058 | 5,087 | 25,217 | 23,003 | 16,196 |

The `za530_lite` row matches the N3 reference row in the G3 verification table. Compared
with SDK `4f6afae` (2026-12-15), `71dff17` changes each N3 variant's flat decode by
`-16` decoded entries, `+16` recognized entries, `+32` consumed cells and `-32` unknown
cells (disassembler/PC-relative branch fixes, not image changes).

### 3.2 True type-1 code payloads only (main code + external record)

Main type-1 payloads:

| Variant | Code cells | Decoded entries | Recognized entries | Cells consumed | Unknown `.cells` | `nop` | Raw zero cells | Zero decoded entries |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `za530_lite` | 84,080 | 70,233 | 19,990 | 33,837 | 50,243 | 5,012 | 3,039 | 854 |
| `root` | 80,320 | 67,129 | 19,132 | 32,323 | 47,997 | 4,776 | 2,917 | 822 |
| `wa020` | 88,928 | 74,495 | 21,478 | 35,911 | 53,017 | 6,249 | 3,112 | 821 |
| `wa520` | 80,704 | 67,493 | 19,180 | 32,391 | 48,313 | 4,777 | 2,934 | 829 |
| `wa521` | 80,704 | 67,493 | 19,180 | 32,391 | 48,313 | 4,777 | 2,934 | 829 |
| `wa530` | 89,280 | 74,770 | 21,566 | 36,076 | 53,204 | 6,275 | 3,143 | 840 |
| `za530_pro` | 84,080 | 70,233 | 19,990 | 33,837 | 50,243 | 5,012 | 3,039 | 854 |

External type-1 record (identical in all seven variants): 656 cells, 442 decoded entries,
291 recognized entries consuming 505 cells, 151 unknown `.cells`, 75 `nop`, 46 raw zero
cells (19 zero decoded entries), 197 other recognized entries.

Aggregate across the seven variants (main + external type-1 code):

| Metric | SDK `71dff17` | SDK `4f6afae` | Delta |
|---|---:|---:|---:|
| Type-1 code cells | 592,688 | 592,688 | — |
| Decoded code entries | 494,940 | 495,052 | -112 |
| Recognized instruction entries | 142,553 | 142,441 | +112 |
| Cells consumed by recognized instructions | 240,301 | 240,077 | +224 |
| Unknown `.cells` | 352,387 | 352,611 | -224 |
| `nop` entries / raw zero cells | 37,403 / 21,440 | 37,403 / 21,440 | — |
| Zero decoded entries | 5,982 | 5,982 | — |
| Other recognized entries | 99,168 | 99,056 | +112 |

The `71dff17` gain comes from the external segment (291 vs 282 recognized entries per
variant, 151 vs 169 unknown cells) and a small main-code gain (19,990 vs 19,983
recognized entries for `za530_lite`-class images). An independent local extension pass
computed on SDK `4f6afae` (conservative bit-14 `parallel_form`, generalized `SC.in`,
`VB.vlbf` field placeholders, `SQ.modlci` `0x3C81`, and `0x3Dxx` packet-header metadata)
reported 146,845 recognized instruction entries / 248,127 cells and 11,007 metadata cells,
leaving 333,554 `.cells`; those extensions are not part of SDK `71dff17` and are not
included in the SDK-only table above.

## 4. Corrected PMEM vector table and entry code

Raw-file disassembly placed the first stub at logical `0x20` and reported IRQ at `0x80`
as `SQ.brr{t,ext} 0x608`; that was the 32-byte record header shifting every address by
`+0x20`. After unpacking the type-1 payload to true PMEM `0`:

- The 14 vector stubs are at PMEM `0x0, 0x20, 0x40, 0x60, 0x80, 0xC0, 0x100, 0x140,
  0x180, 0x1C0, 0x200, 0x240, 0x280, 0x2C0` (not the raw `0x20..0x2E0` list).
- Reset/first stub `0x0` → `SQ.brr{t,ext} 0x2D0`.
- IRQ entry `P 0x80` → `SQ.brr{t,ext} 0x6484` (decoded entry start, `LS0.push lr`),
  matching `CORE.md` P `0x80`.
- `SQ.trap3` at `P 0x2C0` is a self-branch `SQ.brr{t} 0x2C0`; the self-branch
  placeholders are `0x20, 0xC0, 0x100, 0x1C0, 0x2C0`. The zero-filled words previously
  read at raw `0x2C0` are true PMEM `0x2A0`.
- Branch targets from the non-self stubs: `0x2D0, 0x5E4, 0x5E8, 0x6484, 0x68A6, 0x68AA,
  0x5EC, 0x618, 0x644`; all land on decoded entry starts in all seven variants.
- Early entry sequence (true PMEM): `0x2E4 SQ.brr{t,ext} 0x322,?prg0`;
  `0x2EC S.mov{u} #0x7FC,a4`; `0x2F4 S.mov #0x733F4800,a2`;
  `0x2FC M0.add a4,a2,a4`; `0x306 SC.mov a4,sp`;
  `SQ.callr{t,ext}` targets `0x486E`, `0x733403C2`, `0x4684`, `0x4726`;
  the second setup at `0x32A`–`0x350` ends with calls to `0xACB4` and `0x73340000`.
- Re-encode check: 18 entries (12 decoded instructions + 6 NOPs) in true PMEM
  `0x2E0`–`0x33E` re-encode byte-identically, 0 mismatches.
- SDK self-test at `71dff17`: `python3 tests/test_sdk.py` → `simulated 10 examples / OK`.

## 5. N3 silicon versus G3 silicon observations

The reference SDK's original `[device]` results were produced on the Sparrow2 core in
the N3 target (the original repo was N3-only): the 35 example programs, store saturation
(`modg 0x1B`), hidden predicates, scalar/loop/packet rules, DMA speeds and the vector
unit behaviour including the `vps0` shift table. They are summarized in
[`isa.md`](isa.md), [`pitfalls.md`](pitfalls.md), [`vector.md`](vector.md),
[`core.md`](core.md) and [`examples.md`](examples.md); they are the reference author's
results and were not re-executed by OpenDJI.

The updated SDK (`193af3b`, `9de62a9`, merged in `71dff17`) adds these explicitly
**Goggles 3 silicon** observations (third-party, not re-run by us):

- cold DSP boot from external `0x73340000` with `modg = 0x1B`, `sp = 0x7EFFC`, vector
  setup and PDMA/DDMA section loading without vendor CPM `0x530..0x590` writes;
- `0x3Dxx` VLIW packet headers encode 32-byte fetch-line crossings in bits 7..6;
- wide vector spills via `[sp]` need local DMEM (`0x00000`–`0x7FFFF`);
- `SC.in{dw,cpm}` → `SC.tsts{bit}` requires distance 7 (6 NOPs; distance 4 reads stale);
- `VA.vmpyxp{8op,conj}` → `LS0.vstdw` distance 4, → `VB.vadd16/vsub16` distance 5;
- pointer post-increment `(rN)+` → `SC.adds rN,#imm,rN` requires distance 2.

On PR #3 the SDK author commented that their N3 kernel was checked against these new
latency notes and caught one DMA poll gap to pad, and that Goggles 3 and N3 agree on the
silicon. That is an external comment, not a published per-instruction N3 measurement
table. OpenDJI did not execute any DSP instruction on N3; the DSP loader/start path
remains unavailable to us.

## 6. Open points

- Pure SDK `71dff17` still leaves 352,387 type-1 `.cells` unknown (59.5 % of code cells,
  mixing unknown opcode heads and operand/extension cells of missing instruction
  families). The independent extension pass reduces this to 333,554 on SDK `4f6afae`;
  it has not been re-run against `71dff17`.
- Code/data boundary inside the 14 type-1 main payloads and function/CFG reconstruction
  are not complete; type-2 records contain data/tables but no confirmed code.
- No DSP code was executed by OpenDJI; the live N3 `0900` pull was read-only.
- `0x4500131F` (version register) is from the reference author's device run, not read
  live by us.
- Address reconciliation remains open: container entry/chunk `0x73200000`, the SDK's G3
  cold-boot loader address `0x73340000`, and local M7-visible DSP buffers
  `0x733e0000..0x733f4800` (see `../sdr/m7-dcache.md`).
- The G2 Pigeon `X164`/`X450`/`X451` live check remains open (offline decode only).

## 7. Reproduce

```sh
# SDK revision used
cd references/repos/E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm
git rev-parse --short HEAD    # 71dff17
python3 tests/test_sdk.py     # simulated 10 examples / OK

# parse records and disassemble true type-1 main code (Python, SDK on sys.path)
python3 - <<'PY'
import struct, sys
sys.path.insert(0, 'references/repos/E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm')
import cevax
b = open('/home/lenny/Projekt/opendji-archive/artifacts/sparrow2-plaintext/dsp_bllk.bin','rb').read()
off = 0; main = bytearray(); ext = bytearray()
while off + 32 <= len(b):
    t, sz, addr = struct.unpack_from('<III', b, off)
    if t == 1:
        (ext if addr >= 0x70000000 else main).extend(b[off+32:off+32+sz])
    off += 32 + sz
    if t == 0: break
for name, buf in [('main', main), ('ext', ext)]:
    cells = list(struct.unpack('<%dH' % (len(buf)//2), buf))
    out = cevax.disassemble(cells, base=0, show_nops=True)
    unk = sum(len(cs) for _, cs, text in out if text.startswith('.cells'))
    print(name, len(cells), len(out), unk)
PY
```
