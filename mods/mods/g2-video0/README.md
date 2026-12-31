# `mod_g2_video0` — Direct `VIDEO0` Hardware Plane Renderer for DJI Goggles 2 (`ZV900`)

Renders the live 640×360 ARGB canvas from `/data/local/tmp/odji/sdr-canvas.shm`
directly onto the Goggles 2 hardware **`VIDEO0` plane (`plane_id = 4`,
`1920×1080` NV12 with a 2048-byte row stride)** underneath the stock Embedded
Wizard `GRAP0` OSD/UI layer.

## NV12 with a 2048-byte stride

The G2 VIDEO0 kernel path requires a 256-byte aligned stride.  A 1920×1080
NV12 allocation from `fb_mem_alloc_with_info()` normally gets a 1920-byte luma
stride, which the kernel rejects (`stride not aligned to 256: 1920`).  The mod
therefore requests a 2048-wide NV12 frame (`DUSS_PIXFMT_YUV8_SP420_YUV`, id 2,
looked up by name with a `2` fallback).  `fb_generate_frame_info()` sizes the
ION buffer and descriptors for `stride=2048` (`2048×1080×3/2 = 3.3 MB`), then
the mod rewrites the frame's visible width field back to 1920 before pushing.
The kernel accepts the first VIDEO0 frame with no stride error.  This writes
3.3 MB per frame instead of 8.3 MB for the earlier ARGB8_I32 fallback; the ARGB
helpers remain in the source only for host tests/compatibility.

## How it works

1. Waits for `mod_display_hook.so` to capture the active `display_handle` via
   `odji_display_hook_get_handle()`.
2. Resolves `libduml_fb.so` (`fb_pixfmt_get_id_by_name`,
   `fb_mem_alloc_with_info`, `fb_mem_free`) and `libduml_hal.so`
   (`duss_hal_display_aquire_plane`, `release_plane`, `plane_blending_set`,
   `register_frame_cycle_callback`, `register_vsync_callback`).
3. Allocates three `1920×1080` NV12 ION frames with 2048-byte stride (requested
   as width 2048, visible width patched to 1920) and acquires `VIDEO0`
   (`plane_id = 4`).  The stock `dji_glasses` launch path does not always
   initialise `fb_ion`; if the first allocation fails the mod retries once
   after an on-demand `fb_mem_init()` (verified live `rc=0`).  The allocation is
   tried as-is first so an already-initialised stock UI is not re-initialised.
4. Full-frame path: polls `hdr.seq`, snapshots the 640×360 canvas, skips a
   field whose right half is essentially black while its left half carries
   picture (`g2v_field_half_black`, transient partial-field guard), scales
   `640×360 → 1920×1080` NV12 with the row-range scaler
   (`g2v_scale_3x_nv12_rows`), and pushes with
   `odji_display_hook_push_direct(4, &fb)`, keeping at most two frames
   queued (one displaying plus one pending) when the frame-cycle callback is
   available.  The queue test runs before the canvas is read, so a field that
   arrives while two frames are queued waits for the next pop. On AArch64
   the default scaler processes eight source pixels per row in each pair.
   The optional wide scaler processes sixteen and uses 16-bit chroma sums.
5. Rolling-strip mode (opt-in: the daemon advertises the appended
   `ODJI_CANVAS_STRIP_FEATURE` only when started with `--strips 4|6|8`, and
   the frame-cycle callback must be registered): merges only covered canvas
   rows from validated per-band descriptors into a persistent shadow canvas,
   marks even-row pairs dirty, and scales only dirty row ranges into the next
   free NV12 buffer (`g2v_scale_3x_nv12_rows`).  Strips are coalesced into up
   to two app-queued frames across the three buffers (one active/displaying
   frame plus one pending frame), matching the VOP kernel's newest-queued-frame
   selection and frame-cycle buffer-release callbacks.  A queued/displayed
   buffer is never written.  Uncovered rows retain the previous field until
   field-end repair bands arrive.  The legacy full-frame seqlock still exposes
   only complete fields to old readers.  The half-black guard is currently
   applied on the legacy full-frame path only.

The daemon now defaults to **no strips** (`--strips 0`, full-frame) and
`temporal off hold off`; strips and temporal filtering are opt-in.

## Runtime flags (`/data/local/tmp/odji/`)

| File | Effect |
|---|---|
| `g2-video0-off` | Pause `VIDEO0` pushes without unloading the mod. The flag is sampled every 200 ms and holds in between; the log records `VIDEO0 pushes paused/resumed`. The UI hold taken for the video plane is not released while paused (not exercised on hardware). |
| `g2-video0-nostrip` | Force the legacy full-frame snapshot path |
| `g2-video0-wide` | Select the 16-pixel AArch64 NV12 scaler for full frames only. Remove the flag to restore the baseline. See the [cadence test](../../../docs/guides/g2-display-cost.md). |
| `g2-video0-inplace` | Experimental strip-mode pipeline: latch one persistent VIDEO0 buffer and write only changed bands in place (scanline-window guarded). Logs `strip inplace` with `dirty_pairs`/`scale_us`; the opt-in strips-8 strict gate passed live with this flag, but the default remains full-frame pending further latency work. |
| `g2-video0-pace` | Enable pre-latch panel pacing; optional integer lead time in µs (default `2500`, range 500..10000). Uses the measured G2 vsync period (nominal ~9.992 ms / 100.079 Hz, but a live 2026-12-27 session measured ~16.685 ms / 59.94 Hz after stock `OMX.dji.iv_renderer` called `simple_panel_refresh_diff_vfp vfp:48`; `g2v_period_est_us` accepts 8–25 ms) and a 1000 µs guard before the frame-update IRQ (500 µs before vsync). The period is a running average of recent vsync intervals (`g2v_period_track`: one odd interval is ignored, two that agree restart the average), so it follows a panel-mode change; the lifetime mean used before did not. The worker scales the free frame before the pacing wait so scaling does not overrun the latch guard; a lead of 1000 µs was too narrow in live tests (missed windows), while 2500–7000 µs landed in the window. |

The worker logs `strip pushed=...` (every 100 pushes) and legacy `pushed=...`
(every 300 pushes) lines with latency, scale/push time, pop count and vsync
period statistics. Strip logs also carry `mono_ms`, `epoch`, `field`,
`fields_done`, `fields_incomplete` and `fail`; changed band descriptors are
applied in `(field_id, revision)` order and a new field is deferred when a
band read is torn. The vsync callback is used for timing
instrumentation/pacing only; it does not change panel timing.

Legacy log fields added for the latency work (all reset at each log line):

| Field | Meaning |
|---|---|
| `age_us` / `avg_us` / `max_us` | Canvas field ready (daemon) → `VIDEO0` push. Stops at the push: it excludes the wait for the panel latch and the scanout. |
| `gate_us=avg/max` | Time a new field waited because two frames were already queued. |
| `vper` | Tracked panel period in µs. |
| `since_vs` | Push time after the last vsync callback, in µs: where in the refresh the pushes land. |
| `est_latch_us=avg/max` | `age_us` plus the arithmetic wait to the first vsync more than 500 µs after the push. The 500 µs frame-update offset comes from static analysis; this is an estimate, not a panel measurement. |
| `skip` | Canvas field ids (`reserved[1]`, the demodulator's field counter) that never reached the panel: fields the daemon withheld plus fields this loop skipped. |
| `fail` / `hb` | Failed pushes / fields skipped by the half-black guard. |
| `wide` / `samples` | Active full-frame scaler and number of frames in the cost window. Changing the scaler resets this window. |
| `snap_us` / `scale_window_us` | Mean/maximum time in microseconds spent on the successful snapshot and on scaling, respectively. |

The full-frame log also reports cumulative successful submissions (`push_ok`),
the low 32 bits of monotonic milliseconds (`mono_ms`) and the daemon
`epoch`. These three values persist across log windows.

The strip log carries `vper` as well.  In strip mode `age_us` is the time
since the previous push when newer strips were already waiting at that push
(0 otherwise); it is not measured from the daemon's ready timestamp and is
not comparable with the legacy figure.

## Build & Host Test

```sh
cd mods/mods/g2-video0
./build.sh
gcc -O2 -Wall -Wextra test_g2_video0.c -o /tmp/test_g2_video0 && /tmp/test_g2_video0
```

The host test covers the legacy ARGB/blend helpers, full and row-range ARGB
scaling with padded strides and alpha forcing, the half-black field guard, NV12
range/geometry helpers with padded 2048-byte stride, row-range strip helper
bounds, strip merge/coverage helpers, per-buffer ledger dirty runs,
panel-pacing window math, the vsync period tracker and the latch-wait
estimate.
