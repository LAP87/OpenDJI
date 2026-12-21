# Goggles 3 SD OS 01.00.1600 (38460) — deep live validation

**Device:** G3 `e3t_zv902`, retail build `38460`, firmware `01.00.1600`,
kernel `5.4.123-rt59-g4d0cc6697013-ab38460`, booted from the second-sight
SD OS bundle (`androidboot.init_rc=/sdsvc.x`).

**Date:** 2026-12-20 22:51–22:56 CET (session 1/2 live, read-only) and
2026-12-21 follow-up checks.

**Method:** explicit `adb -s G3SDADB` only (product checked as
`e3t_zv902`), under the shared `flock /tmp/opencode/g3-hw.lock` hardware
lock. No flash, partition, SD-card, vendor or `/system` writes; no files
were created on the device. N3 was never targeted. Raw host evidence is
outside the repository under
`/home/lenny/.opendji-safe/g3-sdos-live-20261220/` (`session1/`,
`session2/`, `recover*/`, `check-latest/`).

**Status:** display/compositor, Iris/panel, service graph, root/SELinux,
mounts/internal-eMMC absence, camera/DSP/OP-TEE readiness and DVR config
are **LIVE** verified. Frame pixels, Real View entry/exit, an actual DVR
clip and reboot persistence are **BLOCKED** because the unit later left
SD OS during a concurrent live session (see "Device state incident").

## 1. Boot state, root ADB, SELinux, mounts and internal eMMC

LIVE from `adb -s G3SDADB shell`:

- `id`: `uid=0(root) gid=0(root)` with context `u:r:su:s0`.
- `getenforce`: `Permissive`; cmdline contains `enforcing=0
  androidboot.selinux=permissive` and `androidboot.init_rc=/sdsvc.x`.
  `ro.product.device=e3t_zv902`, `ro.build.version.incremental=38460`.
- Partition table shows **only the external SD card** (`mmcblk1`, four
  partitions `p1..p4`, 61,132,800 KiB). The internal eMMC controller
  `f9300000.dwmmc0` is absent from sysfs and there is no `mmcblk0`.
  `/dev/block/by-name/media -> /dev/block/mmcblk1p3`.
- Mounts (`/proc/mounts`, `/proc/self/mountinfo`):
  - `/` = `/dev/block/mmcblk1p2` (G3ROOT, ext4, `ro`)
  - `/data`, `/cache`, `/blackbox` = bind mounts from G3ROOT
    (`/.g3-android-38460/{data,cache,blackbox}`, `rw`)
  - `/vendor` = `/dev/block/mmcblk1p4` (G3VENDOR, ext4, `ro`)
  - `/mnt/media_rw/emulated` = `/dev/block/by-name/media` (G3VIDEO, exFAT,
    `52G`, 1.1 MiB used); `/mnt/media_rw/sdcard0` is a symlink to
    `/mnt/media_rw/emulated`.
- Expected stock service graph is running (`init.svc.*` and processes):
  `dji_sys`, `dji_glasses`, `dji_media_server`, `dji_camera3`,
  `dji_dsp`/`ss_dsp_manager`, `dji_arhome`, `dji_audio`, `dji_charger`,
  `dji_gfsk_agent`, `dji_sdrs_agent`, `dji_wlm`, `dji_network`,
  `dji_sw_uav`, `dji_agent`, `dji_ftpd`, `vold`, `adbd`,
  `tee-supplicant`, `interconnect_service`, `sys_perf_log`, `logd`,
  `servicemanager`, `netd` and the five `usb_bulk_raw*` services.
  `dji_upgrade`, `dji_sec` and `dji_amt` are excluded as designed.

## 2. Stock UI, compositor, panel and Iris (LIVE)

Evidence comes from `/proc/display/*`, `/proc/interrupts`, `/dev`/sysfs and
captured `dmesg`/`logcat` while the stock UI had been up for ~74 minutes.

- `/proc/display/status`:
  - VOP0 (`vop_lcdc0`): `1920x1080@100`, output port `DSI2DSI(on:1)`;
    plane 5 (`gfx0`) owned by PID 651 (`dji_glasses`), plane 6 (`gfx1`)
    owned by PID 611 (`dji_arhome`), plane 7 (`wrb`) owned by PID 607
    (`dji_media_server`). VOP1 (`vop_lcdc1`, PID 651): `1280x720@59`,
    port `MIPI-DSI(on:1)`.
  - `/proc/display/plane`: `gfx0` frame counter 18 / repeat 442,753;
    `gfx1` frame counter 1 / repeat 442,948; `wrb` frame counter 221,489
    (in queue 1, out queue 0), zero dropped frames reported; plane 7
    (`wrb`) is active at ~50 fps.
  - `/proc/display/irq`: VOP0 VSYNC 443,625 / BLANK 443,623 / ERROR 0;
    VOP1 VSYNC 265,154 / BLANK 265,154 / ERROR 0. Kernel interrupt
    counters also show active `vop0_bld` (1,774,229) and `vop1_bld`
    (795,644).
- `dmesg` display bring-up:
  - Panel selection: BOE candidate failed ID check; `seeya_049wd0x`
    matched both IDs (`0x0`/`0x80`) and was selected as the current
    panel; panel power-on succeeded; `lcdc out_en=1`.
  - Iris6: firmware `iris6.fw` + `p11_iris6_ccf{1,2,3}b.fw` loaded; chip
    version `0x6936`; `iris_lightup_exit_abyp` exited ABYP; `iris_lightup`
    completed; `IRIS_LOG` configured types `0x28=5` and `0x2f=0` from
    `dji_glasses`; `iris6_lcdc_enable` done.
  - Compositor: `CompositorPrivT` (PID 611) acquired `gfx1` then `gfx0`,
    pushed first frames; `dji_glasses` pushed `gfx0` and stopped the boot
    logo (`vop 0 plane 5 is updated by user, stop logo`).
- Runtime logs while UI was running:
  - `DISPSRVW: recycle_fb vop0/vop1` task/vsync counters increased
    continuously (~100 Hz VOP0 / ~60 Hz VOP1).
  - `OMXLcdcWBSource` logged the LCDC write-back producer at
    `fps 50.041701` (frame counter 221,761).
  - `dji_glasses` (124 threads) continuously logged
    `gs_pq_enhancer_get_cfg ... iris cfg type 166/167` and
    `gs_backlight_monitor_temperature`: panel temperatures left ~42.8 °C,
    right ~40.7–41.4 °C. Thread names include `ew_gui_thread`,
    `disp_frame_recy`, `lcdc_on_off_task`, `lcdc_monitor_tas`,
    `lcdc_bright_task`, `dspf_*`, `media_service_g` and `dji_glasses`.
- `dji_glasses` mappings contain dmabuf surfaces, including two mappings
  of exactly 8,294,400 B (1920×1080×4) (`7438fbc000-74397a5000` and
  `74397a5000-7439f8e000`) plus 720p-sized surfaces.
- `/dev/dji_display` and `/dev/ion` exist; `/dev/fb0` and `/dev/dri` do
  not exist (expected: display is owned through `dji_display`, not DRM).
  `/sys/kernel/debug/iris/iris_func_status`, `esd_cnt_iris` (`0`),
  `iris_cont_splash` (`3`) and `/sys/kernel/iris/panel_sn_in_fw` are
  present; there is no `/sys/class/backlight` device (brightness is
  managed by `dji_glasses`/Iris, matching the 1600 port notes).

**Frame-pixel capture (not completed):** `/data/lastframe.bin` does not
exist, and the stock `test_disp` factory tool is not a passive observer
(it opens `/dev/dji_display`, configures planes and has previously been
observed to leave orphaned processes), so it was not run. A read-only
attempt to dump the 1920×1080 dmabuf mappings from `/proc/651/mem`
returned 0 bytes (the `adb exec-out`/`dd` invocation needs correcting to
separate arguments or an on-device helper). No pixel buffer was obtained;
frame production is established by the kernel frame/IRQ/writeback counters
and compositor/IRIS logs above, not by a captured image.

**Debugfs caution:** reading `/sys/kernel/debug/iris/iris_loopback_debug`
is not passive: the read triggered `iris_reset()`,
`iris_init_one_wired()` and `iris_loopback_validate` in `dmesg`
(`loopback validate success`). The display remained operational after it,
but future validation should treat that node as a test command and avoid
reading it.

## 3. Real View / see-through (BLOCKED live; mechanism mapped offline)

The stock UI/feature is called **VST** (video see-through) internally:
`dji_media_service.json` declares `liveview.vst.supportable=true`;
`libew_gls.so` exposes `DeviceVST*` / `DuVSTStateSwitchWorker_*` and the
`DuNoviceGuidanceVST*` tutorial; `libWorkModeLiveview.so` has
`setVstModeAsync`/`setVstStateAsync`; `libapp_util.so` exposes
`gs_set_vst_mode`/`gs_set_vst_state` and related wrappers.

Two stock, non-property control paths exist in the firmware:

1. **Stock media-server test FIFO** — `cam_test_vst.sh` and
   `test_record_script.sh` create `/blackbox/test_binder_fifo`, run
   `test_binder < FIFO`, write `8` (set-parameter mode), then
   `liveview_vst_state 0 1` (enter) or `liveview_vst_state 0 0` (exit),
   and finally `x` to terminate, removing the FIFO. `enable_2d_vst_mode`
   additionally writes `liveview_vst_mode 0 0`; 3D mode uses `0 2`;
   `liveview_vst_type 0 0` selects normal VST.
2. **DUML test helper** — `toggle_vst.sh` sends
   `dji_mb_ctrl -S test -R diag -g 28 -t 0 -s 53 -c 2 ...04020a000`
   and checks logcat for `set vst state to ON` / `OFF`.

No dedicated Android property for entering real view/see-through was
found (`dji.goggles.mode=released` and `glass_mode` are unrelated 2D/3D
state). A UI touchpad gesture can also trigger VST (the touchpad tutorial
strings and `DuVirtualLv*` UI state), but that requires physical input.

Live entry/exit was **not tested**: the device was no longer on
`G3SDADB` when the follow-up session was due, and the media-server FIFO
path itself is a write to `/blackbox` plus a service state change that
must be performed and reverted under the hardware lock with
`dji_glasses`/camera healthy. The stock scripts also write temporary
logs/FIFOs under `/blackbox`, which must be removed afterwards. When
`G3SDADB` is available, test via the test-FIFO method (enter 2D VST,
observe `/proc/display/status` + `dmesg` VST pipeline logs, then exit with
`liveview_vst_state 0 0`, remove FIFO/temp logs); do not use bare
`dji_mb_ctrl` without the explicit G3 port selection.

## 4. Camera, DSP and OP-TEE (LIVE readiness)

- **Camera:** `dji_camera3` (PID 621, child of
  `start_dji_camera.sh` PID 610) is running; `dji.camera_service=1`,
  `init.svc.dji_camera3=running`; `/sys/bus/platform/devices/f3000000.e3t-camera`
  and `f31c0000.combo_phy` are `active` with runtime_usage 1; `dji_arhome`
  and `cam_logcat`/`cam.log` are active. `dmesg` shows `CameraService`
  liveview/capture/full-function init completing:
  `camera service init successfully`. `dji_camera3` logs a repeating
  warning `Local channel send message fail ... target 0x801 ... Connection
  refused` (and `DUSS43` timeout) roughly once per second; the process
  stays alive and camera runtime PM is active. This is recorded as an
  observed standalone-bench warning, not a service crash. MCTF2/VTX
  power domains are suspended while not streaming (expected).
- **DSP:** `ss_dsp_manager` (PID 612) is running; `ask_dsp_driver` and
  `ask_dsp_pm` modules are loaded; `/dev/dsp_core0` and `/dev/dsp_core1`
  exist. `dmesg` records dsp-0 and dsp-1 clock/power acquire, halt, boot
  IRQ (`irq_sft_status 0x00000001`) and `launch dsp-0/1` success;
  boot IRQs fired once each (`dsp_core0_boot=1`, `dsp_core1_boot=1`) with
  error IRQs `0`; periodic `DSPF dsp:0/1 monitor thread ...` logs are
  present. After boot the DSP power domains (`DSP1`, `DSPSUB`,
  `DSPSUB_OTHER`) are `off-0` (idle release expected).
  Observed non-fatal warnings in the boot log: `sh_mem: failed map shared
  memory` for two fixed shared-memory ranges during `ss_dsp_manager`
  init, and `ask_dsp_err: [dsp_dump_regs] dsp-0/dsp-1 fhalted timeout for
  regs dump` (`CDCFG=0 CDSTAT=0`) during idle release after successful
  launch. They did not prevent the manager/services from running; no
  fatal DSP panic or boot failure was observed.
- **OP-TEE:** kernel `optee` driver revision 3.2 initialized
  (`optee: initialized driver`); `/dev/tee0` and `/dev/teepriv0` exist;
  `tee-supplicant` (PID 600) is running. `/blackbox/system/teec.log`
  has only:
  - `rpmb_dev_type is UFS? : 0`
  - `read_cid: Could not open /sys/class/mmc_host/mmc0/mmc0:0001/cid`
    (twice); mmc0/internal eMMC is intentionally absent in the SD OS, so
    this TEES/RPMB CID error is expected and not a TEE failure.
  No TEE panic/assert was found. No TA/xtest transaction was attempted;
  this is driver + supplicant + device-node + log verification.

## 5. G3VIDEO DVR readiness (config LIVE; recording BLOCKED)

- `/system/etc/media_storage_conf.json` in SD OS is the second-sight
  patched variant: `master_device=STORAGE_MGR_DEV_INDEX_INTERNAL`; both
  storage entries use `vold_client_id=DUSS_STORAGE_EMMC0` with
  `check_speed=false`, roots `/mnt/media_rw/emulated` and
  `/mnt/media_rw/sdcard0` (symlink to `emulated`), i.e. both resolve to
  the G3VIDEO exFAT SD partition.
- `/system/etc/recorder_cfg.json`: `NormalRecord`, `BackgroundRecord` and
  `3DVideoRecord` enabled, `RecordStreamSink` disabled; H.264 video-only
  recorder, 1920×1080, 50 fps default, bitrate 30,000,000; recorder
  channels reference `zv900_liveview_lcdc_chn`/`zv902_3d_vst_chn`.
- Required devices/modules: `/dev/hx280` and `/dev/hantrodec` exist;
  `vc_encoder`, `vc_decoder`, `codec_pm`, `codec_h264e_e3t`,
  `codec_h265e_e3t`, `codec_cdma_e3t`, `codec_r2t_e3t`,
  `vc_encoder_pm_jpeg` are loaded; `/system/lib64/libMediaRecorderClient.so`
  and `/system/bin/test_record_client` exist.
- G3VIDEO tree before any test: `DCIM/` (empty) and
  `MISC/{dji_finfo.db,FC8282.db,THM,IDX}`; `df` shows 52G with 1.1 MiB
  used. No files were added or removed.
- Existing baseline log noise from `dji_glasses`/`dji_media_server`:
  `MediaRecorderClient record server get param failed ret=-1007` /
  `MediaRecorderServer Acquire playlist failed ... Get param failed
  ret=-1007` about once per second (present before any DVR test).
- **Blocked:** no clip was recorded and no DVR helper was pushed because
  `G3SDADB` disappeared. The prebuilt ARM64 Android-28 helper exists
  locally at
  `/home/lenny/Projekt/ODJI-sd-builder/tools/dvr/build/odji-dvrctl`
  (17,896 B, SHA-256
  `b1655bd13174c95c6df21e54ee8b3a10ef9974f3e1bc31459d0d09cd47f58532`),
  links only `libdl.so`/`libc.so`. The planned safe test (when hardware
  returns) is: push only to `/data/local/tmp` or `/data/local/odji`, run
  read-only `status`/`info`, then `record --seconds 3` (NormalRecord
  id 0; never id 1), verify a new `DCIM/.../DJI_*.MP4` (or configured
  path) on `/mnt/media_rw/sdcard0` / `/mnt/media_rw/emulated`, pull and
  inspect with `ffprobe`, remove only the new test file, verify the
  directory/DB state, and restart `dji_glasses` via
  `setprop dji.glasses_service 0/1` because the standalone helper
  replaces the `client_gui` media-server listener. Back up/check
  `MISC/dji_finfo.db` before/after if the recorder updates it.

## 6. Reboot persistence and the device-state incident (BLOCKED)

This track did not attempt a reboot. During the live window, **another
track's concurrent mods session** (its own lock holder, starting around
23:00 local and documented under
`/home/lenny/.opendji-safe/g3-1600-live/mods-live-20261220/`) ran
`odji_ctl start` to kill/relaunch `dji_glasses` with preloads. Host
kernel USB logs show:

- 23:01:25 — the SD OS USB device (`Goggles 3 SD ADB`, serial `G3SDADB`)
  disconnected.
- 23:01:33 — a stock-composite device appeared on the same USB port
  (`2ca3:0020`, stock product/serial) with RNDIS, mass storage and five
  `ff/43/01` bulk interfaces; the mass-storage LUN exposed the G3VIDEO
  exFAT partition.

Follow-up checks from 23:02 onwards and at 03:50 UTC / 04:50 CET on
2026-12-21 found `G3SDADB` absent. G3-only Toolya attempts from this
track (USB devpath 3-2, never N3) and the concurrent track's sweep of
all five `ff/43/01` interfaces returned no DUML handshake response; a
libusb device reset (`device.reset()`) did not change the state; G3
RNDIS did not answer DHCP/ping; `adb devices -l` showed no G3 ADB
transport. The stock composite remained stable for
hours, i.e. it was not a boot loop. This is consistent with the stock
boot not reaching `dji_sys`/the second-sight autoboot settle check after
the unclean SD-OS exit (or another early-boot stall); the exact cause
could not be read without ADB or a serial console. A cold power cycle
(power button/hardware reset) is required to recover the unit; once
`G3SDADB` returns, the remaining live items can be resumed. The SD card
was not formatted, reprovisioned or modified by this track, and the
autoboot installation was not touched.

## 7. ODJI-sd-builder `custom_os_hook` live-test assessment

**Cannot be safely live-tested in place on the current SD card.**

- The current card is provisioned with the second-sight bundle. Its
  bootstrap (inside the kexec `rootfs.cpio.gz`, which lives in the
  installed autoboot payload on internal `/data/g3_sd_boot`) pins the
  on-card `sdsvc.x` SHA-256 as
  `0ccb319c90069706d2ac34e36a961f28a20c7121590b680d5f764e46c07b3b98`
  (`G3ROOT_CODE_MISMATCH` check). An offline hook build with
  `--option custom_os_hook=1` (re-run 2026-12-21 against ODJI-sd-builder
  `a4ad2f0` and the live-extracted 38460 artifacts) emits:
  - `sdsvc.x` SHA-256
    `5d91aea2576dc4f9452eb96c4220306e1bdd105d1ad3518dc23cc8f19c359464`
    (`service g3_custom_os /system/bin/dji_glasses`, `LD_PRELOAD
    /vendor/g3_custom_os.so`, `G3_CUSTOM_OS=1`,
    `G3_CUSTOM_OS_SCRIPT=/data/g3/custom_os_handoff.sh`, `trigger
    sd_os_handoff` after `setprop dji.glasses_service 1`)
  - `g3_custom_os.so` 3,464 B, SHA-256
    `15f159f586e0518e5018a0fa1416a2bfd2224f4e890fd7b1187736fd166594fc`
  - `rootfs.cpio.gz` SHA-256
    `acf051caf5e2bd93992c47a5bff4f75af869a009117de447a1220975f14efb93`
    with the new pinned `sdsvc.x` hash.
- Writing only the new `sdsvc.x` to G3ROOT would fail the bootstrap
  hash check on the next boot and enter `restart_stock`. A valid test
  requires updating the **whole kexec payload** (`rootfs.cpio.gz` with
  the new bootstrap pin plus `sdsvc.x`), plus adding a flat
  `/vendor/g3_custom_os.so` to read-only G3VENDOR and a
  `/data/g3/custom_os_handoff.sh` under G3ROOT's data tree (the overlay
  policy preserves `build.prop` and `lib64/gps.default.so`). On the
  running SD OS, G3VENDOR is `ro` and internal `/data/g3_sd_boot` is not
  even mounted (internal eMMC disabled), so the card/payload cannot be
  updated from the running system.
- The hook also starts a second `/system/bin/dji_glasses` carrier with
  `LD_PRELOAD` while the stock `dji_glasses` service is concurrently
  armed, and expects a user-supplied handoff script; this needs a
  deliberate boot test and cleanup, not an ad-hoc change to the known-good
  card.
- **Required for live test:** a separate microSD card provisioned with a
  fresh ODJI-sd-builder `g3-38460` bundle built with
  `--option custom_os_hook=1` (and the local overlay staged/baked with
  `--map /vendor=/ --map /data=/.g3-android-38460/data`), or an
  explicitly approved full re-provision of this card plus reinstall of
  the autoboot kexec payload to internal `/data/g3_sd_boot` after a
  clean stock boot. Verify `/data/g3/custom_os_handoff.sh` execution
  marker and that stock UI stays alive on a missing script as the
  fail-closed fallback. Until then, only the offline build/ELF/service
  assertions are verified.

## 8. Remaining live items when G3SDADB returns

1. Re-verify `adb devices -l` and product `e3t_zv902`; do not touch N3.
2. Corrected read-only frame capture (`adb exec-out dd if=/proc/<pid>/mem
   bs=4096 skip=<page> count=2025` with separate argv, or a small
   `/data/local/tmp` helper) and/or a safe preloaded `capture` mod.
3. Real View/VST enter + exit via the stock `/blackbox/test_binder_fifo`
   path, with display/log/status verification and cleanup.
4. DVR 3-second NormalRecord clip to G3VIDEO using `odji-dvrctl`, pull,
   `ffprobe`, remove test clip, restore stock UI listener.
5. Safe orderly reboot persistence test only if explicitly allowed after
   the hardware is recovered (autoboot must return to `G3SDADB`).
6. `custom_os_hook` live boot only on a separate provisioned card.
