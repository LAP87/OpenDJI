# Sparrow2 Analog Receive Cycle, Capture Stall & Gain Table

**Status: ⚠️ cycle period reproduced on OpenDJI hardware; the rest is an external report.**

The ~`507 ms` receive cycle is now measured on our own Goggles 3 (`e3t_zv902`,
fw `01.00.1400` / build `32055`) with `gate-scan` in `s2_sdr_daemon`. The fine three-way
split, the capture stall, the gain-table writer and the dead-phase antenna numbers are
still from an independent OpenDJI-derived project on its own unit (fw `01.00.1600`) and
are **not** reproduced here. Those parts are marked as reported.

What it changes for us: the analog receive path is not limited by the decoder alone. The stock
radio firmware gates the receiver on its own schedule, and the I/Q capture path can stall
after a few minutes. Both are upstream of `fm_cvbs_demod.c`, so decoder work cannot remove
them.

---

## 1. The receive cycle ("dead third")

### Measured on OpenDJI hardware (2026-12-08)

| Item | Value |
|---|---|
| Unit | Goggles 3 `e3t_zv902`, fw `01.00.1400` (build `32055`) |
| Method | `gate-scan`, sampled once per capture window (~`10 Hz`), `300` samples / `32 s` |
| Registers | RXDFE `+0x18` for all four chains (`0x52041018` / `0x52042018` / `0x52043018` / `0x52044018`) and `+0x1c` for the active chain |
| Period, `5785 MHz` | median `511 ms` (individual `404–650 ms`) |
| Period, `5866 MHz` | median `519 ms` |
| Duty | `~0.33` of samples in the strong phase at both frequencies |
| Chain lockstep | all four chains in the same phase on `298/300` samples |
| DMA pointer | never `0` in `32 s` (no stall during the run) |

So the cycle is real, firmware-driven and signal-independent on our unit: it shows up at
two unrelated frequencies with the same period and the same one-third duty. At `~10 Hz`
sampling the three phases cannot be separated cleanly; the `dead / weak / strong` split
below is still the external report's, and a faster sampler is needed to confirm it here.

### Reported structure (external, fw `01.00.1600`)

| Observation | Reported value |
|---|---|
| Cycle period | `507 ms`, steady |
| Structure | three parts of about `169 ms` each: dead / weak / strong |
| Gain-state byte | steps `0x0a → 0x2b → 0xec` |
| Dead phase | RX power registers `0x52041018` / `0x5204101c` drop about `10,000x` |
| True dead time | `105–145 ms` per cycle; the rest of the `0xec` phase still gives pictures |
| Unchanged across the cycle | channel, antenna, gain-record and RXDFE config words |

Measured on that unit with a receiver-state scan across the cycle (`4000` samples). The
cycle keeps running with the custom daemon stopped, so it is not driven by the daemon.


### Ruled out (on that unit)

- **Goggles transmitting.** The public FCC SAR filing shows only two `0.5 ms` TX bursts per
  `10.13 ms` frame, not a `169 ms` blanking window.
- **Antenna switching.** All four receive chains go dead together; the thirds are not an
  antenna rotation.
- **Gain table.** Holding the gain record on one step did not change pictures/s.
- **Request skipping.** Skipping capture requests inside the dead phase cost about `23 %`;
  live time per cycle is fixed.
- **Retune / scan-slot flag.** Retune pokes and a scan-slot flag flip changed nothing.
- **Bring-up code.** A NOP and an early return in the bring-up path were tried; the early
  return killed the radio until a normal bring-up restored it.

### Leads not yet tried

1. Check whether the cycle edges are whole multiples of the `5.634 ms` or `10.13 ms` frame
   (offline, from logs).
2. A line-addressed frame store that keeps the last good line per row through the dead phase.
3. A link-context gain lock with RMS feedback at byte `+0x11` of the link block.
4. Wideband capture during `0xec` with a carrier on: did the LO move, or is the input muted?
5. Compare bring-up image sets with a group whose cycle is `525 ms`.
6. Find the `507 ms` timer in a radio code dump from your own goggles, then patch it at
   bring-up and re-run the scan (success = the cycle disappears).

## 2. Capture stall

| Observation | Reported value |
|---|---|
| Onset | after `106–249 s` of capturing (one run stayed clean for `446 s`) |
| Signature | RX-dump DMA write pointer `0x5002005c` drops to `0` and stays there |
| Other registers | unchanged; the radio still answers commands |
| First change | lands at the first capture after an empty window in the dead phase |
| Recovery | full bring-up only (about `45 s`) |

Tried without success: re-arming the DMA, re-tune, bandwidth change, `CMD_RESTORE_DIGITAL`
from inside the daemon (`0` recoveries in `594 s`), resending settings, daemon-only restart
(loses the AP hook). Ruled out: USB hang, read flooding, the extra re-arm flag.

Untried: run the full radio restart on the goggles themselves when the pointer reads `0`
(no host round trip); find what feeds the DMA rather than the pointer; let the hook report a
DMA-start timeout as an error; avoid requesting a capture right after an empty window in the
dead phase.

## 3. Gain table location

| Item | Reported value |
|---|---|
| Table base | `0x71216180` |
| Record size | `0x38` bytes |
| Records | `88` |
| Gain byte | `+0x27` within a record |
| Writer | not found in the first radio program chunk; second chunk unread |

This is consistent with the static gain-table surface already recorded in
[`sparrow2-g3-live-surface-scan.md`](sparrow2-g3-live-surface-scan.md); the writer search is
the open part.

## 4. Antenna behaviour during the dead phase

- `ANT2` and `ANT3` are both `82–86 %` empty during `0xec`; `ANT2` was the best single chain
  at about `7.6–7.9` picture windows/s.
- A claim from another fork that `ANT3` avoids the gap did **not** reproduce on that unit.
- `ANT0`/`ANT1` and the combined masks were not reached by that project's first attempt.

OpenDJI already has all 23 capturable modes mapped in
[`antenna-paths-and-combos.md`](antenna-paths-and-combos.md); the dead-phase share per mode is
the measurement that is still missing.

---

## What OpenDJI does about it

- The decoder now survives the capture gaps that the cycle and the windowed USB reads create:
  lines decoded before a window's first V-sync are staged and placed from that V-sync instead
  of being written to a guessed row (`fm_cvbs_reset_line()`, see
  [`analog-fm-cvbs-and-ui.md`](analog-fm-cvbs-and-ui.md)).
- `s2_sdr_daemon` can now measure the cycle on our own units. `gate-scan [windows] [burst]
  [gap_ms]` in `analog.cmd` samples the four RXDFE `+0x18` registers, the active chain's
  `+0x1c` and the `0x5002005c` DMA pointer from the capture loop and writes `gate-scan.txt`.
  A long `burst` at a short `gap_ms` (e.g. `gate-scan 4 50 10`) covers a whole cycle at
  `10 ms` resolution, which is what the `~10 Hz` in-loop run could not resolve.
- The daemon also watches `0x5002005c` every ~`0.5 s` while capturing. Three zero reads in a
  row trigger one in-daemon `RESTORE_DIGITAL` + re-tune; if the pointer is still `0` the daemon
  publishes `stall=1` and `dma_ptr=0` in `analog.status` and writes `stall.flag`. A full
  bring-up is still required to clear a wedged dump engine, but the failure is now explicit
  and fast instead of a silently frozen canvas.
- The cycle itself and the stall are radio-side and remain open. They are not addressable
  from `fm_cvbs_demod.c`.

---

## 5. Open leads reported by other groups (unverified)

Recorded from public discussion, not measured here. Each is a mechanism worth testing on our
own unit, not a result.

| Lead | Why it matters for OpenDJI |
|---|---|
| Radio USB driver polls five `2 KiB` pool buffers and sends a ZLP per transfer, capping at ~`31 MB/s`. Repointing those pool buffers into unused LK SRAM and raising the capacity was reported to give ~`94 MB/s` with `8 KiB` frames and ~`190 MB/s` with `64 KiB` writes. | Bigger I/Q transfers mean fewer capture windows and smaller gaps, which directly reduces the work `fm_cvbs_reset_line()` has to hide. Worth checking whether the same buffer repoint applies to our `CMD_IQ_STREAM_RAW` path. |
| Stock AGC steps the gain every ~`15 ms` by `1–3 dB`; forcing a change costs a few ms of picture. | Matches the gain-state byte seen at `0x71216180` (`+0x27`) and the `0x0a → 0x2b → 0xec` cycle. A gain lock with a smooth ramp is the likely fix for the strong-signal banding. |
| The S2 DSP can be programmed from the S2 ARM, so the FM demod could run on the DSP instead of the E3T. | Would free the E3T and may remove the per-window hand-over cost that limits the picture rate. |
| ~`0.7 ms` of live I/Q (`~22k` samples at `30.72 MS/s`) was observed at `0x72048800`, looking like an analog buffer; freezes followed. | Could be a residual capture buffer or the source of the stall. Read it with `r32` during a stall. |
| Only `10 MHz` and `20 MHz` channel bandwidth modes were found; no `14 MHz`. | Constrains the analog channel plan. `20 MHz` was reported to be too heavy for the radio CPU with two-antenna combining. |


