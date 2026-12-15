# `tools/g2/` — Goggles 2 (ZV900) AP-side helpers

## `pull_display.sh`

Read-only puller for the ZV900 **AP** display / liveview file set:

| Path | Why |
|---|---|
| `/system/bin/dji_glasses` | the UI/compositor process (`-g -f`, `user root`) |
| `/system/lib64/libew_gls.so` | Embedded Wizard runtime (the UI widgets) |
| `/system/lib64/libdisp_eng.so` | `EwAddons::DisplayEngine` — the per-frame push caller |
| `/system/lib64/libwlm.so` (`libwlm_liveview.so` if present) | liveview channel transport |
| `/system/lib64/libduml_hal.so` | HAL glue (`duss_hal_display_*`) |
| `/system/lib64/libduml_fb.so` | the frame-buffer ioctls + `duss_frame_buffer` UAPI |
| `/system/lib64/libduml_media.so` | OMX/media graph + the mdc liveview writer |
| `/system/lib64/libewplatform_unity.so` | EW platform layer (loads the display addon) |
| `/system/lib64/libOmxMdcSource.so` | **is** `OMX.dji.video_reader.mdc` |
| `/system/lib64/libOmxMdcSenderSink.so` | **is** `OMX.dji.iv_renderer.*.mdc_sender` |
| `/system/lib64/libmdcclient.so`, `libmdcserver.so`, `libmdcbuffer.so`, `libOmxMdc.so` | the mdc sender/receiver API (binder + ION) |
| `/system/lib64/libOmxCore.so`, `libOmxGraph.so`, `libWorkModeLiveview.so` | the OMX graph engine and liveview graph builder |
| `/system/lib64/libOmxWlVdecSource.so`, `libOmxLcdcWBSource.so` | `video_reader.wlvdec` / `video_reader.lcdc` |
| `/system/etc/zv90x_app_liveview_pipe.json` | encode+send liveview graph |
| `/system/etc/zv90x_latency_first_lvpipe.json` | local render graph (`iv_renderer.yuv.liveview`) |
| `/system/etc/zv90x_latency_first_gdc_lvpipe.json` | local render + GDC |
| `/system/etc/zv90x_lcdcwb_pipe.json` | LCDC writeback (DVR) |
| `/system/etc/app_liveview_pipe.json` | legacy name, kept if present |
| `/system/etc/gui/zv90x_gui_disp.json` | display config (`1920x1080`, `ARGB8_I32`, `lcdp`/`GRAP0`) |
| `/system/etc/recorder_cfg.json` | DVR graph + `MdcChannelList` |
| `/system/etc/init/dji_glasses.rc` | service definition |

These are the files needed to answer "how do we render a frame on the G2
OLEDs" statically; the analysis is in
[`findings/mods-and-ui/g2-display-and-liveview.md`](../../findings/mods-and-ui/g2-display-and-liveview.md).
They are **not** in the public packages: the AP module (`2805`) is
`PRAK`/`UFIE`, and none of the six public UFIE keys decrypt it
(see [`findings/firmware/zv900-firmware-matrix.md`](../../findings/firmware/zv900-firmware-matrix.md)).

### Guard

The pull is read-only but it is still device access, so the script refuses to
run when the Pigeon die is under manual control:

- `dji.sdrs_agent_service` must be `1` (stock agent running), and
- no Pigeon BootROM (`2ca3:0040`) or LK (`18d1:d00d`) may be present.

`--force` overrides with a warning. `--dry-run` prints the guard state and the
sizes without pulling. The output directory gets a `manifest.tsv` with the
device size and local SHA-256 of every file.

```sh
tools/g2/pull_display.sh --dry-run
tools/g2/pull_display.sh --out ~/g2-display-$(date +%F)
```

`libew_gls.so` is ~100 MB, so a full pull is ~105 MB; do not run it while a
timing-sensitive capture owns the unit.
