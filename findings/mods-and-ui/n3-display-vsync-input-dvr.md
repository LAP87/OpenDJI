# N3 display/VSync, input/PWM and codec-H264E/ION ABI (Phase 4.2)

[Display and UI findings](README.md) · [DJI kernel subsystems](../root-and-security/dji-kernel-subsystems.md) · [N3 DVR media storage](../firmware/n3-dvr-media-storage.md)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, fw `01.00.0900`, build `29024`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024` |
| Date | 2026-12-22 |
| Method | Host offline decompilation/header inspection; live read-only stock probes (`su` and `dji_services`); passive GPL v2 kprobe/input-handler module loads as `dji_services` under stock Enforcing from the `system_file`-labelled ext4 carrier, with cleanup and preflight/state verification. No display/plane/order/port/timing mutation, no `test_disp`, no `e3t_h264_testenc`, no card payload change, no RF TX. |
| Evidence | **STATIC/REPLAY** decompiled ABI and live probe design; **LIVE** stock display/IRQ/PWM/input/codec baseline, VSync probe cadence, input-observer attach; **DISPROVEN** NULL `id_table` input-handler attempt (fixed); **HYPOTHESIS** active userspace plane push / codec zero-copy dmabuf |
| Tools | [`n3_vsync_probe.c`](../../tools/kernel/n3_vsync_probe.c), [`n3_input_probe.c`](../../tools/kernel/n3_input_probe.c), [`test_n3_vsync_probe.py`](../../tools/kernel/test_n3_vsync_probe.py), [`test_n3_input_probe.py`](../../tools/kernel/test_n3_input_probe.py), symvers files beside them |

## 1. Display and userspace `test_disp` surface

Plane IDs from `include/uapi/dji/display/dji_lcdc_common_uapi.h`:
`OSD0..3=0..3`, `VIDEO0=4`, `GRAPH0=5`, `GRAPH1=6`, `WRB=7`, `NBLD=8`.
The N3/G3 `ARGB8_I32` format ID is `20015` (G2 uses `20014`); resolve by name
on N3. The `'D'` ioctl table is in `include/uapi/video/dji_display.h` (e.g.
`DISP_VOP_AQUIRE_PLANE` `0xc4204460`, push/pop `0x62/0x63`, scale `0x76`,
blending `0x73`, crop `0x72`).

`test_disp` is a stock test tool (`opendji-archive/artifacts/zv300-0900/root/bin/test_disp`
531,200 B SHA-256 `8bfa943e665f12d5be692b9f013441ff8dd0e1fa3fcb55106c44d0d016c852ab`;
decomp `decomp-rest/test_disp.c`; `/system/bin/test_disp` is present on stock).
It is **not passive**:

- Startup opens `/dev/ion` and `/dev/dji_display`, calls `GET_FEATURE` /
  `display_open`, may acquire a plane, registers plane 0..8 and VSync callbacks,
  enables the DSI port (`-p 3`) and spawns a frame task; exit disables the port/
  releases the plane. EOF loops sleeping forever (an orphaned process stays
  alive), so a pipe/FIFO with an explicit `exit` command is mandatory.
- Commands include `planecrop`, `scale`, `setorder` (global plane order),
  `pushframe $path $plane $pixfmt $width $height [align]`; `pixfmt 13` is
  `DUSS_PIXFMT_BGRA8_I32`. `pushframe` hardcodes writes to `/data/lastframe.bin`
  and `/data/lastframe_realpush.bin` (`test_disp.c:6722,6760,6938,12705`):
  eMMC writes on stock and card writes on SD-OS. It is therefore **not run** in
  this read-only Phase 4.2 pass.

**Live stock display baseline** (read-only, `su`/`dji_services`, 2026-12-22;
boot before the input-probe panic, boot_id `6a5a57bb…`):

- `/proc/display/status`: VOP0 `vop_lcdc0` `1920x1080@60 rgb 8bit`, `out src:
  offline, blending`, timing `free-run`, `out port: MIPI-DSI(on:2)`; **plane 4
  VIDEO0 unused**, plane 5 gfx0 order 2 used by PID 914, **plane 6 GRAPH1 order
  1 used by PID 1106**, plane 7 WRB used by PID 919; VOP1 `NOT IN USED!`.
- `/proc/display/feature`: VIDEO0 caps `crop, blend, dimming, peaking, zebra,
  hist, fcolor, proc_area`; gfx0/gfx1 caps `crop, blend, dimming`;
  `fmt bitmap` `0x0000010506600104` for planes 4–6, `0x0000000002000034` for
  WRB. `/proc/display/plane` confirms gfx1 is enabled/actually enabled with
  `1920x1080 argb8888`, `out queue: 1`, `repeat: 58586`.
- `/proc/display/timing`: `148500000 Hz`, `60.000000 fps`, 1920x1080,
  `2022` total lines, active `boe_ek7930_re[native]`; VOP1 has only an unused
  `probe-0` timing. `/proc/display/regcfg` exposes the current VOP register
  cache (read-only).
- `/proc/display/irq` cadence (two 2 s samples in one `dji_services` shell):
  VSYNC `61238 -> 61363 -> 61487` over uptime `1021.31 -> 1023.39 -> 1025.46 s`
  (+125/+124, 249 counts / 4.15 s = **60.0 Hz**); CFG and BLANK increment
  1:1 with constant offsets (`VSYNC-CFG=3`, `BLANK-CFG=2`, `ERROR=0`).
- `/proc/interrupts` (same shell): `f34c0000.c2d` `61189 -> 61314` (+125,
  60 Hz), `vop0_bld` `245637 -> 246137` (+500, ~240/s = 4/frame), `vop1_bld`,
  `dsi_host0_dsi_irq` and `mipi` 0. `/sys/class/backlight/aw99703-bl` reads
  `brightness=1453`, `max_brightness=2047`, `bl_power=0`.
- `/dev/dji_display` (`10,123`), `/dev/ion` (`10,127`), `/dev/mem` (`1,1`),
  `/dev/fmem` (`241,1`), `/dev/uinput` (`10,223`), and the four stock input
  event nodes exist; no `/dev/dma_heap` or `/dev/dma-buf`. `/proc/misc` lists
  `codec-h264e` 76, `codec-r2t` 77, `codec-cdma` 78, `codec-h265e` 79,
  `uinput` 223, `dji_display` 123, `ion` 127. Device nodes are
  `u:object_r:device:s0`. `dji_media_server` holds `/dev/dji_display` (×4),
  `/dev/ion` (×3), `/dmabuf:` many, `/dev/codec-h264e`,
  `/dev/codec-r2t`, `/dev/codec-cdma`.
- Stock `/system/bin/test_disp`, `test_buzzer`, `test_pwm`,
  `e3t_h264_testenc`, `test_disp_init.sh` are present. `CONFIG_KPROBES=1`,
  debugfs `kprobes/enabled=1`, `kprobes/list` empty, blacklist populated with
  exception/stepping functions.

## 1a. Static panel/DT and PWM ownership map (2026-12-25, X6)

**STATIC** inspection of the local N3 `e3t.dts` device-tree dump, plaintext
scripts/libraries and decompilation, combined with the already recorded live
readings:

- **Panel candidates and mode.** The N3 DT has two panel nodes, both
  `status = "okay"`, both on DSI device `<0xd5>`, 4 lanes, backlight
  `aw99703-bl`, vpos/vneg 6,000,000 µV (0x5b8d80), enable GPIO `<0x46 0x01 0>`,
  reset GPIO `<0x54 0x19 0>`: `dji,boe_ek7930` and `dji,boe_rs035`. Their
  `re` timings are identical: `clock-frequency` 0x8d9ee20 = **148,500,000 Hz**,
  hactive 0x780 = **1920**, vactive 0x438 = **1080**, hfront 190, hback 88,
  hsync 2 (htotal **2200**), vfront 12, vback 31, vsync 2 (vtotal **1125**),
  hsync-active/vsync-active = 1. This is **1920x1080 @ 60.000 Hz**
  (148.5e6 / (2200 × 1125)), with 16.0 ms active lines and 0.667 ms vertical
  porch per 16.667 ms frame. Live `/proc/display/timing` reports active
  `boe_ek7930_re[native]` at 148500000 Hz/60 fps, so `boe_ek7930` is the
  active panel and `boe_rs035` is a second supported panel source, not
  evidence that the live unit uses `boe_rs035`. The Phase 4.2 note's
  `/proc/display/timing` field "`2022` total lines" does not match the DT
  computed 1125 total lines; re-read `/proc/display/timing` read-only before
  using that field in latency arithmetic (could be a different total/format
  field).
- **PWM channel ownership** (`/sys/class/pwm/pwmchip0`, `f804c000.pwm0`,
  8 channels; live values from §4/§1):

| Channel | Owner/use | Evidence | Live baseline 2026-12-22 |
|---|---|---|---|
| `pwm0` | fan tachometer capture | `test_fan_capture.sh`/`test_fan_link.sh` read `pwm0/capture` | disabled 0/0 normal |
| `pwm1` | **PWM buzzer** | `libapp_util.so` `gs_buzzer_init` hardcodes channel 1 (`pwmchip0/pwm1/{enable,period,duty_cycle}`); `test_buzzer` hardcodes channel 1; `buzzer.json` notes 1760–3951 Hz; `buzzer-mute` interposes `buzzer_play`/`buzzer_stop` | disabled 0/0 normal (no beep at idle) |
| `pwm2` | regulator `E3T_ISP` | DT `pwm-regulator` `pwms = <0x217 0x02 ...>` boot-on/always-on | regulator-owned; do not export/write |
| `pwm3` | **fan PWM output** | `test_fan.sh` sets `FAN_PWM_CHANNEL=3`, `FAN_PWM_FREQ=25000`, polarity 1; live 25 kHz/50% inversed enabled matches | period 40000, duty 20000, inversed, enable 1 |
| `pwm4` | regulator `E3T_ACPU` | DT `pwm-regulator` channel 4 | regulator-owned; do not export/write |
| `pwm5` | panel/LCD PWM capture | `test_panel_hw_pipe.sh` / `lib_test_cases.sh` read `pwm5/capture` | disabled 0/0 normal |
| `pwm6` | **CrystalOscillatorObj** (WorkMode liveview/remote playback) | both libraries construct `CrystalOscillatorObj` with channel 6 and period 20000 ns; live 50 kHz/0% normal enabled matches | period 20000, duty 0, normal, enable 1 |
| `pwm7` | regulator `E3T_CODEC` | DT `pwm-regulator` channel 7 | regulator-owned; do not export/write |

  The earlier "buzzer channel mapping unresolved" caveat came from comparing
  live `pwm3`/`pwm6` states only; static ownership resolves it: `pwm3` is the
  fan and `pwm6` is the crystal-oscillator control, while the buzzer is
  `pwm1`. Stock `test_pwm` hardcodes a default channel 2 (regulator-owned
  `E3T_ISP`) and is unsafe; `test_buzzer`/`test_pwm`/PWM sysfs writes remain
  non-passive and must not run during read-only/optical passes.
- Plane/display baseline from §1: VOP0 `1920x1080@60`, plane 4 `VIDEO0` unused,
  plane 5 `gfx0` used by PID 914, plane 6 `GRAPH1` used by PID 1106, plane 7
  `WRB` used by PID 919; `test_disp` is non-passive (writes `/data/lastframe*.bin`,
  enables DSI, changes order/timing), so plane-6 takeover and active display
  tests remain gated.

## 2. Passive VSync/TE/config kprobe (LIVE)

[`n3_vsync_probe.c`](../../tools/kernel/n3_vsync_probe.c) registers GPL-only
kprobes on the three exported VOP IRQ handlers:

| Source | Exported symbol | N3 `0900` address |
|---|---|---:|
| `vsync` | `lcdc_vop_irq_vsync_process` | `0xffffffc010456c54` |
| `te_in` | `lcdc_vop_irq_te_in_process` | `0xffffffc010451b80` |
| `config` | `lcdc_vop_irq_config_process` | `0xffffffc01045b6bc` |

The pre-handler records `ktime_get_mono_fast_ns()` in a 256-entry ring under a
raw spinlock (no sleep, no printk in IRQ), and `/proc/n3_vsync_probe` prints
per-source deltas and offset from the last VSYNC. It calls no `dji_display_*`
mutator, touches no MMIO and never calls `dji_display_wait_vsync` (which only
enqueues/dequeues a wait entry in static disassembly and needs an active
consumer). Host tests: [`test_n3_vsync_probe.py`](../../tools/kernel/test_n3_vsync_probe.py)
(source policy, symvers, image export addresses/licenses, real-header build).

Live load (**LIVE**): module 9,936 B SHA-256
`8105fb75c2238a3b793b08790060798d85f226750984f024f1a2bdfe21c66419`,
carrier image `1df8124f7c831e41d8177e21cb0c92e813c5b6b87df02d1115c25e076e4da804`,
loaded as `dji_services` under Enforcing (`insmod_vsync_rc=0`); all three
kprobes resolved `match=1`. Over 132 events / 1.084 s:

- VSYNC: 66 events, 65 intervals, mean **16.66664 ms** (**60.0001 Hz**), median
  16.6656 ms, min 16.6060 ms, max 16.7206 ms, population stdev **17.0 µs**.
- CFG/`config`: 66 events, mean 16.66698 ms (59.9989 Hz), stdev 30.9 µs;
  offset after the preceding VSYNC mean **15.5101 ms** (median 15.5063 ms,
  min 15.4529 ms, max 15.6578 ms, stdev 25.4 µs).
- `te_in`: registered but **0 events** on stock VOP0/MIPI-DSI; the stock
  `/proc/display/irq` `BLANK` counter still increments once per frame, so TE-in
  is not the BLANK handler on this DSI path.

The 60.000 Hz VSYNC cadence and the observed ~15.51 ms VSYNC→CFG offset are
the first N3 panel-cadence measurement; true unique-field latency still needs
an optical/high-speed capture or a validated userspace display test. Cleanup:
`rmmod_vsync_rc=0`, module not in `/proc/modules`, carrier/slice/dmslice
removed, Enforcing and `/vendor` `ro` restored.

## 3. Passive input_handler observer (LIVE, with one fixed crash)

[`n3_input_probe.c`](../../tools/kernel/n3_input_probe.c) is a GPL v2
`input_handler` observer restricted to `gpio_keys` (`event0`) and `omc_keys`
(`event3`). It opens handles without grabbing, leaves `.filter = NULL` so
events are never consumed, records `EV_KEY` events (ktime, code, value,
device) in a 256-entry raw-spinlock ring, and exposes them at
`/proc/n3_input_probe`. It never calls `input_grab_device`,
`input_inject_event`, `input_event` or `/dev/uinput`. Host tests:
[`test_n3_input_probe.py`](../../tools/kernel/test_n3_input_probe.py).

**First live load crashed (DISPROVEN attempt, fixed):** the initial module
omitted `id_table`; `input_attach_handler+0x1c` dereferenced NULL during
`input_register_handler` (`pc : input_attach_handler+0x1c/0xd4`, `lr :
input_register_handler+0x70/0xc4`, `x19=0`). The kernel panic was saved by
kpanic (`/blackbox/system/pstore/console-ramoops-0` 61,906 B; the stock
`dji_crashdump` move copied it from `/sys/fs/pstore`), the unit rebooted to
stock Enforcing slot 2 (`boot_id` `1f995947-2f49-4a4a-9ddc-471357b85a5f`,
`crash_counter=0`, `wipe_counter=0`, `lk_log_num=0`), ADB came back through the
DUML `19/31` handler and `boot-adb.sh`; the residual labelled dmslice and
inactive vendor slice were removed with `n3_selinux.py restore --build ...`
and the staged image was deleted. This also demonstrates a fresh panic record
surviving into `/blackbox/system/pstore/` (the earlier pstore check only saw
the older buffer).

Fixed module adds `n3_input_ids` (`INPUT_DEVICE_ID_MATCH_EVBIT`,
`BIT_MASK(EV_KEY)`) plus the zero terminator. Rebuilt module 11,304 B SHA-256
`0dc1e8cb6560b20d673d10aa6e20ab890d8c71e853d9cc4436307bec893a04d6`,
carrier `ddc24ff44591999448d4d9a905a8595c2cbf616ba641f3524b979971b5211233`.
Live load (**LIVE**): `insmod_input_rc=0`, `n3_input_probe 28672 0 - Live ...`;
`/proc/n3_input_probe` reported `connected=2 events=0 total=0` (no physical
buttons pressed); `/proc/bus/input/devices` showed `n3_input_probe` added to
`gpio_keys`/`omc_keys` handlers only; `rmmod_input_rc=0` and handler lists
returned to their original `kbd event0 evbug` / `sysrq kbd event3 evbug`
state. This proves passive attach/proc/detach; live key observation with a
frozen `dji_glasses` and a non-TX emergency combo remains a controlled bench
step (do not arm or send a combo in a read-only run).

## 4. PWM / buzzer surface

Stock read-only `/sys/class/pwm/pwmchip0` (`npwm=8`, controller
`f804c000.pwm0`): visible `pwm0/1/5` disabled (0/0, normal); `pwm3`
`period=40000`, `duty_cycle=20000`, `polarity=inversed`, `enable=1`
(25 kHz, 50%); `pwm6` `period=20000`, `duty_cycle=0`, `polarity=normal`,
`enable=1` (50 kHz, 0%). `pwm2/4/7` are regulator-owned per DTS and must not be
exported/written. Static ownership (§1a) now resolves the channel map: `pwm1` is the buzzer
(`libapp_util.so`/`test_buzzer`), `pwm3` is the fan (`test_fan.sh`), `pwm6` is
`CrystalOscillatorObj` (WorkMode liveview/remote playback); `pwm2/4/7` are
DT regulator-owned. Do not run `test_buzzer`/`test_pwm` or write PWM sysfs in a
read-only pass; `test_pwm`'s default channel 2 is regulator-owned and unsafe.
The existing `buzzer-mute`/`sounds` `LD_PRELOAD` route is the safe UI mute. Any
future active buzzer test must snapshot/restore every attribute and avoid
`pwm2/4/7`.

## 5. `/dev/codec-h264e` ioctl ABI, ION/dmabuf and DVR userspace plan

**STATIC/REPLAY** from
`opendji-archive/artifacts/zv300-0900/decomp-rest/codec_h264e_e3t.ko.c`
(`avcenc_ioctl`), `lib264_drv.so.c`, `libvenc_util.so.c`, `libion.so.c`,
`e3t_h264_testenc.c`, the N3 `0900`/`1300` `codec_h264e_e3t.ko` DWARF debug
info, and the live 2026-12-21 encode evidence. Exact byte-checked layouts and
constants are in [`sdr/codec_abi.h`](../../sdr/codec_abi.h); the preload logger
is [`sdr/codec_ioctl_logger.c`](../../sdr/codec_ioctl_logger.c), the decoder is
[`tools/field/n3_codec_log.py`](../../tools/field/n3_codec_log.py), and the
host ABI test is [`sdr/test_codec_abi.c`](../../sdr/test_codec_abi.c). The node is
`/dev/codec-h264e` (misc minor dynamic; stock live `10,76`, SD-OS earlier
`10,69`); `codec_h264e_e3t.ko` opens one of 16 per-file instances and resets
hardware on the last release. `dji_media_server` holds it open alongside
`/dev/codec-r2t` and `/dev/codec-cdma`.

All ioctls use type `0x61` (`'a'`, i.e. `cmd >> 8 & 0xff == 0x61`). Observed
raw commands and handler behavior from decompilation:

| Raw cmd | Arg / copy | Handler behavior |
|---|---|---|
| `0x0000610b` | none | scheduling trace trigger (`h264_km_proc_scheduling_trace`); debug/avoid |
| `0x80086101` | copy_to_user 8 B | copies `g_avc_priv->reg_base` (log string calls it `AVC_IOCH_ENC_RESERVE`) |
| `0x80086102` | copy_to_user u32 | copies `g_avc_priv->reg_size` |
| `0x80086103` | copy_to_user u32 | copies `p_inst->inst_id` |
| `0x40086104` | copy_from_user 0x24 B | `enc_init_par_t` (36 B): `+0 enc_width`, `+4 enc_height`, `+8 frame_rate`, `+12 slice_cfg_cnt`, `+16 cfg_num_each_task`, `+20 odd_even_mode`, `+24 drv_work_mode`, `+28 dvfs_enable`, `+32 bool slice_rdy_check_enable` + 3 pad; work mode `<100` offline / `100,101` hardlink / `200` linesync; sets slice/DVFS clock OPP; rejects invalid resolution |
| `0x80086105` | u32 in/out ptr | reserve HW encoder core via waitqueue; returns value, `-1` on failure |
| `0x80086106` | u32 in ptr | release encoder core |
| `0x80086107` | u32 in/out ptr | wait IRQ (up to 100 jiffies/retry), returns IRQ status, `-1` timeout/interrupt |
| `0x80086108` | copy_from_user 0x108 B | `h264_enc_cmd_node_t` (264 B): `+0 inst_id`, `+8 enc_num`, `+16 send_otc_us`, `+24 process_oct_us`, `+32 hardlink_enable`, `+36 r2t_enable`, `+40 ctx_id_mask_r2t`, `+44 ctx_id_mask_h264`, `+48 avc_wait_irq_id_mask`, `+52 slice_cfg_cnt`, `+56 irq_slice_rdy_cnt`, `+60 irq_slice_size[16]`, `+128 irq_slice_pts[16]`, `+256 irq_status` (+ alignment pads); enqueue command/register/chain node into cmd FIFO and trigger core/R2T |
| `0xc0086109` | copy_from_user 0x108 B + copy_to_user 0x108 B | enqueue wait node, wait IRQ, return filled node (`irq_status`, slice ready counts/pts, enc_num) |
| `0x8008610a` | 0x108 B out | get IRQ param node from `priv_avcenc_check_irq` |

The 0x24 B `enc_init_par_t` and 0x108 B `h264_enc_cmd_node_t` layouts are now
byte-exact from the N3 `1300` module DWARF and match the N3 `0900` module
(DWARF confirms the same sizes/offsets; the two module SHA-256 hashes differ).
They are encoded in [`sdr/codec_abi.h`](../../sdr/codec_abi.h) and checked by
[`sdr/test_codec_abi.c`](../../sdr/test_codec_abi.c). A live PAL/NTSC
`e3t_h264_testenc` logger capture on stock N3 `1300` Enforcing confirmed the
runtime `SET_INIT_PAR`/chain/ION sequence (73 ioctl records per run) and mapped
the `/dev/codec-cdma` switch `0x80086301..0x80086313` (reg base/size,
HEVC0/HEVC1/R2T/AVC chain address/size, reserve/release and wait IRQ); see
[Analog DVR design §7](../../findings/sdr/analog-dvr-design.md#live-codec-logger-active-bench-2026-12-25-n3-1300-stock-enforcing).
The freestanding `-nostdlib` caller and full buffer-content validation remain
pending.
`lib264_drv.so` opens `/dev/codec-h264e`, `/dev/codec-r2t`, `/dev/codec-cdma`
and `/dev/mem` (`O_RDWR|O_SYNC`), mmaps register/command chains and programs
hardware via `/dev/mem` plus command-DMA ioctls. `e3t_h264_testenc` usage is
`log_file -d config_file [-p key=value ...]` with keys such as `SourceWidth`,
`SourceHeight`, `FrameRate`, `FramesToBeEncoded`, `InputFile`, `ReconFile`,
`Bitrate`, `CABAC`, `IntraPeriod`, `QPFile`, `RateControlEnable`,
`SliceLevelRateControl`; prior live N3 SD-OS runs encoded PAL `640×288@50` and
NTSC `640×240@60`, 10/10 frames, 72,332 B / 65,590 B, `lu_stride=768`, clean
`ffmpeg` decode. The kernel module allocates its internal 1 MiB pool via an
internal ION client (`ion_client_create`/`ion_alloc(0x1000,4)`/`ion_map_kernel`);
it exposes no dmabuf import API. Zero-copy external dmabuf into
`codec_h264e_e3t.ko` remains **HYPOTHESIS**.

**Legacy ION userspace ABI:** `kheaders` `include/uapi/linux/ion.h` exposes
`ION_IOC_ALLOC` (`_IOWR('I',0,struct ion_allocation_data)` =
`0xc0204900`, 0x20 B), `ION_IOC_HEAP_QUERY` (`'I',8`) and ABI version (`'I',9`).
`libion.so` decomp additionally uses `0xc0044901` FREE (also the legacy probe
in `ion_is_legacy`), `0xc0084902` MAP, `0xc0084904` SHARE, `0xc0084905` IMPORT,
`0xc0104906` CUSTOM, and shared handle/custom subcommands `0xc018490a` GET_PA,
`0xc010490c` EXPORT_SHARE_HANDLE, `0xc010490d` IMPORT_SHARE_HANDLE,
`0xc018490e` PART_SYNC. The codec/ION command constants and argument sizes
are collected in [`sdr/codec_abi.h`](../../sdr/codec_abi.h); the preload logger
[`sdr/codec_ioctl_logger.c`](../../sdr/codec_ioctl_logger.c) snapshots pre/post
arguments and `tools/field/n3_codec_log.py` decodes them. `libvenc_util.so`
`swl_hw_mem_alloc` calls `ion_alloc(fd, size, pagesize, heap_mask 0xff04, 0)`
(32 B allocation data, handle at `+0x18`), `ion_share` (8 B
`{handle, fd}`), then `ION_IOC_CUSTOM` (`0xc0104906`, 16 B outer
`{cmd=0xc018490a, pad, void *arg}`) with a 24 B inner buffer (`share_fd` at
`+0`, physical address u64 at `+8`), `mmap(share_fd)` with
`PROT_READ|PROT_WRITE, MAP_SHARED`, and passes physical addresses to the
encoder. There is no `/dev/dma_heap` or `/dev/dma-buf` on stock; `/dmabuf:` fds
belong to the media server's existing allocations, not a proven codec import
path. `codec_h264e_e3t.ko` internally allocates its 1 MiB pool via ION and
exposes no external dmabuf import API; zero-copy external dmabuf remains a
hypothesis.

## 5a. Latency decomposition and optical test plan (X6, 2026-12-25)

**Static map of the presentation paths (not a latency measurement):**

- **Display pipeline:** VOP0 (`vop_lcdc0`, 1920×1080@60, blending) → MIPI-DSI
  4 lanes → `boe_ek7930` panel (DT 148.5 MHz, 2200×1125 total, 16.0 ms active
  of 16.667 ms) with I2C `aw99703-bl` backlight (not PWM). VOP IRQ cadence is
  **LIVE** 60.0001 Hz VSYNC and VSYNC→CFG mean 15.5101 ms (§2); `/proc/display`
  shows stock planes 5/6/7 occupied and VOP1 unused. No DRM/SurfaceFlinger;
  userspace talks to `/dev/dji_display` + `/dev/dji_c2d` and dmabufs.
- **`sdr-view` route:** analog demod publishes a 640×360 ARGB canvas through
  the seqlock shm; `sdr-view` polls and CPU-blits (2× scaled) into the stock
  UI's 1920×1080 dmabuf and calls `odji_display_hook_repush` (interposing
  `duss_hal_display_push_frame`); `dji_glasses` is pinned to CPU3 and the stock
  compositor thread runs ~20 ms event/recompose with `VsyncThread`. Blit cost
  is measured (~442 MB/s stores, 7–12% CPU3), but the publish→blit→push→VOP→
  glass interval is unmeasured. The plane-6 takeover design is unimplemented
  and `test_disp` is non-passive.
- **`pc-display` route:** TCP 5572 `[u32le len][Annex-B AU]` over device-mode
  RNDIS → release-fork child → OMX tunnel `OMX.dji.video_decoder.avc.vc8000d`
  → `OMX.dji.iv_renderer.yuv.extra_blending`; 1080p60 stream and zero-drop
  count are **LIVE** (2026-12-04), but TCP/RNDIS/encode/decode/OMX-sink and
  VOP/panel latency are unmeasured.
- **Remaining static unknowns / gates:** panel gate/emission latency and exact
  panel command mode (DT gives timings, not scanout-to-light delay); VOP plane
  queue depth/active composition; whether `sdr-view`/`pc-display` add frames
  or buffering; whether plane-6/GRAPH1 takeover improves latency and how it
  interacts with stock OSD/plane order. Do not modify timing, plane order,
  DSI, PWM or panel registers to answer these; use passive VSync/console
  counters plus external optics.

**Optical-source hardware test plan:**

1. **Source and marker:** an external video source showing a changing unique
   frame/field ID (large counter plus distinct field/frame patterns) and a
   source-side optical marker LED/trigger aligned to source frame/field start;
   for analog use an analog test-pattern generator or VTX/camera (PAL 50i or
   NTSC 59.94i, low-power RF under approval), and for `pc-display` a host
   encoder (ffmpeg/H.264) sending the same counter content at 1080p60 over TCP
   5572/RNDIS. A high-speed camera (≥240 fps global shutter, ideally ≥500 fps)
   on a fixed fixture views the source marker and N3 panel together; a fast
   photodiode/scope on panel emission is an alternative if the panel fills the
   view. Record common-clock timestamps for marker and panel emission.
2. **Conditions:** (a) stock reference route using the same physical
   counter/source through a stock-supported N3 path (for example stock O4 Air
   Unit liveview; if no O4 link is available, stock local playback of the same
   encoded clip with the route limitation stated); (b) `sdr-view` overlay on
   stock UI with the analog source; (c) `pc-display` release-fork OMX tunnel
   with the host stream. Keep geometry, brightness, source cadence, fixture
   and network state constant; log exact device/build, `analog.status`/daemon
   cadence/canvas seq, sender AU/timestamps, and optionally run the passive
   `n3_vsync_probe` kprobe for VSYNC phase (no display mutation).
3. **Procedure and gates:** preflight read-only baseline (`/proc/display`,
   VSYNC probe, thermal/backlight, no `/data/lastframe*` files, `/vendor` ro);
   record a stationary and a moving-counter run of 5–10 min per route, plus a
   30 min moving-video soak for panel acceptance (per
   [n3-analog-cadence](../sdr/n3-analog-cadence.md)). Report source cadence /
   parity, unique presented frames, source gaps, repeated/dropped/frozen
   frames, p50/p95/p99 source-to-photon latency, jitter, longest freeze,
   temperature/throttling and any UI watchdog event. Clean-run gate: zero
   unexplained missed fields/frames and no freeze; stop on thermal throttle,
   crash/watchdog or panel artifact and restore stock. All logs/scratch stay
   in `/tmp` or SD scratch, not `/data/lastframe*.bin` or eMMC; no `test_disp`,
   plane-6 active push or panel/PWM/timing writes until a separate approved
   active-bench plan (and a `/tmp`-only non-passive path for `test_disp`) exists.

## 6. Safe next steps

1. **Userspace display:** build/run a reviewed query-only `/dev/dji_display`
   client (`GET_FEATURE`/`DISP_GET_FEATURE`/plane/timing readback) on stock or
   SD-OS as root; do not use `test_disp pushframe`/`setorder`/port/timing until
   an explicit active-bench decision accounts for plane-6 occupancy (PID 1106
   is gfx1/AR layer), global order effects and `/data/lastframe*.bin` writes.
   PR #8's unmerged `sdr/dji_vop_probe.c` (`--query`) is a candidate but is
   untested on hardware; do not merge it blindly.
2. **VSync/unique-field:** keep `/proc/display/irq` and the passive
   `n3_vsync_probe` available for SD-OS measurements; run the optical/high-speed
   plan in §5a for true glass-to-glass latency; do not call
   `dji_display_wait_vsync`/`set_timing_gen` without an active consumer and
   rollback.
3. **Input/PWM:** load the fixed passive `n3_input_probe` during a controlled
   bench where an operator presses a real button (no `uinput`/synthetic events),
   verify `gpio_keys`/`omc_keys` code/value/ts capture and `rmmod`; PWM channel
   ownership is mapped statically in §1a (buzzer `pwm1`, fan `pwm3`, crystal
   `pwm6`, regulator-owned `pwm2/4/7`); keep `pwm2/4/7` untouched and only run
   an active PWM test with snapshot/restore after review.
4. **Codec/DVR:** the LD_PRELOAD logger (`sdr/codec_ioctl_logger.c`, default
   `/tmp/odji_ioctl.log`) and decoder (`tools/field/n3_codec_log.py`) are built
   and host-tested (`sdr/test_codec_abi.c`, `tools/field/tests/test_n3_codec_log.py`)
   and the logger cross-compiles for Android arm64 with NDK r27c. In an
   approved active bench (output/config/input/recon/log all in `/tmp` tmpfs,
   runtime Permissive/`dji_services` preload path unverified on this binary,
   monitor temperature/CPU, concurrent `dji_media_server`), run
   `e3t_h264_testenc` under the logger and decode the captured raw ioctl
   sequence to confirm the 0x24/0x108 buffer contents and ION/GET_PA path;
   only then test dmabuf export/import and consider a kernel bridge. Keep the
   SD card payload `499e8c61…` and `DISABLED` marker unchanged unless a
   separate card-update backup plan is approved. See
   [N3 media/DVR storage](../firmware/n3-dvr-media-storage.md#static-codecion-abi-and-background-recorder-confirmation-2026-12-25)
   for the background-recorder/RecordStreamSink static status and bench gates.
