# App Liveview / DJI Fly Share — can analog video be streamed out?

**Status: ⚠️ static RE of N3 `0900` + G3 `1400` configs/decomps, plus third-party
live measurements on N3 (`E420Z` reference tree in the local archive). No live
DJI Fly or Wi-Fi-share run on our G3/N3 units yet.**

Question: while the goggles display internal Sparrow2 analog video on G3/N3,
can the stock **DJI Fly "Share Liveview"** (USB AOA) or **G3 Wireless Streaming**
(Wi-Fi share) carry that analog picture to the phone?

**Short answer:** the outgoing pipelines both read the **LCDC writeback**
channel (`zv900_liveview_lcdc_chn`), and our analog mods draw into the GRAP0 UI
dmabuf that the LCDC composes, so the analog picture *should* be in the stream
without touching the encoder. The blocker is not video capture: it is a
**dji_sys gate** that only runs app liveview when the O4/SDR link is up
(`sdr_state == 4`) **and** the DJI Fly app is online. Analog mode has no O4 link,
so the stock app path stays off. The factory test properties start the media
pipeline but deliberately skip the USB send to the phone.

---

## 1. Two outgoing paths

| Path | Models | Source | Encoder / transport | Config proof |
|---|---|---|---|---|
| **App liveview** (DJI Fly over USB-AOA) | N3 & G3 | `zv900_liveview_lcdc_chn` | N3: recorder module `RecordStreamSink`; G3: `LiveviewObjectApp` (`app_liveview_pipe.json`), vc8000e H.264 1080p, 10 Mbps | `dji_media_service.json` `app_liveview.supportable=true`; N3 `implement_in_rec_module=true`, G3 `false` |
| **Wi-Fi share / Wireless Streaming** | **G3 only** | `zv900_liveview_lcdc_chn` (or pigeon raw when source type 0) | `wifi_share_pipe.json` → `OMX.dji.iv_renderer.yuv.wl_encode` → WLM/WMS Wi-Fi (`wifi_share_cfg.json`, `ZV902_lv_venc_period_gdr.json`, ≤18 Mbps) | G3 `wifi_share.supportable=true`, `wifi_share_cfg.json` present, `wlm_cfg.wifi_enable=1`; N3 `false`, no config, `wifi_enable=0`, no `wlan0` |

N3 has no Wi-Fi share at all (`wlm_cfg` `wifi_hw_attach=0`; the N3 reference
measurement saw only `lo`/`rndis0`). N3's only stock phone path is USB AOA app
liveview. G3 additionally exposes `MEDIA_MESSAGE_ID_C_SET_WIFI_SHARE_STATE`
(`0x3e`) in `LiveviewWorkMode`, whose state `this[0x1e0]` starts/stops
`LiveviewObjectWifi` via `dealWithWifiShareAndAppLiveviewStateChange()`.

## 2. Why the analog picture is in the shared source

### `zv900_liveview_lcdc_chn` is the composited screen, not the O4 stream

```
display planes (GRAP0 UI dmabuf + VIDEO0 / OSD)
        │  LCDC composition
        ▼
lcdcwb_pipe.json:
  OMX.dji.video_reader.lcdc   (libOmxLcdcWBSource, /dev/dji_display)
      acquires plane class 3 = WRB (plane id 7)
      duss_hal_display_wait_sync_signal / push_frame  (hardware writeback)
        │
  OMX.dji.camera_2d.yuv → OMX.dji.iv_renderer.yuv.mdc_sender
        │  URL set at runtime by MdcParamsGenerator::lcdcChannel()
        ▼
  mdc channel  zv900_liveview_lcdc_chn
        │
        ├─ app_liveview_pipe.json / N3 recorder RecStreamSink
        │      → OMX.dji.video_encoder.avc.vc8000e (1080p H.264)
        │      → OMX.dji.iv_renderer.avc.mdc_sender → zv900_app_liveview_chn
        │      → dji_sys mdc receiver → usbsocket_send (USB AOA) → DJI Fly
        │
        └─ wifi_share_pipe.json (G3)
               → OMX.dji.iv_renderer.yuv.wl_encode → WLM/WMS → Wi-Fi → DJI Fly
```

- `LiveviewObjectLcdc::start()` loads `/system/etc/lcdcwb_pipe.json` and calls
  `setNodeUrl()` with `MdcParamsGenerator::lcdcChannel()` =
  `{"type":…,"name":"zv900_liveview_lcdc_chn","device":"local_mdc","channel_id":1}`.
- `libOmxLcdcWBSource.so` acquires display plane class **3** (WRB) and pushes
  frames; `duss_hal_display_push_frame` drives the LCDC writeback.
- On N3/G3 the analog display path (`mod_sdr_view` / `mod_analog_menu` +
  `mod_display_hook`) writes the 640×360 canvas into the live 1920×1080 GRAP0
  dmabuf(s) and re-pushes the UI plane. That is a normal UI-plane framebuffer,
  so it is part of the LCDC composition that WRB captures.
- The E420Z N3 reference measurements confirm the source live: `OMXLcdcWBSource`
  reported **60.02 fps** writeback continuously with no phone connected, and a
  reader on `zv900_app_liveview_chn` got **1080p60 H.264** containing the real
  goggles UI (not black frames). The same reference notes that the writeback
  carries the UI/composited plane, while the `extra_blending` PC-video plane is
  not in it under the release-fork child.

### Caveat: `kStreamSourceType` must be 1 (LCDC)

`LiveviewWorkMode::setStreamSourceType()` has two sources:

| `streamSourceType` | App/Wi-Fi source channel | Record channel | LCDC writeback |
|---|---|---|---|
| **1** (normal, default on read failure) | `zv900_liveview_lcdc_chn` (channel id 0) | lcdc | started |
| **0** (raw/clean liveview) | `zv900_liveview_pigeon_chn` (channel id 1, decoded O4 stream) | pigeon | stopped |

So with source type 0 the analog GRAP0 overlay would **not** be in app
liveview/Wi-Fi share; only the (dead) O4 decoder channel would be. Type 1 is
what starts `LiveviewObjectLcdc` and feeds the UI-composited channel. Verify
with `dji_media_server` logcat: `Set streamSource type(1)…` and
`Set liveview app mdcSrc channel id(0) succeed`. Virtual liveview temporarily
switches to 0 and restores 1; analog mode does not set virtual liveview.

### Correction to an earlier note

The 2026-12-11 ledger entry called `/etc/app_liveview_pipe.json` the goggles UI
liveview pipe and said `zv900_liveview_lcdc_chn` was fed by the WLM relay. That
is wrong:

- The **local display** pipe is `/etc/latency_first_lvpipe.json`:
  `OMX.dji.video_reader.wlvdec` → `video_splitter` → `iv_renderer.yuv.extra_blending`
  + `camera_2d` → `mdc_sender`, with `zv900_liveview_pigeon_chn` (G3 also
  `liveview_wlvdec_chn`). That is where the WLM/die liveview relay ends up.
- `/etc/app_liveview_pipe.json` is the **phone share** pipe, fed by
  `zv900_liveview_lcdc_chn` from the LCDC writeback.

## 3. The real blocker: `dji_sys` app-liveview gate

`dji_sys` owns the USB app-liveview state machine
(`app_liveview_sm_controller`, task `controller_task`). It is identical in
structure on N3 `0900` and G3 `1400`:

| Flag | N3 `0900` | G3 `1400` | Meaning |
|---|---|---|---|
| SDR state | `DAT_002a23f8` | `DAT_002ab598` | polled every 200 ms by `sdr_state_listener`; true iff its `duss_event` query to `0x0e00` returns state byte **4** (link/stream state) |
| DJI Fly online | `DAT_002a23f9` | `DAT_002ab599` | DUSS notifier `app_dji_fly` peer `0x0200`, cmd `0x1b`, device_status `0x11` (online) vs `0x22/0x33` (offline) |
| Test mode | `DAT_002a5cee & 1` | `DAT_002aee82 & 1` | set by `test.applv.enable=1` |
| Active | `DAT_002a23fa` | `DAT_002ab59a` | state-machine active |

State-machine rule:

```
ON  = (SDR_state && DJI_Fly_online) || (test_mode && test.applv.func.on == 1)
OFF = (!SDR_state || !DJI_Fly_online) || (test_mode && test.applv.func.on == 0)
```

Then `zv900_sm_app_liveview_on()` checks `usbsocket_is_conn()` unless test mode is
on, opens MDC receiver on `zv900_app_liveview_chn`, and
`mdc_receive_callback()` forwards frames with `usbsocket_send()` (AOA bulk
transport to the phone). **In test mode (`test.applv.enable=1`) the callback
skips both the phone check and `usbsocket_send` — it only counts frames for the
factory FPS test (`stream statistic : pkg_cnt … avg_fps 60.01`).**

Consequences:

- **Analog mode has no O4 link**, so `sdr_state_listener` does not see state 4;
  the normal app-liveview state never turns on. The gate is not "O4 recording",
  it is the **O4/SDR link state + DJI Fly app online** pair.
- The factory test properties (`test.applv.enable=1; test.applv.func.on=1`)
  start the media/encoder path and let you tap `zv900_app_liveview_chn` from
  inside the goggles (this is what the E420Z N3 stream tool does), but they do
  **not** send to the phone — that is why "it doesn't respond as is".

## 4. What is feasible

### A. Stock DJI Fly app via USB AOA (N3 & G3) — feasible with a `dji_sys` gate bypass

Keep `test.applv.enable=0` (so real `usbsocket_send` runs), make `dji_sys`
believe the SDR is linked (force the SDR-state flag / return state 4 to the
periodic query) and that DJI Fly is online (real phone or the `0x0200/0x1b/0x11`
notification). Ensure `streamSourceType=1` and the LCDC-WB / app-liveview
encoder pipeline is running. Then the stock path
`LCDC WB → zv900_liveview_lcdc_chn → vc8000e → zv900_app_liveview_chn → USB AOA → DJI Fly`
carries the analog picture (plus any UI/OSD in GRAP0).

Injection options: LD_PRELOAD/`mod` in `dji_sys` (N3: root `su:s0` can restart
or preload it; G3: `dji_services` is LSM-hidden from `su:s0`, so a service-context
entry is required), or an on-device patch of the state flags/controller branch.
This is the only route that makes the stock DJI Fly app display the analog feed
by itself.

### B. Tap `zv900_app_liveview_chn` and stream to PC/phone yourself (N3 proven)

The E420Z N3 reference does exactly this (`mods/h264/videoout.c`, MIT-style
reference tree; AGPL tinkerglass is not used): preloaded into `dji_glasses`, it
opens `OMX.dji.video_reader.avc.mdc` on `zv900_app_liveview_chn`, prepends the
40-byte vc8000e SPS/PPS, and serves Annex-B H.264 over **TCP 5571** on RNDIS
(`192.168.60.2`). Measured 1920×1080, ~59–60 fps, ~2–10 Mbps, no re-encode.
The app-liveview encoder runs continuously in liveview workmode (independent of
a phone), and the channel already has the analog/UI composite as long as source
type is 1.

G3 has the same `OMX.dji.video_reader.avc.mdc`, `libOmxMdc*`, `libmdc*`,
`app_liveview_pipe.json` sink/source names and `zv900_app_liveview_chn`, so the
same tap should port; live verification on G3 is still open (need to check
whether G3 needs the Wi-Fi share state off / a liveview start message to keep
`LiveviewObjectApp` producing the channel).

This route does not use DJI Fly's own protocol, but it gives the actual goal
(share the flight with friends) via any browser/phone/PC connected over RNDIS or
ADB forward, and can feed RTMP/RTSP/recordings.

### C. G3 Wireless Streaming via Wi-Fi — plausible, G3 only, unproven

For G3, toggling `wifi_share` state (`C_SET_WIFI_SHARE_STATE` 0x3e, or the
factory `test_binder` command `liveview_wifi_share_enable_state 1 1`) starts
`LiveviewObjectWifi`, whose `wifi_share_pipe.json` also reads
`zv900_liveview_lcdc_chn` → `wl_encode` → WLM/WMS. The analog GRAP0 overlay
should therefore appear in the Wi-Fi stream to DJI Fly too, but the Wi-Fi/WMS
handshake and whether `wifi_share` runs while the SDR link is absent in analog
mode need a live test. N3 cannot do this (not supported, no config, no WLAN).

### Bonus: DVR

`recorder_cfg.json` `RecSrc` also reads `video_reader.mdc` on
`zv900_liveview_lcdc_chn`; normal DVR recording of the screen would likewise
capture the analog overlay. (The current analog menu's REC request is still
unwired — separate gap.)

## 5. Live verification checklist

1. Run analog display normally; collect `dji_media_server` logcat:
   `[FPS] lcdc write back`, `Set streamSource type(1)`, `Set liveview app mdcSrc
   channel id(0)`, `Set livestreaming … app liveview`.
2. N3: set `test.applv.enable 1; test.applv.func.on 1`, then attach a second
   reader (`OMX.dji.video_reader.avc.mdc` on `zv900_app_liveview_chn`) or reuse
   the reference 5571 mod; verify the decoded frame shows the analog canvas, not
   the stock wallpaper.
3. N3/G3 phone path: with the phone in AOA accessory mode and DJI Fly open,
   bypass only the SDR-state gate in `dji_sys` (keep test mode off); expect
   `Mobile phone connect`, `mdc create receiver succeed`, `stream statistic` and
   visible analog video in DJI Fly. Measure glass-to-phone latency and CPU on
   CPU1+2.
4. G3 Wi-Fi: enable wireless streaming / `wifi_share_state`; confirm
   `wifi share pipe succeed` and analog picture in DJI Fly; try in analog mode
   with no O4 link.
5. Repeat with `kStreamSourceType=0` as a negative control (should show raw
   pigeon channel / nothing, not the analog overlay).

## 6. Sources

- `/system/etc/app_liveview_pipe.json`, `lcdcwb_pipe.json`,
  `latency_first_lvpipe.json`, `wifi_share_pipe.json`, `wifi_share_cfg.json`,
  `recorder_cfg.json`, `dji_media_service.json`, `wlm_cfg.json`, `wlm_cfg` G3
  (`zv300-0900` and `fw-1400zv902` rootdumps).
- `libOmxLcdcWBSource.so` decomp (`OMXLcdcWBSource`, `acquire_plane(…,3,…)`,
  WRB frame callbacks); `libWorkModeLiveview.so` decomp
  (`LiveviewObjectLcdc::start`, `MdcParamsGenerator::lcdcChannel/pigeonChannel`,
  `setStreamSourceType`, `dealWithWifiShareAndAppLiveviewStateChange`,
  `_processMessage` 0x3d/0x3e/0x14/0x15); `libapp_util.so`
  `MediaServiceManager::getStreamType/setStreamTypeSynchronously`.
- `dji_sys` decomp N3 `0900` (`product.c` `app_liveview_sm_controller`,
  `zv900_sm_app_liveview_on`, `mdc_receive_callback`, `app_dji_fly_state_listener`,
  `sdr_state_listener`, `sys_platform_zv900_post_init`) and G3 `1400`
  (`sys_platform_zv902.c`, same functions/globals).
- E420Z reference tree (local archive, read-only):
  `DJI-GOGGLE-N3-ADB-ROOT-SHELL-APP/docs/VIDEO-OUT.md`, `GSTREAM.md`,
  `LIVEVIEW-SHARE.md`, `mods/h264/videoout.c` — live N3 measurements of LCDC
  writeback 60 fps and the `zv900_app_liveview_chn` TCP 5571 tap.
