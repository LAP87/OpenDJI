# HaloOS, Tinkerglass and Raven analog: what they do and what G2 can use

[Display and UI research](README.md) · [G2 Pigeon analog bench](../sdr/g2-pigeon-analog-rx-and-display.md) · [G2 analog guide](../../docs/guides/g2-analog.md)

**Status:** ⚠️ EXTERNAL survey read on 2026-12-21, plus HYPOTHESIS for the G2
Pigeon mapping. Nothing here is copied into this repository. Measurements are
the cited projects' own unless marked as OpenDJI LIVE results.

The three projects all converged on the same split: **the radio core does RF,
gain and (on the newer designs) multi-antenna combining; the application core
moves one stream over USB; the main processor (or host NEON) demodulates CVBS
and drives the video plane.** They differ in which radio core they can program
and how much of the picture pipeline they own.

| Project | Target / licence | Radio core (CP / DSP side) | Transport / AP | Demod and display | Current status and quality |
|---|---|---|---|---|---|
| **HaloOS Native Analog** (halo.racecopter.io) | Goggles 2 & Integra; closed source, web installer | All four antennas combined **inside the goggles' radio** on a processor core of its own; maximal-ratio weights set 4,000×/s; versions before 0.9.124 combined two | Main processor receives one clean stream (the site does not name the bus or core) | FM, colour, noise filters; picture on panel and DVR; 60 fps bench; 4:3 | Native Analog is **in the test version, not the public build yet** (0.9.121/0.9.124). 48 channels in six bands, band scan 5640–5950 MHz, channel change without restart, ~30 s first start, PAL/NTSC, panel follows camera rate, stays in Analog after restart, antenna display |
| **Tinkerglass Analog FPV 0.8.1** (`tinkerglass-org/tinkerglass-mod-analog`) | Goggles 3 `01.00.1600` and Goggles N3 `01.00.0900`; AGPL-3.0-or-later; **not G2 Pigeon** | Sparrow2: O4 search pointed at the channel; all four receivers metered every ms; `cp_offload` runs 4-antenna MRC + DC removal on the CP M7 and sends combined 8-bit I/Q at 31 MB/s instead of 123 MB/s; hook writes radio-chip gain directly (6/12 dB cut near full scale, 2–4 dB up every 2 ms) | Hook writes phase8 over bulk USB 15.36 MB/s; host URBs 128 × 8–32 KiB; AP/radio core and CP overlap | `analog_view` on E3T: phase, channel filter, click filter, steady black, weak-picture adaptive bandwidth, sync flywheel, temporal filter, line-rate panel pacing; VIDEO0 under DJI OSD; DVR 59.94/50 fps | **Stable on G3**, new on N3 (N3 in flight 2026-12-19: 23 min at 10 MHz, no restart, no lost sample). About 27 ms glass-to-eye (NTSC, filmed at 240 fps); ~5800 gain changes in a 9 min flight, ≤0.04 % samples lost; 20 MHz default, 10 MHz has faint edge echo; PAL confirmed by pilot reports, not measurements |
| **Raven v0.1.09.1** (`raven-analog/raven`) | Goggles 3 `01.00.1600`; AGPL-3.0-or-later; G2 not supported; N3 bring-up only | Sparrow2 CP **QuadFusion**: coherent four-antenna combine in `rk_cp_fusion.c`, 28–36 k cycles per 1024 samples; CP↔AP mailbox with two 4 KiB slots; CP and AP overlap | AP M7 `quad_iq16_phase` 21.9 k cycles per 1024 samples → FM_S8 over USB (`usb0bulk10`, 128 URBs); host NEON CVBS decode | CVBS onto native VIDEO0 under DJI OSD; PhaseLock 60/50 Hz + Safe Beam PLL phase recovery; manual 10/20 MHz; band scan, quick menu, channel grid; web flasher, standalone runtime | v0.1.09.1 merged 2026-12-19 (PhaseLock + Safe Beam). Bench: 60 fields/s, 0 overruns in 356,052 jobs; CP fusion output not yet compared against Classic on the unit (their open list). N3: 4-chain 60 fps VIDEO0 bring-up verified 2026-12-17, install path and CP port unverified. Vendors our MIT `fm_cvbs_demod.h` |

## What "Halo style" means on the G2 Pigeon

HaloOS does not name the radio core that combines its four antennas. On G2 the
radio die is Pigeon (`2ca3:5002`), which has a **CP RTOS ARM core** (our RTA7
hook runs there), **three CEVA DSP images** (`X1643`, `XC4500_0`, `XC4500_1`)
and a small M0. Tinkerglass's CP offload and Raven's QuadFusion both put
four-antenna fusion on the radio's control core, so the most direct reading of
Halo's sentence is the CP RTOS (HYPOTHESIS; the CEVA DSPs are the other radio
core, but we have no loader path for our own code there).

Comparing the layers with what OpenDJI has live on G2 today:

| Layer | Halo / Tinkerglass / Raven | OpenDJI G2 today (LIVE) | Gap to close |
|---|---|---|---|
| **CP / radio** | Gain controlled by hook itself; 4-antenna MRC on CP; channel table lock; channel change without radio reload; 20 MHz option | CP SEARCH state 7 gives contiguous but gain-hunted IQ8 and clipped H-sync tips (reconstructed in `pigeon_iq_tx`); AMT entry with manual gain works but DFE free-runs; no multi-antenna combine; channel changes need LK reload | 1) Stable gain (freeze SEARCH AGC or make AMT capture coherent / fast gain like Tinkerglass). 2) Native DFE fix for clipped sync (wider filter or 20 MHz if Pigeon supports it). 3) 4-chain / antenna diversity on Pigeon. 4) Runtime channel retune |
| **AP / transport** | Radio core packs phase/combined I/Q and streams at full 15.36 MS/s; caches/MPU tuned; large pipelined USB URBs | RTA7 hook copies IQ16→IQ8 ring; Pigeon Linux AP0 runs `pigeon_iq_tx` (IQ8→phase8 LUT) and bulk10; live ~4 MB/s paced stream, ~0.26× real time; host demod also capped near 4–6 MB/s | Real-time transport: pack phase8 earlier (hook-side LUT), cacheable ring/MPU or wider bus copies, larger async USB queue, and host demod throughput (other G2 thread's NEON worker) |
| **DSP demod / display** | E3T host NEON demod; click/impulse filter, weak-picture adaptive bandwidth, sync flywheel, steady black, temporal filter, line-rate panel pacing, VIDEO0 under OSD | Host E3T NEON `pigeon_sdr_daemon` + `fm_cvbs_demod` reaches locked=1, colour=1, 240 rows when gain is good; display via `mod_sdr_view`/`mod_g2_video0`; no weak-picture/panel pacer yet | Adopt Tinkerglass's weak-signal decoder features and panel pacing ideas (clean-room; ideas only) in our MIT demod; the other G2 threads already own the demod/display work |

So the **CP layer, not the host demodulator, is the main quality difference**
between our current G2 picture and the three implementations above: they keep
the radio gain out of a search hunt and/or combine four antennas before
sending one clean stream, while our SEARCH stream still alternates between a
usable 240-row picture and a near-zero-gain state.

## Options for G2

1. **Halo-style open path (recommended target, highest effort).** Keep the
   Pigeon CP hook and build the missing radio-side features: fast/manual gain,
   native DFE passband for sync tips, four-receiver combining (CP RTOS NEON or
   CEVA path if ever reachable), runtime channel change, then phase8 transport
   at 15.36 MS/s and Tinkerglass-style weak-signal demod + panel pacing on the
   host. Halo's test build proves the Pigeon hardware can deliver 60 fps with
   four-antenna combining; our current blockers are implementation gaps, not a
   documented hardware limit. Halo itself is closed source and cannot be
   integrated or copied; observing its output/interfaces as a black box is the
   only clean-room use.
2. **Tinkerglass 0.8.1 quality on G2 (blocked for code reuse).** The latest
   analog mod is stable on G3 and new on N3, both Sparrow2; G2 Pigeon is not a
   platform in `mod.json` and Tinkerglass's own G2 work is the data-only
   runtime/UI, not analog. Its G3→N3 port already needed platform-specific
   receiver, CP offload, panel and gain work; Pigeon is a different radio die
   (CP A7 + CEVA DSP images, no Sparrow2 L1C/RXDFE), so porting it is a new
   receiver bring-up, not a config change. Its AGPL code is ideas-only for our
   MIT tree.
3. **Raven on G2 (not portable as-is).** Raven targets G3 1600; N3 is still a
   bring-up with CP unported. Its CP QuadFusion uses Sparrow2 M7 MPU/cache
   regions and CP↔AP slots that do not exist on Pigeon; its PhaseLock/Safe Beam
   panel work is G3-specific. The design lessons (CP fusion job + slots, cache
   the ring, overlap CP/AP, measure CP/AP cycle budgets, display phase lock)
   are directly applicable to a clean-room Pigeon implementation.

### Next work in this repository

- **CP:** locate and freeze the SEARCH gain state (or make AMT manual-gain
  capture coherent), then verify a sustained `locked=1 color=1 rows=240` stream;
  probe whether Pigeon exposes four receive chains and a 20 MHz/wider DFE mode.
- **AP / transport:** remove the ~0.26× pacing (phase packing/cacheable ring,
  larger async USB requests) together with the daemon throughput thread.
- **Host demod / display:** adopt weak-picture bandwidth, click filter, sync
  flywheel, steady black, temporal filter and panel-rate pacing ideas from the
  external projects in our MIT demod; keep the Tinkerglass G2 runtime/UI work
  separate from our receiver path.

## Sources

- HaloOS feature page: <https://halo.racecopter.io/analog.html>, home
  <https://halo.racecopter.io/>, read 2026-12-21. Closed-source status and
  clean-room boundary from `voidbrain/coordinator` PR #455/#456 (2026-12-20);
  HaloOS native analog is announced as test-version only there and on the site.
- Tinkerglass standalone analog repository
  <https://github.com/tinkerglass-org/tinkerglass-mod-analog> (`mod.json`
  version 0.8.1, platforms `zv902` 1.0.1600 / `zv300` 1.0.900, README and
  release v0.8.1, 2026-12-20/21). Local checkout
  `/home/lenny/Projekt/Tinkerglass` branch `users/LAP87/g2-support` and
  `ca94d2fb` 0.5.0 commit context.
- Raven <https://github.com/raven-analog/raven>, `docs/CP-FUSION.md`,
  `docs/N3-PORT.md`; commit `bed81d5` (v0.1.09.1, 2026-12-19).
- OpenDJI live G2 results: [G2 Pigeon analog RX and display bench](../sdr/g2-pigeon-analog-rx-and-display.md)
  (clipped-sync fix, SEARCH gain cycling, stream pacing).
