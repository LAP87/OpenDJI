# G2 Pigeon DSP tracks — HaloOS-Core notes, image map and kernel budgets

[CEVA-X DSP](README.md) · [G2 Pigeon analog bench](../sdr/g2-pigeon-analog-rx-and-display.md) · [G2 analog guide](../../docs/guides/g2-analog.md)

**Date:** 2027-01-02. **Scope:** host/offline only — no device, ADB, RF, flash,
partition, `/system`, `/vendor` or `/cali` access. **Evidence labels:** `HOST`
(local scripts/emulator), `STATIC` (decrypted image/source analysis), `EXTERNAL`
(HaloOS-Core docs, Discord statements, reference SDK), `HYPOTHESIS` (not
measured on this G2). HaloOS-Core is MPL-2.0 with an "Incompatible With
Secondary Licenses" notice; its code was not copied into this MIT tree or the
AGPL mod. The reference CEVA-X SDK remains AGPL and reference-only.

## Context

On 2027-01-01 the HaloOS developer stated in the `tinkerglass` Discord
`#hardware-g2` channel that G2/Integra carry **three CEVA DSPs — one X1643 and
two XC4500 — plus two ARM cores** (G3 has one XC4500), that HaloOS performs
four-antenna fusion, demodulation and decode on the radio DSP, and that CEVA
tools are closed so a custom toolkit is needed. HaloOS-Core was released on
2027-01-01 (`shambler123/HaloOS-Core`, MPL-2.0) with `docs/DSP_CODING.md` and
the `tools/dsp_lab/dsp_lab.py` teaching model, but deliberately omits its radio
programs, images, analog decoder and DSP loader (the analog scripts and
helpers are placeholders).

## Tooling and measured CEVA-X rules (`EXTERNAL` + `HOST` + `STATIC`)

- `dsp_lab.py` runs cleanly (`lesson` exit 0, 600/600 self-tests); its naive
  schedule shows 34 early reads, the right schedule produces the reference in
  38 packets. It is a teaching model for 15 operations, not an emulator: it
  misses same-packet RAW hazards, some short-compare spellings, calls, loops,
  vectors, DMA and 40-bit/max/min semantics.
- New G2/X451 observations from HaloOS `DSP_CODING.md`: per-op minimal latencies
  (1/2/3/4 packets), 40-bit `a` registers and 40-bit `max`/`min`, 7-bit signed
  short compare (`0x40..0x7F` read as -64..-1), 6-bit signed load pointer step,
  `S.mov{u}` negative quirk (`-9` arrives as `0x7F7`), `SQ.mov aN,lci0` reads
  old through 5 packets / new from 6, two `M0.add/sub` encodings with 1 or 2
  packet latency, two vector loads in one packet cost 2 cycles, `retreg` call
  rule, loop-tail packets execute every pass (58 loops on X451), DMA waits need
  a limit, write data before the announcement counter, and local memory keeps
  its content across chip restarts.
- The reference N3/G3 CEVA-X decoder recognizes only **26.28 % of X164 cells,
  41.22 % of X450 and 43.80 % of X451** (za530; wm169 nearly identical). The
  live-verified X1643 compact forms (`0Axx`, `97B4/B5`, `0Dxx`, `08xx`, `00x0`,
  `97B9/B8`, `54xx/50xx`) are mostly `.cells` to the N3 decoder. G2 needs its
  own decoder additions, scheduler/simulator and regression fixtures; the
  documented X1643 type-26 injection cave (`0x116DB000`, ~0x80 B on wm169) is
  the only live oracle and was not exercised by this work.
- HaloOS-Core present files expose clean-room clues for P1 image/load model
  (`gpio0` reset, `0040→d00d→5002`, `brload bootarea.img`, fastboot flash
  sequence, `cp_analog_DJIHDR.img`, `rowd_add.cpio`), a gated IF7 TCP-8902
  CP-RAM debug helper (not shown to be a DSP loader), and 520-pixel row/scan/
  sound interfaces; actual images, loader code, `p1_rowd`/`p1_rows`, `hot.py`
  and `sim520.py` are absent.

## G2 Pigeon image map (`STATIC`)

- All three images are 32-byte-record packed: X164 249 records, X450 230, X451
  124; reset/vector/startup stubs identified.
- The shared 17-pointer RX table is at `X164 0xBFC8`, `X450 0x278C0`,
  `X451 0x2673C`; slots 8–11 are
  `[0xFAD40000, 0xFAD40000, 0xFAD9A000, 0xFADF4000]` — three distinct
  `0x5A000`-byte rings (four 1.5 ms IQ16 halves at 15.36 MSPS; slot 0/1
  aliases ring 0). No direct code immediates to those ring slots were found.
- X164 anchors: CP→X164 dispatch table `0x116D7A24` (615 entries, default
  `0x11421DAE`); CP type `0x1d`/`0x12` → `0x114212FE` → `0x1144149E`
  (AMT/RX-parameter config), CP sender `0x101A6FFC` (48-byte payload), CP task
  `X1643_HLC_RX` `0x100868A8` ICC channel 21; RF/DFE config
  `0x1140A16E..0x1140B210`; AGC overlay `0x11419652/0x11419A78` with call
  sites `0x35906/0x35912`; AMT/DPD `0x1143ED40..0x114408FE`; CPM init table
  `0x3F534` (`0x30C=0x282`, `0x36C..0x3A8` descriptors, `0x318` handshake).
- X450 is digital RX-PHY (FFT, sync, channel estimate, CA/antenna combining;
  strings at `0x115B0/0x18BBE/0x1A2FA/0x1B174/0x2012A/0x1190DE18`); X451 is
  TX-PHY plus RX demod/decode (`RxDemod 0xE70A/0xE748`, CRC `0x13266`). Both
  have stock executable overlays staged in shared SRAM (`X450 0xFAC6C000`,
  `X451 0xFAC6E000`, calling `0x370`).
- Stock images are digital OFDM, not analog MRC: no `cvbs/analog/video/ntsc/
  pal/520` strings, constants, or VA complex-multiply pattern was found.
  `0x0F801F00/0x0F800000` appear only as our hook scratch. N3-style data-DMA
  registers `0x1C/0x20/0x24` are absent from X164 stock code (matching the
  earlier live negative); X450/X451 have `B3B8/B3B9` CPM sites but no mapped
  loader/DMA.
- Type-26 entry `0x116D7A8C → 0x11421418`; type-96 entry
  `0x116D7BA4 → 0x11421C00 → 0x11421DAE`; cave `0x116DB000`. No verified
  runtime load/start path exists for X450/X451, and CP RTOS has no literal
  references to chunk staging `0x12804000/0x12A04000/0x12C04000` or boot status
  `0xFFFC1010/1014`; volatile LK container repack is live-validated only for
  RTOS/X164.

## Clean-room kernel prototypes and budgets (`HOST` + `STATIC`, G2 latencies `HYPOTHESIS`)

| Kernel | packets | % one 0.8 G pkt/s core @ 15.36 / 30.72 MSPS | notes |
|---|---:|---:|---|
| 4-antenna MRC complex int16 combiner | 1.094 pkt/sample | 2.1 % / 4.2 % | 33 body + 2 loop-tail packets per 32 samples; 416 B code; 40 KiB double buffer @1024; verified against Python ref (5 cases, 0 mismatch), SDK assembled/disassembled; vector semantics cross-checked. Conservative load-limited 2.6 % / 5.2 %. |
| Phase-I8 FM discriminator + 2:1 decimator | 7.75 pkt/sample tight; 14.5 safe | 14.9 % / 29.8 % tight; 27.8 % / 55.7 % safe | 192–256 B code; 4 KiB double buffer; verified with `cevax.sim.X` (ramp/wrap/random/zero/full-scale/prev-phase, 0 mismatch). |
| 31-tap complex channel FIR | 7.75 pkt/sample ideal | 14.9 % / 29.8 % | ~19 % / 39 % with 1.3× schedule overhead; scalar `M0.mac` exceeds one core. |
| CVBS luma/chroma + 520-px line decode | 2.5–12.5 pkt/px | 2.3–11.7 % | estimate for 20–100 MAC/px at 7.488 Mpx/s; 520-px YUV422 = 14.98 MB/s fits measured USB ceiling 27.6–28.9 MB/s; line-based latency ~0.06–0.13 ms. |

4-antenna int16 I/Q is 245.8 / 491.5 MB/s (10.7 % / 21.4 % of an N3/G3-class
2.3 GB/s DMA) and must stay internal to Pigeon; 30.72 MSPS phase-I8 is
30.72 MB/s and exceeds the measured USB ceiling. The blockers are architectural,
not arithmetic: no proven X450/X451 loader/start path, unverified Pigeon
data/program DMA and vector latencies, and the primary G2 quality blocker
remains CP SEARCH AGC/gain cycling and host USB/display throughput.

## Next safe experiments (not run; receive-only)

1. Freeze live-verified X1643 forms as decoder/assembler regression fixtures;
   mine za530↔wm169 differential corpora for missing XC4500 forms; build a
   clean-room per-core scheduler/simulator with the HaloOS rules above.
2. Offline-only comparison of MRC/FM/line-decode kernels against recorded
   phase-I8/IQ captures; then, only on owner-approved hardware, a bounded X1643
   "sign of life" counter/cave test preserving `g0/r4/a9`, tail-branching to
   `0x11420932`, with fresh bringup for cached code rewrites and Pigeon health
   checks. No TX, flash or partition writes.
3. Do not assume P1 IF7 CP-RAM writes reach DSP program/data memory; no
   documented X450/X451 injection surface exists yet.

## 2027-01-02 follow-up: custom decoder coverage, scheduler PoC and loader control flow

**Scope:** host/offline only (`HOST`, `STATIC`, `EXTERNAL`, `HYPOTHESIS`); no
device, ADB, RF, flash or partition writes. Clean-room tools and tiny kernel
artifacts are preserved under [`tools/pigeon/ceva/`](../../tools/pigeon/ceva/README.md);
machine-readable outputs are in
[`data/g2-pigeon-decoder-coverage.json`](data/g2-pigeon-decoder-coverage.json),
[`data/g2-pigeon-sim-sched-selftest.json`](data/g2-pigeon-sim-sched-selftest.json)
and [`data/g2-pigeon-kernel-artifacts.json`](data/g2-pigeon-kernel-artifacts.json).
HaloOS-Core was cloned at `19090aad` and matches the local mirror: only
`docs/DSP_CODING.md`, `dsp_lab.py` and placeholders exist; no loader, images,
compiler or analog script was omitted from the release.

- **Decoder coverage (`STATIC` + `HOST` + `EXTERNAL`):** on reassembled
  line-reversed type-1 segments, E420Z SDK covers X164 26.2 % cells / 20.3 %
  entries, X450 41.2 % / 30.7 %, X451 43.7 % / 31.0 %; OpenOFDM (`.hword`
  counted unknown) covers 27.2 % / 20.8 %, 45.9 % / 34.1 %, 46.8 % / 33.0 %.
  The public FreeFPV X1622 oracle reaches 92.7 % / 89.3 %, 76.1 % / 76.1 %,
  81.7 % / 81.6 % — an upper bound from public tables, not proof of G2
  XC4500 semantics. Common unknown forms remain (`CDEC`, `8793`, `9790`,
  `3BFE/3BFF`, `C72A/C72E/C728`, etc.); MangoLambda atlas pair hits explain
  only a small fraction. A G2-specific decoder/assembler and test corpus are
  still needed.
- **Scheduler/simulator PoC (`HOST`):** `sim_sched.py` implements the
  HaloOS-documented 1/2/3/4-packet latencies, 40-bit `a` registers, 7-bit
  signed short compare, 6-bit load step, `S.mov{u}` negative quirk,
  `SQ.mov aN,lci0` 6-packet rule, two `M0.add/sub` forms, call `retreg`,
  loop-tail packets, DMA-wait limit check and two-vector-load cost; all 9
  self-tests pass. It is text-level, not bit-accurate.
- **Kernel artifacts (`HOST`):** `sign_of_life.bin` (80 B, 24 packets) writes
  `0x5A17C0DE`, `1`, `2` and passes the reference simulator;
  `mrc4_scalar_combine.bin` (704 B, line layout) combines 32 samples × 4
  complex int16 antennas with 0/32 mismatches vs Python reference (6,783
  packets; deliberately slow correctness fixture, not a production budget).
- **Load/start control flow (`STATIC`):** LK `flash:modem-package` only
  copies packed `IM*H` chunks to fixed staging windows; it does not parse the
  32-byte records. `modem-normal` releases CP at `0x10020000` and boots Linux;
  no DSP unpack/start call was found. CP RTOS polls X1643 boot status
  (`0xFFFC100C` bit 1 at `0x10021ECC`, timeout count at `0xFFFC1030`) and has
  no literal reference to staging bases/typed DSP targets or a record parser.
  Linux/rootfs has no Pigeon DSP DT node or loader; `eagle_dsp.ko` is a
  generic Unisoc/audio loader not used for Pigeon. **Conclusion:** no verified
  host-side loader or X450/X451 start path. Best-supported `HYPOTHESIS`: the
  on-chip CEVA BootROM/SoC boot sequencer consumes each packed container at
  `<window base>+0x4000`, expands typed records and enters the window-base
  stub; BootROM is unavailable, so a register-triggered CP loader is not
  fully excluded.
- **Next safe experiments (owner-approved hardware only, receive-only):**
  1. read `0xFFFC100C/1010/1014/1030` from Pigeon AP after existing volatile
     LK mode-0 bring-up (no image change) to test the hardware boot-status
     hypothesis; 2. if approved, volatile plaintext `cp.img` with an
     X450/X451 sign-of-life record payload writing a harmless scratch constant,
     then read it back; 3. only after that, a bounded X1643 cave/counter test
     preserving `g0/r4/a9` and tail-branching to `0x11420932`; never flash
     `modem-dsp_*`/`modem-pub_key` or write partitions.

### 2027-01-02 LIVE read-only DSP boot-status probe

Goggles 2 (`e3t_zv900`, `10.00.81.98`, firmware `01.15.0000`) was already
running the clean volatile `za530` CP image (`3d814057…`) and the live analog
stream. Read-only Pigeon AP `busybox devmem` reads were made through the
existing `pigeon_adb` path; no writes, image changes or RF changes were made.
Two samples 1 s apart returned identical values:

| Address | Value | Meaning / note |
|---|---:|---|
| `0xFFFC100C` | `0x0000007F` | X1643 boot status (bit 1 set; CP waits on bit 1) |
| `0xFFFC1010` | `0x0000005F` | XC4500 #0 boot status |
| `0xFFFC1014` | `0x0000005F` | XC4500 #1 boot status |
| `0xFFFC1030` | `0x000000AC` | 172 CP wait-loop iterations (timeout `0x4E20`) |

Surrounding dump: `0xFFFC1000/1004/1008=0`, `1018/101C/1020=0`,
`1024=0xA59`, `1028=0xF61`, `102C=0xFFFF`, `1034=1`, `1038/103C=0`,
`1040=0xB82F406F`, and CP state `0xFFFC111C=0x08E40707` (low byte `0x07`,
SEARCH).

**Interpretation (`LIVE` + `HYPOTHESIS`):** all three DSP boot-status words are
non-zero and the CP wait counter is small (not the 20,000-iteration timeout),
which supports the hardware/on-chip boot sequencer consuming the staged
packed records. It does not prove the exact unpack mechanism or custom
X450/X451 execution; the BootROM image is still unavailable. The analog stream
stayed locked at 60 fps and Pigeon remained healthy throughout the probe.
