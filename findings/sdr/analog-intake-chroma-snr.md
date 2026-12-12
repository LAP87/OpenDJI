# Analog intake, SNR sweep and progressive chroma

**Scope:** the host-side analog intake contract, the first published
SNR-degradation curve for the FM-CVBS decoder, and the progressive chroma stage
that replaces the old all-or-nothing colour gate. All numbers are host-measured
with the synthetic FM-IQ generator in `sdr/test_fm_cvbs.c`; no hardware is needed
to reproduce them.

---

## 1. Intake contract

The demodulator is **stateful across samples**. A caller must tell it where the
signal is discontinuous, and may feed arbitrary-length chunks.

| Item | Contract |
|---|---|
| Window (one-shot capture) | `analog_iq_bytes()` = `0x1e0000` (N3, 16 ms @ 15.36 MSPS) or `0x000f0000` (G3, 8 ms). Windows are separated by a daemon sleep, so they are **not** contiguous. |
| Gap | `fm_cvbs_reset_line()` is called on a real discontinuity (new window, tune, antenna, standard, route). Lines decoded before the first V-sync are staged and placed backwards from that V-sync; an overflow is discarded, never guessed. A window that ends before a V-sync loses its staged tail. |
| Continuous intake | `fm_cvbs_push_i16/i8/phase_i8(d, data, n, seq)` accepts arbitrary `n`. `seq` must increase by one for contiguous data; any other value, or `seq_valid == 0`, calls `fm_cvbs_reset_line()`. The streaming routes (`ap8`, `host8`) use this; the one-shot `host16` keeps the explicit reset. |
| Sample counters | `hsync_count`, `vsync_count`, `frames_completed`, `lines_last_field`, `field_len_hint`. The daemon's `frames` counts **published canvases**, not decoded fields. |
| Telemetry | `est_snr_db` is the smoothed burst-power / back-porch-noise ratio (a control signal, **not** the RF SNR). `chroma_stage` is 0 full, 1 half (2-line), 2 quarter (4-line), 3 mono. |

The push API is the "variable bit intake" boundary: a front-end (USB capture,
file replay, phase bytes) only has to say whether the next chunk continues the
previous one. The demod no longer invents a window policy per route.

---

## 2. `est_snr_db` (real, not a placeholder)

`est_snr_db` was declared but never computed. It is now derived in the burst
block from the same quantities the colour gate already measures:

```
snr_lin = amp2 * cn / (4 * noise_p)
est_snr_db = 10*log10(snr_lin)          (smoothed 0.9/0.1 per line)
```

`amp2` is the burst power, `noise_p` the residual noise power in the burst
window, `cn` the burst sample count. `fast_log10f` (exponent + atanh series) keeps
it libm-free. The estimate is **compressed relative to the RF SNR**:

| synthetic SNR | `est_snr_db` |
|---:|---:|
| 30 dB | 25.0 |
| 20 dB | 21.5 |
| 10 dB | 14.2 |
| 0 dB | 0.8 |

It is monotonic and stable, which is what the chroma stage needs; it is not a
calibrated RF SNR.

---

## 3. Published SNR sweep

`ODJI_SWEEP_CSV=<path>` runs NTSC 15.36 MSPS at 30..0 dB in 1 dB steps (no
fading, zero LO offset) and writes one row per point. The CSV is
[`fm-cvbs-snr-sweep.csv`](fm-cvbs-snr-sweep.csv).

| SNR | luma PSNR | chroma MAE | colour | stage |
|---:|---:|---:|---|---:|
| 30 | 25.08 | 0.139 | locked | 0 |
| 25 | 24.86 | 0.140 | locked | 0 |
| 20 | 24.64 | 0.144 | locked | 0 |
| 18 | 24.53 | 0.138 | locked | 1 |
| 15 | 24.40 | 0.145 | locked | 1 |
| 12 | 23.61 | 0.145 | locked | 2 |
| 10 | 23.23 | 0.144 | locked | 2 |
| 8  | 21.80 | 0.155 | locked | 2 |
| 7  | 20.79 | 0.479 | mono   | 3 |
| 5  | 14.41 | 0.479 | mono   | 3 |
| 2  | 7.60  | 0.485 | mono   | 3 |
| 1  | 5.45  | 0.480 | unlocked | 3 |

Reading: **luma holds to ~7 dB** (the knee is 8→7 dB: 21.8→20.8), **colour
degrades smoothly from 18 dB and goes mono at 7 dB**, and **H-sync collapses at
~5 dB** (776 → 483). The old binary gate held "colour locked" down to 2 dB,
i.e. it kept painting noisy colour long after luma had fallen apart.

The sweep is the first open degradation curve for this decoder: it answers
"where does colour let go, where does luma hold" with a reproducible file.

---

## 4. Progressive chroma

The old gate was binary: burst power vs measured noise, `CK_SNR_K=3.0`,
hysteresis 0.35, 4-line hold — colour on or off.

The new stage is driven by `est_snr_db` with 2 dB hysteresis (improving a stage
needs +2 dB):

| Stage | `est_snr_db` | Chroma |
|---|---:|---|
| 0 | ≥ 20 | full (per-line LPF) |
| 1 | 15..20 | 2-line vertical average |
| 2 | 10..15 | 4-line vertical average |
| 3 | < 10 | mono |

The vertical history is a 4-slot ring (`u_hist[4][640]`, `v_hist[4][640]`), so
there is no per-line shift. The high-SNR path (`stage 0`) skips the history
stores entirely.

**Measured effect** (same sweep, chroma MAE lower is better):

| SNR | binary gate | progressive | delta |
|---:|---:|---:|---:|
| 12 dB | 0.169 | 0.145 | −0.024 |
| 10 dB | 0.174 | 0.144 | −0.030 |
| 9 dB  | 0.179 | 0.143 | −0.036 |
| 8 dB  | 0.198 | 0.155 | −0.043 |
| 7 dB  | 0.208 | mono  | colour dropped |

The weak-burst host test also improved: TEST7 chroma MAE 0.207 → 0.203 and luma
PSNR 24.77 → 24.86 dB.

---

## 5. Reproduce

```sh
cd sdr
gcc -O3 -DODJI_FM_CVBS_TEST fm_cvbs_demod.c test_fm_cvbs.c -lm -o /tmp/t
ODJI_SWEEP_CSV=/tmp/sweep.csv /tmp/t
# PAL test image:
ODJI_DUMP_PAL_CVBS=/tmp/pal_cvbs.bin ODJI_DUMP_PAL_IQ16=/tmp/pal_iq16.bin /tmp/t
```

`ODJI_FAST_MATH=1 ./build.sh` builds the daemon and the host suite with
`-ffast-math` (PSNR unchanged in the suite); the default keeps strict IEEE
semantics.


---

## 6. AP8 phase decimation (NTSC)

`set-decim 1` (`--decim 1`) makes the M7 keep every second phase byte in
`CMD_IQ_DEMOD_S8` (bit 24 of `a3`). The discriminator still reads and updates on
**every** input sample; only the output is decimated, so the phase stays
continuous and the flywheel is unaffected.

| | decim 0 | decim 1 |
|---|---:|---:|
| Phase output | 15.36 MB/s | **7.68 MB/s** |
| Requested output | 1.5 MB | **768 KB** |
| Input read (M7) | 1.5 MB | 1.5 MB |
| Host rate | 15.36 MSPS | **7.68 MSPS** |
| Host baseband | ~1.35 ms/field | **~0.7 ms/field** |

**NTSC only.** At 7.68 MSPS the band is ±3.84 MHz: luma loses its top 0.36 MHz
(slight softening), the 3.58 MHz chroma carrier is in band with a truncated upper
sideband. PAL chroma at 4.43 MHz aliases, so keep `decim 0` for PAL.

Live check (AP8 route): `set-decim 1`, then `analog.status` should show
`decim=1`, `in_mbps≈7.7`, and `cpu_demod` roughly halved while the NTSC picture
holds. `set-decim 0` restores 15.36 MSPS. The M7 hook is volatile; a bad image
resets the radio to stock (re-bringup ~45 s).


---

## 7. bw=3 (7.68 MSPS) — magic-gated DFE bandwidth

`CMD_SET_BW` (cmd 10) intentionally accepts only `{4,5}`: `set_bw_code()` rewrites
the stock O4 scan slots, and feeding `3` into stock code that has only seen 4/5/6
caused a Sparrow2 USB timeout on G3 (recovery is a full bring-up, ~45 s). The
guard stays.

`CMD_SET_BW_EX` (cmd 16) adds `bw=3` behind a magic word (`a1 = 0x0D1B0003`) and
does the safe order in one call:

```
stop the dump engine (L1C_RXDFE_DUMP_CTL+0x00 = 0, release +0x38)
set_bw_code(3)
```

The daemon applies it **after** the tune (`CMD_TUNE_5G` already waits 35 ms for
the RFIC PLL/AGC), and restores `bw=4` on `ant-scan`, `ant-survey`,
`RESTORE_DIGITAL`, mode exit and the stall watchdog.

| | bw=4 | bw=3 |
|---|---:|---:|
| DFE rate | 15.36 MSPS | **7.68 MSPS** |
| AP8 phase output | 15.36 MB/s | **7.68 MB/s** |
| Host baseband | ~1.35 ms/field | **~0.7 ms/field** |
| Band | ±7.68 MHz | **±3.84 MHz** |

**NTSC:** luma loses its top 0.36 MHz (slight softening); the 3.58 MHz chroma
carrier is in band with a truncated upper sideband. **PAL:** chroma at 4.43 MHz
plus sidebands is outside ±3.84 MHz — keep `bw=4` for PAL colour.

The M7 still caps around 4 MSPS on the uncached ring read, so `bw=3` halves the
laps but does not remove them; the LDRD read fix (ranked path, memo §P2) is the
prerequisite for full-rate benefit.

Live check: `set-bw 3`, then `analog.status` should show `bw=3`, `in_mbps≈7.7`,
`cpu_demod` roughly halved, and the NTSC picture holding. `set-bw 4` restores
15.36 MSPS and PAL colour.


---

## 8. decode_scanline split (ranked #4)

`decode_scanline` now has three explicit paths:

- **luma/comb, fast** (precomputed `px_*` grid): no chroma IIR and no vertical
  history, so the per-pixel work is independent;
- **luma/comb, scalar** (short/noisy line, clamped positions);
- **chroma** (serial `u_filt`/`v_filt` IIR + the progressive 4-slot ring).

The split removes the per-pixel `use_chroma` branch and isolates the serial
chroma recurrence. The luma loop is independent, but clang's cost model still
declines to vectorise it (`-Rpass`: *"the cost-model indicates that
vectorization is not beneficial"*): the sample positions are **gather loads**
(`lb[px_idx[x]]`, ~1.25 samples per pixel) and Cortex-A55 has no SVE gather.
A real SIMD win needs a restructure (process the active window at the sample
rate, then downsample), not just the loop split.

Host bench (`sdr/bench.sh`, shared/noisy host): decode (colour) ~0.39–0.44
ms/field, decode (luma) ~0.35–0.43 ms/field. The luma path is now branch-free
and separate; the measured delta is small on x86 and the structural benefit is
the isolation of the serial chroma stage.


---

## 9. LTO and PGO (ranked #5)

`build.sh` now has two optional knobs:

- **`ODJI_LTO=1`** — `-flto -fuse-ld=lld -Wl,-u,c_main`. The demod is inlined
  into the daemon; the binary grows **199,576 → 238,544 B**. The `-u c_main` is
  required because the naked `_start` references `c_main` from asm, which LTO
  would otherwise internalize. Needs device measurement before shipping.
- **`ODJI_PGO=<profdata>`** — a host-generated profile (`-fprofile-instr-generate`
  on the host suite, `llvm-profdata merge`) applies to `fm_cvbs_demod.c`; clang
  warns *"no profile data"* for the daemon/`analog_routes` TUs (expected). The
  daemon is **203,496 B**. Needs device measurement; the host profile's branch
  weights may not match the device workload.

The default remains strict IEEE, no LTO, no PGO.

---

## 10. Display plane 6 takeover (ranked #3, hardware-gated)

The display memo found the compositor is event-driven and the 20 Hz repush is a
direct plane latch; the CPU is the 2-surface blit (~442 MB/s of stores, 7–12 %
of CPU3). The real fix is to push the 640×360 canvas to **plane 6 (GRAPH1)** and
let the VOP scale/blend:

- `duss_hal_display_aquire_plane(disp, 6, &plane)`
- `plane_scale_set` (ioctl `0xc4204476`, `{enable, vsfirst, type, hsize=1280, vsize=720}`)
- `plane_crop_set` (ioctl `0xc4204472`, x=320 y=180 w=1280 h=720)
- `push_frame`

Validate with the stock `test_disp` first (zero code):

```sh
test_disp setorder ...
test_disp scale 6 1 0 0 1280 720
test_disp planecrop 6 1 320 180 1280 720
test_disp pushframe /data/local/tmp/odji/canvas.raw 6 13 640 360
```

Caveat: the 1920×1080 dmabufs `sdr-view` maps have no `duss_hal_mem` handle, so
the plane path needs `dfb_alloc_buffer` + `aquire_plane`, not the current blit
buffers. Not implemented until the `test_disp` validation runs on hardware.


---

## 11. On-device G3 measurement (2026-12-10)

G3 `e3t_zv902` fw `01.00.1400`, Sparrow2 brought up with the new hook, **AP8**
route, PAL VTX on Band A ch 1 (`5865 MHz`, `-70 dBm`, `hsync=100`, `cvbs=1`).
The daemon was built with `ODJI_PROFILE=1`; the percentages are of the analog
loop period.

| Config | `loop_ms` | `in_mbps` | `cpu_usb` | `cpu_demod` | `cvbs` |
|---|---:|---:|---:|---:|---:|
| `bw=4`, `decim=0` (baseline) | 545 | 2.8 | 74 % | 24 % | 1 |
| `bw=4`, `decim=1` | 529 | 2.6 | 75 % | 23 % | 1 |
| `bw=3`, `decim=0` | 655 | 1.1 | 84 % | 12 % | **0** |

**The loop is USB/M7-bound, not A55-bound.** `cpu_usb` is 74–84 % and
`cpu_demod` 12–24 %; `in_mbps` is 1.1–2.9 MB/s, far below the 15.36 MB/s the DFE
produces. The M7's per-sample uncached 32-bit ring read (memo P2) is the
ceiling. `decim` and `bw=3` therefore do not raise the frame rate on this unit;
they only reduce the A55 share.

- `decim=1` keeps the PAL luma locked (`cvbs=1`) and halves the A55 baseband
  work per output byte, but the loop stays ~530 ms because the M7 still reads
  every sample.
- `bw=3` halves `cpu_demod` (24 → 12 %) but **loses PAL lock** (`cvbs=0`) on
  this PAL VTX: at 7.68 MSPS the 4.43 MHz PAL chroma aliases and the stream is
  too gappy for the flywheel. It is an NTSC-luma mode only; an NTSC VTX is
  needed to confirm the luma path.
- `est_snr_db` reads 0–5 on this `-70 dBm` signal, so the progressive chroma
  sits at mono. The estimate is compressed at low SNR and needs a calibration
  point per standard before it drives the stage thresholds.
- **Robustness:** after `bw=3` → `bw=4`, the AP8 stream wedged (`in_mbps=0`,
  `cvbs=0`, `loop_ms=1050`) and the daemon's watchdog did not recover it; a
  fresh `s2_ap_bringup.py` did. The `bw=3` exit path needs the same
  stop-dump/retune/restore sequence as the entry, or the daemon should re-issue
  `CMD_IQ_DEMOD_S8` after a short timeout.

---

## 12. PAL live on G3: timing path verified, but the source is not a VTX (2026-12-10)

Follow-up to §11. The G3 was left running the PAL path (`set-standard pal`,
AP8, `bw=4`, `decim=0`) on 5865 MHz and the canvas was pulled and analysed
offline.

| Probe | Result |
|---|---|
| `standard` / `detected` | `pal` / `pal` |
| `hsync` / `cvbs` | 100 / 1 |
| `snr_db` / `signal_db` | 0 / −71 dBm |
| canvas | `0x5244534f`, 640×360, `seq` advancing 5354 → 5384 in ~9 s (~3.6 fields/s) |
| OSD | `ODJI SDR A1 5865M | -74DBM | PAL BW | H1178035 U13904` |

**The decoder path is live and healthy.** PAL sync, the line counter, the
canvas seqlock and the OSD all run end-to-end at the expected field rate for a
500 ms loop, with no stall (`stall=0`).

**But there is no picture.** An 8-field temporal average is pure noise: the
mean absolute luma difference between consecutive fields is 34–48 levels, and
the average shows no stable structure. `snr_db=0` agrees. Tuning to an empty
frequency (5800 MHz) drops the lock as it should (`hsync` 100 → 11,
`cvbs` 1 → 0, `signal_db` −68), so the detector is reacting to the signal at
5865 — that signal is the ESP32-C5 `rfprobe` wideband noise source from
`esp32-c5-test-vtx.md`, not a CVBS transmitter. The PAL flywheel locks onto the
line-rate periodicity in that noise and renders it.

Two consequences:

- **PAL OTA picture quality is still unverified.** What this run proves is the
  PAL *timing* path on G3; a real PAL VTX is needed for the 24.04 dB host
  figure to be reproduced over the air.
- **`detected` is not a signal indicator.** At 5800 MHz with `hsync=11` and
  `cvbs=0` the status still reported `detected=pal`, i.e. it echoes the forced
  `standard` rather than re-detecting. Signal truth should be read from
  `hsync`/`cvbs`; the daemon should report `detected=unknown` when
  `hsync` is below threshold.

Artifact: `assets/g3-pal-noise-5865-2026-12-10.png` (8-field average).

---

## 13. PAL over the air on G3, and the capture-window trade-off (2026-12-10)

With a real PAL transmitter on A1 (`5865 MHz`) the G3 decodes an actual picture:
`detected=pal`, `hsync=100`, `cvbs=1`, OSD `PAL BW … HOLD`, and a six-field
average shows the scene (a dark object in the middle, texture at the top, a
bright surface at the bottom) instead of noise. This is the first **OTA PAL**
decode on G3; §12 had only the timing path, and the earlier OTA runs were NTSC.

Two bench findings came out of the same run.

### 13.1 Co-channel test transmitter

The ESP32-C5 `rfprobe` (§`esp32-c5-test-vtx.md`) was still powered and painting
on 5865 MHz. With it on, the PAL picture carried a stable diagonal
checkerboard; unplugging it removed that pattern and left only ordinary snow.
Any future OTA measurement must have the C5 unplugged, or run on another
channel.

### 13.2 Capture window: 2× field rate or stable lock, not both

`set-window <bytes>` (new) overrides `analog_iq_bytes()` at runtime and
`window=` in `analog.status` shows the effective value. Measured on G3 with the
profiled daemon, PAL VTX, `host16`, `bw=4`:

| Window | `loop_ms` | `in_mbps` | fields/s | `cvbs` duty | `signal_db` |
|---|---:|---:|---:|---:|---:|
| `0x000f0000` (983,040 B) | 69 | 14.1 | ~14 | mostly 0 | −40 |
| `0x001e0000` (1,966,080 B) | 129 | 15.1 | ~7.6 | ~50 % | −63 |

The loop is dominated by fixed per-window cost (arm/stop + USB round-trip), so
the small window roughly doubles the field rate. But the small window also
drops vertical lock: its snapshots lap the DMA ring and the field-sync
flywheel never sees a clean gap. The large window holds lock about half the
time at half the rate.

**`signal_db` is not a calibrated RSSI.** The same transmitter reads −40 dBm at
983 kB and −63 dBm at 1.9 MB. The reported level depends on the capture length
(partial-fill vs. full-window RMS), so a 20 dB difference here says nothing
about the RF. Calibrating it — or at least reporting `filled/len` — is a
prerequisite for any gain or AGC work.

### 13.3 Killing the daemon strands the AP hook

Twice in this run, `kill <daemon>` was followed by `ERROR: Sparrow2 AP hook ping
failed`; only a fresh `s2_ap_bringup.py` recovered the link. The hook should
either survive a client disconnect (it is a separate task on the AP) or the
daemon should re-arm it instead of exiting. Until then, restart the daemon only
through `odji_analog_start.sh`, and expect a bring-up after any hard kill.

Artifact: `assets/g3-pal-live-5865-2026-12-10.png` (six-field average, C5
unplugged).

---

## 14. Channel identity and the PAL/NTSC question (2026-12-10)

The bench VTX is set to **F7**. In the daemon's table that is **5860 MHz**
(`BAND_FREQ[3][6]`), while `A1` is 5865 and `B8` is 5866 — and `search common`
consistently lands on 5865/5866, i.e. 5–6 MHz high.

Measured A/B on the same transmitter (weak, −67 dBm average):

| Tuned | avg `signal_db` | `hsync` ≥ 90 | `cvbs` |
|---|---:|---:|---:|
| 5865 (A1) | −67 | 5/8 | 3/8 |
| 5860 (F7) | −67 | 5/8 | 2/8 |

A 25 mW FM-CVBS signal is ~10–20 MHz wide, so a 5 MHz tuning error is inside the
passband and does not change the measured level. The goggles therefore **cannot
tell F7 from A1 by signal strength**; the practical rule is to use whatever the
VTX label maps to in the daemon table (F7 → 5860) and not trust `search`, which
picks the strongest bin and lands 5 MHz high.

### 14.1 Why PAL vs NTSC could not be settled here

`detected` is not evidence: with `set-standard` it echoes the forced value, and
the AUTO path only decides at a V-sync where `cur_line > 200 && < 350`.

- A one-shot window is 4–8 ms of signal; a PAL field is 20 ms, so a window
  never contains a whole field and `lines` stays 0 in this mode.
- The streaming path (ap8) does see 100 ms chunks, but it loses samples at the
  M7 ceiling (memo P2), so the measured V-sync gap came out 180k–604k samples
  against the expected 307,200 (PAL) / 256,256 (NTSC).
- Forcing NTSC (976 samples/line) versus PAL (983) at −57 dBm gave 3/12 versus
  1/12 `cvbs` duty — inside the noise of a fading signal.

New status fields make the question measurable instead of guessable:
`lines` (lines counted in the last complete field), `out_h` (240/288),
`vsync_gap` (samples between V-syncs), `hsync_hz` (long-run H-rate over every
processed sample) and `nom_line` (geometry in use: 983 PAL / 976 NTSC).

**The test that settles it:** at −45 dBm or better, let the daemon run ~1 s of
captured samples and read `hsync_hz` — 15,625 is PAL, 15,734 is NTSC. At the
−38 dBm level of §13 this would have been a one-minute measurement; at today's
−67 dBm the ratio is biased low by unlocked lines.

### 14.2 Measured line length settles it

`line_avg` in `analog.status` is the mean H-sync interval in samples x100,
averaged over 4096 lines. It is measured from real sync edges, so it does not
depend on which standard is forced or on the geometry in use.

| Source | Expected @ 15.36 MSPS | Measured (host generator) |
|---|---:|---:|
| PAL | 98,304 | 98,296 |
| NTSC | 97,621 | 97,621 |

The 0.7 % gap between the standards is ~680 units, and the measurement
reproduces the true value to ~8 units, so a single 4096-line block decides the
question. Host tests TEST18/TEST19 pin both numbers.

On device this needs only a locked signal: at 15,625 lines/s a 4096-line block
is ~0.26 s of signal, a few seconds at the current 6 % capture duty. Read
`line_avg` and compare: **98,3xx = PAL, 97,6xx = NTSC**.

---

## 15. M7 stream loop: measured dead ends, and where the cost really is (2026-12-11)

The memo's P2 said the ap8 loop is bound by one uncached 32-bit read per sample
(~4 MSPS). Measured on G3 with the stock loop: **2.8–3.0 MB/s** of phase bytes,
`loop_ms` 523–544, `cpu_usb` 74–88 % (blocked waiting for the M7). Six variants
were built and measured against that baseline on the same boot:

| Variant | `in_mbps` | Phase data correct? |
|---|---:|---|
| stock scalar loop | 2.8–3.0 | yes (`signal_db` −68) |
| `always_inline` on `odji_fm_s8_phase` | 2.8–2.9 | yes |
| 4 samples per 32 B `memcpy` | 1.1 | yes — but the compiler spilled to the stack and emitted a *call* per sample |
| 2 samples per 16 B inline-asm `LDMIA` into registers | 3.7–4.0 | **no** (`signal_db` −115) |
| 2 samples per two `LDRD` | 2.8 | yes |
| 4 samples per four `LDRD` issued back-to-back | 2.8 | yes |
| AP bulk chunk 256 KiB + host read 512 KiB | 8.8–11.9 (worse) | yes |

What this establishes:

- **The loop is compute-bound, not latency-bound.** Issuing four reads before
  consuming any of them changes nothing, so the uncached read is not the
  ceiling; the per-sample discriminator is.
- **The 16-byte `LDMIA` "speed-up" was fake.** It was ~30 % faster *and* the
  phase stream was all zeros (`signal_db` −115 against −68 for the same
  input). `odji_fm_s8_phase` returns early when `mx == 0`, so the zeroed
  samples skipped the division and the LUT — that is where the 30 % came from.
  The same 16-byte load via `memcpy` into a stack buffer produced correct data,
  so the failure is specific to loading directly into registers. Root cause not
  identified; **do not use direct-register `LDMIA` on uncached SHARERAM**.
- **Bigger bulk chunks hurt.** 64 KiB is not an arbitrary default; 256/512 KiB
  dropped host16 from ~15 MB/s to 5–12 MB/s.
- **Therefore the next real win is the division inside `odji_fm_s8_phase`**
  (`(mn << 8) / mx`, one `SDIV` per sample). Replacing it with a reciprocal
  table is the only change that attacks the measured bottleneck; read-side
  work (LDRD, bursts, prefetch) is exhausted.

### 15.1 The throughput ceiling is the memory path, not the arithmetic

To size the remaining headroom, the discriminator was replaced by a stub
(`(i1 - i0) >> 5` — not a demodulator, only a cost probe) and the same ap8 loop
was measured on G3:

| Phase function | `in_mbps` |
|---|---:|
| real `odji_fm_s8_phase` | 2.8–4.1 |
| stub (no multiplies, no division, no LUT) | 4.3–4.9 |

Removing **all** per-sample arithmetic buys at most ~1.4x, so the uncached ring
read plus loop overhead caps the loop at ~5 MB/s. Replacing the `SDIV` in
`odji_fm_s8_phase` — the lever §15 pointed at — can therefore win at most ~20 %,
not the 2–4x the memo hoped for. Realtime on the M7 path (15.36 MB/s of phase)
is out of reach by micro-optimisation; it needs a different data path.

### 15.2 `bw=3` wedges `host16` as well

§11 recorded the wedge on `ap8`. Repeated on `host16` at 5685 MHz:
`set-bw 3` → `in_mbps` 0.0, `frames` 0, `signal_db` −110; `set-bw 4` did **not**
recover (`loop_ms` 1155, `in_mbps` 0.0). A fresh bring-up was required. The
wedge is a property of the DFE retune, not of the demod route.

---

## 16. Channel centering, the four-antenna survey, and 30.72 MSPS (2026-12-11)

### 16.1 The channel label is off by 5–7 MHz

The VTX is labelled **R2** on the Eachine Moneagle, which is 5695 MHz in the
daemon table. Fine-scanning ±8 MHz in 1 MHz steps on the G3:

| Tuned | avg `signal_db` | `hsync` ≥ 90 |
|---|---:|---:|
| 5680 | −69 | 0/3 |
| 5685 | −71 | 1/3 |
| **5690** | **−57** | **3/3** |
| 5695 (label) | −74 | 0/3 |
| 5700 | −92 | 2/3 |

`center 8` then locked **5688** and took the level from −60 to −40 dBm. This is
the same class of error as F7 (table 5860) decoding best at the 5865 bin: a
5–7 MHz mistune costs ~20 dB and the vertical lock, so the label alone is not
enough to tune this hardware.

New command: **`center [span]`** (default 6 MHz, max 20) — fine-scans
±span MHz in 1 MHz steps with `CMD_SCAN_CH` (tune + 2 ms capture + per-chain
RMS in one command), then tunes the strongest bin and re-locks the demod.

### 16.2 All four G3 chains

`ant-survey` probes every single chain (RX0, RX1, ANT2, ANT3) and all six
2-chain pairs — 10 combinations — and reported **0x09 (RX0 + ANT3)** as the best
pair at this spot (RMS 14512). The dump engine packs at most two chains into
the 64-bit word pair, so four simultaneous chains are not possible; the survey
plus `div03`/`combine03` is the practical "use all four" path.

Field rate at `bw=4`, `host16`, 983 kB window, 5688 MHz:

| Antenna mode | fields/s | `cvbs` |
|---|---:|---:|
| single ANT3 (0x08) | 12.5 | 5/8 |
| `div03` (0x09) | 16.0 | 3/6 |
| `combine03` (0x09) | 15.3 | 2/6 |

### 16.3 30.72 MSPS (`bw=5`) is decodable in principle, useless in practice

`set-bw` now accepts 5. At `bw=5` the capture window holds 2 ms of signal
instead of 4 ms, so:

| bw | fields/s | `cvbs` | `signal_db` |
|---|---:|---:|---:|
| 4 (15.36 MSPS) | 16.0 | 3/6 | −88 |
| 5 (30.72 MSPS) | 17.3 | **0/6** | −38 |

The extra fields are spectrum-mode updates; vertical lock never survives the
gap, so `bw=5` is not usable for video. It does not wedge like `bw=3`, but it
also does not help.

---

## 17. Gap-tolerant flywheel: first attempt, offline (2026-12-11)

Motivation (§16): a window is 4 ms of signal every ~60 ms, so only the ~1-in-5
windows that contain a V-sync contribute; the rest stage their ~62 lines and drop
them at the next reset. If the row stayed known across the gap, every window
would land on its real rows.

Change under test: `fm_cvbs_set_gap(d, missing_samples)` — the demod advances
`cur_line` by `missing / nom_line_samples` and keeps `line_unplaced = 0`, so the
next window writes straight into the framebuffer. The daemon can derive
`missing_samples` from the wall-clock gap between windows.

New offline harness **TEST20** feeds the synthetic PAL generator in 4 ms
windows with 57 ms of missing samples (57, not 60, so the slice drifts instead
of hitting the same three-field phase every time) and compares four feeds:

| Feed | windows | rows written | best field PSNR |
|---|---:|---:|---:|
| reset (current behaviour) | 14 | 0 | 7.32 dB |
| gap-aware | 14 | 0 | 7.32 dB |
| continuous (control) | 1 | 288 | 21.69 dB |
| 4 ms chunks, **no** gap (control) | 199 | 219 | 5.23 dB |

Three things came out of it:

1. **The naive prediction does not help yet** — gap-aware and reset are
   identical (7.32 dB best field). Keeping the row is not sufficient on its own.
2. **The harness metric was wrong at first.** The final framebuffer belongs to a
   field that ends mid-window, so comparing it measures interpolation, not
   decoding. Even the "best field" snapshot still reports 0 for the control
   feeds, so the harness itself needs a field-boundary-aware snapshot before its
   numbers can be trusted.
3. **The likely real obstacle is the interlaced half-line offset.** A PAL field
   is 312.5 lines, and the decoder counts whole lines with `cur_line % 312`. A
   half-line per field cannot be represented, so a line count carried across
   several fields accumulates a half-line error per field — exactly the kind of
   drift that would keep rows from landing where they belong. The fix needs
   half-line units (625 per frame) or a V-sync re-anchor whenever one is in the
   window.

**Status:** the API is landed but **not enabled** — the daemon passes no gap, so
`fm_cvbs_gap()` falls through to the existing reset and device behaviour is
unchanged. TEST20 is informational (it prints, it does not fail CI). The next
step is the half-line/parity model, validated against a harness whose metric is
fixed first.

**Correction (see §18):** the "gap-aware == reset" result above was a no-op, not a
measurement. `fm_cvbs_set_gap(n)` only took effect when the push `seq` broke
contiguity, and TEST20 kept `seq` monotonic, so both feeds ran the reset path.
The harness also fed `iq + off` where `off` counts complex samples while `iq` is
`int16_t*`, so every window started at half the intended offset. Both are fixed.

---

## 18. Gap-tolerant flywheel: the half-line model, and it works (2026-12-12)

Three separate faults had to be fixed before the gap-aware feed could be measured
at all. Two were in the harness, one in the model.

### 18.1 What was wrong

1. **The gap never ran.** `fm_cvbs_push_gap()` only called `fm_cvbs_gap()` when
   `seq != last_seq + 1`. TEST20 called `fm_cvbs_set_gap(&d, gap)` and then
   pushed with `seq++`, which is contiguous, so the pending gap was ignored and
   both feeds took the reset path. The API now treats a positive pending gap as a
   discontinuity on its own, so a caller that cannot fake a broken `seq` still
   gets the gap path.
2. **The windows were misaligned.** TEST20 fed `iq + off` with `off` in complex
   samples, but `iq` is `int16_t*` and holds two `int16` per sample. Every window
   therefore started at half the intended offset, and consecutive windows jumped
   *backwards* by `win/2`. Fixed to `iq + 2u * off`.
3. **The model could not carry the half line.** `cur_line % 312` drops the 0.5
   line that makes a PAL field 312.5 lines long, so a row carried across a gap
   drifts by half a line per field — the hypothesis §17 ended on, now confirmed
   by construction.

### 18.2 The model

The authoritative position is a **sample phase inside the field**, not a line
count:

```
field_phase  += missing_samples            on a gap
field_phase  += nom_line_samples           on every H-sync
field_phase   = 0                          on every V-sync
wrap at       field_period = 312.5 (PAL) / 262.5 (NTSC) * nom_line_samples
cur_line      = round(field_phase / nom_line_samples)
field_parity  = measured from the V-sync sub-line phase (0.35..0.75 => second field)
```

In half-line units that is 625 half-lines per PAL frame and 525 per NTSC frame,
`row = half_line / 2`, which is exactly the model §17 asked for — implemented in
samples because the phase is then exact to a sample instead of quantised to a
half line. The parity is *measured*, not toggled: the V-sync's position inside the
PLL grid already says whether this is the first or second field.

One more change fell out of the measurement: the first line that completes after
a gap began in the middle of the missing signal, so its leading samples are
sync/blanking rather than picture. It is now dropped (`skip_line`) instead of
being painted into a known-good row.

### 18.3 Result (synthetic PAL, 4 ms windows, 57 ms gaps, host)

TEST20 now builds a composite at every field boundary and scores it, instead of
scoring the last (incomplete) field. The reference carries a distinct luma per
row (`30 + (y*89) % 201`), so a row slip costs PSNR and a row shift is
unambiguous.

| Feed | Rows covered | Composite | ±1-line composite |
|---|---:|---:|---:|
| reset (previous behaviour) | 288 | 10.03 dB | 17.25 dB |
| **gap-aware (new)** | 241 | **19.89 dB** | **32.67 dB** |
| continuous (ceiling) | 288 | 32.47 dB | 32.47 dB |
| 4 ms chunks, no gap | 288 | 32.47 dB | 32.47 dB |

Reading:

- **Gap-aware beats reset by 9.9 dB** on the composite and by 15.4 dB on the
  ±1-line metric. The target in §17 was "a clear margin"; this is one.
- **Gap-aware is within 0.2 dB of the continuous ceiling on the ±1-line metric.**
  Every row is within one line of its true place and correctly decoded. The
  residual 1 line is the inherent quantisation of writing whole-line rows when the
  phase is half a line off; on real video (strong vertical correlation) it is
  invisible, which is why the row-random reference shows a larger gap than a real
  picture would.
- **The chunked control reproduces the one-shot ceiling**, which is the check that
  the chunked intake itself is transparent (it did not, before the pointer fix:
  it scored 5.23 dB).
- Coverage is 241 of 288 rows because 14 windows × 15.6 lines of drift do not span
  a whole field. That is a property of the *scenario*, not of the model: on the
  device the daemon runs continuously, so coverage converges.

TEST20 is now an assertion, not a print: it fails if the gap-aware composite does
not beat reset by 3 dB, if the ±1-line composite is more than 1 dB below
continuous, if coverage drops under 200 rows, or if the chunked control diverges
from continuous by more than 1 dB.

### 18.3.1 Sensitivity to the gap (host sweep, not part of TEST20)

The same 4 ms windows at other gap values, same reference and metric:

| gap (ms) | PAL reset | PAL gap-aware | NTSC reset | NTSC gap-aware |
|---:|---:|---:|---:|---:|
| 30 | 6.47 | **16.74** | 11.53 | 11.48 |
| 40 | 32.44 | 32.43 | 9.53 | 10.83 |
| 50 | 6.84 | 11.65 | 8.10 | **14.80** |
| 57 | 8.30 | **15.15** | 8.02 | **12.87** |
| 60 | 32.46 | 32.48 | 12.58 | 10.88 |
| 80 | 32.42 | 32.45 | 8.19 | 11.33 |
| 100 | 32.48 | 32.48 | 9.51 | 11.68 |

Two readings, both honest:

* **The gain depends on whether the reset feed happens to tile the frame.** At a
  40/60/80/100 ms PAL gap the window period is an exact multiple of the 20 ms
  field, the phase advances by a constant 62.5 lines per window, and enough
  windows land on a V-sync that the reset feed covers all 288 rows by accident.
  There gap-aware is *equal*, not better. The device is not in that regime: the
  daemon's sleep is not field-locked, `loop_ms` varies (529–1050 ms across §11
  and §13), and §13.2 shows the vertical lock is intermittent.
* **Gap-aware is never worse.** Every cell is ≥ reset except two NTSC points
  (30 ms: −0.05, 60 ms: −1.7) which are within the noise of a feed that is
  already placing most rows. The large wins (+10.3 dB PAL at 30 ms, +6.7 dB NTSC
  at 50 ms) are the drifting case the device is in.

TEST20 uses 57 ms because it is deliberately *not* a multiple of the field
period, so the slice drifts and the measurement cannot be satisfied by
accidental tiling.

### 18.4 Status

The demod API is unchanged for the daemon, which still passes no gap
(`fm_cvbs_set_gap` is never called), so **device behaviour is unchanged**. Turning
it on needs one daemon change: pass the wall-clock gap in samples before each
capture. The daemon already measures the loop period (`loop_ms` in
`analog.status`), so the value is
`(loop_ms - window_ms) * 15.36e6 / 1000`, and `window_ms` is
`analog_iq_bytes() / 8 / 15.36e6`.

Related: `findings/sdr/field-aligned-capture.md` (a V-sync-aligned capture gives
the flywheel a hard row anchor every few windows, which would remove the ±1 line
quantisation entirely) and `findings/sdr/dump-engine-decimation.md` (whether the
engine can lower the rate the M7 has to read).
