# O4 Air Unit (`ZA530_LITE`) — liveview codec negotiation and H.264 verification

[O4 research](README.md) · [O4 Air Unit hardware](o4-air-unit-hardware.md) · [Pigeon O3 vs O4 firmware](../sdr/pigeon-o3-vs-o4-firmware.md) · [O3 and O4 compatibility](../firmware/o3-compat-on-goggles.md)

**Scope:** Static analysis of read-only pulls from a retail DJI O4 Air Unit (`ZA530_LITE`, platform `e3t_za530`, `FC8770`, fw `01.00.0400` / internal `10.00.17.07` / build `29696`) and a live RF receive experiment with a rooted DJI Goggles 2 (`ZV900`, `e3t_zv900`, fw `01.12.0000` / build `19109`, `pigeon_za530`), recorded on 2026-12-27 during [issue #103](https://github.com/LAP87/OpenDJI/issues/103). External USB test observations on an O4 Air Unit Pro and O3 Air Unit reported by `mactac` in issue #103 are labeled **EXTERNAL**. Do not extrapolate unverified details to `ZA530_PRO` or other firmware builds.

---

## 1. Summary

- **LIVE + STATIC:** Stock O4 Air Unit (`ZA530_LITE`, `01.00.0400`) genuinely encodes and transmits live over-the-air **H.264** (`1440x1080 @ 30fps`) when commanded via DUSS **`0x09 / 0xfd`** (`_on_event_hdvt_report_gnd_ability`, 26-byte payload `01 02 00 00 00 00` + 20 zero bytes) addressed to **`camera:0` (`0x01`, `dji_camera3`)**. Goggles 2 automatically detected the incoming H.264 SPS NALUs (`codectype: 0`, `fmt=6`), opened `VDEC_CODEC_H264`, and decoded cleanly at `30.00 fps` (`725+` frames).
- **LIVE + STATIC:** Legacy DUSS **`0x08 / 0x41`** (`_on_event_report_decode_ability`) addressed to **`s_to_p_air:0` (`0x0f`, `dji_media_server`)** returns a success ACK (`00 00 00`), but is a **silent no-op**: `LiveviewWorkMode::processMessage` in `libWorkModeLiveview.so` short-circuits `msg_id == 2` straight to `return 0`, and `LiveviewCodecTypeManager::syncGndDecodeAbility` has zero callers.
- **STATIC:** No `0x02`/`0x03` supported-codec bitmask gates the active wireless liveview encoder path (`libdcam_disp_wl.so` / `libwl_codec.so`); those gate on format IDs (`6` = H.264 vs `10` = H.265, accepting `new_fmt <= output_fmt`). The only `0x03` mask is the unreachable `sdr_codec_update_strategy: 3` in `/system/etc/dji_media_service.json`.

---

## 2. Legacy `0x08 / 0x41` on `dji_media_server` (`0x0f`) — silent no-op

**STATIC** (O4 Air Unit `ZA530_LITE`, build `29696`, pulled read-only via session ADB on 2026-12-27):

- `/system/bin/dji_media_server` registers `_on_event_report_decode_ability` (`0x12084`) on DUSS `cmd_set = 0x08, cmd_id = 0x41` (handler table offset `0x618`).
- Payload byte 0 parses as `0x01` (`"H264"`), `0x02` (`"H265"`), `0xFF` (`"force default"`), or error `0xd6`. The handler builds `MediaServiceMessage(type=0, msg_id=2, param1=byte0, ..., workmode=0x0d)` and dispatches it via `MediaService::sendMessage` (`0x16414`) → `MediaServiceWorkMode::processMessage` (`0x29d08`) → `LiveviewWorkMode::processMessage` (`/system/lib64/libWorkModeLiveview.so` `0x430c`).
- `/system/etc/dji_media_service.json` configures:
  ```json
  "liveview": {
      "supportable": true,
      "default_sdr_codec_type": 2,
      "sdr_codec_update_strategy": 3
  }
  ```
  `LiveviewCodecTypeManager` loads `default_sdr_codec_type = 2` (H.265) and `sdr_codec_update_strategy = 3` (`0x03`, a 2-bit update-strategy mask where `syncGndDecodeAbility` checks `(strategy | 2) == 3` for H.264 downgrade and `(strategy & ~1) == 2` for H.265 upgrade).
- **Dead end in `libWorkModeLiveview.so` (`0x430c`):** `LiveviewWorkMode::processMessage` explicitly short-circuits `msg_id == 2` (`0x08 / 0x41`), `msg_id == 3` (`dm368_set_codec_param`), and `msg_id == 0x34` straight to `return 0`:
  ```asm
  4348: ldr w8, [x19, #12]   ; msg.msg_id
  ...
  4354: mov w20, wzr         ; return 0
  4358: sub w9, w8, #0x2     ; msg_id - 2
  435c: cmp w9, #0x2         ; msg_id == 2 or 3?
  4360: b.cc 4460            ; return 0 (no-op)
  ```
  `LiveviewCodecTypeManager::syncGndDecodeAbility` (`0x51c4`) has **zero callers** across `dji_media_server`, `libWorkModeLiveview.so`, and `libMediaServerCommon.so`.

**LIVE** (O4 Air Unit `ZA530_LITE` build `29696` over USB interface 4 `EP 0x04/0x85`, and live G2 ↔ O4 RF link, 2026-12-27):

- Sending `0x08 / 0x41` with payload `01` to `dst = 0x0f` (`src = 0x2a`) returned `00 00 00`:
  ```text
  TX: 550e04662a0f013340084101278b
  RX: payload=000000
  ```
- During live RF reconnect after switching O4 to H.264 (see §5), Goggles 2 automatically sent its own `0x08 / 0x41` (`msg_len=1`, hardcoded `0x02` H.265) to `0x0f00` (`13:05:42.222`) and received `resp_len=3, resp_buf[0]=0`, which did **not** revert O4's H.264 stream back to H.265.

**EXTERNAL** (`mactac`, [issue #103](https://github.com/LAP87/OpenDJI/issues/103), 2026-12-27, not independently verified on O4 Pro or O3 locally):

- Comparative USB tests on a borrowed O4 Air Unit Pro and an O3 Air Unit sending `0x08 / 0x41` (`01 -> 02 -> 01`) to `0x0f` returned `00 00 00` for all six requests, with identical 31-byte `00/01` GetVersion replies from `0x0f`. Connecting USB to the O4 Pro also interrupted live video transmission (consistent with local `ZA530_LITE` observations below).

---

## 3. Wired codec-switch path: `0x09 / 0xfd` → `camera:0` (`0x01`, `dji_camera3`)

**STATIC + LIVE** (O4 Air Unit `ZA530_LITE`, build `29696`, 2026-12-27):

### Handler registration and target disambiguation

- `/system/lib64/camera/plugins/proxy/libdcam_cs_duss_proxy.so` registers `_on_event_hdvt_report_gnd_ability` (`0x10865c`) in the `cmd_set = 0x09` table at **`cmd_id = 0xfd`** (table base VA `0x267348`, entry VA `0x268b00`, `(0x268b00 - 0x267348) / 24 = 253`).
- `dji_media_server` (`0x0f`) also registers `0x09 / 0xfd` (`_on_event_hdvt_get_gnd_ability` at `0x14564`), which only parses `ability_type == 1` and emits unsupported `msg_id = 0x3d`. `LIVE`: sending `0x09 / 0xfd` with `ability_type == 2` to `0x0f` returns `0xda`. The command **must** be addressed to `camera:0` (`0x01`).

### Wire payload format

Verified statically at `0x108694..0x108c58` and live on `0x01`:

| Field | Offset | Size | Notes |
|---|---:|---:|---|
| `count` | `0` | `1 B` | Valid range `0..5` (`< 6`) |
| `entry[0..4].ability_type` | `1 + 5*i` | `1 B` | `2` = `codec_type`, `5` = `max_fps`, `0` = skipped |
| `entry[0..4].value` | `2 + 5*i` | `4 B` | Little-endian `u32` |

- **Minimum payload length (`LIVE` + `STATIC`):** `msg_len > 0x19` (**`>= 26` bytes**, i.e. the fixed `1 + 5×5`-byte struct). Sending a 6-byte payload returns **`0xe3`** (`LIVE`: `TX 551304032a0102334009fd010200000000e304` → `RX e3`).
- **`ability_type == 2` (`codec_type`):**
  - `value == 0` → `0x06` (`DUSS_STRMFMT_H264`)
  - `value == 1` → `0x0a` (`DUSS_STRMFMT_H265`)
  - Calls `camdev_set_wl_gnd_codec_type(camdev, fmt)` unless `([x20 + 0x1030] & 0xf) == 1`.
- **`ability_type == 5` (`max_fps`):** calls `camdev_set_wl_gnd_max_fps(camdev, value)`.
- **Verified 26-byte payloads:**
  - Switch to H.264: `01 02 00 00 00 00` + 20 zero bytes (`0102000000000000000000000000000000000000000000000000`)
  - Restore H.265: `01 02 01 00 00 00` + 20 zero bytes (`0102010000000000000000000000000000000000000000000000`)

### End-to-end encoder call chain inside `dji_camera3` (`STATIC`)

1. **`libdcam_cs_duss_proxy.so`** (`0x108fa0`): calls `camdev_set_wl_gnd_codec_type(camdev, fmt)`.
2. **`libdcam_camdev.so`** (`camdev_set_wl_gnd_codec_type` at `0x282d4`):
   - Caches `gnd_codec_type` at `[camdev + 0x9d2d]` and `valid = 1` at `[camdev + 0x9d2c]`.
   - Formats `"gnd_codec_type=%d"` and calls `camdev_set_disp_param`.
   - When liveview subsequently starts or resumes, `camdev_set_live_status` (`0xe6fdc..0xe700c`) checks `[camdev + 0x9d2c]` and appends `gnd_codec_type=%d` from `[camdev + 0x9d2d]` into the wireless display startup parameters.
3. **`/system/lib64/camera/plugins/disp/libdcam_disp_wl.so`** (`_wl_disp_eng_set_parameters` at `0xae74..0xb598`):
   - Calls `duss_wl_set_parm(chnl, mask=0x200000, enable=1, gnd_codec_type=fmt)`.
   - Caches `(enable=1, fmt)` at `[disp_eng + 1712 / 1713]` to re-apply on `_wl_disp_eng_start`.
4. **`/system/lib64/libwl_codec.so`** (`update_gnd_dec_ability` at `0x10cc4` + `wl_codec_venc_check_restart` at `0xac64..0xad38`):
   - Validates `new_fmt` is `6` (H.264) or `10` (H.265) and `new_fmt <= channel_cfg.output_fmt` (`[x19, #0x51]`).
   - Writes `new_fmt == 10 ? 1 : 0` to `[chnl_priv + 0x159a4]`.
   - `wl_codec_venc_check_restart` compares `[chnl_priv + 0x159a4]` against the active format and, when `0` while on `10` (`H265`), logs `"[wl_codec_venc]: get codec type feedback change: codec type will change from H265 to H264!"` and restarts the wireless liveview encoder in format `6` (`H264`).

---

## 4. Encoder H.264 support, configs and prior `cam.log` evidence

**STATIC + prior device logs** (`ZA530_LITE`, build `29696`):

- **Low-level encoder (`/system/lib64/libduml_vcodec.so`):** Links both `libhevc_enc.so` and `lib264_drv.so` (plus `lib_vc_encoder.so`), with multi-slice H.264 callbacks (`priv_h264_slc_cbf`). `dji_venc_open` (`0x1edf0..0x1ee40`) explicitly accepts both `enc_fmt == 0` (H.264, requiring 8-bit `nv12` — `"E3T H264 only support nv12"`, no HLG10) and `enc_fmt == 1` (H.265).
- **Camera topologies & JSON configs:** `libdcam_cam_info_e3t_za530.so` includes both `AVC` and `HEVC` topologies for `OV48B2Q` (24 AVC / 21 HEVC) and `IMX581` (41 AVC / 34 HEVC). `dji_default_camera_ov48b2q_us.json` defaults normal `comm_video` modes to `HEVC` (`01`), and `wl_cam_topo.json` configures delay/slice tuning only.
- **Prior battery-run logs (`/blackbox/camera/log/cam.log`, 2026-12-22 captures pulled from device):**
  - Confirm `wl_disp_eng` starts in 8-bit `nv12` with `out_format=10` (H.265) at `1440x1080` (`video_1440x1080_2997_lp_hevc` idle / `video_1440x1080_10000_hevc` active), satisfying `6 <= 10` in `update_gnd_dec_ability`.
  - Confirm that when USB attaches (`_proxy_handle_usb_message`, `current usb status is 1`) and later detaches (`current usb status is 0`) while battery power remains connected, the same `dji_camera3` PID stays alive in RAM and restarts `_wl_disp_eng_start` ~113 ms after USB detach.

---

## 5. Live over-the-air H.264 verification (Goggles 2 ↔ O4 Air Unit)

**LIVE** (2026-12-27, Goggles 2 `ZV900` build `19109` on USB ADB + O4 Air Unit `ZA530_LITE` build `29696` on 1S battery, disarmed bench link):

### Baseline (stock H.265 link-up)

On normal RF link-up, Goggles 2's `dji_media_server` (`OMXWlVdecSource` / `wl_usb_strm_to_vdec`) parses the incoming over-the-air SPS NAL units directly:

```text
12-27 12:03:29.489  554 2242 E DUSS5C : wl_usb_strm_to_vdec: wl_parse_sps_nalu done! frame info: codectype: 1, size 1440x1080, fps: 30.00
12-27 12:03:29.489  554 2242 I OMXWlVdecSource: [Graph8] codecChangeDeal:626 codecChangeDeal 1440 x 1080 30.000000 codec type 10 mtype 10
12-27 12:03:29.164  554 2067 I DUSS12 : [vdec_open] Opening... (Instance: 0x7ce12a90c8, codec = VDEC_CODEC_H265)
12-27 12:03:29.684  550 1039 F DUSS70 : [app_utils] utilSendEventSync() line 268: succeed to send v1 cmd sync, peer_host 0x0f00, msg_id 0x80041, seq_id 22, msg_len 1, resp_len 3, resp_buf[0] 0
```

Goggles 2 sends `0x08 / 0x41` (`0x02`) to `0x0f00` on connect and never sends `0x09 / 0xfd`.

### H.264 switch procedure and result

1. With O4 running on battery and linked to G2, USB-C was briefly plugged into O4 (entering USB-MSC, which pauses `wl_disp_eng` while keeping `dji_camera3` alive in RAM) and the 26-byte `0x09 / 0xfd` H.264 frame was sent over O4 interface 4 (`EP 0x04/0x85`) to `camera:0` (`0x01`):
   ```text
   TX (26B): 552704152a0101354009fd010200000000000000000000000000000000000000000000000020e5
   RX:       type=0xc0 09/fd payload=d6
   ```
   `camdev_set_disp_param` returned `0xd6` only because `wl_disp_eng` was stopped during USB-MSC, after `camdev_set_wl_gnd_codec_type` had already cached `valid=1, gnd_codec_type=6` at `[camdev + 0x9d2c/0x9d2d]`.
2. **Only** USB-C was unplugged from O4 (battery kept connected). `dji_camera3` resumed RF liveview via `camdev_set_live_status` (`0xe6fdc`), applying cached `gnd_codec_type=6`, and reconnected to Goggles 2.
3. Goggles 2 (`system.log`) immediately parsed incoming **H.264** SPS NALUs, tore down the H.265 decoder instance, opened `VDEC_CODEC_H264`, parsed live H.264 SPS/PPS NALUs in `h264bsd*`, and decoded smoothly at `30.00 fps`:
   ```text
   12-27 13:05:42.222  550 1039 F DUSS70 : [app_utils] utilSendEventSync() line 268: succeed to send v1 cmd sync, peer_host 0x0f00, msg_id 0x80041, seq_id 34, msg_len 1, resp_len 3, resp_buf[0] 0
   12-27 13:05:42.849  554 5296 E DUSS5C : wl_usb_strm_to_vdec: wl_parse_sps_nalu done! frame info: codectype: 0, size 1440x1080, fps: 30.00
   12-27 13:05:42.849  554 5296 I OMXWlVdecSource: [Graph20] codecChangeDeal:626 codecChangeDeal 1440 x 1080 30.000000 codec type 6 mtype 10
   12-27 13:05:42.850  554 5296 W OMXWlVdecSource: [Graph20] codecChangeDeal:663 Update bitStream type: 10 -> 6, resolution: 192x108 -> 1440x1080, frameRate 30.000000 -> 0.000000
   12-27 13:05:42.881  554 5296 E DUSS53 : wl_codec_vdec_create start, inp w x h=0x0, fps=0, fmt=6; sd w x h=192x108, test_mode:0, strm_cache_buf=1, vdec_disp_async_mode=0
   12-27 13:05:42.881  554 5296 I DUSS12 : [vdec_open] Opening... (Instance: 0x7ce12a90c8, codec = VDEC_CODEC_H264)
   12-27 13:05:42.881  554 5296 I DUSS12 : [vdec_open] Open successfully (Instance: 0x7ce12a90c8, Current instance created: 1, Multi-core: 1)
   12-27 13:05:42.942  554 5296 E DUSS53 : wl_codec_vdec_alp_er: read file /vendor/wl_strm/wl_i_h264_1440x1080.bin, file size 548, buf size 1048576, buf addr 0xe0ec79a0, 0x7cdaf91000
   12-27 13:05:43.012  554 5366 E DUSS12 :  [h264bsdDecodeSeqParamSet, 445], WARNING! Invalid DPB size based on SPS Level!
   12-27 13:05:43.012  554 5366 E DUSS12 :  [h264bsdStoreSeqParamSet, 158], Same SPS ID with different content is identify!!! Overriding the cached SPS data!!!
   12-27 13:05:43.012  554 5366 E DUSS12 :  [h264bsdStorePicParamSet, 288], Same PPS ID with different content is identify!!! Overriding the cached PPS data!!!
   12-27 13:06:06.963  554 5367 E OMXWlVdecSource: [Graph20] frameBufferFullDeal:757 [FPS] cnt 721 timeuse = 5999879 fps = 30.000605
   12-27 13:06:06.963  554 5367 I OMXWlVdecSource: [Graph20] frameBufferFullDeal:761 real fps 29.970030
   12-27 13:06:07.133  554 5367 E DUSS53 : Profile wl vdec info! frm_idx_cb= 725, avg frm len=8345
   ```

---

## 6. Limitations and open tests

- **Hot-switch over RF:** This test delivered `0x09 / 0xfd` over O4 USB while `wl_disp_eng` was paused (exercising the `camdev` cache re-apply path on RF resume). Direct over-the-air delivery of `0x09 / 0xfd` to `0x01` while liveview is already active (exercising `wl_codec_venc_check_restart` in place and verifying bidirectional H.264 ↔ H.265 switching) remains untested live.
- **Armed / high-fps modes:** Only disarmed low-power `1440x1080 @ 30fps` was tested live. High-fps modes (`1080p60`/`100`, race mode) and `ZA530_PRO` remain untested.
- **No persistent device changes:** All O4 reads used volatile session-only ADB (`boot-adb.sh` runtime composition) with no `/system`, `/vendor`, or partition writes; power-cycling O4 clears `[camdev + 0x9d2c/0x9d2d]` and returns it to default H.265.
