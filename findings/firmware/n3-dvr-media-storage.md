# N3 media, DVR and background-recording storage paths

**Date:** 2026-12-18 · **Device:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024`
· **Method:** stock configuration, archived binary analysis, existing live-read
snapshots, and a live synthetic-VIDEO0 NormalRecord test on 2026-12-18. Behaviour
marked **unverified live** still needs a hardware recording test.

## Stock storage topology

| Volume | Device / mount | Role |
|---|---|---|
| microSD | `/mnt/media_rw/sdcard0`; stock `fstab.e3t` row `voldmanaged=sdcard0:auto,noemulatedsd,fs_label=SD_Card` | master storage; logical `INTERNAL` |
| Built-in media partition (`p24`) | `/dev/block/by-name/media` → `/dev/block/mmcblk0p24`, 143,340 KiB exFAT, mounted at `/mnt/media_rw/emulated` | logical `EXTERNAL0`, hidden from the UI |

Stock `media_storage_conf.json` (SHA-256 `4c43620b…`, byte-identical on N3 `0900`
and G3) defines:

| Entry | Logical index | `storage_type` | Root | `vold_client_id` | Master | Visible |
|---:|---|---|---|---|---|---|
| 0 | `EXTERNAL0` | `EMMC` | `/mnt/media_rw/emulated` | `DUSS_STORAGE_EMMC0` | no | false |
| 1 | `INTERNAL` | `SDCARD0` | `/mnt/media_rw/sdcard0` | `DUSS_STORAGE_UNKNOWN` | yes | true |

`/data/media_storage_usr_setting_conf.json` can persist a different `current_dev`;
the stock media UI hides `EXTERNAL0`, but `setCurDev` accepts any existing index.

## Recording output paths

| Recorder | Stock output path | Evidence / status |
|---|---|---|
| `NormalRecord` (user DVR) | `/mnt/media_rw/sdcard0/DCIM/###MEDIA/DJI_*.MOV` via the media-file manager DCF rule | **live-verified 2026-12-18** (`100MEDIA/DJI_0001.MOV`); requires storage status 1 or 7; no eMMC fallback when the card is absent |
| `BackgroundRecord` (30 s rolling clips) | `/mnt/media_rw/emulated/<tv_sec>.mov` renamed to `0.mov`, `1.mov`, … | static/decomp; **always selects the EMMC-typed entry**, independent of microSD insertion |
| `RecordStreamSink` | stream sink (`OMX.dji.iv_renderer.avc.mdc_sender`), no disk writer found | static/decomp; live side effects unverified |

Key code paths:

- `NormalRecord` uses `MediaRecorderObj::start` with `current_dev` (the master entry
  by default) and `MediaFileManagerImpl::genName`; if the microSD is not mounted,
  recording fails with a storage-status error instead of spilling to `emulated`.
  `EXTERNAL0` can be selected only by changing `current_dev` or via binder.
- `MediaBackgroundRecorderObj::registMediaStorage` scans for
  `storage_type == STORAGE_MGR_DEV_TYPE_EMMC`, selects entry 0 (`emulated`) and
  ignores the current master. `libOmxLastDurRemux.so` constructs the output path as
  `/mnt/media_rw/emulated/` + time and renames completed clips under the same
  directory; `getPlayBackUrl` and the clip-poll loop also scan
  `/mnt/media_rw/emulated`.
- `RecordStreamSink` shares the `NormalRecord` OMX graph but no persistent file
  writer was found in the reviewed binaries.

Other stock writes on the media partition:

- `libOmxFFmuxer` creates temporary repair/index files
  `/mnt/media_rw/{emulated,sdcard0}/MISC/IDX/.VR_DJI_XXXXXX`.
- `libaudioservice` prefers `/mnt/media_rw/sdcard0/dji_audio/` and falls back to
  `/mnt/media_rw/emulated/dji_audio/`.
- Media settings persist on `/data` (`media_storage_usr_setting_conf.json`,
  `media_file2_setting.json`); stock logs, `/blackbox`, `/cache` and `/data`
  remain eMMC writers on stock.

Thus stock **user DVR is intended for microSD**, but stock **background recording
always writes the 140 MiB eMMC media partition**, even with a card inserted. This is
the main stock media wear path. Live verification of a background clip is still
pending; NormalRecord to microSD is verified below.

## Live verification: NormalRecord to microSD (2026-12-18)

Test conditions: stock N3 `0900`/`29024`, microSD mounted internally at
`/mnt/media_rw/sdcard0` (exFAT N3VIDEO card, detached from USB mass storage),
no aircraft or RF session. A temporary synthetic VIDEO0 source
(`n3_analog_disp --synth-test`, 63.5 fps SMPTE color bars plus moving bar) was
active while stock `dji_glasses` was stopped; `dji_media_server` stayed up and
its `OMXLcdcWBSource` frame counter continued at ~60 fps.

Stock `/system/bin/test_record_client -m 1` was run in `dji_services` through the
existing blackbox shell path (no `/vendor` or `/system` writes). NormalRecord
id 0 transitioned state `1 -> 2 -> 3 -> 4 -> 1` and wrote:

- `/mnt/media_rw/sdcard0/DCIM/100MEDIA/DJI_0001.MOV` (372,173 bytes; `100MEDIA`
  and `.MOV` on this build, not `###MEDIA`/`.MP4`).
- Video-only H.264 High 1920×1080 yuv420p, 227 frames, file `avg_frame_rate`
  50/1, container duration 4.54 s; ffmpeg decode clean.
- Extracted frames show the synthetic color bars and moving bar (and the
  synthetic test caption), proving the LCDC writeback recorder path captured
  the VIDEO0 analog display plane rather than stock UI or black frames.
- Recorder readback reported 1920×1080, fps 3276800/65536 (50 fps), bitrate
  30 Mbit/s, video channel 0, no audio.

Write accounting:

- `/sys/class/block/mmcblk0p24/stat` (eMMC media, `/mnt/media_rw/emulated`) was
  identical before and after the test (2 write I/Os, 16 sectors); no
  `/mnt/media_rw/emulated/DCIM` appeared.
- `/sys/class/block/mmcblk1p3/stat` (microSD N3VIDEO) increased by 182 write
  I/Os and 1,660 512-byte sectors during the test.
- Stock DCF bookkeeping changed `/data/media_file2_setting.json` (`dcf.file_no`
  1080 → 1); `/data/media_storage_usr_setting_conf.json` stayed `INTERNAL`.

Cadence observation: 227 frames in ~3.68 s of recorder wall time is ~61.7 fps
captured, muxed onto the 50 fps container grid (4.54 s). This matches the known
LCDC writeback cadence/grid mismatch; changing it would need the fps parameter
or the `LcdcWBSource` drop-frame path, not a change to the SD-storage proof.
Temporary synthetic-display files and logs were removed after the test; `/vendor`
remained read-only, `/system` untouched, and stock UI/radio restored.

## SD-card OS mapping (G3 second-sight mechanism)

The G3 SD-OS layout maps both the master `sdcard0` and the hardcoded `emulated`
paths onto one exFAT `G3VIDEO` partition on SD:

1. Card partitions: `NATARTOS` FAT32 64 MiB, `G3ROOT` ext4, `G3VIDEO` exFAT
   (remainder), `G3VENDOR` ext4 512 MiB with stock vendor UUID.
2. The SD bootstrap creates `/dev/block/by-name/media` as a symlink to the SD
   `G3VIDEO` partition, bind-mounts `vold` fstab rows for `/data`, `/cache` and
   `/blackbox`, and keeps the stock media row so vold mounts G3VIDEO as
   `emulated`.
3. The SD init symlinks `/mnt/media_rw/sdcard0` → `/mnt/media_rw/emulated`.
4. The SD `media_storage_conf.json` patches entry 1's `vold_client_id` from
   `DUSS_STORAGE_UNKNOWN` to `DUSS_STORAGE_EMMC0` and sets `check_speed` false, so
   both storage entries subscribe to vold's `emulated` volume. Both `NormalRecord`
   and the hardcoded background-recorder paths then resolve to the SD G3VIDEO
   partition.
5. An N3 port needs its own build profile/init list (29 init files, N3 module and
   property sets), a comment-only `init.mount.rc`, eMMC-absent SD root bootstrap,
   flat `/vendor` early-boot path, and N3 kernel/FDT patches; G3 labels/hashes are
   not drop-in.

Existing card content is destroyed by this partition layout; videos must be copied
to host storage before repartitioning.

## Custom recording and residual eMMC writes

- Custom/analog recording defaults on stock live under `/data/local/tmp/odji/`
  (menu, daemon, captures; design default output
  `/data/local/tmp/odji/<freq>MHz.h264`). In an SD-root OS `/data`, `/cache`,
  `/blackbox` and `/vendor` live on SD, so these paths leave eMMC, but volatile
  IPC/canvas/status files should move to tmpfs and recordings should target the SD
  media path (`/mnt/media_rw/sdcard0/...`) with an explicit backing-device check.
- `sdr-canvas.bin` is about 921 KiB per publish unless shared-memory mode is used;
  per-frame or frequent writes belong in `/tmp` or shared memory, not a filesystem.
- Stock boot before `kexec` still writes eMMC (logs, `sys_perf`, `/cache`, `/data`,
  `/blackbox`); a flat `/vendor` early hook, SD-hosted boot payload, early kexec and
  no `/data/remote_cache` pad reduce that pre-handoff window. The one-time
  auto-boot/install write is separate.
- After switch-root, an SD OS that disables the eMMC controller has no eMMC block
  devices; remaining writes are SD or RAM by construction.

## Bench checks still required

- Stock N3: NormalRecord to microSD is live-verified with synthetic VIDEO0
  source (host decode clean); on-device playback, real R5 5806 MHz analog
  source content, and fps/cadence adjustment remain to test. BackgroundRecord
  live start/landing in `/mnt/media_rw/emulated` remains unverified. Card label
  `SD_Card` versus `N3VIDEO` mounting and vold partition selection were
  exercised by the hybrid-card test.
- SD OS: N3 vold mounting the media alias and storage status; permissions for
  custom DVR writers across SELinux domains; card removal/rollback; eMMC sector
  deltas before and after kexec; N3 kernel/FDT/initramfs port.
- Custom DVR: path configuration, finalization, stop/start, power loss and host
  playback.

## Live SD-OS media storage verification (2026-12-21, build `29024`)

Read-only check on the booted N3 SD-card OS (`e3t_zv300`, fw `01.00.0900` /
build `29024`, zero recording triggers, zero beeps; stock eMMC
`BackgroundRecord` verification remains separate):

- `/system/etc/media_storage_conf.json` SHA-256 `aa2823ad…3468b41` differs from
  stock `4c43620b…`: entry 1 (`STORAGE_MGR_DEV_INDEX_INTERNAL`,
  `/mnt/media_rw/sdcard0`) sets `"vold_client_id": "DUSS_STORAGE_EMMC0"` and
  `"check_speed": false`, and `/mnt/media_rw/sdcard0` symlinks to
  `/mnt/media_rw/emulated` (both backed by exFAT `mmcblk0p3`, `51G`).
- `/data/media_storage_usr_setting_conf.json` selects
  `"current_dev": "STORAGE_MGR_DEV_INDEX_INTERNAL"`; `/data/media_file2_setting.json`
  tracks `dcf` (`dir_no=100`, `file_no=1080`).
- `/mnt/media_rw/emulated/DCIM/` holds `100MEDIA/DJI_0001.MOV` (372,173 B),
  `DJI_0002.MOV` (6,371,352 B), `DJI_0003.MOV` (2,859,338 B), and
  `AnalG3N/AnalG3N_0001.avi` (13,003,688 B). No rolling `0.mov`/`1.mov`
  `BackgroundRecord` clips and no `MISC/IDX/` directory were present.
- `dji_media_server` holds `/dev/dji_c2d` (×4), `/dev/dji_display`, `/dev/ion`
  (×3), `/dev/mem` (×2), `/dev/codec-h264e`, `/dev/codec-r2t`,
  `/dev/codec-cdma`, `/dev/binder`, and active `/dmabuf:` allocations.
- The `/dev/codec-h264e` ioctl numbers/arguments and legacy ION/GET_PA ABI are
  mapped in [N3 display/VSync, input/PWM and codec ABI](../mods-and-ui/n3-display-vsync-input-dvr.md#5-devcodec-h264e-ioctl-abi-iondmabuf-and-dvr-userspace-plan);
  zero-copy dmabuf import into `codec_h264e_e3t.ko` remains a hypothesis.


## 2026-12-25 persistence/OS follow-up (host-only)

No new recording was run. The static persistence/mods follow-up changed
`mods/api.h` state-dir helpers and mod state paths (default
`/data/local/tmp/odji`, `/data/local/odji` on N3 `1300`/G3 via
`ODJI_STATE_DIR`) and added `vendor_push` sys_perf/base64 transport; it did not
change the stock `BackgroundRecord` hardcoded `/mnt/media_rw/emulated`,
`RecordStreamSink`, or the disproven RAM bind-mount result. Remaining live
gates: short stock `BackgroundRecord` start/landing with `/sys/class/block/mmcblk0p24/stat`
and `mmcblk1p3/stat` deltas, `RecordStreamSink` behavior, codec ioctl/ION/dmabuf
capture, SD-OS media alias/vold + custom analog DVR to SD, and on-device
NormalRecord playback / real analog source. Restore UI/radio/recorder and delete
test clips after any live run.
