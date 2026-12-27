# N3 CEVA-X DSP live execution: Tinkerglass PR #64 (analog MRC offload)

**Status:** ⚠️ third-party live bench, closed PR, **not reproduced by OpenDJI**.
**Target:** Goggles N3 (`e3t_zv300`) firmware `01.00.0900` only.
**Reviewed:** 2026-12-27.
**Sources:** `tinkerglass-org/tinkerglass-mod-analog` PR #64 (closed 2026-12-27),
head `MangoLambda:pr/n3-mrc-engine` @ `1c2207bb027a4e4cf0f2c5f3e10c16686792561b`,
`tools/ceva/README.md`, the commit diff, and the closing comments on #64/#63.
Prerequisites: #62 (merged 2026-12-27; packed-frame bounds fix) and #63 (closed
2026-12-27; N3 platform/panel-clock change).

---

## 0. The short version

PR #64 is the first public bench result we know of **executing our own code on the
Sparrow2 CEVA-X DSP** on an N3 (`01.00.0900`). A volatile worker (`MRS1`) runs the
existing four-antenna MRC combining on the DSP at 10 and 20 MHz while the radio's CP
Cortex-M7 core keeps the ring, weights and CPU fallback. The author measured:

- radio buffer → USB mean latency: **111.79 → 62.96 µs** at 10 MHz (−48.83 µs) and
  **121.47 → 76.22 µs** at 20 MHz (−45.25 µs);
- **97.19 % / 95.61 %** of pieces completed by the DSP at 10 / 20 MHz (CP handled
  split or unscheduled pieces);
- one N3, synchronized NTSC on R5, four 60 s windows, 100 % sync and no decoder
  loss, ring loss, display drops or errors; both DSP exits acknowledged STOP and
  verified stock radio recovery.

That is a real capability milestone, but **it does not show a pilot-noticeable
gain**: ~0.05 ms out of ~27 ms camera-to-eye is ~0.2 %, no camera-to-screen
improvement was measured, and the DSP runs the *same* combining math as CP, not a
better algorithm. The PR also carries a failure state that blocks analog until a
power cycle, changes the N3 CPU path when the DSP is off (stock restore + reload
≈ 9 s on a failed viewer), depends on the closed #63 (which removes N3 panel-clock
following), and leaves PAL, search, retuning, O4 transitions and active-DMA
interruption untested. It was closed over that cost/benefit; the branch is kept.

**Assessment:** keep it on the branch and as a tracking issue; do not reopen as a
regular or “experimental” flight option until there is a concrete pilot-visible
target (quality/robustness/latency) and a bench A/B that demonstrates it.

---

## 1. What PR #64 changes

- **Opt-in selector only on N3 `01.00.0900`.** Setting `mrc_engine` defaults to
  `CPU`; `DSP (experimental)` is offered only with **All four** antennas and
  **CP offload** enabled, at 10 or 20 MHz. Goggles 3 ignores the choice and ships
  no worker images. Older saved CEVA choices revert to CPU.
- **CPU remains the default and fallback.** The CP still owns the receive ring,
  computes the MRC weights/DC bias from every 64th sample, submits a complete
  contiguous piece to the DSP, checks a rotating sample and publishes to USB. Ring
  splits, skipped submissions, deadlines or job failures latch CP for the stream
  and recompute the same block with the same weights.
- **Size of the change.** PR #64 as a whole: 60 files, +4109/−198 (includes #62/#63
  and two screenshots). The CEVA commit alone: 51 files, +3857/−152 — about
  +2,149 C/H lines, +837 test lines, +839 Python lines (offline emitter/simulator
  wrapper) and two ~0.8 MB screenshots. MacieGx’s review summarises it as ~4000
  lines.
- **Licence boundary.** The PR files are AGPL-3.0-or-later; the N3 DSP boot header
  is GPL-3.0-or-later (TamairNV attribution via OpenOFDM `c8a82cb`); the Python
  tooling borrows MIT helpers from OpenOFDM `4790ad2`. Tinkerglass itself is
  AGPL-3.0. OpenDJI is MIT, so these facts can be documented here but the code
  cannot be copied into our tree.

---

## 2. Execution path and memory

Tinkerglass’s N3 analog path already uses the radio’s idle 624 MHz CP Cortex-M7
(ITCM hook at `0x0006e500`, control page `0x611ff000`) to combine four 8-bit I/Q
antennas with integer MRC and send small 2016-sample pieces (`IQP_FMT_IQ8_MRC4`,
two camera lines, ~131 µs at 15.36 MSPS after the 20 MHz pair average). PR #64
replaces only the vector multiply/sum with a CEVA worker:

| Item | Address / value |
|---|---|
| Receive ring | `0x732f0000 .. 0x733a4000` (6 × 122,880 B = 737,280 B) |
| Frame buffer | `0x733a4000 .. 0x733b4000` (64 KiB) |
| DSP result (`N3_RESULT`) | `0x733b5000`, 4,032 B (2 × 2016 samples) |
| Shared mailbox (`MRS_BOX`) | `0x733b6000`, 896 B |
| DSP boot loader / stage | `0x733b7000` / `0x733b7400` |
| DSP input fixture (`N3_INPUT`) | `0x733b8000`, 16,128 B (8 B × 2016) |
| Allocation limit / FE27 | `0x733bc000` |
| CP mailbox (`MRS_INFO`) | `CP_CTRL_ADDR + 0x600` = `0x611ff600` |
| Worker images | loader 544 B; stage 2,336 B (10 MHz) / 2,496 B (20 MHz) |
| Piece / budget | 2016 samples; `MRS_BUDGET` 81,900 cycles at 624 MHz (~131 µs) |
| Worker ABI | `MRS_ID 0x3153524d` (“MRS1”); wide token `MRS_ARM_WIDE 0x3253524d`; CP ABI `MRS_ABI 0x3143504d` (“MPC1”) |

The DSP worker runs in its own DMEM (`0x20000..0x2c000` AP view `0x72000000` plus
`0x27000` control; wide image moves output/control to `0x29000`/`0x28000`), loads
vectors and a bounded input span by data DMA (`0x1c`/`0x20`/`0x24`), computes the
same FE27 complex MRC arithmetic (including signed floor pair average on the 20 MHz
stride-4 input), clamps/packs to 8-bit I/Q, and DMA-writes 4,032 B back. CP copies
the result, checks one rotating complex sample against its own arithmetic, then
stamps the piece for USB. The DSP does **not** estimate weights or improve
combining; the CP does that.

---

## 3. Bootstrapping, startup proof and recovery

### 3.1 L1C2 reset trampoline (N3 `0900`)

The N3 DSP boot vector/stall/reset-release registers are pulsed from L1C, not from
the main AP core. PR #64 installs a 104-byte (26-word) Thumb-2 trampoline at
`0x73068080` in L1C2 RAM and redirects a `bl` in L1C2’s search at `0x73029ebc`
(stock `0xfcfdf028` → target `0x730528ba`; patched `0xf8e03f3e` → `0x73068080`):

| Item | Address |
|---|---|
| Trampoline (`N3_DSP_TRAMP_ADDR`) | `0x73068080` (after the 48-byte seize stub at `0x73068000`) |
| Hooked `bl` (`N3_DSP_HOOK_ADDR`) | `0x73029ebc`, runs about every 1 ms in L1C2 search |
| Boot-address trigger (`N3_DSP_TRIG_ADDR`) | `0x7124fff4` |
| Trampoline call count (`N3_DSP_TICK_ADDR`) | `0x7124fff8` |
| DSP boots done (`N3_DSP_BOOTS_ADDR`) | `0x7124fffc` |
| DSP reset/boot registers | `0x500d0004/08/0c`, `0x50013090/94` |

When the main core writes a boot address to `0x7124fff4`, the trampoline sets the
vector, stalls/releases both resets, runs/kicks the DSP, clears the trigger, counts
calls/boots and tail-calls the stock target (`0x730528ba`) so the search continues.
The sequence is unchanged from TamairNV’s `tinkerglass-mod-analog-n3-bz` via
OpenOFDM `c8a82cb`; it is firmware `01.00.0900` specific.

### 3.2 Startup and shutdown contract

1. **Preconditions** (`view/mrs.c`): stock `bl` word, zero trampoline area, zero
   trigger, CP control page fresh (`CP_READY_MAGIC`, `MRS_INFO` fresh), mailbox not
   active. Any mismatch refuses to proceed.
2. **Stage and read back** four spans (loader, stage, input, mailbox), then stage a
   fresh **generation KAT**: random generation-dependent input, fixed weights/bias,
   compare all 4,032 output bytes. Require `tick_delta ≥ 1`, `boots_delta == 1`,
   cleanup of trigger/`bl`/trampoline verified, and deadline intact. Only after
   that does CP get a single-use arm token (`MRS_ID` or `MRS_ARM_WIDE`) for the
   selected bandwidth.
3. **Runtime**: CP sends RUN through the mailbox; DSP reads from the ring and
   writes the isolated result; CP verifies DONE, copies, checks one sample, and
   publishes. A failed job latches CP for the rest of the stream. Cancelled startup
   can revoke an unused token and STOP the startup job; once the viewer has used
   the token, only CP can issue STOP.
4. **STOP proof**: service checks CP’s acknowledgement and reads two coherent
   matching STOP replies before asking DJI to restore the radio. A dead service,
   uncertain trigger or missing STOP keeps DSP pages reserved and writes a
   `blocked <boot_id>` ownership marker; even if O4 restoration succeeds, analog
   sessions are refused for the rest of that boot. Only a full power cycle clears
   it. Normal ownership marker is `<boot_id>`, DSP ownership is `dsp <boot_id>`.
5. **CEVA recovery** (`view/load.c`): observes BootROM `2ca3:0040` with DJI’s agent
   stopped and the old runtime absent; restarts the agent; watches for DJI’s
   download loader `18d1:d00d` then runtime `2ca3:1020`; claims interface 10,
   checks both bulk endpoints and issues a read-only standard
   `GET_CONFIGURATION`, and checks the agent is still running. A failed check marks
   the boot blocked rather than repeatedly resetting the radio.

---

## 4. Bench results and their scope

Author-reported validation (not independently reviewed; CodeRabbit’s review was
rate-limited):

- 77 Linux host tests passed with no skips; checked-in worker images matched
  regenerated output after simulated startup, two known-answer jobs and STOP;
  recovery/USB checks passed under ASan/UBSan during development; SDK 1.7 strict
  source/release checks passed on both targets.
- One N3 on `01.00.0900`, synchronized NTSC on R5, 60 s measurements after warm-up,
  CPU and DSP at 10 and 20 MHz; all windows 100 % sync, no decoder/ring loss,
  display drops or errors. Both DSP exits acknowledged STOP and verified stock
  recovery. Measurements predate the selector rename and final Home warning; the
  renamed selector was checked separately during analog reception.

| Bandwidth | CPU mean radio buffer→USB | DSP mean radio buffer→USB | DSP share of pieces |
|---|---:|---:|---:|
| 10 MHz | 111.79 µs | 62.96 µs | 97.19 % |
| 20 MHz | 121.47 µs | 76.22 µs | 95.61 % |

**What the numbers mean:** the saving is **48.83 µs** (10 MHz) / **45.25 µs**
(20 MHz) in the radio-buffer→USB leg only. No camera-to-screen improvement was
demonstrated; a separate instrumented IQ-to-display-queue comparison gave overlapping
bounds. There is no measured SNR, colour, drop-rate or stability improvement over CP.
The CPU handled split/unscheduled pieces, so the fallback is part of normal operation.

---

## 5. Limitations and risks

- **Unverified on hardware:** PAL at either width, search, retuning, transitions
  to/from O4, end-to-end latency, and interruption during active DMA. A STOP
  acknowledgement cannot prove all DMA has ceased; the simulator models DMA as
  instantaneous, so it cannot measure contention or prove a crashed worker stopped.
- **Power-cycle failure state:** missing STOP or failed stock proof blocks analog
  sessions until a full power cycle; the marker must not be cleared by hand. For a
  bench-only option this is a safety mechanism, but it is a poor flight failure
  mode.
- **N3 CPU path changed when DSP is off:** in #64, an abnormal viewer exit on N3
  (`TG_CP_LAYOUT == 2`) sets recovery and returns to stock before reloading rather
  than restarting the picture on the loaded radio; MacieGx logged ~9 s without a
  picture vs main. The CEVA branch should be rebased on main without #63 and leave
  the CPU path untouched.
- **#63 removes N3 panel-clock following:** #63 was closed because it stubs N3
  `trim` (panel no longer follows the camera; PAL loses DJI’s 50 Hz mode).
  MacieGx notes N3 refuses System RAM mappings through `/dev/mem` (main already
  falls back to direct USB reads) but does allow the panel clock registers under
  enforcing SELinux; N3 flight logs show rows about 0.4 ms ahead with the clock
  adjusted. #68 (open) is the smaller N3 check fix that leaves the panel alone.
- **Firmware/unit scope:** N3 `01.00.0900` only; G3 ignores the setting and carries
  no worker images, and N3 `1000`/`1300` are not covered by the `0900` trampoline
  addresses. One N3, one NTSC source, one channel, 60 s windows.
- **Maintenance:** ~3.9k added lines including an AGPL/GPL bootstrap and generated
  worker images, with firmware-specific addresses and a recovery state machine.
  In the PR thread only the author and MacieGx participated; no independent
  testers, reviews or maintainers volunteered. #65 only cross-referenced #64 for a
  merge conflict.

---

## 6. Is there a pilot-noticeable use for the DSP?

**Not demonstrated by this PR.** The measured saving is ~0.2 % of the ~27 ms
camera-to-eye path and is below perception; picture quality and drop behaviour were
unchanged. The DSP runs the same MRC weights/output as CP.

Possible future directions, all hypotheses until measured:

1. **Different weak-signal combining.** MRC is already near-optimal for
   independent noise; the live four-antenna path updates weights once per 2016-
   sample piece (~131 µs), much faster than fading. Beating it requires a
   different algorithm (interference-aware/MMSE combining, adaptive equalisation,
   clipping-aware or per-sample weighting) and a weak-signal A/B showing dB or
   dropout gain. The PR does not attempt this and provides no quality data.
2. **Freeing CP headroom.** Offload frees CP cycles; Tinkerglass’s README notes the
   host-side `channel_filter` (7 taps) does not fit CP’s budget. Running filtering,
   sync/discriminator or other radio-side work on CP/DSP could reduce host CPU or
   latency, and more CP margin at 20 MHz could improve stability under stress.
   None of that is implemented or measured; both 10/20 MHz runs were already 100 %
   sync with 0 drops on CPU.
3. **Digital waveforms.** A programmable vector DSP is more interesting for
   compute-heavy OFDM basebands (e.g. HDZero’s 1024-FFT/Viterbi/DCT path, where the
   host currently spends ~3–4 cores) than for analog MRC. That is a separate
   project; the HDZero mod is G3 `1600`/AGPL and has no N3 port, and this worker is
   N3 `0900` analog-only.
4. **Platform value.** The boot trampoline + KAT/STOP contract proves custom DSP
   code is reachable at all on N3 `0900`; that knowledge is worth keeping even if
   the MRC offload itself is not worth merging.

---

## 7. Recommendation

- Keep the branch and open a tracking issue (as MacieGx requested) linking the
  branch and the review guide; mark it bench-only and N3 `0900` only. Do not
  reopen as a normal experimental option yet.
- If revisited, require: base on main **without #63**; CPU path unchanged (no
  restore/reload regression when DSP is off); O4 links up again afterwards; PAL at
  both widths, search, retuning and retune/O4 transitions tested; fault injection
  or a design change for interruption during active DMA and a safer recovery than
  “power cycle required”; and a concrete pilot-visible metric (weak-signal dB/drop
  rate or stress stability) showing a gain over CP.
- Ask specifically for N3 `01.00.0900` owners with PAL and NTSC cameras who can
  bench-test and power-cycle; without at least one independent tester/maintainer
  the ~4k-line maintenance burden should stay with the author’s branch.
- For OpenDJI, absorb the facts (this document, LEXICON, DSP/SDR notes) and do not
  copy AGPL/GPL code; our own DSP work remains read-only unless a separate
  licence-clean implementation is justified by a pilot-visible experiment.

---

## 8. Sources

- [`tinkerglass-org/tinkerglass-mod-analog` PR #64](https://github.com/tinkerglass-org/tinkerglass-mod-analog/pull/64)
  — closed 2026-12-27; branch `MangoLambda:pr/n3-mrc-engine` @ `1c2207bb`.
- [PR #63](https://github.com/tinkerglass-org/tinkerglass-mod-analog/pull/63)
  (closed; N3 platform/panel clock) and [PR #62](https://github.com/tinkerglass-org/tinkerglass-mod-analog/pull/62)
  (merged; packed IQ frame bounds).
- [PR #68](https://github.com/tinkerglass-org/tinkerglass-mod-analog/pull/68)
  (open; N3 static check fix that leaves the panel alone).
- Branch files reviewed: `tools/ceva/{README,THIRD-PARTY}.md`, `tools/ceva/{fused,local_worker,n3_startup,native,shared_image}.py`,
  `hook/{mrs_cp,mrs_shared,mrc_piece,n3_dsp_boot,n3_mrc_layout}.h`,
  `hook/{cp_hook.c,cp_mrc4.h,hook.c}`, `view/{mrs.c,mrs_kat_stop.h,mrc_report.h,mrc_engine.h,service.c,radio.c,load.c,radio_owner.h,settings.c,view.c}`,
  `test/{mrc_piece_test,mrs_kat_stop_test,stock_probe_test,stock_return_test,viewer_launcher_test,service_test}.c`.
- Related OpenDJI findings: [`tinkerglass-4ant-20mhz`](../sdr/tinkerglass-4ant-20mhz.md),
  [`cpu-budget-and-fast-path`](../sdr/cpu-budget-and-fast-path.md),
  [`hdzero`](../digital-video/hdzero.md), [`antenna-paths-and-combos`](../sdr/antenna-paths-and-combos.md).
