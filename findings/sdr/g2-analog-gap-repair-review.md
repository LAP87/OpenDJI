# G2 analog: review of the short-deletion repair and the latency figures

[SDR and analog video](README.md) · [G2 bench record](g2-pigeon-analog-rx-and-display.md) · [G2 analog guide](../../docs/guides/g2-analog.md)

**Date:** 2026-12-29.
**Reviewed:** `fix/g2-analog-quickfixes` at `f151bb9` ("cut VIDEO0 latency and
repair bounded short-field gaps") against its parent `e2b380b`.
**Device the reviewed work targets:** DJI Goggles 2 (`e3t_zv900`, build
19109), Pigeon SDR die, ESP32-C5 bench VTX on R1 5658 MHz.
**Question:** does the reviewed code hold a locked 59.94 fields/s picture, and
what do its latency figures say about a sub-25 ms glass-to-glass target?

## Summary

- In a four-minute replay of the live deletion pattern `f151bb9` shows
  59.63 of 59.94 fields/s, up from 52.9 for `e2b380b`. 21 of those fields
  are drawn two or more rows from their place, 17 of them by 23 or 31 rows,
  and 286 are one row off. The criterion that passed the live runs
  (`anomalies=0`) counts neither.
- With the changes on `perf/g2-analog-60fps-latency` the same replay shows
  59.92 of 59.94 fields/s (14,397 of 14,403) and none out of place. A
  single deletion keeps every field in place at all tested positions for
  2.0 ms and at 99.7 % for 1.5 ms, and is never shown displaced.
- The repair depends on the camera's line rate. It stayed engaged from -1200
  to +425 ppm around nominal NTSC and stands down by itself outside that.
- No figure in the reviewed record is a display latency. The repository's
  model, fed the live `age_us`, puts the full-frame page-flip path at 33 to
  38 ms mean from antenna to photon.
- Nothing on this page has run on hardware.

## Method and limits

No Goggles 2 was attached to the review machine. **Nothing on this page is a
LIVE result.** LIVE figures quoted from the reviewed branch are marked as
such and come from the [bench record](g2-pigeon-analog-rx-and-display.md#2026-12-29-follow-up-legacy-video0-queue-fix-and-bounded-mid-field-gap-repair).

| Label | What it means here |
|---|---|
| **REPLAY** | A synthetic FM-CVBS stream fed to the unmodified demodulator sources of each commit on a Linux host (gcc 13.3 `-O3`), and to the daemon's NEON pixel path built for AArch64 (NDK r27c) under `qemu-aarch64` |
| **STATIC** | Reading the code |
| **HOST MODEL** | `tools/pigeon/g2_latency_sim.py` with inputs stated in the text |

The synthetic source is [`sdr/test_gap_sweep.c`](../../sdr/test_gap_sweep.c).
It models RS-170A vertical intervals (equalising and broad pulses at
half-line rate, half-line field offset), FM at 15.36 MSPS in the sender's
phase-I8 format and white noise on I/Q. Every picture row carries a barcode
of its row and field number, so a field is scored by where each row was
drawn, not by picture statistics. It does not model the Pigeon front end,
its AGC states, multipath, a real camera's sync shapes or real picture
content. Four source models are used: `ntsc-i` (interlaced, 262.5-line
fields), `ntsc-p` (262-line fields with the full vertical interval),
`ntsc-simple` (the geometry of `test_fm_cvbs.c`) and `pal-i`.

One run deletes a single stretch of samples at one position of a field and
is classed by the worst thing the display would have been given:

| Class | Meaning |
|---|---|
| `ok` | Every source field published, every row in place |
| `shift1` | A published field with three or more rows one row off |
| `smear` | A published field with four or more undecodable rows |
| `drop1`, `drop>=2` | One, or two and more, source fields not published; nothing wrong shown |
| `displaced` | A published field with three or more rows two or more rows off |

"Published" follows the daemon's `demod_should_publish` with `goodhold off`.

## Findings on `f151bb9`

| # | Finding | Evidence |
|---|---|---|
| 1 | Fields are published with rows at the wrong height on an interlaced source | REPLAY |
| 2 | The pass criterion of the live runs cannot see finding 1 | STATIC |
| 3 | The repair runs by default in the demodulator shared with the G3/N3 daemons; `test_fm_cvbs --n3-sync` fails | REPLAY |
| 4 | The repair's NTSC phase windows also act on PAL | REPLAY |
| 5 | A sync-level pulse in the picture costs more fields than before | REPLAY |
| 6 | `--pq sharp` with the default `goodhold on` publishes nothing in the full-frame path | STATIC |
| 7 | The strip publisher does not apply the field gates | STATIC |
| 8 | Launcher and suite defaults differ from the configuration of the 60 fields/s runs | STATIC |
| 9 | `g2-video0-off` pauses for 50 ms in every 200 ms | STATIC |
| 10 | The 2.0 ms repair stops working for cameras above about +550 ppm line rate, and displaced fields appear at every line rate tested | REPLAY |
| 11 | `age_us` is not a display latency; the page-flip path does not reach 25 ms | STATIC + HOST MODEL |

### 1. Displaced fields (REPLAY)

One deletion at every quarter line of an interlaced NTSC frame (2100
positions), repair on:

| Build | Noise | Deletion | `ok` | `shift1` | `drop1` | `drop>=2` | `displaced` | Worst |
|---|---|---|---|---|---|---|---|---|
| `f151bb9` | 28 dB | 2.0 ms | 1813 (86.3 %) | 72 | 106 | 2 | **107 (5.1 %)** | 218 rows |
| `f151bb9` | 28 dB | 1.5 ms | 1870 (89.0 %) | 75 | 44 | 15 | **96 (4.6 %)** | 24 rows |
| `f151bb9` | 14 dB | 2.0 ms | 0 | 1836 | 102 | 2 | **160 (7.6 %)** | 218 rows |
| `f151bb9` | 14 dB | 1.5 ms | 0 | 1787 | 40 | 17 | **256 (12.2 %)** | 24 rows |
| `f151bb9`, +116 ppm | 28 dB | 2.0 ms | 1888 (89.9 %) | 74 | 107 | 2 | **29 (1.4 %)** | 217 rows |
| `f151bb9`, +116 ppm | 28 dB | 1.5 ms | 1936 (92.2 %) | 74 | 42 | 19 | **29 (1.4 %)** | 23 rows |
| `e2b380b` | 28 dB | 2.0 ms | 0 | 0 | 1858 | 232 | 10 (0.5 %) | 3 rows |
| `e2b380b` | 28 dB | 1.5 ms | 0 | 0 | 1428 | 637 | 35 (1.7 %) | 4 rows |

+116 ppm is the line rate of the bench source (976.10 samples per line; see
[Line rate](#line-rate)).

The 107 displaced positions of the first row fall into two groups.

- **26 positions, every row 32 lines off** (24 for 1.5 ms). The deletion
  starts 3.25 to 9.5 lines after a field start, inside the vertical
  interval, where no H edge shows it. At the next V-sync the late repair of
  `f151bb9` takes the missing lines to be at the bottom of the field and
  pads the line count (`d->cur_line += miss_lines`), so a field drawn 32
  lines off passes as complete. `e2b380b` does not publish that field. This
  late path is the part that the bench record lists as built and tested
  offline only. The group is still there at +116 ppm, 31 and 23 lines off.
- **80 positions, 2 or 3 rows off.** The deletion starts in the last 30
  lines of a field and takes the V-sync with it. One more position in this
  range is 218 rows off.

The `shift1` column of `f151bb9` is not caused by the repair. A clean
interlaced stream shows the same one-row shift in `e2b380b` and `f151bb9`
alike (see [Clean stream](#clean-stream)).

The authors' sweep (522/524 and 521/524 positions) used the non-interlaced
geometry of `test_fm_cvbs.c`. On that source this tool scores `f151bb9` at
496/524 and 506/524 with no displaced field. The displaced fields need the
half-line structure of an interlaced source.

### 2. The pass criterion (STATIC)

`g2_canvas_mon` counted an anomaly when the mean luma fell below 118, the
dark share exceeded 10 % or a black band of 8 or more rows appeared at the
top or bottom, and `g2_live_suite.py gate` passed on `anomalies == 0`. A
field drawn 32 lines off, with the hole filled from the previous field,
meets all three. The LIVE result "599 frames in 9.995 s, 0 anomalies"
therefore shows the publication rate, not that the fields were in place.

### 3. Shared demodulator (REPLAY)

`fm_cvbs_demod.c` is built into the G3 and N3 daemons as well. `f151bb9`
enables the repair by default there. `test_fm_cvbs --n3-sync` fails on
`f151bb9` (`FAIL N3 sync line 1196: d.hsync_count == clean.hsync_count`,
twice; gcc 13.3 `-O3` on x86-64, the build script's own command line) and
passes on `e2b380b`. `sdr/build.sh` runs that test under `set -e` after the
`s2_*` binaries and before the G2 ones (`pigeon_rta7_hook.bin`,
`pigeon_iq_tx`, `pigeon_sdr_daemon`, `g2_canvas_mon`): the script stopped
there with exit status 1. Whether it does so with the authors' compiler is
not known. The test injects 20 N3 command gaps and expects the H-sync count
of the clean stream. With the repair's initial state changed to off in
`fm_cvbs_init`, the same `f151bb9` test passes, so the repair is what
changes the N3 result.

The CI workflow runs the test too, but only for pull requests and pushes to
`main`. On 2026-12-29 the branch had no pull request and no workflow run
(`gh pr list --head`, `gh run list --branch`), so CI has not seen the
commit.

### 4. PAL (REPLAY)

The two phase windows are the NTSC residues of the deletions. On `pal-i`,
1250 positions, 2.0 ms: `f151bb9` 18 `ok`, **1103 `displaced` (88.2 %)**,
worst 351 rows; `e2b380b` 1131 `drop1`, 118 `drop>=2`, 1 `displaced` (2
rows).

### 5. Sync-level pulses (REPLAY)

One 72-sample sync-level pulse on N consecutive lines, at 43 line phases;
fields lost over the 43 runs:

| Lines | `e2b380b` | `f151bb9` | This branch |
|---|---|---|---|
| 1 | 10 | 18 | 2 |
| 2 | 10 | 20 | 3 |
| 3 | 10 | 23 | 3 |
| 8 | 13 | 22 | 13 |

With the real sync pulse between two such pulses removed as well, which is
the one case in which the edges look like a deletion:

| Lines | `e2b380b` | `f151bb9` | This branch |
|---|---|---|---|
| 2 | 10 | 20 | 18 |
| 3 | 10 | 23 | 18 |
| 8 | 15 | 22 | 20 |
| 20 | 20 | 30 | 26 |

In that case this branch loses more fields than `e2b380b`: the two edges
are taken for a deletion, the field interval disowns it and the field is
withheld. In the 20-line case every build published one displaced field.

### 6. to 9. Operating traps (STATIC)

- **`--pq sharp` with `goodhold on`.** The quality gate needs `pq_snr_db`
  at or above 22. Sharp mode does not run the noise meter, so the value
  stays 0, and the 3 s timeout only runs after a first publication: the
  full-frame path publishes nothing. The 60 fields/s runs set `goodhold off`
  by hand. The launcher has no goodhold option, and `g2_live_suite.py
  --restart-daemon` started the daemon with `--pq auto` and `goodhold on`.
- **Strips.** `strip_pub_field_final` publishes on `hsync_locked` and the
  row count alone; the geometry gate and the ambiguous-field mark do not
  apply.
- **Launcher defaults.** `FREQ_MHZ=5804`, `ROUTE="sdr-view"`, no `--pq`.
- **`g2-video0-off`.** The flag is sampled every 200 ms; the worker sleeps
  50 ms on it and pushes for the remaining 150 ms.
- **Idle reset.** `raw_futex_wait()` has no timeout, so the 4 ms idle reset
  of the demodulator thread runs only if a wake-up finds the ring still
  empty. A stream outage reaches the demodulator as one long deletion. Left
  unchanged.

## Changes on this branch

All on `perf/g2-analog-60fps-latency`.

| Area | Change |
|---|---|
| Repair default | Off in the demodulator (`ODJI_GAP_REPAIR_DEFAULT`); `pigeon_sdr_daemon` turns it on. NTSC only. With the switch off the output is bit-identical to `e2b380b` |
| Confirmation | A deletion needs two consecutive H edges at the same phase with no on-grid edge between them. Rows drawn while that is pending are provisional and are undone |
| Second witness | At the field end the field interval must be short by the same class, within half a line. Otherwise the field is marked ambiguous and not published |
| Late V-sync deficit path | Refused unless the flywheel still stands on the pre-deletion grid for the parity of the field that starts, the deficit lies inside the class window, and no on-grid edge committed provisional rows in the last 14 lines. A refusal withholds the current and the next field |
| Fuse | Three unplaced or disowned deletions within 50 fields suspend the repair for 600 fields |
| Line-length guard | The repair stands down while either phase window has less than 4 samples of room at the measured line length |
| Field-length check | A field in which no deletion was placed is published only if its line count is within one line of the clean count for its parity. A count that the next field of the same parity repeats becomes the new reference |
| Interlace | An H edge that follows a flywheel wrap by less than a quarter line no longer advances the line count a second time (the one-row shift of clean interlaced fields), while the repair is on |
| Publication | Ambiguous fields are rejected by the daemon gate and by the strip publisher; sharp mode passes the quality gate |
| Telemetry | `analog.status` keys for line length, window room, measured deletion size, repair counters and field line counts; `bk=` in the sender log; `gate_us`, `vper`, `since_vs`, `est_latch_us`, `skip` in the mod log |
| Monitor | `g2_canvas_mon` checks row placement against a running reference of a static scene; `g2_live_suite.py gate` fails on a displaced frame and says when the scene did not allow the check |
| Display mod | `g2-video0-off` holds; the panel period follows a mode change |
| Tests | `test_gap_sweep.c`, `test_g2_canvas_disp.c`, both repair defaults in `test_fm_cvbs`, sweep and stream gates in `sdr/build.sh` and CI |

## Results on this branch

### Single deletion (REPLAY)

Repair on. `ok` / positions; every other position is `drop>=2` (a deletion
the repair declined: two fields withheld), none `displaced`, `shift1` or
`smear`.

| Source | Noise | 2.0 ms | 1.5 ms |
|---|---|---|---|
| `ntsc-i`, step 1/8 line | 28 dB | 4200 / 4200 | 4194 / 4200 |
| `ntsc-i` +116 ppm, step 1/8 line | 28 dB | 4200 / 4200 | 4194 / 4200 |
| `ntsc-i` | 20, 14, 10 dB | 2100 / 2100 each | 2094 / 2100 each |
| `ntsc-p` | 28, 14 dB | 1048 / 1048 each | 1045 / 1048 each |
| `ntsc-simple` | 28, 14 dB | 1048 / 1048 each | 1045 / 1048 each |
| `pal-i` | 28 dB | as `e2b380b` | as `e2b380b` |

The daemon's NEON pixel path with its worker thread, under `qemu-aarch64`,
gives the same counts as the scalar path at the positions it was run on:
1050 / 1050 and 1044 / 1050 at every half line, 525 / 525 and 522 / 525 at
+116 ppm and 14 dB, none displaced, also for deletions of 30,740 and 22,980
samples. Host throughput of the scalar demodulator is unchanged (130 to 132
Msamples/s for `e2b380b`, `f151bb9` and this branch, gcc 13.3 `-O3`); the
load on the goggles was not measured.

### Live pattern (REPLAY)

20 s of interlaced NTSC at +116 ppm (1203 source fields in 20.08 s) with a
deletion every 164 ms, every fourth one 1.5 ms and the others 2.0 ms (121
deletions). This is the cadence the bench record reports, not a recording
of it.

| Build | Shown | Per second | Not shown | Two or more rows off | One row off |
|---|---|---|---|---|---|
| `e2b380b` | 1062 | 52.88 | 141 | 0 | 22 |
| `f151bb9`, 28 dB | 1193 | 59.41 | 10 | **2** | **26** |
| `f151bb9`, 14 dB | 1193 | 59.41 | 10 | **6** | **113** |
| This branch, 28 dB and 14 dB | 1201 | 59.81 | 2 | 0 | 0 |
| This branch, repair off | 1062 | 52.88 | 141 | 0 | 22 |

The `e2b380b` row matches the LIVE 51 to 54 fps before the repair. The
`f151bb9` row lies between the LIVE 58.0 fps of the last deployed build
(modded display active) and the 59.93 fps of the best daemon-only run. Both
support the deletion model; neither shows that the sizes are exact.

Four minutes of the same pattern (14,403 source fields in 240.28 s, 59.94
per second, 1449 deletions):

| Build | Shown | Per second | Not shown | Two or more rows off | One row off |
|---|---|---|---|---|---|
| `f151bb9`, 28 dB | 14,328 | 59.63 | 75 | **21** | **286** |
| This branch, 28 dB | 14,397 | 59.92 | 6 | 0 | 0 |
| This branch, 14 dB | 14,397 | 59.92 | 6 | 0 | 0 |

`f151bb9` shows a field two or more rows off about every 11 s (12 of the 21
by 31 rows, 5 by 23 rows, 4 by 2 rows) and more than one field per second
one row off. On this branch no deletion of the four minutes was left
unverified and the fuse did not trip (`unverified=0`, `fuse=0`,
`gap_len_held=0`).

### Clean stream

603 interlaced fields without deletions; published fields with a one-row
shift (REPLAY):

| Noise | `e2b380b` | `f151bb9` | This branch, repair on |
|---|---|---|---|
| 28 dB | 17 | 17 | 0 |
| 20 dB | 60 | 60 | 0 |
| 14 dB | 68 | 68 | 0 |
| 10 dB | 76 | 76 | 0 |

No build reported a deletion on a clean stream, and this branch published
all 603 fields at every noise level down to 6 dB. At 6 dB `e2b380b`
published 281 fields one row off and 19 two or more rows off, this branch
none; at that level the scoring barcode fails on four or more rows of most
fields, so the 6 dB counts are a lower bound.

### Line rate

A deletion is a fixed number of samples and the phase windows are fractions
of a line, so the camera's line rate decides where the H edges land after a
deletion. At 15.36 MSPS the 2.0 ms window holds for a line of 975.64 to
978.13 samples and the 1.5 ms window for 973.92 to 977.64. The bench source
measured 976.10 (V-sync interval 256,225 samples over 262.5 lines, LIVE,
from the bench record): 14 samples of room above a 30,720-sample deletion.
For a 60.00 Hz camera (+1000 ppm) 2.0 ms is exactly 31.5 lines and the
shifted H edges coincide with the equalising pulses.

`f151bb9` has the same windows and no guard (REPLAY, live pattern, 20 s,
28 dB, 1203 source fields):

| Line rate | Shown | Two or more rows off | One row off |
|---|---|---|---|
| -1300 ppm | 1196 | 7 | 7 |
| -600 ppm | 1195 | 6 | 261 |
| 0 ppm | 1196 | 6 | 33 |
| +116 ppm | 1193 | 2 | 26 |
| +425 ppm | 1195 | 4 | 13 |
| +600 ppm | 1096 | 2 | 9 |
| +1000 ppm | 1093 | 2 | 24 |

At +600 ppm its 2.0 ms repair places 7 of 1050 single deletions (one at
every half line), against 934 at +525 ppm, and 7 more of the shown fields
are smeared at +600 and at +1000 ppm.

On this branch, before the guard, the 2.0 ms repair held to +525 ppm
(1042 / 1050 `ok`) and collapsed at +550 ppm (421 / 1050 `ok`, 598
`drop>=2`, where `e2b380b` loses one field at most positions). With the
guard (REPLAY, live pattern, 20 s, 28 dB):

| Line rate | Room 2.0 / 1.5 ms | Repair | Shown of 1203 | Two or more rows off | One row off |
|---|---|---|---|---|---|
| -1300 ppm | 20 / 3 | stood down | 1060 | 0 | 8 |
| -1200 ppm | 23 / 5 | engaged | 1203 | 0 | 0 |
| -600 ppm | 36 / 19 | engaged | 1203 | 0 | 0 |
| 0 ppm | 18 / 33 | engaged | 1203 | 0 | 0 |
| +116 ppm | 14 / 36 | engaged | 1201 | 0 | 0 |
| +300 ppm | 8 / 40 | engaged | 1201 | 0 | 0 |
| +425 ppm | 4 / 43 | engaged | 1203 | 0 | 0 |
| +450 ppm | 4 / 43 | stood down | 1055 | 0 | 3 |
| +600 ppm | -1 / 40 | stood down | 1038 | 0 | 14 |
| +1000 ppm | -13 / 31 | stood down | 1025 | 0 | 15 |
| -1300 ppm, `e2b380b` | | | 1062 | 2 | 11 |
| +600 ppm, `e2b380b` | | | 1041 | 3 | 14 |
| +1000 ppm, `e2b380b` | | | 1027 | 2 | 30 |

A single deletion at every half line (1050 positions) inside that range,
`ok` for 2.0 ms / 1.5 ms: 1050 / 1038 at -1200 ppm, 1050 / 1043 at
-600 ppm, 1040 / 1044 at +300 ppm and 1039 / 1044 at +425 ppm; the other
positions lose one or two fields and none is displaced.

The room is a whole number of samples and follows the measured field
interval; at +450 ppm it moved between 3 and 4, and the repair stands down
below 4 and resumes at 6. Stood down, a deletion costs one field as in
`e2b380b`. The field-length check still withholds the fields that `e2b380b`
shows two or more rows off; one-row shifts of the pre-repair path remain.

### Deletion size

The windows also bound the deletion itself. At the nominal line rate the
2.0 ms window reaches from 60 samples below 30,720 to 18 above, and the
1.5 ms window from 33 below 23,040 to 54 above. One deletion at every half
line (1050 positions), 28 dB:

| Deletion (samples) | `e2b380b`: `displaced` | This branch: `ok` | Not shown | `shift1` | `displaced` |
|---|---|---|---|---|---|
| 30,660 | 5 | 1039 | 11 | 0 | 0 |
| 30,700 | 5 | 1047 | 3 | 0 | 0 |
| 30,735 | 2 | 1044 | 6 | 0 | 0 |
| 30,740 | 30 | 5 | 1045 | 0 | 0 |
| 30,800 | 34 | 3 | 1047 | 0 | 0 |
| 22,980 | 6 | 70 | 980 | 0 | 0 |
| 23,000 | 6 | 53 | 997 | 0 | 0 |
| 23,080 | 2 | 1044 | 6 | 0 | 0 |
| 23,140 | 2 | 3 | 1047 | 0 | 0 |
| 7,680 (0.5 ms) | 9 | 0 | 1050 | 0 | 0 |
| 15,360 (1.0 ms) | 10 | 0 | 1050 | 0 | 0 |
| 38,400 (2.5 ms) | 3 | 0 | 1049 | 0 | 1 |
| 2,928 (three lines) | 1021 | 0 | 1049 | 0 | 1 |
| 1,952 (two lines) | 1023 | 0 | 1046 | 3 | 1 |
| 976 (one line) | 12 | 24 | 0 | 1016 | 10 |

A deletion outside its window is not repaired: the field it hits is
withheld, as in `e2b380b`. The 30 to 34 displaced positions of `e2b380b` at
30,740 and 30,800 are the field after the deletion, published with 266
lines and every row four lines off; the field-length check withholds it,
and likewise the fields that a deletion of two or three whole lines leaves
two or three rows off. A one-line deletion stays invisible to both builds:
the rest of the field is shown one row off.

### Two deletions (REPLAY)

A second deletion 3 to 262 lines after the first, nine combinations of
2.0 ms, 1.5 ms and 3.0 ms, 1050 positions each: no field displaced in any
of them. Two deletions inside one field are mostly declined (2 % to 77 %
`ok`, the rest not shown); a field apart, 1050 / 1050 `ok`.

## Latency

The reviewed log line reads "queue fix cuts latency to ~7–9 ms". `age_us` is
the time from the daemon's field-ready stamp to the `VIDEO0` push (LIVE:
average 7.4 to 8.9 ms, maximum 15 to 23 ms). It leaves out everything before
the field was complete and everything after the push.

| Stage | Time | Source |
|---|---|---|
| Capture half, hook copy, sender copy and phase table, 2-half USB batch, URB, demodulator chunk | 4 to 7 ms without backlog | STATIC estimate |
| Queued stream | 0 to about 250 ms, not measured: hook ring up to 150 ms before the sender skips, sender ring 12 ms, URBs 24 ms, phase ring 68 ms, with `ovr=0` throughout | STATIC |
| Field assembly | Top row waits 15.4 ms for the field to end, bottom row 0.2 ms | STATIC |
| Ready to push (`age_us`) | 7.4 to 8.9 ms average | LIVE (reviewed branch) |
| Push to frame update | 1 to 17.7 ms, a slow sawtooth rather than a per-frame random value | STATIC |
| Scan-out | Up to 9.7 ms for the bottom row at the 100 Hz row time; not measured in the 16.685 ms mode | STATIC |

The repository's model with the LIVE `age_us` in place of its 4 ms default
(`g2_latency_sim.py --panel-period-us 16685 --pipeline-us P --full-scale-us A`,
HOST MODEL, camera and VTX excluded):

| `P` / `A` (µs) | Full frame: best / mean / worst | Strips-8: best / mean / worst |
|---|---|---|
| 2500 / 4000 (defaults) | 17.5 / 28.5 / 39.5 ms | 5.7 / 18.4 / 31.1 ms |
| 4000 / 7400 | 22.5 / 33.5 / 44.5 ms | 7.4 / 20.3 / 33.1 ms |
| 7000 / 8900 | 27.0 / 38.0 / 48.9 ms | 10.7 / 23.5 / 36.4 ms |

- **The full-frame page-flip path does not reach 25 ms.** It waits for a
  whole field and then for a frame update. Only the bottom rows at the most
  favourable phase come under 25 ms; the mean over rows and phases is 33 to
  38 ms, before the camera's own delay.
- **Camera and panel are not locked.** The panel period is 16.685 ms (LIVE,
  reviewed branch) and the bench source's field period 16.681 ms. The push
  therefore drifts through the refresh, and about once in one to three
  minutes a field has to be dropped. A page-flipped plane cannot hide that
  slip, whatever the daemon publishes.
- **Strips as coded** push a frame frozen when it was prepared, and the
  strip log's `age_us` is the time since the previous push, not a field age
  (the bench record lists `prep_buf` catch-up as open work).
- **Route to the 19 ms class.** Writing decoded rows into the scanned-out
  buffer ahead of the beam, with the panel paced to the camera field rate,
  removes the field wait and the frame-update wait and leaves the transport
  delay plus a margin. Neither part exists in this repository, and whether
  the G2 panel accepts in-place writes and a paced refresh is untested
  (HYPOTHESIS).

## Not verified

- Anything on hardware: the repair, the guard, the field-length check, the
  monitor's placement check, the sender's `bk=` gauge, the mod's pause and
  log fields.
- Real deletion sizes. The model assumes exactly 30,720 and 23,040 samples;
  `gap_dev_2ms` / `gap_dev_1p5ms` report the measured sizes with the repair
  off.
- A real camera's sync shapes and line rate, and real picture content.
- Strip mode (`--strips 4|6|8`). Every replay result scores the full-frame
  publication. In strip mode a band goes out during the field, before a
  deletion in it is confirmed and before the field-end checks, so rows can
  be shown at the wrong height until the field-end repair bands replace
  them. The strip publisher now stops rolling out a field once it is
  ambiguous; what a deletion looks like in strip mode was not replayed.
- Cameras outside -1200 to +425 ppm line rate, a 60.00 Hz camera among
  them: the repair stands down and the picture rate is that of `e2b380b`.
  A class for deletions close to n + 1/2 lines does not exist.
- Whether a paused `mod_g2_video0` should release the UI hold.
- The optical glass-to-glass delay. No measurement exists.
- `sdr/test_n3_ap8.sh` (the N3 path under `qemu-aarch64`) stops at its
  noisy fixture, where the scalar and the NEON build give different hashes.
  It does so on `e2b380b` and on this branch alike, with the same hashes on
  both, and its PAL fixture is therefore not reached.
  `sdr/test_n3_lanes.py` needs numpy, which the review machine lacks.

## Reproduce

```sh
cd sdr
gcc -O3 -fopenmp -Wall -Wextra test_gap_sweep.c fm_cvbs_demod.c -lm -o /tmp/sweep
/tmp/sweep --std ntsc-i --step 0.25 --repair 1                  # single deletion
/tmp/sweep --std ntsc-i --ppm 116 --noise-only 1200 \
           --stream 164 --mix 4 --repair 1                      # live pattern
/tmp/sweep --std ntsc-i --snr 14 --noise-only 600 --repair 1    # clean stream
/tmp/sweep --std ntsc-i --false-edge --false-lines 3 --repair 1 # sync-level pulses
/tmp/sweep --std ntsc-i --step 0.5 --repair 1 --gap 30740       # deletion size
/tmp/sweep --std ntsc-i --step 0.5 --repair 0 --hash            # compare two builds
```

To score another commit, copy `test_gap_sweep.c` next to its
`fm_cvbs_demod.c`; add `-DODJI_HAVE_GAP_REPAIR_API` for `f151bb9`.
