# Live N3 Verification (2026-12-15)

> **2026-12-27 update (third-party):** Tinkerglass PR #64 (`MangoLambda:pr/n3-mrc-engine`
> @ `1c2207bb`, closed, branch kept) reports live custom-code execution on an N3
> `01.00.0900` DSP via an L1C2 reset trampoline and an `MRS1` 4-antenna MRC worker,
> with KAT/STOP and CPU fallback. Our own checks below remain read-only and did not
> execute DSP code. See [`n3-ceva-analog-offload.md`](n3-ceva-analog-offload.md).

What we checked ourselves against the user's Goggles N3 (`e3t_zv300`) and against the
local N3/G3 firmware archives. All device actions were read-only except enabling the
session ADB composition (volatile, no partition writes).

---

## 1. Live target

| Item | Value |
|---|---|
| USB product | `Goggles_N3` (`2ca3:0020`, MI4 DUML pipe) |
| Firmware identity | `01.00.0900`, build `29024`, `e3t_zv300-userdebug 9 PD1A.180720.031 29024 test-keys` |
| Session shell | `uid=0(root)`, `context=u:r:su:s0` (enabled via the documented `19/31` `dji_blackbox` `foo;sh /data/dji/boot-adb.sh` path) |
| Die identity | `00/01` read-only reply `zv300_gls rc Ver$`, `TM field 05` = `Sparrow`, cp state `07` = Search |
| Read-only `dsp.img` | `/vendor/modem_firmware/sparrow2/dsp.img`, 245,408 B |

No partition, `/system`, `/vendor`, OTP or boot area was written. The ADB session is
reversible by power cycling.

## 2. Live `dsp.img` integrity

The pulled device image matches the local archive copy byte for byte:

| Item | Value |
|---|---|
| SHA-256 | `bcf07066e703ed00a18ffc0e7c065084b82b7a358655a2ebb770ec4f20fcc748` |
| Size | 245,408 B |
| Identical local copies | `opendji-archive/artifacts/sdr-research/sparrow2-fw/dsp.img`; `.../za530_lite/dsp.img` |
| Container | `IM*H` v2, `auth=PRAK`, `enc=TBIE`, type `TBLD`, name `dsp`, 1 chunk |
| Header / signature / payload | 224 / 384 / 244,800 B |
| Chunk | `BLLK` offset 0, size `0x0003bc40`, attributes 0 |
| Container `entry` bytes / BLLK address | `0x73200000` |
| `plain_cksum` | `0xeb6d6606` |
| `encr_cksum` | `0x5de24ff0` |

Decrypted payload (local archive, not committed):
`opendji-archive/artifacts/sparrow2-plaintext/dsp_bllk.bin`, 244,800 B,
SHA-256 `b1b0892e62a2e37c89ad0a27ac0712d62c9768349c77e50bdd41ea90cf156eda`.
Its 32-bit word sum is **`0xeb6d6606`**, matching the container's `plain_cksum` exactly.
This proves the archived plaintext is the exact decrypted `BLLK` from the live N3 `0900`
unit, not a different build.

**Address note.** The live container `entry` and `BLLK` chunk address are both
`0x73200000`. Earlier OpenDJI notes (`findings/sdr/sparrow2-firmware-map.md` §1/§3.6)
listed `0x20730000` as the DSP load address; that value is not present in the live
container metadata. Reconcile the two address spaces before relying on either as the
core's program-memory load address.

## 3. N3 ↔ G3 built-image comparison

The G3 `01.00.1600` plaintext `dsp_BLLK.bin` from `EklavyaSehraway/FreeFPV`
(`work/g3-sparrow2-plaintext-20261210T200248Z/`) has:

| Item | G3 `1600` | N3 `0900` (live) |
|---|---|---|
| Size | 255,040 B | 244,800 B |
| SHA-256 | `7d2e69901d2ea85a7e6bfcfff617315cd75fb29d950b46d2159a30ed77adef61` | `b1b0892e...` |
| First bytes | `0100 0000 0010 0000` then zeros | same |
| First `0x300` bytes | **identical** (all vector-table stubs and first code) | identical |
| First differing byte | offset `0x361` | — |
| Differing bytes in common prefix | 186,771 of 244,800 | — |

The 14 vector-table stubs and the reset/entry sequence are shared; the bodies diverge from
`0x361` onward. This independently supports the SDK's claim that the same core and memory
map are present on G3, while confirming that the two builds are distinct releases.

## 4. Live N3 image disassembly check

Using the reference SDK (`cevax.disassemble` with memory-order cells, base 0):

| Metric | Value |
|---|---|
| Cells (16-bit) | 122,400 |
| Decoded entries (`show_nops=True`) | 108,360 |
| Recognized instructions | 44,270 |
| Cells consumed by recognized instructions | 58,310 |
| Unknown cells printed `.cells XXXX` | 64,090 |
| `nop` entries | 5,087 |
| Raw zero cells `0x0000` (decoded as `SC.adds r0,#0,r0`) | 25,217 (23,003 decoded entries) |
| Other recognized instruction entries | 16,180 |

Most common non-zero recognized mnemonics: `SC.mov` 3,001 · `S.mov` 1,190 ·
`SQ.brr{t,ext}` 1,118 · `LS0.st{dw}` 1,037 · `SQ.call{t,ds1}` 659 · `SQ.call{t}` 579 ·
`LS0.ld{dw}` 448 · `S.shift{dw,ar}` 439 · `SQ.call{t,ds4}` 375 · `SQ.call{t,ds2}` 337 ·
`LS0.push` 336 · `LS0.pop` 332 · `SQ.ret` 320 · `SQ.mov` 147 · `SQ.bkrep` 120 ·
`VB.vlbf` 55. Vector load/store/ALU forms are present as well.

The high `.cells` count is expected: the image mixes code with data/constants and the
encoder deliberately prints unknown encodings as `.cells`; it is not a claim that 52% of
instructions are undecodable. Zero-filled regions decode as a valid instruction
(`0x0000` = `SC.adds r0,#0,r0`) only because the opcode exists, and should not be read as
real code.

Checks that matched the documentation on the live N3 image:

| Check | Live N3 `0900` result |
|---|---|
| Reset/first stub | logical `0x20`: `SQ.brr{t,ext} 0x2F0` |
| Vector-table layout | stubs at `0x20, 0x40, 0x60, 0x80, 0xA0, 0xE0, 0x120, 0x160, 0x1A0, 0x1E0, 0x220, 0x260, 0x2A0, 0x2E0` |
| IRQ vector at P `0x80` | `SQ.brr{t,ext} 0x608` (matches CORE.md IRQ entry P `0x80`) |
| `SQ.trap3` P `0x2C0` | zero-filled in this build; `0x2E0` is a self-branch stub |
| Early entry code | `0x304 SQ.brr{t,ext} 0x342,?prg0`; `0x30C S.mov{u} #0x7FC,a4`; `0x314 S.mov #0x733F4800,a2`; `M0.add a4,a2,a4`; `SC.mov a4,sp`; calls 0x488E / 0x733403E2 / 0x46A4 / 0x4746 |
| Segment re-encode | 18 decoded instructions in `0x300`–`0x35E` re-encode byte-identically; 0 mismatches |
| SDK self-test | `python3 tests/test_sdk.py` → `simulated 10 examples / OK` |

We also spot-checked the G2 Pigeon `work/fw/dsp_X164.bin` with the same disassembler: it
decodes into the same instruction vocabulary and reset-stub style, but uses a different
container and address map. That is offline evidence only; no G2 live test was done here.

## 5. What was *not* verified on hardware

- **No DSP instruction was executed by us.** Getting code into the DSP and starting it is
  explicitly out of scope for the SDK, and our existing finding says the internal DSP was
  not reachable for our own code ([`../FINDINGS_LOG.md`](../FINDINGS_LOG.md) "Internal DSP
  demod is not reachable"). A public third-party bench PR (#64, closed 2026-12-27) later
  demonstrated volatile custom-code execution on N3 `0900` through an L1C2 trampoline;
  it is not our live run and does not change the read-only status of the checks here —
  see [`n3-ceva-analog-offload.md`](n3-ceva-analog-offload.md).
- The `[device]` tags in [`isa.md`](isa.md), [`pitfalls.md`](pitfalls.md),
  [`vector.md`](vector.md) and [`examples.md`](examples.md) are the reference author's
  N3/G3 results, not re-run by us.
- `0x4500131F` (version register) was not read live; it is from the source's device run.
- The live N3 image's `.cells` regions and data/code boundary are not classified yet; that
  is the next static step.
- The G2 Pigeon X164/X450/X451 live test and the address reconciliation (`0x73200000` vs
  `0x20730000`) remain open.

## 6. Reproduce the read-only checks

```sh
# identity / firmware (read-only DUML)
cd tools/duml && python3 -m duml version --target identity

# pull the live DSP container and compare to the archive copy
adb pull /vendor/modem_firmware/sparrow2/dsp.img /tmp/dsp.img
sha256sum /tmp/dsp.img
python3 tools/pigeon/pigeon_unpack.py list /tmp/dsp.img

# check the archived decrypted payload against the container plain_cksum
python3 - <<'PY'
import sys; sys.path.insert(0, 'tools/pigeon')
import pigeon_unpack as pu
b = open('/home/lenny/Projekt/opendji-archive/artifacts/sparrow2-plaintext/dsp_bllk.bin','rb').read()
print(hex(pu._sum32(b)))   # expect 0xeb6d6606
PY

# assemble/disassemble self-test (reference tree)
cd references/repos/E420Z/Dji-N3-ceva-x-dsp-sdk-asm-dsm && python3 tests/test_sdk.py
```
