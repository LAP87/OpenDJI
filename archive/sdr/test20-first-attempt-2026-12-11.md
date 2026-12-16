# TEST20 first attempt

> Archived — superseded by [Corrected TEST20](../../findings/sdr/dump-engine-decimation.md#corrected-test20) (2026-12-12).
> The original report follows, including its correction notice.

[Archive register](../README.md) · [Original report, §17](../../findings/sdr/analog-intake-chroma-snr.md#17-gap-tolerant-flywheel-first-attempt-offline-2026-12-11)

## 17. Gap-tolerant flywheel: first attempt, offline (2026-12-11)

> **Superseded:** the first TEST20 compared two effectively contiguous feeds
> and indexed interleaved IQ incorrectly. See [the corrected offline experiment](../../findings/sdr/dump-engine-decimation.md).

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
