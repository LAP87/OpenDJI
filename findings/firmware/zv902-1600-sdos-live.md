# Goggles 3 SD OS 01.00.1600 (38460) — deep live validation

**Device:** G3 `e3t_zv902`, retail build `38460`, firmware `01.00.1600`,
kernel `5.4.123-rt59-g4d0cc6697013-ab38460`, booted from the second-sight
SD OS bundle (`androidboot.init_rc=/sdsvc.x`).

**Date:** 2026-12-20 22:51–22:56 CET (session 1/2 live, read-only),
2026-12-21 follow-up checks and **2026-12-23 follow-up live session** (§8).

**Method:** explicit `adb -s G3SDADB` only (product checked as
`e3t_zv902`), under the shared `flock /tmp/opencode/g3-hw.lock` hardware
lock. No flash, partition, SD-card, vendor or `/system` writes; no files
were created on the device. N3 was never targeted. Raw host evidence is
outside the repository under
`/home/lenny/.opendji-safe/g3-sdos-live-20261220/` (`session1/`,
`session2/`, `recover*/`, `check-latest/`) and the 2026-12-23 follow-up at
`/home/lenny/.opendji-safe/g3-sdos-live-20261223/` (`frame/`, `capture/`,
`vst/`, `dvr/`, `reboot/`).

**Status:** **LIVE verified**, including the 2026-12-23 follow-up: display/
compositor, Iris/panel, service graph, root/SELinux, mounts/internal-eMMC
absence, camera/DSP/OP-TEE readiness, DVR config, **live dmabuf frame
capture**, **Real View/VST enter+exit**, an actual **3-second DVR H.264 clip**
and **orderly reboot persistence** (SD OS returns to `G3SDADB` with stock UI
and intact G3VIDEO). `custom_os_hook` was live-validated in place on
2026-12-23 after a user-approved card reprovision (§7.1): the boot hook marker
executed in `dji_services`, stock UI stayed healthy, a missing script failed
closed, and G3VIDEO media was restored from the verified backup. The
2026-12-20/21 session's device-loss incident is kept below as history.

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

**Frame-pixel capture:** *Initial status (2026-12-20, superseded by §8.1):*
not obtained in that session (read-only `/proc/<pid>/mem`/`dd` attempt failed
and the stock `test_disp` factory tool was deliberately not run).
**Completed 2026-12-23** using `mod_capture` inside `dji_glasses`: see §8.1
(two 8,294,400 B surfaces; `/proc/<pid>/mem` on the dmabuf mapping itself
returns EIO because it is a PFNMAP mapping).

**Debugfs caution:** reading `/sys/kernel/debug/iris/iris_loopback_debug`
is not passive: the read triggered `iris_reset()`,
`iris_init_one_wired()` and `iris_loopback_validate` in `dmesg`
(`loopback validate success`). The display remained operational after it,
but future validation should treat that node as a test command and avoid
reading it.

## 3. Real View / see-through (mechanism mapped; LIVE-verified 2026-12-23 — §8.2)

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

**Initial status (2026-12-20, superseded by §8.2):** live entry/exit was
**not tested** at that time: the device was no longer on `G3SDADB` when the
follow-up session was due, and the media-server FIFO path itself is a write
to `/blackbox` plus a service state change that must be performed and
reverted under the hardware lock with `dji_glasses`/camera healthy. The
stock scripts also write temporary logs/FIFOs under `/blackbox`, which must
be removed afterwards. The planned follow-up was the test-FIFO method (enter
2D VST, observe `/proc/display/status` + `dmesg` VST pipeline logs, then exit
with `liveview_vst_state 0 0`, remove FIFO/temp logs; do not use bare
`dji_mb_ctrl` without the explicit G3 port selection). **Completed
2026-12-23 via the stock test FIFO: VST enter+exit verified (VOP0 switched
@100→@59 with video plane 4 active, then plane 4 disabled and writeback
restored) — see §8.2.**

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

## 5. G3VIDEO DVR readiness (config LIVE; recording LIVE-verified 2026-12-23 — §8.3)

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
- **Initial status (2026-12-20, superseded by §8.3):** no clip was recorded
  and no DVR helper was pushed in that session because `G3SDADB` disappeared.
  The prebuilt ARM64 Android-28 helper exists locally at
  `/home/lenny/Projekt/ODJI-sd-builder/tools/dvr/build/odji-dvrctl`
  (17,896 B, SHA-256
  `b1655bd13174c95c6df21e54ee8b3a10ef9974f3e1bc31459d0d09cd47f58532`),
  links only `libdl.so`/`libc.so`. The planned safe test was: push only to
  `/data/local/tmp` or `/data/local/odji`, run read-only `status`/`info`,
  then `record --seconds 3` (NormalRecord id 0; never id 1), verify a new
  `DCIM/.../DJI_*.MP4` (or configured path) on `/mnt/media_rw/sdcard0` /
  `/mnt/media_rw/emulated`, pull and inspect with `ffprobe`, remove only the
  new test file, verify the directory/DB state, and restart `dji_glasses` via
  `setprop dji.glasses_service 0/1` because the standalone helper replaces
  the `client_gui` media-server listener. Back up/check `MISC/dji_finfo.db`
  before/after if the recorder updates it. **Completed 2026-12-23:**
  `odji-dvrctl --path /mnt/media_rw/emulated/ODJI_DVR_38460_TEST.MOV record
  --seconds 3` produced a 3.48 s / 91-frame H.264 High 1920x1080 yuv420p MOV
  (2,637,203 B, `ffprobe` verified), `MISC/dji_finfo.db` MD5 was unchanged,
  the test clip was removed and stock `dji_glasses` restarted — see §8.3.

## 6. Reboot persistence and the device-state incident (reboot LIVE-verified 2026-12-23 — §8.4)

**Initial status (2026-12-20/21, superseded by §8.4):** this track did not
attempt a reboot in that session. During the live window, **another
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
(power button/hardware reset) was required to recover the unit; it
subsequently returned to `G3SDADB` SD OS and the remaining live items (frame
capture, VST enter/exit, DVR clip, orderly reboot) were completed on
2026-12-23 (§8.1–§8.4). The SD card was not formatted, reprovisioned or
modified by this track in that incident, and the autoboot installation was
not touched.

## 7. ODJI-sd-builder `custom_os_hook` — initial assessment and live validation

**Initial assessment (2026-12-21; superseded by the approved reprovision and
live validation in §7.1): cannot be safely live-tested in place without a
full card reprovision.**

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

### 7.1 Live validation in place (2026-12-23, completed)

The user approved reprovisioning the current card after the 15 existing
G3VIDEO clips and MISC DBs were backed up and SHA-256 verified at
`/mnt/storage/lenny/Bilder/DJI/G3_SD_20261223/` (10 root `.mov`, 5
`DCIM/100MEDIA/DJI_0001..0005.MOV`, `MISC/dji_finfo.db` + `FC8282.db`).
The card was moved through a USB reader only for that backup, then returned
to G3; the stock boot had to be restored first (a concurrent tinkerglass RAM
install was undone, orphaned `tgd`/`tinkerglass_*` processes stopped and the
stock `dji_glasses` service restored before cloning `/vendor`).

- **Build + overlay:** a fresh ODJI-sd-builder `g3-38460` bundle built against
  `/home/lenny/.opendji-safe/g3-1600-live/extracted` with
  `--option custom_os_hook=1 --overlay` produced `sdsvc.x` SHA-256
  `5d91aea2576dc4f9452eb96c4220306e1bdd105d1ad3518dc23cc8f19c359464`,
  `g3_custom_os.so` 3,632 B SHA-256
  `0343d4d89ed4028886b4da1d27be98148cbba89a7db2e99f552bfb197e87c2ac`, and
  `rootfs.cpio.gz` SHA-256
  `66b9f3d7a40bd863a5a6c15084a6af0968159fd26d7fcb6db6d7e35ead876e6a`
  whose bootstrap pins the new `sdsvc.x`. The local overlay added
  `/vendor/g3_custom_os.so` (0644, `vendor_file`) and
  `/data/g3/custom_os_handoff.sh` (0755, `system_data_file`, test probe).
- **Reprovision:** stock G3 (`e3t_zv902`/38460, permissive root ADB, empty
  `ro.boot.init_rc`) reformatted the card with second-sight `format-sd
  --yes --root-uuid 93b23bac-8660-4283-b03d-ac2486771954` (the stale backup
  GPT had to be wiped after the first `sgdisk` CRC failure), `provision-sd`
  staged the bundle, and `install-autoboot --replace-hook` installed the new
  kexec payload into internal `/data/g3_sd_boot` + `/vendor/g3_sd_boot`
  (old proxy backed up). Because stock `/vendor` held the pre-existing
  autoboot proxy/`g3_sd_boot` artifacts, both G3VENDOR and the G3ROOT
  `.g3-android-38460/vendor` subtree were cleaned back to factory
  `lib64/gps.default.so` SHA-256 `57a7043d…` and `build.prop` SHA-256
  `ec214126…` before staging the flat overlay file; overlay labels/modes and
  hashes were verified on the mounted partitions.
- **Boot hook (LIVE):** after reboot the new SD OS came up as
  `G3SDADB`/`e3t_zv902`/38460 with `ro.boot.init_rc=/sdsvc.x`, root/permissive,
  `sys.g3_sd_os.handoff_ready=1`, `init.svc.g3_custom_os=stopped` (oneshot
  exit 0), and stock `dji_glasses` running in `u:r:dji_services:s0` with VOP0
  `1920x1080@100` and all stock services healthy. `/data/g3/custom_os_live_marker`
  showed `custom_os_handoff=ran`, `arg1=boot`, uid root with context
  `u:r:dji_services:s0`, and `LD_PRELOAD` unset in the child; no lingering
  `g3_custom_os` process remained.
- **Fail-closed fallback (LIVE):** renaming the script to `.disabled`,
  removing the marker and rebooting produced no marker and no
  `g3_custom_os` process while the stock UI stayed running in
  `u:r:dji_services:s0` (`init.svc.dji_glasses=running`). Restoring the
  script and rebooting reproduced the marker; the test marker was then
  removed and the backed-up 15 videos + MISC DBs were pushed back to G3VIDEO
  and SHA-256 verified against the host backup.
- **Evidence:** `/home/lenny/.opendji-safe/g3-custom-os-20261223/`
  (`bundle-hook/`, `overlay/`, `reprovision/`, `evidence/boot-hook-pass/`,
  `evidence/fallback-missing-script/`, `evidence/final-boot/`). The overlay
  test script remains at `/data/g3/custom_os_handoff.sh`; the marker was
  cleared, G3VIDEO media is restored, and the device was left on the new
  SD OS with no test daemon/helper.

## 8. 2026-12-23 follow-up live validation (completed)

Device returned to `G3SDADB` SD OS; every session was serialized with
`flock /tmp/opencode/g3-hw.lock`, explicit `adb -s G3SDADB` and product
`e3t_zv902` checks; N3 was never targeted. Evidence:
`/home/lenny/.opendji-safe/g3-sdos-live-20261223/` (`frame/`, `capture/`,
`vst/`, `dvr/`, `reboot/`).

### 8.1 Frame capture (LIVE) — `frame/`, `capture/`

- `/proc/<pid>/mem` reads on the 1920x1080 dmabuf mappings fail with `EIO`
  (`dd` and a static raw-syscall `pread64` helper both returned EIO at the
  mapping address), because device-dmabuf `VM_PFNMAP` mappings are not
  readable via GUP. The read-only host-side `dd` approach is therefore not
  viable; the stock `test_disp` tool was not used.
- Built `mod_capture.so` (fixed `CAP_DIR` string formatting so it compiles),
  loaded it inside `dji_glasses` via `libodji_loader.so` + enabled marker,
  touched `/data/local/odji/capture-on`, and pulled:
  - `capture-0.argb` and `capture-1.argb`, each 8,294,400 B (1920x1080x4),
    `capture.meta` `width=1920 height=1080 stride=1920 bpp=4 format=argb
    surfaces=2 frame=1`, `capture.state` `surfaces=2 captures=1`,
    `capture.log` `capture: 2/2 surfaces, frame=1`.
  - Raw SHA-256: `161df4ecda54bb6a…` (`capture-0`) and
    `1080949af4b5c7f3…` (`capture-1`); surface0 vs surface1 differ in 8,037 bytes (live surface updates).
  - Converted via `mods/host/capture_pack.py --meta capture.meta` to
    `capture-0.png` / `capture-1.png`: 63,306 / 63,307 unique RGB colors,
    2,073,271 non-black pixels each, full 1920x1080 bbox, alpha all 255,
    mean RGB `(153.97,136.30,6.28)` / `(153.97,136.29,6.24)`.
  - `/proc/display/status` during capture showed VOP0 `1920x1080@100`,
    `plane 5 gfx0` owned by the capture `dji_glasses` PID, `plane 7 wrb`
    active by `dji_media_server`.
- Cleanup removed the capture mod/loader/log/raw files from `/data/local/odji`
  and restored stock `dji_glasses`.

### 8.2 Real View / VST enter + exit (LIVE) — `vst/`

Used the stock test FIFO path (`/blackbox/test_binder_fifo` +
`/system/bin/test_binder`, sending `8` then `liveview_vst_state 0 1` / `0 0`,
then `x`; actual busybox is `/system/xbin/busybox`, not `/system/bin`):

- **Enter (`liveview_vst_state 0 1`):** test_binder `cmd excute succeed`;
  `/proc/display/status` changed VOP0 out mode `1920x1080@100` -> `@59`
  (`cfg94`), `plane 4 video` enabled at 1920x1080 `yuv420sp-8` (`alpha 255`,
  order 0), `plane 7 wrb` disabled; `dji_glasses` PID 15896,
  `dji_media_server` PID 567, `dji_camera3` PID 588 remained alive.
- **Exit (`liveview_vst_state 0 0`):** test_binder `cmd excute succeed`;
  plane 4 video disabled and plane 7 wrb re-enabled. The stock
  `dji_media_server` (PID 567) subsequently aborted with `SIGABRT` in
  `libOmxLiveDispSink.so` `DisplaySink::deinit()` (log `Can't get mb_channel,
  the rmlsync channel attr is not enabled`); init restarted
  `dji_media_server` as PID 16284 and `dji_glasses` resynced `VstManager` to
  `set vst state to OFF, set vst mode to 2D, set vst type to VIRTUAL_LV`
  (`logcat_exit.txt`). No FIFO or `test_binder` process remained; VOP0 stayed
  `@59` until the orderly reboot restored `@100`.
- Logcat is in `vst/logcat_enter.txt` / `vst/logcat_exit.txt`; display
  before/enter/exit snapshots are in `display_before.txt`,
  `display_enter.txt`, `display_exit.txt`.

### 8.3 DVR NormalRecord clip (LIVE) — `dvr/`

Used the prebuilt `odji-dvrctl` helper (SHA-256 `b1655bd1…`, pushed to
`/data/local/tmp/odji-dvrctl` and removed after):

- `status`/`info` (root su on permissive SD OS) reached `RecorderService`:
  `id=0 state=1(idle) dev=5 file_type=0 res=1920x1080
  fps=3276800/65536 (50/1) path=/blackbox/default.mov`,
  `bitrate=30000000 volume=100 max_duration=0 venc_type=0 video_ch=0
  audio_ch=0`. The helper returns 139 (SIGSEGV during teardown after printing;
  `TASK: task queue thread already stopped!`) on G3 SD OS.
- `record --path /mnt/media_rw/emulated/ODJI_DVR_38460_TEST.MOV --seconds 3`:
  `set_path -> 0`, `media_recorder_start(id=0) -> 0`, state became
  `recording` at the target path, `record timer elapsed (3.000s)`,
  `media_recorder_stop(id=0) -> 0`, state returned `idle` with
  `final_path=/mnt/media_rw/emulated/ODJI_DVR_38460_TEST.MOV`; helper exited
  139 after teardown as above.
- Pulled clip: 2,637,203 B SHA-256 `1f754b976a73f139…`; `ffprobe`: MOV/MP4,
  duration `3.480000 s`, 1920x1080 H.264 High `yuv420p`, `r_frame_rate=50/1`,
  `avg_frame_rate=2275/87`, `nb_frames=91`, format size 2,637,203.
- `MISC/dji_finfo.db` MD5 was unchanged across the recording
  (`7623d48eba3965adb64ee3fb02c27c0a` before and after); only the new file
  appeared in G3VIDEO. Existing G3VIDEO files from 2026-12-22 (five
  `DCIM/100MEDIA/DJI_000{1..5}.MOV` and root `0..9.mov`) were left untouched;
  the test clip was removed after verification. Stock `dji_glasses` was
  restarted (`setprop dji.glasses_service 0/1`) to restore the
  `RecordManager` listener.

### 8.4 Orderly reboot persistence (LIVE) — `reboot/`

- Before: boot ID `7068742f-acda-4870-8a9d-fed29d5e7156`, root/permissive SD
  OS, services healthy, G3VIDEO files present, `dji_finfo.db` MD5
  `5def9aa81e6a59a9c13f9be65b2ebe7f`.
- Issued `/system/xbin/busybox sync; /system/xbin/busybox reboot -f`.
  `G3SDADB` returned in ~56 s with `dji_glasses`/`dji_media_server` running.
- After: boot ID `d1315713-b7d3-4f8b-8571-4ce2ee0af20f`, `ro.product.device=
  e3t_zv902`, build `38460`, `ro.boot.init_rc=/sdsvc.x`, cmdline
  `androidboot.selinux=permissive enforcing=0 androidboot.init_rc=/sdsvc.x`,
  root `u:r:su:s0`, SELinux Permissive; stock UI PID 620 in
  `u:r:dji_services:s0`, `dji_media_server` 566, `dji_sys` 567,
  `dji_camera3` 580, `dji_sdrs_agent` 381, `tee-supplicant` 558,
  `interconnect_service` 612; VOP0 `1920x1080@100`; G3VIDEO files intact;
  no test FIFO/helper left.
- **Mount/block naming caveat:** before reboot the SD card appeared as
  `/dev/block/mmcblk1` (`p2` G3ROOT, `p4` G3VENDOR); after this boot the same
  61,132,800 KiB card enumerated as `mmcblk0` on `f9304000.dwsd0`
  (`/dev/block/by-name/media -> /dev/block/mmcblk0p3`), with internal eMMC
  still absent. Scripts must not hardcode `mmcblk1`. `MISC/dji_finfo.db` MD5
  after boot was `eb3910f45faf18c192994bb09ea1fda1` (media-server boot metadata
  update).
- Final cleanup removed capture/VST/mod test artifacts and left only the
  pre-existing SDR helpers in `/data/local/odji`; stock SD OS healthy, no
  daemon running.

## 9. Remaining live items

All G3 SD OS live items in this report (frame capture, Real View/VST enter+exit,
DVR clip, orderly reboot and `custom_os_hook` §7.1) are completed.

- No N3 regression was run in this pass (N3 was not targeted).
