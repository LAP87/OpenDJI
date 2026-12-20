# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-20

| Finding | Status | Source |
|---|---|---|
| **The stock N3 DVR can be triggered without an aircraft, motors or remote controller, and records the composed panel (VIDEO0 + OSD) through the stock `RecorderService`.** `dji_media_server` registers binder service `"RecorderService"`; `libMediaRecorderClient.so` exposes `media_recorder_create/destroy/start/stop/get_param/set_param` (`client_cfg` 48 B, `media_rec_param` 600 B). Record id 0 `NormalRecord` writes `/mnt/media_rw/sdcard0/DCIM/###MEDIA/DJI_*.MOV` (video-only H.264); id 1 `BackgroundRecord` selects internal/eMMC storage, id 2 is disabled, id 3 is a stream sink with no file writer. `NormalRecord` requests a JPEG thumbnail through `/dev/hx280` (`vc_encoder`); if missing, `OMXFFmuxer` deletes the finished clip as `ThumbNail is incomplete`. The DVR source is the LCDC writeback graph (`zv900_liveview_lcdc_chn` / WRB plane 7), so recordings include live video and OSD. The client registers listener name `"client_gui"`, colliding with `RecordManager` in `dji_glasses`; root ADB `su:s0` lacks `default_android_service` find, so run clients in `dji_services` or use a hook inside `dji_glasses`. Live N3 0900/29024: `test_record_client -m 1` (and direct C API) wrote a valid 1920×1080 30 fps 4.57 s H.264 clip with the Neo 2 live feed and OSD, no drone motors started. G3 1600 has the same C API/RecordManager symbols/`/dev/hx280` (candidate; not yet live-tested with our tool). | ✅ live (N3 0900); ⚠️ G3 candidate | [mods-and-ui/n3-dvr-control](mods-and-ui/n3-dvr-control.md) |

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| A modified N3 receiver reported four active lanes. Per-field delivery remains unverified locally. | ⚠️ External N3 test | [Receiver comparison](sdr/third-party-sdr.md#four-chain-reception-and-field-timing) |
| The G3 TX buffer trial improved throughput while the FM stream still skipped samples. | ⚠️ External G3 test | [Transport](sdr/usbdev-bulk-pool.md#external-g3-throughput-measurements) |
| Two N3 boot reports limit the December 8 survey's negative conclusion. | ⚠️ External reports, build 29024 | [Evidence review](root-and-security/n3-root-and-persistence.md#3-vendor-so-dt_needed-carrier-survey-2026-12-08) |
| The daemon can report 42 °C without a sensor reading. | ⚠️ Source review | [Telemetry](sdr/radio-control-and-telemetry.md#temperature-and-battery-provenance) |

## 2026-12-16

| Finding | Status | Source |
|---|---|---|
| The N3 0900 image and G3 1600 share vector stubs. The G2 X164 spot check also supports CEVA-X. Custom DSP demodulation remains unverified. | ⚠️ Archived image and offline comparisons | [DSP verification](dsp/n3-live-verification.md) |
| A continuous NTSC fixture produced 59 publications. Declaring unknown DMA gaps on identical bytes reduced this to 56. No duplicated field IDs in 18 emulated ARM runs. | ⚠️ Offline | [N3-01F/G](sdr/n3-bench.md) |
| The earlier N3 RAM replay averaged 59.943 fields/s but missed 212 of 1,799 deadlines. Four simultaneous analog inputs remain unconfirmed. | ⚠️ Device replay and stored windows | [Cadence](sdr/n3-analog-cadence.md), [antenna evidence](sdr/antenna-paths-and-combos.md) |
| The G3 scheduling experiment improved several counters without a visible picture gain. | ⚠️ External G3 test | [Receive cycle](sdr/analog-receive-cycle.md) |

## Earlier observations

- [12–15 December 2026](log/2026-12-12-to-15.md)
- [8–11 December 2026](log/2026-12-08-to-11.md)
- [1–7 December and earlier observations 2026](log/2026-12-01-to-07.md)
