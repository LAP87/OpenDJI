# sdr-view — ODJI Live Sparrow2 RF Spectrum / Analog Video Overlay

Companion `odji-mods` module for DJI Goggles N3/G3 that renders the live 640×360
ARGB canvas produced by `sdr/s2_sdr_daemon` directly into the 1920×1080 ARGB
display dmabuf surfaces (2× centered 1280×720 with cyan frame).

The daemon now has a **sticky video** state: once the FM-CVBS demod produces a
field, it keeps publishing the analog video canvas (last frame, with `HOLD` in
the HUD during a transient unlock) instead of flashing back to the spectrum /
meters canvas.  Channel/search/digital changes reset the state, so a new tune
shows the scanner until it locks again.

The viewer polls at **60 Hz** (16 ms) and the daemon's canvas floor is now
16 ms, so the analog stream is not throttled to 33 Hz.  The mod version is
`0.2.0`; the sticky decision is tested in `sdr/test_video_state.c`.

## Zero-Collision Coexistence with `analog-menu` & `menu-inject`
- Never calls `odji_display_hook_set_pre_push` (owned exclusively by `mod_analog_menu.so`).
- Automatically pauses whenever `/data/local/tmp/odji/analog-on` is present so the
  ODJI Analog settings menu draws cleanly with zero flicker.
- Monitors `/dev/input/event0` and `event3`: holding **BACK (>1.2 s)** toggles
  `/data/local/tmp/odji/analog-on` directly from the goggles buttons (in addition to
  clicking the native **"ODJI"** sidebar row injected by `mod_menu_inject.so`).

## Build & Host Test
```sh
cd mods/mods/sdr-view && ./test_host.sh
cd mods/mods/sdr-view && ./build.sh
```

## Optional per-field trace

For a local bench session create an empty `field-trace-on` marker in
`/data/local/tmp/odji` before viewer startup. Archive any previous
`field-trace.csv` first. The worker samples the marker once, buffers up
to 1,800 instrumented canvas events in RAM and writes the CSV once,
at capacity or on clean worker exit. Existing files are never replaced.
Remove the marker before the next normal start. An abrupt exit can lose
the in-memory trace.

After retrieving the CSV, run `python3 sdr/n3_field_trace.py field-trace.csv`
from the repository root. The viewer records the decoder epoch, field ID,
canvas construction timestamp, repush return timestamp and status. Both
timestamps use the low 32 bits of monotonic microseconds. The analyzer
handles wrap, counts repeats, skipped IDs and failures separately, and
flags ages above one NTSC period. Age excludes the time before canvas
construction. Repush success cannot verify panel scanout or source uniqueness.
