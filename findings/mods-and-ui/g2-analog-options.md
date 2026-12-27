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

## 2026-12-26 update: local Tinkerglass/Raven method review and G2 adoption

The 2026-12-21 survey above predates the live G2 phase-I8/rolling-strip work.
Local read-only checkouts were inspected on 2026-12-26:
`/home/lenny/Projekt/Tinkerglass-upstream/mods/analog/` (`FM-CLICKS.md`,
`SYNC.md`, `view/fm_cvbs_demod.c`, `view/iqlp.c`, `view/pace.h`,
`view/picture.c`, `test/despike_test.c`, `test/sync_test.c`,
`test/picture_test.c`) and
`/home/lenny/Projekt/raven-work/raven-n3/` (`device/rk_cvbs_demod.c`,
`s2/DEMOD-PERFORMANCE.md`, `host/raven_analog/`).  Tinkerglass and Raven are
AGPL-3.0-or-later; only ideas and measurements were used, with clean-room MIT
implementations here.  No external source was copied into this repository.

| External method | G2 applicability and action |
|---|---|
| **Phase-impulse click filter** (Tinkerglass `FM-CLICKS.md`: adjacent opposite phase steps, ~2.5 dB better than off and ~0.6 dB better than single-sample spikes on weak recordings) | **Applied offline to the G2 phase-I8 path** as `CVBS_DESPIKER_IMPULSE` (`--despiker impulse`, `analog.cmd despiker impulse`).  Our Pigeon/FM-S8 stream is already a phase-difference byte, so the filter sits before the 7-sample NEON fast path and keeps full-rate potential.  Threshold 40 codes (~0.99 rad) instead of Tinkerglass’s 24: the full-chroma synthetic NTSC fixture contains 1.8 % opposite pairs >=24 and 0.26 % >=32, but essentially none >=40; 40 captures 270/502 strong injected pairs while leaving the clean fixture unchanged (99 dB, i.e. identical).  Host test: corrupt-field PSNR 36.76 dB off -> 37.22 dB impulse (neighbor 34.88 dB), pixels differing >8 levels 476 -> 290 (~39 % fewer), clean->impulse identical; host scalar path 3.6 -> 4.7 ms/field, device NEON fast-path throughput still needs live measurement.  Pairs straddling host chunks are left unchanged. |
| **Weak-picture adaptive bandwidth, steady black, click filter** (Tinkerglass `fm_cvbs_demod.c`) | Our demod already has adaptive 7-tap luma denoise, zero-phase/progressive chroma, steady-black median hold and a neighbor despiker.  Live G2 needs `--deemph off --despiker off --pq auto` because the float neighbor/de-emphasis path falls off the 7-sample NEON fast path (~8 MB/s).  The new phase-domain impulse filter is the first click filter that can stay on the fast path; live A/B still pending. |
| **Channel filter (IQ 7-tap 6 MHz LPF)** (Tinkerglass `view/iqlp.c`) | Requires raw I/Q before phase quantization.  G2 phase-I8 path receives phase bytes from Pigeon AP0, and the raw-IQ USB path is capped at 27.6–29 MB/s vs 30.72 MB/s needed; not applicable to the full-rate phase path.  Could be considered in a future AP0/Pigeon LUT change only if CPU budget allows. |
| **Line/field sync flywheel** (Tinkerglass `SYNC.md`, `view/fm_cvbs_demod.c`) | Our decoder has an H-sync flywheel and rejects false V-sync broad pulses after line 180 (`rejected_vsync`, 250/298-line guard).  Offline test erasing one field’s V-sync/equalising interval still recovered on the next field with only one field lost and no persistent roll, so a full field-length/prediction flywheel was not ported tonight.  Recommended if live weak-signal recordings show field rolls or false V-syncs. |
| **Temporal filter and lost-line hold** (Tinkerglass `view/picture.c`) | **Applied offline/live-smoke on G2 (2026-12-27):** `fm_cvbs_demod` now takes a caller-supplied two-parity previous-field history, mixes still pixels with the same-parity line from one frame earlier (motion-weighted, noise-dependent reach), and holds lost/wide-gap lines from the previous frame for at most two fields; G2 raw/phase daemon attaches the history and enables both by default (`analog.cmd temporal off\|on`, `hold off\|on`).  It is latency-neutral (history feeds current pixels only).  Host test 24 covers noise reduction, moving-edge rejection, parity isolation and the two-field hold limit; live picture-quality benefit is still masked by CP SEARCH AGC cycling. |
| **Line-rate panel pacing** (Tinkerglass `pace.h`: rows written into the active frame with panel timing matched to camera field rate) | Not portable to G2 as-is: our static G2 kernel/HAL analysis found no partial-plane/damage update ioctl, VIDEO0 hardware scale capability clear, and timing changes blank output (`findings/sdr/g2-pigeon-analog-rx-and-display.md`).  G2 uses the safe equivalent: rolling strips + pre-vsync queued-frame latch, with optional `g2-video0-pace` lead.  G2 panel period is a live variable: nominal 100.079 Hz (`9992 µs`), but after stock `OMX.dji.iv_renderer` runs `simple_panel_refresh_diff_vfp vfp:48` the live 2026-12-27 session measured `vdt≈16685 µs` (~59.94 Hz); the mod paces on the measured period and the model supports `--panel-period-us 16685`. |
| **Raven QuadFusion/CP fusion and ACC/coherent burst** (`device/rk_cvbs_demod.c`, `s2/DEMOD-PERFORMANCE.md`) | QuadFusion/MRC4 depends on Sparrow2 CP M7 MPU/cache and dual/quad chains absent on Pigeon; it remains a CP-layer goal.  Raven’s ACC/coherent burst vote (burst amplitude EMA + cross-line phase agreement) is a useful weak-colour idea, but our demod already has a burst flywheel, power/SNR killer and progressive chroma; compare on live G2 recordings before changing defaults. |

### G2 latency timing model (HOST/OFFLINE simulation)

[`tools/pigeon/g2_latency_sim.py`](../../tools/pigeon/g2_latency_sim.py)
models NTSC/PAL line arrival, rolling-strip readiness (4/6/8 bands, 2-line
cubic stencil lookahead), software pipeline/scale cost, G2 100.079 Hz vsync
latch (1000 µs guard / 500 µs next-cfg), and scanout (16-row blank assumption;
panel optical calibration pending).  Nominal parameters (`pipeline=2500 µs`,
full ARGB scale `4000 µs`, band scale `500 µs`, vsync phase sweep 0..9992 µs):

| Output | Mean | P95 | Worst row | Worst-row >25 ms |
|---|---:|---:|---:|---:|
| Full-frame legacy | 25.21 ms | 30.62 ms | 32.85 ms | 360/360 rows |
| Strips 4 | 16.53 ms | 23.16 ms | 25.69 ms | 45 rows |
| Strips 6 | 15.55 ms | 22.37 ms | 24.97 ms | 0 |
| Strips 8 | 15.09 ms | 21.83 ms | 24.49 ms | 0 |

The model excludes camera/VTX/RF/optical delays and is not an optical
measurement.  Strips-8 worst case crosses 25 ms when the pipeline delay rises
to ~3.5 ms (`pipeline=3500 µs`, scale `2000–8000 µs` gives 25.24–25.99 ms), so
live optical calibration and pipeline headroom remain required; the model’s
self-tests are in `tools/pigeon/test_g2_latency_sim.py`.

## 2026-12-27 update: live N3 Tinkerglass inspection and G2 R1/C5 results

The attached N3 (`e3t_zv300`, build 38448) was inspected read-only while its
custom Tinkerglass Analog mod showed a near-perfect picture.  Its live files
(`/data/tinkerglass/data/analog/analog.status`, `analog.conf`, `radio.log`,
`/data/tinkerglass/config/analog.conf`, `run/analog/status`, `run/analog/service.log`)
and the local source edit `/home/lenny/Projekt/tinkerglass-mod-analog-1300`
show the active configuration:

| Setting / signal | N3 live value |
|---|---|
| Channel / bandwidth | R1, 5658 MHz, `bw=20` (20 MHz wide) |
| Antennas / combining | `antennas=All four`, `cp_offload` on; live antenna shares ~1–3 / 43–55 / 28–39 % (headband looks logged) |
| Picture pipeline defaults | phase-impulse click filter, channel filter on, weak-picture adaptive bandwidth on, sync flywheel on, temporal filter on, lost-line hold on, 4:3 |
| Live radio metrics | 59.9–60.0 fields/s, `synced=100%`, `noise=0.2%`, `weak=0`, `signal_db=-56..-64`, `gain=19..27`, `gain changes` 0–38 per 50 s window |
| Panel | stock N3 timing, service log `plane4 get 120 frame 59.97fps` |
| Radio gain method | `hook/hook.c` + `view/fastgain.h`: hook holds the stock search and writes the two radio chips' gain registers directly each frame (0.26 ms with four antennas): 6 or 12 dB down immediately near full scale, 2–4 dB up after 16 ms below threshold, 44 steps of 2 dB |

What is directly portable to G2 Pigeon and what is not:

- **Not portable directly:** N3/G3 are Sparrow2 (AP hook + CP M7, two radio
  chips on SPI, four receivers).  G2 is Pigeon (CP RTOS A7 + X164 CEVA, CP
  SEARCH state 7); G2 has no AP-side RF bus and the CP/X164 SEARCH five-state
  gain sweep remains the dominant live blocker.  The N3 20 MHz / four-antenna
  / CP-offload path has no verified Pigeon equivalent yet.  Do not copy
  Tinkerglass code (AGPL); the above is configuration evidence and method
  review only.
- **Ported clean-room on 2026-12-27:** the temporal filter and lost-line hold
  ideas became `fm_cvbs_temporal_attach()` in `sdr/fm_cvbs_demod.c` (two
  same-parity history fields, motion-weighted luma mixing, noise-scaled reach,
  two-field hold for lost rows), enabled by default in the G2 raw/phase daemon
  and switchable with `analog.cmd temporal off|on` / `hold off|on`.  The phase
  impulse click filter was already added on 2026-12-26 (`--despiker impulse`);
  live A/B remains inconclusive because CP gain cycling dominates both modes.
- **Panel timing correction:** the G2 session measured `vdt≈16685 µs`
  (~59.94 Hz), matching the 60 Hz N3 stock timing, after stock OMX video mode
  called `simple_panel_refresh_diff_vfp vfp:48`; earlier `9992 µs` (100.079 Hz)
  measurements apply only while that timing is active.  `g2_latency_sim.py`
  now accepts `--panel-period-us 16685` (strips-8 mean 18.43 ms / worst
  31.14 ms; full-frame 28.51 / 39.49 ms), which remains a model, not optical
  G2G evidence.
