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
| Host demod | [`sdr/pigeon_sdr_daemon.c`](../../sdr/pigeon_sdr_daemon.c) 16-URB async `usbfs` ring + `20 ms` chunk-gap reset feeds `fm_cvbs_push_phase_i8()` into `fm_cvbs_demod.c` (`analog.status`/`analog.cmd` IPC, 2 s lock holdover).  G2 phase-I8 streaming (`--phase-i8`) uses an 8×46,080 B URB ring, 128 KiB phase ring, direct rolling-strip publish and streaming `until_field` pixel batching. |
| Display (Route C) | `sdr-canvas.shm` → [`mod_g2_video0.so`](../../mods/mods/g2-video0/README.md) + `mod_display_hook.so` acquires `VIDEO0` (`plane_id=4`, NV12 `YUV8_SP420_YUV` with 2048-byte stride, visible `1920×1080`) directly under stock `GRAP0` OSD (`last_rc=0`, 900+ pushed frames verified live) |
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

- **2026-12-24/25 live bench and host updates (LIVE / HOST):** after the
  battery death, fresh volatile boot required runtime SELinux Permissive via
  `busybox devmem 0x12c85b4 32 0` because `tinkerglass` had not persisted; no
  firmware or partition was written. Keepawake held `otg_state=3` and audio
  was muted (`dji.audio_service=0`). A fresh `v25_norm` bringup at 5804 MHz
  with one `pigeon_iq_tx 120` sender and modded `dji_glasses` under
  `u:r:dji_glasses:s0` restored a live OLED picture (`health=1`). A 30 s
  baseline measured `locked` 40 %, `rows` mean 101.5, `fps` mean 10.27 and
  `mbps` mean 5.95; strong windows reached `rows=239–240`, `fps 10–15`.
  `SELECT_UAV_REQ` `watch=0/1` did not stop the CP peak cycle
  (`4095 → 3–60 → 2500+`); the old `v26_gainfix` gain-pin image was later found
  to overwrite the X164 record header (invalid experiment). Offline table audit
  found unpatched 5.8 GHz descriptors, now included behind `--lock-5g8-search`;
  the built `v27_fulllock` image is ready for the next live test. Host/launcher
  updates: canvas
  `publish_field` metadata (`field_id/ready_us/epoch`), URB resubmit before
  locked blit/publish, 6 s lock hold before snow, new status counters
  (`fields`, `published`, `rows_interp`, `rows_held`, `epoch`), launcher
  `--transport`/`--pq`/`--chroma`/`--rows`/`--tx-budget`, and mock-ADB tests.
  Live follow-up on 2026-12-25 confirmed the metadata/viewer path
  (`epoch=1573787621`, viewer `seen=480 duplicates=0 repush_ok=480 failed=0
  max_age_us≈220 ms`) and tested P0/P1/P4/P3 images (`v27_fulllock`,
  `v28_plan5g8`, `v29_hold5g8`, `v30_gainpin`): all still showed the five-level
  peak cycle over ~70 s. Corrected `SELECT_UAV_REQ` watch=1, runtime gain groups
  `active`/`scan15`/`ring8d`, and the 20 s PQ sweep (`auto`/`sharp`/`rescue`)
  were also measured; details in the findings. `--hold-5g8-search` is available
  as an opt-in P4 patch flag. Details and logs:
  [`findings/sdr/g2-pigeon-analog-rx-and-display.md`](../../findings/sdr/g2-pigeon-analog-rx-and-display.md)
  and [`findings/log/2026-12-25.md`](../../findings/log/2026-12-25.md).
  Example launcher call with an explicit transport (needed when an N3/G3
  shares the same ADB serial):

  ```sh
  bash sdr/g2_analog_start.sh --skip-bringup --transport <tid> \
      --freq 5804 --std ntsc --halves 120 --pq auto --rows 180
  ```

- **2026-12-26 host-only latency pipeline updates (HOST/OFFLINE; live pending):**
  the raw-IQ G2 path (`pigeon_sdr_daemon --raw-iq8`) converts raw IQ8 halves to
  FM-S8 on the host and lets the demod thread publish directly into the
  extended `sdr-canvas.shm`.  `--strips 4|6|8|0` (default `0` / full-frame; strips are opt-in)
  publishes rolling canvas bands as each band's vertical-resampling stencil
  completes, marks holes uncovered until field-end repair, and keeps the legacy
  seqlock odd for the whole field so old full-frame readers still only see
  complete fields.  `mod_g2_video0` auto-detects the extension (requires the
  frame-cycle callback), merges covered bands into a persistent shadow canvas,
  keeps per-buffer even-row-pair ledgers, scales only dirty NV12 row ranges and
  keeps up to two app-queued frames (the active/displaying frame plus one
  pending frame) across the three buffers, never writing a queued buffer;
  `/data/local/tmp/odji/g2-video0-nostrip` forces the legacy full-frame path.
  The mod registers the G2 vsync callback for panel-period logging and supports
  an optional `/data/local/tmp/odji/g2-video0-pace` file (integer lead time in
  µs, default `2500`, clamped 500..10000) that commits the freshest shadow in
  the pre-latch window before the G2 frame-update IRQ (native G2 timing is
  `1920×1080@100.079 Hz`, `9.992 ms/frame`, with `next-cfg-offset-to-vsync`
  500 µs and a 1000 µs commit guard).  The launcher passes `--strips N` in raw
  or phase-I8 mode (`--raw-iq8` / `--phase-i8`); both paths use the extended
  shm and VIDEO0 strip consumer.  The AArch64 ARGB scaler uses a NEON
  `vqtbl1q_u8` 4→12 pixel expansion with a bit-identical scalar fallback, and
  the legacy full-frame path has a transient half-black field guard
  (`g2v_field_half_black`, covered by host tests).  VBI line blanking is
  disabled by default on the G2 raw/phase path (`fm_cvbs_set_vbi_blank(0)`,
  runtime `analog.cmd vbi off|on`; the generic default remains on).  Host
  suites cover moving-bar/field-ID/PAL strip ordering, band repair/coverage,
  legacy+strip concurrent readers, chunked `until_field` streaming, row-range
  ARGB scaling (including padded stride/alpha/row bounds) and pacing-window
  math.  Offline follow-up from Tinkerglass/Raven review added a phase-I8
  adjacent-impulse despiker (`--despiker impulse`, `analog.cmd despiker
  impulse`; threshold 40 phase-difference codes; clean synthetic fixture
  unchanged, injected-impulse corrupt PSNR 36.76→37.22 dB, visible >8-level
  pixels 476→290; live throughput/A-B pending).  A pre-existing NEON
  fast-path bug was also fixed: `until_field` returned `count - 6` when a chunk
  ended on a 7-sample fast block and the streaming caller replayed six samples;
  both fast commit branches now set `used = n + 7` (verified with real
  `ODJI_CVBS_NEON` `fm_cvbs_demod.c` under `qemu-aarch64`; live retest
  pending).  A display timing model `tools/pigeon/g2_latency_sim.py` gives
  nominal worst row 32.85 ms full-frame vs 24.49 ms strips-8 (not optical
  evidence; crosses 25 ms at ~3.5 ms pipeline delay).

- **2026-12-26 live validation (`LIVE`; optical G2G pending):** on G2
  (`e3t_zv900`, Pigeon volatile v34 at 5809 MHz, runtime Permissive, otg=3,
  audio muted, N3 left untouched) the sender wake path was fixed: a bare
  `O_NONBLOCK` drain read on `/dev/dmi_msg_local_cmd` still blocked ~720 ms per
  chunk, so the sender discarded 116/120 halves (`ovr=928`); a `poll(..., 0)`
  guarded drain and one persistent local_cmd fd removed the stall and ~19 ms/
  chunk open/close gap (phase-I8 sender ~14–16.6 MB/s, `gap_ms` 38–62 per 8
  chunks, `ovr=0`, `wake_err=0`).  The raw bulk endpoint ceiling measured
  27.6–28.9 MB/s, below the 30.72 MB/s full raw stream, so `--phase-i8` was
  added: Pigeon outputs 23,040-byte phase halves (15.36 MB/s USB), the host
  uses 8×46,080-byte URBs (a 23,040-byte URB caused packet babble/`URB error`),
  a 128 KiB phase ring, no raw converter thread, and streamed `until_field`
  pixel batching across 3 ms chunks.  `mod_g2_video0` retried allocation once
  after on-demand `fb_mem_init()` (`rc=0`), acquired VIDEO0 plane 4 (`rc=0`),
  registered frame-cycle+vsync callbacks and parked the stock UI (`hold_ui=1`,
  `frames=1381 health=1`; `dji_glasses` survived the session).  Live `--strips
  8` and `--strips 4` published rolling bands (`bands=8/4`, `pop` active) and
  `--strips 0` kept the legacy path; a pulled shm was 922,752 B with `OSDR`,
  `STRP`, band_count=8 and eight coverage-masked rows `0–45…315–360`.  Panel
  pacing scales the free frame before the pre-latch wait; measured vsync was
  `9992–9995 µs` (`vdt` 9873–10047 µs), default lead 2500 µs landed pushes at
  `since_vs` ~6658–8225 µs, while lead 1000 µs was too narrow (missed windows);
  software `age_us` averaged ~9.5–12.6 ms (max ~18–30 ms, a path metric, not
  optical G2G).  The launcher `--phase-i8 --strips 8 --route video0 --freq
  5809` completed RC=0 and a ~25 s soak with Pigeon `dji_hdvt_gnd` stopped
  stayed healthy (Pigeon uptime 852 s, CP state low byte 0x07, no URB errors,
  sender `ovr=0 wake_err=0`); `--stop` restored stock Pigeon and stock
  `dji_glasses`.

- **2026-12-26 later live fixes and corrections (`LIVE`; picture/display):**
  the earlier NV12 display claims in the host-only bullet above are superseded
  for the live path.  The G2 kernel rejected the 1920-byte NV12 luma stride
  (`stride not aligned to 256: 1920`); `mod_g2_video0` was switched to
  `DUSS_PIXFMT_ARGB8_I32` (`20014`, 7680-byte row stride = 30×256), after which
  the kernel logged `lcdc display 1st frame` and the OLED showed the live room
  with the legacy full-frame path (`g2-video0-nostrip` active).  VBI line
  blanking on reconstructed phase streams falsely detected 32.3 µs pulses in
  clipped/dark active video and blanked ~40–56 active rows per field; disabling
  VBI blanking on the G2 path (`analog.cmd vbi off`; default remains on for
  clean CVBS) made `rows_blank=0`, published ~90 % of fields, `fps≈27–30`,
  `rows≈210–240`.  The live demod tuning that kept full rate was `--deemph off
  --despiker off --pq auto`: enabling the de-emphasis shelf/neighbor despiker
  bypassed the 7-sample NEON fast path, dropped throughput to ~8 MB/s and gave
  a very bad picture; off/off/auto restored ~12 MB/s, `fps≈30`, `color=1`,
  `rows≈210–240`, `lock_duty≈94–100 %`, `last_rc=0`, `frames` growing.  The
  mod’s legacy path also skips a field whose right half is ≥90 % black while
  its left half is <55 % black (transient half-black guard); this is host-tested
  but not yet applied to rolling-strip mode.  Launcher fixes: the daemon
  truncates a stale `analog.cmd` at startup (an old `stop` killed fresh
  `raw_demod` starts), the launcher removes it, and the modded `dji_glasses`
  background launch includes a short shell sleep.  Field order was verified
  monotonic (field IDs increasing; skipped fields only), so apparent jumps are
  CP AGC/noise rather than reordering.  Rolling strips with ARGB output, VBI
  off and panel pacing were still pending live re-validation when the battery
  died and the power cable broke; no stock restore completed after that final
  session, so the next boot needs fresh volatile bringup and re-verification of
  stock/keepawake/Permissive state.  Remaining gaps: optical glass-to-glass
  timing with a 240 fps camera/LED (no `/dev/video*` capture device was
  attached), and full-rate display with the VIDEO0 mod active (~11.5–14.1 MB/s
  vs the 15.36 MB/s phase stream under scaling/CPU load).  `--pq sharp` on the
  phase path and `--phase-i8 --7m68` were not live-tested; panel timing/genlock
  and in-place scanout writes remain unenabled.

  ```sh
  # Preferred 2026-12-27 quick-fix live configuration: full-frame phase-I8 +
  # VIDEO0 NV12 (2048-byte stride), temporal/hold off, strips and pacing off.
  # --despiker impulse is offline-tested only; use --despiker off as live control.
  bash sdr/g2_analog_start.sh --skip-bringup --transport <tid> \
      --phase-i8 --route video0 --freq 5658 --std ntsc \
      --pq auto --deemph off --despiker off
  # Optional rolling strips (opt-in) and pre-latch lead in microseconds:
  #   add --strips 8 to the launcher; pacing default 2500 (2500..7000 tested)
  adb -t <tid> shell 'printf "2500\n" > /data/local/tmp/odji/g2-video0-pace'
  # Restore stock Pigeon + stock dji_glasses
  bash sdr/g2_analog_start.sh --stop --transport <tid>
  ```

- **2026-12-27 live N3 comparison, R1/C5 session, 60 Hz panel and temporal
  filter (`LIVE`; optical G2G pending):** an attached N3 (`e3t_zv300`, build
  38448, transport 60) running the custom Tinkerglass Analog mod was inspected
  **read-only**.  Its near-perfect picture ran at R1 5658 MHz with 20 MHz
  bandwidth, all four antennas combined (CP offload), phase-impulse click
  filter, channel filter, weak-picture adaptive bandwidth, sync flywheel,
  temporal filter and lost-line hold; `analog.status`/`radio.log` showed
  59.9–60.0 fields/s, `synced=100%`, `noise=0.2%`, `weak=0`,
  `signal_db=-56..-64`, `gain=19..27`, four antennas active, stock panel
  60 Hz (`plane4 get 120 frame 59.97fps`).  The N3 hook writes the radio-chip
  gain registers directly each frame (0.26 ms, 2 dB steps, 6/12 dB cut near
  full scale, up after 16 ms low) while holding the search.  On G2 Pigeon
  these radio-side methods are not directly portable (different CP/X164
  architecture, no AP RF bus), and the CP SEARCH five-state AGC/gain cycle
  remains the live picture-quality limiter.
  G2 live with the ESP32-C5 bench VTX on R1 (`5658 MHz`, backoff 80) and
  volatile `v35` `--freq 5658 --lock-5g8-search`: phase-I8 + strips-8 + ARGB
  VIDEO0 rendered the synthetic colour bars/moving boxes/multiburst/staircase,
  with `last_rc=0`, `bands=8`, `pop` active and `age_us≈15–17 ms`; rows swung
  ~19–240 with the CP gain states and snapshots showed grain/tearing.  The
  live vsync callback measured **`vdt≈16685 µs` (~59.94 Hz)**, not the
  earlier `9992 µs`: kernel dmesg shows stock `OMX.dji.iv_renderer` calling
  `simple_panel_refresh_diff_vfp vfp:48` at boot.  `mod_g2_video0` already
  paces on the measured period (lead 2500 µs landed `since_vs≈13.3–15.2 ms`);
  `g2_latency_sim.py --panel-period-us 16685` models the slower panel
  (strips-8 mean 18.43 ms / worst 31.14 ms; full-frame 28.51 / 39.49 ms).
  The N3 temporal-filter/lost-line-hold ideas were ported clean-room into
  `fm_cvbs_demod` and enabled by default on the G2 raw/phase daemon:
  `analog.cmd temporal off|on` disables/enables motion-weighted mixing with
  the same-parity previous frame, and `analog.cmd hold off|on` controls the
  two-field lost-line hold.  Host test 24 passes; live A/B is still masked
  by CP AGC cycling, and `--despiker impulse` live A/B remains inconclusive
  (keep `--despiker off` as the live control).  N3 was never modified; the
  G2 session restores stock Pigeon/`dji_glasses` at the end.

- **2026-12-27 quick-fix validation — cache descriptor, sync repair off,
  NV12 2048 stride (`LIVE`; optical G2G pending):** on G2 (`e3t_zv900`,
  transport 59) with the C5 bench on R1 5658 MHz and a fresh volatile v36
  quick-fix image (`pigeon_patch_analog.py --freq 5658 --lock-5g8-search`):
  the builder now unconditionally restores the RXDFE section descriptor in
  `cp_RTOS.bin` (`RTOS[0x23c4ec]`) from stock `0x00020033` (Normal
  Non-cacheable) to `0x00014c32` (Normal Write-Back Cacheable), verified in
  the built `cp_analog_plain.img`.  Live sender copy time dropped to
  `copy_ms≈230–260` per 960 halves (~0.25 ms/half) versus the multi-second
  uncached path; `pigeon_iq_tx` ran at 11–15.8 MB/s, `ovr=0`, `wake_err=0`,
  while CP gain cycling still alternated `sh=6 pk=4095` with `sh=2–3
  pk≈490–600` (`gap_ms≈55–68`).  The synthetic sync repair was disabled
  (`IQ_TX_SYNC_REPAIR`/`RAW_SYNC_REPAIR=0`) and the hook clamps
  `pick_iq_shift_tier()` to `sh=0` for peaks below 16; temporal filter and
  lost-line hold now default off, and the daemon defaults to no strips.
  `mod_g2_video0` allocates NV12 `DUSS_PIXFMT_YUV8_SP420_YUV` (fmt 2) with
  a 2048-byte stride (request width 2048 then rewrite visible width to 1920;
  `uv_off=2,211,840`) and pushes full frames (`last_rc=0`, `pop≈pushed`,
  `avg_us≈8.8 ms`, `scale_us≈4.5–10 ms`, kernel `vop 0 - video: lcdc display
  1st frame`, no stride error).  Demod `pq_step` auto thresholds moved from
  44/28 dB to 32/16 dB: live `pq_level` settled at 73–99 instead of 239–252,
  with `fps` 18–29, `rows` 236–240, `rows_interp` 1–4, `lock_duty=100 %` and
  `pq_snr_db` 25–27.  Colour bars, moving boxes, multiburst and staircase are
  readable and the white vertical bar is continuous; occasional snapshots
  still capture a torn/shifted field during CP gain collapse, so SEARCH AGC
  locking/fast gain remains the primary blocker.  To keep the display from
  flashing weak-gain fields while the SEARCH AGC cycle is present, the
  daemon now has a default-on good-field gate (`analog.cmd goodhold off|on`,
  `goodsnr N` default 22 dB, `goodtimeout MS` default 3000): fields whose
  `pq_snr_db` is below the threshold are not published, so the canvas holds
  the last good field; `analog.status` reports `good_gate`, `good_snr` and
  `good_dropped`.  A bench helper `sdr/pigeon_x164_pin.c` was added for the
  next live session to pin candidate X164 AGC state words at high rate
  through the verified type-26 debug-write path and to probe the
  `0xFAE9/0xFAEA/0xFAEC` windows from AP `/dev/mem`.  For the antenna-mask
  experiment, `pigeon_amt_rx rx` now accepts the CP parser's full 4-bit
  antenna mask (`1..15`) plus its optional `p9` selector (`0..4`), and the
  hook implements `CMD_APPLY_CFG` for live mask/gain updates while already in
  AMT mode (AMT entry itself still needs a fresh volatile CP boot; never use
  TX modes 0/1).  `sh sdr/build.sh`, `make -C mods check-host test-host`, and
  all `tools/pigeon` tests pass.  N3 was not touched; G2 was left running this
  quick-fix session at 5658 MHz.

- **2026-12-27 follow-up — gate A/B, antenna/AGC probes and torn-field
  cause (`LIVE`/`DEBUG`):** the SNR good-field gate held clean canvas frames
  but torn fields with high `pq_snr_db` still slipped through.  Per-field
  V-sync gaps/lines vary in 1.5 ms (23,040-sample) steps, so a geometry guard
  would reject most fields and was not kept.  Fresh AMT entries with
  `capdiff` showed only low-level noise in live blocks (`mean≈8`), and live
  `CMD_APPLY_CFG` antenna-mask changes reset CP; the AMT alternating-block
  artifact makes AMT unusable for antenna comparison.  X164 pin groups and
  `SEARCH_REQ` mode 2/3/1 tests left the strong/weak AGC cycle unchanged
  (mode 2 merely froze X164 at peak 3916).  A 12.6 MiB phase capture showed
  byte-identical ~43 KiB segments repeated at 46,080-byte spacing despite
  AP-side RXDFE scans showing fresh hardware data; hook `CMD_STREAM` timing
  varied 107–232 ms per 64 halves versus 96 ms real time, pointing at the
  CP hook copy/pacing path rather than the RF source.  `pigeon_amt_rx` now
  has a `capdiff` subcommand, and `pigeon_rta7_hook.c` restores the
  `CMD_CAP_184K` branch (4078 B).  Full results are in the bench finding.

- **2026-12-27 later — duplicate-half guard (`HOST/OFFLINE`; live pending):**
  fast USB captures (daemon stopped) showed exact repeated 1.5 ms phase
  halves: 68/347 pairs at 15.36 MSPS and 104/639 at 7.68 MSPS (bytes 1..end
  identical, sample 0 differs at the half boundary), stretching V-sync gaps
  in 23,040-sample steps.  `pigeon_iq_tx.c` now skips exact repeats before
  USB and logs `dup=`; a `DSB SY` was added in the hook after the ring copy
  before publishing `mb[8]` (hook 4082 B).  Offline replay of the captures
  improves 15m `fields 20→21`, `free_wraps 6→0`, `rows 236→240`,
  `lines 358→262`, and 7m `fields 31→35`, `published 17→21`, `fps 12→17`.
  Live verification is pending because the G2 host USB disconnected during
  the fast capture; reconnect/power-cycle the G2 before re-testing.  N3 was
  not touched.

- **2026-12-27 evening — hook head poll and antigravity review (`LIVE`):**
  after G2 reconnected, a fresh volatile v37 image (new hook 3858 B) and
  modded VIDEO0 session were tested.  The hook now polls one atomic head word
  of the next half (`s[0]`/`s[HALF_WORDS]`) instead of two tail words, and
  discards an edge when both heads changed; a fast 8 MB capture showed **0
  adjacent duplicate halves and 0 lag-2 partial repeats** (previously 68
  lag-1 and ~13 % 43 KiB repeats), offline `fields 20→24`, `free_wraps 6→2`,
  `rows=240`.  Phase-mode sender `poll_spin` (`sched_yield`) cut `gap_ms`
  from 55–79 ms to 11–26 ms per 8 chunks; daemon phase ring is now 1 MiB with
  `sched_yield` idle.  Clean VIDEO0 snapshot, `last_rc=0`; unique canvas
  updates ~20.6/s with `goodhold off`/`--pq auto` (median 31.6 ms).  The
  audit's predicted 14.5–15.3 MB/s at `--pq sharp` was not reproduced: `pq
  sharp` ran 6–8 MB/s and `raw_demod` is single-core CPU-bound at ~10 MB/s;
  full-rate smoothness still needs demod optimisation/parallelism or lower
  CPU cost.  G2 was left running the session at 5658 MHz; N3 untouched.


### 2026-12-27 night: CPU boost and V-sync guard

The E3T `userspace` cpufreq target is 800 MHz at boot.  The launcher now saves
that value and sets `scaling_setspeed=1200000` (restored on `--stop`), raising
live demod throughput from ~10 to ~14.5–15 MB/s; combined with the relaxed
early-V-sync guard (225 NTSC / 250 PAL lines) and SHARP NEON batching this
lifted unique canvas updates from ~20.6/s to 38.1/s with `--pq auto` and
~44/s with `--pq sharp`/`rescue`.  Run `sdr/g2_analog_start.sh --skip-bringup
--transport 75 --phase-i8 --freq 5658 --pq auto --deemph off --despiker off
--route video0 --halves 200` for the measured session; `analog.status` now
also reports `vsync`, `free_wraps`, `rejected_vsync`, `lines_last` and
`vsync_gap`.  Residual ~150 ms gaps remain when the CP SEARCH AGC drops the
carrier (`pk<16` for ~30 % of halves); stable gain/AMT or a cached Pigeon AP
capture path is still required for uninterrupted 60 fps.

### 2026-12-27 late night: field-geometry gate and phase-I8 defaults

Per-field logging showed the black-band frames were fields with a dropped
V-sync pulse across a sender chunk gap (rolled 417–494-line spans with
`vsync_gap` 405–466 k samples) or shortened fields (231–233 lines / 210–213
rows), while 86 % of fields are clean 262/263-line, 240-row NTSC fields.
`demod_should_publish()` now rejects fields outside ±6 lines of the standard
and `rows < out_h - 4`, holding the previous frame instead of flashing a
rolled or black-banded field.  The loose live gate cut an 800-frame canvas
capture from 16 anomalies to 1 partial field; the final tighter gate and the
committed sender/launcher defaults still need a live re-test after the G2
battery died at the end of this session.

For phase-I8 the launcher now defaults to `--halves 600 --tx-budget 8`
(override with `--halves`/`--tx-budget`), and `pigeon_iq_tx` sends a 10 ms
wake continuation when a per-call budget is set (`wakecont=<ms>` to override,
`0` to disable).  The live scratch run (`600 wake budget=8 wakecont=10`)
raised `fields` from ~39/s to ~46/s, `published` from ~33/s to ~37/s and cut
`free_wraps` from ~13.5/s to ~8/s without CP resets.  Mailbox polling shows
the residual limit is the X164 3-step SEARCH AGC: three ~150 ms states
(WEAK `pk` 4–8 with no line structure, 31.7 % duty; MID `pk` ~790–1788;
SAT `pk=4095` clipped), bounding clean fields near two-thirds of 60 Hz until
the AGC is locked or the cached AP0 DMA/AMT capture path works.

### Prepared next-live bench suite

`sh sdr/build.sh` also builds the on-device bench tools and checks the host
suite parser. The G2 daemon's bit-exact vertical filter is now on by default
(`ODJI_G2_FAST_BLIT=1`); build with `ODJI_G2_FAST_BLIT=0` only for the scalar
comparison, because active-display cadence falls below 60 fps without it.
`pigeon_bringup.py --keepalive` sets `dji.sdrs_agent_service_startup=1`
before re-enabling `dji.sdrs_agent_service=1`, so the stock agent provides its
watchdog keepalive without re-flashing stock modem images over the volatile
ones at bringup. It does not prevent the later G2 UI `IdleManager` sleep-timeout
reset of P1 (stock re-flash after ~391 s without input); see the keep-awake
section below.

- `sdr/g2_canvas_mon.c` → `g2_canvas_mon` (E3T): reads `sdr-canvas.shm`,
  reports unique canvas fps, gap median/p95/max, mean/dark anomalies and
  top/bottom black-row runs.
- `sdr/pigeon_mb_poll.c` → `pigeon_mb_poll` (Pigeon): polls `mb[8]/mb[10]/
  mb[11]` and classifies the SEARCH AGC cycle into WEAK (`pk<16`), MID and
  SAT (`pk>=3500`).
- `sdr/pigeon_kmod_probe.c` → `pigeon_kmod_probe` (Pigeon): queries
  `/dev/analog_iq` geometry, optionally sets 15.36/30.72 MSPS, enables
  `FOLLOW_SLOTS` and measures slot-read throughput/freshness, plus a
  `/dev/analog_fm` read check.
- `sdr/g2_live_suite.py`: `status`, `gate`, `matrix`, `agc` and optional
  `kmod` subcommands (one explicit `e3t_zv900` transport, receive-only).

The sender accepts `cont` (continuous stream limit; requires a volatile
image built with the updated hook) and logs every 2.5 s while the chunk is
open; `wakecont=<ms>` defaults to 10 ms when a `budget` is set.  The kernel
module route (`sdr/pigeon_kmod/pigeon_analog_dma.ko`, runtime load only, no
flash writes) is the next live check for cached AP0 capture and a fixed-gain
AMT re-test; loading the module and entering AMT remain untested live and
must be done on a fresh volatile bringup because AMT can reset the CP.

### 2026-12-28 live results

- **Fresh-boot CPU online:** the E3T can boot with cpu3 offline (`online=0-2`).
  The launcher now onlines cores 1–3 as well as setting the 1.2 GHz target;
  this raised live phase throughput from ~11.5–12 to ~14.5–15 MB/s.
- **Clean gate:** `goodhold on` (default `goodsnr 22`) + geometry gate +
  `temporal off` gives 0-anomaly canvas captures at ~32–33.5 unique clean
  fields/s (median update gap ~20 ms, p95 ~150–170 ms).  `goodhold off`
  raises publication to ~44–46/s but exposes noisy weak-AGC fields
  (`pq_snr` ~11–15) for ~150 ms every ~450 ms.  The normal scene has a
  4-row dark bottom edge; anomaly checks treat ≥8 black rows as a band.
- **Continuous pacing:** v38 `cont` + timer `wakecont` reset Pigeon after
  2–6 minutes; `wakepace` (one wake per `mb[0]` hook-call tick) stayed up
  >3 min in an interrupted test, and `pigeon_iq_tx` now supports both
  `kmod` and `wakepace`.  Chunk-600/budget-8 stays the default until a longer
  `wakepace` soak passes.
- **Cached AP0 module:** `pigeon_analog_dma.ko` loads/unloads cleanly and
  `/dev/analog_iq` `2×92,160 B` follow reads deliver fresh raw IQ16 slots at
  61.2 MB/s (`dup_hash=0`).  `pigeon_iq_tx kmod` mode streams ~14 MB/s
  phase-I8 and gives a 0-anomaly capture (~30 clean fields/s), limited by
  follow-read polling/conversion CPU; it bypasses the RTA7 hook/CP.
- **AMT fixed gain:** CP-native mode-3 entry and clean exit work, but AMT
  delivers only ~38 % duty (~4 ms per 1.5 ms half), ~0.5 fields/s and a
  frozen canvas with the cached reader; other `DMI[11]`/`DMI[12]`/antenna
  combinations are still untested.  Temporal filtering on remains too costly
  for full-rate live throughput.

Still open: runtime CEVA `X164` frequency-change path without LK reload, a
stable gain/AGC mode without CP resets, live verification of CP
`0xFEEDFACE` frames on `/dev/dmi_msg_remote_cmd`, and the stock
`libOmxMdcSenderSink` liveview injection path ([`findings/mods-and-ui/display-compositor-and-ui.md`](../../findings/mods-and-ui/display-compositor-and-ui.md)).

DJI's [Goggles 2 FAQ](https://www.dji.com/support/product/goggles-2) lists no
stock analog video input. This describes the product's supported functions.
OpenDJI uses [Pigeon](../../sdr/pigeon_sdr_daemon.c) on G2 and
Sparrow2 on N3/G3.

## 2026-12-28 follow-up: next gain-hold route

- **Type-26 DTCM writes are usable for pin tests (`LIVE`):** X164 internal
  DTCM is readable from Pigeon AP0 at `0xF8000000`, and a type-26 write to
  unused `0x7E00` persisted and read back (`0x55667788`) while the CP stayed
  healthy (`0x08500707`).  The active gain descriptor `0xE4E4` reads
  `0x00280028` / `0x000A000A` / `0xFFECFFEC` for SAT / MID / WEAK.
- **State candidates (`LIVE`/offline):** DTCM snapshots across the three states
  show an AGC-like block at `0x3d5c..0x3db2` (power, per-antenna values, applied
  gains, MID-only flag at `0x3daa` bit 0).  The cycle order is
  SAT→WEAK→MID; `0x1764`/`0x88f6`/`0x8cb8` take `SAT=0/WEAK=1/MID=2` and
  `0x88f4` takes `SAT=2/WEAK=0/MID=1`.  Next live test: trace these at 1 ms
  and pin the predecessor value with type-26 to see whether the state machine
  reads the field back; if not, patch the X164 search/AGC timer code (the
  Goggles 3 analogue is the L1C2 mute-lock, not a gain-copy hold).
- **Weak state is carrier loss, not just quantization (offline re-analysis):**
  `wc_weak.bin` has RMS 2.85/peak 8, line-lag correlation 0.16–0.22 and no
  coherent per-chunk carrier, while SAT/MID score 0.913; quantizing SAT/MID to
  peak 3 still scores 0.85–0.92.  Host-side weak-state DSP cannot recover this
  state; remove or hold the weak AGC step instead.
- **Device lost mid-session:** G2 host/Pigeon USB disappeared at ~22:27 and N3
  at ~22:38 (untouched).  Prepared but not yet run live: `/tmp/opencode/x164_dump64`,
  `/tmp/opencode/x164_trace`, `/tmp/opencode/analyze_dt64.py`,
  `/tmp/opencode/analyze_trace.py` (reconnect/power-cycle G2, fresh volatile
  bringup, then full 64 KiB DTCM snapshots and 1 ms trace).
- **Preferred next live route — fixed-gain RF NVRAM (PREPARED, not live-tested
  on `10.00.81.84`):** external G2 project
  [`gilboash/naco-goggles2-mod`](https://github.com/gilboash/naco-goggles2-mod)
  reports that the radio's receive gain is calibrated by the 36 gain ladders in
  `/cali/sdr/nvram/rf_nvram.bin` (loaded each bringup as `modem-rf_nvram`), not
  by the X164 image tables.  A per-unit copy with all rows set to one stock
  gain word (`-50s`: `-50 dB`, and `-70 dB` for rows from `-40 dB` up) keeps the
  RF gain constant while the X164 search/AGC keeps cycling, removing the weak
  and overloaded steps; `/cali` is only read and the stock calibration returns
  on power-cycle/restore.  Clean-room tool
  [`tools/pigeon/pigeon_rf_nvram_gain.py`](../../tools/pigeon/pigeon_rf_nvram_gain.py)
  validates and rewrites a copy; `pigeon_bringup.py --rf-nvram PATH` stages it
  as the volatile partition, and the launcher can pull `/cali` and build it
  automatically:
  ```sh
  bash sdr/g2_analog_start.sh --transport <tid> \
    --vendor-dir <pigeon_fw_dir> --ogs-path <ogs_dir> \
    --freq 5658 --lock-5g8-search --phase-i8 --strips 8 \
    --rf-gain -50 --rf-edge -40 --rf-edge-level -70
  ```
  For this bench, compare `--rf-gain -50 --rf-edge -40 --rf-edge-level -70`
  (`-50s`) against `--rf-gain -44` and
  `--rf-gain -60 --rf-edge -40 --rf-edge-level -80` (`-60s`) depending on
  overload/sensitivity.  After bringup, capture `pigeon_state_cap` in
  SAT/MID/WEAK and run a `goodhold off` gate/canvas check to confirm the three
  states now carry similar levels and the weak-state dropouts are gone.  The
  DTCM pinning helpers and X164 traces above remain the fallback.

### 2026-12-29 live validation: fixed RF NVRAM gain, silent audio, launcher fixes

- **Fixed-gain bringup works live (`LIVE`):** on G2 build 19109, the live
  `/cali` `rf_nvram.bin` was pulled read-only (stock SHA-256 `5731691e…`, CRC
  `0x184b`) and staged as a volatile `-50s` fixed-gain `modem-rf_nvram` copy
  (SHA-256 `e0129f62…`); `/cali` remained unchanged.  With the ESP32-C5 bench
  VTX on R1 5658 MHz and `--phase-i8 --route video0 --pq auto --deemph off
  --despiker off`, the sender held `sh=3` with `pk` ~525–1013 (no weak-state
  collapse or clipping), the daemon stayed `locked=1 color=1 rows=240`,
  `pq_snr_db` 23–24, `mbps` 13.2–14.4, and `goodhold on` + `hold off` gave an
  8 s canvas result of 45.3 fps, median 20 ms, p95 37 ms, max 54.9 ms,
  `gaps100=0`, `anomalies=0` (~50–52 fields/s, ~45 published/s).  Keeping
  `goodhold on` avoids the occasional 210-row field; `goodhold off` raised
  published rate to ~50/s with one `bottom_black=11` anomaly in 8 s.
- **Launcher fixes:** `g2_analog_start.sh` now mutes audio at start
  (`dji.audio_service=0`, `dji_audio` stopped/killed, `tinymix` Smart PA Off
  and all playback/mic volumes 0, mute markers written) and runs E3T's
  `/system/bin/adb kill-server` after bringup before `pigeon_adb` so the
  on-device adb server does not keep Pigeon interface 6 claimed.  The daemon
  now matches `hold`/`goodhold` commands on whole lines so `goodhold on` no
  longer also enables `hold on`.  Verified live: audio stayed silent
  (`dji.audio_service=0`, `dji_audio` stopped, mixer volumes 0) before and
  after the modded `dji_glasses` start; the clean stream above was taken after
  the updated daemon restart.

### 2026-12-29 later: full-rate path and latency

- **`--pq sharp` removes the demod CPU bottleneck (`LIVE`):** with fixed gain,
  `hold off`, `goodhold off` and `--pq sharp` (`pq_snr_db` stays 0, so the
  quality gate must be off), phase-I8 runs at **15.1–16.4 MB/s** and the
  daemon decodes **~59–61 fields/s** (vs ~50–52/s with `--pq auto`).
  `pigeon_iq_tx cont wake budget=8 wakepace` logged full sender rate
  (`halves≈1647/2.5 s`, `gap_ms=0`, `ovr=0`), so remaining lost fields are not
  sender chunk gaps.  The hard geometry gate still drops ~8–12 % of fields on
  periodic ~2.0 ms short fields (`vsync_gap≈225,5xx` samples,
  `rows≈210–211`, roughly 5/s); canvas monitor is ~51–54 fps, median 17–18 ms,
  p95 29–32 ms, max 40–49 ms, 0 anomalies.  These short fields are consistent
  with an X164/RXDFE schedule pause (MGAP/search) or hook pacing; `hold on`
  did not make them pass the geometry gate.  `cont/wakepace` re-enumerated
  Pigeon twice after several minutes; use chunk-600 `wake budget=8` for long
  sessions.
- **Current software latency (`LIVE` + offline model):** `mod_g2_video0` logs
  field-ready→VIDEO0-push `age_us` averaging **13.9–14.7 ms** (last 6.5–17 ms,
  max 47–54 ms), `scale_us` 4.1–6.2 ms, `push_us` 72–122 µs; canvas update
  interval median 17–18 ms, p95 29–32 ms, max 40–49 ms.  This excludes panel
  scanout and RF/VTX/camera; `g2_latency_sim.py --panel-period-us 16685`
  models full-frame mean 28.5 ms / p95 36.6 ms / worst 39.5 ms (strips-8:
  18.4 / 27.6 / 31.1 ms).  Optical glass-to-glass is still unmeasured.

### 2026-12-29 follow-up: latency fix, bounded gap repair and next tests

- **Legacy VIDEO0 queue fix (`LIVE`):** full-frame mode now allows two
  queued buffers (`g2v_queued_count() >= 2`) instead of waiting for zero.
  The live `g2-video0.log` moved from avg 13.9–14.7 ms / max 47–54 ms to
  **avg 7.4–8.9 ms / max 15–23 ms** (`pushed=1800`, `pop=1798`,
  `last_rc=0`), with the modded display active and audio muted.
- **Cadence discriminator (`LIVE`):** 20 s traces at `chunk-600 wake
  budget=8` and `budget=6` both showed a budget-independent ~164 ms drop
  cadence, plus separate ~1.5 ms half-drop gaps (`vsync_gap≈233,187`).
  This supports a time-based source pause but does not identify MGAP.
- **Host-side gap repair (`LIVE + HOST`):** `fm_cvbs_demod.c` detects the
  H-edge phase jump for 2.000 ms (30,720-sample) and 1.500 ms
  (23,040-sample) deletions, drops the cut line, shifts the suffix rows,
  closes/reopens a field crossed by a deleted V-sync, and fills bounded
  holes (≤40 rows) from same-parity history. A learned clean-field deficit
  handles late boundary jumps; multiple jumps fail closed.
  `analog.cmd gaprepair off|on` rolls back. Offline TEST25 passed and
  524-position sweeps passed 522/524 (2 ms) and 521/524 (1.5 ms). Live
  publication improved from 51–54 fps to 537→563→599 frames/10 s (max
  59.93 fps, 5 drops); with modded display active, the last deployed build
  measured 580/9.998 s (58.0 fps, 13 drops, `short_missed=4`,
  `gap_ambiguous=1`). The final local build `0ac73480…` with late V-sync
  deficit repair was not deployed because G2 left USB.
- **Next battery window:** deploy `0ac73480…` and verify ≥59.5 published fps
  with `g2_canvas_mon` and active display; then implement/test rolling-strip
  unchanged-band precheck, `prep_buf` catch-up and per-row timestamps with
  `--strips 8` + pacing; optimize `--pq auto` only after cadence/latency are
  stable. Keep `chunk-600 wake budget=8`, `gaprepair on` (rollback `off`),
  `goodhold off`, `hold off`, and audio muted.

### 2026-12-29 review: repair hardening, placement check and live test order

Host review of `f151bb9` on a machine without the G2: synthetic FM-CVBS
replay through the demodulator (`REPLAY`) and code reading (`STATIC`).
Nothing in this section has run on hardware.  Method, tables and limits are
in the [gap-repair and latency review](../../findings/sdr/g2-analog-gap-repair-review.md).

**What changed and why**

- On an interlaced source `f151bb9` published fields with rows at the wrong
  height: 5.1 % of the positions a 2.0 ms deletion can take and 4.6 % for
  1.5 ms (`REPLAY`).  A deletion that starts 3 to 9.5 lines after a field
  start puts the whole field 31 or 32 lines off (23 or 24 for 1.5 ms); in a
  four-minute replay of the live pattern that happened 17 times.  The canvas
  monitor's `anomalies` (mean luma, dark share, black bands) does not count
  such a field, so `anomalies=0` at 59.93 fps did not show whether the
  picture stayed in place.
- The repair now accepts a deletion only when two consecutive H edges agree
  and, at the field end, the field interval is short by the same amount.  A
  deletion it cannot place is left short and not published.  Same sweep on
  this branch: 2100/2100 positions keep every field in place for 2.0 ms,
  2094/2100 for 1.5 ms (six positions lose two fields), none displaced.
  The four-minute replay shows 14,397 of 14,403 fields, none out of place
  (`f151bb9`: 14,328, with 21 displaced and 286 one row off).
- With the repair on, a field in which no deletion was placed is published
  only if its line count is within one line of the clean count for its
  parity.  This holds the 266-line field, four rows off, that the pre-repair
  path publishes after some deletions close to n + 1/2 lines
  (`gap_len_held`).
- `gaprepair off` is the sync path of `e2b380b`, bit for bit (`REPLAY` hash
  comparison).  The repair is off by default in the demodulator that the
  G3/N3 daemons share; `pigeon_sdr_daemon` turns it on.  It applies to NTSC
  only.
- `--pq sharp` passes the quality gate.  Before, `--pq sharp` with the
  default `goodhold on` published nothing in the full-frame path
  (`pq_snr_db` stays 0 in that mode).
- `sdr/build.sh` exits non-zero on `f151bb9` in the review environment
  (gcc 13.3: `test_fm_cvbs --n3-sync`, line 1196) before it builds the G2
  binaries.  CI runs the same test, but the branch had no pull request and
  therefore no CI run.  The test passes on this branch with the repair
  default off and on.

**The repair depends on the camera's line rate.**  A deletion is a fixed
number of samples and the phase windows are fractions of a line.  At the
976.10 samples per line measured for the ESP32-C5 bench source the 2.0 ms
window has 14 samples of room; at +550 ppm line rate it has none, and for a
60.00 Hz camera (+1000 ppm) a 2.0 ms deletion is exactly 31.5 lines.  The
daemon measures the line length from the field interval and stands down to
the pre-repair path when either window has less than 4 samples of room
(`gap_noroom=1`).  In `REPLAY` the repair stayed engaged from -1200 to
+425 ppm.

**`analog.status` keys**

| Key | Meaning |
|---|---|
| `gap_repair`, `gap_suspend`, `gap_noroom` | Switch; fields left of a self-imposed 600-field suspension; `1` when the line length leaves a window too little room |
| `line_avg`, `line_field` | Mean line length x100 from H intervals and from the clean field interval (the second is the one used) |
| `gap_room_2ms`, `gap_room_1p5ms` | Samples of room around a nominal deletion; below 4 the repair stands down |
| `gap_dev_2ms`, `gap_dev_1p5ms` | Short field intervals within 100 samples of 30,720 / 23,040, as `count,mean,min,max` of the deviation.  Recorded with the repair off as well: this is the measured deletion size |
| `gap_deficit`, `gap_deficit_last` | Short field intervals by size (about 1.5 ms, 2.0 ms, 3.0 ms, other); the last deficit in samples |
| `gap_stat` | `cand,confirmed,cross,late,rephase,ambiguous,early,refuted,unverified,fuse` |
| `gap_len_held` | Fields not published because their line count was two or more lines off |
| `lines_hist` | Field line counts relative to 262: `<-62, -62..-13, -12..-2, -1, 0, +1, +2, >=+3` |
| `field_lines` | Learned clean line count per field parity |
| `ring_ms_max` | Most stream queued ahead of the demodulator since the last status write, in ms |

The sender log line carries `bk=`: the most 1.5 ms halves waiting in the
hook ring in that log window.  The mod's legacy log line carries `gate_us`,
`vper`, `since_vs`, `est_latch_us` and `skip`
([`mod_g2_video0`](../../mods/mods/g2-video0/README.md#runtime-flags-datalocaltmpodji)).

**Canvas monitor.**  `g2_canvas_mon` now compares each published frame with
a running reference and reports blocks of rows that match better at another
vertical offset (`DISP` lines, `disp_frames`, `disp_rows_max` in field rows)
or changed without such a match (`CORRUPT`, `corrupt_frames`).  It needs a
static scene with horizontal detail in at least 6 of its 15 row blocks
(`disp_valid_min`); colour bars have none, and a moving scene restarts the
reference (`disp_reprime`).  `g2_live_suite.py gate` fails on `anomalies` or
`disp_frames`, and prints `placement NOT checked` when the scene did not
allow the check.

**Live test order** (receive-only; no step writes firmware, partitions,
`/system` or `/vendor`):

1. *Build.*  `sh sdr/build.sh` must exit 0, including the deletion sweep,
   the 10 s deletion stream and the canvas placement test.
2. *Baseline, repair off.*  Start the session as on 2026-12-29 with
   `--pq sharp`, then
   `python3 sdr/g2_live_suite.py --transport <tid> --freq 5658 --pq sharp --goodhold off --gaprepair off gate --restart-daemon --sec 20 --leave`
   and keep the `repair:` line it prints (the same keys are in
   `analog.status`): `line_field`, `gap_room_2ms`, `gap_room_1p5ms`,
   `gap_dev_2ms`, `gap_dev_1p5ms`, `gap_deficit`, `lines_hist`,
   `ring_ms_max`, and the sender's `bk_max`.  Go on only if both
   rooms are 6 or more and the mean of each `gap_dev_*` is closer to zero
   than its room minus 4 (for the bench source: within 10 samples for
   2.0 ms and 32 for 1.5 ms).  Otherwise the deletions do not fit the model:
   stay with the repair off and keep the numbers.
3. *Repair on, static detailed scene.*  The same command without
   `--gaprepair off`.  Pass: `GATE: PASS` without the `placement NOT
   checked` note, at least 59.5 canvas fps, `gap_suspend=0`, `gap_noroom=0`,
   and no growth of `gap_len_held` or of the `unverified` and `fuse` fields
   of `gap_stat`.  A `DISP` line is a field drawn at the wrong height: keep
   the line, `gap_stat` and `gap_deficit_last`, and roll back with
   `echo 'gaprepair off' > /data/local/tmp/odji/analog.cmd`.
4. *Ten minutes.*  `g2_canvas_mon 600000` with the modded display active,
   and the `g2-video0.log` lines.  `skip` counts canvas fields that never
   reached the panel: those the daemon withheld, plus about one per one to
   three minutes that the mod has to drop even when every field is
   published, because the panel period (16.685 ms) is longer than the field
   period (16.681 ms for the bench source) and a page-flipped plane cannot
   follow the slip.
5. *Latency.*  `age_us` ends at the push.  Record `est_latch_us`, `gate_us`
   and `since_vs` with it, plus `bk=` and `ring_ms_max` for queued stream.
   For an optical figure, switch a LED in front of the camera, film LED and
   eyepiece together at 240 fps or more and count frames over at least 30
   switches; note the LED's height in the picture, because the delay differs
   between the top and bottom rows.  With the bench generator, a photodiode
   on the eyepiece against the generator's own pattern switch measures the
   receive-and-display part alone.

Rollback for any step: `gaprepair off`, or the binaries of `f151bb9`.

### 2026-12-31 live: DMI_10_TX priority fix and 600 s full-frame soak

Volatile image builder: `pigeon_patch_analog.py --freq 5658
--lock-5g8-search --freeze-agc --hook-bin sdr/pigeon_rta7_hook.bin` from the
`10.00.81.84` stock dump (`pigeon_wm169`). The live bench unit reports
`ro.dji.build.version=10.00.81.98` (Android incremental 39158), so it ran the
`10.00.81.84` volatile image and stock restore returned its `10.00.81.98`
stock; a patcher layout for the `10.00.81.98` stock containers is still
pending (the 0x586ac hook bytes differ; only AGC candidates were located).
The builder now lowers the `DMI_10_TX` task priority at RTOS VA `0x102602ec`
from 24 to 30 (`0x00180004` → `0x001E0004`) and keeps stock HLC priority 27.
The earlier HLC priority patch (27 → 23) did not stop a CP `p_out_sig`
assertion: the busy-polling stream hook runs inside `DMI_10_TX`, and at
priority 24 it starved equal/lower CP channel tasks (25–29) until the shared
message pool was exhausted after ~70–100 s. Pool 1 total free space was
unchanged by a 10 s stream after stop (2,047,320 B vs 2,047,464 B), and was
2,047,376 B after a 600 s run, confirming queue starvation rather than a
permanent leak. The builder also zero-fills the 4 KiB hook window and rejects
hook binaries larger than `0x1000` bytes; the built image matches
`f00d02db0fa51455662a44c3a4e50a5b96ade3a083e68fdd3d5a2bc619e6cab7`.

Live results with the fixed-gain (-60s) R1 5658 MHz bench, `--ntsc --phase-i8
--pq sharp --deemph off --despiker off`, `fast_blit=1`, active modded
`dji_glasses`/VIDEO0 and audio muted:

- **90 s strict gate: PASS** — canvas 59.96 fps (`fps_fid`), published
  59.96/s, VIDEO0 59.902/s over 90.1 s, `anomalies=0`, `disp_frames=0`,
  `disp_valid_min=15`, `gap_len_held=0`, `gap_unavailable=0`,
  `gap_stat="40,20,2,0,0,0,0,0,0,0"` (unverified=0, fuse=0), sender
  15,355 kB/s, `wake_err=0`.
- **600 s strict gate: PASS** — 35,893 canvas frames, field-ID rate
  59.92 fps, published 59.93/s, VIDEO0 59.825/s over 596.7 s,
  `anomalies=0`, `corrupt_frames=0`, `disp_frames=0`, `disp_valid_min=15`,
  `gap_len_held=0`, `gap_unavailable=0`, `gap_stat="247,121,13,3,0,0,2,0,0,0"`
  (unverified=0, fuse=0), sender avg 15,353 kB/s, `gap_ms=0`, `dup=0`,
  `wake_err=0` (one transient 103-half window overrun, all others 0).
  Pigeon stayed up 779 s with no CP/AP crash assertion; pool 1 free after the
  run matched baseline.
- **Full-frame recheck after strip test: PASS** — 60 s gate, canvas 59.89 fps,
  published 59.952/s, VIDEO0 59.862/s, `anomalies=0`, `disp_frames=0`,
  `gap_len_held=0`, `gap_unavailable=0`, sender `ovr_sum=0`.
- **Rolling strips-8 live test (negative under observer):** with
  `--strips 8` and `g2-video0-pace=2500`, the mod pushed at ~100 Hz with all
  180 even-row pairs dirty per push; sender overruns rose to 1272, fields
  fell to 54.5/s, `gap_len_held=4`, `gap_stat.unverified=8`, and the
  full-frame monitor saw only 103 complete snapshots in 20 s because the
  legacy seqlock is held for the field. Reverted to full-frame mode.
- **Latency boundary:** live `age_us` (canvas-ready to push) averages ~8.5 ms
  (max 19–27 ms). The offline model gives full-frame worst 32.85 ms and
  strips-8 worst 24.49 ms at the measured 9.992 ms panel, but optical
  glass-to-glass below 25 ms remains unmeasured without a synchronized
  high-speed camera or photodiode.

- **10.00.81.98 stock containers (follow-up):** the live unit's active
  `pigeon/cp.img` is the newer `za530` layout (unsupported by the 81.84
  patcher), but the unit also ships `/vendor/modem_firmware/pigeon_wm169/cp.img`
  whose decrypted chunks match the validated 81.84 `pigeon_wm169` image.
  Pull that container and pass it with `--cp-img`: `pigeon_patch_analog.py
  --vendor-dir <dir-with-81.98-normal-info> --cp-img <pigeon_wm169-cp.img>
  ...` (or `g2_analog_start.sh --cp-img ...`). A live build from the unit's
  own 81.98 `normal.img`/`info.img` plus `pigeon_wm169/cp.img` booted and a
  60 s strict gate retry passed (canvas 59.90 fps, published 59.869/s,
  VIDEO0 59.948/s, `gap_len_held=0`, `gap_unavailable=0`, unverified/fuse=0,
  sender `ovr_sum=0`; first attempt had one held field, clean otherwise).
- **Rolling strips follow-up:** the mod now skips unchanged strip bands
  before copying and uses a bit-exact wide NEON row-range scaler, but
  strips-8 still fails live (even without the canvas monitor): 57.3 fields/s,
  sender overruns 1780, `gap_len_held=10`, unverified=9, because the
  3-buffer rotation rescales the full 1080p NV12 frame at ~100 Hz
  (`dirty_pairs=180`, ~4.6 ms/push). An opt-in `g2-video0-inplace` pipeline
  now keeps one persistent VIDEO0 buffer, merges strip bands directly into
  the shadow canvas and writes only changed bands (live logs show
  `dirty_pairs` 0/23, `scale_us` ~0.4 ms), but strip mode still lands around
  58.5–59.2 fields/s with sender overruns and `gap_len_held/unverified`
  growth; the daemon strip publisher and a strip-aware placement gate remain
  to be fixed. Full-frame remains the passing mode; the inplace flag is off
  by default and a rebuilt 60 s strict gate passed with `ovr_sum=0`.

`pigeon_bringup.py --keepalive` sets `dji.sdrs_agent_service_startup=1` to
prevent an immediate stock re-flash at bringup; it did not survive a CP crash
(observed on the earlier HLC-priority crashes), so keep the fixed image and
avoid reboot. Details and raw log references are in the
[G2 Pigeon analog RX and display bench](../../findings/sdr/g2-pigeon-analog-rx-and-display.md#2026-12-31-live-dmi_10_tx-priority-fix-90-s-strict-gate-and-600-s-soak).

### 2027-01-01 live: strips-8 strict gate PASS

The strip publisher and live gate now support the rolling-strip path as well
as legacy full-frame:

- **Daemon (`--strips 8`):** rolling bands are converted by the pixel-worker
  row hook rather than the real-time demod thread; the worker has a four-slot
  futex-backed batch queue and the idle USB reaper sleeps 100 µs instead of
  spinning. Band readiness requires the worker's row-completion IDs, and the
  demod publication hook no longer calls `fm_cvbs_flush_fb`. The old strip
  path could starve the phase ring and drive sender overruns; the worker
  offload keeps the demod thread below saturation.
- **Sender (`pigeon_iq_tx`):** wake credits are no longer fed while the USB
  writer ring is full (that grew the RTA7 ring past 100 halves and dropped
  samples); ACK draining runs every four halves and logs `wake_ms`/`to`.
- **Mod (`mod_g2_video0`):** strip descriptors are applied in
  `(field_id, revision)` order and a new field is deferred if a band read was
  torn; strip logs include `mono_ms`, `epoch`, `fields_done`,
  `fields_incomplete` and failure counts. `g2-video0-inplace` stays opt-in,
  full-frame remains the default.
- **Monitor/gate:** `g2_canvas_mon` now maps the extended shm and assembles
  per-band seqlocks into a shadow canvas, emitting `mode=1` and `strip_*`
  counters. `g2_live_suite.py gate --strict` validates strip VIDEO0 logs
  (`fields_done`, field progression, 100-commit log window integrity) and has
  `--warmup` (use 8 s after starting the sender).
- **Live 60 s strict gate: PASS** on the 81.98 unit with the `pigeon_wm169`
  DMI-30 volatile image, `--phase-i8 --strips 8 --freq 5658 --pq sharp
  --deemph off --despiker off`, route `video0` and `g2-video0-inplace`:
  canvas 59.99 fps (3600 complete fields), published 59.886/s, VIDEO0 strips
  59.877 fields/s over 60,775 ms, `anomalies=0`, `disp_frames=0`,
  `corrupt_frames=0`, `disp_valid_min=15`, `strip_missing=0`,
  `strip_incomplete=0`, `strip_repairs=36`; status `gap_len_held=3→3`,
  `gap_stat.unverified=0→0`, `fuse=0→0`, `gap_unavailable=0`, sender
  `ovr_sum=0`. The initial `3`s were startup/sender-restart remnants present
  after warmup and did not grow during the measured window. Evidence:
  `/tmp/opencode/strip_strict60_b.json`. A second consecutive 60 s strict gate
  on the final sender build also passed: canvas 60.02 fps, published
  59.951/s, VIDEO0 strips 60.040 fields/s over 60,543 ms, zero
  anomalies/displacement, `strip_missing=0`, `strip_incomplete=0`,
  `unverified=2→2`, `held=16→16`, `unavailable=1→1` (cumulative baselines
  from earlier sender-restart tests, unchanged during the window), sender
  `ovr_sum=0` (`/tmp/opencode/strip_strict60_c.json`).
- **Remaining limitation:** a 30 s sample kept 59.97 fields/s with no
  overruns, but `ring_ms_max` spiked to ~68 ms in some seconds (typically
  9–13 ms) while sender `bk` alternated ~8/70–84 halves. The 5 s alternation
  was traced to Pigeon's single-core `console_hb` service and fixed in the
  launcher/live suite (see below); residual non-5 s ring outliers remain
  occasionally. Optical
  glass-to-glass sub-25 ms is still unmeasured (no synchronized high-speed
  camera/photodiode). The strips-8 offline model remains mean 15.09 / p95
  21.83 / worst 24.49 ms and is not optical proof. Active `za530` CP container
  layout is now supported offline (see below); live validation remains
  pending.

### 2027-01-01: za530 CP container support and Pigeon `console_hb`

`pigeon_patch_analog.py` auto-detects the `wm169` (10.00.81.84) and `za530`
(10.00.81.98/39158) layouts for both `cp_RTOS.bin` and `cp_X164.bin`,
rejects mixed layouts, guards stock bytes, and relocates the default wm169
hook binary to the za530 `0x10244a7c` cave. Static Ghidra/objdump offsets and
synthetic tests are in `findings/sdr/g2-za530-cp-layout.md` and
`findings/sdr/g2-za530-x164.md`.

**Live validation of the active za530 container (2027-01-01):** the unit's own
`/tmp/opencode/g2_vendor_39158/cp.img` (SHA-256 `d5aea357…`) was patched with
`--freq 5658 --lock-5g8-search --freeze-agc` (`cp_analog_plain.img` SHA-256
`1caa2b3c…`, 6,318,496 B), loaded via volatile LK and locked on 5658 MHz.
The 60 s strips-8 strict gate passed (`/tmp/opencode/strip_strict60_za530_3.json`):
canvas 59.94 fps (3597 complete fields), VIDEO0 strips 59.939 fields/s over
60,745 ms, `anomalies=0`, `disp_frames=0`, `corrupt_frames=0`,
`disp_valid_min=15`, `strip_missing=0`, `strip_incomplete=0`,
`strip_retries=0`, `strip_repairs=31`, status fields/published 59.93/s,
`free_wraps=0`, `rejected_vsync=0`, `gap_unavailable=0`, unverified/fuse
unchanged, sender `ovr_sum=0`, `bk_max=38`, `to=0`, `ring_ms_max=12.6 ms`.
Two rare strip-boundary races were fixed during the run: `mod_g2_video0`
now retries a torn band read before scaling/pushing, and `g2_canvas_mon`
defers closing a field while an old-field band read is torn. A first volatile
bringup attempt hit a transient USB/agent stock re-flash (also reproduced
with unpatched stock `za530`); the retry stayed online. A 30 s follow-up
sample still saw one sender window with `ovr=101`, `bk=105`,
`usb_wait_ms=185` despite `console_hb` being absent, indicating a rare
host/E3T USB backpressure stall remains; optical G2G latency remains
unmeasured.

Pigeon Linux is single-core (the live 39158 `normal.img` DTB has only
`cpu@0`). Stock `init.rc` starts `console_hb`, whose script wakes every 5 s,
forks about 13 `toybox`/`busybox` processes and writes two lines to
`/dev/console`. On the single core that pauses `pigeon_iq_tx` for roughly
70–80 ms every 5.07 s, so the CP hook keeps filling the RTA7 ring to 70–84
halves while the sender is descheduled; the catch-up burst then fills the
host 1 MiB phase ring (`ring_ms_max` ≈ 68 ms). The launcher and live suite
now run `setprop ctl.stop console_hb; busybox pkill -f '[c]onsole_hb.sh'`
on Pigeon before starting the sender (volatile runtime state only; the
bracket pattern avoids the remote shell matching itself). No hook or firmware
change is required. Static CP DMI/ACK analysis and host tests are in the
[CP hook latency finding](../../findings/sdr/g2-cp-hook-latency.md).

Live A/B on a fresh wm169 DMI-30 strips-8/in-place bringup confirmed it: the
60 s strict gate passed (`/tmp/opencode/strip_strict60_consolehb2.json`) with
canvas 59.93 fps, published 59.951/s, VIDEO0 strips 59.944 fields/s over
60,974 ms, zero anomalies/displacement, `strip_missing=0`,
`strip_incomplete=0`, sender `bk_max=39` (vs 80–87 before), `ovr_sum=0`,
`to=0`, and the last 20 sender windows mostly `bk=7–8`. A 20 s sample after
the gate held `ring_ms_max` 9–14 ms in 18/20 seconds, with one 26.9 ms and
one 66.1 ms outlier; the regular ~5.07 s alternation is gone, but occasional
non-`console_hb` outliers remain. One first gate attempt failed only on a
live ambiguous field (`strip_incomplete=1`, `gap_stat.ambiguous` +1) with no
sender overrun or CPU backlog.

### 2027-01-01: continuous spin sender, E3T core isolation and 600 s soak

The earlier chunk-600 sender rearmed its CP stream every 600 halves (~900 ms
windows); a rearm gap near V-sync shortened a field interval below the 225-line
early-V-sync guard, rejected the real V-sync (VSREJ) and published a ~478-line
field with black VBI rows. The tested live path is now the continuous sender:

- **Pigeon sender:** `pigeon_iq_tx` runs `cont wake budget=8 wakecredit
  credits=8` with main nice `-10` and USB writer nice `-15` (new `nice=`/
  `wnice=` flags). `idlenap` is gone because Pigeon `nanosleep` granularity is
  ~10 ms and produced bursty USB; `wake credit` keeps the RTA7 queue bounded
  without a sleep. Credit return comes from the hook wake-entry counter
  (`mb[28]`) and parsed ACK bytes across split reads (stateful parser), with a
  bounded one-credit-per-second reclaim only while non-wake hook calls advance;
  a dropped ACK can no longer strand the credit pipeline and collapse the run
  to stock-only wake traffic. At sender start it quiesces the stale CP hook
  stream for 250 ms before resetting counters, removing the bogus first-window
  `ovr`/`bk` artifact.
- **Pigeon runtime isolation:** Pigeon is single-core. Stock `console_hb` and
  the DJI background services (`dji_sys`, `dji_monitor`, `dji_wlm_slave`,
  `dji_sec`, `dji_amt`, `sdrs_log`) preempt the spin sender after ~100 s uptime
  and caused sustained hook zero-wait (`zw`) and lost-half bursts during the
  first 600 s attempt. Both `sdr/g2_analog_start.sh` and
  `sdr/g2_live_suite.py` now stop them at sender start via volatile
  `setprop ctl.stop` (plus `busybox pkill -f '[c]onsole_hb.sh'`); `--restore`
  or any Pigeon stock reboot returns them via init. Nothing is written to
  flash.
- **E3T scheduling:** the daemon pins its main USB reaper to CPU0 (SCHED_FIFO
  40), the demod thread to CPU2 (nice -20, SCHED_FIFO 60), and the NEON pixel
  worker to CPU1 (nice -15, SCHED_FIFO 55). The Tinkerglass G2 display app
  runs on CPU3 SCHED_FIFO 50 (nice -10 fallback); its worker logs through a
  lock-free 512-slot ring drained by a low-priority logger thread
  (`g2v_log_thread`, nice 19), eliminating worker filesystem stalls on
  `/data`. Observers run on CPU3 below the display worker:
  `g2_canvas_mon` uses SCHED_FIFO 45 with nice -20 fallback (a CPU0 poller
  was once starved past a 16.7 ms strip field and falsely marked a complete
  field incomplete); the status sampler stays low priority on CPU0. E3T stays
  at 1.2 GHz and `sched_rt_runtime_us` remains at its default `950000`. The
  OpenDJI daemon now carries the same CPU pin/nice/RT settings, a separate
  status thread, 32-deep phase URBs and a 2 MiB phase ring.
- **CP SysMonitor fix:** at hook priority 30, `DMI_10_TX` is preemptible by
  every normal CP task. Instrumented Sys_monitor counters during a live
  streaming soak showed a steady flood of `0x100` (~16/s) and `0x103` (~97/s)
  monitor messages; the costly handlers preempt the hook in episodic
  20-150 s bursts, producing `zw` jumps (about 60 per 2.5 s window), a ~6%
  `total_wait` dip and occasional dropped 1.5 ms halves. Raising the hook to
  priority 28 removed `zw` for ~320 s but starved Sys_monitor and then stopped
  CP responses (Pigeon Linux stayed up); raising Sys_monitor to 27 brought the
  bursts back. `pigeon_patch_analog.py` now redirects only the `0x100` and
  `0x103` Sys_monitor dispatch branches to its existing message-cleanup/free
  path (messages are still freed; other Sys_monitor messages keep their
  handlers), with guarded stock instruction words for both wm169 and za530.
  The wm169 offsets/words were guard-validated offline against the stock
  `pigeon_wm169` container (image build succeeded); the 600 s run was live on
  the active za530 unit. The final image also raises the wake-path tasks
  `DMI_10_RX` and `HLC` to priority 21 (guarded stock words, both layouts);
  the rationale is keeping short wake-frame delivery above normal CP tasks,
  but its isolated benefit is a hypothesis because the stock-priority soak
  also had a wake episode.
- **Strict gate (LIVE PASS, 60 s, `/tmp/opencode/tg_final_strict60_c.json`):**
  canvas `59.94 fps` (3597 complete fields, `fid_span=3596`, `gaps100=0`),
  published `59.96/s`, VIDEO0 strips `59.941 fields/s` over 61,794 ms,
  `anomalies=0`, `disp_frames=0`, `disp_rows_max=0`, `corrupt_frames=0`,
  `disp_valid_min=15`, `strip_missing=0`, `strip_incomplete=0`,
  `strip_retries=0`, `strip_repairs=4`, `fields_incomplete` unchanged,
  `gap_len_held=0`, `gap_unavailable=0`, `gap_stat` unverified `0->0` and
  fuse `0->0` (4 confirmed deletions repaired normally), sender `ovr_sum=0`,
  `bk_max=12`, `zw_sum=36`, `gap_ms=0`, `wake_err=0`; in-place strip logs gave
  `age_us` average 571 us, max 1423 us, scale ~319 us and push ~1 us.
- **600 s strict gate / soak (LIVE PASS, `/tmp/opencode/tg_soak600_skip100_103.json`):**
  canvas `59.94 fps` (`35968` frames, `fid_span=35967`, `gaps100=0`),
  published `59.95/s`, VIDEO0 strips `59.947 fields/s` over `601,753 ms`,
  `anomalies=0`, `disp_frames=0`, `disp_rows_max=0`, `corrupt_frames=0`,
  `disp_valid_min=15`, `strip_missing=0`, `strip_incomplete=0`,
  `strip_retries=0`, `strip_repairs=0`; status fields/published `59.95/s`,
  `good_dropped=0`, `free_wraps=0`, `rejected_vsync=0`, `gap_len_held=1->1`,
  `gap_unavailable=0`, `gap_suspend=0`, `gap_noroom=0`, `gap_stat`
  `1,0,0,0,0,0,1,0,0,0` (confirmed/cand unchanged; unverified `0->0`, fuse
  `0->0`); sender 244 windows, avg `15,362 kB/s`, `ovr_sum=0`, `bk_max=16`,
  `zw_sum=0`, `gap_ms=0`, `wake_err=0`, `ht=208`; in-place strip logs
  `fields_incomplete=0`, `fail=0`, `age_us` avg ~547-628 us, max 1355 us.
  The 600-sample status sampler saw ring `min/max/avg` `3.0/16.8/3.20 ms`
  (spikes >12 ms in 4 samples, no frame loss); Pigeon stayed up with no CP
  reset. Earlier priority-30 runs without the Sys_monitor patch failed the
  same 600 s gate (`disp_frames=9`, `strip_incomplete=27`,
  `gap_stat.unverified=1->3`) and priority-28 runs stopped CP after ~320 s,
  isolating the fix.
- **Tinkerglass packaging:** the G2 display path is integrated in the
  Tinkerglass `analog` mod as `analog_g2` + `analog_g2_daemon` (zv900 platform,
  strips-8 in-place, CPU isolation, daemon auto-start/retry when Pigeon
  appears). Its host companion `tools/g2_host.py` calls OpenDJI's
  `sdr/g2_analog_start.sh --pigeon-only` to load volatile Pigeon images and
  start the sender, writes `freq_mhz`/`standard` to
  `/data/tinkerglass/data/analog/analog.conf`, and restores stock Pigeon on
  `stop`. Live bench validation confirmed that `stop` returns stock Pigeon
  while leaving the Tinkerglass runtime untouched, and that `start
  --pigeon-only` reloads the volatile images and starts the sender with the
  display app already open. The Pigeon sender stays in OpenDJI host tooling
  because its `/dev/usb-ffs` string is rejected in G2 mod artifacts.
  Tinkerglass main runtime support for build `10.00.81.98` (`01.15.0000`,
  same SELinux word `0x12c85b4`, data-only layout) is included in the
  companion branch.
- **Residual limits:** optical glass-to-glass latency and visible panel tearing
  remain unmeasured (no synchronized camera/photodiode); the in-place strip
  writer defers rows overlapping the estimated panel scanline with a 128-row
  margin and relies on the panel V-sync callback. Tuning still requires a
  companion bringup/reload at the requested frequency. The strips-8 offline
  model remains mean 15.09 / p95 21.83 / worst 24.49 ms and is not optical
  proof.

### 2027-01-01 final clean: wake-credit recovery, monitor placement and 1200 s strict soak

The final clean image was rebuilt from the source hook (3746 B, SHA-256
`fa67f44c1900bdf3e12232883822d74a3cf5b370153aead15972570db24eaec4`) with no
diagnostic probe or nonce code: za530 `cp_analog_plain.img` 6,318,496 B,
SHA-256 `3d814057fcd80287c7cda1f4219593a335c691527d1b75fa331691432dc6a3d2`.
The sender now returns wake credits from the hook wake-entry counter
(`mb[28]`) plus parsed ACK bytes across split reads, with a bounded
one-credit-per-second reclaim safety net; startup quiesces 250 ms. The
Tinkerglass `analog_g2` worker moved to CPU3 SCHED_FIFO 50 with a lock-free
512-slot log ring and low-priority logger thread; `g2_canvas_mon` moved to
CPU3 SCHED_FIFO 45 (nice -20 fallback).

- **Final clean 60 s strict smoke (LIVE PASS, `/tmp/opencode/tg_final_clean_smoke60.json`):**
  canvas 59.94 fps (3597 frames, `fid_span=3596`, `gaps100=0`), published
  59.945/s, VIDEO0 strips 59.946 fields/s over 61,722 ms, `anomalies=0`,
  `disp_frames=0`, `corrupt_frames=0`, `disp_valid_min=15`,
  `strip_missing=0`, `strip_incomplete=0`, `strip_retries=0`,
  `strip_repairs=0`, `gap_len_held=0`, `gap_unavailable=0`, `gap_stat` all
  zeros, sender `halves=1667`/window, `ovr_sum=0`, `zw_sum=0`, `wp=8`,
  `wrs=0`, `gap_ms=0`, `wake_err=0`.
- **Final clean 1200 s strict gate/soak (LIVE PASS, `/tmp/opencode/tg_final_clean_soak1200.json`):**
  canvas `59.94 fps` (`71935` frames, `fid_span=71934`, `span_ms=1199980`,
  `gaps100=0`, `anomalies=0`, `disp_frames=0`, `disp_rows_max=0`,
  `corrupt_frames=0`, `disp_judged=71903`, `disp_valid_min=15`,
  `disp_reprime=0`, `strip_events=569814`, `strip_reads=575488`,
  `strip_missing=0`, `strip_incomplete=0`, `strip_retries=0`,
  `strip_repairs=0`), published `59.946/s`, VIDEO0 strips
  `59.947 fields/s` over 1,200,664 ms (5996 strip log rows); status
  `fields_per_s=59.95`, `published_per_s=59.95`, `good_dropped=0`,
  `free_wraps=0`, `rejected_vsync=0`, `gap_len_held=0`, `gap_unavailable=0`,
  `gap_suspend=0`, `gap_noroom=0`, `gap_stat` `0,0,0,0,0,0,1,0,0,0` unchanged
  (early=1; unverified/fuse `0->0`), `gap_repair=1`, `gap_deficit`
  `0,0,0,1` unchanged; sender 484 windows, avg `15,362 kB/s`, `ovr_sum=0`,
  `dup_last=0`, `bk_max=20`, `zw_sum=0`, `gap_ms_sum=0`, `wake_err_last=0`,
  final window `halves=1667`, `wp=8`, `wrs=0`, `wc=57097`, `sc=43759`,
  `zfw=0`, `zfs=0`, `to=0`; parallel status sampler (1239 samples, 1197 in
  window) ring `min/max/avg` `3.0/23.1/3.27 ms` with no field loss, no CP
  reset. Pigeon stayed up and the clean 60 s + 1200 s gates passed.

### 2027-01-01: Tinkerglass G2 UI idle sleep resets P1 and keepalive

On the Tinkerglass runtime witness path the G2 picture froze every ~391 s without a
CP crash. Stock `dji_glasses` runs `MxPowerManagement::IdleManager`; after the idle
timeout it logs `onSleepTimeOut`, sets `gs_ForceSuspend(7)` / sysmode power level 3,
and `dji_sys` runs `SysMode: dji_sys reset P1, ret: 0`. The Pigeon die re-enters
BootROM `2ca3:0040` (`reset source: a7(0x4) sw(0x0)`, `boot reason: (SW Reset)`),
`sa_bootctrl` reflashes stock modem images, and the analog stream stops while
`analog_g2` keeps displaying the last canvas. The `dji_sdrs_agent` heartbeat
monitor is not the reset cause (`heartbeat monitor parse configuration fail:
-1015`; no heartbeat thread exists). `analog_g2` holds the core.display
`gui_hide` lease but does not hold `IdleManager` busy; the mod's `stock_ui.c`
`stay_awake` applies only to G3/N3 and the G2 `aircraft_switch.c` returns early
under `TG_LAYOUT_DATA`.

A bench-only volatile keepalive keeps the stream alive: while the GUI is hidden,
core.display drops G2 touchpad (`event7`) and Back (`event0` code 202) events, but
passes other keys on `event4` (`wheel_keys`). Sending `KEY_UNKNOWN` (240) on
`event4` wakes `IdleManager` (`OnSetState` 1 -> 0) without reaching `analog_g2`
(which only listens for Back). Use `setsid` so the loop survives the adb shell
exiting:

```sh
adb -t <g2> shell 'setsid sh -c "while true; do sendevent /dev/input/event4 1 240 1; sendevent /dev/input/event4 0 0 0; sendevent /dev/input/event4 1 240 0; sendevent /dev/input/event4 0 0 0; sleep 60; done" </dev/null >/dev/null 2>&1 &'
```

Live logs showed `IdleManager.OnSetState` cycling ACTIVE/SCREENSAVER every 60 s
with no P1 reset and the restarted stream at 60 fps. The workaround remains a
fallback; the permanent fix is in the Tinkerglass G2 runtime.

**Tinkerglass `core.display` keep-awake fix (branch `users/LAP87/g2-support`,
commit `ba173cd1`, deployed on the G2 as `v0.5.0-dev-0b8e5e42-d2aab829`):**
on Goggles 2 (`TG_LAYOUT_DATA` only) the display worker publishes the actual
`gui_hide` lease (`g_lease_now`, before plane/blending early exits) and the UI
thread (`EwProcessSignals` -> `ui_tick`, every 250 ms) holds
`MxPowerManagement::IdleManager` busy while the lease is held. It resolves the
same `libew_gls.so` symbols `stock_ui.c` uses for G3/N3 lazily with a 1 s retry,
calls `MxPowerManagementIdleManager_onBecomeBusy` from ACTIVE/SCREENSAVER/AWAY
with no busy reason of its own, leaves deeper states to DJI, and calls
`onLeaveBusy` only when the state is BUSY and `Busy()` is zero, so DJI's own
busy reasons stay untouched. `analog_g2` holds the lease for its lifetime, so
no analog-mod change is needed. Unit tests are in
`device/core/display/test/keepawake.test.ts`; zv900, zv902 and zv300 builds
compile clean.

LIVE verification: the runtime was installed in place through `tgd commit`
(stage verify -> new version directory -> `current`, then `settle ... disarm`;
the installed analog 0.9.0 mod was kept and boot start stayed off). The log
showed `GUI plane hidden` and `idle keep-awake: busy while an app holds the
display`; with no `KEY_UNKNOWN` loop running, the stream stayed at `fps=60`,
`locked=1` and advancing fields past the former ~391 s deadline (34,927 fields
at 14:58:24, 583 s after busy entry, while the last `sa_bootctrl` `0040`
capture remained uptime 58,131.8 s and no `onSleepTimeOut` appeared). Release
was live-verified when the analog app was killed: `gui_hide: owner gone`,
`GUI plane restored` and `idle keep-awake: released`; a new `analog_g2`
immediately logged `GUI plane hidden` and re-entered busy.

The host `tg dev push` preflight refused this unit because of leftover foreign
`/vendor/g2sd.so`, `g2sd_autoboot.sh`, `g2sd_boot.rc` and the
`/cache/upgrade_test` saved command. Those were left untouched; `tgd commit`
+ `settle` were used for the same versioned install transaction, and no
`/vendor`, `/system` or `/cali` write was made. The bench `KEY_UNKNOWN` loop
and the IdleManager investigation (no property, setting or DUSS toggle exists;
an external `/data/sysmode/disable_suspend` marker gates the `dji_sys` level-3
force-suspend path but is removed at boot and leaves the UI entering idle
state 6) are recorded in
[G2 Pigeon analog RX and display bench](../../findings/sdr/g2-pigeon-analog-rx-and-display.md#2027-01-01-freeze-root-cause-g2-idlemanager-sleep-timeout-resets-p1).

### 2027-01-01: G2 sharp chroma fix, reference comparison and legacy full-frame display

**Artifacts and reference comparison (`LIVE` + `HOST`).** A read-only direct
`VOP0 VIDEO0` NV12 panel capture (`g2_panel_raw`, 960×540, 12 captured
frames/s) was compared with two user-supplied recordings of the same bench
test pattern: an Eachine Moneagle screen recording and a RedMagic phone
recording of the G2 panel. The G2 capture showed heavy 8-bit chroma speckle in
the dark-gray patch (sharp baseline U/V std `12.72`/`9.66`) and a saturated
colour fringe on the dark/medium-gray step, matching the RedMagic phone clip;
the Eachine reference showed clean gray patches and edges. The G2 sharp pixel
path in `tinkerglass-mod-analog` (`view/g2/cvbs_neon.h`) previously had no line
comb, no chroma coring, and only a causal one-pole chroma filter, so luma-edge
ringing and high-frequency luma texture demodulated into false colour.

**Fix (mod branch `fix/g2-chroma` commit `cb4d489`, PR #109 branch
`users/LAP87/g2-pigeon`).** The `--pq sharp` G2 sharp NEON path (8-row worker batches with 4-row SIMD sub-batches) now:

- keeps raw demodulated chroma in `csig`/`rv` and applies an NTSC line comb
  against the previous line of the field;
- suppresses luma-edge cross-colour on the raw chroma **before** the chroma
  low-pass: 5-pixel luma sums 8 pixels apart (smoothstep thresholds
  `0.020`/`0.080`) drive a blend toward 5-tap-averaged raw colours 16 pixels
  either side (8-pixel average stride). Replacement samples are rejected when
  their own local luma gradient is high (two nearby sharp edges cannot sample
  each other's fringe) and low-magnitude replacement colours are faded
  (`0.045`–`0.120`);
- applies the zero-phase forward/backward chroma low-pass (`alpha=0.20`) and
  smooth chroma coring (`0.025`–`0.140`) before RGB conversion.

The implementation keeps 4-row 640-pixel latency/throughput within the 60 fps
field budget; the PAL line-comb branch remains skipped (PAL was not
live-tested on this unit).

**Live verification (2027-01-01, bench G2, 5658 MHz NTSC, `--pq sharp`).**
Installed index-consistently as Tinkerglass `v0.5.0-dev-ba173cd1-14aa63cc`
(install id `81363c878d308d803c9cc69871fa4642`, boot start off); the installed
analog 0.11.0 daemon is 175,648 B, SHA-256
`300db6f6d2f4f936170600a4bb564aa436070fa640ff18dd17fe5c2ec700f9b3`, matching
`/data/tinkerglass/current/index`. A 5 s live framebuffer capture (39 frames,
28 clean frames with the moving white bar away from the dark/medium boundary)
measured:

| Region / metric | Result |
|---|---|
| Dark-gray patch (8-bit U/V std) | `0.054` / `0.000` (sharp baseline `12.72` / `9.66`) |
| Dark/medium gray boundary chroma (x300–324, rows 480–520) | median `0.000`/`0.000`, worst `1.0` code |
| Wider boundary zone (x280–330) | median `0.001`/`0.500`, worst `6.32` codes |
| Chromatic area in gray field (>20 codes) | `5.25%` (colour bars and moving boxes preserved) |
| Daemon / display | `analog.status` `fps=60`, `locked=1`, `color=1`; raw log 60–61 fields/s; `g2-video0` ~59.5–60 VIDEO0 frames/s |
| Keep-awake | `core.display` log `GUI plane hidden` and `idle keep-awake: busy while an app holds the display` at 17:40:30–31 UTC |

Colour bars and moving colour boxes stayed saturated; the neutral gray step
lost its colour fringe. A rare moving white-bar edge that sweeps within ~16
decoder pixels of another sharp edge still showed a brief residual of up to
~25 codes in the 50-pixel boundary zone; static gray edges and the dark patch
stayed clean. The sharp luma path's neutral black/white edge ringing at the
gray step (visible in the direct capture) was left unchanged to preserve sharp
luma/OSD detail; the Eachine reference blurs it further.

**Superseded 2027-01-02:** the final sharp decoder, colour/setup and display
pass (two workers, pre-box17 cross-colour, 17-tap chroma boxcar, edge-guided
chroma reconstruction, detail recovery, adaptive luma coring, 11-tap equalizer,
hybrid dark boxcar with 2-pixel notch clamp, centre-sample Catmull-Rom cubic,
chroma coring 0.15–0.20, G3-style ACC, gamut compression, neighbor despiker,
row-buffered NV12 scaler and blank-shadow strip seed) is recorded in the
2027-01-02 final sharp decoder subsection below.  The legacy full-frame flag is
now a fallback only.

**Legacy full-frame display (historical 2027-01-01 configuration) (`LIVE`).**
That earlier live run set `/data/tinkerglass/run/analog/g2-video0-nostrip`,
which made `g2_display` use the legacy full-frame VIDEO0 update instead of
strips-8 rolling bands. With strips enabled at that time the user saw
horizontal rolling lines and popping wrong-pixel artifacts; the full-frame
flag removed them on the panel while holding 60 fps (`g2-video0` pushes 300
frames per ~5.04 s, ~59.5–60 fields/s; `analog.status` `fps=60`). The final
default is strips-8 in-place without `g2-video0-nostrip`; the flag remains a
runtime fallback. Optical glass-to-glass latency and panel tearing still
require synchronized high-speed camera/photodiode measurement.

### 2027-01-01: G2 antenna path map and one-shot receive-only 0x0F test

**Static and read-only map (`STATIC` + `LIVE` read-only).** G2 Pigeon has no
proven external antenna-switch/LNA GPIO; `dji_hdvt_gnd` `antenna_switch.sh`
strings are legacy. Its X164 four-slot RX buffer table
(`0xBFE8..0xBFF4` in `za530`, also in `wm169`/X450/X451) maps to **three
distinct SRAM rings** of `0x5A000` bytes: `0xFAD40000`, `0xFAD9A000` and
`0xFADF4000`; slot 1 aliases ring 0. Read-only Pigeon DTCM alias
`0xF800BFE8` returned `[0xFAD40000, 0xFAD40000, 0xFAD9A000, 0xFADF4000]`, and
all three rings changed during SEARCH. The four-column RFIC SPI register LUT
at `za530` `0x11609834` is a four-column hint, not proof of four active rings
or four physical antennas. G3/N3 Sparrow2 four-chain masks do not apply to
Pigeon.

The CP `set=3,id=0x12` parser (`0x101977F0`, handler `0x10198024`, context
`0x110F3F8C`) accepts `p[1]&0xf` mode `2`/`3` receive-only payloads, stores
`p[11]` (4-bit mask) at `RXctx+0x14`, forces the TX bitmap `RXctx+0x06=0x7FFF`,
ignores `p[9]` in RX modes, and sends a 48-byte context copy to X164 type
`0x1d`. `p[11]=0x0F` is the natural all-logical-slots candidate, but X164
`u16_rxdfe_bmp`/`u16_rx_ant_num` semantics and bit-to-ring mapping are
**unproven**: no CEVA-X1643 SLEIGH decoder was available to finish the
handler/scheduler body.

**Live one-shot test (`LIVE`, 2027-01-01).** With the clean-hook volatile CP
image in SEARCH, the Pigeon sender stopped and `dji_hdvt_gnd` stopped, one
mode-3 frame with gain `-30`, NF `0x09A8`, `bw=4`, `p[11]=0x0F`, `p[9]=0`,
`p[12]=0` was sent from Pigeon:
`CE FA ED FE 0E C0 12 00 03 00 00 00 E2 FF A8 09 00 04 0F 00`. CP stayed
alive (no reset); state at `0xFFFC111C` moved from `…0707` to `…0607` (byte
`+1` `0x07` -> `0x06`), and RX context `0x110F3F8C` read back `+0x00=1`,
`+0x06=0x7FFF`, gain `-30` (`FFE2`), NF `0x09A8`, bandwidth `4`,
`+0x14=0x000F`. The DTCM table stayed unchanged. PEEK32 samples showed ring
0 and ring 1 changing at their base words and ring 2 changing at
`0xFADFC000`/`0xFAE01000`/`0xFAE08000`; all three distinct rings were active.
The fourth bit remains the slot-1 alias in the stock table; no fourth
independent physical antenna/ring is proven, and the AMT mode-3 path was not
streamed as video (receive-only configuration/ring activity only; no TX mode
used).

After the test the clean volatile images (`cp_analog_plain.img` SHA-256
`3d814057…`), fixed-gain `-60_-50_-80` `rf_nvram` copy and phase-I8 sender
were restored through `pigeon_bringup.py --keepalive` and
`g2_analog_start.sh --pigeon-only --skip-bringup`; the analog path returned
to `fps=60`, `locked=1`, `color=1`, `rows=240`, `good_gate=1`, with
`GUI plane hidden`/`idle keep-awake: busy` and index-matching daemon SHA-256
`300db6f6…`. Single-bit/pair mask sweeps and `p[12]`/`p[0]>>4` tests remain
for fresh-boot validation. Full details and address map:
[G2 Pigeon receive antenna paths](../../findings/sdr/g2-antenna-paths.md).

### 2027-01-02: final sharp decoder, colour/setup and two-worker strip path

**Device/build (`HOST` + `LIVE`).** Goggles 2 (`e3t_zv900`, `10.00.81.98`,
firmware `01.15.0000`) with clean volatile `za530` CP image (`3d814057…`),
5658 MHz NTSC bench source and Tinkerglass runtime
`v0.5.0-dev-ba173cd1-14aa63cc`.  Final `tg dev build --platform=zv900
--only=analog` artifacts: `analog_g2` 44,752 B SHA-256 `fe55ab79…` and
`analog_g2_daemon` 209,456 B SHA-256 `11349e17…`.  Source lives on
`tinkerglass-mod-analog` branch `feat/g2-quality` (`view/g2/cvbs_neon.h`,
`fm_cvbs_demod.c`, `fm_cvbs_demod.h`, `g2_display.c`, `canvas_shm.h`,
`G2-PIGEON.md`).

- **Sharp decoder quality pipeline (`STATIC` + `REPLAY`).** The G2 sharp NEON
  path (8-row worker batches, 4-row SIMD sub-batches) runs pre-box17
  horizontal luma-edge cross-colour suppression, 17-tap symmetric chroma
  boxcar, edge-guided chroma reconstruction from ±16-pixel plateaus, a
  pre-suppression 17-tap detail-recovery gate with full-band neutral luma
  restoration, darkness-adaptive luma coring (4–12 codes at ≥0.375 luma,
  6–18 codes in dark), a 13-tap symmetric equalizer (`1.672873, -0.225362,
  -0.246532, 0.210170, -0.064841, 0.003190, -0.015061`), an upper-luma trim
  (-1 code over ~162–241 with 8-code ramps), a hybrid dark 17-tap flat-field
  boxcar (cutoff 122/255) with a dark 2-pixel notch clamp, dark-plateau
  de-ringing relaxation, chroma coring 0.176–0.231, centre-sample Catmull-Rom
  cubic interpolation, and the neighbor despiker.  Colour fixes set G3-style
  burst reference amplitude/ACC (`BURST_NOM_AMP 0.2`, factor `2.33`), enable
  the explicit `--ntsc-setup` gate in sharp (default remains setup-off for
  FPV sources), replace hard RGB clipping with hue/luma-preserving Rec.601
  gamut compression plus a 1.05× 75%-bar saturation ceiling, and use a
  neutral-skip path for legal/neutral pixels.  Worker passes use one-Newton
  `vrecpeq` reciprocals and a one-reduction gamut legal/ceiling fast path.
- **Replay metrics (`REPLAY`, 30 frames, `--despiker neighbor`).** Multiburst
  relative contrast `1.0/0.957/0.913/0.941/0.941/0.499` vs old v41
  `1.0/0.60/0.32/0.14/0.043/0.041`; staircase RGB
  `19.0/64.7/114.0/160.2/207.6/254.9` (errors `+19.2/+14.3/+12.1/+7.2/+3.3/-0.6`);
  cyan→green chroma 10–90 width `3.8/4.3` source samples; W75 neutral chroma 0.
  Seam over/under mean `-2.3/+0.2`, max `11.1/10.0`; black→W75 edge width
  `1.58` src samples; stair 10–90 widths `2.76/13.30/4.12/3.49/3.76`.  Dark
  step-1 chroma blotch is `0` (`0.0 %` >5 codes, max spread `0` vs earlier
  `66`); neutral controls 0.  75 % bar saturation ratios Y/C/G/M/R/B
  `.90/1.03/1.05/1.03/0.99/1.04`, red clip fraction `0.0` (max 210; was `1.0`);
  black level 15.5.  Clean setup-on fixture: steps `[0.4,50,101,152,203,254.6]`
  (≤1 code), bars `0.99–1.00`; clean setup-off steps
  `18.2/65/113/159/207/254.6`, bars `1.03–1.05`.
- **Direct N3/G3 decoder A/B (`REPLAY` + `HOST` + `GT`).** Converting the G2
  phase-I8 fixture to N3 phase8 (0 byte-difference mismatches; only 420/46.08M
  samples at ±π limit) and running the unmodified N3 strong decoder aligned
  1:1 gives multiburst GT ratios G2 `0.962/0.920/0.875/0.902/0.916/0.505`
  vs N3 `0.959/0.905/0.845/0.869/0.852/0.428`: G2 leads at every band
  (0.6 MHz 0.962 vs 0.959) and is far cleaner on dark step1 (`std 1.75` vs
  `20.22`; max spread `0` vs `216`), chroma edges (local 5% span `3.5` vs
  `8.1` src), black→W75 (`1.58` vs `1.84` src) and red clipping (`0` vs
  `5.8 %`).  Step 3/4 errors are within 0.4 code of N3 (`+7.2/+3.3` vs
  `+6.8/+2.9`); bar saturation is closer to ideal 1.0 (`.90/1.03/1.05/1.03/
  .99/1.04` vs N3 `.91/1.09/1.14/1.29/1.17/1.29`).  Black pedestal (~16–19) is
  common because both decode NTSC blanking as black (setup off).  This is a
  direct decoder reference on the converted G2 capture, not a live N3
  RF/display capture; N3 live A/B is blocked (charger boot mode, display off).
  Full details:
  [G2 vs N3/G3 direct reference](../../findings/sdr/g2-vs-n3g3-direct-reference.md).
- **Two-worker strip path and display fixes (`LIVE` + `HOST`).** The daemon
  runs two NEON pixel workers on CPU1/CPU3 (split 360/280, halo 52) with
  deterministic post-batch on worker 1; both workers consume every batch slot
  so SHARP ↔ AUTO/RESCUE keeps the queue aligned. Raw demod uses an
  active-state vectorized neighbor fast path; worker passes fuse step-1
  cubic/linear comb with the NTSC line comb, cross-colour sliding passes,
  coring/equalizer/boxcar/plateau and RGBA conversion, and `vrecpeq` Newton
  reciprocal instead of vector division. The display runs on CPU2 with the
  row-buffered NEON NV12 scaler (per-row acquire fence): luma uses 3× centred
  triangle interpolation (horizontal 5/8 centre + 3/8 neighbour, vertical 3/4
  centre + 1/4 neighbour via convex `VRHADD` averages, centre row stored
  directly, one vertical halo row per band edge) while UV keeps baseline 2×2
  nearest pair expansion; flat fields are bit-exact and the 3× grid/phase is
  unchanged. Host qemu instruction count is +6.36 % full-frame / +6.91 % strip
  band; display-scaling tests give multiburst luma PSNR 20.68→22.62 dB
  (SSIM 0.824→0.911), composite 23.67→24.75 dB, and real-frame block-boundary
  gradient 6.94→1.71 (−75 %) horizontal / 2.69→1.10 (−59 %) vertical (edge width 3/3→5/4 px, no
  ringing; slightly softer than N3/G3 cubic). It seeds a clean shadow and
  consumes the next complete strip field instead of reading the in-place base
  payload without a seqlock.  Wrapper args pass `--despiker neighbor`; default
  display mode is strips-8 in-place without `g2-video0-nostrip`.
- **Live measurements (`LIVE`, read-only probes).** Over the final 120 s soak
  (24 samples over 131 s) the daemon reported `fps=60–61`, `locked=1`,
  `rows=240`, `good_dropped=0`, `free_wraps=0`, `rejected_vsync=0` in all
  samples; `fields`/`published` advanced 7,854 each (59.87/s) and stayed
  within two fields (raw demod ahead of publication, no drops); display log
  `fields_incomplete=0`, `fail=0` and `fields_done` tracking daemon field IDs
  at 60 fields/s. Threads: 14.49/14.68 ms/field on the two pixel workers
  (87.5/88.7 % of a core), 11.56 ms/field / 69.8 % raw demod, 22.5 % USB main
  (3.72 ms/field), display main 20.8 % on CPU2 (3.42 ms/field; `scale_us`
  median 0.76 ms, `avg_us` median 1.32 ms). VOP0 VIDEO0 enabled with
  1920×1080 NV12.  Host suite 79 pass / 0 fail / 7 skipped (aarch64-gcc
  absent), `tsc` clean, and scalar/NEON display output byte-identical
  (`FAILS 0`).
- **DSP tracks (`STATIC` + `HOST` + `EXTERNAL`).** HaloOS-Core open-sourced
  DSP notes (`docs/DSP_CODING.md`, `tools/dsp_lab`) and the Discord statement
  that G2 Pigeon carries X1643 + 2× XC4500 plus 2 ARM cores were assessed
  offline: stock X450 is digital RX-PHY and X451 TX-PHY/RX-demod, with no
  analog MRC code; clean-room kernel budgets for 4-antenna MRC, phase-I8 FM
  discriminator and 520-px line decode fit easily on XC4500, but no verified
  loader/start path exists for X450/X451. The follow-up adds decoder
  coverage comparison, a HaloOS-rules scheduler PoC, loader control-flow
  mapping and clean-room kernel fixtures in `tools/pigeon/ceva/`; a 2027-01-02
  read-only Pigeon AP probe read non-zero boot status for all three DSPs
  (`0xFFFC100C=0x7F`, `0xFFFC1010/1014=0x5F`, `0xFFFC1030=0xAC`) while the
  stream stayed 60 fps; see
  [G2 Pigeon DSP tracks](../../findings/dsp/g2-pigeon-tracks.md).
- **Live G3 A/B (`LIVE` + `HOST`, 2027-01-02).** G3 fw `01.00.1600` build
  `38460` ran Tinkerglass `0.5.0-dev-5eb96739-4c1918ef` + analog `0.11.1`
  (R1 5658 MHz NTSC, `video=1`, `sync=100`, `noise=0`, `-52 dB`; panel
  1920×1080 59.95 Hz) on the same source.  G2 live canvas (16 frames) vs G3
  panel (13 frames, 16:9/HUD-off for match, downsampled): G2 cleaner on
  dark/neutral (step channel spread 0 vs 5–10; dark MAD 0.0–0.74 vs
  1.48–2.47; background p75 MAD 1.48 vs 1.98) and sharper at 2.4–4.2 MHz
  multiburst (`1.000/0.959/0.934/0.944/0.954/0.708` vs
  `1.000/0.969/0.915/0.886/0.824/0.643`); G3 live bars more saturated on
  yellow/cyan/blue (G3 `.960/1.109/1.027/1.071/1.079/1.093` vs G2 live
  `.748/.891/1.013/1.047/1.033/1.034` spread/191; G2 live Pigeon
  `snr_db=19`; offline fixture G2 was `.90/1.03`), while G2 bars are closer
  to ideal on cyan/green/magenta/red/blue.  G3 default 4:3 preserves source
  aspect; G3 16:9 matches G2's 16:9 fill.  Details:
  [G2 vs N3/G3 direct reference](../../findings/sdr/g2-vs-n3g3-direct-reference.md#live-g2-vs-g3-comparison-live-2027-01-02).
- **Latency boundary.** With the measured display band-age delta (+0.28–0.35
  ms/band; display main 20.0→20.8 %, `scale_us` median 0.48→0.76 ms,
  `avg_us` median 1.02→1.32 ms), the triangle-scaler strips-8 offline model
  is mean 15.34–15.44 / p95 22.08–22.17 / worst 24.74–24.99 ms (0 rows
  >25 ms).  The clamped cubic display scaler added below raises display-thread
  time 3.56→3.81 ms/field (+0.25 ms/field), so the per-band model needs a
  fresh run before quoting a new sub-25 ms figure; optical glass-to-glass and
  panel tearing still need synchronized high-speed-camera/photodiode
  verification.  The PAL path and live N3 A/B remain open (G3 live A/B is
  recorded above).

### 2027-01-02: clamped cubic display sharpness and direct panel capture

**Device/build (`LIVE` + `HOST`).** Goggles 2 (`e3t_zv900`, `10.00.81.98`,
firmware `01.15.0000`), clean volatile `za530` CP image (`3d814057…`),
5658 MHz NTSC source, Tinkerglass `v0.5.0-dev-ba173cd1-14aa63cc`.
`view/g2/g2_display.c` now uses a clamped 4-tap Catmull-Rom `/32` horizontal
luma cubic (`(25*centre + 11*near - 3*opposite - far + 16) >> 5`, clamped to
the adjacent source pair), with vertical 3/4–1/4 and UV 2×2 nearest
unchanged.  `analog_g2` is 44,624 B SHA-256 `28494c97…`; daemon remains
209,456 B SHA-256 `11349e17…` (prior triangle display `fe55ab79…`).

- **Checks.** Scalar/NEON and full-frame/rolling-strip outputs are
  byte-exact; flat fields are exact for all codes; synthetic OSD has no
  overshoot; qemu scaler instructions +27.3 % (~+0.2 ms/field projected).
  Mod host suite 54 pass / 0 fail / 3 skipped.  Live cubic-only held 60 fps,
  `good_dropped=0`, `free_wraps=0`, `rejected_vsync=0`,
  `fields_incomplete=0`, `fail=0`.
- **Direct panel capture (`LIVE`, not optical).** Read-only `g2_panel_raw`
  VOP0 VIDEO0 NV12 capture (960×540, 12 fps; 8 triangle vs 9 cubic frames,
  same baseline daemon): multiburst relative fundamental amplitude
  +0.8/+2.6/+5.2/+9.3/+7.8/+14.1 % and RMS +1.3/+3.2/+6.0/+8.0/+8.5/
  +14.2 % at 0.6/1.2/1.8/2.4/3.0/4.2 MHz; staircase 10–90 widths
  3.25/5.36/4.69/4.46 → 3.09/5.33/4.61/4.39 px; step levels unchanged.
  Display thread 3.56→3.81 ms/field (+0.25 ms).
- **Not shipped.** Bright-neutral luma coring relaxation (4..12→3..9 codes)
  left bars/multiburst effectively unchanged while raising flat noise
  slightly.  Optical glass-to-glass latency/tearing remain unmeasured; the
  strips-8 model needs a fresh run with the cubic scaler's +0.25 ms/field
  before quoting a new sub-25 ms number.  Details:
  [G2 Pigeon bench findings](../../findings/sdr/g2-pigeon-analog-rx-and-display.md#2027-01-02-clamped-cubic-display-sharpness-and-direct-panel-capture).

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
