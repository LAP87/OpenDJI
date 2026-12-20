# N3-01 and N3-02 · field cadence and antenna decisions

**18 December 2026.** A [four-chain N3 report and matching test plan](third-party-sdr.md#four-chain-reception-and-field-timing)
describe a different receiver state from the earlier OpenDJI runs below.
Independent per-field timing and a matched picture comparison remain open.

14 December 2026 · OpenDJI baseline `ca5b28d` · ZV300 incremental 29024,
internal 10.00.59.41. CPU replay ran on the N3. The antenna comparison
ran on a host. No live RF, panel or glass-to-glass result is claimed.

## N3-01 · one second through the actual E3T decoder

At the original baseline the AP8 daemon consumed 1,572,864 signed phase samples per command
at 15.36 MS/s, or 102.4 ms of nominal input. It renders once after the
command. Even a perfect real-time producer would therefore deliver at most
9.77 canvas updates/s on that path. The default HOST16 route is a separate
path. The AP hook can skip samples when lapped, without reporting the gap.

The experimental N3 daemon flag `--progressive-ap8` implies shared memory
and takes effect during daemon operation on route `ap8`. It processes 16 KiB
at a time (1.067 ms nominal at full rate), publishes on decoder field
completion, declares a discontinuity at command boundaries and avoids
periodic AUTO scans while locked. The USB reader and decoder are still
serial. A slow decoder can stall reception. This is a bench option.
No M7 change, new radio command or permanent configuration is required.

| Offline input | Processing time (ms) | Canvas work included (ms) | V-sync / completed / published |
|---|---:|---:|---:|
| Colour, run 1 | 2008.779 | 107.590 | 60 / 59 / 59 |
| Colour, run 2 | 1989.879 | 101.905 | 60 / 59 / 59 |
| Luma, run 1 | 1523.498 | 107.007 | 60 / 59 / 59 |
| Luma, run 2 | 1518.101 | 101.001 | 60 / 59 / 59 |

The unpaced 15,375,360-byte interlaced NTSC fixture spans 1.001 s. The first
V-sync establishes the origin. Both colour runs ended in colour lock. Clock
samples outside the runs showed four cores at 1.2 GHz. The static executable
read a temporary fixture on the unit and wrote to an in-process RAM canvas.
Timing excludes file reads, USB, display consumer and optical delay.
An earlier fast-math build took 1835–1870 ms in three runs. No default
compiler flags changed. Even luma exceeds real time. Start by profiling
the common per-sample sync and scanline loops, then overlap USB and decode
with a bounded queue. Removing canvas work alone cannot close this gap.

Reproduce from `sdr/` (the two daemon lines run on AArch64, or under QEMU
for functional checks only):

```sh
bash build.sh
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c test_fm_cvbs.c -lm -o /tmp/n3-cvbs
/tmp/n3-cvbs --ap8-fixture > /tmp/ntsc.s8
./s2_sdr_daemon --bench-ap8 < /tmp/ntsc.s8
./s2_sdr_daemon --bench-ap8-luma < /tmp/ntsc.s8
```

The measured fixture SHA-256 was `0cc7f3412b2e1cf2f2443afd504f968d695d05fd584101c40353ce14e0494cd5`.
Regenerate on the same host for strict comparison.

### Counters to compare during a future live run

- `analog.status` reports cumulative shared-memory `ap8_commands`, `ap8_published`
  and `ap8_max_gap_us`. Existing `frames` counts loop activity. `fields`
  resets with the decoder. Since N3-01G, free-running wraps are counted
  separately in `free_wraps` and do not increment `fields`.
- Canvas reserved words 1–3 carry the decoder field ID, low monotonic
  microseconds at render entry, and decoder epoch. Epoch zero disables
  tracking. Both header and pixels are now inside the seqlock.
- `sdr-view.log` reports 120-observation checkpoints. For each epoch,
  estimate distinct IDs/s as (seen − duplicates − 1) × 1e6 / elapsed_us.
  `skipped` counts unseen decoder IDs after the first observation.
  `max_age_us` ends at repush return. Failed or unavailable repush calls
  are separate. A 32-bit microsecond clock wraps in ~71.6 minutes.
  Use shorter runs. Start the daemon before the viewer and use a clean
  staging directory to avoid old shared-memory files.
- Test actual panel cadence with an optical counter. A decoder ID may
  contain interpolated or stale rows. Neither a HAL success nor a fresh
  decoder ID proves fresh source content or a displayed frame.

## External code review

- [OpenN3Display CP discriminator](https://github.com/nitinbngowda/OpenN3Display/blob/016d653b10208eb74a65771df4c1348b0698a79f/device/analog-sdr/s2_cp_hook_n3.c#L412-L450)
  averages adjacent complex samples per lane, accumulates each lane's
  lag-one dot and cross products, then extracts phase. Constant branch
  phase cancels independently. This differs from weighting complex
  voltages using calibrated channel and noise estimates.
  [The daemon](https://github.com/nitinbngowda/OpenN3Display/blob/016d653b10208eb74a65771df4c1348b0698a79f/device/analog-sdr/s2_sdr_daemon_n3.c#L4094-L4180)
  separates ingestion and decoding with a ring, suppresses stale probes
  and backs off probing during lock. [NV12 FPS](https://github.com/nitinbngowda/OpenN3Display/blob/016d653b10208eb74a65771df4c1348b0698a79f/device/analog-sdr/n3_analog_disp.c#L1069-L1085)
  counts successful submissions.
- [TamairNV's 10.24 MS/s AP path](https://github.com/TamairNV/analog-n3/blob/2b1e34a3c10d744e1d747906d9f21f586363b612/sdr/s2_ap_hook.c#L1679-L1749)
  estimates relative phase from sparse complex correlations, smooths them
  and rotates in 90-degree steps. A 2:1 energy imbalance favours a single
  lane. [The hybrid controller](https://github.com/TamairNV/analog-n3/blob/2b1e34a3c10d744e1d747906d9f21f586363b612/sdr/s2_sdr_daemon.c#L4753-L4770)
  uses gain history and dwell time to favour a single lane in strong
  conditions and dual when weak. [Viewer telemetry](https://github.com/TamairNV/analog-n3/blob/2b1e34a3c10d744e1d747906d9f21f586363b612/mods/mods/sdr-view/sdr_view.c#L2395-L2450)
  tracks sequence gaps and repush costs. [Its 20 MHz probe](https://github.com/TamairNV/analog-n3/blob/2b1e34a3c10d744e1d747906d9f21f586363b612/sdr/s2_sdr_daemon.c#L2390-L2415)
  checks four tick counters but ultimately picks one pair. This code
  alone does not establish four live N3 streams.

## N3-02 · [36 matched synthetic trials](n3-pairs.csv)

Regenerated on 16 December with N3-01G and GCC 16.2.1 at `-O3`.
Run `/tmp/n3-cvbs --n3-pairs`. Each method sees identical synchronous
12-bit IQ within each case. Four NTSC fields, fixed seed, nominal amplitude
750, independent component noise σ=150. The second branch has 1.65 radians
of phase offset. Tests separately reduce the first amplitude to 12%, overload
it by 25× in the final quarter, or delay branch 3 by three samples.
PSNR and chroma error score the final framebuffer against the reference.
These short deterministic tests are sensitive to line placement.

| Luma PSNR (dB) | Balanced | Fade 2 | Clip 2 | Delayed 3 |
|---|---:|---:|---:|---:|
| Power selection | 23.27 | 23.65 | 12.88 | 23.27 |
| Quadrant rotation | 23.68 | 22.76 | 22.11 | 7.12 |
| Differential sum | 23.94 | 23.30 | 21.51 | 22.68 |
| Guarded differential | 23.94 | 23.65 | 23.65 | 22.96 |
| Four simulated branches, known gains | 24.36 | 24.28 | 23.27 | 22.61 |

These are independently implemented algorithm comparisons, not executions
of either external binary. The guarded model compares clipping counts,
power and normalized cross-correlation in 250 µs blocks before choosing
the differential sum or one branch. It uses the whole block and applies
one decision across each phase difference. The oracle rows know flat
complex gains only. They cannot undo clipping or unequal delays. The
balanced result trades a small chroma error increase for improved luma.
Check delay compensation and moving edges on longer paired recordings
before promoting a model to the radio.

## Four physical antennas vs four usable inputs

[DJI lists 2T4R](https://www.dji.com/goggles-n3). See also the
[FCC exhibit](https://fccid.io/SS3-TKGSM24/Test-Report/DJI-Antenna-Datasheet-ZV300-Antenna-2024-10-21-7755384).
Antenna numbering at the enclosure has not been traced to DMA lane order.
The [normal route parser](../../sdr/analog_routes.c) accepts one or two
lanes. A separate raw IQ8×4 layout fits four complex samples in the same
eight bytes as dual IQ16. Four feed points, four-way selection, and
simultaneous phase combining are different capabilities.

Rechecked stored December 13 files on the N3 using
`python3 sdr/n3_lanes.py iq8x4 rx0f.iq p8_*.iq q8.iq` (NumPy).
These are archived windows interpreted using the earlier capture notes
and names. No fresh capture metadata was recorded in this run.

- In rx0f and eight p8 windows, lanes 0 and 1 were zero across 133,120
  records. Both remaining lanes varied. Empty rx01/02/03 files are
  inconclusive.
- q8 had apparent activity in the first two lanes only in records
  [20480, 81920). All four odd bytes there stay in −1…1 and the even
  bytes vary widely. Dual little-endian IQ16 is plausible. Exclude this
  mixed-looking window from four-way claims.
- The audit checks for varying, nonidentical streams. Noise can pass.
  A decisive test needs simultaneous counters, verified layout and timing,
  then selective shielding of each physical antenna with a fixed source.
  Measure coherence, delay and independent response before enabling fusion.
  A signal correlation alone cannot predict combining gain without the
  noise covariance and channel estimates.

## N3-01D/E · 16 December follow-up

### Replaying on the N3

Input is synthetic signed phase, 15.36 MS/s. On the N3 build 29024 the
profiled scalar run nearest the median spent 1006 ms decoding rows, of
which 970 ms went to pixels. Canvas rendering cost another 98 ms. The
remaining 918 ms include continuous filtering, sync and slice overhead.
The following are exploratory medians over three unpaced replays of 1001 ms
of colour NTSC on 14 December. No file read time is charged.

| Stage | Processing ms |
|---|---:|
| Scalar with profile counters | 2022 |
| Four-row NEON only, intermediate build | 1329 |
| NEON plus seven-sample sync fast path | 1045 |
| Same plus one worker | 927 |
| Worker on CPU 1, producer on CPU 0 | 916 |

Each vector lane advances an independent line's chroma filter. Short,
unplaced, monochrome and history-dependent lines stay scalar. The producer
drains the two slots on vertical sync, free-running wrap and at the end of
each input slice. This implementation assumes one decoder per process.
The parallel build uses a dedicated pixel worker with a spin then futex
wait. CPU affinity is an offline experiment. Scalar remains the default.

[Timed runs](n3-replay.csv) use 30.03 seconds of input from anonymous RAM.
The trace is buffered in memory and written on the goggles after decoding.
ADB stages the input before the test and retrieves the log afterwards.
The first V-sync sets the origin. Rate spans the first and last published
fields. A late field reached the RAM canvas over 16,683 µs after the sample
time of its detected V-sync. Percentiles use nearest rank.

- `paced` is unpinned. `solo` uses CPUs 0/1 and 16 KiB slices. The latter
  averaged 59.943 fields/s but missed 212 of 1799 deadlines. The median
  lag was 3.17 ms and the slowest field lagged 107.60 ms.
- `flow` carried queued rows across slices. It increased the tail and was
  dropped. Two earlier overlapping exploratory runs were also excluded.
- `final` on 16 December used the pinned build while another bench session
  had access to the goggles. It reached 26.586 fields/s. Exclude it from
  comparisons. Neither contention nor CPU clocks were measured in that run.

All four traces have continuous IDs, colour lock and 240 reported rows per
field. These counts describe the synthetic replay. They say nothing about
fresh RF samples, panel scanout or end-to-end delay. The three AArch64 QEMU
comparisons between scalar and parallel matched the rolling canvas hashes
for NTSC (13499229167714597943), noisy NTSC (3658749133588042493) and PAL
(17673552623786277211). The N3 also matched the first hash. The hash includes
the HUD and covers only visible canvas pixels. Real scenes remain untested.

From `sdr/`, build the fixture with the host command above. With exclusive
use of the test device, select its current transport ID from `adb devices -l`.
Modes are `scalar`, `profile`, `neon`, `parallel` and `pinned`. The launcher
accepts extra executables for the short comparisons. Only the first gets
the paced run. Use the complete NTSC fixture for that run.

```sh
ODJI_CVBS_MODE=pinned bash build.sh
ODJI_ADB_TRANSPORT="$transport_id" ./n3_replay.sh /tmp/ntsc.s8 run.log ./s2_sdr_daemon
python3 n3_replay_summary.py run.log
/tmp/n3-cvbs --n3-quad
```

### N3-02 · simulated four-way combining

[Five matched cases](n3-quad.csv) compare two inputs with four using
signal-derived decisions. Compared with the guarded pair, the four-way
model improved luma PSNR by 0.38 dB balanced, 0.63 dB with fade or clipping
and 1.29 dB with a delayed branch. Chroma error rose slightly in the last
three cases. Two silent inputs produced zero gain. Trials contain only
three completed fields each.

In three more stored IQ8×4 windows (b1–b3, 49,152 records total), the first
two lanes were zero. The first 20,480 records of mode A and B were identical
and included a sentinel. Exclude them. The 53 rows in the three existing
N3 analog matrices all report cvbs=0. No live four-way ranking follows.
For a new capture, retain rate, lane layout, simultaneous counters, sample
gaps and a selective attenuation test per antenna. Compare the best single,
the pair and all four on the same captured samples.

### Integration priorities before N3-01F/G on 16 December

1. Reconcile [#83](https://github.com/LAP87/OpenDJI/pull/83) with
   [#73](https://github.com/LAP87/OpenDJI/pull/73) offline. There is a
   merge conflict in s2_sdr_daemon.c. Keep one publish per field ID and
   count received, interpolated and repeated rows separately. Preserve
   colour and measure recovery after deliberate gaps in both standards.
   [OpenN3Display §33.6](https://github.com/nitinbngowda/OpenN3Display/blob/85a09248/docs/ANALOG_RESEARCH.md)
   reports a false horizontal lock after gaps in host replay.
2. On the next exclusive N3 bench, measure source sample counters and
   sustained phase throughput before timing the display. The [G3 AP8
   measurements](https://github.com/LAP87/OpenDJI/blob/fbbe67ea/findings/sdr/analog-intake-chroma-snr.md)
   of roughly 4.4 MB/s fall short of 15.36 MB/s. Test this separately on N3.
   [TamairNV](https://github.com/TamairNV/analog-n3/tree/9c30240c)
   reports co-processor DUAL 2+3 at 15.36 MS/s. Check whether dual stays
   active throughout each trial because the daemon can fall back to single.
3. Repeat with a moving source for five minutes. Log source gaps, late
   canvases, consumer duplicates, missed IDs and observed panel changes
   separately. Target one unique update per NTSC field (60000/1001 Hz)
   with zero misses. A DVR frame count cannot establish this.

## N3-01F/G · offline integration, 16 December 2026

Combined [#73](https://github.com/LAP87/OpenDJI/pull/73) at `cc32856`,
the local SIMD work at `27cfbd9` and selected decoder and publication
changes from [#83](https://github.com/LAP87/OpenDJI/pull/83) at `fbbe67ea`.
The final integration also includes the G3 transport measurements, the
HOST16 estimator from #77 and the channel-change behavior from #74.
The retune overlay holds the previous frame until lock or timeout.
The G2 fullscreen path reuses its own display callback for timing and
pushes only once. No goggles were used for this stage.

### F · shared-memory publication

Both the progressive reader and the buffered AP8 shared-memory path use
`consume_ap8`. The latter walks the received buffer in 16 KiB steps.
Only that function publishes completed video fields on those paths.
The outer loop can still draw meters before lock. File-backed output
keeps the previous rate limit. A buffered command can publish several
fields in a burst. Publication does not guarantee that the viewer saw
each field.

The AP8 time estimator in [#83's daemon](https://github.com/LAP87/OpenDJI/blob/fbbe67ea/sdr/s2_sdr_daemon.c)
multiplies elapsed microseconds by samples per second and divides by
1,000. That overstates elapsed samples by 1,000×. Even a corrected time
conversion would include local processing delays. Within a command the
decoder treats the slices as contiguous. Each new command declares an
unknown discontinuity. Known missing sample counts can be supplied with
`fm_cvbs_set_gap`. Silent producer skips remain undetectable from byte
counts.

| Synthetic input | 16 KiB | Buffered, continuous | Buffered, unknown gap per command |
|---|---:|---:|---:|
| NTSC, 60 vertical edges | 59 | 59 | 56 |
| NTSC, 8 dB, 10 edges | 9 | 9 | 9 |
| PAL, 10 edges | 9 | 9 | 9 |

The table shows published fields. All 18 AArch64 QEMU runs passed after integration.
For each input and mode the scalar and parallel canvas hashes matched.
The first two columns also matched across read sizes. Every publish
advanced the shared sequence by two with the expected epoch and field
ID. PAL had colour lock on eight of nine publications during automatic
standard acquisition. In the last column no samples were physically
removed. The same bytes were marked discontinuous every 1,572,864
samples. Three NTSC fields failed to qualify after a restart. This is
a real limitation of the current placement policy, even with zero ID
errors. Obtain sample continuity evidence before trying to recover those
fields. A synthetic timed QEMU run also produced 1,799 ordered records
with 240 decoded rows each. Emulator timing is irrelevant to N3 speed.

### G · sync recovery and row accounting

- The decoder uses measured line timing for gaps and small horizontal
  origin corrections once 4,096 credible line intervals are available.
  Unknown gaps discard coverage and chroma history. A partial interval
  cannot change the auto-detected standard.
- An early broad pulse is rejected. A sustained low level cannot retrigger
  vertical sync merely because the cooldown expired. After 32 missed
  horizontal edges following a completed field, restart level estimation.
- A smoothed sync pulse height protects against dark-scene gain collapse.
  Applying a clamp to individual lines reduced the 10 dB test from 21.91
  to 21.76 dB. The smoothed version restored 21.91 dB. The 25 dB colour
  and PAL tests measured 25.01 and 24.04 dB respectively.
- Interpolate up to 40 missing rows between picture rows. Limit one-sided
  repairs to four. `rows_decoded`, `rows_interpolated`, `rows_held` and
  `rows_blank` partition `field_height`. Held rows include initial pixels
  without an earlier picture. Exact-black pixel rows are a separate
  diagnostic. A decoded row is not proof of uninterrupted radio input.
- The paced logger adds interpolated, held and blank counts. The summary
  validates their total and still accepts legacy records. Earlier device
  timings and hashes above describe the previous build.

The host suite injects ten gap lengths both with and without a sample count
for each standard. All 40 recovered by the fixed comparison point at the
sixth vertical edge. Minimum recovered luma PSNR against the uninterrupted
decode was 65.41 dB NTSC and 68.00 dB PAL. These are recovery comparisons,
not source-image PSNR or worst-case recovery times. Extra cases cover
false H/V pulses, burst loss and return, flat input across a free-running
wrap, dark picture vs blanking, clipping and the 40/41-row repair boundary.

### Reproduce without a device

From `sdr/`, using GCC, Clang, LLD and qemu-aarch64 on the host:

```sh
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c test_fm_cvbs.c -lm -o /tmp/n3-cvbs
/tmp/n3-cvbs --n3-sync
/tmp/n3-cvbs --timing
bash test_n3_ap8.sh
python3 test_n3_replay_summary.py
```

## N3-03 · receiver and field audit, 18 December 2026

One ZV300, build 29024. The running receiver identified itself as
`v0.1.07-517bb8c6`. No receiver configuration, channel or firmware changes
were made. The measurements below are three distinct experiments.

### A · Lane evidence

The running receiver reported `antenna_policy=quadfusion`, `quad_path=cp`,
10 MHz bandwidth and 5806 MHz. These fields describe policy and processing
location. The sampled status files did not include per-lane counters or
a physical antenna map. In a separate [source revision](https://github.com/raven-analog/raven/blob/e411663bcc9d41129eede4f6e5df1ef04aa383ee/device/rk_analogd.c#L2624-L2634)
the N3 UI lane count is compiled as two even though the
[port report](https://github.com/raven-analog/raven/blob/e411663bcc9d41129eede4f6e5df1ef04aa383ee/docs/N3-PORT.md#four-chain-live-verification-2026-12-17)
describes four. Neither the UI count nor the policy label establishes the
number of live inputs on the installed build.

Re-read 13 archived December 13 files from the device. Under the recorded
IQ8×4 interpretation, lanes 0 and 1 were zero across 182,272 records in
12 files. Exclude q8.iq because records [20480, 81920) fit dual IQ16.
These data predate the external four-chain report. To resolve the map,
capture four synchronous streams with known layout, per-chain counters
and fixed gain. Compare baseline, selective attenuation of one physical
element and recovery in repeated trials. Reject a common gain change,
a format switch or a duplicated stream as evidence of independence.

### B · Matched comparison

[Archived inputs and SHA-256 digests](n3-03-matched.csv) cover 56 blocks
of up to 3,840 records each. Run `--n3-iq8` on one validated file at a
time. The same selection rule and differential demodulator see either
lanes 2/3 or all four lanes. Neither selected masks nor phase bytes changed.
Two clipped blocks in b1 had no selection in either mode. This is a fallback
check. None of these windows can establish four-live-lane image quality.

The [synthetic comparison](n3-quad.csv) now includes `matched2`, which
restricts the exact `guard4` rule to the first two generated inputs. The
older `guarded` method uses a different rule. Each run completes three fields.

| Scenario | Luma PSNR gain, four minus two (dB) | Chroma MAE, two → four |
|---|---:|---:|
| Balanced | +0.38 | 0.1414 → 0.1396 |
| Fade | +0.63 | 0.1375 → 0.1413 |
| Clipping | +0.63 | 0.1375 → 0.1413 |
| Delayed branch | +0.91 | 0.1773 → 0.1404 |
| Two silent | 0.00 | 0.1414 → 0.1414 |

### C · Local timing

1. **Existing live receiver.** [450 monotonic snapshots](n3-03-passive.csv)
   cover 90.093 s. The first snapshot is a baseline. Count one update
   per change in `frames` or `returns_total` independently. There were
   89 viewer intervals totaling 90.040 s, 4,190 reported presentations
   (46.535/s) and zero busy skips. The cumulative return delta was also
   4,190. The 90 asynchronous receiver updates counted 4,195 decoded
   fields, 4,196 publications, 1,211 shed fields, 54 block drops, zero
   resyncs and zero reported gap overruns. Maximum backlog was 64,264 µs.
   Signal ranged from −60 to −49 on the receiver's dB scale. The counters
   suggest decoder pressure. Separate update boundaries prevent matching
   individual fields. A preliminary shell poll averaged 43.58/s and is
   excluded from this run because it used a wall clock and spawned processes.
2. **OpenDJI under contention.** After observation ended, the NEON + worker
   daemon replayed the NTSC fixture entirely from RAM while the other
   receiver was still running. The [trace](n3-03-trace.csv) has 1,799
   consecutive IDs and color lock on every field. Publication averaged
   42.077/s. Every field exceeded 16,683 µs from source edge to readiness.
   The final lag reached 12.77 s. This measures a competing workload.
   It cannot estimate standalone decoder speed or viewer presentation.
3. **OpenDJI viewer.** The [optional trace](../../mods/mods/sdr-view/README.md#optional-per-field-trace)
   captures individual repush results. It was host-tested and cross-built,
   without installing it over the active receiver. The two measurements
   above lack optical scanout evidence. Neither establishes locked 59.94 Hz.

### Reproduce the analysis

Build the [observer](../../sdr/n3_observe.c) using Android NDK arm64 clang.
On the existing compatible receiver, run it once with stdout redirected
to a new private device file. Retrieve it only after completion. The
observer reads existing status files and sleeps 200 ms between samples.
Run the following from the repository root with a local copy of that log
and a verified IQ8×4 input. The CSV comparator emits the five numeric
columns after the filename and digest in the archived comparison.

```sh
python3 sdr/n3_observe.py mono.log new-observation.csv
python3 sdr/n3_replay_summary.py findings/sdr/n3-03-trace.csv
python3 sdr/n3_lanes.py iq8x4 capture.iq
gcc -O3 -DODJI_FM_CVBS_TEST sdr/fm_cvbs_demod.c sdr/rx_diversity.c sdr/test_fm_cvbs.c -lm -o /tmp/n3-cvbs
/tmp/n3-cvbs --n3-iq8 < capture.iq
/tmp/n3-cvbs --n3-quad
```

## N3-03D and E · stage costs and isolated replay

**18 December 2026, one ZV300, Android build 29024.** The same unpinned
binary and NTSC input ran on the same unit before and after the live
receiver stopped. Logs stayed on the headset until each run finished.
The 30.03 s input was replayed from RAM. A deadline miss means that
publication finished more than 16,683 µs after the corresponding synthetic
source edge. This test ends at RAM publication. It cannot verify scanout.

### E · Delivery under load

| Receiver during replay | Fields/s | Late / 1,799 | Longest late streak | Median lag | P95 lag |
|---|---:|---:|---:|---:|---:|
| [Raven active](n3-03de/active.csv) | 42.234 | 1,798 | 1,798 | 7,178.3 ms | 12,089.6 ms |
| [Stock, run 1](n3-03de/replay-1.csv) | 59.943 | 736 | 164 | 8.6 ms | 92.7 ms |
| [Stock, CPU 0/1](n3-03de/pinned-2.csv) | 59.652 | 1,716 | 1,126 | 124.0 ms | 213.9 ms |
| [Stock, run 3](n3-03de/replay-3.csv) | 59.875 | 1,142 | 252 | 33.6 ms | 104.2 ms |

[Summary](n3-03de/cadence.csv) · [Stock service checks](n3-03de/events.txt)

All four traces have continuous IDs, 240 decoded rows per field, color
lock throughout and no held, interpolated or blank rows. Run 1 recovered
to 4.737 ms lag at the last field despite reaching 155.026 ms earlier.
A near-target average can therefore hide substantial stalls. CPU binding
performed worst among the stock runs. Only one pinned run was taken,
so keep affinity experimental. The fixed order and lack of continuous
frequency or thermal readings limit causal attribution.

Before replay, the [live receiver](n3-03de/raven.csv) reported 4,473
presentations in 90.830 s of viewer intervals (49.246/s), 964 shed fields,
40 block drops and zero resyncs. The median of 90 distinct viewer
intervals' mean scale times was 5.467 ms. This was Raven v0.1.07-517bb8c6
at 5806 MHz, 10 MHz bandwidth. The receiver exited on loss of frames
during the pause and restored the stock services. The interrupted
transition round was discarded. Stock services were running and the
receiver status file absent at every subsequent round boundary.

### D · Decoder profile

Medians over three unpaced passes per build, in milliseconds per 1.001 s
fixture. The variant order rotated each round. Each color run was followed
by its luma-only control. Profiling uses the AArch64 virtual counter.
Stage timers overlap and each column is a separate median.

| Build | Color total | Luma total | SIMD batch | Producer wait | 640×360 blit | RAM publication |
|---|---:|---:|---:|---:|---:|---:|
| Scalar | 1996.1 | 1499.6 | — | — | 40.6 | 52.9 |
| NEON | 1054.5 | 1200.4 | 327.9 | — | 40.3 | 50.5 |
| NEON + worker | 1030.2 | 1174.3 | 422.3 | 241.9 | 50.6 | 59.1 |

[Raw stage counters](n3-03de/profile.txt) · [Medians](n3-03de/stages.csv) ·
[Output verification](n3-03de/verify.txt)

- The NEON color path batches four rows. Luma bypasses this path, so the
  difference between the two runs cannot isolate the cost of chroma.
  The scalar color run took 496.5 ms longer than its luma control.
- The worker variant spent about 242 ms inside its wait loop. Batch
  execution overlaps that wait and other producer work. The line timer
  includes row submission and can include a wait. The pixel counter
  covers scalar fallback only. The worker's color total ranged from
  807.8 to 1,066.6 ms, much wider than its 24.3 ms median advantage
  over single-threaded NEON. Compare shorter waits and batch sizes on
  matched input before selecting a default.
- All five verification builds matched hash `3181742927056550983` on
  the clean color fixture with 59 publications each. This checks output
  equivalence on that input. The [viewer scaling bench](../../mods/mods/sdr-view/bench_sdr_scale.c)
  was cross-built and tested on the host only. The RAM blit timer above
  excludes final 2× scaling and display submission.

### Reproduction

Use the AArch64 flags from [the offline suite](../../sdr/test_n3_ap8.sh)
and the fixture generated by `--ap8-fixture`. Build `replay` with NEON and
the worker, and `pinned` with the additional `ODJI_CVBS_PIN` define.
For `pscalar`, `pneon` and `pworker`, add `ODJI_CVBS_PROFILE` to scalar,
NEON and NEON + worker respectively. The equivalent build modes are
`profile`, `profile-neon` and `profile-parallel`. The uninstrumented replay
binary had SHA-256 `b38488cdbbe5a5b3182447b1d9ccf396d32847f2baae6ae89a9d49566b948f2c`.
The input had SHA-256 `0cc7f3412b2e1cf2f2443afd504f968d695d05fd584101c40353ce14e0494cd5`.

The [stock replay runner](../../sdr/n3_profile.sh) expects those five
executables and `in.s8` in a fresh directory on the headset. It checks
stock state and leaves receiver lifecycle management to the operator.
For the active comparison run only `./replay --pace-ap8 <in.s8 >active.csv`.
Recompute the saved summaries offline from the repository root:

```sh
python3 sdr/n3_profile_summary.py findings/sdr/n3-03de/profile.txt
python3 sdr/test_n3_profile.py
```

## N3-04A to E · offline color pipeline

**Synthetic replay, 18 December 2026.** The host ran the freestanding
AArch64 daemon under QEMU. No new headset, RF, thermal or display timings
were collected. The scalar build remains the default. The following
changes target the waiting and publication costs seen in N3-03D/E.

- **A · Synchronization.** The [pixel worker](../../sdr/cvbs_neon.h)
  consumes jobs in order. Each slot has a ready bit and a waiter bit.
  After bounded spinning the waiting thread parks on a private futex.
  The producer drains the queue before field completion, free wrap and
  return to the caller. Slots hold row groups within a field.
- **B · Queue size.** In parallel builds, set `ODJI_CVBS_SLOTS` to 2 or 3
  and `ODJI_CVBS_ROWS` to 4 or 8. The experimental default of 3 × 4
  permits another outstanding job without waiting to collect eight rows.
  On the first 2,562,560 clean samples, both depths produced 687 SIMD
  batches. Eight rows reduced submissions from 687 to 401 (41.6%).
  Partial jobs still flush at slice boundaries. Larger jobs may delay
  the first rows. Device measurements must determine the best setting.
- **C · Publication.** Once shared memory is ready, NEON builds publish
  the 24 HUD rows and vertically mapped decoder rows directly under the
  [canvas seqlock](../../sdr/canvas_shm.h). This skips one 921,600-byte
  intermediate canvas write per field. The reader retains a consistent
  snapshot. File fallback still builds the full local canvas. Scaling
  now contributes to `publish_us` on the direct path. Compare total
  `render_us` across versions.
- **D · Pixels.** The color loop transposes four columns at a time,
  reducing its RGBA temporary from 10,240 to 64 bytes while keeping
  the chroma filter state across tiles. AArch64 vector loads and stores
  copy canvas rows and expand viewer pixels 2× with a scalar tail.
  The [pixel test](../../sdr/test_n3_pixels.c) checks both source heights,
  HUD boundaries, sequence state and unaligned row widths 0 through 640.
- **E · Recovery.** The [regression suite](../../sdr/test_n3_ap8.sh)
  shifts 980-sample blocks by up to three samples in fields two and three
  and replaces two subsequent fields with zero phase bytes. This models
  timing disturbance and signal loss in the input stream. All four queue
  configurations matched the scalar publications below, including the
  2 × 8 case with spinning disabled. All finished color-locked with zero
  ID errors. Only one batch qualified for SIMD on the noisy NTSC input.

| Input | Published | Color fields | Canvas hash |
|---|---:|---:|---:|
| Clean NTSC prefix | 9 | 9 | `8026048626034340874` |
| Noisy NTSC with jitter and loss | 6 | 3 | `5601936641749930694` |
| PAL with jitter and loss | 5 | 3 | `17784358021112224288` |

The full clean NTSC replay retained the N3-03 hash
`3181742927056550983` over 59 publications. The host concurrency test
accepted 500 snapshots with zero torn reads. Reproduce from the root:

```sh
bash sdr/test_n3_ap8.sh
bash mods/mods/sdr-view/test_host.sh
gcc -O2 -Wall -Wextra sdr/test_canvas_shm_race.c -o /tmp/n3-race && /tmp/n3-race
python3 -B -m unittest discover -s sdr -p 'test_n3*.py'
```

For a future paced RAM trace, run
`python3 sdr/n3_replay_summary.py --require-deadlines run.csv`.
The clean NTSC fixture must have 1,799 consecutive publications, source
intervals of 16,683 or 16,684 µs, 240 original color rows per field and
zero publications later than 16,683 µs after their source edge.
All four archived N3-03D/E traces fail this check, including the
59.943 fields/s run. Passing demonstrates decoder-to-RAM readiness only.
Verify viewer presentation intervals separately under sustained load.
Use the native 59.94 Hz NTSC and 50 Hz PAL field rates when counting
unique pictures.

## N3-05A to C · weak signal and deadline matrix

**Synthetic replay, 18 December 2026.** AArch64 under QEMU, using the
[fixture generator](../../sdr/test_fm_cvbs.c) and the N3-04 revision
`e132241` as the baseline. The dB values are generator inputs. They do
not represent measured receiver sensitivity. No device timing was collected.

### A · Vertical chroma filtering

The previous worker accepted only independent color rows. At 8 dB NTSC
one of 2,400 decoded rows qualified. The [NEON path](../../sdr/cvbs_neon.h)
now transposes four adjacent columns of Y/U/V and applies the two- or
four-line chroma filter in row order. The producer reserves ring slots,
and the consumer writes unaveraged chroma into them. Scalar color rows
that need history drain outstanding work first. Short lines, mono and
unplaced rows keep their existing fallbacks. SNR thresholds are unchanged.

| Input, 10 fields | SIMD rows / decoded | History writes | Published / in color | Canvas hash |
|---|---:|---:|---:|---:|
| NTSC 8 dB | 1,737 / 2,400 | 1,736 | 9 / 9 | `543059812903622424` |
| NTSC 12 dB | 2,399 / 2,400 | 2,398 | 9 / 9 | `16861585161393651807` |
| PAL 12 dB | 2,589 / 2,777 | 2,589 | 9 / 8 | `3481440449036045270` |

All four queues matched the scalar hashes and field IDs. The PAL reference
also produced one non-color field. More SIMD coverage alone does not
establish a speedup or improved reception.

### B · FM and synchronization

The [decoder](../../sdr/fm_cvbs_demod.c) widens signed IQ8 products to
32 bits before accumulating cross and dot products. The discriminator
and click filter still run in sample order. AP8 input already contains
phase differences and bypasses the IQ8 calculation. Its sync path widens
eight phase bytes, preserves the two recursive filters and checks seven
samples against the held threshold with a vector minimum. The eighth
sample refreshes the envelope separately. On the short 8 dB fixture,
1,949,619 of 2,562,560 samples passed this fast check.

The [stream test](../../sdr/test_n3_stream.c) hashes the complete decoder
state after each block, including short tails, signed extrema and inverted
FM. Scalar and NEON results matched for both discriminator settings.

### C · Local benchmark matrix

Run the following on the host with GCC, Clang, LLD and QEMU user mode.
Choose a fresh output directory. The build script performs file replay
only and records binary and input SHA-256 digests.

```sh
bash sdr/test_n3_ap8.sh
python3 -B -m unittest discover -s sdr -p 'test_n3*.py'
bash sdr/n3_matrix_build.sh /tmp/n3-05-bundle
```

All six uninstrumented builds (scalar, NEON, q24, q28, q34, q38) matched
on each 60-field NTSC input. The first digit gives the slot count and
the second gives rows per job. Each build published 59 color fields
with zero ID errors. Clean and noisy hashes were `3181742927056550983`
and `4923078315312721877` respectively.

For a later isolated native run, the [runner](../../sdr/n3_matrix_run.sh)
accepts `sh n3_matrix_run.sh paced` from the bundle root. It verifies
checksums and scalar image equivalence first. Three rotated rounds produce
36 local traces in a fresh `paced/` directory. Each replay buffers the
timestamps in RAM until it finishes. No USB polling is required. The
runner does not check device availability or stop other workloads.

Analyze the copied directory with
`python3 sdr/n3_matrix.py paced > matrix.csv`. The [report](../../sdr/n3_matrix.py)
compares field metadata to the first scalar run for each signal and gives
p50, p95, p99 and maximum edge-to-ready delay, maximum publication gap,
irregular source intervals, late fields and repaired rows. The strict
`--require-deadlines` option requires every trace to meet the clean
N3-04 criteria. Noise can disturb sync or require repairs even when a
build agrees with scalar. A missing or truncated run invalidates the matrix.

Reanalysis of the [earlier stock trace](n3-03de/replay-1.csv) gives
129,800 µs p99 and a 40,306 µs maximum publication gap at 59.943 fields/s.
This illustrates why average rate alone cannot demonstrate deadline
compliance. The new native matrix and viewer presentation remain unmeasured.

## N3-06A to C · image quality and fusion budget

**Offline experiment, 18 December 2026.** AArch64 replay under QEMU
checks equivalence. The static chart and packed IQ8 trials ran on a
Ryzen 5 5600X with GCC 16.2.1 at `-O3`. The deadline calculation uses
the earlier ZV300 build 29024 RAM logs. No new headset measurements.

### A · Mono and damaged rows

The [NEON decoder](../../sdr/cvbs_neon.h) interpolates four independent
luma columns at once. For a short row it searches the original fractional
grid for the last usable tap. Only complete groups use vector loads.
Once the upper clamp takes effect, mono can repeat the last pixel.
Color reuses the valid grid prefix and still advances the chroma filter
at every column. Rows below 64 samples retain the previous repair policy.

The [stream regression](../../sdr/test_n3_stream.c) sweeps 63 samples
through two beyond the full-row threshold for both standards with color
enabled and disabled. The [AP8 suite](../../sdr/test_n3_ap8.sh) also
compares complete `--verify-ap8-luma` publications. Scalar and parallel
builds agreed for clean NTSC (59 fields), noisy NTSC (9) and PAL (9).
Existing color, jitter, loss and recovery checks passed. Actual ARM
speed and the cost of the new loads remain open.

### B · Spatial filtering

The [host experiment](../../sdr/test_n3_quality.h) compares five paths
on the same synthetic color bars, ramp, checkerboard and OSD. For each
standard and noise level it scores eight static fields after warm-up.
The protected 1:2:1 filter bypasses at estimated SNR ≥20 dB and limits
the maximum per-channel neighbor difference to 24 at 15–20 dB or 48
below 15 dB. If either neighbor exceeds the limit, the center stays
unchanged. No temporal blending or future field is required.

| Generator input | Luma PSNR before → after, dB | Chroma error before → after | Field-to-field chroma change before → after |
|---|---:|---:|---:|
| NTSC 12 dB | 21.011 → 21.183 | 0.14679 → 0.14555 | 0.08748 → 0.08318 |
| NTSC 8 dB | 17.789 → 17.997 | 0.31617 → 0.31478 | 0.17359 → 0.17028 |
| PAL 12 dB | 21.138 → 21.267 | 0.27514 → 0.27393 | 0.13930 → 0.13691 |
| PAL 8 dB | 18.102 → 18.297 | 0.39026 → 0.38889 | 0.21359 → 0.21081 |

[Per-field scores](n3-06/quality.csv) use the existing inner-crop luma
PSNR and mean absolute U plus V error on the color bars. Drift compares
consecutive decoded color bars. Edge MAE measures the change in signed
horizontal luma gradient where the decoded input gradient exceeded 48
levels. It measures preservation of existing strong transitions, including
noise spikes. It cannot establish fidelity to fine detail or vertical
edges. Protected filtering had zero error there and bypassed both 25 dB
fixtures. The adaptive one-sided gate gained more PSNR at 8 dB but
changed these edges by 5.45 levels on NTSC and 5.04 on PAL. Keep the
protected candidate in the host bench until motion, latency and device
cost are measured.

### C · How much room is available for four inputs?

**No positive deadline margin is demonstrated by the archived runs.**
At 15.36 MS/s one NTSC field spans 256,256 samples. The processing target
is 16,683 µs. A packed IQ8×4 stream requires 122.88 MB/s of input reads
before intermediate traffic, versus 15.36 MB/s for precomputed AP8 phase.
Adding two eligible lanes to an already packed four-lane capture does
not double its input rate. In a separate pipelined front end, each
3,840-sample block arrives every 250 µs. The consumer must sustain that
rate and still meet the end-to-end publication deadline.

| Archived run | Median slack | p99 slack | Worst slack | Late now | Late with 500 µs extra |
|---|---:|---:|---:|---:|---:|
| replay-1 | +8.132 ms | −113.117 ms | −138.343 ms | 736 | 748 |
| replay-3 | −16.918 ms | −143.139 ms | −168.568 ms | 1,142 | 1,152 |

Each row covers 1,799 fields. Slack subtracts the indicated latency
percentile from the deadline. The extra delay is a sensitivity test on
each publication independently, with no accumulated backlog. Actual
processing might overlap or contend for resources. The old profiled worker
median of 1,030,206 µs per 60 source periods also exceeded the 1,001,000 µs
input duration by about 487 µs per period. Neither result predicts the
current decoder's timing. Viewer submission is excluded.

The [packed host model](../../sdr/test_n3_fusion.h) uses identical
IQ8×4 input for both eligibility masks. It checks power and clipping,
evaluates each unordered correlation once (six instead of twelve for
four eligible lanes), and sums the selected differential phase terms.
Each trial must reproduce every phase byte from the existing reference
before its timing is accepted. [Five timed runs](n3-06/fusion.csv)
follow one warm-up per case. CPU time is normalized to 256,256 samples
from the four-field synthetic fixture. The front end includes the
reference atan2 quantizer. Total includes scalar CVBS decoding and
excludes synthesis, validation, display and optional postprocessing.

| Synthetic case | Front end 2 → 4, host ms | Total 2 → 4, host ms | Luma gain | Chroma error 2 → 4 |
|---|---:|---:|---:|---:|
| Balanced | 6.12 → 8.50 | 9.10 → 11.27 | +0.39 dB | 0.1414 → 0.1396 |
| Faded primary | 6.08 → 6.22 | 8.87 → 8.68 | +0.64 dB | 0.1375 → 0.1413 |
| Clipped primary | 6.84 → 7.69 | 10.22 → 10.78 | +0.64 dB | 0.1375 → 0.1413 |
| Delayed lane | 6.32 → 6.98 | 9.46 → 9.69 | +0.91 dB | 0.1773 → 0.1404 |
| Two silent | 5.80 → 5.91 | 8.28 → 8.44 | 0.00 dB | 0.1414 → 0.1414 |

Treat small CPU-time differences as inconclusive. The balanced front
end took about 39% more host CPU time in the first run. A
[repeat](n3-06/fusion-repeat.csv) gave 6.73 → 7.94 ms (+18%) for the
same balanced case with identical image scores. Do not subtract these host times
from an N3 budget. The delayed case gives the clearest reason to test
four inputs. Fading and clipping show a color trade-off. The earlier
[archived captures](n3-03-matched.csv) had two silent lanes under the
tested layout. Four independent live inputs on the current setup remain
unverified. Keep the matched pair as a control and require per-lane
evidence before enabling four-input processing.

### Offline reproduction

```sh
bash sdr/test_n3_ap8.sh
out=$(mktemp -d)
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST sdr/fm_cvbs_demod.c sdr/rx_diversity.c \
    sdr/test_fm_cvbs.c -lm -o "$out/gen"
"$out/gen" --n3-quality > "$out/quality.csv"
"$out/gen" --n3-fusion-cost > "$out/fusion.csv"
N3_BENCH_RESULTS="$out" python3 -B sdr/test_n3_budget.py
python3 -B sdr/n3_budget.py quality "$out/quality.csv"
python3 -B sdr/n3_budget.py fusion "$out/fusion.csv"
python3 -B sdr/n3_budget.py margins findings/sdr/n3-03de/replay-*.csv
```

## N3-07A to D · protected spatial processing and IQ8×4 replay

**Offline data, 18–19 December 2026.** Measurements below are from an
Orange Pi 5 running synthetic files in RAM. The N3 was not accessed.
These are decoder publication times. No tuner, USB transfer, viewer,
panel, flight footage or independent antenna feeds participated.

### A and B · Protected profile and moving chart

`ODJI_CVBS_FILTER=protected` is an opt-in daemon build setting.
The default stays `raw`. Combine with `ODJI_CVBS_MODE=parallel` for
the NEON worker. The [filter](../../sdr/cvbs_filter.h) runs after decode
and before publication. It reuses vertically duplicated output rows,
preserves center alpha and never feeds the filtered pixels back into
the decoder. The HUD is excluded. No additional field is buffered.

The [motion generator](../../sdr/test_n3_motion.h) pans a synthetic
scene by 7 then 43 pixels per field, including wires, branches, an
expanding gate and fixed OSD. [54 observations](n3-07/motion.csv)
cover nine completed fields per case. Whole-crop PSNR compares against
the source field without motion compensation. Interlacing and sync
displacement affect absolute scores. Compare profiles on identical input.

| Generator SNR | NTSC mean PSNR, raw → protected | PAL mean PSNR, raw → protected |
|---|---:|---:|
| 25 dB | 22.828 → 22.828 | 22.036 → 22.036 |
| 12 dB | 21.860 → 22.113 | 21.428 → 21.606 |
| 8 dB | 18.055 → 18.316 | 18.850 → 19.112 |

All 36 weak fields improved on this chart. The strong-transition metric
defined in N3-06 stayed zero. It cannot certify visibility of thin or
low-contrast real objects. The PAL regression exposed a difference in
alpha handling on unfilled rows. Both code paths now preserve alpha.
AArch64 emulation matched the scalar protected output over all motion
publications. Native timing below predates that small correction. The
final build rechecked under QEMU matched the original native protected
hashes on clean and noisy NTSC (3181742927056550983 and 5023148633037705932).

### C · Differential fusion cost

[Packed correlation](../../sdr/fusion_iq8.h) computes power, clipping and
all eligible pair statistics in a single NEON pass on AArch64. Each
interleaved I/Q pair must stay together when deinterleaving. The first
byte-wise attempt failed reference comparison and was discarded.
[Phase conversion](../../sdr/fusion_phase.h) uses four timestamps per
vector, a slope bin and one Q46 boundary comparison. Its bounds are
specific to signed IQ8 and at most four lanes. The [boundary test](../../sdr/test_n3_angles.c)
checks both sides of each rounding threshold against atan2. The
[ARM test](../../sdr/test_n3_arm.c) covers masks, clipped samples,
block tails, filter gates and alpha.

The table reports median CPU time per 256,256 samples for the balanced
four-lane front end alone. Each file has five timed repetitions after a
warm-up for each lane count and scenario. GCC 14.2.0, -O3, one allowed CPU.
The two builds reproduced the original phase bytes and image scores for
all five scenarios, including two silent inputs.

| OPi5 CPU | Original selection + atan2 | NEON selection + integer phase | Reduction |
|---|---:|---:|---:|
| 4 | [16.454 ms](n3-07/4-cost.csv) | [3.426 ms](n3-07/4-simd.csv) | 79.2% |
| 2 | [50.720 ms](n3-07/2-cost.csv) | [9.102 ms](n3-07/2-simd.csv) | 82.1% |

### D · Paced producer and pixel worker

The offline-only `ODJI_FUSION_REPLAY` build adds `--pace-pair` and
`--pace-quad`. One second of AP8 is expanded before timing into four
phase-offset IQ8 lanes with small deterministic perturbations. All lanes
share source noise. This intentionally forces full fusion work and checks
the eligibility mask on every block. It cannot measure diversity gain.
Input is delivered in four-block slices of 15,360 samples. The producer
performs selection, demodulation, sync and publication. The FIFO worker
processes eligible color rows. The comparison AP8 path uses 16,384 samples.
The OS scheduled these threads within the allowed CPU pair at nice +15.

One 30.03 s run per combination, 1,799 consecutive color publications
each. A deadline is missed above 16,683 µs from the detected source edge.
The p99 and maximum refer to publication delay. Strict passes also require
the expected source intervals and 240 original rows per field.

| Input and profile | CPUs | Fields/s | Late | p99 ms | Maximum ms | Strict |
|---|---|---:|---:|---:|---:|---|
| [Clean AP8 protected](n3-07/clean.csv) | 4–5 | 59.941 | 0 | 1.761 | 3.297 | Pass |
| [Clean pair protected](n3-07/pair.csv) | 4–5 | 59.940 | 5 | 8.033 | 22.421 | Fail |
| [Clean quad protected](n3-07/quad.csv) | 4–5 | 59.940 | 0 | 1.465 | 2.936 | Pass |
| [Clean quad protected](n3-07/quad-little.csv) | 2–3 | 55.355 | 1,789 | 2,466.467 | 2,488.843 | Fail |
| [Noisy AP8 raw](n3-07/raw.csv) | 4–5 | 59.941 | 0 | 1.771 | 3.140 | Fail |
| [Noisy AP8 protected](n3-07/protected.csv) | 4–5 | 59.941 | 0 | 2.396 | 3.699 | Fail |
| [Noisy quad protected](n3-07/quad-noisy.csv) | 4–5 | 59.940 | 22 | 26.707 | 64.419 | Fail |

The noisy runs required row repair. The paired run had a long tail, so
these isolated samples cannot rank pair versus quad. CPUs 2–3 accumulated
a backlog even on the clean quad fixture. For the N3, evaluate a separate
front-end processor only if independent synchronized inputs, sustained
250 µs block throughput and low-overhead phase transfer are demonstrated.
The current comparison does not establish that N3 can spare another core,
or that its radio processor supports this workload. Keep live selection
unchanged pending hardware and display measurements.

### Reproduction

Run `bash sdr/test_n3_ap8.sh` and `python3 -B sdr/test_n3_pipeline.py`.
Use the N3-06 host generator with `--n3-motion`, `--n3-fusion-cost` and
`--n3-fusion-fast`. For native pacing, add `-DODJI_CVBS_PROTECTED
-DODJI_FUSION_REPLAY` to the parallel build flags in the AP8 suite.
Use the N3-05 clean and noisy fixtures. [Original file digests](n3-07/pi-files)
identify the measured pre-correction binaries and inputs. Example on an
isolated AArch64 host after staging files locally:

```sh
nice -n 15 taskset -c 4,5 ./pipeline --pace-quad <clean.s8 >quad.csv
python3 sdr/n3_replay_summary.py --require-deadlines quad.csv
```
