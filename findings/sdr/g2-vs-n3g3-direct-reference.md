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

| Band (MHz) | G2 final (13-tap) | N3/G3 | GT |
|---:|---:|---:|---:|
| 0.60 | **0.962** | 0.959 | 1.000 |
| 1.20 | **0.920** | 0.905 | 1.000 |
| 1.81 | **0.875** | 0.845 | 1.000 |
| 2.41 | **0.902** | 0.869 | 1.000 |
| 3.01 | **0.916** | 0.852 | 1.000 |
| 4.21 | **0.505** | 0.428 | 1.000 |

The final 13-tap symmetric luma equalizer (with upper-luma trim) closes the
remaining 0.6 MHz gap: G2 leads N3/G3 at every band (0.6 MHz `0.962` vs
`0.959`); shared relative-to-band-0 values are
`1.000/0.957/0.913/0.941/0.941/0.499` vs N3
`1.000/0.953/0.894/0.921/0.898/0.433`.

### Levels, colour bars, dark flats, edges, chroma

| Metric | G2 final | N3/G3 | GT / ideal |
|---|---:|---:|---:|
| Staircase RGB | `19.0/64.7/114.0/160.2/207.6/254.9` | `19.1/65.3/113.3/160.2/207.4/254.6` | `0/51/102/153/204/255` |
| Staircase RGB errors | `+19.2/+14.3/+12.1/+7.2/+3.3/-0.6` | `+19.1/+14.3/+11.3/+6.8/+2.9/-1.9` | 0 |
| Grey75 RGB | 195.7 | 195.2 | 191 |
| Black RGB | 15.5 | 17.2 | 0 |
| Bar saturation Y/C/G/M/R/B | `.90/1.03/1.05/1.03/0.99/1.04` | `.91/1.09/1.14/1.29/1.17/1.29` | ~1 |
| Red clip fraction | **0.0** | 0.058 | 0 |
| Step1 per-frame mean-channel std | **1.75** | 20.22 | 0 |
| Step1 blotch max spread / % >5 | **0 / 0.0%** | 216 / 99.12% | 0 |
| Step1 max abs U/V | **0 / 0** | 85.1 / 86.4 | 0 |
| W75 temporal-median U/V std | **0 / 0** | 0.757 / 0.792 | 0 |
| Chroma cyan→green local 5% span / smooth 10–90 (src) | **3.5 / 6.0–6.5** | 8.1 / 12.8 | ~1 |
| Black→W75 edge (src samples) | **1.58** | 1.84 | 1.0 |
| Stair 1→2 literal width / seam over-under mean | 13.30 / -2.3/+0.2 | 14.2 / +44.7/+41.9 | 1 / 0 |

G2 final is materially cleaner on neutral/dark flats and chroma transitions,
has no red clipping, and is sharper at black→W75.  The final colour/level
tune (ACC 2.33/initial 0.466, saturation ceiling 1.05× 75% bar, chroma coring
0.176–0.231, sync-span blend 0.90, luma coring brightness threshold 0.375)
keeps live yellow within 0.01 of N3 while moving other bars closer to ideal
1.0, keeps clean setup-off bars <=1.05, and puts step 3/4 errors within 0.4
code of N3 (`+7.2/+3.3` vs `+6.8/+2.9`).  The residual black pedestal
(~16–19 codes) is present in both decoders because both treat NTSC blanking
as black and the bench source carries 7.5 IRE setup; `--ntsc-setup` remains an
explicit option (default off for FPV cameras).

## Display scaling update (2027-01-02)

The direct comparison above is on the shared 640×360 decoder canvas and does
not include the 1920×1080 panel scanout path.  The G2 display scaler
(`view/g2/g2_display.c`) now replaces 3× nearest-neighbour luma replication
with 3× centred triangle interpolation (horizontal 5/8 centre + 3/8
neighbour, vertical 3/4 centre + 1/4 neighbour via convex `VRHADD` averages;
UV stays 2×2 nearest pair expansion), keeping the same 3× grid/phase and
bit-exact flat fields.  Host qemu cost is +6.36 % full-frame / +6.91 % strip
band instructions; display-scaling tests improve multiburst luma PSNR
20.68→22.62 dB (SSIM 0.824→0.911), composite 23.67→24.75 dB, and real-frame
luma block-boundary gradient 6.94→1.71 (−75 %) horizontal / 2.69→1.10 (−59 %)
vertical (edge width 3/3→5/4 px, no ringing).  This is slightly softer than N3/G3's 4-tap cubic
scaler (edge width 4/4 px, multiburst PSNR 24.82 dB) but removes most of the
3× blockiness gap without cubic overshoot; live 60 fps/CPU, latency and
optical panel checks remain device/optical measurements, not part of this
decoder comparison.

## Live G2 vs G3 comparison (`LIVE`, 2027-01-02)

G3 was brought up on the same 5658 MHz NTSC bench source with Tinkerglass
`0.5.0-dev-5eb96739-4c1918ef` (local branch `users/LAP87/g2-support`) and
analog `0.11.1` from `tinkerglass-mod-analog` `origin/main` on fw
`01.00.1600` / build `38460` (`pcdisplay` 0.6.0, boot start off).  G3 tuned
R1 5658 MHz, NTSC, `video=1`, `sync=100`, `noise=0`, signal `-52 dB`, panel
1920×1080 at 59.95 Hz.  G2 remained on the final Pigeon build (`analog_g2`
`fe55ab79…`, `analog_g2_daemon` `11349e17…`), `fps=61`, `locked=1`,
`rows=240`, `freq_mhz=5658`, NTSC, `snr_db=19`.

Method: G2's 640×360 daemon ARGB canvas was captured 16 times over ~13 s
(`/data/local/tmp/odji/canvas_snap` on `sdr-canvas.shm`); G3's 1920×1080
panel output was captured 13 times with `tg dev snap` (`LIVE` + `HOST`).
For a matching 16:9 geometry G3 was set to `picture_shape=16:9` and
`hud_side=Off` during capture (G3 defaults restored afterwards: 4:3,
HUD Center).  G3 frames were box-downsampled to 640×360 for the same
static-region measurements; temporal medians over frames remove the moving
white bar.  Stock DJI overlays (`NO Storage`, crosshair, battery) remain in
G3 screenshots and were excluded from regions.  G2 capture is decoder canvas
(pre-display), G3 capture is post-display panel output including G3's cubic
scaler and default temporal/grain filters; this is a live functional A/B, not
an optical camera comparison and not frame-phase aligned.

| Static region / metric | G2 live canvas | G3 live panel | Ideal |
|---|---:|---:|---:|
| Bar saturation Y/C/G/M/R/B (`spread/191`) | `.748/.891/1.013/1.047/1.033/1.034` | `.960/1.109/1.027/1.071/1.079/1.093` | 1.0 |
| Yellow bar RGB | `186.9/193.4/50.5` | `189.2/201.8/18.4` | `191/191/0` |
| Cyan bar RGB | `26.6/192.9/196.8` | `9.3/198.1/221.2` | `0/191/191` |
| Staircase RGB levels | `19.1/64.2/113.7/160.1/207.3/254.8` | `20.6/67.6/114.9/162.1/209.2/253.7` | `0/51/102/153/204/255` |
| Staircase max channel spread | **0** (neutral) | 5–10 codes (some tint) | 0 |
| Step0/1/2 temporal luma MAD | **0.0 / 0.74 / 0.0** | 2.47 / 1.48 / 1.48 | 0 |
| Neutral background temporal MAD median/p75 | **1.48 / 1.48** | 1.48 / 1.98 | 0 |
| Neutral background RGB spread mean | **0.26** | 2.31 | 0 |
| Multiburst relative luma contrast (6 windows) | `1.000/0.959/0.934/0.944/0.954/0.708` | `1.000/0.969/0.915/0.886/0.824/0.643` | — |

Reading: both live pictures are clean and locked.  G2 is cleaner on neutral
and dark flats (zero dark-step chroma spread and lower dark temporal noise),
slightly sharper in the 2.4–4.2 MHz multiburst region, and its bars sit
closer to ideal 1.0 on cyan/green/magenta/red/blue; G3 shows more saturated
yellow/cyan/blue bars (yellow closer to ideal; cyan/red/blue above 1.05) and
offers 4:3 / 16:9 / Native 2x / Small picture shapes plus a reception HUD.
On the earlier canonical G2 phase-I8 fixture, G2 decoder yellow/cyan were
`.90/1.03`; the lower live G2 yellow/cyan saturation is a live-condition
difference (G2 Pigeon `snr_db=19` vs G3 4-antenna MRC signal `-52 dB`,
noise 0) and was not tuned away because the committed ACC/ceiling constants
are source-independent and validated against the clean fixture and offline
direct A/B.  G3 live `picture_shape=4:3` preserves the 4:3 source aspect with
1440×1080 active picture; G2's 640×360 canvas fills 16:9 (matching G3's 16:9
option).  Optical glass-to-glass/tearing comparison remains external.

## Attribution and limits

The large N3/G3 dark-step1 colour blotches come from the fixture's raw
high-frequency excursions (±~20 phase-I8 codes) entering N3's wideband
band-pass chroma without coring; they are unchanged across conversion
rounding/truncation variants, click-filter modes and N3 view
`field_calm`+`field_grain` (step1 std 20.22→16.59), while G2's boxcar/coring/
clamps suppress them.  Whether a live N3/G3 RF front-end on the same VTX
would see the same noise spectrum remains `HYPOTHESIS`.  Artifacts and full
metrics: `/tmp/opencode/ref_n3g3/` (report, outputs, images, adapted metrics).
