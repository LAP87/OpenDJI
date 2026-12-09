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
[`sparrow2-g3-live-surface-scan.md`](sparrow2-g3-live-surface-scan.md).

**Writer and usable layout (MacieG's tinkerglass analog mod, G3 `01.00.1600`).** The
mod does not touch the 88-record `0x71216180` table. It writes the five per-band
gain-control tables that the O4 search reads when it opens a receive window, and keeps the
window with the search hold:

| Item | Value |
|---|---|
| Gain-control tables | `0x71277468`, `0x712775a4`, `0x712776e0`, `0x7127781c`, `0x71277958` |
| Word `a` (stock) | `0x0aec1900` (the three gain bytes are `g0` at `+2`, `g1` at `+3`) |
| Word `b` (stock) | `0x06121e2d` (gains `g2` at `+0`; last table `0x06121e28`) |
| DC-correction words | `0x7120ebd4`, `0x7120ebf0`, `0x7120ec0c`, `0x7120ec28`, `0x7120ec44`, `0x7120ec60`, `0x7120ec7c`, `0x7120ec98` |
| DC stock / slow | `0x01000100` → `0x00000100` (slow tracking only; the quick estimate takes 14–55 % of the signal) |
| Search word | `0x7302a690`: `0xe027e146` stock → `0xe11ae11b` hold |

All three gains become the wanted dB value, the search is released for one request so a new
window opens with them, then it is held again. A change costs `6–30 ms` of picture, so the
mod's `gain.h` only changes when another gain would have saved more than that over the last
second (level/peak damage model, `150 ms` cost, `1.5×` hysteresis upward). The hook and
gain-table writer are in the tinkerglass PR #84; the algorithm is `mods/analog/view/gain.h`
there. Not ported to OpenDJI yet.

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
- `s2_sdr_daemon` can now measure the cycle on our own units. `gate-scan [n]` in
  `analog.cmd` samples `0x52041018` / `0x5204101c` and the `0x5002005c` DMA pointer every
  `5 ms` for `n` samples (default `200`, max `300`) and writes `gate-scan.txt`. That is the
  measurement needed to turn this page from an external report into an OpenDJI finding.
- The daemon also watches `0x5002005c` every ~`0.5 s` while capturing. Three zero reads in a
  row trigger one in-daemon `RESTORE_DIGITAL` + re-tune; if the pointer is still `0` the daemon
  publishes `stall=1` and `dma_ptr=0` in `analog.status` and writes `stall.flag`. A full
  bring-up is still required to clear a wedged dump engine, but the failure is now explicit
  and fast instead of a silently frozen canvas.
- **O4 search hold (prototype, not merged).** MacieG's tinkerglass mod writes the G3
  search branch word at `0x7302a690` (`0xe027e146` → `0xe11ae11b`) and the receiver-count
  word at `0x7302f8a8` (`0xfe1ff7fb` → `0xbf004608`) to keep the receiver on the tuned
  slot. This is recorded as a lead; the OpenDJI `CMD_SEARCH_HOLD`/`set-hold` prototype was
  kept out of the daemon until it has more live evidence.
  **N3 `fw 0900` is not the same layout:** the same two addresses read `0x21062001` and
  `0x71aaf204` on an N3 (`e3t_zv300`, live `r32` 2026-12-09), so the G3 words are refused.
- The cycle itself and the stall are radio-side and remain open. They are not addressable
  from `fm_cvbs_demod.c`.

