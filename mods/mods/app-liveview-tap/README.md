# `app-liveview-tap` — read-only tap of `zv900_app_liveview_chn`

OpenDJI mod (MIT, original clean-room code) that reads the stock app-liveview
H.264 stream directly from `dji_media_server` through
`OMX.dji.video_reader.avc.mdc` and serves Annex-B H.264 on **TCP 5571**. No
DJI Fly app, no re-encode, no pipeline start/stop, no `/system` or `/vendor`
writes.

Facts come from the MIT E420Z N3 reference (`docs/GSTREAM.md`,
`docs/VIDEO-OUT.md`, `mods/h264/videoout.c`), the G3 `third-eye` hardware
capture (`PROTOCOL.md` §5, `pryer/h264.py`), and read-only G3 checks recorded
in `analysis/subagents/applv-tap.md`. No AGPL code is copied.

## What it does

```
dji_media_server (existing, untouched)
  zv900_liveview_lcdc_chn -> vc8000e (app_liveview_pipe.json)
        -> OMX.dji.iv_renderer.avc.mdc_sender -> zv900_app_liveview_chn
                                                     |
  mod_app_liveview_tap.so (in dji_glasses)            v
    OMX.dji.video_reader.avc.mdc (ContentURI JSON, read-only)
      -> 512 KiB drop-to-newest ring
      -> SPS/PPS prefix + wait-for-key / resume-at-IDR
      -> TCP 5571 (one client) Annex-B H.264
```

- Armed by `/data/local/tmp/odji/app-liveview-tap-on`; removes the listener and
  closes the OMX component when that file is removed.
- Log: `/data/local/tmp/odji/app-liveview-tap.log`.
- Stats: `/data/local/tmp/odji/app-liveview-tap.stat`
  (`armed=1 client=1 frames=... bytes=... dropped=... sent=... sps=... pps=...
  idr=... slices=... aud=... profile=n3|g3|stream|custom`).
- Channel JSON:
  `{"channel_id":1,"device":"local_mdc","name":"zv900_app_liveview_chn","type":0}`.
- Optional header override: put raw Annex-B SPS+PPS (<= 64 bytes) in
  `/data/local/tmp/odji/app-liveview-tap.header` before arming. If the OMX
  reader exposes SPS/PPS in-band, the mod captures them and uses them as
  `profile=stream`.

## SPS/PPS profiles

Both built-ins are H.264 High profile (100), level 5.2 (52), 1920x1080,
4:2:0, same PPS `68 ee 3c b0`; only the SPS VUI timing differs:

| Profile | Bytes | SPS | PPS | SPS VUI fps | Source |
|---|---|---|---|---|---|
| N3 (`e3t_zv300`) | 40 | 28 | 4 + 2 start codes | 60 fps | E420Z N3 hardware measurement |
| G3 (`e3t_zv902`) | 39 | 27 | 4 + 2 start codes | 30 fps | third-eye G3 hardware capture; matches G3 log `EXTRA SIZE:39` |

Hex:
```
N3  00 00 00 01 67 64 00 34 ac 4d 00 f0 04 4f cb 35 01 01 01 40
    00 00 03 00 40 00 00 1e 03 c7 0c a8
    00 00 00 01 68 ee 3c b0
G3  00 00 00 01 67 64 00 34 ac 4d 00 f0 04 4f cb 35 01 01 01 40
    00 00 fa 00 00 3a 98 03 c7 0c a8
    00 00 00 01 68 ee 3c b0
```

The mod picks G3 for `ro.product.name` containing `zv902`, otherwise N3.
G3 `app_liveview_pipe.json` caps at 20 Mbit/s; the G3 38460 logs show the
encoder configured `FPS: 30000/1000` (SPS 30 fps) but actually submitting
~44.7 fps from the 50 fps LCDC writeback. N3 was measured at 59–60 fps. Host
players should set the raw H.264 input framerate explicitly when remuxing.

Note: G3's separate `wifi_share_pipe.json` / `libwl_codec` encoder is another
stream (and its SPS can differ); do not use its header for this channel.

## Build / test

```sh
cd mods/mods/app-liveview-tap
./test_host.sh                 # x86-64: headers, NAL scan, config extract,
                               # ring, stats, fake OMX reader
./build.sh                     # aarch64/bionic via NDK or Docker image
                               # default OUT=../../build
# or: OUT=/tmp/applv ./build.sh
```

`./test_host.sh` passes on the host; `./build.sh` produces an aarch64 Android
28 shared object exporting `odji_mod_entry` (NEEDED `libdl.so`, `libc.so`).

This mod is not yet added to the tracked `mods/Makefile` / `mods/manifest.toml`
(kept out to avoid modifying existing tracked files). Install the built
`mod_app_liveview_tap.so` into the ODJI loader's mod directory with the rest
of the mod set; `mod.json` is present for `install_mods.py` if the build
artifact is placed in `mods/build/mod_app_liveview_tap.so`.

## Live use (owned test device only)

1. Ensure the stock `dji_glasses` UI is running with this mod loaded
   (`grep app-liveview-tap /proc/$(pidof dji_glasses)/maps`).
2. Confirm the stock app-liveview pipeline is producing frames: G3 logcat
   shows `OMXMdcSource ... [Graph19]` / `OMXVC8000Enc ... [Graph19]`; on N3
   use `test.applv.enable=1; test.applv.func.on=1` if it is not already
   running.
3. Arm: `mkdir -p /data/local/tmp/odji; touch /data/local/tmp/odji/app-liveview-tap-on`.
4. Check `/data/local/tmp/odji/app-liveview-tap.stat` and
   `app-liveview-tap.log`; connect with `adb forward tcp:5571 tcp:5571` or,
   where RNDIS is up, `192.168.60.2:5571`.
5. Play/record raw H.264, e.g. `ffplay -f h264 -framerate 60 tcp://127.0.0.1:5571`
   (N3) or `-framerate 45` (G3, ~44.7 fps actual).
6. Disarm: `rm /data/local/tmp/odji/app-liveview-tap-on`. Remove any optional
   `.header` file and check `armed=0`.
