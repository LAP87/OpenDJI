# Analog DVR: recording decoded video — design, budget and bench plan

**External evidence, 18 December 2026.** A [draft N3 port](https://github.com/tinkerglass-org/tinkerglass-mod-analog/pull/28)
reports a live transmitter, 60 fields/s and a 1080p H.264 recording at
59.9 fps on build 29024. Picture quality remained under development.
The [G3 recording study](https://github.com/tinkerglass-org/tinkerglass-mod-analog/pull/8)
traces half-rate capture to the recorder waiting for alternate refreshes.
It distinguishes actual capture from retiming the finished file. To test
OpenDJI, compare a changing source counter against decoded frames, file
timestamps, audio drift and stop/start recovery. A uniform timestamp
sequence can hide repeated frames. The scope below is the local design.

**Scope:** design for recording the *decoded* analog video (what the user
sees), not the raw I/Q. No code yet; every number below is derived from the
firmware/clock rates or from the existing host suite, and nothing has been run
on the goggles. The implementation lands as follow-up PRs once the encoder
bench (section 7) is done; the pure helpers (section 6) can land first.

---

## 1. Why record decoded video

The existing capture paths record I/Q ("record now, decode later": the `raw`
route writes `capture_<MHz>MHz.iq`, decoded offline with `analog_offline`).
A DVR records the *decoded* picture — the frame the user actually saw — so a
session can be reviewed without the radio, the demod or the VTX.

The reference analog receiver we run on our own Goggles 3 has a full recording
subsystem: it taps the decoded stream at field boundaries, sanitizes incomplete
access units, and writes an aspect-ratio-aware MP4 file; recording is off by
default in the released build. That behaviour was observed functionally on our
own unit; the design below is original.

This is the biggest remaining parity gap in the analog stack (no DVR/MP4
recording exists today).

## 2. Frame source: what the demodulator already provides

The FM-CVBS demodulator (`fm_cvbs_demod.c`) already has everything a tap needs:

| Fact | Where |
|---|---|
| Output framebuffer `fb[640 × 288]` ARGB8888, one field (240 active lines NTSC, 288 PAL) | `fm_cvbs_demod.h` |
| `frames_completed` counter — increments at every field boundary | `fm_cvbs_demod.h` |
| `row_prev[]` / `rows_last_field` — coverage snapshot of the field that just ended | `fm_cvbs_demod.h` |
| `detected_std` (PAL/NTSC) and the field parity | `fm_cvbs_demod.h` |
| Seqlock publish pattern, proven fence-correct on real SMP | `canvas_shm.h` (backlog 1.6) |

**Tap design.** On every `frames_completed` increment, copy the completed
field from `fb` into a ring of N field buffers (N = 4, ≈ 3 MB of ARGB8888).
The recorder thread drains the ring; a full ring drops the oldest field and
counts the drop (a recorder must never stall the demod loop). The ring put /
take / drop decisions are pure helpers, host-tested like `video_state.h`.

The copy is the same size as one canvas publish (737 KB PAL / 614 KB NTSC),
i.e. ~37 MB/s at the field rate — comparable to the canvas publish that
backlog 1.6 already measures. If the shm-canvas path lands first, the DVR can
publish through a second mmap'd region with the same seqlock instead of a
file round-trip.

**Retune interaction.** During a retune fence (PR #74) no new fields are
produced, so the recording simply contains a gap; the field counter stays
valid and the file remains playable. No special handling.

## 3. Encode and storage budget

| Option | Size | CPU | Verdict |
|---|---|---|---|
| **Raw ARGB8888 frames** | 737 KB/field × 50 fields/s (PAL) ≈ **37 MB/s → 2.2 GB/min** | none (memcpy only) | Too big for `/data` beyond a few minutes; keep as a *verification/debug* dump (mirrors `ODJI_DUMP_CVBS`), not the shipped format |
| **Hardware H.264** | 8 Mbit/s ≈ 1 MB/s → **3.6 GB/h** (4 Mbit/s → 1.7 GB/h) | near zero (offload) | **Primary.** The firmware catalog already carries `codec_h264e_e3t.ko` / `codec_h265e_e3t.ko` and the test binaries `e3t_h264_testenc` / `e3t_hevc_testenc` / `e3t_venc_test` (see `findings/reversing/FUNCTION_INDEX.md`) — the encoder exists on-device, bring-up is a bench step, not a research step |
| **Software encode on the E3T** | same bitrate, software cost | 640×360 @ 25 fps on a Cortex-A53 (`200..1200 MHz` observed live on N3 `0900`/`29024`) while demod + USB are also running | Feasible only for a simple intra/low-complexity encoder; thermal risk; fallback if the hardware encoder proves unusable from a freestanding process |
| **Host-side encode** | stream frames over USB to a PC | zero on-device | USB already carries the I/Q input; adds a host process and a second transport; only worth it if the on-device encoder fails |

**Container.** Record an **Annex-B elementary stream** on-device (start-code
framed, crash-resistant — a killed recorder leaves a playable prefix, unlike
an MP4 whose `moov` is written at the end). Mux to MP4 **host-side** with an
offline companion tool, following the existing "record on device, process on
host" pattern (`analog_offline`, `iq_inspect`). A minimal on-device fMP4 muxer
is a possible follow-up once the elementary stream is proven.

**Sample aspect ratio.** The 640×240/288 sample grid is not square-pixel; the
reference muxer is aspect-ratio-aware. Our muxer stores a SAR derived from the
detected standard and the configured display DAR
(`SAR = displayDAR / gridDAR`), so players render the picture at the correct
shape. The default display DAR is an open question until verified on-device
(section 7); the SAR table is a pure, host-tested helper.

## 4. Field sanitization

A field is recorded only when it is complete:

- record the field iff `rows_last_field` covers the expected active-line count
  for the detected standard (240 NTSC / 288 PAL);
- fields with interpolated or missing rows are skipped and counted
  (`dvr_skipped=`), never written as a partial picture;
- VBI-blanked lines are recorded as-is (they are part of the signal);
- fields are written in completion order (field parity alternates); the host
  muxer reassembles frames per the detected standard (PAL 50i, NTSC 59.94i).

This mirrors the observed reference behaviour (tap at field boundaries,
sanitize incomplete access units) with our own rules.

## 5. Control plane

| Command (`analog.cmd`) | Effect |
|---|---|
| `dvr-start [path]` | start recording to `/data/local/tmp/odji/<freq>MHz.h264` (default path) |
| `dvr-stop` | flush + close; status reports totals |
| `dvr-status` | print recording state |

`analog.status` gains `dvr=` (0/1), `dvr_fields=`, `dvr_bytes=`,
`dvr_drops=`, `dvr_skipped=`, `dvr_path=`. A config file
(`/data/local/tmp/odji/analog-dvr.conf`: path, bitrate target) follows the
reference's config-file pattern. The daemon stays freestanding: file I/O via
the existing raw syscalls, encoder via raw ioctls (section 7).

## 6. Test plan — host-testable first

Pure helpers in the `video_state.h` pattern, each with a host test:

| Helper | Covers | Status |
|---|---|---|
| [`sdr/dvr_ring.h`](../../sdr/dvr_ring.h) | ring put/take/drop-oldest policy, drop counting | **HOST** (`sdr/test_dvr_helpers.c`) |
| [`sdr/dvr_au.h`](../../sdr/dvr_au.h) | sanitize decision (coverage → record/skip), field ordering, SAR table per standard | **HOST** (`sdr/test_dvr_helpers.c`) |
| [`sdr/dvr_mux.h`](../../sdr/dvr_mux.h) | Annex-B start-code writer; minimal ISO BMFF box/`ftyp` header writer (pure byte writer, host-tested) | **HOST** (`sdr/test_dvr_helpers.c`) |

`test_dvr_helpers.c` verifies all three freestanding headers on the host;
[`sdr/test_dvr_e2e.c`](../../sdr/test_dvr_e2e.c) exercises the end-to-end
synthetic FM-CVBS I/Q → `fm_cvbs_demod_t` → `dvr_au.h` sanitizer →
drop-oldest `dvr_ring.h` → `dvr_mux.h` Annex-B/`ftyp` path (**HOST**:
NTSC `6/6` recorded `h=240`, PAL `6/6` recorded `h=288`, `2` forced drops each,
short/duplicate field rejection, SAR and retune-gap checks all passing).

## 7. Bench plan — needs the goggles

1. **Encoder bring-up:** run `e3t_h264_testenc` on-device (confirmed present
   **LIVE** on N3 `0900`/`29024` SD-OS boot 2026-12-21: `/system/bin/e3t_h264_testenc`
   50,600 B, `e3t_hevc_testenc` 32,040 B, `e3t_venc_test` 125,368 B; loaded modules
   `codec_h264e_e3t` refcount `1`, `codec_h265e_e3t`, `codec_cdma_e3t`, `codec_r2t_e3t`;
   nodes `/dev/codec-h264e` `10,69`, `/dev/codec-h265e` `10,72`, `/dev/codec-cdma` `10,71`,
   `/dev/codec-r2t` `10,70`). `dji_media_server` holds `/dev/codec-h264e`,
   `/dev/codec-r2t`, and `/dev/codec-cdma` open (with `lib264_drv.so`,
   `libvenc_util.so`, `libduml_vcodec.so`, `libOmxVC8000Enc.so`,
   `libOmxLcdcWBSource.so`, `libOmxRecorder.so`, and `libOmxLastDurRemux.so`
   mapped). `e3t_h264_testenc` links `lib264_drv.so` + `libvenc_util.so` +
   `libion.so`; `e3t_venc_test` links `libduml_vcodec.so` + `libduml_async_remux.so`
   + `libion.so`. `/system/etc/venc_test/venc_iq_debug_static.cfg` defaults to
   `wl 0 0` (debug dump disabled).
   **Live hardware encode verified (2026-12-21, N3 `0900`/`29024` SD-OS, RAM
   tmpfs, concurrent with live `dji_media_server` and `dji_glasses`):**
   - PAL `640×288 @ 50 fps`: `e3t_h264_testenc` returned `RC=0` (`1116 KB` ION
     buffer, `lu_stride=768`), producing `72,332 B` Annex-B (`h264 High`,
     level `5.2`, `yuv420p`, `640×288`, `10/10` frames; `ffmpeg` decode clean).
   - NTSC `640×240 @ 60 fps`: `e3t_h264_testenc` returned `RC=0`, producing
     `65,590 B` Annex-B (`h264 High`, level `5.2`, `yuv420p`, `640×240`,
     `10/10` frames; `ffmpeg` decode clean).
   - Default `e3t_h264_testenc` options are all-intra (`IntraPeriod=1`),
     `CABAC=0`, `RateControlEnable=0`. Multi-instance hardware encoding works
     without stopping `dji_media_server`; the raw ioctl ABI is mapped
     statically in [N3 display/VSync, input/PWM and codec ABI](../mods-and-ui/n3-display-vsync-input-dvr.md#5-devcodec-h264e-ioctl-abi-iondmabuf-and-dvr-userspace-plan),
     now byte-exact in [`sdr/codec_abi.h`](../../sdr/codec_abi.h), and still
     needs a live ioctl-logger capture for a freestanding caller (see the
     static ABI/logger section below).
2. **Storage (`LIVE` on N3 `0900`/`29024` SD-OS, 2026-12-21):**
   - `/data/local/tmp` (`mmcblk0p2` ext4): `4.3 GiB` free / `7.8 GiB` total; `32 MiB` sequential write + `sync` in `1535 ms` (**~21.9 MB/s** sustained; buffered `dd` alone `0.240 s`).
   - `/mnt/media_rw/emulated` (`mmcblk0p3` exFAT, `sdcard0` symlink): `51 GiB` free / `51 GiB` total; `32 MiB` sequential write + `sync` in `1564 ms` (**~21.5 MB/s** sustained; buffered `dd` alone `0.215 s`).
   - Both comfortably exceed the `1 MB/s` (8 Mbit/s) H.264 target; re-measuring while live demod + USB streaming are active remains open.
3. **Geometry:** `640×288` (PAL) and `640×240` (NTSC) are **accepted LIVE** by
   `e3t_h264_testenc` (`lu_stride=768`, `ch_stride=512`/`768`); display DAR for
   the SAR default remains to be checked on-device.
4. **Integration:** `dvr-start` on a locked VTX → file pulls via adb → plays
   on the host; verify field count and gap behaviour across a retune.
5. **Thermal soak:** 10-minute recording while monitoring `scaling_cur_freq`
   (`200000..1200000` kHz observed **LIVE** on N3 `0900`/`29024`),
   `/sys/bus/platform/drivers/omc-v1/f8046000.omc/temp0..temp4` (SoC), and
   `/sys/kernel/debug/ddr_temp_monitor/` (DRAM MR4; `/sys/class/thermal` is empty).

### Static codec ABI and ioctl logger (2026-12-25)

- **Byte-exact ABI (STATIC/OFFLINE):** N3 `0900`/`1300` `codec_h264e_e3t.ko`
  DWARF and the userspace `lib264_drv.so`/`libvenc_util.so`/`libion.so` call
  chain confirm `enc_init_par_t` = 36 bytes (`0x40086104`) and
  `h264_enc_cmd_node_t` = 264 bytes (`0x80086108`/`0xc0086109`/`0x8008610a`),
  with the exact field offsets and raw commands in
  [`sdr/codec_abi.h`](../../sdr/codec_abi.h) and host `_Static_assert`
  checks in [`sdr/test_codec_abi.c`](../../sdr/test_codec_abi.c). Legacy ION
  (`/dev/ion`, `0xc0044901`, `0xc0204900`, `0xc0084904`, `0xc0104906` with
  inner `0xc018490a`) and its 24-byte GET_PA inner buffer are also mapped;
  `codec_h264e_e3t.ko` has no external dmabuf import API, so zero-copy remains
  a hypothesis.
- **Host logger/decoder:** [`sdr/codec_ioctl_logger.c`](../../sdr/codec_ioctl_logger.c)
  is a `LD_PRELOAD` `ioctl` interposer that logs pre/post snapshots and the
  ION GET_PA inner buffer to `ODJI_IOCTL_LOG` (default `/tmp/odji_ioctl.log`,
  tmpfs on N3; no eMMC writes). Build it with
  `gcc -O2 -Wall -Wextra -shared -fPIC -I sdr sdr/codec_ioctl_logger.c -ldl -o /tmp/libodji_ioctl_logger.so`
  or with NDK r27c for `aarch64-linux-android28`;
  [`tools/field/n3_codec_log.py`](../../tools/field/n3_codec_log.py) decodes
  the result. Host tests `sdr/test_codec_abi.c` and
  `tools/field/tests/test_n3_codec_log.py` pass (8 tests, including host
  build + preloaded ioctl interception on `/dev/null` and codec-cdma names).
### Live codec logger active bench (2026-12-25, N3 `1300` stock Enforcing)

- **Runtime and staging constraints:** `e3t_h264_testenc` takes
  `<log_file> -d <config_file>` (not `-f`). The Android arm64 logger (12,392 B,
  SHA-256 `f67ba5d41bdc6390cad9e2e176ac81f6833382a63d48fcd16d6af2c1286b0ef1`)
  would not map when preloaded into `e3t_h264_testenc` as `dji_services` under
  stock Enforcing (`couldn't map ... segment 2: Permission denied`). It works as
  `su:s0` with the library and config/input/log/output under
  `/data/local/odji/codec`; `/tmp` is not writable by `su` on stock and
  `mount -t tmpfs` is denied there, so this run used small eMMC staging writes
  rather than the intended `/tmp` tmpfs path.
- **PAL and NTSC runs:** minimal configs (`SourceWidth`, `SourceHeight`,
  `FrameRate`, `FramesToBeEncoded`, `InputFile`, `ReconFile`, `BitStreamFile`,
  `Bitrate`, `RateControlEnable`, `IntraPeriod`, `NumberReferenceFrames`,
  `CABAC`) encoded 10 frames each with `LD_PRELOAD` logging:
  - PAL `640×288 @ 50 fps`: 19,246 B H.264 High `yuv420p`, ffmpeg decode clean,
    SHA-256 `1486014278164ecac9bee822a7aa2c775126313b0a9acb68ded940418be18beb`
    (logged output byte-identical to the unlogged run).
  - NTSC `640×240 @ 60 fps`: 19,246 B H.264 High `yuv420p`, ffmpeg decode
    clean, SHA-256 `55280389734ccafe839a86a6a271fe42a208b258df2b4a248b7f1f11a8b2e3f5`.
  - Recon files were 0 B (all-intra mode).
- **Decoded ioctl records:** each run produced 73 records
  (`tools/field/n3_codec_log.py decode --json`): 24 `/dev/codec-h264e`,
  41 `/dev/ion`, 8 `/dev/codec-cdma`. `SET_INIT_PAR` decoded PAL
  `640×288@50` and NTSC `640×240@60`; `GET_REG_BASE=0xf3c04000`,
  `GET_REG_SIZE=8192`; ION `ALLOC`/`SHARE`/`CUSTOM GET_PA` pre/post values were
  captured. The 8 `/dev/codec-cdma` calls are `CDMA_GET_REG_BASE` (1),
  `CDMA_GET_REG_SIZE` (1), `CDMA_GET_AVC_CHAIN_ADDR` (1),
  `CDMA_GET_AVC_CHAIN_SIZE` (1), `CDMA_RESERVE_AVC_CHAIN` (2) and
  `CDMA_RELEASE_AVC_CHAIN` (2).
- **`/dev/codec-cdma` ABI mapping (STATIC/OFFLINE, N3 1300 module):** The
  `codec_cdma_e3t.ko` DWARF and `cmd_dma_ioctl` disassembly map requests
  `0x80086301`..`0x80086313` to the `cmd_dma_driver.c` switch:
  `0x80086301` GET_REG_BASE (u64 `reg_base`), `0x80086302` GET_REG_SIZE (u32),
  `0x80086303/05/07/09` HEVC0/HEVC1/R2T/AVC chain bus addresses (u64;
  `chains[0]/[8]/[16]/[32].chain_bus_addr`), `0x80086304/06/08/0a` the matching
  HEVC0/HEVC1/R2T/AVC chain-buffer sizes, `0x8008630b..0x80086312` the
  HEVC0/HEVC1/R2T/AVC reserve/release chain pairs, and `0x80086313`
  `CmdDmaWaitIrq`. The requests all encode `_IOC` size 8 as a placeholder while
  the real arguments are 4 or 8 bytes; [`sdr/codec_abi.h`](../../sdr/codec_abi.h)
  and [`tools/field/n3_codec_log.py`](../../tools/field/n3_codec_log.py) now
  name and snapshot them (host `test_codec_abi.c` and 8 decoder tests pass).
  A follow-up named-logger PAL capture at 00:15 on the same stock `1300` boot
  (12,488 B arm64 logger, SHA-256 `d1ec1632…`, output SHA-256 unchanged
  `14860142…`) recorded live pre/post CDMA values: `CDMA_GET_REG_BASE=0xf3c0d000`,
  `CDMA_GET_REG_SIZE=4096`, `CDMA_GET_AVC_CHAIN_ADDR=0x20906000`,
  `CDMA_GET_AVC_CHAIN_SIZE=1024`, `CDMA_RESERVE_AVC_CHAIN` -> chain IDs 34 and
  35, followed by matching `CDMA_RELEASE_AVC_CHAIN` 34/35 (73 records; evidence
  `/home/lenny/.opendji-safe/n3-live4-20261225/12-codec-named/`).
- **`/tmp` tmpfs path live retry:** later the same boot a temporary
  `dji_services` shell created `/tmp/odji_codec` (files labeled
  `dji_services_tmpfs:s0`) and ran the logger/testenc from tmpfs, but the
  loader rejected the preload (`CANNOT LINK EXECUTABLE "timeout": couldn't map
  "/tmp/odji_codec/libodji_ioctl_logger.so" segment 2: Permission denied`).
  As `su`, listing `/tmp/odji_tmp_probe` succeeded but reading files under
  `/tmp` and creating `/tmp/su_probe` were denied. The all-tmpfs path is thus
  blocked under stock Enforcing; it needs SD-OS/permissive or an approved
  tmpfs location/label. Evidence:
  `/home/lenny/.opendji-safe/n3-live4-20261225/01-services-telemetry-tmpfs.txt`
  and `02-codec-tmpfs-dji_services.txt`.
- **Evidence:** `/home/lenny/.opendji-safe/n3-live3-20261225/18-codec-pal-logger-su.txt`,
  `19-codec-pal-ioctl-decoded.json`, `20-codec-ntsc-logger-su.txt`,
  `21-codec-ntsc-ioctl-decoded.json`, `/home/lenny/.opendji-safe/n3-live4-20261225/07-codec-pal-ioctl-decoded-named.json`
  and `08-codec-ntsc-ioctl-decoded-named.json`, plus raw
  `/tmp/opencode/ioctl_{pal,ntsc}.log` and `/tmp/opencode/{pal,ntsc}_logger.264`.
- **Still open:** the zero-copy dmabuf experiment, freestanding `-nostdlib`
  caller, concurrent `dji_media_server`/SoC monitoring and integrated analog
  DVR remain hardware follow-ups; `/tmp` remains unusable under stock
  Enforcing (use SD-OS/permissive or an approved path to avoid eMMC staging
  writes for longer runs).

## 8. Open questions

- `/data` free size and sustained write throughput: **measured on SD-OS** (`4.3 GiB` / `~21.9 MB/s` ext4; `51 GiB` / `~21.5 MB/s` exFAT media volume); re-measure under active demod + USB load.
- Codec device node + ioctl ABI from a `-nostdlib` process (bench step 1;
  static map in [N3 display/VSync, input/PWM and codec ABI](../mods-and-ui/n3-display-vsync-input-dvr.md#5-devcodec-h264e-ioctl-abi-iondmabuf-and-dvr-userspace-plan),
  byte-exact layouts in [`sdr/codec_abi.h`](../../sdr/codec_abi.h), preload
  logger built/host-tested in `sdr/codec_ioctl_logger.c`; live PAL/NTSC capture
  completed on stock N3 `1300` using `e3t_h264_testenc` above, and all 19
  `/dev/codec-cdma` requests are mapped from module DWARF/disassembly; the
  `/tmp` tmpfs path remains blocked under stock Enforcing and the freestanding
  `-nostdlib` caller remains pending).
- External dmabuf/zero-copy import into `codec_h264e_e3t.ko`: no kernel import
  API found statically; keep as a separately approved bench experiment after
  the live ioctl capture is extended to a freestanding caller.
- Default display DAR for the SAR (bench step 3).
- Whether the hardware encoder tolerates the demod's variable field cadence
  during transients (drop policy in the tap is the mitigation).