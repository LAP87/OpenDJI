# G2 Pigeon analog RX, gain and display bench results

[Receiver research](README.md) · [G2 bench guide](../../docs/guides/g2-analog.md) · [Pigeon command map](pigeon-sdr-command-map.md)

**Device:** DJI Goggles 2 (`ZV900`, `e3t_zv900`), Pigeon die `2ca3:5002`,
firmware build `10.00.81.84`, volatile LK mode-0 boot.
**Date:** 2026-12-17 (with the 2026-12-14 baseline).
**Methods:** LIVE = bench measurement on the unit; REPLAY = recorded or
synthetic input; STATIC = firmware or host-binary analysis. CP/HDVT command
path analysis is in [pigeon-sdr-command-map.md](pigeon-sdr-command-map.md).

## AMT continuous RX, gain and throughput

- **Device ownership (LIVE):** `/dev/dmi_msg_amt_cmd` is held by
  `dji_hdvt_gnd`, not `dji_amt`. Opening the AMT device while `dji_hdvt_gnd`
  runs returns `EBUSY` (-16). Stop it, send the `0x0608` frame, and restart it
  (or leave it stopped); `dji_amt` must stay up to service the CP "glass mode"
  session.
- **Only one DMA half advances in AMT (LIVE):** the second half
  (`+0x16800..+0x2D000`) updates while the first half's tail marker stays
  static. The RTA7 hook follows whichever half advanced instead of a fixed
  ping-pong; with that fix `CMD_STREAM` in AMT runs without tripping the CP
  watchdog (`lock=1` continuously, `zw=0`).
- **Gain (LIVE):** AMT mode 2 (auto AGC) at `bw=4` saturates the ADC
  (`pk=4095`, ~9 % clipped) → noise. Mode 3 (manual) uses the payload `i16` at
  `+5`: `-34` gives a clean, unclipped level (`pk≈188`, `p_mean≈91`), `-40`
  gives `mean≈40`. Mode 3 and/or `bw=3` entries reset the CP intermittently;
  mode 2 `bw=4` was stable.
- **Throughput gap (LIVE):** at `bw=4` the buffer content is 15.36 MSPS (NTSC
  line ≈ 975 samples) but the hook delivers one 1.5 ms half every ~4.2 ms
  (~5.5 MS/s, 36 % duty) in both SEARCH and AMT. In SEARCH the demod still
  locks (`rows=240`), while in AMT it only reaches `rows≈157` (below the
  daemon's default `rows>=180` publish gate, so `fps=0`).
- **Copy vs cadence (LIVE):** `pigeon_amt_rx bench <src> <n>` sends
  `CMD_STREAM` and prints the hook's `wait`/`seq` counters. Against a static
  source the hook burns its 600000-spin timeout: 1.8 M iterations in 1424 ms →
  ~0.79 µs per poll iteration. Combined with the live `wait/seq≈2000` that
  splits the 4.2 ms half cycle into **~1.57 ms polling wait + ~2.63 ms copy**
  (the RXDFE fills a 1.5 ms half and holds while the hook copies it, so the
  sample stream is contiguous but runs at ~36 % of real time). Removing the
  720-line `DCCIMVAC` clean loop cut the cycle to ~3.5 ms (~6.6 MS/s, `zw=0`)
  and the canvas still advances (ring stores are coherent without it). A
  two-`ldmia` pipelined copy measured 3.2–3.9 s per 960 halves with `zw=118`
  (no better; Device/ordered reads do not overlap) and was reverted to the
  single 8-word burst. The 600000-spin timeout (~0.5 s/half, four times) can
  itself trip the CP watchdog; shortening it is advisable.
- **AMT overwrite (LIVE):** in AMT the RXDFE free-runs and rewrites the single
  1.5 ms half while the hook needs ~1.9 ms to read it, so ~35 % of samples are
  lost (`rows≈157` = 240×0.65). In SEARCH the DFE paces itself against the
  hook, so the stream stays contiguous (`rows=240`). Getting a clean AMT field
  requires the copy to fit inside 1.5 ms.
- **Publish gate override (LIVE):** `analog.cmd` accepts `rows N` (clamped
  32..240, default 180) so AMT partial fields can be published. With `rows 100`
  in AMT (`bw=4`, manual gain −34) the daemon reaches `lock=1`, `rows≈238`,
  `fps=3-7`, but the canvas is pure horizontal-noise weave — confirming the
  samples are overwritten mid-copy rather than merely missing rows.
- **`bw=3` (7.68 MS/s) in AMT is a dead end (LIVE):** mode 2 auto gain yields
  no signal at all (buffer `mean≈5`, `p99≈25`) and mode 3 (`-34`) resets the
  CP. Single uncached word reads cost ~2 µs (`cap` on `0xFAD40000` ≈ 58–124 ms
  for 184 KB), while the 8-word `ldmia` burst manages ~0.5 µs per 32 B
  (~66 MB/s) — bursts work, the bus is just slow.
- **AMT entry flakiness (LIVE):** the same stop-hdvt → `0x0608` → start-hdvt
  recipe gives a strong signal (`pk≈123–315`) on some boots and a weak one
  (`pk≈25–60`) on others, and the CP resets intermittently within seconds of
  the entry. The RF gain/LNA is only configured when hdvt starts after the
  entry; starting hdvt later does not restore it.
- **NEON copy and bandwidth limit (LIVE / REPLAY):** `CPACR=0x00F00000`
  (cp10/cp11 full access) is already enabled by the CP firmware, so the RTA7
  hook uses a NEON copy (`vldmia` 64 B → `vshr.u16` → `vmovn.u16` → `vstmia`
  32 B, d0–d11 saved with `vpush/vpop`; verified byte-identical to the scalar
  `ubfx` reference for all five shift tiers under `qemu-arm`). Hook binary
  shrank to 3240 B. On hardware the AMT half copy only improved 2.63 → 2.41 ms
  (`wait/seq≈2400` → 1.9 ms wait of the 4.3 ms cycle) and SEARCH stayed
  3.3–3.5 ms/half. Reason: at 15.36 MS/s the RXDFE DMA writes 61 MB/s into the
  same buffer while the hook reads ~92 KB + writes ~46 KB per half from the
  same port (~66 MB/s observed for reads). Total demand (~150 MB/s) exceeds the
  port, so AMT cannot be drained in real time by any copy instruction; SEARCH's
  self-pacing is what keeps its fields contiguous.
- **X164 Band 4 descriptor is not a scan range (LIVE):** collapsing the X164
  Band 4 descriptor (`0x09A010`: `<HHI` min_nf, max_nf, base_khz) and its five
  limit pairs (`0x0E8A90` / `0x0E8BB0`) to the target frequency killed
  reception completely (`pk≈2`), while the widened `5470–5969 MHz` descriptor
  still tunes (occasional `pk` 3100–4095). With `--lock-all-tables` the
  descriptor is centered on the target with the stock 149 MHz span
  (`0x09F0..0x0A84`, base 5730000 → 5730–5878 MHz, center 5804.0): reception
  returns (`pk` 5×4095 / 11×~100–280 / 14×~2–11 in 30 samples at 0.2 s), so
  ~150 MHz is enough for the PLL/VCO and the span is not what causes the
  alternation.
- **SEARCH alternation is an AGC/gain hunt (LIVE):** `pk` samples at 0.2 s
  alternate between `4095` (saturated), `~100–280` (usable) and `~2–11`
  (almost nothing) with the channel pinned — the CP sweeps gain rather than
  retuning away every sample. With the NEON hook the SEARCH stream gives
  `rows≈159–240`, `color=1` (`rows=159`/6.8 MB/s/fps 6), `fps 8` with
  `rows=240`, and a recognizable but banded scene in `sdr-canvas` (std≈102);
  the tearing tracks those gain swings/dropouts.
- **Gain via CP's own AMT mode-3 command (LIVE):** re-tested `0x0608` mode 3
  (−34) via `pigeon_amt_rx` with the stream stopped: reply ok (`cp_state`
  changed), `alive` at +2 s, then the CP reset again (device re-enumerated,
  `devnum` jumped to 37, `alive: False`). The CP-native manual-gain path is
  therefore flaky as well, not only the hook-side direct write.

## Gain pin and CP MMU probes

- **Gain pin experiment (LIVE / STATIC):** `CMD_PIN_GAIN` (cmd 8) in the RTA7
  hook writes the RX context gain fields `puVar4[6]/[7]` (`ctx = *(0x101d6a74)`,
  `ctx+0x20F1C+0x10/0x12`) to the requested u16 every 29 Hz tick
  (`pigeon_amt_rx pin ffde` = −34). With the pin active SEARCH `pk` settled to
  a steady ~100–240 (no 2–11 / 4095 swings) for several seconds, but the CP
  reset shortly after (unpin returned `PIN ok=0`, then USB gone). A single-write
  mode (`pin ffde once`, mb[4]=2) crashed the CP immediately (`PIN ok=0`, USB
  gone) — writing the RX context gain fields from the hook is not safe; hook
  default remains pin-off.
- **CP MMU (STATIC / LIVE):** short-descriptor, `TTBCR=0x20` → N=0,
  `TTBR0=0x113b8000`. `CMD_MMU_INFO` (cmd 7 in the RTA7 hook,
  `pigeon_amt_rx mmu <va>`) reads the L1 descriptor. Mailbox `0x0F800000`
  section is `TEX=110, C=0, B=0` (Normal Non-cacheable) — that is why the
  ring/mailbox need no dcache clean. The RXDFE buffer `0xFAD40000` L1 entry
  (`0x2c052105`) is a page-table descriptor; its L2 table lives at PA
  `0x2c052000`, which is not mapped in the CP VA space (`safe_read32_asm`
  faults) and is unreachable from the AP's `/dev/mem` too. A temporary 1 MB
  section remap in the CP L1 table to read the leaf reset the CP — do not retry
  without an offline page-table dump.

## Display flicker, EW render park and launcher race

- **Display flicker root cause (LIVE / REPLAY):** even with `ui_held=1`
  parking the stock `GFX-Client` push thread, the EW GUI keeps rendering the
  home wallpaper and the "Connection failed. Try to link goggles to aircraft…"
  dialog into the SAME 1920×1080 dmabufs the mod scales the canvas into
  (dmabuf captures show wallpaper/dialog bands over the analog picture). An
  own-frame push path was added (`sv_own_ok`, gated by
  `/data/local/tmp/odji/g2-ownframe`; allocates 2×1920×1080 ARGB8_I32 via
  `fb_mem_alloc_with_info` and pushes with `odji_display_hook_push_direct` to
  `odji_display_hook_get_plane()` = plane 5, `own=1`, `rc=0`, 124–174 frames) —
  it removes the shared-buffer fight, but `dji_glasses` exits ~40–50 s later
  with `DjiGuiMwHandleMsg error!`. Follow-ups: single-buffer reuse (no flip)
  still exits at ~99–107 frames; on-demand `fb_mem_init` (alloc fails without
  it) still exits; GRAP1 (plane 6) acquire returns rc=-1001 (plane 255), so no
  free upper plane. The default `pre_push` + `repush` path stays alive
  (385+ frames / 60 s), so the own-frame path stays off (flag removed on
  device) until the app-exit issue is understood.
- **Display flicker fix — EW render park (LIVE):** the EW renderer
  (`libewrte_gfx_soft`) calls `EwBspDisplayCommitBuffer(void *fb_handle)` from
  `GfxEndUpdate` after every paint into the GRAP0 dmabuf; the compositor push
  thread being parked did not stop it. `mod_display_hook` interposes
  `EwBspDisplayCommitBuffer` (resolves the real symbol in
  `libewplatform_unity.so` via `dlopen(RTLD_NOLOAD)` and forwards the x0
  handle) and parks the EW render thread while `hold_ui` is set. Verified:
  `ui_held=1`, 6/6 dmabuf captures over ~10 s show both surfaces staying on
  the analog canvas (no stock wallpaper / "Connection failed" dialog
  re-appearing), `dji_glasses` stays alive (`frames` 123+ and growing).
- **Display fix verified live (LIVE):** after the EW-render park, `frames` grew
  steadily (177 -> 367 over 60 s, `health=1`, `dji_glasses` stayed alive),
  `fps=4-6 locked=1`, and consecutive dmabuf captures (~1.3 s apart) differ
  (md5 `fdc39c5d` -> `7fcde1de`, mean pixel diff 36.3) — the canvas is what is
  pushed and it keeps updating; remaining tearing is the analog signal itself.
- **Display launcher race (LIVE):** the `dji_glasses` restart in
  `g2_analog_start.sh` can lose the race against init's stock service
  (`init.svc.dji_glasses` must be `stopped` before the manual `LD_PRELOAD`
  launch, otherwise it exits `rc=1` with an empty `glasses.log`). `ui_held=1`
  plus the fullscreen canvas removes the stock UI flicker; captures of both
  1920×1080 dmabufs contain only the analog canvas.

## 2026-12-20 follow-up: hook `.bss` root cause, manual AMT gain and 7m68 copy

**Device:** Goggles 2 (`e3t_zv900`, build `10.00.81.84`), Pigeon `2ca3:5002`,
volatile LK mode-0 boot. **Methods:** LIVE on the unit plus REPLAY
(`qemu-arm`) for the NEON copy.

- **Hook `.bss` aliasing was corrupting RX config (LIVE / STATIC):** the hook
  is linked as a raw binary at `0x10230c00`; its linker script did not include
  `.bss`. The zero-initialized `g_pin_gain_val/g_pin_gain_on` symbols at
  `0x102319ec` therefore aliased unrelated `cp_RTOS` code bytes
  (`0xe5906018` and `0xe1560004`), so the hook saw `g_pin_gain_on != 0` and
  called `pin_gain_apply(0x6018)` on every RTA7 message. With the old offsets
  this wrote `0x6018` into the band/nf fields; with the corrected gain
  offsets it overwrote gain fields every tick. Both explain earlier
  intermittent CP resets and unstable gain measurements. Fix: no mutable
  globals in the hook; pin state lives in reserved mailbox words `mb[16]`
  (`PINO`/`PIN1`) and `mb[17]` (gain). The hook binary shrank to 3340 B and
  `nm` shows no `.bss`.
- **RX context layout (STATIC / LIVE via `peek`):** `ctx = *(0x101d6a74) =
  0x110563b8`; `puVar4 = FUN_101d7b98() = ctx + 0x20F1C = 0x110772D4`. The
  manual-gain fields `puVar4[6]/[7]` are at `0x110772E0/E2` (byte offsets
  `+0x0C/+0x0E`); `+0x10/+0x12` are the nf and bandwidth fields. A corrected
  `pin` command (`0xffec`, -20) writes `0x110772E0/E2` and keeps the CP alive,
  but in SEARCH mode the peak still swings (pin does not disable the search
  AGC).
- **AMT mode 3 works with the fixed hook (LIVE):** fresh volatile bringup,
  `pigeon_amt_rx rx 0a3a 4 3 <gain>` (`0x0608`, bw=4), daemon + `pigeon_iq_tx`.
  `busybox devmem 0xFFFC111C` shows `cp_state` low byte 6 (AMT). With gain
  `-25`: `iq_tx` `pk≈97–180` steady, daemon `fps=11–17`, `rows=162–193`,
  `locked=1`, CP alive across the run. Gain `-20` gives `pk≈3809` (clipped),
  gain `-27` gives `pk≈29–39` (too weak). The canvas in AMT still shows
  horizontal banding from RXDFE free-run overwrite; mode-3 runs also still
  reset the CP intermittently after seconds/tens of seconds, so this is not
  yet a stable picture path.
- **NEON 7.68 MSPS decimating copy (REPLAY / LIVE):** `copy_half_iq8_7m_sh*`
  now uses `vld2.32 {q0,q1}` (32 B → four even complex samples in `q0`),
  `vshr.u16` + `vmovn.u16` + `vst1.8` (8 B per iteration, 2880 iterations =
  92,160 B → 23,040 B). Byte-identical to the scalar `ubfx` reference for all
  five shift tiers under `qemu-arm`; hook binary 3340 B. Live AMT bw=4 gain
  `-25` with `pigeon_iq_tx 120 7m` and daemon `--7m68` kept `pk≈65` and
  `zw=119`, `rows≈146–179`, but the canvas was still banded; capture coherence
  in AMT remains unresolved.
- **Tooling:** `pigeon_amt_rx` gained `peek <va_hex> [count_hex]` (VBAR-guarded
  `CMD_PEEK32`, up to 64 words) and a 1 s `pin` wait. `pigeon_amt_rx exit`
  returns the CP to SEARCH (`cp_state` low byte 7), but re-entering AMT
  without a fresh bringup is unreliable; stopped daemon/iq is required before
  the 0x0608 frame.
- **Hardware limit:** the G2 USB device disappeared during the final
  stability run (only the separate G3 ADB device remained on host USB); the
  next live test requires a charged/reconnected G2 and a fresh volatile
  bringup.

## 2026-12-21 follow-up: CP-native AMT entry and live gain update (bw=3)

**Device:** Goggles 2 (`e3t_zv900`, build `10.00.81.84`), Pigeon `2ca3:5002`,
volatile LK mode-0 boot. **Methods:** LIVE on the unit; the G2 host USB
disconnected before the bw=3 stream/picture test, so the demod and display
checks remain pending.

- **CP-native `set=3,id=0x12` AMT entry works on a fresh CP boot (LIVE):**
  The 13-byte RX config payload can be sent directly as a `CE FA ED FE` frame
  to `/dev/dmi_msg_local_cmd` while `dji_hdvt_gnd` is briefly stopped (the
  device returns `EBUSY` while hdvt holds it). Unlike the hook-side `cfg`
  call, this runs the complete CP handler `0x1018de94`: it resets the RX
  context (`0x101959f0`), parses the payload (`0x1018d9dc`), reconfigures the
  DSP/RF blocks, sets the CP core state to 6 (`0x101d6428(6)`), and sends
  message `0x1d` (`0x1019c2f8`). Starting from SEARCH (`0xFFFC111C` low byte
  7), a mode-3 `bw=4` frame (`p[1]=3`, `p[5..6]=-25`, `p[7..8]=0x0a3a`,
  `p[10]=4`, `p[11]=3`) moved the low byte to 6, populated the RX context at
  `0x110772D4`, and kept the CP alive >10 s. Re-sending the same frame while
  already in AMT to change `bw=4→3` reset the CP within ~1 s (state byte 0),
  so each AMT configuration needs a fresh bringup.
- **AMT mode 3 `bw=3` stays alive but needs live gain tuning (LIVE):** A fresh
  bringup followed by one CP-native mode-3 frame with `p[10]=3` entered
  state 6 and remained alive. At gain `-25` the RX signal was very weak in
  the asynchronous AP `/dev/mem` buffer scan (`cap`: pk 64, std ≈4; hook
  `bench` pk 9). While in AMT, the hook command `CMD_APPLY_CFG`
  (`pigeon_amt_rx cfg <nf> <bw> <ant> <gain>`, which writes the RX context
  fields and calls `0x1019c2f8`) updated gain live without resetting the CP:
  `-5` gave `cap` pk 692, std ≈27; `-10` gave pk 2807, std ≈21–31, with state
  byte 6 staying alive for the whole run. Those AP `cap` scans took 63–187 ms
  and are **not coherent** (the DFE overwrites much faster), so the
  amplitudes are only indicative; the live demod/picture check was not run.
  `CMD_APPLY_CFG` now refuses unless the RX context field 0 is 1 (AMT
  configured) and `nf`/`bw`/`ant` are within the CP parser's valid ranges.
- **AMT `bw=3` hook bench (LIVE):** from the same state, 100-half
  `CMD_STREAM` gave `ms=411 done=1 seq=100 wait=233368 timeouts=0 zw=0 pk=9
  sh=0`; after `cfg … -5`, 10 halves gave `ms=163 wait=21982`. The stream
  completed with zero timeouts/zero-wait halves; copy-vs-DFE coherence and
  picture stability still need the live demod run when the G2 is reconnected.
- **Hook binary:** the AMT-context guard keeps the freestanding hook text-only
  (3212 B, no `.bss`).

## 2026-12-21 follow-up: clipped-sync reconstruction gives a live 240-row picture

**Device:** Goggles 2 (`e3t_zv900`, build `10.00.81.84`), Pigeon `2ca3:5002`,
volatile LK mode-0 boot. **Methods:** LIVE on the unit, plus OFFLINE replay of
a 32-half ring capture through the current host demod. This is the OpenDJI
Pigeon path (not Tinkerglass).

- **Root cause of the noisy/partial fields (LIVE / OFFLINE):** in SEARCH mode
  the DFE 10 MHz channel filter passes active video and blanking, but the
  most-negative FM deviation at each H-sync tip (`~5 MHz` below blanking)
  falls outside the passband: the IQ amplitude there drops to noise (~2 % of
  active) and its atan2 phase is random. The host demod therefore loses H-sync
  (a 32-half clean-state capture decoded with `hsync=327`, `rows_last=220`,
  `snr_db=4.6`; earlier captures had `hsync=111`, `rows_last=205`, `lock=0`).
- **SEARCH mode does not follow the patched nf tables (LIVE):** the blanking /
  front-porch frequency in clean captures stayed at `-1.90..-1.96 rad/sample`
  across images built with `--freq` 5786, 5794, 5796, 5798, 5801 and 5804,
  both with and without `--lock-all-tables --lock-5g8-search`. The missed
  X164 5.8 GHz table at `0x0DE936..0x0DE944` was also patched in `v16`
  (`--freq 5802`) with no meaningful shift (`-1.90` vs `-1.94 rad`). Sending
  the DSP RX-config message `0x1d` from a bench hook in SEARCH (`CMD_APPLY_CFG`
  relaxed to accept the `0x7fff` SEARCH context) kept the CP alive in state 7
  but switched the DFE to an AMT-like bursty output (~25 % dead gaps with a
  2400-sample period), so that path is not usable for continuous video.
- **Fix: reconstruct the clipped sync tip in `pigeon_iq_tx.c` (LIVE / OFFLINE):**
  `convert_half_to_fms8()` now computes a per-half reference peak (max
  `|I|,|Q|` over every 8th 32-bit IQ8 word, valid when `ref >= 16`). Samples
  with both `|I|` and `|Q|` below `30 %` of that reference are treated as the
  clipped sync tip: the absolute phase is extrapolated with a fixed negative
  step `SYNC_DIFF_Q8 = 146` (`-110` signed Q8, about `-2.72 rad/sample`)
  instead of using the noise-corrupted atan2 phase. On the 32-half capture
  (`v16_good32.bin`), the raw IQ8 path gave `frames=2 hsync=327 vsync=3
  rows_last=220 lock=1 color=1 snr=4.6`, while the reconstructed phase8 path
  gave `frames=2 hsync=743 vsync=3 rows_last=240 lock=1 color=1 snr=1.2`.
  The 640×360 canvas decoded from live data now shows a recognizable scene
  instead of the previous H-sync noise band.
- **Live end-to-end result (LIVE):** `v9` image (`--freq 5801
  --lock-all-tables --lock-5g8-search`), original hook, rebuilt
  `pigeon_iq_tx` with `600 budget=6`, and host `pigeon_sdr_daemon --ntsc
  --freq 5802` produced `halves=4800 dt_ms=27653 kBps=3999 ovr=0 zw=79` on
  Pigeon and `locked=1 color=1 rows=238-240 snr_db=21-29 dB` in
  `analog.status` / daemon log. A pulled `sdr-canvas.shm` snapshot (`seq=3306`,
  `mode=1`, `freq_mhz=5802`, `signal_db=29`) held a clean 640×360 scene.
- **Remaining instability (LIVE):** CP SEARCH still cycles between a strong
  gain state (`pk=4095`, clean 240-row picture) and a low-gain/no-signal state
  (ring amplitude ~3.6, daemon `locked=0 rows=0`) on ~10-30 s timescales. This
  was reproduced with a single `pigeon_iq_tx` process and `ovr=0`, so it is
  not a ring overrun or host throughput artifact; the search AGC/gain switch
  is still unidentified. Wall-clock daemon `fps` is 1-9 while streaming at
  `budget=6` (~4 MB/s paced hook, ~0.26× real time), and the host demod caps
  consumption near 4-6 MB/s. Pigeon CP also resets/reflashes stock every few
  minutes and needs a fresh LK bringup.
