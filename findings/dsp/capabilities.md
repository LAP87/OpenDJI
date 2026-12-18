# CEVA-X DSP Capabilities and Performance — What We Want to Use

**Scope:** what the N3/G3 Sparrow2 CEVA-X DSP can do, what the measured numbers are,
what is still missing before OpenDJI can use it, and the candidate uses in our SDR stack.
**Evidence:** measured values are marked **[device]** (reference SDK tests, third-party);
derived numbers are marked **[derived]**; static/stock-image facts are **[static]**.
See [`README.md`](README.md), [`core.md`](core.md), [`vector.md`](vector.md),
[`pitfalls.md`](pitfalls.md), [`n3-observations.md`](n3-observations.md) for the source
details.

---

## 1. Performance at a glance

| Resource | Capability | Evidence |
|---|---|---|
| Core / issue rate | ~0.8–0.87 G packets/s, about one packet per cycle; VLIW packet can hold instructions from different units (`SQ`, `SC`, `S`, `L`, `M0`, `M1`, `LS0`, `LS1`, `VA`, `VB`, `VM`); four scalar instructions in one packet cost one packet time | [device] |
| Scalar ALU/MAC | 32-bit integer scalar side; two multiply/ALU units (`M0`, `M1`) with signed 16×16→32 MAC/multiply and byte-lane multiply; shifts, logic, predicates, 32-bit loads/stores | [device] |
| Vector width | Two vector units, 8×32-bit elements each = **16 32-bit lanes** across a register; `{8op}` gives 16×32-bit results; 64-byte vector load/store per instruction | [device] |
| Vector complex multiply | `VA.vmpyxp{8op,conj}`: **16 packed int16 complex products per instruction** (all 8 elements of both units); configurable right shift (`vps0`), floor/wrapping, no saturation at `vsatmod=0x0F`; real 16×16→32 multiply also available (`VA.vmpy`) | [device] |
| Vector ALU | 16-bit and 32-bit add/sub, xor/and, shifts (`ar`/`lg`), fill, moves; 32-bit add/sub wrap | [device] |
| Vector throughput | Vector instruction packet costs the same as a scalar packet; vector instructions run back-to-back in `pack` layout and inside `SQ.bkrep` loops; a heavy packet `VB.vadd32 \|\| M0.add \|\| LS0.vlddw \|\| LS1.vlddw` cost ~2 packet times | [device] |
| Memories | 256 KiB program memory (`0x00000`–`0x3FFFF`); **512 KiB data memory** (`0x00000`–`0x7FFFF`); external bus via DMA | [device] |
| DMA | Background program DMA (`cpm 0x08/0x0C/0x10`) and data DMA (`cpm 0x1C/0x20/0x24`); **~2.3 GB/s external→DMEM**, **~3.3 GB/s DMEM→external**; runs while the core computes | [device] |
| Code fetch | Core PMEM ~0.8–0.87 G packets/s; external-memory code fetch is ~8× slower (~38 ns per 16-byte line plus ~0.26 µs per loop pass) — copy hot code into PMEM with PDMA | [device] |
| Loop control | Zero-overhead-style `SQ.bkrep` hardware loop, `lci0+1` passes (low 16 bits); two packets after the loop body always execute per pass | [device] |
| Interrupts | GIC-400 at `0x50080000` (288 IDs, one CPU interface), IRQ vector P `0x80`, `SQ.trap3` P `0x2C0`; masks/pending via `modp`/`modpb` | [device] |
| Stock firmware features | Cellular-style OFDM L1 PHY: PDSCH/RACH/BEACON sync, DAGC, SRS, BCH/RS decoding, FFT sizes **64–8192**, CP ladders; shared O4 algorithm family with Pigeon DSPs | [static] strings/tables in the N3 `dsp_BLLK` |

Derived peak rates (assuming one independent vector instruction per packet at 0.85 G
packets/s; not measured in a real kernel):

- `VA.vmpyxp{8op,conj}`: up to **~13.6 G packed int16 complex products/s** [derived].
- Vector ALU `{8op}`: up to **~13.6 G 32-bit lane-ops/s** [derived].
- Vector load/store: up to ~54 GB/s aggregate at 64 B/packet × 0.85 G packets/s
  [derived], bounded by DMEM ports/actual packet cost.
- Scalar MACs: two 16×16→32 units, ~1.7 G MAC/s aggregate [derived].

These are upper bounds from the documented issue width. Real kernel throughput is lower
because of latencies (1–5 packets, no interlocks), limited decoder coverage and
memory-port costs; benchmark on the core once a loader path exists.

## 2. Why it is attractive for our SDR work

The host-side analog path is expensive (A55 cores at 90–95 % when decoding FM-CVBS;
see [`../sdr/cpu-budget-and-fast-path.md`](../sdr/cpu-budget-and-fast-path.md) §7).
The DSP is a dedicated integer vector engine on the same radio die, with:

- fixed-point complex multiply and vector add/sub/shift for mixers, FIR filters,
  correlators, FFT stages, channel estimation and antenna combining;
- 64-byte vector load/store + background DMA for double-buffered streaming;
- hardware loops for tight streaming kernels;
- a stock firmware that already contains OFDM sync/FFT/BCH/RS routines (features we
  could study or possibly invoke if the L1C/IPC contract is mapped).

Candidate workloads if we can execute our own code: continuous **15.36 MSPS FM-CVBS
demodulation** (discriminator, sync/AGC, decimation), FFT/waterfall, 2×2 antenna
combination/diversity, and O4/L1-PHY helper kernels. In analog mode the radio is tuned
away from the O4 link, so the stock DSP is likely lightly loaded and would be free
capacity if ownership can be arranged.

## 3. Hard limits and pitfalls

- **Integer only:** no usable floating point; all kernels must be fixed-point/int16/int32.
- **No interlocks:** early reads return stale values (or 0 in some VB paths); manual
  spacing 1–5 packets depending on producer/consumer; simulator flags scalar hazards.
- **Incomplete decode:** SDK `71dff17` recognizes 142,553 entries / 240,301 cells of
  592,688 true type-1 code cells; 352,387 `.cells` remain unknown across the seven N3
  variants (mixing unknown opcode heads and operand/extension cells). Local conservative
  extensions reduce this to 333,554 `.cells` on SDK `4f6afae`; many instruction families
  (vector predication, some loads/stores, `VA.vmpy` latency, `vcmp`, etc.) are still open.
- **No usable cycle counter:** profiler registers read 0; latency numbers come from
  targeted tests.
- **Packet/loop traps:** `SQ.bkrep` tail rule, hidden predicates on `SQ.mov`, bit-14
  packet-continuation on some forms, `0x3Dxx` fetch-line crossing headers; some packets
  cost 2 packet times.
- **Store saturation** defaults on (`S.mov #0x1B,modg` required for full 32-bit words).
- **Hazards:** never write CPM `0x250` low power mode without a wake source; avoid live
  DMEM words used by stock state (`0x14`–`0x3C`, `0x0220`, `0x0228`, `0x0420`–`0x0428`,
  `0x0620`); bus reads during DMA can stall; external code is ~8× slower.
- **Memory/clock:** 512 KiB DMEM limits very large FFTs/buffers (larger data must stay
  in external memory and be streamed by DDMA).

## 4. What is missing before we can actually use it

1. **No loader/start path for our own code on N3.** The `dsp.img` is a boot-verified
   `TBIE` container; LK can stage/decrypt the stock image and dump RAM, but we have no
   path to place arbitrary code in PMEM/DMEM and start/own the core. The SDK explicitly
   leaves loading out of scope.
2. **G3 cold-boot sequence is not yet ported/verified on N3.** The updated SDK documents
   a standalone loader at external `0x73340000` (G3 silicon) that sets `modg=0x1B`,
   `sp=0x7EFFC`, vector setup and loads PMEM/DMEM via PDMA/DDMA without vendor CPM
   writes. On N3 nothing equivalent has been run by us, and the reset/kickoff path
   (LK dispatch table bytes cover CP/AP/L1C/SCP, not an obvious DSP entry) is open.
3. **Address reconciliation is open.** Container entry/chunk address `0x73200000`,
   SDK G3 cold-boot loader address `0x73340000`, old note `0x20730000`, and local
   M7-visible DSP buffers `0x733e0000..0x733f4800` are not yet tied to one memory map.
4. **Stock-firmware reuse is unmapped.** `ipc.bin` defines 25 shared IPC queues across
   AP/CP/L1C/DSP and L1C controls the DSP, but no documented callable interface to the
   stock DSP routines exists yet. Using them would require mapping the L1C↔DSP/IPC
   contract (or a compatible ABI), which is a separate reverse-engineering task.
5. **Tooling gaps.** The encoder/decoder covers the documented scalar/vector subset and
   simulator only scalar code; full production kernels would need more ISA coverage
   (and ideally a small cycle-accurate model/trace).

## 5. Practical next steps

- **If the goal is our own kernels:** prototype the N3 volatile loader path first
  (verify address map and core kickoff/release, then PDMA/DDMA load a small `halt`/
  return marker and read back DMEM from the M7/LK). Use the G3 cold-boot sequence as the
  starting template; keep it read-only/volatile until proven.
- **If the goal is stock DSP features:** map the L1C↔DSP IPC queues and command/response
  ABI in `l1c`/`dsp` images; look for existing sync/FFT routines and whether L1C can be
  asked to run them from the AP hook while in analog mode.
- **Either way:** build kernels against the fixed-point/int16 complex vector primitives
  and measure on hardware; do not assume float or unverified instructions.
