# Clipping-aware antenna diversity

Offline only, 2026-12-12. No goggles, no transmitter, no `adb`. The I/Q is
synthetic; the selector is the real code the daemon links. Reproduce with
`bash sdr/build.sh` (the host suites run it) or:

```sh
cd sdr
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c \
    test_fm_cvbs.c -lm -o /tmp/t_cvbs
/tmp/t_cvbs --transients    # the old phase-domain experiment
/tmp/t_cvbs --diversity     # this measurement (writes clip-diversity.csv)
gcc -O2 -Wall rx_diversity.c test_rx_diversity.c -o /tmp/t_div && /tmp/t_div
```

[CSV](clip-diversity.csv) records all 16 synthetic cases.

## Mechanism

A +30 dB overload that lasts 2 ms pushes one lane into its ADC rail. The
angle of a clipped vector is wrong, and normalising its magnitude cannot
recover it (measured in [rx-transients](rx-transients.md)). The other lane,
captured from the same LO at the same instant, is still below its rail and
carries the same angle at usable amplitude. Selecting that lane for the
affected blocks is the whole mechanism.

`rx_diversity.c` implements it without libm or allocation:

- **Detector** (`rx_diversity.c:55`): per block of `block_size` samples
  (default 256, 16.67 µs at 15.36 MSPS), count a complex sample once when
  `|I| >= clip_threshold` or `|Q| >= clip_threshold`. The default threshold is
  2040 (`rx_diversity.h:60`), not 32767: the observed amplitudes and the
  transient model both point at a 12-bit rail. The existing daemon comment
  about saturated outliers (`sdr/s2_sdr_daemon.c:1360`, `rms_x10` up to 15000,
  i.e. a complex amplitude of ~1500, 73 % of a 2047 rail) puts the rail at
  ~2047.
- **Usability**: a lane is usable when `mean(|I|+|Q|) >= silence_floor`
  (default 4). A dead lane is therefore never selected, and if the current
  lane dies the selector moves to the live one.
- **Vote** (`rx_diversity.c:95`): if both lanes are usable, a lane wins only
  with a *meaningful* clip advantage — fewer than `1/(1<<improve_shift)` of
  the other lane's clipped samples (default 4x). Equal clipping, the
  both-at-the-rail case, leaves the preferred lane (0) in place. If neither
  lane is usable, the current lane is held.
- **Hysteresis** (`rx_diversity.c:95`): a switch needs `hysteresis_blocks`
  consecutive blocks agreeing (default 2). One anomalous block cannot move
  the selection; a 2 ms overload is 120 blocks, so the cost is one extra block
  at each edge.
- **Copy** (`rx_diversity.c:156`): the selected lane is written as interleaved
  int16 with each lane's own full-frame DC removed. A switch therefore does
  not inject a DC step into the discriminator.
- **Freestanding**: integer-only, no globals, no allocation. `bash
  sdr/build.sh` cross-compiles it for the Cortex-M7 and fails if `nm -u`
  finds a libgcc helper (`sdr/build.sh:189`); the current object is
  libgcc-free.

The library is lane-agnostic: it consumes the 8-byte word pair
(`lane0 I,Q`, `lane1 I,Q`) that the dump engine already produces, so it works
for ANT2+ANT3 and for every G3 pair. The format packs at most two chains per
capture; more lanes would need a second synchronized capture and an extended
vote, not a format change in this library.

## Wiring and routes

`set-diversity <0|1>` (`sdr/s2_sdr_daemon.c:2360`) and `--diversity 0|1` are
off by default. When off, `process_iq_frame()` takes the original branch and
the decode path is byte-identical.

When on, `diversity_active()` (`sdr/s2_sdr_daemon.c:1542`) permits the
selector only for:

| Route | Pair mode | Supported |
|---|---|---|
| `host16` | `mimo*`, `div*` | **yes** — two lanes in the capture, selector before the demod |
| `host16raw` | `mimo*`, `div*` | **yes** — same, no DMA freeze |
| `host16`/`host16raw` | `combine*` | no — the phase-aligned sum is the chosen behaviour |
| `host8` | any | no — the daemon picks a word and streams one lane |
| `ap8` | any | no — the AP sends phase bytes for one lane |
| `raw` | any | no — capture only, no live demod |

The copy is at `sdr/s2_sdr_daemon.c:1724`; `diversity_copy()`
(`sdr/s2_sdr_daemon.c:1555`) linearises the circular DMA snapshot block by
block, so the selector also works across the ring wrap. `analog.status` adds
`diversity`, `div_active`, `div_lane`, `div_switches`, `div_blocks` and
`div_clips` (`sdr/s2_sdr_daemon.c:1095`).

One behaviour change is worth stating: before this work the `div` mode on
`host16` computed `force=-1` for the RMS/statistics path but the demod always
copied lane 0 (the non-combine copy loop). With diversity enabled the demod
really does follow the selected lane. With diversity disabled that old
behaviour is unchanged.

## Evidence

`test_fm_cvbs.c --diversity` (`sdr/test_fm_cvbs.c:604`) rebuilds the
`--transients` scenario exactly: 15.36 MSPS, 30 dB synthetic SNR, a +30 dB
step starting ~4 ms into the last field, clamped by the same model 12-bit ADC
(`adc12`). The second lane is the same signal at 1/16 amplitude with a 90°
rotation. The difference is that the test feeds the two **IQ** lanes through
`odji_div_process()` — the daemon's state machine — and demodulates the lane
it selects, instead of selecting phase differences as the old experiment did.
The row metric is the one from `--transients`: a row is affected when its mean
absolute luma error over columns 20–619 exceeds 8 codes versus the clean
decode of the same IQ. PSNR is the usual inner-crop luma PSNR.

| Standard | Overload | Mode | Affected rows | PSNR | Selected clips | Switches |
|---|---:|---|---:|---:|---:|---:|
| NTSC | 0 | single | 0 | 25.08 | 0 | 0 |
| NTSC | 0 | diversity | 0 | 25.08 | 0 | 0 |
| NTSC | 200 µs | single | 3 | 24.96 | 3072 | 0 |
| NTSC | 200 µs | diversity | **0** | 25.08 | 209 | 2 |
| NTSC | 2 ms | single | 31 | 23.98 | 30720 | 0 |
| NTSC | 2 ms | diversity | **0** | 25.08 | 209 | 2 |
| NTSC | 10 ms | single | 156 | 21.69 | 153600 | 0 |
| NTSC | 10 ms | diversity | **0** | 25.08 | 209 | 2 |
| PAL | 0 | single | 0 | 24.84 | 0 | 0 |
| PAL | 0 | diversity | 0 | 24.84 | 0 | 0 |
| PAL | 200 µs | single | 3 | 24.75 | 3072 | 0 |
| PAL | 200 µs | diversity | **0** | 24.83 | 256 | 2 |
| PAL | 2 ms | single | 31 | 24.01 | 30720 | 0 |
| PAL | 2 ms | diversity | **0** | 24.83 | 256 | 2 |
| PAL | 10 ms | single | 154 | 22.09 | 153600 | 0 |
| PAL | 10 ms | diversity | **0** | 24.83 | 256 | 2 |

The 2 ms case is the one from PR #43: 31 PAL / 32 NTSC rows in that
experiment, 31 / 31 here. That experiment selected **phase bytes** and called
`fm_cvbs_process_phase_i8`; this run feeds **IQ** to `fm_cvbs_process_i16`,
which is the daemon path, so the small NTSC difference is the front-end, not
the selector. The CSV is the authority for this run. H-sync totals do not move
in either run, which is why the row metric, not the counter, is the evidence.

`selected_clips` is not zero because the first two blocks of the overload are
still decoded from lane 0 while hysteresis accumulates. 209/256 is the
residual from those two blocks (fewer than 512 samples, and not all of them
clip). It is below one PAL line and the row metric does not see it.
`backup_blocks` in the CSV counts the blocks actually copied from lane 1
(13/121/601 for NTSC, 12/120/600 for PAL).

The unit suite (`sdr/test_rx_diversity.c`, run at `sdr/build.sh:123` and in
CI at `.github/workflows/test.yml:22`) covers clean input (no switch), one
lane clipping for N blocks (selection follows and returns), both clipped (no
switch), a silent lane (never chosen, in either direction), the threshold
edge (999 clean / 1000 clipped / -1000 clipped), hysteresis (one block and
two-of-three do not switch, three do), odd block counts (135 samples = two
full blocks plus 7, all output written), and phase continuity: with lane 1 an
exact half of lane 0, a switch produces zero differing FM-S8 phase codes
across the whole run.

## Limits

- **It needs a usable second lane.** If both lanes are at the rail there is
  no angle to recover; the `both_clip` row of `--transients` stays at the
  single-lane result. A real pair can be correlated enough that an overload
  hits both chains.
- **The synthetic backup is optimistic.** Lane 1 is an exact 1/16 copy with
  the same noise and a 90° rotation. A real weak antenna has worse SNR,
  different multipath and possibly interference. The selector only tests
  *activity*, not SNR, so a noisy-but-live lane can be chosen when the primary
  clips. The bench plan below must measure whether that is better than the
  clipped primary.
- **Real lanes differ in phase and delay.** The 90° rotation in this test
  already puts one wrong discriminator sample at each switch; the baseband LPF
  hides it and the row metric stays at zero, but a real delay offset shifts
  the sampling instant as well. A per-lane delay/phase calibration or a short
  crossfade may be needed before trusting a switch on a moving chart.
- **The threshold assumes 12-bit samples.** 2040 was derived from the
  saturated `rms_x10` values in the existing daemon comment, not from a live
  rail capture. If the dump engine's scaling changes, `set-diversity` alone
  cannot adjust it; the default in `rx_diversity.h:60` would need a rebuild
  or a future threshold argument.
- **This is selection, not combining.** It does not improve SNR when both
  lanes are healthy; it only avoids a clipped lane. `combine` keeps its sum.
- **Nothing here is measured on hardware.** The I/Q, the overload step, the
  rail and the second lane are all synthetic. The selector is the real code,
  but the daemon's wrap/DC glue and the real radio are not exercised by the
  measurement.

## Bench plan

1. **Verify the rail first.** Capture a deliberate overload on one chain
   (`host16`, `mimo`, `capture`) and check the histogram of `|I|`/`|Q|`. If the
   rail is not ~2047, adjust `ODJI_DIV_DEFAULT_CLIP` before enabling the
   selector; otherwise the detector never fires.
2. **Two synchronized lanes, known overload.** Use a VTX and an attenuator or
   power step on one path so only one chain clips. Record `div_clips`,
   `div_switches` and `div_lane` from `analog.status` with
   `set-diversity 0` and `1`, and compare affected rows / PSNR against a
   reference decode. Confirm the daemon actually switches (not just the
   library in a host test).
3. **Measure lane phase and delay.** Cross-correlate the two lanes
   (`ant_survey` already reports a correlation sign; extend it to a lag) and
   check whether a switch produces a visible line artifact on a static chart.
   If it does, add a per-lane delay/phase correction or a short crossfade.
4. **Weak/noisy second lane.** Point the second chain at a low-gain or
   off-boresight antenna and repeat the overload. If the selector chooses the
   noisy lane and PSNR drops, add a power/SNR guard to the vote.
5. **Moving chart and standards.** Measure time to first intact field, row
   age, switches per second and H-sync continuity for PAL and NTSC, on N3
   (`0x0c`) and on the G3 pairs, at 15.36 MSPS.
6. **CPU cost.** Build with `ODJI_PROFILE=1` and compare `cpu_busy` /
   `cpu_demod` with the selector off and on. The extra work is one detector
   pass plus a copy per block; it should be small, but the A55 budget is
   already tight.
7. **Failure modes.** Pull one lane's cable / zero its mask mid-run and check
   that the selector falls back to the live lane and reports `div_active=1`,
   and that disabling it restores the old byte-identical path.
