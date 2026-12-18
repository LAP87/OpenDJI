# N3 media, DVR and background-recording storage paths

**Date:** 2026-12-18 · **Device:** Goggles N3 `e3t_zv300`, fw `01.00.0900`, build `29024`
· **Method:** stock configuration, archived binary analysis and existing live-read
snapshots. No live recording, device command, SD-card or partition change was made;
behaviour marked **unverified live** still needs a hardware recording test.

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
| `NormalRecord` (user DVR) | `/mnt/media_rw/sdcard0/DCIM/###MEDIA/DJI_*.MP4` via the media-file manager DCF rule | static/decomp; requires storage status 1 or 7; no eMMC fallback when the card is absent |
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
the main stock media wear path. Live verification of a normal recording, a
background clip and the actual mounted SD label is still pending.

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

- Stock N3: normal recording to microSD and playback; whether background clips
  land in `/mnt/media_rw/emulated` (expected); card label `SD_Card` versus
  `G3VIDEO` mounting and vold partition selection.
- SD OS: N3 vold mounting the media alias and storage status; permissions for
  custom DVR writers across SELinux domains; card removal/rollback; eMMC sector
  deltas before and after kexec; N3 kernel/FDT/initramfs port.
- Custom DVR: path configuration, finalization, stop/start, power loss and host
  playback.
