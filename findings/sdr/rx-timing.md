# Sparse RX timing: what survives USB?

Source inspection at `0424d33` and synthetic host replay only. No device
timing measurements. **The current IQ replies do not establish elapsed
sample positions across requests.** This says nothing about counters that
might exist elsewhere in hardware.

## Source evidence

* [AP hook](../../sdr/s2_ap_hook.c), `run_iq_capture` (946–1039) and
  dispatch (1126–1156, 1175–1186): command 5 returns the last polled dump
  cursor in `status`, with bit 0 set on observed wrap. `len` is inferred
  filled bytes, capped and rounded down to 8 bytes (full buffer on wrap).
  The cursor is polled **before** freeze. Polling can miss laps. `done_sf`
  is an internal 8-bit completion check bypassed for `0xffff`, not a returned
  sample count. ARM_ONLY adds diagnostics including another cursor read.
  Command 20 returns slice bytes and success/error, not the edge position
  or an absolute time. Ring ordering only addresses positions within a dump.
* Same hook, `run_iq_stream_i8`, `run_iq_demod_s8`, `run_iq_stream_raw`
  (553, 691, 847): `status` is a 32-bit `XTASK_GET_TICK()` after enable,
  before checking for valid data. Comments assume ~1 ms ticks; even that
  would be ~15.6 PAL lines. One header announces total output bytes, not a
  timestamp per chunk. RAW can jump its read offset when backlog exceeds
  3/4 ring (862–875) without marking the hole. The DWT cycle delta in
  `CMD_FM_FE_BENCH` times computation, not RF acquisition.
* [Daemon](../../sdr/s2_sdr_daemon.c) `now_us`, `s2_cmd_impl`, `s2_cmd`,
  `prof_tick` (191, 433–458, 774): host monotonic elapsed time includes
  request, device wait and response transfer; loop averages include other
  work too. Default HOST_I16 uses command 5 and wrap ordering; RAW passes
  offset zero (2418–2440). `process_iq_frame` resets line placement before
  i16 processing (1686). In contrast i8/phase use local `++g_demod_seq`
  (1549, 1575), not producer continuity. `analog_iq_bytes` defaults to
  0xf0000 on G3 or 0x1e0000 otherwise (8/16 ms at 8 bytes per time step,
  15.36 MSPS, full fill). TEST20's 4 ms is a scenario, not that default.
* [Demod](../../sdr/fm_cvbs_demod.c) `sample_pos` increments on processed
  input (789). `fm_cvbs_gap` (242) adds externally supplied missing samples
  to phase only when anchored; otherwise it resets. H/V intervals cannot
  count skipped whole fields from repeated content alone.

## Reproduce (from repository root)

```sh
export TMPDIR="$(mktemp -d "$HOME/rx-test.XXXXXXXX")"
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST sdr/fm_cvbs_demod.c \
    sdr/test_fm_cvbs.c -lm -o "$TMPDIR/test"
"$TMPDIR/test"
"$TMPDIR/test" --timing
```

`--timing` uses TEST20's static row chart, fixed seed, fading, 30 dB SNR,
forced standard, PAL 312.5 lines or interlaced NTSC 262.5 (generator shifts
odd-field active rows by one). Fourteen windows start at sample zero then
advance by the indicated start-to-start intervals; 60/62 alternates starting
with 60. Each contains 61,440 complex samples at 15.36 MSPS. Every mode
reads identical IQ at `2 * true_start`. Reset skips a sequence number on
every break with no supplied gap, invoking the real line reset, not a cold
demod initialization. Prediction uses successive sequence numbers and
`gap = stamp[i] - stamp[i-1] - 61440` after the first push.

Exact stamps are true positions. Nominal assumes 61 ms for 60/62 and matches
truth on fixed schedules. Jitter adds deterministic bounded offsets to
absolute stamps (±8 or ±100 µs, so differences can err by twice that).
Clock error scales absolute time by 1 ± 100 ppm before rounding to samples;
it models timestamp clock skew relative to IQ, not a resampled signal or
video oscillator drift. Disturbances are separate, not measured USB traces.

## Simulated results

Final composite luma PSNR in dB, unshifted x=[20,620), y=[10,height−10),
unseen black. Rows count distinct output addresses over the full height,
not validated placements. Age is mean/max ms over seen rows at final
window end, using true window ends (up to 4 ms intra-window uncertainty).
The harness clears both coverage maps before each push because flags can
persist across windows. This scopes interpolation to that window; only
flagged writes including staged rows count, not interpolated holes.

| Standard / ms | Reset dB | Rows | Age | Exact dB | Rows | Age |
|---|---:|---:|---:|---:|---:|---:|
| PAL 60 | 4.77 | 39/288 | 60/60 | 4.77 | 38/288 | 0/0 |
| PAL 61 | 4.77 | 38/288 | 793/793 | 13.32 | 242/288 | 286/732 |
| PAL 60/62 | 4.77 | 38/288 | 792/792 | 11.63 | 226/288 | 281/732 |
| NTSC 60 | 6.41 | 100/240 | 502/780 | 11.13 | 240/240 | 102/240 |
| NTSC 61 | 5.40 | 73/240 | 252/793 | 11.56 | 240/240 | 183/793 |
| NTSC 60/62 | 5.46 | 80/240 | 287/792 | 10.70 | 240/240 | 144/548 |

Prediction sensitivity (same dB metric; replay prints rows and ages for
every case):

| Standard / ms | Nominal | ±8 µs | ±100 µs | −100 ppm | +100 ppm |
|---|---:|---:|---:|---:|---:|
| PAL 60 | 4.77 | 4.77 | 4.77 | 4.77 | 4.77 |
| PAL 61 | 13.32 | 13.32 | 9.91 | 8.28 | 8.35 |
| PAL 60/62 | 10.77 | 11.63 | 7.89 | 7.93 | 7.98 |
| NTSC 60 | 11.13 | 11.13 | 9.61 | 11.13 | 11.13 |
| NTSC 61 | 11.56 | 11.56 | 9.79 | 11.56 | 11.56 |
| NTSC 60/62 | 10.56 | 10.70 | 9.58 | 10.70 | 10.70 |

60 ms repeats three PAL fields exactly. At 61 ms, PAL +100 ppm covers
**more** addresses (243) despite losing nearly 5 dB: a clock can drift
79 µs over 793 ms. NTSC's full coverage still includes rows up to 793 ms
old. These short, single-phase runs establish neither jitter tolerance nor
motion quality, refresh rate or live gains.

## Proposed producer contract and later bench verification

Per contiguous span: version, stream epoch/config (sample rate, format,
lane layout), sequence, 64-bit first chronological sample index, actual
valid complex samples per lane, validity/loss flags and timing uncertainty.
Index counts sample periods **including downtime** in a common clock domain;
alternatively latch first-sample time with known tick scale and calibrated
mapping. Account for ring rotation and slice offset before stamping. Split
internal drops or invalidate the span. Verify payload length against layout.
Use checked differences from previous exclusive end: zero is contiguous,
positive known representable gaps allow prediction. Reset on unknown loss,
overlap, uncertain wrap, epoch/config change or excessive accumulated error.

1. Later, use an independently timed source with unique field/row markers
   and a moving patch. Establish continuous reference timing for both
   standards. Verify lane stride, actual rate, first and last sample mapping.
2. Log producer metadata and marker truth alongside separate host submit,
   header and completion times. Vary cadence, initial phase and host load;
   exercise short/empty fills, stalls, dropped chunks, wraps and restarts.
   Check sequence, age and counter continuity against markers, not USB time.
3. Compare inferred gaps and cumulative phase error between anchors (bias,
   p95, worst, ppm over long runs). Require margin below half a line
   (~32 µs) and reliable invalidation of ambiguous spans. Replay identical
   captures with reset, measured timing and marker truth; compare fixed-crop
   PSNR, wrong-row rate, coverage and age against the time-matched reference
   before considering live prediction.
