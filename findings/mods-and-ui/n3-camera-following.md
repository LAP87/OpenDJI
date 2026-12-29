# N3 pixel clock and camera following at 60 Hz

[Display and UI findings](README.md) · [Stock N3 display and VSYNC](n3-display-vsync-input-dvr.md) · [Discovery log](../log/2026-12-29.md)

On one Goggles N3, aligning the LCD at startup brought the refresh close to the
same point in the incoming picture on four consecutive starts. With the LCD
clock left at its native rate, the phase then drifted by 1.68–1.79 ms per
minute. With continuous clock correction, all 70 settled phase reports were
within **18 µs of the 3.700 ms target**. These are receiver timing estimates.
The experiment did not measure light output at the eyepiece.

| Field | Scope |
|---|---|
| Device | Goggles N3, `e3t_zv300`, firmware `01.00.0900`, build `29024` |
| Dates | 28 December 2026 passive measurements and 29 December 2026 clock inspection and four-run comparison |
| Input | 720p60, standard four-antenna DSP, early display enabled |
| Receiver | OpenOFDM 0.2.4, local builds `n3-display d744b93+` and `n3-follow d744b93+` |
| Credits | [DoTheDiY](https://github.com/apoorv1in) for the N3 port and [earlier fixed-panel timing support](https://github.com/OpenOFDM/openofdm/commit/3df01e643f36d374a9d520138f52bae55f0403d3). [j4sper](https://github.com/j4sper-FPV) for the clock verification, startup alignment, tracking changes and bench measurements. |

## LIVE · Native display clock

Read-only inspection of `/proc/display/timing` showed VOP0 in native mode
`2022` at 148,500,000 Hz. The 1920 × 1080 active area occupies a total of
2200 × 1125 pixels per refresh including blanking. This gives 60 Hz, consistent
with the [stock VSYNC measurement](n3-display-vsync-input-dvr.md) of 16.66664 ms
and the [LCDC clock probe](../firmware/n3-sdos-probe.md) at 148.5 MHz.

The first clock of `vop_lcdc0` is named `pix_clk` under both
`soc/lcdc@f3480000` and `soc/vop_lcdc@f3480000` in the live device tree.
Following the clock references from the display back to the source gave
`lcdc_main_pixelclk` → `main_pixel_clk_div` → `media0_pll_clk` →
`media0_pll` → `clk_tcxo`. The reference was 38.4 MHz. The PLL node
reported version `0x20` and default rate 2,376,000,000 Hz.

| Address | Readback before tracking | Interpretation on this build |
|---|---|---|
| `0xf5e44124` | `0xbd24103d` | Fraction enabled, integer multiplier 61, reference and both post-dividers set to 1 |
| `0xf5e4412c` | `0x00e00000` | Low 24 bits give a fraction of 0.875 |
| `0xf5e441dc` | `0x030f0703` | The main pixel divider field at bits 15–8 reads 7, corresponding to division by 8 |

The values account for the observed rate. The PLL produces
38.4 × (61 + 0.875) = 2376 MHz. The fixed factor in `media0_pll_clk`
divides by two and the main pixel divider divides by eight, giving 148.5 MHz.
The register inspection itself made no changes. The active receiver runs below
used the shared PLL. Effects on other consumers were not measured.

## REPLAY · Four alternating bench runs

The passive build recorded three acquisitions with different initial phases
and a median fitted picture period of 16,667.154 µs at a full 32-second fit.
Against a nominal 16,666.667 µs refresh this predicts a phase change of about
−1.75 ms/min. The four subsequent sessions kept startup alignment enabled
and alternated the follow setting. Each aligned on the first output restart.

| Run | Follow | First VSYNC error | Valid reports | Phase slope (ms/min) | Matched mean USB to refresh (ms) | Highest two-second mean (ms) |
|---|---|---:|---:|---:|---:|---:|
| 1 | Off | +87 µs | 42 | −1.681 | 4.50 | 18.30 |
| 2 | On | +119 µs | 45 | −0.001 | 3.45 | 3.52 |
| 3 | Off | +128 µs | 40 | −1.786 | 5.82 | 18.27 |
| 4 | On | +90 µs | 29 | −0.003 | 3.46 | 3.50 |

The source is the receiver's two-second status reports and alignment events.
The comparison starts at the first valid seven-second camera fit in each run
and ends at the last locked report with a valid phase. An earlier session
without receiver lock was excluded. The first VSYNC error is the median
residual immediately after restart. The later phase reports use buffer returns.

- Fit a line to `n3phase` in milliseconds against `n3time` in minutes over
  each full window. None crossed the phase wrap. The final column also uses
  the full windows.
- Compare the first 29 reports of each run to match the shortest run. Weight
  the interval means in `usb2sync` by `samples` (3,481 pictures per run).
  The combined means were **5.16 ms with alignment alone** and **3.46 ms with
  tracking**. The highest individual predicted wait with tracking was 4.18 ms
  across 8,882 samples in the two full windows.
- For settled phase, use runs 2 and 4 from a camera fit of 11 seconds onward.
  Reported phase ranged from 3.682 to 3.715 ms. At a full 32-second fit, the
  median period was 16,667.156 µs. The expected correction was
  `(16666.6667 / 16667.156 - 1) × 10⁶` = −29.36 ppm. The median logged
  `n3trim` at that fit was −29.8 ppm. Both sessions logged clock restoration.

All 156 comparison reports indicated unknown OSD ground state (`gnd=-1`),
100% DSP throughput, no new frame drops and no inferred skipped display
buffers. No recording wrote pictures. A change in the detected DISARMED
indicator therefore cannot explain the difference between these runs.

## STATIC · What the receiver controls

The [published implementation](https://github.com/OpenOFDM/openofdm/commit/f16ec99f2d55a74ccc365573bfcfc0ef778b583f)
integrates the bench changes with a later development branch. The measurements
above came from the tagged local builds.

1. [Startup alignment](https://github.com/OpenOFDM/openofdm/blob/f16ec99f2d55a74ccc365573bfcfc0ef778b583f/view/view.c#L1503)
   keeps the native raster. After three usable seconds, it schedules LCD
   output enable relative to the fitted picture start. It uses the median
   of seven VSYNC samples to refine the timing if needed.
2. [Continuous correction](https://github.com/OpenOFDM/openofdm/blob/f16ec99f2d55a74ccc365573bfcfc0ef778b583f/view/n3_follow.h)
   reuses the camera rate and phase feedback loop after six usable seconds.
   The [clock checks](https://github.com/OpenOFDM/openofdm/blob/f16ec99f2d55a74ccc365573bfcfc0ef778b583f/view/trim.c#L54)
   cover the clock references, divider, PLL and starting fraction. The
   controller changes only the fractional field, by up to 4 ppm per 50 ms
   tick within ±100 ppm of the native rate.

The [phase estimate](https://github.com/OpenOFDM/openofdm/blob/f16ec99f2d55a74ccc365573bfcfc0ef778b583f/view/display_sync.h#L60)
uses the fitted picture start as its origin. The USB estimate starts at the
actual first USB block and uses a predicted refresh with a 1.5 ms submission
allowance. This explains why the two metrics have different values. The
18 µs bound applies only to the periodic reports. The four sessions
do not establish long-term stability, reacquisition within one viewer session,
or performance with other DSP modes, firmware builds or headsets.
