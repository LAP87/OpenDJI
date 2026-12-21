# Field-aligned capture: design, timing budget and the bench test

**Scope:** make every capture window start at a known field row instead of
wherever the arm happened to land. Implemented in the AP hook, default off. All
numbers here are either derived from the firmware/clock rates or measured on the
host; nothing was run on the goggles.

---

## 1. Why the obvious design does not work

The natural design is "watch the FM phase stream, detect a V-sync, arm the one-shot
dump `offset` samples later". It has a latency budget that cannot be met:

| Component | Cost | In PAL lines (64.0 µs) |
|---|---|---|
| `VTASK_DELAY` granularity in the hook task | 1 ms | **15.6** |
| RXDFE subframe tick (descriptors tick at 1000 Hz) | up to 1 ms | up to **15.6** |
| Register writes + DMA start | ≪ 0.1 ms | ~1 |
| **Total arm-after-detection uncertainty** | **1–2 ms** | **16–32 lines** |

A 16–32 line uncertainty is worse than the ±1 line the gap-tolerant flywheel now
achieves, so the aligned window would be *less* useful than an unaligned one.

There is a second, harder limit: **the reader cannot keep up with the producer.**
The M7 reads the uncached ring at ~3.8 MSPS (memo §15, §15.1) while the DFE
produces 15.36 MSPS, so a live scan falls behind by 4×. Any edge it finds is
already one ring deep — 16 ms — by the time it is located, and the window it
would arm has been overwritten. At `bw=3` the rates are 7.68 vs 3.84 and the
margin is still only 2×.

## 2. What was implemented instead

Capture first, detect second, slice third. The engine is already a linear buffer
when `sf_count != 0xffff`: it fills `len` bytes and stops, so nothing laps and
there is no timing constraint at all.

```
1. one-shot fill of the whole ring (245,760 samples)
2. scan the coherent snapshot with the FM-S8 discriminator at stride 4
3. fm_sync_detect() reports the sample index of the leading edge of the first
   broad pulse (>= 13.5 us of continuous sync)
4. return the window [edge + offset, edge + offset + win)
```

Timing budget: **zero samples.** The offset is applied in the sample domain to a
snapshot that is already in memory, so there is no arm latency, no tick
quantisation and no dependence on the scan rate. The detector's own resolution is
`stride = 4` samples = 0.26 µs, i.e. 0.004 of a PAL line.

Cost: the snapshot has to *contain* a V-sync.

| Rate | Ring depth | PAL field | NTSC field | Hit probability |
|---|---:|---:|---:|---|
| `bw=4`, 15.36 MSPS | 16.0 ms | 20.0 ms | 16.68 ms | 80 % PAL / 96 % NTSC |
| `bw=3`, 7.68 MSPS | 32.0 ms | 20.0 ms | 16.68 ms | 100 % |

So on PAL at full rate one attempt in five returns "no V-sync" (status 1) and the
caller retries; the daemon's loop already retries captures, so the cost is one
extra loop iteration.

The scan is ~61,440 iterations of an uncached 32-bit read plus one
`odji_fm_s8_phase`, i.e. ~18 ms of M7 time on a 16 ms snapshot. That is acceptable
because the engine is stopped for the duration — but it does mean the command
must not be used inside a tight streaming loop.

## 3. What the detector is

`sdr/fm_sync_detect.c` + `.h`, integer only, no libm, no allocation, and
libgcc-free so it links into the `-nostdlib` hook (1172 B of Cortex-M7 object
code). It is compiled twice: into the hook and into `test_fm_sync_detect.c`.

* tracks sync-tip and peak-white envelopes on the phase codes (attack 8/256,
  release 1/4096) and slices at 14.5 % of the span, the same shape the demod uses;
* counts runs below the slice; a run of ≥ 13.5 µs is a vertical broad pulse;
* reports the **leading edge** (`count - run + 1`) and holds off for 10 ms so the
  six broad pulses of one vertical interval produce exactly one edge.

Measured on the synthetic PAL/NTSC generator (host):

| Standard | Rate | V-syncs in 12 fields | Worst edge error | Worst field-period error |
|---|---|---:|---:|---:|
| PAL | 15.36 MSPS | 12 | 0.0 µs | 0 samples |
| NTSC | 15.36 MSPS | 12 | 0.1 µs | 1 sample |
| PAL | 7.68 MSPS | 12 | 0.0 µs | 0 samples |

Chunk invariance is tested at 1, 7, 983 and 65,536-sample feeds: identical
indices. The field-period error is the number that matters — a drifting field
clock is what the half-line flywheel exists to prevent.

## 4. Failure modes

| Failure | Symptom | Handling |
|---|---|---|
| No V-sync in the snapshot | status 1, `vsyncs=0` | retry; 20 % of attempts on PAL at `bw=4` |
| Window runs past the snapshot | status 1 | the scan keeps the **last** edge that still leaves room, so a late edge is preferred over none |
| Engine did not start | status 2, `filled` small | re-arm; if it repeats, re-bring-up |
| Detector fires on noise | status 0 but the window starts on a wrong row | not detectable on the AP; caught offline by the composite PSNR in TEST20. A 13.5 µs run of below-slice phase is a strong feature — a noise burst of that length at low SNR is possible |
| Inverted FM polarity | `vsyncs=0` on every attempt | `flags` bit 16 (`invert`) |
| Antenna in word 1 (`ant_mask=0x08`) | `vsyncs=0` (word 0 is zero) | `flags` bit 24 (`word_off`) |

## 5. Bench test that proves alignment

The property to demonstrate: **two captures taken at different wall-clock times,
sliced at the same offset from a detected edge, start on the same field row.**

```sh
cd sdr

# 1. Baseline: two plain captures at random times, single antenna, PAL VTX.
s2_usb3_ctl iq  a.iq 0x000f0000 0x00103100 0x08
s2_usb3_ctl iq  b.iq 0x000f0000 0x00103100 0x08

# 2. Two aligned captures, offset 0 (window starts on the field edge).
s2_usb3_ctl align c.iq 0x00040000 0    0x08 0
s2_usb3_ctl align d.iq 0x00040000 0    0x08 0

# 3. Same with a 2 ms offset, to prove the offset is honoured.
s2_usb3_ctl align e.iq 0x00040000 30720 0x08 0
s2_usb3_ctl align f.iq 0x00040000 30720 0x08 0
```

Then compare the first PAL line (983 samples, 7864 bytes of I/Q) of each pair:

```sh
python3 - <<'PY'
import numpy as np
def first_line(p):
    x = np.fromfile(p, dtype='<i2').astype(np.float64).reshape(-1, 2)
    return x[:983, 0]                      # I of the first line
def corr(p, q):
    a, b = first_line(p), first_line(q)
    return float(np.corrcoef(a - a.mean(), b - b.mean())[0, 1])
print("unaligned a/b:", corr("a.iq", "b.iq"))
print("aligned   c/d:", corr("c.iq", "d.iq"))
print("aligned   e/f:", corr("e.iq", "f.iq"))
PY
```

Pass criterion: `c/d` and `e/f` correlation ≫ `a/b`, and `c/d` > 0.9 on a static
scene. `align` prints `st=0 vsync_at=<n> window_at=<n>` so a status-1 retry is
visible; rerun until `st=0`.

Second check, independent of scene content: the reported `vsync_at` of two
aligned captures must differ by a whole number of field periods. Take the
absolute time of each capture (`date +%s.%N` around the call) and compare
`vsync_at` against `field_period × round(Δt / field_period)`; the residual is the
alignment error and must stay under ~10 samples.

Negative control that the offset is real: `align ... 0` and `align ... 30720`
(2 ms) must **not** correlate at the first line — 2 ms is 31 lines, so the
window starts on a different row.

## 6. Commands added

| Command | Args | Notes |
|---|---|---|
| `CMD_IQ_CAPTURE_ALIGN` (20) | `a0`=window bytes, `a1`=ant_mask, `a2`=offset samples (s32), `a3`=flags: bits 7:0 `bw`, bit 8 tap (1 = raw), bit 16 invert, bit 24 word offset | response: 16-byte header (status = 0/1/2), then 8 metadata words, then the window |
| metadata | `[0]` V-sync index, `[1]` window start index, `[2]` V-syncs found, `[3]` window bytes, `[4]` snapshot samples, `[5]` snapshot bytes, `[6]` stride, `[7]` sample rate | all in samples unless stated |
| `s2_usb3_ctl align <out> <win> <offset> [ant] [flags]` | | prints the metadata |

Default off: nothing in the daemon calls it. It is a bench command until the
on-device correlation test above passes. The three 8 KiB G3 1600 new-variant
hooks (`universal`/`wa030`/`wa530`, both default and `ODJI_M7_DCACHE=1`) omit
this bench-only command (and its `fm_sync_detect`/`iq_wrap` helpers) to stay
<=8192 B below `wa030` AP rodata; all other hook targets keep it.
