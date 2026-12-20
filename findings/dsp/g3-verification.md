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

All are 16-bit little-endian memory-order images padded to whole 16-byte lines.

## 2. Disassembly coverage

Method: `cevax.disassemble(cells, base=0, show_nops=True)` from SDK commit `71dff17`.
Recognized entries include zero-filled words decoded as `SC.adds r0,#0,r0`; the
separate zero-cell column shows how much of that count is padding/data, not code.

| Image | Cells | Decoded entries | Recognized entries | Cells consumed | Unknown `.cells` | `nop` | Zero cells | Zero decoded entries |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| G3 `1400` live / `1600` | 127,520 | 112,813 | 45,889 | 60,596 | 66,924 | 6,350 | 25,340 | 23,012 |
| `zv902-wa020` | 127,184 | 112,549 | 45,819 | 60,454 | 66,730 | 6,324 | 25,331 | 23,012 |
| `zv902-wa140` | 179,088 | 165,695 | 104,075 | 117,468 | 61,620 | 4,851 | 85,783 | 83,662 |
| `zv902-wa233` | 179,088 | 165,695 | 104,075 | 117,468 | 61,620 | 4,851 | 85,783 | 83,662 |
| `zv902-wa520` | 178,912 | 165,553 | 104,042 | 117,401 | 61,511 | 4,846 | 85,784 | 83,670 |
| `zv902-wa521` | 179,504 | 166,084 | 104,151 | 117,571 | 61,933 | 4,852 | 85,819 | 83,684 |
| `zv902-wa530` | 127,584 | 112,843 | 45,903 | 60,644 | 66,940 | 6,354 | 25,337 | 23,000 |
| `zv902-wm1695` | 179,520 | 166,090 | 104,161 | 117,591 | 61,929 | 4,855 | 85,819 | 83,682 |
| `zv902-za530_lite` | 127,520 | 112,813 | 45,889 | 60,596 | 66,924 | 6,350 | 25,340 | 23,012 |
| N3 `0900` `za530_lite` (reference) | 122,400 | 108,344 | 44,286 | 58,342 | 64,058 | 5,087 | 25,217 | 23,003 |

For the G3 `1400` image, 16,527 recognized entries are neither zero-decoded nor `nop`.
Most common decoded mnemonics (including the `||` parallel prefix): `SC.adds` 26,569,
`nop` 6,350, `SC.mov` 3,002, `||` 2,421, `S.mov` 1,153, `LS0.st{dw}` 1,074,
`SQ.brr{t,ext}` 878, `LS0.ld{dw}` 473, `S.shift{dw,ar}` 443, `LS0.push` 339,
`LS0.pop` 334, `SQ.ret` 323, `S.shift{dw,lg}` 258, `SQ.call{t}` 220, `S.and` 216.

### Vector table and entry checks

All G3 images checked match the documented vector layout and the N3 image:

| Logical offset | Decoded instruction |
|---:|---|
| `0x20` | `SQ.brr{t,ext} 0x2F0` |
| `0x80` (IRQ) | `SQ.brr{t,ext} 0x608` |
| `0x2C0` (`SQ.trap3`) | zero-filled (`SC.adds r0,#0,r0`) |
| `0x2E0` | `SQ.brr{t} 0x2E0` (self-branch) |

The high unknown `.cells` count is expected: the image mixes code with data/constants and
padding, unknown encodings are printed as `.cells`, and `0x0000` decodes as a valid
instruction only because the opcode exists. Code/data segmentation is still open.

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
- Code/data segmentation, primary-function classification, unknown-cell
  patterns, lead-width validation and exact/bit-14/width-aware/resync boundary
  analysis are reported in [`g3-segmentation.md`](g3-segmentation.md); full
  function-body recovery (210/353 SDK-baseline primary entries still
  undecodable at the first cell, 206 with bit-14 fallback, 103 after
  width-verified opaque traversal; resync bodies are heuristic bounds) and
  execution remain open.
- Ghidra still has no CEVA-X processor; the reference SDK is the disassembler/ground truth.
- The G3-specific load address (`0x73340000` cited by the SDK vs `0x73200000` container
  entry in local findings) still needs reconciliation before any live use.
