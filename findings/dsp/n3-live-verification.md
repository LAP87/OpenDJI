# Live N3 Verification (2026-12-15)

What we checked ourselves against a Goggles N3 unit (`e3t_zv300`) and against the
local N3/G3 firmware archives. All device actions were read-only except enabling the
session ADB composition (volatile, no partition writes).

---

## 1. Live target

| Item | Value |
|---|---|
| USB product | `Goggles_N3` (`2ca3:0020`, MI4 DUML pipe) |
| Firmware identity | `01.00.0900`, build `29024`, `e3t_zv300-userdebug 9 PD1A.180720.031 29024 test-keys` |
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
| Container | `IM*H` v2, `auth=PRAK`, `enc=TBIE`, type `TBLD`, name `dsp`, 1 chunk |
| Header / signature / payload | 224 / 384 / 244,800 B |
| Chunk | `BLLK` offset 0, size `0x0003bc40`, attributes 0 |
| Container `entry` bytes / BLLK address | `0x73200000` |
| `plain_cksum` | `0xeb6d6606` |
| `encr_cksum` | `0x5de24ff0` |

Decrypted payload (local archive, not committed):
`dsp_bllk.bin`, 244,800 B,
SHA-256 `b1b0892e62a2e37c89ad0a27ac0712d62c9768349c77e50bdd41ea90cf156eda`.
Its 32-bit word sum is **`0xeb6d6606`**, matching the container's `plain_cksum` exactly.
The size and checksum support a match. A 32-bit sum alone cannot establish byte identity.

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

The 15 vector-table `SQ.brr` stubs and the record-aware reset/entry sequence are shared; the
bodies diverge from `0x361` onward. This independently supports the SDK's claim that the
same core and memory map are present on G3, while confirming that the two builds are
distinct releases.
The live G3 `01.00.1400` plaintext in the local archive is byte-identical to this G3
`01.00.1600` plaintext (same SHA-256); see [`g3-verification.md`](g3-verification.md).

## 4. Live N3 image disassembly check (record-aware, 2026-12-20)

The earlier flat-file sweep decoded the 64 CEVA record headers and 20 type-2 data
records as if they were one continuous 16-bit stream, so its addresses and counts are
superseded. Re-running the record-aware parser ([`g3-segmentation.md`](g3-segmentation.md))
on the live plaintext `dsp_bllk.bin` (SHA-256 `b1b0892e…`, 244,800 B) gives:

| Record-aware metric | Value |
|---|---:|
| Container records | 64 (43 type-1, 20 type-2, terminator) |
| Type-1 segments | 2: main `0x00000000` 168,160 B (42 records) + loader `0x73340000` 1,312 B |
| Type-2 segments | 5 (73,280 B total: `0x0`, `0x2400`, `0x15200`, `0x7F000`, `0x733EF000`) |
| Loader SHA-256 | `35eb2ce4190da3bb9ac44a7721106aeafa234e6dc8d0da6f57e501cbbf1b6bf3` |
| Code cells | 84,736 |
| Linear entries (`show_nops=True`) | 70,691 = **20,265 recognized + 50,426 unknown `.cells`** |
| `nop` / raw zero cells | 5,087 / 3,085 |
| Calls / branches / loops / returns / stack ops | 1,964 / 1,625 / 120 / 320 / 668 |
| Unique in-code call targets / out-of-code call refs | 343 / 150 |
| Target rows | 1,654 = 358 in-code primary call/vector + 1,237 branch-only + 59 out-of-code |
| Vector stubs | 15 (same addresses/targets as every G3 image) |
| In-code primary entries | 254 recognized / 103 unknown / 1 mid-linear (`entry_cells`/missing) |
| Loader segment | 451 entries / 282 recognized / 169 unknown / 10 calls / 21 branches / 8 returns |

Full row: [`data/n3-dsp-record-analysis.csv`](data/n3-dsp-record-analysis.csv). The old
flat-file figures (122,400 cells / 44,286 recognized / 64,058 unknown / 108,344 decoded
entries) are superseded and not used here; the record-aware checks are:

| Check | Live N3 `0900` result |
|---|---|
| Vector table (`0x0`–`0x2FF`) | 15 `SQ.brr` stubs identical to G3: `0x00→0x2D0`, `0x20→0x20` (self), `0x40→0x5E4`, `0x60→0x5E8`, `0x80→0x6484`, `0xC0→0xC0` (self), `0x100→0x100` (self), `0x140→0x68A6`, `0x180→0x68AA`, `0x1C0→0x1C0` (self), `0x200→0x5EC`, `0x240→0x618`, `0x280→0x644`, `0x2C0→0x2C0` (self), `0x2E4→0x322,?prg0` |
| IRQ vector at P `0x80` | `SQ.brr{t,ext} 0x6484` |
| Reset target `0x2D0` | `.cells F9CC FCA3 8731 8146`, `nop` at `0x2D8`, `.cells C9D4 C420 3943`, `nop` at `0x2E0`/`0x2E2`, predicated `SQ.brr{t,ext} 0x322,?prg0` at `0x2E4` |
| Early bootstrap | `0x2EC S.mov{u} #0x7FC,a4`; `0x2F4 S.mov #0x733F4800,a2`; `0x2FC M0.add a4,a2,a4`; `0x306 SC.mov a4,sp`; calls at `0x30A→0x486E`, `0x312→0x733403C2` (loader), `0x31A→0x4684`; entry `0x322` calls `0x4726` |
| SDK self-test | `python3 tests/test_sdk.py` → `simulated 10 examples / OK` |

We also spot-checked the G2 Pigeon `dsp_X164.bin` with the same disassembler: it
decodes into the same instruction vocabulary and reset-stub style, but uses a different
container and address map. That is offline evidence only; no G2 live test was done here.

## 5. What was *not* verified on hardware

- **No DSP instruction was executed by us.** Getting code into the DSP and starting it is
  explicitly out of scope for the SDK, and our existing finding says the internal DSP is
  not reachable for our own code
  ([`../FINDINGS_LOG.md`](../FINDINGS_LOG.md) "Internal DSP demod is not reachable").
- The `[device]` tags in [`isa.md`](isa.md), [`pitfalls.md`](pitfalls.md),
  [`vector.md`](vector.md) and [`examples.md`](examples.md) are the reference author's
  N3/G3 results, not re-run by us.
- `0x4500131F` (version register) was not read live; it is from the source's device run.
- The live N3 image's exact `.cells` regions/function-body semantics are not classified
  yet; record-aware segmentation, call/function-target map and primary entry
  classification are closed (see §4).
- The G2 Pigeon X164/X450/X451 live test and the address reconciliation (`0x73200000` vs
  `0x20730000`) remain open.

## 6. Reproduce the offline checks

Given the archived container and plaintext payload in the current directory,
compare their hashes with §2 and inspect the container from the OpenDJI root.

```sh
sha256sum dsp.img dsp_bllk.bin
python3 tools/pigeon/pigeon_unpack.py list dsp.img
python3 - <<'PY'
from pathlib import Path
from struct import iter_unpack
payload = Path("dsp_bllk.bin").read_bytes()
assert len(payload) == 244800
assert sum(word for word, in iter_unpack("<I", payload)) & 0xffffffff == 0xeb6d6606
PY
```

The [SDK](README.md#reference-tree-and-licence) self-test runs separately
from its own repository. Firmware images are excluded from this repository.
