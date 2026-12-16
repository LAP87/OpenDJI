# Mods, Display & Ecosystem

Category index for findings under `findings/mods-and-ui/`. Status badges follow [`findings/README.md`](../README.md).

| Document | Summary | Status |
|---|---|---|
| [`mods-and-ui/mod-framework-and-bionic.md`](mod-framework-and-bionic.md) | `odji-mods` loader (`flock` crash guard, `0.02` load delta), bionic API 28 `LD_PRELOAD` deadlock rule, render health signal, `aw99703-bl` powersave | ✅ |
| [`mods-and-ui/display-compositor-and-ui.md`](display-compositor-and-ui.md) | `libew_gls.so`, `dji_display` (51 `'D'` ioctls), `CompositorPriv`, `analog-menu` v0.3.0 + `sdr-view` + `input-guard`, `buzzer-mute`, 1080p60 OMX PC tunnel | ✅ / ⚠️ |
| [`mods-and-ui/g2-display-and-liveview.md`](g2-display-and-liveview.md) | Goggles 2 (`ZV900`) OLED render path: display HAL, EW addon, `libOmxMdcSenderSink` liveview, guarded read-only puller `tools/g2/pull_display.sh` | ⚠️ static |
| [`mods-and-ui/ecosystem-comparison.md`](ecosystem-comparison.md) | Open tools (E420Z, toolya, natartos, tinkerglass, OpenDJI) compared by target, license and capability | ✅ |
| [`mods-and-ui/analog-ecosystem-and-borrowables.md`](analog-ecosystem-and-borrowables.md) | Survey of tinkerglass PR #84, `tinkerglass-upstream` and AnalG3N: architecture, licence boundary, and a ranked list of documentation/features to re-implement clean-room | ⚠️ survey |

## Additional reports

| Document | Summary | Status |
|---|---|---|
| [`g2-media.md`](g2-media.md) | Goggles 2 media evidence (moved from `docs/`). | see document |
