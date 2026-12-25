# Display Stack, Compositor, `libew_gls`, Overlay UI & Audio

Covers the N3/G3 graphics, input, Embedded Wizard (`libew_gls.so`), overlay/menu mods, OMX PC-video tunnel, and buzzer findings.

---

## 1. Display, Compositor & `dji_display` Driver

- **EW UI stack (`zv300-0900`):** `dji_glasses` (`gs_gui_init`) → `dlopen("libew_gls.so")` (`1,820` debug funcs in `.gnu_debugdata`, `31,798` total) → `libewrte_gfx_soft.11.00.so` (software-rendered EW 9.30 `gfx_soft`, no GPU) + `libewplatform_unity.so` (`EwGuiBspInitFromFile`, `disp_agent`) + `libimageloader.so` (`/dev/c2d`, `/dev/idec0`, `/dev/ion`).
- **Display config (`/system/etc/gui/zv90x_gui_disp.json`):** `1920×1080` `ARGB8_I32`, DSI port, `GRAP0` plane, `lcdc` composer.
- **Compositor (`liblw_compositor.so`):** `CompositorPriv` runs two threads (`PrivThread` 20 ms `event_wait` → `doComposing`; `VsyncThread` → `activateComposing`). Post-processing callbacks run in the display threads (`LcdcComposerDisplayThread 0x10dc40` / `ComposerC2D::displayThread 0x1139c0`), not `doComposing`.
- **`dji_display` ioctls (verified on `libdji_display.so`):** `51` `'I'` ioctls (`0x00..0x33`, including `ION_IOC_*` `0xc0204900..0xc0104906`).
- **EW middleware (`DjiGuiMw`):** 6 `duss_osal_msgq` queues, jumptable `@0x6285740` for `id < 0x301` (`769` entries, nanopb `pb_decode`), and `664` `__ew_mw_pushes` slots (`DjiGuiMwUpdatePushMsg @ 0x5e584e0` → `cbx` table `@ 0x618a008`).

---

## 2. On-Device Overlay, Analog Menu & Input Guard

- **Surface compositing (`analog-menu` v0.3.0 & `sdr-view`):** Scans `/proc/self/maps` for exact `1920×1080×4` (`8,294,400` B) `dmabuf` regions (writing strictly within verified `1920×1080` dmabufs prevents memory corruption), backs up obscured pixels, blits UI/canvas pixels, and triggers `odji_display_hook_repush()` (`mod_display_hook.so` interposing `duss_hal_display_push_frame`).
- **`mod_menu_inject.so`:** Injects a native **"ODJI"** row into `DuThemedControlsMainMenu` using `MxBindableAbstractMenu` slots (`55` Reload, `57` Dismiss, `60` Postreload; data source `11` Size, `12` At) via `libew_gls.so` GOT object-vtable offsets (`+0x6316bf0` main, `+0x6319460` more, fw `0900`). Writes `"analog"`/`"close"` to `/data/local/tmp/odji/menu.cmd`.
- **`mod_input_guard.so`:** Because `EVIOCGRAB` is denied on N3, current `input-guard` v0.2.0 (live-verified on N3 `0900`/`29024`) is plain `LD_PRELOAD` GOT/PLT interposition of `EwBspKeyEventProcess` and `EwBspTouchEventProcess` while `/data/local/tmp/odji/overlay-on` exists, muting stock UI navigation while `analog-menu` reads `/dev/input/event0` & `event3` directly. The earlier v0.1.0 inline trampoline failed on N3 (`mprotect trampoline failed`).
- **`analog-menu` features (host-tested):** 3 blades (`GOGGLE`/`ANALOG`/`AIR`), pending edit preview (`BACK` reverts), 15 s mode-switch trial auto-revert, `armed=1` safety lockout, `11×8` channel grid with `scan_mask` highlights, and 6 hot-reloadable role-based themes (`dji-dark`, `kestrel`, `ember`, `ice`, `mono`, `violet`).
- **`Status → Switch Aircraft` surface (static, N3 `fw 0900`):** Embedded Wizard auto-object `DuStatusMenu gUavSwitchDataSource` @ `0x640c730` (VMT `0x640c738`) with 16 exported slots: `onPopUpUavSwitchMenu` (`0x6418aa8`), `Button_activateAction` (`0x6418a98`), `Button__Init` (`0x6426c30`), `onCommit` (`0x6418b38`), `OnGetToSetUavType` (`0x6418b08`), `OnSetToSetUavType` (`0x6418b10`), `onHandleV1Switch` (`0x6418b00`), `onUpdateUav` (`0x6418ad8`), `onHandleFailure` (`0x6418ae8`), `onHandlePairFailure` (`0x6418af8`), `onPopMessageBox` (`0x6418b18`), `DismissCurrentMenu` (`0x6418ae0`), `DismissCurrentMenuWithFailure` (`0x6418af0`), `ConfigLUT` (`0x6418b40`), `ConfirmPairingF1Switching` (`0x640e3f8`), `HidePairingF1Dialog` (`0x640e3b0`). UI dispatch reads event source `+0x80` / id `+0x84`; id `8/0xd` triggers `ConfirmPairingF1Switching` + `HidePairingF1Dialog`. The same `MxBindableAbstractMenu` GOT-slot technique as `mod_menu_inject` applies; live verification pending.

---

## 3. Digital PC-to-Goggles Video (`OMX` Tunnel) & Buzzer Mute

- **Digital PC → goggles video (1080p60 H.264/H.265, visually confirmed 2026-12-04):** Uses the hardware OpenMAX tunnel `OMX.dji.video_decoder.avc.vc8000d` (`port 1`) → `OMX.dji.iv_renderer.yuv.extra_blending` (`port 0`, sink URL `0x0100000D`, NV12 stride `2048`, 16 decoder-in + 7 sink-sub buffers allocated *before* `OMX_SetupTunnel`/Idle) over TCP `5572` (`[u32le len][Annex-B AU]`). Requires `ODJI_PC_DISPLAY_RELEASE=1` release-fork (closing inherited fds and releasing the stock display owner) because opening `extra_blending` inside the live UI process hits `OMX_ErrorTimeout` (`0x80001011`).
- **Button beep mute (owner-confirmed 2026-12-04):** Button beeps come from the PWM buzzer (`buzzer_play(type, name, loop, vol)` / `buzzer_stop()` in `libapp_util.so`, driven by `/system/etc/audio/buzzer.json`), **not** `/system/etc/audio/*.wav`. Interposing or GOT-patching `buzzer_play` (return `1`) and `buzzer_stop` (return `0`) silences all buzzer sounds.

---

## 4. Live N3 Display, Backlight & Interrupt Profile (2026-12-21, SD-OS `0900`/`29024`)

Read-only measurement on `e3t_zv300` (fw `01.00.0900` / build `29024`, booted on
SD-card OS, zero UI actions, zero beeps):

- **No Android DRM/SurfaceFlinger stack:** `/sys/class/drm/`,
  `/sys/class/graphics/`, and `/sys/kernel/debug/dri/0` are absent; `dumpsys
  SurfaceFlinger` and `dumpsys display` report service not found. Display runs
  solely through `/dev/dji_display` (`10,122`) and `/dev/dji_c2d` (`10,121`).
- **Debugfs nodes:** `/sys/kernel/debug/dji_lcdc_debug/lcdc/sv_tests/` and
  `/sys/kernel/debug/dsi_host0/sv_tests/` contain self-test entries only (not
  triggered during read-only probing).
- **Live `/system/etc/gui/zv90x_gui_disp.json`:** confirmed `1920×1080`,
  `DUSS_PIXFMT_ARGB8_I32`, `DUSS_DISP_PORT_DSI`, `DUSS_DISP_PLANE_GRAP0`,
  `composer: "lcdc"`, `trigger_update: true`, `watchdog_enable: true`,
  `glb_alpha: 255`.
- **Backlight (`/sys/class/backlight/aw99703-bl`):** `brightness=1453`,
  `actual_brightness=1453`, `max_brightness=2047`, `bl_power=0`, `type=raw`,
  `scale=unknown`; I2C client `11-0036` (`aw99703-bl`) ramps `818 -> 1453` at
  boot (`dmesg`: initialized during `vop0_dly_work_t`, updated by
  `lcd_bright_task`; [telemetry](../sdr/radio-control-and-telemetry.md#temperature-and-battery-provenance)).
- **PWM map (`f804c000.pwm0`):** `pwm-3` (25 kHz, 50 %, inversed, enabled) is
  the fan output (`test_fan.sh` channel 3), `pwm-6` (50 kHz, 0 %, enabled) is
  `CrystalOscillatorObj` (WorkMode liveview/remote playback channel 6); `pwm-1`
  is the PWM buzzer (`libapp_util.so`/`test_buzzer` channel 1; disabled 0/0 at
  idle), `pwm-0`/`pwm-5` are fan/LCD capture inputs (`pwm0/capture`,
  `pwm5/capture`), and `pwm-2/4/7` are DT regulators (`E3T_ISP`, `E3T_ACPU`,
  `E3T_CODEC`). See
  [N3 display/VSync/input/PWM §1a](n3-display-vsync-input-dvr.md#1a-static-paneldt-and-pwm-ownership-map-2026-12-25-x6)
  ([analog DVR design](../sdr/analog-dvr-design.md#7-bench-plan--needs-the-goggles)).
- **Live interrupt deltas (1 s window, idle UI):**
  - `f34c0000.c2d` (IRQ 66): `60325 -> 60389` (**+64/s**).
  - `vop0_bld` (IRQ 218): `242260 -> 242513` (**+253/s**); `vop1_bld` (IRQ 219): `0`.
  - `dsi_host0_dsi_irq` (IRQ 64): `0`.
  - End-to-end glass-to-glass latency (live `sdr-view` / `pc-display`) remains to
    be measured with an external video/optical source.

---

## 5. Kernel-Module Opportunities and Caveats

See [Permissive-mode injection surface and kernel-module opportunities](permissive-mod-surface.md)
for the validated claims, validation checklist and full opportunity matrix. All
kernel-module proposals below are **HYPOTHESIS**, not implemented or verified;
the stock N3 panel IRQ cadence and `/proc/display` baseline are now measured
read-only in [N3 display/VSync, input/PWM and codec ABI](n3-display-vsync-input-dvr.md)
(60.000 Hz VSYNC, ~15.51 ms VSYNC→CFG offset), while true unique-field latency
and active userspace plane pushes remain open.

**Verified kernel config and exports (STATIC):** Embedded `autoconf.h` from
`kheaders.ko` (N3 `0900`, G3 `1400`/`1600`) has `CONFIG_KPROBES=1` and
`CONFIG_DEBUG_FS=1`, but `CONFIG_KPROBE_EVENTS`, `CONFIG_FTRACE`,
`CONFIG_TRACEPOINTS`, `CONFIG_TRACING` and `CONFIG_USB_MON` are absent, so
tracefs, tracepoints and usbmon are not compiled. `CONFIG_SECURITY_YAMA`,
`CONFIG_RT_GROUP_SCHED` and `CONFIG_DEBUG_CREDENTIALS` are absent (no Yama
LSM/`ptrace_scope`; global `sched_rt_runtime_us`/`sched_rt_period_us` sysctls
still exist). N3 `0900` builds `CONFIG_INPUT_UINPUT=1`, `CONFIG_INPUT_EVDEV=1`,
`CONFIG_PWM_SYSFS=1`, `CONFIG_GPIO_SYSFS=1`, `CONFIG_DRM_DJI=1` and
`CONFIG_DRM_DJI_VOP_V4=1`; G3 `1400`/`1600` have `CONFIG_DJI_BPF=1` and
`CONFIG_DRM_DJI=1` but not `CONFIG_RT_MON`. The N3 `0900` production kernel
`__ksymtab`/`__ksymtab_gpl` exports `register_kprobe`, `usb_register_driver`,
`usb_alloc_coherent`, `usb_alloc_streams`, `usb_submit_urb` and `pwm_request`
GPL-only, and `__ioremap`, `memremap`, `input_register_handler` and 18
`dji_display_*` symbols non-GPL (init/deinit plus 16 functions, including
`dji_display_wait_vsync`, `dji_display_set_timing`,
`dji_display_set_timing_gen`, `dji_display_set_scale`,
`dji_display_set_crop`, `dji_display_set_input_src` and
`dji_display_set_frame_offset`). `kallsyms_lookup_name` is unexported
(kprobe-based dynamic resolution is **HYPOTHESIS**); `put_cred` is `static
inline` and only `__put_cred` is exported.

- **Display overlay plane:** Existing evidence covers the 2-surface CPU blit
  (~442 MB/s of stores, 7–12 % of CPU3; [analog-intake-chroma-snr](../sdr/analog-intake-chroma-snr.md)
  §10), the family plane table (`VIDEO0=4`, `GRAPH0=5`, `GRAPH1=6`), live G2
  `VIDEO0` use, and the pending N3/G3 plane-6 `test_disp` validation. A user-space
  plane path is the lower-risk first test; the exported non-GPL `dji_display_*`
  API candidates (`set_input_src`, `set_frame_offset`, `set_scale`, `set_crop`,
  `set_timing`, `set_timing_gen`, `wait_vsync`, etc.) are available to a module,
  but no module is required for the user-space plane path and N3 plane-6/format
  use remains hardware-gated. A kernel module owning a plane would still have to
  respect the `dji_display` driver, compositor, panel timing and stock OSD. The
  `libew_gls.so` vtable offsets belong to `menu-inject`, not to the canvas
  overlay path.
- **VSync/genlock:** The N3 DT defines two panel nodes (`dji,boe_ek7930` and
  `dji,boe_rs035`) with identical 1920×1080@60 DSI 4-lane timings
  (148.5 MHz, 2200×1125 total; 16.0 ms active of 16.667 ms), and live
  `/proc/display/timing` selects `boe_ek7930_re[native]`; the
  `boe_rs035_platform_shutdown` symbol is the second panel driver source, not
  evidence of the active panel. Panel mode/VSync cadence are now known
  statically/live (§4 and
  [N3 display/VSync §1a](n3-display-vsync-input-dvr.md#1a-static-paneldt-and-pwm-ownership-map-2026-12-25-x6)),
  while panel emission latency and glass-to-glass latency remain unmeasured;
  the optical test plan is in
  [N3 display/VSync §5a](n3-display-vsync-input-dvr.md#5a-latency-decomposition-and-optical-test-plan-x6-2026-12-25).
  The exported non-GPL `dji_display_wait_vsync`,
  `dji_display_set_timing_gen`, `dji_display_set_timing`,
  `dji_display_set_scale`, `dji_display_set_crop`, `dji_display_set_input_src`
  and `dji_display_set_frame_offset` symbols are concrete API candidates for a
  kernel module; using them for N3 panel timing/genlock remains unverified.
  Phase 1 mapped all 18 signatures and found that `dji_display_wait_vsync` only
  enqueues/dequeues a wait entry with no `schedule()` call in static disassembly
  ([DJI kernel subsystems](../root-and-security/dji-kernel-subsystems.md)); a
  passive kprobe on the VOP IRQ handlers measured **60.000 Hz** VSYNC with a
  ~15.51 ms VSYNC→CFG offset in
  [Phase 4.2](n3-display-vsync-input-dvr.md#2-passive-vsyncteconfig-kprobe-live).
  The external survey's 100 Hz genlock gate
  is G3-only and excludes N3 60 Hz, so VSync-IRQ/genlock is not a demonstrated N3
  "biggest latency win" ([analog-ecosystem-and-borrowables](analog-ecosystem-and-borrowables.md)
  §3). Tracefs/VOP tracepoints are not compiled; measure with optical/high-speed
  capture or existing counters first.
- **Input:** `EVIOCGRAB` is denied on N3. Current `input-guard` v0.2.0 is
  `LD_PRELOAD` GOT/PLT interposition; the v0.1.0 inline trampoline failed on N3
  (§2 above). `CONFIG_INPUT_UINPUT=1` and `CONFIG_INPUT_EVDEV=1` are built-in,
  `input_register_handler` is exported non-GPL, and `CONFIG_KPROBES=1` is present
  (with GPL-only `register_kprobe`). Userspace `uinput` could synthesize events
  without a module if `/dev/uinput` is accessible (untested), while a kernel
  `input_handler` could observe buttons independent of an evdev grab for an
  emergency combo; module observation/injection is untested and must not arm or
  transmit.
- **PWM buzzer / DVR:** Existing UI mute interposes `buzzer_play`/`gs_buzzer_*`
  over the stock PWM path. `CONFIG_PWM_SYSFS=1` and `CONFIG_GPIO_SYSFS=1` are
  built-in on N3 `0900`; `pwm_request` is exported GPL-only and `leds-pwm.ko` is
  in the firmware image. Static audit now maps every channel (buzzer `pwm1`,
  fan `pwm3`, crystal `pwm6`, capture `pwm0`/`pwm5`, regulator `pwm2/4/7`;
  [N3 display/VSync §1a](n3-display-vsync-input-dvr.md#1a-static-paneldt-and-pwm-ownership-map-2026-12-25-x6)),
  but direct kernel PWM control is still untested and would require a
  GPL-compatible module. The 2026-12-21 N3 SD-OS live telemetry
  ([§4](#4-live-n3-display-backlight--interrupt-profile-2026-12-21-sd-os-090029024))
  maps `f804c000.pwm0`: `pwm-3` (fan, 25 kHz, 50 %, inversed, enabled), `pwm-6`
  (CrystalOscillatorObj, 50 kHz, 0 %, enabled) and `pwm-2/4/7` as
  regulator-owned;
  `/sys/class/backlight/aw99703-bl` reads `1453/2047`; idle IRQ deltas are `c2d`
  +64/s, `vop0_bld` +253/s and `dsi_host0_dsi_irq` 0/s; display has no
  DRM/SurfaceFlinger and uses `/dev/dji_display` + `/dev/dji_c2d`. Live N3 SD-OS
  hardware H.264 encode (`e3t_h264_testenc` PAL `640×288`/NTSC `640×240`, 10/10
  frames decoded clean; `/dev/codec-h264e` node, `lu_stride=768`) and
  `dji_media_server` holding `/dev/codec-h264e`, `/dev/codec-r2t`,
  `/dev/codec-cdma`, `/dev/ion` are recorded; raw ioctl ABI and zero-copy
  ION/dmabuf into `codec_h264e_e3t.ko` remain unverified (**HYPOTHESIS**;
  [analog-dvr-design](../sdr/analog-dvr-design.md)). Test the codec ioctls in
  user space before any kernel bridge. External USB video and host-driver
  options are covered in the [digital-video pages](../digital-video/README.md).
