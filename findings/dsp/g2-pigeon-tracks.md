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
