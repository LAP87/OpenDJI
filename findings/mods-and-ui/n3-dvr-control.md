# N3 stock DVR control: RecorderService, NormalRecord and LCDC writeback

Status: **live-verified on Goggles N3 `e3t_zv300`, firmware `01.00.0900`
(build `29024`)**; **same stock recorder interface is present on Goggles 3
`e3t_zv902` (not yet live-tested with this path)**. This page records the
finding only. The ODJI SD Builder implementation (host CLI, on-device helper
and optional `LD_PRELOAD` hook) is documented separately in
[`LAP87/ODJI-sd-builder/docs/DVR.md`](https://github.com/LAP87/ODJI-sd-builder/blob/main/docs/DVR.md).

## 1. Bottom line

The stock N3 DVR can be started and stopped **without an aircraft, motors or
remote controller**, by talking to the media server's binder service
**`RecorderService`** through the stock `libMediaRecorderClient.so` C API. The
client is independent of the stock UI; stopping `dji_glasses` is expected to
work for an analog/Raven session but was not part of the live test below. Record id **0 = `NormalRecord`** writes the ordinary DCF media file on
the SD card. The recorder's source on N3 is the **LCDC writeback** graph, not
the O4 stream directly, so the file contains what the goggles panel actually
composed: VIDEO0 (live/analog video) plus the UI/OSD.

The stock `/system/bin/test_record_client -m 1` binary already exposes the
same path interactively (`1` start NormalRecord, `2` stop, `7` get params,
`x` exit) when run in the `dji_services` domain. It is useful for a
zero-`/vendor` live test; a small helper can call the C API directly instead.

## 2. Recorder interfaces (N3 0900 / build 29024)

### 2.1 `RecorderService` and `libMediaRecorderClient.so`

`dji_media_server` dlopens `libMediaRecorderServer.so`, creates the recorder
server, parses `/etc/recorder_cfg.json`, and registers binder service
**`"RecorderService"`** with `defaultServiceManager`. `libMediaRecorderClient.so`
exports the C client API:

| Symbol | Signature / role |
|---|---|
| `media_recorder_create` | `int create(void **handle, client_cfg *cfg)`; `client_cfg` is 48 bytes: `+0x00 int32 type` (1 = `client_gui`), `+0x08/10/18/20` callbacks, `+0x28` context |
| `media_recorder_destroy` | `int destroy(void *handle)` |
| `media_recorder_start` | `int start(void *handle, int record_id)` |
| `media_recorder_stop` | `int stop(void *handle, int record_id)` |
| `media_recorder_get_param` | `int get_param(void *handle, media_rec_param *p)` |
| `media_recorder_set_param` | `int set_param(void *handle, media_rec_param *p)` |

`media_rec_param` is 600 bytes:

- `+0x00` u32 mask, `+0x04` s32 record id
- `+0x08` dev index (`mask 0x2`), `+0x0c` file type (`0x4`), `+0x10` state (`0x1`)
- `+0x18/0x20` u64 current/split time (`0x8`)
- `+0x28/0x2c` width/height (`0x20`)
- `+0x30/0x34` fps numerator/denominator (`0x40`)
- `+0x38` bitrate (`0x80`), `+0x3c` volume (`0x100`), `+0x40` max duration (`0x200`)
- `+0x44` video channel (`0x800`), `+0x48` audio channel (`0x1000`)
- `+0x50` venc type (`0x400`)
- `+0x54` char record path[256] (`0x10`)

State values: `0` loaded, `1` idle, `2` starting, `3` recording, `4` stopping.

Record IDs follow `/etc/recorder_cfg.json` order:

| id | Type | Behaviour |
|---:|---|---|
| 0 | `NormalRecord` | Writes stock DCF media on the SD master (`/mnt/media_rw/sdcard0/...` on stock N3; on our SD OS `/mnt/media_rw/sdcard0 -> emulated` maps to `N3VIDEO`) |
| 1 | `BackgroundRecord` | Shares the graph but selects the internal/eMMC-typed storage (`/mnt/media_rw/emulated` on stock layout); avoid for SD recording |
| 2 | `3DVideoRecord` | Disabled in N3 `recorder_cfg.json`; not created |
| 3 | `RecordStreamSink` | Shares NormalRecord graph; no file writer found |

N3 `recorder_cfg.json` is `IsVideoOnly: true`; the output is H.264 video with
no audio. NormalRecord chooses the DCF path
`/mnt/media_rw/sdcard0/DCIM/###MEDIA/DJI_####.MOV` (observed on
`100MEDIA/DJI_0002.MOV`). The media server requires the selected storage to be
mounted with status 1 or 7 and nonzero free space, and updates the stock media
file counter (`/data/media_file2_setting.json`).

### 2.2 Listener collision with `RecordManager`

`MediaRecorderClient` registers its binder listener under the fixed name
`"client_gui"`. Stock `dji_glasses` also uses that name through
`RecordManager` in `libapp_util.so`. `MediaRecorderServer::registerListener`
replaces an existing listener with the same name. A standalone client
therefore displaces the stock UI's recorder callbacks while it is connected
and after it exits until `dji_glasses` is restarted. For a long-lived UI
integration, drive the existing `RecordManager` singleton in `dji_glasses`
instead.

`RecordManager` symbols and field offsets are shared with G3 1600:
`getInstance`, `startRecord`, `stopRecord`, `getRecState`, `getInitState`,
`getGogglesRecordID`, `setGogglesRecordID`; handle at `rm+0x18`, record id at
`rm+0x2c`, `mInstance` singleton.

### 2.3 Domain and SELinux

`dji_media_server` and `dji_glasses` run in `u:r:dji_services:s0`.
`dji_services` is allowed to find `default_android_service` (the binder class
of unlisted `RecorderService`) and call/transfer `dji_domain` binder. Root ADB
(`u:r:su:s0`) lacks `default_android_service` find, so the client must run in
`dji_services` (or via a preload inside `dji_glasses`). On permissive SD OS
the su restriction is bypassed, but that is not the stock/Enforcing contract.

### 2.4 Thumbnail encoder dependency

NormalRecord requests a JPEG thumbnail. The graph includes
`OMX.dji.thumb_nail_gen.jpeg` / the VSI JPEG encoder backed by `/dev/hx280`
(char 10:68, `vc_encoder`/`hx280enc`). If `/dev/hx280` is absent, the
thumbnail generator fails, `OMXFFmuxer` reports `ThumbNail is incomplete`
(`thumbnail required 1 recorded 0`) and **removes the finished file as
incomplete**. Stock `/system/bin/product_config.sh` loads
`vc_encoder_pm_jpeg.ko`, `codec_pm.ko`, the `codec_*` modules, then
`vc_encoder.ko`, then `vc_decoder.ko`; `vc_encoder` depends on `codec_pm`
symbols, so loading `vc_encoder.ko` before `codec_pm.ko` leaves `/dev/hx280`
missing even though encoding itself runs.

## 3. DVR source: LCDC writeback

`recorder_cfg.json` selects the `NormalRecord` source through
`OMX.dji.video_reader.mdc`; the liveview work mode sets the recorder video
channel to `zv900_liveview_lcdc_chn`. The pipe is the LCDC writeback graph:

`OMX.dji.video_reader.lcdc` → `OMX.dji.camera_2d.yuv` →
`OMX.dji.iv_renderer.yuv.mdc_sender` → `zv900_liveview_lcdc_chn`

`libOmxLcdcWBSource.so` acquires the display write-back plane (WRB, plane 7)
and feeds the encoder. This is why a recording contains the **composed panel
picture** (VIDEO0 plus the graphics/OSD layer) rather than a camera-only
stream, and why stopping the stock UI does not necessarily stop a recording
of an analog/Raven/other VIDEO0 session. The stock capture path may sample
alternate panel refreshes (half rate); measured file cadence should be checked
per mode rather than assumed.

## 4. Live verification (N3 0900 / 29024, 2026-12-20)

Environment: permissive N3 SD-card OS (eMMC disabled), stock media server and
`dji_glasses` running, Neo 2 live digital video in the stock UI. No aircraft
motors or remote controller were needed. The stock UI stayed up during this
test (only the client listener was displaced); recording with `dji_glasses`
stopped is a separate integration case for Raven/analog sessions.

- Triggered `NormalRecord` id 0 with `/system/bin/test_record_client -m 1`
  (and independently through the direct `libMediaRecorderClient.so` C API).
- Media server log showed `Start rec with storageDev 0 recPath
  /mnt/media_rw/sdcard0/DCIM/100MEDIA/DJI_0002.MOV`, `ThumbNailGenerator ...
  Enc one frame success`, `Thumbnail record check ... recorded 1`, and
  `Add rec file ... DJI_0002.MOV`.
- Resulting clip: 6,371,352 bytes, SHA-256
  `09b4131c6db459c65d91fa26d523425f12860f4dcc200d5d5cdb952d3d97eb9a`;
  `ffprobe`: H.264, 1920×1080, 30/1 fps, 137 frames, 4.57 s, video only.
- A frame extracted from the clip shows the live Neo 2 feed and the stock OSD
  (not a black frame or UI-only capture).
- A first attempt on an SD OS whose init loaded `vc_encoder.ko` before
  `codec_pm.ko` produced the expected encoder output but no final file: the
  missing `/dev/hx280` caused `OMXFFmuxer` to delete `DJI_0002.MOV` as
  `ThumbNail is incomplete`. After loading `vc_encoder` in the stock order,
  the same trigger finalized the clip normally. This module-order failure is
  an SD-OS integration issue, not a stock N3 behaviour.

## 5. Goggles 3 applicability

The same stock recorder surface exists on G3 (`e3t_zv902`, tested
`01.00.1600` / build `38460` binaries):

- `libMediaRecorderClient.so` exports the same `media_recorder_*` symbols.
- `libapp_util.so` exports the same `RecordManager` symbols; the G3 1600
  binaries use the same `media_rec_param` 600-byte layout and
  `RM_HANDLE=0x18` / `RM_ID=0x2c` offsets (Tinkerglass's G3 analog mod drives
  the same stock recorder through `RecordManager`).
- `/system/bin/test_record_client` exists with the same interactive
  commands; `/etc/recorder_cfg.json` has `NormalRecord` enabled; `/dev/hx280`
  exists on the live G3.
- G3 `recorder_cfg.json` enables different additional recorders (`3DVideoRecord`
  true, `RecordStreamSink` false) than N3, so record-id and output-policy
  checks must remain profile/config driven.

Therefore this is **not N3-only**; G3 is a compatibility candidate with the
same API. `libMediaRecorderClient.so` and `libMediaRecorderServer.so` are
byte-identical between G3 1400 and 1600, and G3 1400 has the same
`RecordManager` layout/symbols despite a different `libapp_util.so`. A quick
G3 1600 stock Enforcing attempt from root ADB (`su:s0`) reached the library but
got `RecorderService unavailable (ret -1004)`: `MediaRecorderClient::start()`
returns success even when its `RecorderService` lookup fails, and `su:s0` has
no `service_manager find` for `default_android_service`, so the binder handle
stays NULL. That is the expected SELinux domain boundary, not an API gap.
No live G3 recording test has been run yet with our tooling; the recommended
minimal live test is a G3 second-sight SD OS (Permissive, eMMC disabled,
`sdcard0 -> emulated` on the SD media partition) running the helper from
`/data/local/tmp`, or a `dji_services` hook inside `dji_glasses`; G3 storage
routing and Enforcing hook labels still need confirmation.

## 6. Open questions / limits

- Frame cadence (30 vs 60 fps capture vs stamped frame rate) and duration
  accuracy with stock capture config; `--fps` setter behaviour while idle.
- Safe integration without displacing the stock `RecordManager` listener
  (use an `LD_PRELOAD` hook inside `dji_glasses` or the analog UI's own
  recorder control).
- G3 live test under both stock and SD OS; G2 has a related LCDC-writeback
  recorder config but has not been tested here.
- Whether the stock recorder's thumbnail requirement can be satisfied in an
  SD OS if `/dev/hx280` is intentionally not available; our result is that it
  must be loaded for stock `OMXFFmuxer` to keep the clip.

## 7. Evidence references

- Stock N3 0900 binaries (read-only): `libMediaRecorderClient.so`,
  `libMediaRecorderServer.so`, `libapp_util.so`, `libWorkModeLiveview.so`,
  `libOmxLcdcWBSource.so`, `dji_media_server`, `test_record_client`;
  configs `recorder_cfg.json`, `lcdcwb_pipe.json`, `media_storage_conf.json`.
- G3 1600 binaries: same libraries/`test_record_client`; live read-only
  check of `/dev/hx280` and `/etc/recorder_cfg.json`.
- N3 live logs (2026-12-20): `MediaRecorderServer` / `OMXFFmuxer` /
  `OMXThumbNailGenerator` entries around 16:38–16:40 and 16:51; clip
  `DJI_0002.MOV` (and a shorter `DJI_0003.MOV` from the helper CLI test).
