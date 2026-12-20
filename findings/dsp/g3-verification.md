# G3 DSP image verification (2026-12-18)

**Evidence:** STATIC (offline disassembly of decrypted G3 `dsp_BLLK` images with the
external reference SDK; no device access). **SDK revision:** `E420Z/Dji-N3-G3-ceva-x-dsp-sdk-asm-dsm`
commit `71dff17` (2026-12-16).

This page records the G3 side of the CEVA-X DSP verification. The N3 live pull and
N3↔G3 comparison are in [`n3-live-verification.md`](n3-live-verification.md).

---

## 1. G3 plaintext images

The live G3 `01.00.1400` plaintext `dsp_BLLK.bin` from the local decrypt archive is
byte-identical to the G3 `01.00.1600` plaintext recorded in
[`n3-live-verification.md`](n3-live-verification.md) §3:

| Image | Size (B) | SHA-256 |
|---|---:|---|
| G3 `1400` live / `1600` reference | 255,040 | `7d2e69901d2ea85a7e6bfcfff617315cd75fb29d950b46d2159a30ed77adef61` |

Additional G3-generation variant plaintexts in the local archive:

| Variant | Size (B) | SHA-256 |
|---|---:|---|
| `zv902-wa020` | 254,368 | `64a215cfd3f70d317d144b34ac5e5f6852a160153cf8f66883a1aa16f550cc2e` |
| `zv902-wa140` | 358,176 | `3a1f310da2eff963133b0e3c8e08b1fdf5c73a4fffdbe71d723e00b86aa83e04` |
| `zv902-wa233` | 358,176 | `b0e566b5d1f6cab155114303d3daad0ee805ad289d7ea6d87d1f6605a0fc03f8` |
| `zv902-wa520` | 357,824 | `9c7408b94b0a3490809376cb9429c53daa43c2bf2d66b4e546c773eff01c99f2` |
| `zv902-wa521` | 359,008 | `ef4cb8203434bbc181b72b0d000421ae078ed367b29d9f2c23b409db09ec9ab2` |
| `zv902-wa530` | 255,168 | `fc71bd0333ebd7802a67798c7b2cc0068b4c5b69254600b29c63664714de4c88` |
| `zv902-wm1695` | 359,040 | `6269777a208a4b608b6cb8af41c98cc4494e4e4eecbc987b3f9bfd3f2eedd7a8` |
| `zv902-za530_lite` | 255,040 | `4b73af7013116029b399acc9f0abfa9e82b418a52070bf673a0e5f29dd5cc074` |
| G3 `1600` `universal` (new, 2026-12-20) | 251,680 | `8d99e0f34c9b73ece0d9acc8e20936a1750542ec97ac876a39ac17b866675a8d` |
| G3 `1600` `wa030` (new, 2026-12-20) | 251,680 | `6ac04c653be94873f4457c80835dd385d9ab211206452fd281ea00a9df56c168` |
| G3 `1600` `wa530` (new, 2026-12-20) | 251,392 | `14475f0814585d3032fba5b7b4c930118693ab95981dcf99b97f2b8cc71284d2` |

> **1600 update (2026-12-20):** the full G3 `01.00.16.00` radio pull added three
> new G3 DSP plaintexts (`universal`, `wa030`, `wa530`; rows above) to the ten
> covered images; the earlier `zv902-wa530` 255,168 B payload is still a
> historical `ddd-*`/1400-lineage variant, while 1600 `wa530` changed. All
> three new payloads parse as 66-record containers (44 type-1 / 21 type-2
> records, 2/6 segments, main 173,056/173,056/172,800 B) and carry a shared
> 1,312 B loader at `0x73340000` (`sha256 e3335f60…`, 10 bytes different from
> the `35eb2ce4…` loader of the eight 1400-lineage payloads; same decoded
> metrics). `universal`/`wa030` share main code and loader and differ by one
> type-2 byte at logical `0x549C`. Their record-aware, boundary-v2 and
> primary-v2 metrics are in [`g3-segmentation.md`](g3-segmentation.md) §7,
> [`g3-dsp-boundary-v2.md`](g3-dsp-boundary-v2.md) §4 and
> [`data/g3-dsp-1600-record-analysis.csv`](data/g3-dsp-1600-record-analysis.csv);
> decryption/index context is in
> [`../firmware/zv902-1600-radio.md`](../firmware/zv902-1600-radio.md).

All ten primary plaintext G3 images (plus the three new 1600 additions) are actually **DJI CEVA record containers**, not flat
16-bit images: each starts with 32-byte record headers (type, payload size, logical
address, five zero reserved words) followed by a type-0 terminator at EOF. Type-1
records coalesce into program-memory segments at logical addresses; type-2 records are
separate data-space segments. The earlier flat-file sweep used raw file offsets
(including the 32-byte headers and with line reversals anchored to the wrong origin)
and is superseded by the record-aware analysis below. The raw-file figures are kept
only in the local pre-record evidence set.

## 2. Record-aware disassembly coverage

Method: parse the record container, coalesce contiguous type-1 records into logical
segments (main `0x00000000` and loader `0x73340000`), concatenate each segment's payload,
unpack it as 16-bit little-endian cells, and call
`cevax.disassemble(cells, base=segment_address, show_nops=True)` from SDK commit
`71dff17`. Only type-1 code segments are counted; type-2 data segments (73,056 B for
`1400`, 193,344–193,376 B for the larger variants) are excluded from this table.
The 1,312-byte loader segment at `0x73340000` is byte-identical in all ten images
(SHA-256 `35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3`) and
decodes to 442 entries (291 recognized, 151 unknown `.cells`, 10 calls, 21 branches,
8 returns). Recognized entries include zero-filled words decoded as
`SC.adds r0,#0,r0`; the zero-decoded column shows how much of that count is padding/data,
not code.

| Image | Type-1 segments | Cells | Linear entries | Recognized entries | Cells consumed | Unknown `.cells` | `nop` | Zero-decoded entries |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| G3 `1400` live / `1600` | 2 | 89,936 | 75,212 | 21,857 | 36,581 | 53,355 | 6,350 | 859 |
| `zv902-base` | 2 | 80,800 | 67,427 | 19,393 | 32,766 | 48,034 | 4,846 | 850 |
| `zv902-wa020` | 2 | 89,584 | 74,937 | 21,769 | 36,416 | 53,168 | 6,324 | 840 |
| `zv902-wa140` | 2 | 80,976 | 67,571 | 19,421 | 32,826 | 48,150 | 4,851 | 841 |
| `zv902-wa233` | 2 | 80,976 | 67,571 | 19,421 | 32,826 | 48,150 | 4,851 | 841 |
| `zv902-wa520` | 2 | 80,800 | 67,427 | 19,393 | 32,766 | 48,034 | 4,846 | 850 |
| `zv902-wa521` | 2 | 81,360 | 67,935 | 19,471 | 32,896 | 48,464 | 4,852 | 848 |
| `zv902-wa530` | 2 | 90,000 | 75,256 | 21,872 | 36,616 | 53,384 | 6,354 | 851 |
| `zv902-wm1695` | 2 | 81,376 | 67,940 | 19,480 | 32,916 | 48,460 | 4,855 | 846 |
| `zv902-za530_lite` | 2 | 89,936 | 75,212 | 21,857 | 36,581 | 53,355 | 6,350 | 859 |

N3 `0900` `za530_lite` (122,400 cells / 44,286 recognized in
[`n3-live-verification.md`](n3-live-verification.md)) was measured before the record
container was identified. The live N3 plaintext
(`/home/lenny/Projekt/opendji-archive/artifacts/sparrow2-plaintext/dsp_bllk.bin`,
244,800 B) actually parses as the same record-container format (64 records: 43
type-1 + 20 type-2 + terminator, type-1 main 168,160 B at `0x0` plus the same
1,312 B loader `35eb2ce4…` at `0x73340000`; 84,736 code cells). The record-aware
recount is now closed and kept separate from the G3 table: 70,691 linear entries
= **20,265 recognized + 50,426 unknown `.cells`**; 1,964 calls, 1,625 branches,
120 loops, 320 returns, 668 stack ops; 358 in-code primary call/vector targets,
1,237 branch-only, 59 out-of-code, 15 vector stubs (identical addresses/targets
to G3), 254/103/1 primary entry start/unknown/missing (`in-code`); loader 451
entries / 282 recognized / 169 unknown / 10 calls / 21 branches / 8 returns.
See [`n3-live-verification.md`](n3-live-verification.md) §4 and
[`data/n3-dsp-record-analysis.csv`](data/n3-dsp-record-analysis.csv). The
earlier N3 flat-file table is superseded.

For the G3 `1400` image, 14,648 recognized entries are neither zero-decoded nor `nop`.
Most common decoded mnemonics (including the `||` parallel prefix): `SC.adds` 3,450,
`nop` 6,350, `SC.mov` 2,536, `||` 2,423, `S.mov` 1,110, `LS0.st{dw}` 980,
`SQ.brr{t,ext}` 879, `LS0.ld{dw}` 429, `S.shift{dw,ar}` 383, `LS0.push` 339,
`LS0.pop` 334, `SQ.ret` 323, `SQ.call{t}` 221, `S.shift{dw,lg}` 214, `S.and` 169.
The main type-1 segment alone is 178,560 bytes (`0x0`–`0x2B980`, 44 records); all ten
variants have the same two type-1 segments (main plus loader at `0x73340000`).

### Vector table and entry checks

Record-aware decoding gives 15 `SQ.brr` vector-table stubs in the `0x0`–`0x2FF`
region, identical across all ten images:

| Logical offset | Decoded instruction |
|---:|---|
| `0x00` | `SQ.brr{t,ext} 0x2D0` (reset target decodes as `.cells` at `0x2D0`) |
| `0x20` | `SQ.brr{t} 0x20` (self-branch) |
| `0x40` | `SQ.brr{t,ext} 0x5E4` |
| `0x60` | `SQ.brr{t,ext} 0x5E8` |
| `0x80` | `SQ.brr{t,ext} 0x6484` |
| `0xC0` | `SQ.brr{t} 0xC0` (self-branch) |
| `0x100` | `SQ.brr{t} 0x100` (self-branch) |
| `0x140` | `SQ.brr{t,ext} 0x68A6` |
| `0x180` | `SQ.brr{t,ext} 0x68AA` |
| `0x1C0` | `SQ.brr{t} 0x1C0` (self-branch) |
| `0x200` | `SQ.brr{t,ext} 0x5EC` |
| `0x240` | `SQ.brr{t,ext} 0x618` |
| `0x280` | `SQ.brr{t,ext} 0x644` |
| `0x2C0` | `SQ.brr{t} 0x2C0` (self-branch) |
| `0x2E4` | `SQ.brr{t,ext} 0x322,?prg0` (predicated; followed at `0x2EC` by the first bootstrap instructions) |

The reset target `0x2D0` starts with `.cells F9CC FCA3 8731 8146` (unknown SDK
encodings), then `nop` at `0x2D8`, `.cells C9D4 C420 3943`, `nop` at `0x2E0/0x2E2`,
and branches at `0x2E4` to `0x322`. The loader segment at `0x73340000` is called from
the reset path (`SQ.callr{t,ext} 0x733403C2` at `0x312`), which corroborates the SDK's
G3 cold-boot loader address. The high unknown `.cells` count is expected: the image
mixes code with data/constants and padding, unknown encodings are printed as `.cells`,
and `0x0000` decodes as a valid instruction only because the opcode exists. Code/data
segmentation inside the main type-1 segment is still open.

## 3. G3 silicon observations added by the updated SDK

The updated reference repository documents the following [device] observations from
Sparrow2 / Goggles 3 silicon (third-party evidence, not re-run on our hardware):

- **Cold DSP boot from `0x73340000`:** a standalone loader that sets `modg = 0x1B`, points
  `sp` into local DMEM at `0x7EFFC`, initializes the vector unit (`vux`, `stride0/1`,
  `vps0/vmsn0`), and loads PMEM/DMEM through PDMA (`0x08/0x0C/0x10`) and DDMA
  (`0x1C/0x20/0x24`) runs cleanly without vendor CPM `0x530..0x590` writes.
- **DMA wait loop in `pack` layout:** `SC.in{dw,cpm}` to `SC.tsts{bit}` requires distance 7
  (6 NOPs); at distance 4 `SC.tsts` reads the stale value and can exit before the DMA finishes.
- **Vector latencies:** `VA.vmpyxp{8op,conj}` to `LS0.vstdw` needs distance 4; to
  `VB.vadd16`/`vsub16` needs distance 5 (at distance 4 the VB result is 0/stale).
- **Post-increment hazard:** pointer post-increment `(rN)+` to the next use is distance 1,
  except `SC.adds rN,#imm,rN` requires distance 2.
- **Local stack:** wide vector spills/restores via `[sp]` must point `sp` into local data
  memory (`0x00000`–`0x7FFFF`, e.g. `0x7EFFC`).

These updates are reflected in [`core.md`](core.md), [`pitfalls.md`](pitfalls.md),
[`vector.md`](vector.md) and [`tooling.md`](tooling.md).

## 4. What remains open

- No DSP instruction was executed by us; the G3 silicon observations above are EXTERNAL.
- Record-aware code/data segmentation, primary-function classification,
  unknown-cell patterns, lead-width validation and exact/bit-14/width-aware/resync
  boundary analysis are reported in [`g3-segmentation.md`](g3-segmentation.md);
  the three new 1600 payloads have the same boundary-v2/primary-v2 heuristic
  metadata ([`g3-dsp-boundary-v2.md`](g3-dsp-boundary-v2.md) §4). Full
  function-body recovery (93/361 `g3-1400-live` in-code primary entries still
  undecodable at the first cell after bit-14 fallback, 74 after width-verified opaque
  traversal, 8 after optimistic resync; resync bodies are heuristic bounds) and
  execution remain open.
- Ghidra still has no CEVA-X processor; the reference SDK is the disassembler/ground truth.
- The G3-specific load address is corroborated by the container: the type-1 loader
  segment is mapped at `0x73340000` in every plaintext G3 image, matching the SDK
  cold-boot address; the earlier `0x73200000` reference is not the DSP program-memory
  load address.
