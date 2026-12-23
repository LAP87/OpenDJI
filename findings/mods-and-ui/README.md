# Display and UI research

[All findings](../README.md) · [Module directory](../../mods/README.md)

For display composition, start with the first report. For module loading and
lifecycle, use the framework report.

| Document | Summary | Status |
|---|---|---|
| [`mods-and-ui/display-compositor-and-ui.md`](display-compositor-and-ui.md) | `libew_gls.so`, `dji_display` (51 `'D'` ioctls), `CompositorPriv`, `analog-menu` v0.3.0 + `sdr-view` + `input-guard`, `buzzer-mute`, 1080p60 OMX PC tunnel | ✅ / ⚠️ |
| [`mods-and-ui/mod-framework-and-bionic.md`](mod-framework-and-bionic.md) | `odji-mods` loader (`flock` crash guard, `0.02` load delta), bionic API 28 `LD_PRELOAD` deadlock rule, render health signal, `aw99703-bl` powersave | ✅ |
| [`mods-and-ui/g3-1600-mods-audit.md`](g3-1600-mods-audit.md) | G3 1600 mod/host-tool port: SELinux `/data/local/odji` staging, symbol/PLT audit vs 1400, `menu-inject` guard, N3-only mods, keep-awake 1600 evidence; **complete 2026-12-23 live runtime** (8 mods loaded, display-hook target, input-guard/clip-poll/sounds/background/resource-redirect, background override, stock restore) | ✅ LIVE + ⚠️ static |
| [`mods-and-ui/g2-duss-probe.md`](g2-duss-probe.md) | G2 (ZV900 build 19109) `duss-probe` static audit: `libduml_frwk.so` exports/addresses, 20-byte header match, `0x510003` vs `dji_wlm` `0x51000c` caveat, process owners, `/data/local/tmp/odji` staging and fail-closed `dji_sys` target launch blocker | ✅ STATIC / ⚠️ live blocked |

## Related reports

- [G2 video display](../../mods/mods/g2-video0/README.md)
- [Analog video and the UI bridge](../sdr/analog-fm-cvbs-and-ui.md)
- [Display and CPU observations](../firmware/analog-cpu-re.md)
- [Comparison notes](ecosystem-comparison.md) and [analog design survey](analog-ecosystem-and-borrowables.md)

[Media and playback](g2-media.md) includes the G2 recording evidence.
[G2 duss-probe static analysis](g2-duss-probe.md) records the G2 symbol/header
compatibility and the fail-closed `dji_sys` launch blocker.
