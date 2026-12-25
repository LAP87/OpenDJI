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

## Static codec/ION ABI and background-recorder confirmation (2026-12-25)

**Method:** **STATIC/OFFLINE** review of the N3 `0900` and `1300` firmware
artifacts (`codec_h264e_e3t.ko` DWARF, `lib264_drv.so`, `libvenc_util.so`,
`libion.so`, `e3t_h264_testenc`, `libMediaRecorderServer.so`,
`libOmxLastDurRemux.so`, `recorder_cfg.json`, `media_storage_conf.json` and
related sink libraries). No new device run, recording, eMMC/card write or
`e3t_h264_testenc` execution was performed for this static pass.

### Codec ioctl ABI (byte-exact)

- N3 `1300` `codec_h264e_e3t.ko` (SHA-256 `cabdae19…`) carries full DWARF; the
  N3 `0900` module (SHA-256 `9d08ec02…`) has a different file hash but confirms
  the same structure sizes/offsets and raw ioctl numbers. Exact constants,
  layouts and `_Static_assert` checks are in
  [`sdr/codec_abi.h`](../../sdr/codec_abi.h) and
  [`sdr/test_codec_abi.c`](../../sdr/test_codec_abi.c).
- `enc_init_par_t` (`0x40086104`, 36 bytes): `+0 u32 enc_width`,
  `+4 u32 enc_height`, `+8 u32 frame_rate`, `+12 u32 slice_cfg_cnt`,
  `+16 u32 cfg_num_each_task`, `+20 u32 odd_even_mode`, `+24 u32 drv_work_mode`,
  `+28 u32 dvfs_enable`, `+32 bool slice_rdy_check_enable` (+3 pad).
- `h264_enc_cmd_node_t` (`0x80086108` write, `0xc0086109` wait-with-chain
  in/out, `0x8008610a` copy-out; 264 bytes): `+0 u32 inst_id` (+4 pad),
  `+8 u64 enc_num`, `+16 u64 send_otc_us`, `+24 u64 process_oct_us`,
  `+32 u32 hardlink_enable`, `+36 u32 r2t_enable`, `+40 u32 ctx_id_mask_r2t`,
  `+44 u32 ctx_id_mask_h264`, `+48 u32 avc_wait_irq_id_mask`,
  `+52 u32 slice_cfg_cnt`, `+56 u32 irq_slice_rdy_cnt`,
  `+60 u32 irq_slice_size[16]` (+4 pad), `+128 u64 irq_slice_pts[16]`,
  `+256 u32 irq_status` (+4 pad).
- Other raw commands: `0x80086101` copy-out 8 B `reg_base`, `0x80086102`
  copy-out u32 `reg_size`, `0x80086103` copy-out u32 `inst_id`, `0x80086105`
  reserve core u32 in/out, `0x80086106` release core u32 in, `0x80086107` wait
  IRQ normal u32 in/out, `0x0000610b` scheduling trace (avoid). Several ioctl
  `_IOC` size fields are encoded as 8, not the handler's real copy size; the
  logger uses the handler copy sizes above. Full table and context are in
  [N3 display/VSync, input/PWM and codec ABI](../mods-and-ui/n3-display-vsync-input-dvr.md#5-devcodec-h264e-ioctl-abi-iondmabuf-and-dvr-userspace-plan).
- Static userspace call chain: `e3t_h264_testenc` → `lib264_drv.so` →
  `libvenc_util.so` → `libion.so`. `J1_swl_h264_init` opens `/dev/mem`
  (`O_RDWR|O_SYNC`), `/dev/codec-h264e`, `/dev/codec-r2t`, and later
  `/dev/codec-cdma`; it issues `0x80086103`, `0x80086101`, `0x40086104`,
  `0x80086102`, maps registers, then uses `0x80086105/06/07/08/09/0a`. The
  live PAL/NTSC logger capture below confirmed the runtime sequence and
  mapped `/dev/codec-cdma` requests `0x80086301..0x80086313` (`GET_REG_BASE`,
  `GET_REG_SIZE`, HEVC0/HEVC1/R2T/AVC chain address+size,
  reserve/release pairs, `CmdDmaWaitIrq`) into `sdr/codec_abi.h`; the observed
  encoder takes `CDMA_GET_REG_BASE`/`GET_REG_SIZE`,
  `CDMA_GET_AVC_CHAIN_ADDR`/`GET_AVC_CHAIN_SIZE` and 2x each
  `CDMA_RESERVE_AVC_CHAIN`/`CDMA_RELEASE_AVC_CHAIN`.
- **Legacy ION path (`libvenc_util.so` `swl_hw_mem_alloc`):** `ion_open`
  (`/dev/ion`), legacy probe/free ioctl `0xc0044901`; `ion_alloc`
  (`0xc0204900`, 0x20 B `{len, align, heap_id_mask=0xff04, flags=0, handle}`),
  `ion_share` (`0xc0084904`, 8 B `{handle, fd}`), `ION_IOC_CUSTOM`
  (`0xc0104906`, 16 B outer `{cmd=0xc018490a, pad, void *arg}`) with a 24 B
  inner buffer (`share_fd` at `+0`, returned physical address u64 at `+8`,
  zero at `+16`), then `mmap(NULL, size, PROT_READ|PROT_WRITE, MAP_SHARED,
  share_fd, 0)`. `swl_mem` stores `{vaddr, phys, size, share_fd, handle}`.
  There is no `/dev/dma_heap` or `/dev/dma-buf` on stock; `codec_h264e_e3t.ko`
  allocates its internal 1 MiB pool with an internal ION client and exposes
  no external dmabuf import API. Zero-copy external dmabuf remains
  **unverified/HYPOTHESIS**.

### BackgroundRecord / RecordStreamSink static confirmation

- `libMediaRecorderServer.so` and `libOmxLastDurRemux.so` are byte-identical
  between `0900` and `1300`; `recorder_cfg.json` SHA-256 `c109eeba…` and
  `media_storage_conf.json` SHA-256 `4c43620b…` on `1300`.
- `MediaBackgroundRecorderObj::registMediaStorage` selects the storage entry
  with `storage_type == 8` (`STORAGE_MGR_DEV_TYPE_EMMC`) and logs
  `Background rec storage device index with %d`; it does not use the current
  master/microSD. `getPlayBackUrl` opens `/mnt/media_rw/emulated`, enumerates
  `*.mov` excluding `.trinf`, and probes durations. `LastDurRemux` hardcodes
  `/mnt/media_rw/emulated/`, `.mov`, `.trinf`, and `container_muxer.ldremux`.
- `RecordStreamSink` uses `OMX.dji.iv_renderer.avc.mdc_sender` /
  `MdcSenderSink` (`mdc_sender_send`, `libmdcclient`/`libOmxMdc`); no disk
  writer was found in the reviewed binaries and its live side effects remain
  unverified. `libOmxFileSink.so` is a separate `OMX.dji.video_writer.binary`
  file writer, not the shared background sink. `libOmxRecorder.so` differs
  between `0900` (`137485…`) and `1300` (`8abc40…`) while the other reviewed
  media-recorder libraries match.

### Offline logger/decoder and host tests

- [`sdr/codec_ioctl_logger.c`](../../sdr/codec_ioctl_logger.c) is an
  `LD_PRELOAD` interposer using `dlsym(RTLD_NEXT, "ioctl")`; it snapshots
  pre/post arguments for the recognized codec/ION sizes, resolves the device
  path via `/proc/self/fd/<fd>`, snapshots the ION GET_PA inner buffer
  pre/post, and logs `odji_ioctl v=1 …` records to `ODJI_IOCTL_LOG` (default
  `/tmp/odji_ioctl.log`, tmpfs on N3). It never writes eMMC/media or device
  nodes. Host build:
  `gcc -O2 -Wall -Wextra -shared -fPIC -I sdr sdr/codec_ioctl_logger.c -ldl -o /tmp/libodji_ioctl_logger.so`;
  Android arm64 NDK r27c build verified (same flags with
  `--target=aarch64-linux-android28 --sysroot=…`).
- [`tools/field/n3_codec_log.py`](../../tools/field/n3_codec_log.py) decodes
  logger lines and ABI payloads to JSON (`selftest` and
  `decode <log> [--json]`), including `enc_init_par_t`, command-node in/out,
  ION alloc/handle-fd/custom GET_PA pre/post. [`sdr/test_codec_abi.c`](../../sdr/test_codec_abi.c)
  asserts every size/offset and command constant on the host;
  [`tools/field/tests/test_n3_codec_log.py`](../../tools/field/tests/test_n3_codec_log.py)
  covers decoder offsets, truncation/unknown records, codec-cdma names, host
  gcc build/run and preloaded ioctl interception on `/dev/null`. 8 host tests
  pass (one optional NDK compile test skipped when the NDK env is unset).

**LIVE codec logger active bench (2026-12-25, stock N3 `1300`/38448 Enforcing).**
`e3t_h264_testenc <log_file> -d <config_file>` ran PAL `640×288@50` and NTSC
`640×240@60` (10 frames each) with the preload logger as `su:s0` from
`/data/local/odji/codec`; `dji_services` preload failed to map segment 2 and
the `/tmp` tmpfs path was unavailable under stock Enforcing (small eMMC staging
writes were used). Both runs produced 19,246 B H.264 High `yuv420p` streams
(ffmpeg decode clean; logged/unlogged PAL byte-identical), with 73 decoded
ioctl records each: 24 `/dev/codec-h264e`, 41 `/dev/ion`, 8 `/dev/codec-cdma`
(`CDMA_GET_REG_BASE`, `CDMA_GET_REG_SIZE`, `CDMA_GET_AVC_CHAIN_ADDR`,
`CDMA_GET_AVC_CHAIN_SIZE`, 2x `CDMA_RESERVE_AVC_CHAIN`, 2x
`CDMA_RELEASE_AVC_CHAIN`). `SET_INIT_PAR`, `GET_REG_BASE=0xf3c04000`,
`GET_REG_SIZE=8192` and ION `ALLOC`/`SHARE`/`GET_PA` values were captured and
decoded. The full `0x80086301..0x80086313` codec-cdma switch is mapped from
`codec_cdma_e3t.ko` DWARF/disassembly into `sdr/codec_abi.h`. A later `/tmp`
tmpfs attempt failed under stock Enforcing (`dji_services` could not map the
preload from `dji_services_tmpfs`, and `su` could not read/write `/tmp` files).
A named-logger follow-up at 00:15 captured live CDMA pre/post values
(`CDMA_GET_REG_BASE=0xf3c0d000`, `CDMA_GET_REG_SIZE=4096`,
`CDMA_GET_AVC_CHAIN_ADDR=0x20906000`, `CDMA_GET_AVC_CHAIN_SIZE=1024`, reserve
AVC chains 34/35 then release 34/35) with the same PAL stream SHA-256
`14860142…`. Full details and evidence paths are in
[Analog DVR design §7](../sdr/analog-dvr-design.md#live-codec-logger-active-bench-2026-12-25-n3-1300-stock-enforcing).

### Hardware/approval still needed

- **Codec live capture follow-ups:** the active PAL/NTSC logger bench is done on
  stock N3 `1300` (above); remaining work is an SD-OS/permissive or approved
  tmpfs run without eMMC staging writes, checking concurrent
  `dji_media_server` and SoC/CPU telemetry, and exercising the freestanding
  `-nostdlib` caller before a dmabuf test. Keep stock `/data`,
  `/mnt/media_rw/emulated`, `/system`, `/vendor` and card payload untouched
  outside approved staging.
- **Zero-copy dmabuf import test:** separate approval after a freestanding
  caller; the kernel module exposes no import API today, so this is a
  hypothesis/experiment, not a confirmed path.
- **BackgroundRecord live landing:** explicit approval for writes to stock
  `/mnt/media_rw/emulated` (140 MiB eMMC media partition; backup, sector
  accounting and wear approval) or run on SD-OS where both storage entries
  map to the SD media partition; verify rolling clips/rename/playback and
  `mmcblk0p24` versus microSD statistics before/after. `RecordStreamSink`
  live side effects need a separate controlled probe.
- **Analog DVR integration:** demod tap → hardware encoder → SD path,
  stop/start/power-loss recovery, display DAR and 10-minute thermal soak
  remain hardware follow-ups; see
  [Analog DVR design](../sdr/analog-dvr-design.md#7-bench-plan--needs-the-goggles).
