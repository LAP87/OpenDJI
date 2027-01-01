# Display and UI research

[All findings](../README.md) · [Module directory](../../mods/README.md)

For display composition, start with the first report. For module loading and
lifecycle, use the framework report.

| Document | Summary | Status |
|---|---|---|
| [`mods-and-ui/display-compositor-and-ui.md`](display-compositor-and-ui.md) | `libew_gls.so`, `dji_display` (51 `'D'` ioctls), `CompositorPriv`, `analog-menu` v0.3.0 + `sdr-view` + `input-guard`, `buzzer-mute`, 1080p60 OMX PC tunnel | ✅ / ⚠️ |
| [`mods-and-ui/n3-display-vsync-input-dvr.md`](n3-display-vsync-input-dvr.md) | Phase 4.2 N3 display/VSync/input/PWM/codec-ABI: plane/format map, non-passive `test_disp` risks, live stock `/proc/display` baseline, passive 60.000 Hz VSync/config kprobe, fixed passive `input_handler` observer (NULL `id_table` crash recorded), PWM/ION/`codec-h264e` ioctl ABI map | ✅ live read-only baseline/probes + ⚠️ static ABI; active display/codec tests pending |
| [`mods-and-ui/permissive-mod-surface.md`](permissive-mod-surface.md) | Runtime-permissive injection gates (LD_PRELOAD/ptrace/bind), BackgroundRecord storage redirect limits, kernel-module opportunities (display/VSync/overlay, input, PWM, DVR), live N3 SD-OS telemetry | ⚠️ static/offline + live SD-OS |
| [`mods-and-ui/mod-framework-and-bionic.md`](mod-framework-and-bionic.md) | `odji-mods` loader (`flock` crash guard, `0.02` load delta), bionic API 28 `LD_PRELOAD` deadlock rule, render health signal, `aw99703-bl` powersave | ✅ |
| [`mods-and-ui/n3-mods-boot-carrier.md`](n3-mods-boot-carrier.md) | Stock `upgrade_test` saved-command + `ctl.loadrc` boot carrier for standalone mods on N3 `1300`/`1500` (flat `/vendor/odji_boot*` files, `dji_services` UI relaunch with `libodji_loader.so`, trigger merge/foreign guard, kill switches); Tinkerglass/n3sd autoboot use the same trigger slot | ✅ LIVE `1300`/38448 (2026-12-29) and `1500`/41539 (2027-01-01): cold boot, carrier re-armed, loader loaded mod, Enforcing, `/vendor` ro, 0 hooks/listener; ⚠️ single-trigger coexistence/kill-switch cold boot not live-tested |
| [`mods-and-ui/g3-1600-mods-audit.md`](g3-1600-mods-audit.md) | G3 1600 mod/host-tool port: SELinux `/data/local/odji` staging, symbol/PLT audit vs 1400, `menu-inject` guard, N3-only mods, keep-awake 1600 evidence; **complete 2026-12-23 live runtime** (8 mods loaded, display-hook target, input-guard/clip-poll/sounds/background/resource-redirect, background override, stock restore) | ✅ LIVE + ⚠️ static |

**2026-12-25 static follow-up (host-only):** `mods/api.h` state-dir helpers and loader/mod paths now honor `ODJI_STATE_DIR` and fall back to `/data/local/odji` when `/data/local/tmp/odji` is absent/denied (N3 `1300` denies `su` `/data/local/tmp`; G3 has no `shell_data_file` rules); host tools accept `--dev-state`/`ODJI_STATE_DIR`, `install_mods.py`/`odji_ctl.py`/`odji_agent.sh` fall back to base64 root-shell pushes, and `vendor_push.py` selects `19/31` or the stock `sys_perf` hook shell (`--transport auto|rce|sys_perf`). `mod_sounds` v0.1.0 remains host-tested (historical N3 buzzer-mute live 2026-12-04 is separate). Live N3 `0900`/`1300` flat `/vendor` mod bring-up remains gated; the permanent boot carrier prepared 2026-12-26 was live-verified on `1300`/38448 (2026-12-29) and `1500`/41539 (2027-01-01) and is documented in [n3-mods-boot-carrier](n3-mods-boot-carrier.md); see also [N3 root and persistence](../root-and-security/n3-root-and-persistence.md) §4 and [mods/README](../../mods/README.md).

## Related reports

- [G2 video display](../../mods/mods/g2-video0/README.md)
- [Analog video and the UI bridge](../sdr/analog-fm-cvbs-and-ui.md)
- [Display and CPU observations](../firmware/analog-cpu-re.md)
- [Comparison notes](ecosystem-comparison.md) and [analog design survey](analog-ecosystem-and-borrowables.md)

[Media and playback](g2-media.md) includes the G2 recording evidence.
