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
- **`mod_input_guard.so`:** Because `EVIOCGRAB` is denied on N3, `input-guard` inline-hooks `EwBspKeyEventProcess` and `EwBspTouchEventProcess` in `libew_gls.so` with a 16-byte AArch64 branch (`ldr x16, #8; br x16; .quad handler`) + trampoline while `/data/local/tmp/odji/overlay-on` exists, muting stock UI navigation while `analog-menu` reads `/dev/input/event0` & `event3` directly.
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
  `scale=unknown`.
- **Live interrupt deltas (1 s window, idle UI):**
  - `f34c0000.c2d` (IRQ 66): `60325 -> 60389` (**+64/s**).
  - `vop0_bld` (IRQ 218): `242260 -> 242513` (**+253/s**); `vop1_bld` (IRQ 219): `0`.
  - `dsi_host0_dsi_irq` (IRQ 64): `0`.
  - End-to-end glass-to-glass latency (live `sdr-view` / `pc-display`) remains to
    be measured with an external video/optical source.
