# G2 final vs direct N3/G3 decoder on the same phase-I8 fixture

[SDR and analog video](README.md) · [G2 Pigeon analog bench](g2-pigeon-analog-rx-and-display.md) · [G2 analog guide](../../docs/guides/g2-analog.md)

**Date:** 2027-01-02. **Scope:** host/offline only; no device/ADB/RF access.
**Evidence:** `HOST`/`REPLAY` (decoder replay), `GT` (bench-scene ground truth),
`STATIC` (source), `HYPOTHESIS` (live front-end attribution).

## Method

The canonical G2 phase-I8 fixture
`/tmp/opencode/offline_replay/fixtures/phase_live_20270101.bin` (3.000 s,
15.36 MSPS, SHA-256 `357dd5ab…e4cd5`) stores G2 FM-S8 phase-difference bytes
(127 codes = π rad).  It was converted to N3/G3 absolute phase8 bytes
(256 counts/turn) with `delta=rint(code*128/127)` clipped to [-128,127] and
integrated modulo 256.  Decoded byte differences matched with **0 mismatches**;
only 420/46,080,000 samples (0.0009%) clipped at the ±π Nyquist limit.  The
unmodified N3/G3 strong-path decoder from
`/tmp/opencode/wt-mod-chroma/view/fm_cvbs_demod.c` (SHA-256 `e10dfb2b…0ee2`)
was run at 15.36 MSPS, NTSC, colour on, live strong-path defaults
(`CVBS_CLICK_IMPULSES`, steady-black, flywheel, inter-line cross-colour,
weak path enabled but `wk=0`).  Positive sign locked; negated phase failed
colour, confirming convention.  N3/G3 640×240 fields were passed through the
identical G2 sharp 240→360 vertical cubic blit for comparison on the same
640×360 canvas.  N3 fields 1..30 align 1:1 with G2 frames 1..30 (same
`lines_last_field` sequence, luma correlation mean 0.977, best shift 0,0);
frame 0 startup and frame 19 transient are excluded from steady metrics.
This is a direct **decoder** reference on the converted G2 capture, not a live
N3/G3 RF capture or its 1920×1080 display path.  Live N3 A/B is blocked while
N3 is in charger mode; the N3 display is powered off.

## Results (G2 final 2027-01-02 build vs N3/G3)

### Multiburst luma contrast vs GT (`std / GT std`)

| Band (MHz) | G2 final (11-tap) | N3/G3 | GT |
|---:|---:|---:|---:|
| 0.60 | 0.927 | 0.959 | 1.000 |
| 1.20 | 0.895 | 0.905 | 1.000 |
| 1.81 | **0.906** | 0.845 | 1.000 |
| 2.41 | **0.934** | 0.869 | 1.000 |
| 3.01 | **0.881** | 0.852 | 1.000 |
| 4.21 | **0.506** | 0.428 | 1.000 |

The 2027-01-02 11-tap symmetric luma equalizer closes the earlier 1.2–3.0 MHz
gap: G2 matches N3/G3 at 1.2 MHz and exceeds it at 1.81–4.21 MHz; shared
relative-to-band-0 values are `1.000/0.965/0.980/1.011/0.939/0.518` vs N3
`1.000/0.953/0.894/0.921/0.898/0.433`.  G2 remains slightly below at 0.6 MHz
(0.927 vs 0.959).

### Levels, colour bars, dark flats, edges, chroma

| Metric | G2 final | N3/G3 | GT / ideal |
|---|---:|---:|---:|
| Staircase RGB | `19.1/64.9/114.6/161.7/209.4/255.0` | `19.1/65.3/113.3/160.2/207.4/254.6` | `0/51/102/153/204/255` |
| Staircase RGB errors | `+19.3/+14.6/+12.5/+8.7/+5.1/-0.2` | `+19.1/+14.3/+11.3/+6.8/+2.9/-1.9` | 0 |
| Grey75 RGB | 197.4 | 195.2 | 191 |
| Black RGB | 15.5 | 17.2 | 0 |
| Bar saturation Y/C/G/M/R/B | `.82/.97/1.07/1.18/1.02/1.27` | `.91/1.09/1.14/1.29/1.17/1.29` | ~1 |
| Red clip fraction | **0.0** | 0.058 | 0 |
| Step1 per-frame mean-channel std | **1.78** | 20.22 | 0 |
| Step1 blotch max spread / % >5 | **2 / 0.0%** | 216 / 99.12% | 0 |
| Step1 max abs U/V | **0.9 / 0.2** | 85.1 / 86.4 | 0 |
| W75 temporal-median U/V std | **0 / 0** | 0.757 / 0.792 | 0 |
| Chroma cyan→green local 5% span / smooth 10–90 (src) | **3.5 / 6.1–6.7** | 8.1 / 12.8 | ~1 |
| Black→W75 edge (src samples) | **1.58** | 1.84 | 1.0 |
| Stair 1→2 literal width / seam over-under mean | 13.84 / -1.9/+0.0 | 14.2 / +44.7/+41.9 | 1 / 0 |

G2 final is materially cleaner on neutral/dark flats and chroma transitions,
has no red clipping, and is sharper at black→W75.  N3/G3 remains slightly
closer on mid/high staircase interior levels and on yellow/cyan saturation;
a source-independent colour/level tune (sync-span blend 0.90, ACC 2.12,
chroma coring 0.16–0.21, luma coring brightness threshold 0.375) brings G2
levels and bars closer to N3/GT without clipping.  The residual black pedestal
(~16–19 codes) is present in both decoders because both treat NTSC blanking
as black and the bench source carries 7.5 IRE setup; `--ntsc-setup` remains an
explicit option (default off for FPV cameras).

## Attribution and limits

The large N3/G3 dark-step1 colour blotches come from the fixture's raw
high-frequency excursions (±~20 phase-I8 codes) entering N3's wideband
band-pass chroma without coring; they are unchanged across conversion
rounding/truncation variants, click-filter modes and N3 view
`field_calm`+`field_grain` (step1 std 20.22→16.59), while G2's boxcar/coring/
clamps suppress them.  Whether a live N3/G3 RF front-end on the same VTX
would see the same noise spectrum remains `HYPOTHESIS`.  Artifacts and full
metrics: `/tmp/opencode/ref_n3g3/` (report, outputs, images, adapted metrics).
