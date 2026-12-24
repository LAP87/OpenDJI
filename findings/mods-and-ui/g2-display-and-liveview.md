# Goggles 2 (`ZV900`) Display & Liveview — the OLED render path

**Status: ⚠️ static, from the unit's own files (2026-12-13). The display HAL and
EW addon are mapped; the media/mdc writer and the kernel frame-buffer UAPI are
still missing.**

Provenance: read-only pull from the bench ZV900 (`10.00.81.84`), manifest with
sizes and SHA-256 in `/tmp/opencode/zv900/g2_display/manifest.tsv` (bench copy;
files are vendor blobs and stay out of the repository). The puller is
[`tools/g2/pull_display.sh`](../../tools/g2/pull_display.sh).

> **Scope:** this is about *showing* a frame we already have (demodulated
> analog, or any generated image) on the G2 OLEDs. It does not touch the radio.

---

## 1. The panel and the UI plane

`/system/etc/gui/zv90x_gui_disp.json` (831 B):

| Field | Value |
|---|---|
| `gui_width` × `gui_height` | **1920 × 1080** |
| `pixel_format` / `lcd_display_format` | `DUSS_PIXFMT_ARGB8_I32` |
| `port` | `DUSS_DISP_PORT_DSI2DSI` |
| `plane` | `DUSS_DISP_PLANE_GRAP0` |
| `composer` | `lcdc` |
| `lcdc` | `0` |
| `trigger_update` | `true` |
| `plane_blend` | `bld_enable: true`, `glb_alpha_enable: false`, `glb_alpha: 255`, `blending_order: 2` |
| `ew_package_version` | `EW.PLATFORM.SOFT.VERSION_09_30` |

So the UI is a single **GRAP0** graphic plane at 1920×1080 ARGB8, composed by
the LCDC and scanned out over DSI2DSI. `display_port_wrapper_set_layout_format`
/ `set_fc_type` (imported by `dji_glasses`) configure that port.

## 2. The four media pipes

All four are OMX graphs (`Edges`/`Nodes`) in `/system/etc/`:

| File | Chain | Purpose |
|---|---|---|
| `zv90x_app_liveview_pipe.json` | `video_reader.mdc` → `video_encoder.avc.vc8000e` → `iv_renderer.avc.mdc_sender` | encode + send liveview to the phone/remote |
| `zv90x_latency_first_lvpipe.json` | `video_reader.wlvdec` → `video_splitter.yuv` → **`iv_renderer.yuv.liveview`** (sink) + `camera_2d.yuv` → `mdc_sender` | **local render + remote send** |
| `zv90x_latency_first_gdc_lvpipe.json` | same + `iv_processor.gdc` | local render with GDC |
| `zv90x_lcdcwb_pipe.json` | `video_reader.lcdc` → `camera_2d.yuv` → `mdc_sender` | LCDC writeback (DVR / screen capture) |

The local display sink is **`OMX.dji.iv_renderer.yuv.liveview`**; all video
nodes are `YUV420SP` 1920×1080. `threadPriority` 23 on the liveview renderer vs
3 on the rest — the pipeline is latency-first.

Note: `"framerate": 3932160` is **60.0 fps in Q16.16** (`3932160 >> 16 = 60`),
not a raw frame count.

`/system/etc/recorder_cfg.json` (2,199 B) confirms the DVR source and the
channels:

```json
"RecSrc": {
  "Name": "video_reader.mdc",
  "DefaultRecvChlID": 0,
  "MdcChannelList": [
    { "ChlType": 0, "ChlName": "zv900_liveview_lcdc_chn",   "ChlDev": "local_mdc", "ChlId": 1 },
    { "ChlType": 0, "ChlName": "zv900_liveview_pigeon_chn", "ChlDev": "local_mdc", "ChlId": 1 }
  ]
}
```

Encoder: `video_encoder.avc` (H.264), 1920×1080, `FrameRate 50000/1000` = 50 fps,
30 Mbps; thumbnail generator 1920×1080.

## 3. The display HAL (`libduml_hal.so`)

The HAL is a userspace wrapper around **`/dev/dji_display`**. `dji_glasses`
imports and calls:

```
duss_hal_initialize(&"/dev/dji_display")
duss_hal_device_open("/dev/dji_display", &handle)
duss_hal_display_open(handle, &inst, vop)
duss_hal_display_timing_set / timing_detail_set / timing_gen_set
duss_hal_display_port_enable(inst, port)
duss_hal_display_panel_set_power / panel_get_info
duss_hal_display_aquire_plane(inst, type, &plane_id)
duss_hal_display_plane_blending_set(inst, plane_id, &blend)
duss_hal_display_plane_crop_set / plane_src_set / plane_scale_set / ...
duss_hal_display_push_frame(inst, plane_id, &frame)
duss_hal_display_wait_sync_signal(inst)
duss_hal_display_register_frame_cycle_callback(inst, plane, cb, ctx)
duss_hal_display_release_plane / display_close
```

Verified details from the decompiled `libduml_hal.so` and `libduml_fb.so`
(same build as the unit):

- `display_push_frame(handle, plane, frame)` validates **plane 0..8** and calls
  `ioctl_disp_vop_push_frame(vop, plane, frame)`.
- The ioctl layer is **in `libduml_hal.so`** (exported `ioctl_disp_*`), not in a
  plugin:

| ioctl | number | request |
|---|---|---|
| `ioctl_disp_vop_aquire_plane(fd, vop, plane)` | `0xc4204460` | `_IOWR('D', 0x60, 0x420)` |
| `ioctl_disp_vop_push_frame(fd, vop, plane, frame)` | `0xc4204462` | `_IOWR('D', 0x62, 0x420)` |

  The kernel request buffer is `0x420` B and is assembled from the frame struct.
- `display_register_frame_cycle_callback` stores the callback per plane in the
  HAL instance (`+plane*0x30+0x1a0/0x190`).

### 3.1 Plane ids (`libduml_fb.so`)

`fb_disp_get_plane_name(id)` (ids 0..8, name table at `0x1e880`) and
`fb_disp_get_plane_id(name)`:

| id | plane |
|---:|---|
| 0..3 | `OSD0`..`OSD3` |
| **4** | **`VIDEO0`** |
| **5** | **`GRAP0`** (the EW UI, per `zv90x_gui_disp.json`) |
| 6 | `GRAP1` |
| 7 | `WRB` |
| 8 | `NBLD` |

`display_aquire_plane(inst, type, &id)` accepts **type 0..6**; the jump table at
`0x7e9cc` decodes as:

| type | class | id range |
|---:|---|---|
| 0 | OSD | 0..3 |
| 1 | **VIDEO** | 4 |
| 2 | GRAP | 5..6 |
| 3 | WRB | 7 |
| 4 | NBLD | 8 |
| 5 | any/first | 0..8 |
| 6 | **explicit** — use `*id` as given | 0..8 |

EW always passes type 6 with `id = GRAP0`. The 0–5 class labels are read from
the jump-table defaults (`w8`/`w19`); type 6 is the only one the addon uses, so
treat 0–5 as best-effort. A mod can claim VIDEO0 either way:

```c
int plane = 4;                                  /* DUSS_DISP_PLANE_VIDEO0 */
duss_hal_display_aquire_plane(inst, 1, &plane); /* VIDEO class */
/* or: duss_hal_display_aquire_plane(inst, 6, &plane);  explicit id */
```

### 3.2 `duss_frame_buffer` layout

Recovered from `ioctl_disp_vop_push_frame` and `fb_generate_frame_info`
(offsets in bytes; the struct is at least `0x88` B):

| off | field |
|---:|---|
| `+0x20` | memory handle (`duss_hal_mem*`, from `fb_mem_alloc*`) |
| `+0x28` | pixel format id (`u32`) |
| `+0x38` / `+0x3c` | width / height (`u32`) |
| `+0x40` / `+0x44` | plane0 stride / 0 |
| `+0x48` | plane0 size |
| `+0x4c` | plane1 offset |
| `+0x50` / `+0x54` | plane1 stride / offset |
| `+0x58` / `+0x5c` | plane1 size / plane2 offset |
| `+0x60` / `+0x64` | plane2 stride / offset |
| `+0x68` / `+0x6c` | plane2 size / — |
| `+0x80` | plane count (2 or 3) |
| `+0x84` | flags word copied into the ioctl |

`fb_generate_frame_info(w, h, fmt, 1, 1, &frame)` fills all of it except the
memory handle.

### 3.3 Pixel format ids

`fb_pixfmt_get_id_by_name()` (100-entry table at `0x1ea18`). **These ids are
per-product** — see §7; the ARGB block differs by one on N3/G3:

| name | id |
|---|---:|
| `DUSS_PIXFMT_YUV8_SP420_YUV` (NV12) | **2** |
| `DUSS_PIXFMT_YUV8_SP420_YUV_TILE64x04` | 30000 |
| `DUSS_PIXFMT_ARGB8_I32` | **20014** |
| `DUSS_PIXFMT_ARGB8_I32_TILE16x04` | 30021 |
| `DUSS_PIXFMT_RGBA8_I32` / `BGRA8_I32` | 20015 / 20017 |

### 3.4 Frame memory (`libduml_fb.so`)

| function | use |
|---|---|
| `fb_mem_init()` | attach/open/start the `fb_ion` device (once) |
| `fb_mem_alloc(ion, size, flags, &mem)` | allocate + map, returns the vaddr |
| `fb_mem_alloc_with_info(ion, w, h, fmt, 1, 1, flags, &frame)` | `fb_generate_frame_info` + `fb_mem_alloc`, stores the handle at `frame+0x20` |
| `fb_mem_map(mem)` / `fb_mem_paddr(mem)` / `fb_mem_size(mem)` / `fb_mem_free(mem)` | map / phys / size / free |

## 4. The EW display addon (`libdisp_eng.so`)

`libdisp_eng.so` (68,184 B) is `EwAddons::DisplayEngine`, the Embedded Wizard
display backend. Exported API:

| Symbol | Note |
|---|---|
| `openDisplayEngine()` / `closeDisplayEngine()` | opens `/dev/dji_display` |
| `acquirePlane(char)` / `releasePlane(char)` | `duss_hal_display_aquire_plane(inst, 6, &id)` — **type 6**, id is in/out |
| `displayFrame(duss_frame_buffer*)` | pushes to the plane |
| `displayFrame(int vop, char plane, int w, int h, duss_frame_buffer*)` | full form |
| `displayFrameWithVsync(duss_frame_buffer*)` | waits sync, then pushes |
| `setCrop(int,int,int,int)` / `waitVsync()` / `registerCallback(...)` | |

Call chain (verified):

```
DisplayEngine::displayFrame(frame)
  -> duss_hal_display_push_frame(hal, plane_id, frame)
       -> display_push_frame(handle, plane, frame)
            -> ioctl_disp_vop_push_frame(vop, plane, frame)   [/dev/dji_display]
```

`ew_display_config_t` (from the constructor): `+0x14` vop, `+0x15` port,
`+0x18` width, `+0x1c` height, `+0x20` rotate (`0x5a` = 90°), `+0x2c` timing,
`+0x40` plane id, `+0x45` dual-display, `+0x46/0x48` ref vop/plane, `+0x4c`
scale block (`+0x50` float, `+0x54` byte, `+0x58/0x5c` w/h).

Log strings that identify it at runtime:

```
EwAddon<DispEngine>: Vop: %d, Plane: %d, timing: %d, port: %d
EwAddon<DispEngine>: disp aquire plane success, plane_id=%d
EwAddon<DispEngine>: fail to push frame to display device, buffer handle %p result = %d
```

`dji_glasses` itself (271,160 B) imports only the *setup* half of the HAL
(`display_open/close/timing_set/port_enable/panel_set_power`) plus the
`display_port_wrapper_*` layout/format helpers. In the pulled set, the only
per-frame pusher is the EW addon, which is loaded by the EW platform layer
(`libewplatform_unity.so`, not pulled).

## 5. Three ways to put our frame on the OLEDs

| Route | How | Needs | Risk |
|---|---|---|---|
| **A. UI-plane overlay** (N3-proven pattern) | `LD_PRELOAD` into `dji_glasses`, interpose `duss_hal_display_push_frame`, scan `/proc/self/maps` for a `1920*1080*4 = 8,294,400` B dmabuf, blit the frame, re-push | nothing new; `mods/mods/display-hook` + `overlay-panel`/`sdr-view` are the template | if the liveview is a separate plane, the UI plane may be transparent where the video is — an opaque blit covers it, but the OSD is replaced too |
| **B. Stock liveview channel** | act as the mdc liveview source: `mdc_service_get_channel` on `zv900_liveview_pigeon_chn` (`local_mdc`, `ChlId 1`), wrap a `duss_frame_buffer` with `mdc_buffer_create_from_dussfb`, `mdc_sender_send` | `libmdcclient` + `libOmxMdcSource` (see §5.1); the same `duss_frame_buffer` as route C | cleanest: stock renderer, DVR and phone path all work; needs the mdc binder service running |
| **C. Direct HAL plane push** | from inside `dji_glasses`: `fb_mem_init()` → `fb_mem_alloc_with_info(0, 1920, 1080, 20014, 1, 1, 0, &frame)` → fill the mapped vaddr → `display_aquire_plane(inst, 6, &plane /*=4, VIDEO0*/)` → `plane_blending_set` → `push_frame` | only `libduml_fb.so` + `libduml_hal.so` (both pulled); §3.2–3.4 | the plane must be free while the liveview runs; set blending/crop; `ARGB8_I32` byte order must be checked |

**Recommendation:** A first (same 1920×1080 ARGB8 surface, same interposition
point as N3), then **C** (now fully specified — own VIDEO0 plane, no OSD
replacement), and B only once the OMX/mdc writer is found: `libduml_media.so`
turned out to be the **record** pipeline (`pl_vin`/encoder/ffmpeg/tinyalsa), not
the mdc liveview.

### 5.1 Route B — the mdc stack, found

The mdc liveview is **not** in `libduml_media.so` (that is the record pipeline).
The provider is the **media data centre** stack:

| lib | role |
|---|---|
| `libOmxMdcSource.so` | **is** `OMX.dji.video_reader.mdc` (also `.avc`, `.dcam`, `.dcfb`, `.hevc`); `MdcSourceEntry`, `mdcGetImage`, `addWlLiveviewMetadata` |
| `libOmxMdcSenderSink.so` | **is** `OMX.dji.iv_renderer.*.mdc_sender`; `generateMdcBufferFromFb(duss_frame_buffer*)`, `processBuffer` |
| `libmdcclient.so` | the sender/receiver API (34 exports) |
| `libmdcserver.so` | the binder service (`mdc_service_start/stop`) |
| `libmdcbuffer.so` | marshals `duss_frame_buffer` / `duss_stream_buffer` / metadata over binder+ION |
| `libWorkModeLiveview.so` | builds the liveview graph (contains the full node-name set) |

**Writer sequence** (from `libmdcclient.so` exports and the
`libOmxMdcSenderSink.so` decomp):

```c
mdc_connect(...);
mdc_service_get_channel(service, &attr, &ch);        /* attr = JSON below */
mdc_service_create_sender(service, &sender);
mdc_sender_configure_channel(sender, ch, &attr);
mdc_buffer_create_from_dussfb(&fb, &buf);            /* same struct as route C */
mdc_sender_send(sender, buf);                        /* or mdc_sender_send_sync */
```

The channel descriptor is the same JSON the stock pipeline parses:

```json
{"channel_id":1,"device":"local_mdc","name":"zv900_liveview_lcdc_chn","type":0}
```

There is **no serialized frame header**: the payload is a `duss_frame_buffer`
handle (mmap'd via `duss_hal_mem_map(fb+0x20, &va)`) plus an optional
`duss_wl_liveview_metadata_t` blob (expected size `0xa388` = 41,864 B).

**Local copies to reverse against** (N3/G3; the G2 build is not in the public
package):

- `opendji-archive/artifacts/zv300-0900/root/lib64/libOmxMdcSource.so` (134,944 B)
- `opendji-archive/artifacts/zv300-0900/root/lib64/libmdcclient.so` (136,352 B)
- `opendji-archive/artifacts/fw-1000/root/lib64/libOmxMdcSenderSink.so` (108,824 B)
- decomp: `artifacts/zv300-0900/decomp-rest/libOmxMdcSource.so.c`,
  `libOmxMdcSenderSink.so.c`
- runtime proof: N3 `blackbox.img` logs `OMXNode: 26:OMX.dji.video_reader.mdc`
  and the channel config above.

**G2 files still to pull:** `libOmxMdcSource.so`, `libOmxMdcSenderSink.so`,
`libmdcclient.so`, `libmdcserver.so`, `libmdcbuffer.so`, `libOmxMdc.so`,
`libOmxCore.so`, `libOmxGraph.so`, `libWorkModeLiveview.so` (if present).
`tools/g2/pull_display.sh` now includes them.

## 6. Open unknowns

1. **Who owns VIDEO0 at runtime** — the media pipeline may already hold it for
   the liveview. Route C must check the `acquire_plane` return (and the
   `DISPSRVE:` log lines) before assuming it is free.
2. **Pixel byte order** of `ARGB8_I32` on this LCDC (ARGB vs BGRA in memory) —
   the N3 mods already handle the 1920×1080 ARGB case; confirm with a colour
   test pattern.
3. **`fb_ion` permissions** — `fb_mem_init()` attaches `/dev/... fb_ion` through
   `duss_hal_attach_ion_mem`; from `u:r:su:s0` inside `dji_glasses` this should
   be the same domain the EW addon already uses, but verify.
4. **G2 build of the mdc stack** — the API above is verified on N3/G3; the G2
   `libOmxMdcSource.so`/`libmdc*.so` are not in the public package and still
   need a pull (§5.1).

## 7. Reproduce

```sh
tools/g2/pull_display.sh --out /tmp/g2-display      # guarded, read-only
sha256sum -c <(awk -F'\t' 'NR>1{print $3"  "$1}' /tmp/g2-display/manifest.tsv)
```

Ghidra (same recipe as the ZV900 pass, script in
[`tools/ghidra`](../../tools/ghidra/README.md)):

```sh
GHIDRA_OUT=/tmp/ghidra_out /opt/ghidra/support/analyzeHeadless /tmp/proj g2 \
  -import libdisp_eng.so libduml_hal.so libwlm.so dji_glasses \
  -postScript DecompSelected.java \
    '(?i)displayengine|displayframe|display_|disp_|plane|vsync|channel_(create|write|read|get_param|active)|liveview|mdc' 150 \
  -scriptPath tools/ghidra -analysisTimeoutPerFile 300 -deleteProject
```

## 7. Family cross-check (N3 `ZV300` / G3 `ZV902`)

Compared against the local dumps (`opendji-archive/artifacts/fw-*` and
`zv300-0900`; G3 `fw-1400zv902` is the late build). All are aarch64, Android 28.

| Item | G2 | N3 | G3 (late) | Verdict |
|---|---|---|---|---|
| `libduml_hal.so` exports | 988 | 1224 | 1227 | G2 is a **strict subset** (missing `aod_*`, `dsync_*`, `lut3d_*`, `push_frame_with_iq`, …) |
| `libduml_fb.so` exports | identical | identical | identical | same symbol set |
| `libdisp_eng.so` methods | 22 | 33 | 36 | G2 lacks `setScale/setBlend/setWindowSize/openDisplayEngineMirror/…` |
| Plane ids | 0–3 OSD, **4 VIDEO0**, 5 GRAP0, 6 GRAP1, 7 WRB, 8 NBLD | same | same | **identical** |
| `duss_frame_buffer` | `+0x20` mem, `+0x28` format, `+0x38/0x3c` w/h | same `+0x20/+0x28` | same `+0x20/+0x28` | same layout |
| acquire ioctl | `0xc4204460` | `0xc4204460` | `0xc4204460` | **identical** |
| push ioctl | `0xc4204462` | `0xc4204462` | `0xc4204462` | **identical** |
| ioctl struct | `0x420` B, `[0]` = vop, `[0x10]` = plane | same | same | **identical** |

The exported `duss_hal_display_*` are vtable dispatchers; the ops-table offsets
differ internally (G2 `ctx+0x58/+0x80`, N3/G3 `ctx+0x68/+0x98`) but the UAPI is
unchanged. Call the exported functions, never the table.

**The one divergence that matters: pixel-format ids are not family-wide.**

| format | G2 | N3 | G3 |
|---|---:|---:|---:|
| `YUV8_SP420_YUV` (NV12) | 2 | 2 | 2 |
| `YUV8_SP420_YUV_TILE64x04` | 30000 | 30000 | 30000 |
| `ARGB8_I32` | **20014** | **20015** | **20015** |
| `ARGB8_I32_TILE16x04` | **30021** | **30023** | **30023** |

So an N3/G3 mod that hardcodes `20014`/`30021` is wrong there. Safe everywhere:
NV12 `2`, tiled NV12 `30000`. For ARGB, resolve at runtime with
`fb_pixfmt_get_id_by_name("DUSS_PIXFMT_ARGB8_I32")` or use the per-product
table. (In these N3 dumps the pixfmt name pointers are null on disk, so numeric
ids are the robust path on N3.)

## 8. Related

- [`pigeon-sdr-command-map.md`](../sdr/pigeon-sdr-command-map.md) — the SDR side
  that produces the IQ.
- [`display-compositor-and-ui.md`](display-compositor-and-ui.md) — N3/G3 display,
  `dji_display` ioctls, `mod_display_hook`, overlay/`sdr-view` technique.
- [`../../tools/g2/README.md`](../../tools/g2/README.md) — the puller and the
  guard against the volatile Pigeon session.
