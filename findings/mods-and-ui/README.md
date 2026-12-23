# Display and UI research

[All findings](../README.md) · [Module directory](../../mods/README.md)

For display composition, start with the first report. For module loading and
lifecycle, use the framework report.

| Document | Summary | Status |
|---|---|---|
| [`mods-and-ui/display-compositor-and-ui.md`](display-compositor-and-ui.md) | `libew_gls.so`, `dji_display` (51 `'D'` ioctls), `CompositorPriv`, `analog-menu` v0.3.0 + `sdr-view` + `input-guard`, `buzzer-mute`, 1080p60 OMX PC tunnel | ✅ / ⚠️ |
| [`mods-and-ui/mod-framework-and-bionic.md`](mod-framework-and-bionic.md) | `odji-mods` loader (`flock` crash guard, `0.02` load delta), bionic API 28 `LD_PRELOAD` deadlock rule, render health signal, `aw99703-bl` powersave | ✅ |
| [`mods-and-ui/odji-vr-shim.md`](odji-vr-shim.md) | G2/G3 VR pose bridge (`odji-vr-shim` public MIT repo): G2 200 Hz GFLY TCP helper + single-ref `fg_pm` keepalive, G3/OpenTrack UDP adapter, world/body recenter, optional tick pacing and axis calibration, offline G2 Virtual Flight protocol codec + blackbox rootless file helpers, OpenTrack UDP/OpenXR Monado output, and simultaneous video + tracking analysis | ✅ G2 live 200 Hz + real 300 s crossing keepalive + tick pacing + physical axis/sign calibration; ✅ G3 host loop 100 Hz; ⚠️ G3 hardware stock/read-only; G2 live video/rootless open |

## Related reports

- [G2 video display](../../mods/mods/g2-video0/README.md)
- [Analog video and the UI bridge](../sdr/analog-fm-cvbs-and-ui.md)
- [Display and CPU observations](../firmware/analog-cpu-re.md)
- [Comparison notes](ecosystem-comparison.md) and [analog design survey](analog-ecosystem-and-borrowables.md)

[Media and playback](g2-media.md) includes the G2 recording evidence.
