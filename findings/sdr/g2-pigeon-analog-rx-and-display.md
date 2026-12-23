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


## 2026-12-22 follow-up: AMT alternating-block artifact, SEARCH_REQ control and X164 image map

**Device:** Goggles 2 (`e3t_zv900`, build `10.00.81.84`), Pigeon `2ca3:5002`,
volatile LK mode-0 boot. **Methods:** LIVE CP-hook and AP `/dev/mem` captures on
the unit before the host G2 USB disconnected at 01:12 CET; STATIC analysis of
`cp_X164.bin` and `cp_RTOS.bin` afterwards. The host G2 (`987654321ABCDEF`)
did not re-enumerate; the v24 hook/tooling below is prepared but not live-tested.

### AMT writes alternating 1200-sample blocks; the frozen blocks are stale SEARCH data (LIVE)

The earlier 2026-12-17/21 AMT description of a continuous, gain-controlled
RXDFE stream is **DISPROVEN as an interpretation of that buffer** under the
tested `set=3,id=0x12` mode-3 path:

- With a cache-invalidating CP snapshot (`v23_snapinv`, `fastprobe snap`) and
  with an independent AP `/dev/mem` dump (`pdump`), two AMT snapshots of the
  same 1 MiB region (`0xFAD40000..`) differed only in alternating
  1200-sample blocks (`0x12C0` bytes): 107 of 213 blocks updated, 106 were
  byte-identical, including blocks outside the two `0x2D000` RXDFE buffers.
- The frozen blocks held the last SEARCH IQ before AMT entry: in fresh boots
  they had FM-like amplitude ~135 or ~4200 with phase-difference median about
  `-1.0 rad`, while the live blocks were low-level noise (~14–22 mean
  magnitude). Changing the CP gain context through `pigeon_amt_rx cfg` did not
  change the frozen blocks and shifted the live blocks only slightly.
- A block outside the active SEARCH buffers was unchanged from SEARCH to AMT
  while other blocks in the same contiguous range alternated live/frozen. This
  is a DMA/DFE addressing pattern of the RF-cert/AMT mode, not a coherent
  3 ms analog stream. Earlier `pk≈100–180`/`pk≈4095` AMT observations and the
  banded canvas are explained by copying a mix of stale strong SEARCH blocks
  and live noise blocks; they are **SUPERSEDED** for AMT gain/picture claims.
  SEARCH mode, where the entire active buffer updates, remains the usable
  contiguous-IQ path.

### CP `SEARCH_REQ` (`set=1,id=0x3f`) gives direct sweep control (LIVE)

The CP dispatcher passes the buffer starting at the command id to handler
`0x102150ec`, so the handler reads payload byte 0 (`buf[1]` as mode). Sending
the 2-byte payloads with `pigeon_dmi_cmd 1 3f <payload>` after stopping
`dji_hdvt_gnd`:

| Payload | CP action | X164 / IQ result (LIVE) |
|---|---|---|
| `0000` | mode 0: `0x10213ca8(1)`, sends type 101 | does not restart a stopped X164; while sweeping, cycle continues |
| `0100` | mode 1: sends type 96 action 2 | restarts the 5-state SEARCH sweep from a stopped X164 |
| `0200` | mode 2: `0x10214e5c`, sends type 97 and sets state | X164 stops; `fastprobe sample` is constant and two snapshots 0.4 s apart are byte-identical (DMA frozen) |
| `0300` | mode 3: sends type 96 action 0 | sweep remains active when already searching; behavior from stopped X164 not yet tested |

- The SEARCH amplitude sequence is five discrete gain states repeating in
  ~1 s: peak samples approximately `3–5`, `30–60`, `210–370`, `940–1010`,
  `4095` (strong-state snapshots mean magnitude ~850 and ~4215 at the same
  carrier offset and FM modulation; the strongest is clipped). The CP→X164
  ring (channel 20) is static during the cycle, so the five-state sweep is
  generated inside X164 after its initial SEARCH configuration, not by
  per-state CP messages. The captured type-85 records in the ring dump were
  historical DMI forwardings, not a per-state timer (see below).
- Sending raw DMI `set=1,id=0x3f` works only while `dji_hdvt_gnd` is stopped
  and the local command device is free. Earlier tests with payloads `0000`,
  `0002`, `0001` all had payload byte 0 = `00` and therefore only exercised
  mode 0.

### Ring20 type-85 records originate in a DMI forward, not a CP sweep timer (STATIC)

The `r20.bin` dump contains 18 identical 44-byte entries with type `0x55` at
`ring+8` and a 28-byte payload whose first byte is `09` and whose byte 4 is 0.
They are not CP-generated per-state traffic:

- CP DMI dispatcher `0x101a0978` maps command id `0x4b` (secondary table entry
  `0x101a0b10` → `0x101a11d0`/`0x101a11d4`) to `0x101dec38`, which allocates a
  52-byte type-85 message and copies 28 bytes from the DMI command payload
  (`buf+1`) into the message.
- The only other producer of that message layout is `0x101df040`; it fills a
  28-byte struct with non-zero fields (`2/2/1`, `3000`, `1280`, `720`, `10`),
  so it does not match the captured all-zero payload except byte 0.
- In `dji_hdvt_gnd`, `0xdc52`/`0xdc5c` sends set 3, id `0x4b`, length 28 from
  the event handler around `0xdb6c`. Its payload puts
  `(u16)0x25a08(0x57)` at bytes 0–1 and a mode byte (0 or 2) at byte 4.
  `0x25a08(0x57)` returned 9 on the captured unit, matching the ring payload.
  Thus the type-85 entries were hdvt-driven forwards; with `dji_hdvt_gnd`
  stopped during the SEARCH_REQ tests no new ring20 entries appeared, and the
  `0x4b` path is not the source of the five-state gain cycle.

### CP staged X164 image addresses are not live X164 memory (STATIC)

The CP hook's `g_x164_nf_spans` addresses (`0x128E292C`, `0x128ECAB8`,
`0x128ECBE4`, `0x128ECC3C`, `0x128ECC46`, `0x128ECDC4`, `0x128EF7C8`) are CP
virtual addresses inside the staged packed X164 image chunk loaded at
`0x12804000` (cp.img chunk `X164`, size `0xF31E0`). Subtracting the chunk base
maps them to `cp_X164.bin` file offsets `0xDE92C`, `0xE8AB8`, `0xE8BE4`,
`0xE8C3C`, `0xE8C46`, `0xE8DC4`, `0xEB7C8`, i.e. X164 record addresses
`0x1163EEEC` and `0x116D72F8..0x116D7604`/`0x116D9FA8`. Those CP writes
modify the staged image blob, not the running X164 external memory at
`0x116...`; this explains why the live 5804 vs 5826 MHz `CMD_SET_NF` test
showed no change without proving private-TCM caching. Live X164 memory changes
need a type-26 debug write or an image reload.

### X164 image record map and dispatch table (STATIC)

`cp_X164.bin` is not a flat image: it is a sequence of 32-byte record headers
`{u32 type, u32 size, u32 load_addr, ...}` followed by `size` bytes, plus a
trailing zero padding block. Parsing it gives:

| Type | Load address range | Contents |
|---|---|---|
| 1 | `0x00000000..0x0003fb60` | program memory (64 records, last size `0xb60`) |
| 1 | `0x11400000..0x11456440` | external/overlay code (87 records) |
| 1 | `0x12800000..0x128002c0` | boot/config data (1 record) |
| 2 | `0x00001a00..0x0000e3c0` | internal data records |
| 2 | `0x11604e40..0x11645340`, `0x116d3700..0x116db800` | external data, strings, tables, handler trampolines |
| 2 | `0x118ff000..0x118ff0a0`, `0xfac62000..0xfac67fe0` | assert/debug and RF tables |

- The external data pointer table at `0x116d7d64` (615 entries, default
  `0x11420a7a`) is indexed by CP→X164 message type. Non-default indices match
  the CP senders: type 26 → `0x114201bc`, type 29 → `0x114200a2` (shared with
  18/19), type 85 → `0x1142083e`, type 96 → `0x11420932`, type 97 →
  `0x11420976`, type 101 → `0x11420954`; handler entries are short call
  trampolines (e.g. type 96 calls `0x1141B050`, type 97 calls `0x1141B2D4`).
  CEVA-X SDK decoding covers only ~15 % of X164 cells, so full handler
  semantics remain STATIC-partial.
- The earlier candidate AGC tables at file offsets `0xE6DE0`/`0xE6E30` and
  `0xE7790`/`0xE77F4` map to X164 addresses `0x116D5660`/`0x116D56B0` and
  `0x116D5FF0`/`0x116D6054`, next to the strings `agc can't get fine` and
  `agc index out of range.` Zeroing those tables in v21b did not change the
  SEARCH gain-state cycle, so they are not the active sweep control under the
  tested image.

### Prepared CP/X164 control paths for the next live session (STATIC)

- **CP debug write → X164 type 26:** CP handler `0x1019efb8` for
  `set=3,id=0x07` writes CP memory only when `processor_source == 0`; for any
  nonzero source it calls `0x1019c4c0`, which allocates a 36-byte type-26
  message whose payload at object `+24..+35` is
  `u32 addr, u32 value, u16 source, u16 data_type`
  (`1019c4c0` reads `addr` at `buf+1`, `value` at `buf+5`, `source` at
  `buf+9`, `data_type` at `buf+10`). Type 26 has dispatch-table handler
  `0x114201bc`, so an X164 memory-write path is plausible; it has not been
  live-tested and must be tried on a safe scratch address first. CP has no
  matching X164 data-read request: debug read `0x1019eed0` only acts when
  `processor_source == 0`, and the remaining CP→X164 senders are requests/acks
  rather than a memory-read API. Readback must therefore be behavioral (RX
  stream/peak or X164 log) rather than a direct X164 read.
- **Watch/select path (STATIC verified):** `set=3,id=0x40`
  (`SELECT_UAV_REQ`) handler `0x102152a0` copies 23 payload bytes into
  `ctx+0xaa`, takes payload bytes 0–3 as a 32-bit frequency descriptor
  (`0x10211320` is an identity stub), takes payload byte 5 as the watch-mode
  flag (`0x101d6e10` writes `ctx+0x22016`), and calls
  `0x102149d8(ctx, freq, 1)`. In `0x102149d8`, when the watch flag is 1 it
  builds a 24-byte type-96 payload with action byte `payload[10] = 3`, stores
  `ctx+0x2c = freq`, and calls `0x10211458(ctx, 5)`. It returns early without
  sending if the current descriptor differs from the supplied one, CP state
  (`ctx+0xe8`) is not 7, or when `0x10211468(ctx)`/timer checks hit the special
  watch hold paths (`==5` or `==3` with `<600` timer). Calling this path with
  the current descriptor, or forcing the flag from the hook, is the first live
  test for a non-scanning watch mode that may hold gain instead of cycling.
- **v24 hook (prepared, untested):** `/tmp/opencode/hook_v24.bin` (2944 B,
  stripped from 4092 B to fit the 4 KiB hook area) keeps PEEK32, BURST/STREAM,
  STREAM_7M68, PEEK_FAST, SAMPLE_PEAK (now invalidates each sampled cache line
  before reading), SNAP and POKE32, and adds `CMD_CALL` (14), `CMD_WATCH` (15,
  sets watch flag and calls `0x102149d8` on the current frequency), and
  `CMD_DBG_WRITE` (16, builds the 12-byte buffer at `buf+1..buf+10` and calls
  `0x1019c4c0` for type 26). Built into `pigeon_analog_v24_tools`;
  `fastprobe_v24` exposes `wa`, `ca` and `g` commands. Not run on hardware
  because the G2 host USB disappeared during bringup.
- **Next live checks:** (1) read `0x128E292C` (staged X164 image) and
  `0x116D5FF0` / `0x11604E40` through the CP hook to confirm which ranges are
  mapped in CP VA; the former is the staged blob, the latter would indicate
  direct shared-memory access to live X164 external data. (2) Try `CMD_WATCH`
  and `SEARCH_REQ` payload `0300` from a stopped X164, sampling peaks and
  snapshots; if watch returns without sending due to the early-return checks,
  retry after the CP state timer changes or call `0x102152a0` with the current
  descriptor. (3) Try `CMD_DBG_WRITE` with `processor_source` values 1–? on a
  stopped-buffer location or known X164 external-data scratch word and verify
  behaviorally (RX state/log). (4) If a held continuous state is found, run the
  daemon + `pigeon_iq_tx` end to end and record the stable canvas.
## 2026-12-22 follow-up: runtime X164 code injection, verified ISA forms and CPM checks

**Device:** Goggles 2 (`ZV900`, `e3t_zv900`), Pigeon `2ca3:5002`, build
`10.00.81.84`, volatile LK mode-0 boot with the v24 tooling. **Methods:** LIVE
on the unit at the bench; STATIC where noted. The host G2 USB detached during
the final DMA test, so the remaining live checks are pending reconnection.

### Runtime type-26 injection into the X164 external cave (LIVE)

- **CP watch trigger sends type 96 action 3:** `0x10211458(ctx, n)` only stores
  `n` into `ctx+0xdb` when `n < 6`; calling it with `2` clears the hold value
  before `CMD_WATCH` (`wa`, hook command 15) sets the watch flag and calls
  `0x102149d8`. With the watch flag set, `0x102149d8` builds a 96-byte type-96
  message with action byte 3 and sends it. Live, this trigger repeatedly
  restarted the X164 five-state SEARCH sweep after `SEARCH_REQ` mode 2 froze it
  (`fastprobe sample` peaks changed across the ~1 s sweep cycle; state queries
  showed `0x101d6328()=1`, watch flag `0x101d6e5c()=1`, `ctx+0xdb=5`).
- **Cave execution works:** type-26 debug writes (`fastprobe g <addr> <word> 1 0`)
  fill the zero-filled external-data cave at `0x116db000` with memory-order
  32-bit words assembled by `cevax.assemble(..., layout="line")`, and patching
  the type-96 dispatch entry `0x116d7ee4` to `0x116db000` redirects the type-96
  message to the cave. A cave payload that ends with a branch to the original
  wrapper `0x11420932` restarts the sweep and leaves Pigeon alive; this was
  repeated on fresh boots and across sequential triggers. The original handler
  stub at `0x11420932` calls `0x1142398a` and tail-branches to the shared
  epilogue `0x11420A7A`.
- **Return rule (LIVE):** injected code must finish by branching to the normal
  type-96 wrapper `0x11420932`. Ending the cave in `SQ.ret` (`0x3C1F`) reset
  Pigeon, and jumping directly to the shared epilogue `0x11420A7A` stopped the
  sweep but left subsequent injected type-96 triggers ineffective until a
  fresh bringup (even after re-patching the dispatch entry and rewriting the
  cave, and even when `A.S.copy a9,a0` / `SC.mov r4,r0` were run first). The
  wrapper's call to `0x1142398a` therefore likely updates message/queue state
  required for later injected triggers (HYPOTHESIS); until that is understood,
  always tail-branch to `0x11420932`.
- **Cave safe extent is about `0x80` bytes (LIVE):** 16-byte branch-only stubs
  written and executed at `0x116db010`, `0x20`, `0x40`, `0x50`, `0x60`, `0x70`
  all restarted the sweep and kept Pigeon alive; a 64-byte conditional payload
  at `0x116db040..0x116db07f` also worked on a fresh boot. In contrast, stubs
  or payloads at `0x116db080` and above failed to restart the sweep and were
  followed by Pigeon reset/crash in repeated tests (`0x80`, `0x100`, `0x200`,
  `0x280`, `0x300`, `0x400`, `0x480`; one `0x380` result is not trusted because
  it may not have exercised the cave). The packed image is zero from
  `0x116db000` through `0x116db6ff` (record `0x116da700..0x116db700`), so the
  upper bytes are probably used by X164 runtime BSS/stack (HYPOTHESIS). Keep
  injected payloads at `0x116db000` within `0x80` bytes (8 sixteen-byte lines).
- **In-place cave rewrites can execute stale code (LIVE):** writing a
  restart payload at `0x116db000`, running it, then overwriting the same address
  with a stop payload and triggering again produced a restart on one boot,
  consistent with cached external-code lines; other boots fetched the new
  code. Eviction was not characterised. Use a fresh bringup (or a verified
  cache-bypassing procedure) before relying on a rewrite at an already-executed
  cave address.
- **Trigger recipe:**
  ```sh
  /tmp/fastprobe g 116db000 <word> 1 0      # repeat for every 32-bit memory-order word
  /tmp/fastprobe g 116d7ee4 116db000 1 0   # type-96 dispatch entry -> cave
  setprop ctl.stop dji_hdvt_gnd; sleep 0.2
  /tmp/pigeon_dmi_cmd 1 3f 0200 >/dev/null 2>&1
  /tmp/fastprobe ca 10211458 110e9964 2; /tmp/fastprobe wa
  ```
  `ca 10211458 ... 2` resets a previous watch hold (`ctx+0xdb`); if it is not
  cleared, later `wa` calls can take the hold paths in `0x102149d8` and send
  another DMI/type instead of a fresh type-96 action-3 message.

### X1643 instruction forms verified live (LIVE)

All forms below were executed from the cave and checked with a conditional
branch to `0x11420932` (sweep restart) versus `0x11420A7A` (stopped). The
predicate was checked with a fresh bringup for each case unless noted.

| Form | Encoding (execution order) | Live evidence |
|---|---|---|
| `SC.mov #imm,rN`, imm 0..31 | 1 cell `0x0A00 \| (imm<<3) \| N` | `#0,#1,#2,#3,#4` to r0/r1/r2 verified; e.g. `0x0A08` = `#1,r0`, `0x0A09` = `#1,r1`, `0x0A0A` = `#1,r2` |
| `SC.mov #imm12,rN` | 2 cells `[0x97B4 \| ((imm>>11)&1), ((imm&0x7FF)<<5) \| N]` | `[97B4,0401]` = `#0x20,r1` verified by CPM `0x20` write/readback; `#0x180,#0xF80,#0x5C,#0x1C,#0x24` forms execute in the cave |
| `SC.shifts{lg} rN,#imm,rN` in place | 1 cell `0x0D00 \| ((imm&0x1F)<<3) \| N` | left 1 (`0x0D08`) → 1<<1 = 2 and right 1 (`0x0DF8`) → 1>>1 = 0 both verified; left 8 (`0x0D40`) used in constants |
| `SC.adds rD,rS,rD` | 1 cell `0x0800 \| (D<<3) \| S` | `0x0801` (r0 += r1) gave 5 from 2+3 and was compared true; `0x0802`/`0x0813` used in executed code |
| `SC.mov rX,rY` / `rX,gM` / `gM,rX` | 1 cell `0x0E00 \| (D<<4) \| S` with g/r selectors | `r1→r0` (`0E01`), `r0→r1` (`0E10`), `r2→r0` (`0E02`), `r0→r2` (`0E20`), `r4→r0` (`0E04`), `r0→g1` (`0E90`), `g1→r0` (`0E09`) round-trips verified |
| `SC.cmps{eq\|neq} rN,#imm,prg0` | 1 cell `cond \| 0x10 \| N \| (imm<<7)` (eq `0x00`, neq `0x20`; 4-bit signed imm) | eq/neq 0 for r0/r1, eq 1 (`0x0090`), eq 3 (`0x0190`), eq 5 (`0x0290`) verified true; false cases verified with r0=0 vs #1 and r0=0 vs #0 |
| `SQ.brr{t} label,?prg0` / `SQ.br{t} addr,?prg0` | short 2-cell / absolute 4-cell; predicate low 5 bits (`prg0=0x14`, always `0x1F`) | conditional short and conditional absolute branches verified (true path restarted sweep, false path stopped); unconditional branches to `0x11420932`/`0x11420A7A` verified |
| `SC.out{dw,cpm} g1,(r1)` | 2 cells `[0x97B9,0xA029]` | CPM `0x20`/`0x1C` write/readback verified |
| `SC.in{dw,cpm} (r1),g1` | 2 cells `[0x97B8,0xA121]` | CPM `0x20`/`0x1C` write/readback verified |

- **No NOP scheduling was needed for the tested forms (LIVE):** back-to-back
  one/two-cell instructions in the same 16-byte line worked with zero NOPs for
  mov→cmp, register overwrite, shift→cmp, two movs→adds→cmp, and CPM
  out→in→move. Payloads can be packed 8 cells per line; multi-cell instructions
  are placed at the end of the line by the line layout. `LS0.st`/`LS0.ld`
  encodings (`0x5405`, `0x5009`) were used in executed payloads but their
  internal-memory effect was not independently read back.

### CPM and data-DMA checks (LIVE / HYPOTHESIS)

- **CPM `0x20` and `0x1C` are writable and readable (LIVE):** writing value 3
  with `SC.out{dw,cpm} g1,(r1)` and reading it back with
  `SC.in{dw,cpm} (r1),g1` compared true for both `0x20` and `0x1C` (with four
  NOPs around the CPM ops, and for `0x20` also with zero NOPs). The program-DMA
  source register `0x08` did not return the written value in the same test;
  its readback semantics are unresolved.
- **Type-26 writes to AP shared memory are verified (LIVE):** writing
  `0x11223344` to `0x0F801F00` via `fastprobe g` and reading it with
  `/tmp/pdump` on Pigeon AP returned `44 33 22 11` exactly, so that shared
  address is reachable by the type-26 handler.
- **Data-DMA attempt did not update shared memory (LIVE negative under tested
  assumptions):** using the N3-SDK-derived data-DMA map — CPM `0x1C` =
  external `0x0F801F00`, CPM `0x20` = internal `0x18000`, a store of
  `0x12345678` to internal `0x18000`, then CPM `0x24` = control `0x5C000004`
  (internal→external per N3) and separately `0x1C000004` (opposite direction) —
  the 0x70-byte cave payload executed and tail-branched to `0x11420932`
  (sweep restarted, Pigeon alive), but the `0x0F801F00` word remained
  `0x11223344`. The cause is still open: possible `0x24` control/status
  encoding, external-address translation for AP DDR on the X164 bus, internal
  address/store validity, or a missing enable/register. CPM `0x24` itself was
  not independently read back. A direct `SC.out{dw,cpm} r0,(r1)`
  (`[0x97B9,0xA020]`) form was not verified; the working tests used the g1
  operand form above.
- **Next live checks:** (1) confirm `LS0.st`/`LS0.ld` at a known internal RAM
  address by storing a small value, loading it back and comparing; (2) verify
  `SC.out r0,(r1)` by reading back with `SC.in (r1),g1`; (3) test `0x24`
  readback and probe alternative data-DMA control bits or external bus
  addresses for AP DDR `0x0F801F00`; (4) once readback/write works, dump the
  X164 internal/external data across the five SEARCH gain states, identify and
  pin the AGC state, then run `pigeon_iq_tx` + `pigeon_sdr_daemon` for ≥60 s.

## 2026-12-23 follow-up: direct X164 LS0 access, safe dumps and SEARCH-state snapshots

**Device:** Goggles 2 (`ZV900`, `e3t_zv900`), Pigeon `2ca3:5002`, build
`10.00.81.84`, volatile LK mode-0 boot with v24 tooling. **Methods:** LIVE on
the unit at the bench; STATIC where noted. The host G2 USB disconnected before
the next live follow-up, so the remaining checks are pending reconnection.

### Direct X164 external-memory load/store and loop forms (LIVE)

- **Direct `LS0.st/ld` external access works from the cave (LIVE):** the
  verified X1643 word encodings are
  - `LS0.st{dw} rS,(rP)` = `0x5400 | (P<<4) | ((S&7)<<1) | 1`, with the
    post-increment form `(rP)+` adding `0x80`; `gS` store base `0x5600`;
  - `LS0.ld{dw} (rP),rD` = `0x5000 | (P<<4) | ((D&7)<<1) | 1`, with `(rP)+`
    adding `0x80`; `gD` load base `0x5200`.
  A live store through `LS0.st` to the shared marker `0x0F801F00` changed it
  to `0x12345678`, and a live `LS0.ld` from the same address returned the
  stored value. Post-increment and the split g/r load/store forms were
  checked with pattern/sentinel tests; earlier N3-derived encodings were
  wrong for X1643 and are superseded.
- **Additional scalar forms verified live:** `SC.adds rD,rS,rD` is
  `0x0800 | (D<<3) | S`; `SC.cmps{eq|neq} rN,#imm,prg0` is
  `cond | 0x10 | N | (imm<<7)` (`eq = 0x00`, `neq = 0x20`). Branches placed
  at the end of a 16-byte line execute correctly, including finite copy loops;
  the cells following a branch in the same line execute on fall-through.

### Working memory payloads and X164 state coverage (LIVE)

- **Safe MB_OUT dumper (`x164_dump_mid.py`, 7 lines / `0x70` bytes):** a
  3-level 7-word copy loads the source address from shared `0x0F801F00`,
  preserves `r4` and `g0`, uses `g1..g7`, and copies exactly 2401 words
  (9604 bytes) to `0x0F801F00..0x0F804484`. Dozens of triggers and repeated
  captures left Pigeon and the hook healthy.
- **Ring-base dumper (`x164_dump_fast.py`, 8 lines / `0x80` bytes):** a
  4-level 7-word copy copies exactly 16807 words (67,228 bytes) from the
  configured source to ring base `0x0F000000`. One sentinel/count test was
  exact and left Pigeon healthy, but repeated use sometimes correlated with
  Pigeon death; it remains less reliable than chunked MB_OUT captures.
- **Smaller copy (`x164_dump_safe.py`):** 3-level 4-word payload copies 1372
  words (5488 bytes) and was verified exact after preserving `g0`.
- **Single-word writer (`x164_write.py`):** config at `0x0F801F00` word0 =
  target address, word1 = value; preserves `g0`/`r4` and uses `g1` as a
  temporary. Writes to external `0x0F80F000` and internal `0x1000` both
  persisted.
- **Return/register rule:** injected payloads must tail-branch to the normal
  type-96 wrapper `0x11420932`. They must preserve `r4`, `a9`, and especially
  `g0`; clobbering `g0` hangs X164/hook/type-26 handling. `g1..g7` and
  `r0..r3/r5..r7` were clobber-tested safe with health checks.
- **X164 internal data range:** runtime nonzero data extends to about
  `0xfffc`; reads/writes above `0x10000` (for example `0x18000`) return or
  remain zero. The populated internal data records cover
  `0x1a00..0xe3c0`. Above `0x10000`, the internal data range tested as zero.
- **CPM scan across gain states:** reading CPM registers in contiguous groups
  (five bases `0x00/0xc4/0x188/0x24c/0x310`, 49 registers per group, covering
  `0x00..0x3d0` step 4) gave identical values at the strong and weak3 SEARCH
  peaks. Writing/reading back CPM `0x1c` and `0x20` works, but the high bits of
  the CPM address register are masked when read back (for example writing
  `0x0F800000` returned `0x09800000`, and writing `0x5C000000` to `0x24`
  returned `0x58000000`). X164 stock code does not use the N3-style data-DMA
  registers, so the earlier data-DMA negative result remains unresolved and is
  not used for captures.
- **Clean internal snapshots:** using the MB_OUT dumper at frozen SEARCH peak
  bins (`strong`, `mid`, `low`, `weak10`, `weak3`, with repeated
  `strong2`/`weak10b` capture), region files were collected for starts
  `0x0000/0x1a00/0x3f84/0x6508/0x8000/0xa584/0xb000/0xd000/0xf584` and
  health-checked good. External data at `0x116d3700`, the larger external data
  region at `0x11604e40..0x11645340`, the `0xfac62000..0xfac67fe0` workspace
  and CP RX context at `0x110563b8` (length `0x22000`) were also captured.
- **What the snapshots showed:** no obvious 5-state index/control variable was
  found in the captured X164 internal RAM, CPM registers, external data or the
  captured CP RX context. Most differing words tracked timers, stack/pointers
  or demodulator state. Stable state-dependent fields included:
  - `0xB28C/290`, `0xB368/36C`, `0xB444/448`, `0xB520/524`, `0xB5FC/600`,
    `0xBEDC` and `0x3A98`, `0x8D40/8D44/8D48` repeated 16-bit values
    (`0x000A` at strong/mid/weak10, `0x0028` at low, `0xFFEC` at weak3);
  - `0xB32C/408/4E4/5C0/69C` paired values `0x1010 | (value+7)`
    (`0x10100011`, `0x1010002F`, `0x1010FFF3`);
  - `0x7620/7670/888C` values `0x0E/0x16/0x45`; `0x5714` `0xE4` vs `0x36`;
    `0xD000`-region `0xDDD4`/`0xE4E2` flags; and external
    `0xfac664b0` `0x0A42` vs `0x0A00`;
  - the larger external region also had stable changes at
    `0x11612c80/8c` (`0x4100` vs `0x4101`), `0x11612cbc/cc8`
    (`0x4704` vs `0x4714`), `0x1163ad34` (`0x2860` vs `0x2862`) and
    `0x1163d2xx`/`0x1163dbxx` stack/pointer-like words.
  These look like derived AGC/filter/DC state rather than a proven sweep
  control; repeated strong/weak10 captures could differ in the `0x3A98`-style
  arrays, and the coarse peak bins may still mix transition samples, so a
  missing high/transition state cannot yet be ruled out.
- **CP context correction from static code:** the earlier CP dump started at
  `0x110563b8` (`0x101d62dc()` result) and covered `0x22000` bytes, ending
  just before its per-core tail at `0x110783b8` (`+0x22000`, including the watch
  flag at `+0x22016` and state byte at `+0x220e8`). The SEARCH_REQ and
  SELECT_UAV_REQ handlers actually receive the separate static context
  `0x110e9964` (`0x102146bc()`/literal `0x10213fb0`), which lives in the CP
  address space and has not yet been dumped across SEARCH states. The
  `0x110563b8` RX-config fields were static across strong/weak3, but the
  CP-side search state/timers at `0x110e9964` and the tail at `0x110783b8`
  remain open checks.
- **Timing/health:** hook `fastprobe sample` latency is about 80 ms per call
  (`sample 60 5000` took 4.78 s); the sweep cycle is about 1 s with coarse
  peak clusters at roughly `3–5`, `30–60`, `210–370`, `940–2160` and `4095`.
  Pigeon stayed alive for >60 s under repeated safe MB_OUT captures. Stopping
  `dji_hdvt_gnd` alone did not reset Pigeon; bringup/init occasionally needs a
  retry.
- **Next live checks:** capture all five peak bins including the `940–2160`
  high bin and repeats; dump CP `0x110e9964` and `0x110783b8` across states;
  test a type-101 dispatch trigger (`0x116d7ef8`, wrapper `0x11420954`) to
  snapshot the running sweep without mode-2 freeze; exercise real
  `SELECT_UAV_REQ` (`set=3,id=0x40`) payloads with watch flag 0/1 and the
  current frequency descriptor; then run `pigeon_iq_tx` +
  `pigeon_sdr_daemon` for ≥60 s once a held gain state is found.

## 2026-12-23 offline follow-up: AGC gain-field candidates in saved snapshots

**Device/build:** same Goggles 2 (`ZV900`, `e3t_zv900`), Pigeon `10.00.81.84`
as the section above; **method:** offline re-analysis of the saved LIVE
internal snapshots and static comparison with the external
`jesuslg123/dji-goggles-v2-analog` Goggles V2/WM150 reference repository
(`EXTERNAL`). The host G2 was still disconnected during this pass, so no new
live write or readback was performed.

- **G2 AGC gain tables (`STATIC`):** our `cp_X164` image contains two adjacent
  59-entry `int16[4]` tables at `0x11608dec` and `0x11608fc4` (the second starts
  at table-1 entry 59), each entry formatted as
  `{gain_dB (-46..+12), lna_idx, tia_idx, pga_idx}`. This matches the shape of
  the WM150 tables documented at `0x11610c74`/`0x11610e4c` (`EXTERNAL`), but
  the addresses and mappings are build-specific and must not be treated as
  identical.
- **Gain-like internal fields (`STATIC` re-analysis of LIVE snapshots):** inside
  each snapshot run, the only 16-bit fields that tracked the same value for all
  states were repeated signed values `+40` (`0x0028`), `+10` (`0x000a`) and
  `-20` (`0xffec`). They appear in several structures that are all zero in the
  static image (BSS-like runtime state):
  - fifteen `0x40`-byte records starting at `0x33a0`, one value at record
    `+0x12` (`0x33b2`..`0x3732`);
  - fifteen 6-byte-stride entries at `0x3a9a`..`0x3aee` (the 6-byte stride
    matches the WM150 auxiliary table stride, `EXTERNAL`);
  - two 4×`s16` arrays at `0x3d8e`..`0x3d94` and `0x3dac`..`0x3db2`, next to
    eight `u32` values at `0x3d5c`..`0x3d7c` and four `s16` values at
    `0x3d84`..`0x3d8a` that also vary with state; this block is a candidate
    live AGC state area (HYPOTHESIS: analogous in role to WM150
    `0xF8004220..0x4284`, but our G2 `0x4220` block is static constants and the
    layout differs);
  - three RF-config-like records with `0xac` stride at `0x8d00`/`0x8dac`/`0x8e58`,
    each with a 4×`s16` field at `+0x42` (`0x8d42`..`0x8d48`, `0x8dee`..`0x8df4`,
    `0x8e9a`..`0x8ea0`);
  - five RF-config-like records with `0xdc` stride at `0xb280 + 0xdc*n`,
    `n=0..4`, each with a 4×`s16` field at `+0x0c` (`0xb28c`..`0xb5fc`). Each
    record also carries a frequency-like `u16` at `+0x02` (observed `0x0a42`
    = 5812 MHz and `0x0a00` = 5746 MHz using the Band-4 conversion in
    `pigeon_patch_analog.py`), a `0xf000` word at `+0x08`, and a paired `u32`
    at `+0xac` equal to `0x10100000 | ((gain+7) & 0xffff)`:
    `0x10100011` (+10), `0x1010002f` (+40), `0x1010fff3` (-20);
  - descriptor-like structures at `0xbec0` (two gain entries at
    `0xbedc`/`0xbede`, `0x0a42` near `+0x04`) and `0xe4c0` (two gain entries at
    `0xe4e4`/`0xe4e6`, `0x0a42` at `0xe4e2`, and `0xfad5e000`/`0xfadb8000`
    pointer-like words); the latter is a candidate analogue of the WM150 IQ
    descriptor at `0xF800E4C0`, with different field offsets.
- **Correction to the earlier snapshot summary (`STATIC`):** the previously
  listed `0x8D40/8D44/8D48` values mixed runs and were off by two bytes; the
  actual 4×`s16` fields are at `0x8d42` onward and are repeated in the three
  `0xac`-stride records. Freeze-peak bins did not map deterministically to a
  gain value across separate capture runs (for example the `r8` run had
  strong +40 / mid and weak10 +10 / low and weak3 -20, while the `rb` run had
  strong, mid and weak10 +10 / low +40 / weak3 -20). Only the three discrete
  values were consistent; the coarse freeze labels therefore cannot identify
  the AGC state without a live time series.
- **Limits and next live checks (`HYPOTHESIS`):** it is not yet proven which
  field drives the RF hardware, whether writing it persists or is immediately
  overwritten by the AGC loop, or whether only these three states exist.
  Prepared `/tmp/opencode/g2_next_live.py gain` writes the candidate groups with
  the verified `x164_write` payload for `+40`/`+10`/`-20` and samples peaks;
  the driver now first verifies a non-N3 `e3t_zv900` transport. After G2
  reconnection: run `gain` and the prepared `unfrozen`/`cpctx`/`gaps`/`select`
  checks, verify whether the AP can read internal DTCM through the
  `0xF8000000` alias, and capture time-resolved gain/peak/IQ pairs without
  mode-2 freeze. If the three states carry coherent video as in WM150
  (`EXTERNAL`), improving host demod robustness is the parallel path to forcing
  the AGC state.
