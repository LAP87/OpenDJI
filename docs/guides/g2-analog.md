# Goggles 2 analog video bench

**Live internal-receiver picture verified on 2026-12-13.** The G2 radio die
(`2ca3:5002` Pigeon, not Sparrow2) now produces decoded analog video end to
end: on-die FM-S8 on Pigeon AP0 → raw USB 3.0 `bulk10` → E3T
`pigeon_sdr_daemon` → `sdr-canvas.shm` → the G2 Micro-OLEDs through the
`mod_sdr_view` + `mod_display_hook` path. First **NTSC colour lock
(`color=1`)** with full 240-row fields. The earlier 2026-12-12 run below was
negative only because the internal die path was not open yet.

On 2026-12-12 the connected unit identified as `e3t_zv900`, Android 9,
incremental 19109. The operator reported a running 5.8 GHz analog camera.
Frequency, standard and received strength were not measured.

## 2026-12-13 / 2026-12-14 — live Pigeon NTSC & Route C `VIDEO0`

| Stage | Result |
|---|---|
| Die ownership | Volatile LK mode-0 (`0x214`, `modem-pub_key` omitted) on `10.00.81.84` via [`tools/pigeon/pigeon_patch_analog.py`](../../tools/pigeon/pigeon_patch_analog.py) + [`sdr/pigeon_bringup.py`](../../sdr/pigeon_bringup.py); `--restore` returns 100% stock |
| IQ source | Read-only RTA7 hook ([`sdr/pigeon_rta7_hook.c`](../../sdr/pigeon_rta7_hook.c)) with 4-tier 5-instruction `ubfx` auto-shift (`0/2/4/6`) copies 1.5 ms IQ16 halves from `0xFAD40000` into a 128-slot IQ8 ring at `0x0F000000` via bounded `CMD_STREAM` (44 halves = 66 ms, `ovr=0`, zero watchdog trips) |
| Discriminator | [`sdr/pigeon_iq_tx.c`](../../sdr/pigeon_iq_tx.c) `2×`-unrolled `clz`-normalized 16 KiB L1-LUT FM-S8 on Pigeon AP0 (`127` codes = π rad), 92 KB batched writes over `/dev/usb-ffs/bulk10` (iface 10, ep `0x8b`) |
| Host demod | [`sdr/pigeon_sdr_daemon.c`](../../sdr/pigeon_sdr_daemon.c) 16-URB async `usbfs` ring + `20 ms` chunk-gap reset feeds `fm_cvbs_push_phase_i8()` into `fm_cvbs_demod.c` (`analog.status`/`analog.cmd` IPC, 2 s lock holdover) |
| Display (Route C) | `sdr-canvas.shm` → [`mod_g2_video0.so`](../../mods/mods/g2-video0/README.md) + `mod_display_hook.so` acquires `VIDEO0` (`plane_id=4`, `ARGB8_I32=20014`, `1920×1080`) directly under stock `GRAP0` OSD (`last_rc=0`, 1200+ pushed frames verified live) |
| Picture & Tuning | Full `rows=240` fields, `color=1` NTSC lock verified on G2 OLEDs; channel/table changes use `pigeon_patch_analog.py --freq <MHz>` + ~30 s LK reload. Runtime `CMD_SET_NF` (`DACR`+`VBAR`-safe) wrote CP addresses `0x128E…` inside the staged X164 image copy at `0x12804000`, not live X164 external memory, so its no-change 5804 vs 5826 MHz result did not test live X164 table writes; live X164 writes would require type 26 or a reload |
| One-command launcher | [`sdr/g2_analog_start.sh`](../../sdr/g2_analog_start.sh) (`--start`, `--status`, `--stop`/`--restore`) |

## 2026-12-14 afternoon follow-up (display soak + X164 5.8 GHz search diagnosis)

- **Fullscreen `GRAP0` display soak verified (`ui_held=1`, zero background flash):**
  `mod_display_hook.so` adds mutex serialization, `odji_display_hook_repush_with_pre()`, and `odji_display_hook_set_hold_ui(1)` (parking `GFX-Client` after boot); `mod_sdr_view.so` opt-in `/data/local/tmp/odji/g2-fullscreen` scales `640×360 → 1920×1080` synchronously in `pre_push` on `dji_glasses`'s exact `g_last_buf` pointer (`setsid` launch avoids `adbd` PTY exit). Live-verified for `1,860+` / `60+` frames (`rc=0`, `health=1`) with zero stock-wallpaper flicker. (Note: suppressing stock `push_frame` or passing copied `frame_buf` structs returns `-1001` at ~240 pushes, and `VIDEO0` plane 4 lies behind the opaque idle `GRAP0` layer.)
- **RTA7 `sh=8` + `7.68 MS/s` decimation + `0x0E8DDC` root cause:**
  Live `mb[11]=peak` / `mb[12]=zero_wait` telemetry showed `zw=0` at `15.36 MS/s`, `pk` swinging `2 → 581 → 29 → 182`, and `live_15m_sh8.png` alternating clean Betaflight OSD with static noise bands. Inspecting `cp.img` revealed `pigeon_patch_analog.py` pinned the 2.4 GHz search list (`0x0E8DC4..0x0E8DDA`) but missed the adjacent 12-entry **5.8 GHz search list (`0x0E8DDC..0x0E8DF4`)** and two 5.8 GHz channel tables (`0x0E8C24..0x0E8C3A`, `0x0E8CA4..0x0E8CD8`) plus trailing `cp_RTOS.bin` slots (`0x2BEDDC..0x2BEE70`). These extra slots are now exposed behind `--lock-all-tables` in `pigeon_patch_analog.py` / `g2_analog_start.sh` (and `7.68 MS/s` behind `--7m68`) for live bench verification.

## 2026-12-17 continuous RX, gain and display fixes

- **Display flicker fixed (LIVE):** `mod_display_hook.so` now also interposes
  `EwBspDisplayCommitBuffer` and parks the Embedded Wizard render thread while
  `hold_ui` is active, so the stock wallpaper and connection dialog stop
  painting over the analog canvas. Verified with `ui_held=1`, `health=1`,
  growing `frames` and consecutive dmabuf captures showing only the updating
  canvas. The launcher waits for `init.svc.dji_glasses=stopped` before the
  manual `LD_PRELOAD` start and retries once if no frames appear.
- **AMT continuous RX tooling:** [`sdr/pigeon_amt_rx.c`](../../sdr/pigeon_amt_rx.c)
  enters/exits Pigeon CP AMT RX mode (`0x0608` mode 2 auto-AGC or mode 3 manual
  gain, `0x0602` exit) and provides `status`, `cap`, `bench`, `mmu` and
  `pin` helpers. `analog.cmd` accepts `rows N` (32..240, default 180) to
  relax the publish gate for AMT partial fields.
- **Current picture limit:** SEARCH mode self-paces contiguous fields but the
  CP AGC hunts between saturation and near-zero (`pk` 4095 / ~100–280 / ~2–11);
  AMT mode 2 saturates the ADC and AMT mode 3 manual gain (with the fixed
  hook, `-25` → steady `pk≈97–180`, `fps 11–17`, `locked=1`) still shows
  RXDFE free-run capture banding and occasional CP resets. Hook-side gain
  pinning is safe after the `.bss` aliasing fix but does not disable the
  SEARCH AGC. The CP SDR `SET_ANALOG_MODE` command (`set=1, id=0x2e`) is a
  log-only stub on this firmware and does not change gain or mode. A
  CP-native `set=3,id=0x12` frame on `/dev/dmi_msg_local_cmd` runs the full
  AMT handler and reliably enters mode-3 AMT on a fresh bringup; in AMT the
  hook command `pigeon_amt_rx cfg <nf> <bw> <ant> <gain>` updates the gain
  live without a CP reset. AMT `bw=3` stayed alive and needs the pending live
  demod/picture check after the G2 reconnects. Bench measurements and CP
  dispatch analysis:
  [`findings/sdr/g2-pigeon-analog-rx-and-display.md`](../../findings/sdr/g2-pigeon-analog-rx-and-display.md)
  and
  [`findings/sdr/pigeon-sdr-command-map.md`](../../findings/sdr/pigeon-sdr-command-map.md).

- **2026-12-21 clipped-sync fix (LIVE):** SEARCH-mode H-sync tips are
  attenuated by the DFE channel filter (near-zero IQ amplitude, random phase),
  which caused noisy/partial fields. [`pigeon_iq_tx.c`](../../sdr/pigeon_iq_tx.c)
  now detects samples below 30 % of each half's peak and emits a fixed
  negative sync-tip phase step (`-110` Q8). On the current demod this raised a
  32-half capture from `hsync=327 rows=220` to `hsync=743 rows=240`, and the
  live daemon (`--ntsc --freq 5802`, `pigeon_iq_tx 600 budget=6`) reached
  `locked=1 color=1 rows=238-240 snr_db=21-29 dB` with `ovr=0` and a clean
  `sdr-canvas.shm` scene. Remaining: CP SEARCH gain-state cycling still drops
  the picture for ~10-30 s stretches; wall-clock fps is 1-9 at ~4 MB/s paced
  streaming. Details in the
  [G2 Pigeon bench findings](../../findings/sdr/g2-pigeon-analog-rx-and-display.md#2026-12-21-follow-up-clipped-sync-reconstruction-gives-a-live-240-row-picture).

- **2026-12-22 runtime X164 code injection (LIVE):** the type-26 debug
  primitive can write X164 external memory, including the zero-filled external
  data cave at `0x116db000`. Writing short shellcode there and redirecting the
  type-96 dispatch entry `0x116d7ee4` to `0x116db000` runs it when a watch/type-96
  action-3 trigger is sent (`fastprobe ca 10211458 110e9964 2; fastprobe wa`,
  after stopping `dji_hdvt_gnd` and sending `SEARCH_REQ` mode 2). End injected
  code with a branch to the original wrapper `0x11420932`; `SQ.ret` and jumping
  directly to the epilogue `0x11420A7A` break later injected triggers. Only
  about the first `0x80` bytes of the cave (`0x116db000..0x116db07f`) are safe;
  `0x116db080` and above caused failed triggers and Pigeon resets. Rewriting an
  already-executed cave address can execute stale cached code, so prefer a
  fresh bringup. Tested X1643 instruction forms and encodings (mov/shift/adds/
  cmp/branches/CPM `SC.in`/`SC.out`) are listed in the
  [G2 Pigeon bench findings](../../findings/sdr/g2-pigeon-analog-rx-and-display.md#2026-12-22-follow-up-runtime-x164-code-injection-verified-isa-forms-and-cpm-checks);
  CPM `0x20`/`0x1C` read/write back correctly, while the N3-style data-DMA
  mapping to shared memory has not yet produced an observable write.

- **2026-12-23 X164 memory access and SEARCH-state snapshots (LIVE):** direct
  `LS0.st/ld` word access to X164 external memory (including shared
  `0x0F801F00`) works from the cave. The safe MB_OUT dumper
  (`x164_dump_mid.py`, 7 lines / `0x70` bytes, 9604-byte copies preserving
  `g0`/`r4`) and single-word writer (`x164_write.py`) ran repeatedly with
  health checks. CPM `0x00..0x3d0` (step 4) read identical at strong vs weak3,
  and internal external snapshots across the five coarse SEARCH peak bins
  showed no proven 5-state gain-control word; observed state-dependent fields
  and payload encodings are listed in the
  [G2 Pigeon bench findings](../../findings/sdr/g2-pigeon-analog-rx-and-display.md#2026-12-23-follow-up-direct-x164-ls0-access-safe-dumps-and-search-state-snapshots).
  Static CP analysis also showed that the previous `0x110563b8` dump missed
  the per-core tail `0x110783b8` and the separate SEARCH handler context
  `0x110e9964`; those are the next live dump targets.

- **2026-12-23 offline AGC cross-check (STATIC/EXTERNAL):** `cp_X164` contains
  two 59-entry `{gain_dB -46..+12, lna, tia, pga}` tables at
  `0x11608dec`/`0x11608fc4`, matching the shape of the WM150 reference tables.
  Re-analysis of the saved internal snapshots found repeated signed `+40`,
  `+10` and `-20` gain-like values in several runtime structures: 15-entry
  arrays at `0x33a0+0x40*n` and `0x3a9a+6*n`, 4×`s16` arrays at
  `0x3d8e`/`0x3dac` (candidate AGC state block with nearby power values),
  three `0xac`-stride records at `0x8d00`, five `0xdc`-stride RF-config-like
  records at `0xb280` (frequency-like `0x0a42`/`0x0a00`, paired
  `0x10100000|(gain+7)` words), and descriptor-like blocks at `0xbec0`/`0xe4c0`.
  The old `0x8D40/8D44/8D48` note was off by two bytes and mixed runs; freeze
  peak bins do not map deterministically to a gain value. Which field drives
  the RF hardware and whether writes persist are still untested; the prepared
  `/tmp/opencode/g2_next_live.py gain` test waits for G2 reconnection and the
  live driver now refuses to run on an N3-only ADB bus. Details in the
  [G2 Pigeon bench findings](../../findings/sdr/g2-pigeon-analog-rx-and-display.md#2026-12-23-offline-follow-up-agc-gain-field-candidates-in-saved-snapshots).

Still open: runtime CEVA `X164` frequency-change path without LK reload, a
stable gain/AGC mode without CP resets, live verification of CP
`0xFEEDFACE` frames on `/dev/dmi_msg_remote_cmd`, and the stock
`libOmxMdcSenderSink` liveview injection path ([`findings/mods-and-ui/display-compositor-and-ui.md`](../../findings/mods-and-ui/display-compositor-and-ui.md)).

DJI's [Goggles 2 FAQ](https://www.dji.com/support/product/goggles-2) lists no
stock analog video input. This describes the product's supported functions.
OpenDJI uses [Pigeon](../../sdr/pigeon_sdr_daemon.c) on G2 and
Sparrow2 on N3/G3.

## Earlier host preview and 12 December observations

The 13–14 December device results above supersede the earlier input limitation.

| Stage | Observation | Boundary |
|---|---|---|
| Input from the actual G2 (2026-12-12) | At 23:14:09 and 23:14:11 CET, analog.status, sdr-canvas.shm, sdr-canvas.bin and capture_*MHz.iq were absent from OpenDJI's default data directory. | Superseded by the 2026-12-13 live run above; at that time the Pigeon die path was not open. |
| Decoder | A continuous synthetic 15.36 MS/s single-channel IQ16 stream produced 102 PAL fields and 123 NTSC fields on the host. | Two separate runs. These are test patterns. |
| Short reference captures | s8_6.iq yielded a 112-line strip. Both lanes of t_a0c.iq yielded 101 lines each. s8_1.iq and s4_3.iq were rejected. | Local shramko-analog-fpv-link demod/data test fixtures at 15.36 MS/s, around 11 ms each. None is a full field or attributable to the attached G2. |
| Display | A 1280×720 H.264 host preview of the test patterns decoded successfully. | No G2 display path was tested. |
| Portability | The preview compiled and linked for Android 9 ARM64 and ran on Linux x86-64. | No installation, firmware change or execution on the goggles. |

## Run the receiver-independent preview

The [preview](../../sdr/analog_preview.c) takes an existing, continuous stream
on stdin and writes concatenated P6 frames on stdout. It never opens a radio
or changes a device. Choose the **known** sample layout and sample rate of
your own source. A 5.8 GHz carrier frequency is not the sample rate.

```sh
cd sdr
cc -std=c11 -O3 -Wall -Wextra analog_preview.c fm_cvbs_demod.c -lm -o /tmp/analog_preview
python3 -IB test_analog_preview.py -v

# Example for a known PAL IQ16 recording, one channel, 15.36 MS/s
/tmp/analog_preview iq16 15360000 --pal < camera.iq |
  ffplay -loglevel warning -f image2pipe -framerate 50 -vcodec ppm -i pipe:0
```

For NTSC set the playback rate to `60000/1001`. Omit the standard flag to let
the demodulator choose. The preview emits one line-scaled 640×480 image per
accepted field. This is a diagnostic display with no audio, timestamp recovery,
or latency guarantee. A slow reader can apply backpressure. Use on the bench.

| Format | One time step |
|---|---|
| iq16 | signed little-endian 16-bit I, Q |
| pair0 or pair1 | signed little-endian 16-bit I0, Q0, I1, Q1. Select the corresponding channel. |
| iq8 | signed 8-bit I, Q |
| phase8 | signed FM phase increment, 127 units per π |

Supported rates are 15360000 and 7680000 samples/s. The lower rate cannot
represent the full PAL chroma band. Optional flags are `--mono`, `--invert`,
`--pal`, `--ntsc` and `--partial`. Do not concatenate recordings with unknown
gaps. The decoder assumes a continuous clock.

The preview requires two vertical syncs, a period within 4% of nominal,
stable geometry and at least 75% observed active rows. These thresholds
are display heuristics. The optional partial mode emits a diagnostic strip
only at EOF if there was no full field, at most one vertical sync and
enough horizontal syncs. Vertical position of the strip is unknown.

| Exit status | Meaning |
|---|---|
| 0 | At least one complete preview passed the checks |
| 1 | No accepted picture |
| 2 | Invalid input, incomplete sample or I/O error |
| 3 | Partial strip only, labelled in the PPM header |

## Remaining hardware test

For reproducible G2 replay, record the layout, rate, channel count, continuity and provenance.
A useful initial fixture would contain at least 100 ms of uninterrupted IQ
from a known changing test pattern. Confirm the pattern changes with the
camera, that consecutive fields remain synchronized, and that stopping the
source stops new video. Treat on-screen playback and latency as separate tests.
