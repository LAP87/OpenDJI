# Display and UI research

[All findings](../README.md) · [Module directory](../../mods/README.md)

For display composition, start with the first report. For module loading and
lifecycle, use the framework report.

| Document | Summary | Status |
|---|---|---|
| [`mods-and-ui/display-compositor-and-ui.md`](display-compositor-and-ui.md) | `libew_gls.so`, `dji_display` (51 `'D'` ioctls), `CompositorPriv`, `analog-menu` v0.3.0 + `sdr-view` + `input-guard`, `buzzer-mute`, 1080p60 OMX PC tunnel | ✅ / ⚠️ |
| [`mods-and-ui/mod-framework-and-bionic.md`](mod-framework-and-bionic.md) | `odji-mods` loader (`flock` crash guard, `0.02` load delta), bionic API 28 `LD_PRELOAD` deadlock rule, render health signal, `aw99703-bl` powersave | ✅ |
| [`mods-and-ui/n3-dvr-control.md`](n3-dvr-control.md) | Stock DVR via `RecorderService`/`libMediaRecorderClient`: NormalRecord id 0 writes SD DCF `.MOV`; LCDC writeback records panel (VIDEO0+OSD); `client_gui` listener collision; `/dev/hx280` thumbnail dependency; live-verified on N3 without aircraft; G3 shares the API/symbols | ✅ live (N3 0900); ⚠️ G3 candidate |

## Related reports

- [G2 video display](../../mods/mods/g2-video0/README.md)
- [Analog video and the UI bridge](../sdr/analog-fm-cvbs-and-ui.md)
- [Display and CPU observations](../firmware/analog-cpu-re.md)
- [Comparison notes](ecosystem-comparison.md) and [analog design survey](analog-ecosystem-and-borrowables.md)

[Media and playback](g2-media.md) includes the G2 recording evidence.
