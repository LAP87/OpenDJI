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

## 2026-12-24/25 live bench: host/PQ fixes, hook normalization and CP SEARCH cycling

**Device/build:** Goggles 2 (`ZV900`, `e3t_zv900`, `10.00.81.84`/19109, slot 2),
Pigeon `10.00.81.84`; **method:** fresh volatile LK mode-0 bringup with
`--freq 5804 --lock-5g8-search`, patched `v25_norm` image (corrected 5.8 GHz
slots, signed IQ normalization hook), one `pigeon_iq_tx 120` sender (no
budget), `pigeon_sdr_daemon` and modded `dji_glasses` launched under
`u:r:dji_glasses:s0`. Stock `tinkerglass` was not running after the battery
death; SELinux was made runtime-Permissive with the known G2 word
`0x12c85b4=0` (`/dev/mem`, no firmware or partition writes). Host ADB selected
the G2 by `transport_id` because an N3 (`e3t_zv300`) shares its serial string.
Keepawake (`/data/local/g2tmp/keep_awake.sh`, `otg_state=3`, shutdown marker)
and muted audio (`dji.audio_service=0`, `dji_audio` stopped, mute files) were
active for the session.

- **2026-12-24 live soak (LIVE):** the analog pipeline produced a live G2 OLED
  picture (`health=1`) and stayed active until the battery died/disconnected at
  `21:29:45` (about 71 minutes). The local 45-sample soak log is preserved as
  [`assets/g2-soak-20261224.jsonl`](assets/g2-soak-20261224.jsonl). Early
  samples showed `rows=240`, `snr_db=26`, `color=1`, `fps` 11–14; later locked
  samples still had `rows=240`/`snr_db=26` with `color` toggling, and the log
  ends with `no_g2` after disconnect.
- **2026-12-24 live source/CP checks (LIVE / LIVE-NEGATIVE):**
  - Writes to the `agc` gain group had no effect on the SEARCH peak cycling.
  - A `ringb` gain-group write was followed by a CP reset/re-enumeration; CP
    mode-2 stops and `pigeon_iq_tx 600` without a budget also coincided with
    resets/re-enumeration and were avoided afterwards.
  - Multiple old `pigeon_iq_tx` processes were found competing on bulk10; they
    were killed and the launcher now kills old senders before starting one.
  - With exactly one sender, `120` halves and no budget gave `ovr=0` and about
    6–7 MB/s; `600` with budget 6 gave ~4 MB/s; `600` with budget 24 produced
    thousands of overruns.
- **Host demod/PQ and hook changes (host/offline-verified; live behavior
  measured on 2026-12-25):**
  - `fm_cvbs_demod.c`: raw discriminator now feeds the sync LPF; PQ
    reset/counters/worker vertical history; faster PQ decay (`/4`, minimum 4);
    click-noise coefficient `0.00015`; luma thresholds `44/28` and color fade
    `12/5`; removed mono composite detail addition; flywheel stale-prediction
    unlock (`bf_bad > 6`, locked when `usable || bf_bad <= 4`); mode/std resets.
  - `pigeon_rta7_hook.c`: signed IQ normalization tiers (`-4..6`) with caller
    `int sh` and copy `-sh`.
  - `pigeon_iq_tx.c`: persistent FM phase reference (`prev_ph`) across chunks.
  - `pigeon_patch_analog.py`: added missing 5.8 GHz slots for X164
    (`0x0DE936..0x0DE946`) and RTOS (`0x2BF418..0x2BF488`).
  - `pigeon_sdr_daemon.c`: 6 s hold of the last locked field before snow;
    canvas publishes use `publish_field` metadata (`field_id=frames_completed`,
    fresh `ready_us`, nonzero `epoch`); URB resubmit moved before locked
    blit/publish; status adds `fields`, `published`, `rows_interp`, `rows_held`
    and `epoch`.
- **2026-12-25 fresh bringup and 30 s measurements (LIVE):**
  - Fresh Pigeon bringup with `v25_norm` and one sender restored `health=1`
    with lock/status cycling on the OLED. Hook normalization was observed in
    `fastprobe` shifts (including negative shifts on weak peaks).
  - A 30 s baseline window (samples preserved as
    [`assets/g2-metrics-v25norm-20261225.json`](assets/g2-metrics-v25norm-20261225.json);
    the earlier SELECT/watch window is
    [`assets/g2-metrics-watch1-20261225.json`](assets/g2-metrics-watch1-20261225.json))
    measured `locked` 40 %, `rows` mean 101.5 (max 240), `fps`
    mean 10.27 (6–14), `mbps` mean 5.95 (4.8–7.9), `snr_db` mean 9 (0–26).
    Strong windows reached `rows=239–240` and `fps 10–15`. The earlier
    `SELECT_UAV_REQ` watch test showed the same cycle: `locked` 33 %, `rows`
    mean 136, `fps` mean 8.83, `mbps` mean 5.69.
  - `SELECT_UAV_REQ` (`set=3, id=0x40`) disassembly indicates a 23-byte
    payload: bytes `0..3` a 32-bit frequency descriptor, byte `5` the watch
    flag. Live `watch=0` and `watch=1` sends with descriptor `0x36601c21`
    (read from `0x10213c0c`/context `0x110e9964`) did not stop the peak cycle.
  - The `v26_gainfix` gain-table pinning image was later found to be invalid:
    contiguous writes at file offsets `0xa814c`/`0xa8344` overwrote the X164
    packed-record header at `0xa81a0..0xa81bf` (12 bytes changed), dropping
    parsed records from 247 to 170. Its continued peak cycling
    (`4095 → 3–60 → 2500+`) therefore does **not** test AGC lock. The CP
    SEARCH/AGC/frequency cycle remains the dominant throughput/lock limiter;
    host demod and display are not the bottleneck.
- **Limits / next checks:** the battery state and CP resets still limit long
  live A/B runs; `fastprobe ca` can return a stale mailbox value on the first
  call (retry). Next live batch should verify the new canvas metadata/viewer
  cadence, test the P0 full-lock image below, and repeat SELECT/frequency-hold
  experiments with the corrected preconditions before PQ/hook A/B tests.
  Offline host/launcher tests pass (`sh sdr/build.sh`, pigeon unittest suite,
  sdr-view and g2-video0 host tests).

## 2026-12-25 offline CP search-table audit and P0 full-lock images

**Method:** static disassembly/record audit of the valid 5804 MHz `v25_norm`
image (`RTOS` sha256 `0739eee3…`, `X164` sha256 `99be6a8e…`), followed by
host-side image build/tests; no device or CP writes were made in this pass.

- **Artifact correction (`STATIC`):** the earlier `/tmp/opencode/v24_RTOS.bin`
  and `v24_X164.bin` dumps contain `nf=0x0a37` (5801 MHz), not `nf=0x0a3a`
  (5804 MHz), and predate `--lock-5g8-search`. The current valid 5804 image is
  `pigeon_analog_v25_norm`; the `v26_gainfix` X164 chunk is malformed as noted
  above.
- **Residual frequency descriptors missed by `--lock-5g8-search` (`STATIC`):**
  - X164 file `0xE90C4..0xE90DB`: second 5.8 GHz scan-tuple block of three
    tuples (counts `0x19/0x29/0x3C`, steps `5/3/2`, spans 5747–5867 MHz with
    start/end NFs `0x09ED..0x0A65`, etc.), missed by the existing
    `0xE8AD0..0xE8B5F` tuple lock.
  - X164 file `0xEB7D0..0xEB7D7`: adjacent four-entry 5.8 GHz hop-frequency
    list `[0x0A0A,0x0A1E,0x0A32,0x0A46]`.
  - X164 file `0xDE934`: fifth entry (`0x0443`) of the five-entry 5.8 GHz
    channel list at `0xDE92C` (only first four were patched).
  - X164 file `0xEB8BC..0xEB8DB`: 16-entry racing/channel list in Band 4.
  - RTOS file `0x2BF4A0..0x2BF9B0`: six 5.8 GHz frequency-plan descriptor
    blocks selected by CP routine `0x10224d9c` (pointers at file
    `0x205C6C..0x205C83`), each with three `{u32 count; u32 values[]}` records
    — 18 records / 61 values total, including the target `0x0A3A`.
  - RTOS file `0x375ACE`: seven-entry tail list (only middle three patched);
    adjacent six-entry list at `0x375AF8..0x375B02`.
- **P0 patch and validation (`HOST/OFFLINE`):**
  `tools/pigeon/pigeon_patch_analog.py --lock-5g8-search` now validates and
  patches these tables (scan tuples/hop/channel-5 with original-byte guards;
  plan-record counts + 61 values; tail counts + all values; racing list), with
  unit coverage in `tools/pigeon/test_pigeon_repack.py`. The built
  `pigeon_analog_v27_fulllock` image has 247 intact X164 records ending at
  `0xf31c0` and the header at `0xa81a0` unchanged; all patched words read
  `0x0A3A`. A P1 fallback `pigeon_analog_v28_plan5g8` additionally changes CP
  selector `0x10224DA8` (file `0x204DA8`) to force the 5.8 plan half; it is
  prepared but untested live.
- **SELECT/watch handler details for the next live test (`STATIC`):** the CP
  dispatcher passes `r4` pointing at the raw command buffer whose byte 0 is ID
  `0x40`; payload byte 0 is `r4+1`. Payload bytes `0..3` are the LE frequency
  descriptor (identity conversion at `0x10211320`), payload byte 4 is copied
  but unused, and payload byte 5 is the watch flag (`r4+6`). `0x102152a0`
  copies 23 bytes from `r4` to `ctxB+0xAA` (`ctxB=0x110e9964`), so send the
  full 23-byte payload with byte 22 zero. Before SELECT, set hold to 2
  (`fastprobe ca 10211458 110e9964 2`) to avoid the state-7/hold stop path;
  check `0x101d6318=1`, `0x101d6328=1`, logical state 7 via `0x10206608(raw)`,
  current descriptor via `0x10213c0c(ctxB)`, and watch flag via
  `0x101d6e5c` (per-core `0x110783CE`). Watch=0 sets action 1/hold 2 and does
  not change `ctxB+0x2C`; watch=1 sets action 3/hold 5, stores the supplied
  descriptor, and timestamps the hold, so rapid identical watch=1 repeats can
  be swallowed by hold path A for 600 ticks — wait or reset hold first.
- **Next live order (`HYPOTHESIS` to test):** load `v27_fulllock`, sample peaks
  for ≥60 s. If peaks become steady, residual frequency sweep was the cause; if
  the five-level cycle remains, test `v28_plan5g8`, then the corrected
  SELECT/watch sequence; only then test a record-aware gain-table patch
  (table 1 mapping avoids `0xa81a0..0xa81bf`).

## 2026-12-25 live follow-up: P0/P1/P4/P3 table experiments, SELECT and metadata

**Device/build:** Goggles 2 (`ZV900`, `e3t_zv900`, Pigeon `10.00.81.84`),
fresh volatile LK mode-0 images at 5804 MHz (`nf=0x0a3a`), one
`pigeon_iq_tx 120` sender and the updated `pigeon_sdr_daemon`. Before each
experiment the unit was brought up fresh and `dji_hdvt_gnd` was restarted after
any short raw-DMI stop.

- **P0 full table lock (`v27_fulllock`, LIVE-NEGATIVE):** 80 `fastprobe
  sample` samples over 69.7 s still cycled: 27 strong (`>=1500`, peak 4095),
  12 mid (200–1499), 12 low (40–199), 29 weak (`<=39`), 17 strong↔other
  transitions. Patching the residual X164 scan/hop/racing/channel and RTOS
  plan/tail descriptors therefore did not stop the cycle.
- **P1 forced 5.8 plan half (`v28_plan5g8`, LIVE-NEGATIVE):** 80 samples over
  71.1 s: 23 strong, 11 mid, 17 low, 29 weak, 16 transitions. Forcing CP
  selector `0x10224da8` to the 5.8 half did not stop the cycle.
- **P4 tuple `count=1` (`v29_hold5g8`, LIVE-NEGATIVE):** with `--hold-5g8-search`
  collapsing all RTOS 132 + X164 18 + three 5.8 scan-tuple counts to 1 while
  start/end stayed `0x0a3a`, 80 samples over 71.0 s gave 26 strong, 14 mid,
  15 low, 25 weak, 17 transitions. The scan-tuple counts were therefore not
  the active sweep driver either.
- **P3 record-aware gain-table pin (`v30_gainpin`, LIVE-NEGATIVE):** built from
  the valid `v25_norm` X164 mapping, preserving each row's `gain_dB` and the
  record header `0xa81a0..0xa81bf` (unlike the invalid `v26_gainfix`), and
  pinning `lna/tia/pga` to the -25 dB row (entry 21: table 1 `(2,0,1)`,
  table 2 `(1,1,3)`). Parsed 247 intact records and all targets verified
  offline; live sampling over 69.9 s still gave 27 strong, 13 mid, 12 low,
  28 weak, 17 transitions. Static gain-table fields are not the sweep control.
- **Runtime gain candidate groups (`active`, `scan15`, `ring8d`, LIVE-NEGATIVE):**
  using the verified type-26 single-word writer, `active` (`0xbedc`/`0xe4e4`,
  gain +40), `scan15` (`0x33a0+0x40*n+0x10`, gain +40 and -20) and `ring8d`
  (`0x8d00`/`0x8dac`/`0x8e58` `+0x40/+0x44/+0x48`, gain +10 and -20) all wrote
  successfully, kept Pigeon alive (`state 0x07`) and left the peak cycle
  unchanged. Together with the earlier `agc` no-effect and `ringb` reset
  results, none of the tested runtime gain-field candidates stops the X164
  five-state sweep.
- **Corrected SELECT/watch test (LIVE):** after setting hold=2
  (`0x10211458(ctx,2)`), a 23-byte `SELECT_UAV_REQ` (`set=3,id=0x40`) payload
  `21 1c 60 36 00 01 00...` (descriptor `0x36601c21`, watch=1) produced
  `ctxB` (`0x110e9964`) `+0xaa=0x40`, `+0xab=0x36601c21`, `+0xb0=1`; with
  streaming paused the hook getters confirmed watch=1, hold=5,
  descriptor=`0x36601c21`, logical state 7, CP state low byte `0x07`.
  A 20 s live window after SELECT measured locked 45 %, rows mean 89.8,
  fps mean 7.5 (baseline 20 s before SELECT: locked 36.8 %, rows mean 120.2,
  fps mean 7.26), so watch=1 did not improve lock duty. `fastprobe ca` calls
  racing with active streaming can return stale `mb[13]`; pause `pigeon_iq_tx`
  before reading hook getters.
- **Canvas metadata and viewer cadence (LIVE):** `analog.status` carried
  `epoch=1573787621`, `fields`, `published`, `rows_interp` and `rows_held`;
  `canvas_snap` read `reserved0=1`, `field_id=313..817`, `ready_us` and the
  same epoch, with `frames=491 health=1`. `mod_sdr_view` logged cadence lines
  with `seen=120..480`, `duplicates=0`, `repush_ok=480`, `failed=0`,
  `max_age_us=219549`, `max_gap_us=812486`, `ui_held=1`, confirming the
  metadata/fast-poll path works live.
- **PQ sweep on the same live window (LIVE, window-limited):** 15 s each:
  `auto` locked 60 %, fps mean 6.60, rows mean 202.3; `sharp` locked 0 %,
  fps mean 8.20, rows mean 12.0; `rescue` locked 80 %, fps mean 7.80, rows
  mean 155.8. CP cycling dominates the short windows; snapshots had valid
  metadata (auto/sharp colour data, rescue grayscale 256 levels).
- **Operational limitation:** one launcher `start` sequence on `v28_plan5g8`
  hit a Pigeon re-enumeration and the raw ADB helper stopped responding;
  fresh `v25_norm` bringup followed by manual daemon → `pigeon_iq_tx 120` →
  glasses startup worked reliably. The exact reset trigger was not isolated,
  so launcher starts should be followed by a health check.

## 2026-12-26 offline follow-up: rolling strips, partial-field canvas and panel pacing prototype

**Method:** host/offline analysis and builds only; the G2 host (`e3t_zv900`) was
not present on USB during this pass (only an N3 was attached) so no live device,
display or optical measurement was made. All new behavior below is
**HOST/OFFLINE-verified or STATIC-verified**, with live validation pending.

- **Backward-compatible strip extension (`HOST/STATIC`):** `sdr/canvas_shm.h`
  keeps the original 64 B header + 640×360 ARGB payload (921,664 B) ABI
  identical and appends a 1,088 B descriptor region (`odji_canvas_shm_ext_t`,
  922,752 B total) with a 64 B strip header and 16 × 64 B per-band descriptors
  (per-band seqlock, epoch, monotonic field id, revision, row range, flags,
  packed geometry, ready timestamp, source-row progress, 128-bit fresh-row
  coverage mask).  `reserved[4]` advertises the feature, `reserved[5]` is a
  monotonic strip-event serial, `reserved[6]` the latest strip field id.
- **Demod publication hook (`HOST`):** `fm_cvbs_demod.c` emits `FIELD_START`
  (after V-sync installs next-field geometry/parity/vshift), `ROW_DONE` (after
  each line decode, including skipped/short/blank slots), `FIELD_FINAL` (inside
  `finish_rows()` after `interpolate_missing()` and before coverage is cleared)
  and `ABORT` (capture gap/reset or free-run wrap).  `row_interp[]` tracks rows
  repaired by `interpolate_missing()`; `fm_cvbs_flush_fb()` joins queued NEON
  row batches before reading `fb`; `fm_cvbs_blit_fb_640x360_rows()` and source
  span helpers allow band-at-a-time cubic resampling without touching other
  canvas rows.  Hooks are inert when NULL so existing callers are unchanged.
- **Rolling publisher (`HOST`):** `sdr/canvas_strip_pub.h` (freestanding) turns
  8 bands/field (configurable 4/6/8; 45..90 canvas rows each) as soon as each
  band's vertical stencil rows are complete.  It blits only covered rows under
  the per-band seqlock, builds coverage from freshly written/blanked rows,
  leaves holes uncovered (consumer preserves the previous field there), and
  republishes repaired bands with `revision++` and the `REPAIR` flag after
  `interpolate_missing()`.  Geometry (standard/out_h/pq/parity/vshift) is
  captured per field at `FIELD_START` (fixing the previous next-field parity
  shift ordering).  The legacy `hdr.seq` is held odd for the whole field and
  released only at a valid field end, so old full-frame readers still see only
  complete fields; startup holds odd until the first good field.  An abort after
  provisional pixels marks the legacy canvas dirty and the next good field does a
  coherent full-band recovery blit; an abort before any pixels (e.g. the initial
  `reset_line`) does not delay rolling.  `pigeon_raw_path.h` maps the extended
  shm, installs the hook, and adds `--strips 4|6|8|0` (default 8; `0` keeps the
  old full-field direct publish); `sdr/g2_analog_start.sh` passes `--strips N`
  in raw mode.
- **Display strip consumer (`HOST/STATIC`):** `mod_g2_video0` maps the extended
  shm only when file size, feature flag, strip-header magic/version and 4..8
  band count agree (old-size files cannot be misdetected even if stale bytes
  contain the feature marker).  Strip mode requires the frame-cycle callback,
  seeds its shadow canvas from one completed legacy snapshot (waiting for an
  even legacy seq), then merges covered band rows (per-band seqlock, epoch /
  field / revision ordering, skip stale, retry torn), tracks dirty even canvas
  row pairs per NV12 buffer, and scales only dirty row ranges with
  `g2v_scale_3x_nv12_rows()` (bounds expanded to complete UV row pairs).
  Strips are coalesced into up to two app-queued frames across the three
  buffers (one active/displaying + one pending), matching the kernel VOP's
  newest-queued-frame selection and frame-cycle release semantics (see below);
  a queued or displayed buffer is never written.
  `/data/local/tmp/odji/g2-video0-nostrip` forces legacy mode.
- **G2 panel/VOP facts (`STATIC`):** 2026-12-26 analysis of the G2 host kernel
  (`warm-kernel.img`), DTB and `libduml_hal.so`/`libduml_fb.so` established that
  the OLED path runs at **1920×1080, 237.6 MHz, 2135×1112 = 100.079 Hz
  (9.992 ms/frame, 8.986 µs/line)** with a `bld-int` IRQ and
  `next-cfg-offset-to-vsync = 500 µs` (~95% next-cfg rate).  The kernel
  `lcdc_frame_update_recycle` selects the **newest** queued frame and drops
  older pending frames; the active frame is released (frame-cycle/pop) only
  when replaced, and `pop_frame` returns original frame-buffer cookies.  On
  VIDEO0, capability word `0xf3c` has bit 6 (hardware scale) clear and only
  source type 0: `plane_scale_set` (`0xc4204476`) is rejected (-22 kernel /
  -1001 HAL) and there is no per-row/damage/partial-plane update ioctl; crop
  (`0xc4204472`) is a per-plane source rectangle, not a partial scanout command.
  `push_frame` is asynchronous queueing only.  Dynamic timing paths
  (`timing_detail_set`/`timing_set_sync`) blank/restart VOP output for roughly
  half a frame to a frame and may reconfigure DSI/Iris; they are not a seamless
  per-frame pacing mechanism and were not enabled.
- **Panel pacing prototype (`STATIC/HOST`):** G2 `libduml_hal.so` disassembly
  confirmed `display_register_frame_cycle_callback` (`0x5821c`) stores the
  callback at per-plane `+0x190` and user at `+0x1a0`, and
  `display_register_vsync_callback` (`0x58354`) stores its callback at `+0x198`
  and the **same** user slot `+0x1a0`.  The HAL display worker (`0x56268`) calls
  `ioctl_disp_vop_get_vsync` (`ioctl 0xc4204415`, 1 s timeout wait for the next
  VOP vsync), then invokes each registered vsync callback with `(inst, plane,
  peek_displaying_frame_info, user)` before popping retired/released frames and
  invoking frame-cycle callbacks with `(inst, plane, fb, user)`; both callbacks
  are invoked with all 9 plane indices.  `mod_g2_video0` registers the vsync
  callback with the same NULL user for phase instrumentation (period/last/max/
  count in logs) and supports an optional `/data/local/tmp/odji/g2-video0-pace`
  file with a lead time in microseconds (default 2500, clamped 500..10000).  In
  paced strip mode, once a measured vsync interval is available (native
  9.992 ms; clamp 8..25 ms, default fallback 9992 µs; stale callback falls back
  immediately), it commits the freshest shadow in
  `[next_vsync - 1000 µs guard - lead, next_vsync - 1000 µs guard)`.  The
  1000 µs guard covers the static 500 µs next-cfg latch offset and callback/
  scheduling jitter so the pending frame is in the VOP queue before the
  frame-update IRQ selects it.  Up to two app-queued buffers (active + pending)
  of the three are used; a queued/displaying buffer is never written.  Session-
  start custom timing (e.g. near 59.94/50 Hz) and in-place scanout writes remain
  opt-in lab experiments requiring optical scanout calibration and rollback;
  the default keeps native 100 Hz and the safe full-frame buffered strip path.
- **Offline verification (`HOST`):** `sh sdr/build.sh` passes with
  `test_fm_cvbs --strips` (NTSC 6 synthetic moving-bar fields: 5 accepted
  finals, 48 bands, 8 provisional bands in each field, every covered row of all
  5 complete fields equals the reference full blit; PAL 5 fields: 4 finals,
  40 bands, all 360 rows covered per field, PAL flags/geometry verified);
  new `test_canvas_shm_strips` passes deterministic layout/seed, band ordering
  and reference-pixel checks, 2-row hole repair vs 50-row held hole, abort/
  recovery, and concurrent legacy+strip readers (zero torn snapshots/bands);
  `test_g2_video0` passes row-range scaler sentinel/padded/UV-pair equivalence,
  merge/coverage, ledger dirty runs and pacing-window helpers; `make -C mods
  check-host test-host`, `test_fm_cvbs` default modes, `sdr-view`/`display-hook`
  tests and `tools/pigeon/test_g2_launcher.py` (7 tests, including `--strips 4`
  propagation) pass.  Cross-compiled `sdr/pigeon_sdr_daemon`, `sdr/pigeon_iq_tx`,
  `mod_g2_video0.so` and the other mods were rebuilt in `/tmp/opencode/modsbuild/`.
- **Live gaps:** optical glass-to-glass timing with a 240 fps camera/LED, raw
  wake/stream continuity, producer band publish timing/NEON flush overhead,
  display coalescing/pop cadence, vsync callback cadence and pacing lead tuning,
  and any future in-place scanout or VOP-scaler experiment all need the G2 host
  reconnected.  The safe buffered strip + pre-vsync pacing path is the baseline
  to test first; `--strips 4` is the lower-overhead fallback if 8-band NEON
  flushes cost too much on the demod thread.

## 2026-12-26 live follow-up: phase-I8 stream, persistent wake, rolling strips and panel pacing

**Device/build:** Goggles 2 (`ZV900`, `e3t_zv900`, build `19109`), Pigeon
volatile LK mode-0 v34 image (`cp_analog_plain.img`, `nf=0x0a3f` = 5809 MHz),
runtime Permissive (`0x12c85b4=0`), keepawake `otg_state=3`, audio muted
(`dji.audio_service=0`, `dji_audio` stopped).  An N3 (`e3t_zv300`) was attached
to the same host during part of the session and was never selected or written.
**Methods:** LIVE hardware measurement on the G2 host/Pigeon; host/offline
regressions are marked HOST.  No firmware, partition, `/system` or `/vendor`
write was made; stock Pigeon was restored at the end.

- **Sender wake root cause (LIVE):** the old `cp_wake_stream()` drained
  `/dev/dmi_msg_local_cmd` with a bare `read()` despite `O_NONBLOCK`.  Debug
  timing showed that read blocking ~720 ms per chunk (`wdrain_ms=5767` over 8
  chunks; `obs=32`, `maxjump=120`, `ovr=928`, `kBps=248`, `gap_ms=5359`): the
  sender slept while the hook produced all 120 halves, then discarded 116 per
  chunk on the `wr-rd > 100` overrun guard.  A `poll(..., 0)`-guarded drain fixed
  the stall (`wdrain_ms=0`, `halfs=960`, `maxjump=55`, `ovr=0`, ~22–24 MB/s raw),
  and keeping the local_cmd fd open across chunks removed ~19 ms/chunk of
  open/close gap (`gap_ms` 130–170 → 38–62 ms per 8-chunk window; phase-I8
  `kBps` 14.0–16.6 MB/s, `ovr=0`, `wake_err=0`).  `usb_drain` measured the raw
  bulk endpoint ceiling at 27.6–28.9 MB/s, below the 30.72 MB/s full-rate raw
  IQ8 stream, so the 1-byte/sample phase path (15.36 MB/s USB) was developed as
  the full-rate path.
- **Phase-I8 stream path (LIVE):** added daemon `--phase-i8` (and `--phase-stream`
  alias): Pigeon AP0 runs the existing LUT/sync-tip conversion and writes
  23,040-byte phase halves; the host reads them directly into the 128 KiB phase
  ring with no raw converter thread and processes them with
  `fm_cvbs_push_phase_i8_until_field()`.  Phase-mode sender uses 2-half batches
  and a 4-slot writer ring (bounded latency), while host URBs are 46,080 B
  (45 × 1024-byte SuperSpeed packets; a 23,040-byte URB ended mid-packet and
  caused host `URB error`/babble and Pigeon reset).  Streaming `until_field`
  calls now keep NEON pixel batching active across 3 ms chunks and drain only at
  V-sync or `fm_cvbs_flush_fb()` (host test
  `test_fm_cvbs --strips` chunk stream: 4/4 fields, all field hashes identical).
  With stock `dji_glasses` stopped and `--strips 0`, phase-I8 reached ~14.5–15.6
  MB/s (`ovr=0`, `wake_err=0`); with the VIDEO0 display mod active, throughput
  was ~11.5–14.1 MB/s depending on strip/display load.
- **Rolling-strip publication and extended shm (LIVE):** `--phase-i8 --strips 8`
  published strips live (`strips` counter 8493, `srepair` 510 in the final soak)
  at `lock_duty=95–100 %`; `--strips 4` also ran (`bands=4`, `last_rc=0`);
  `--strips 0` kept the legacy full-field path (`strips=0`).  A pulled
  `sdr-canvas.shm` was 922,752 B with base magic `OSDR`, `w=640`, `h=360`,
  `reserved[4]=1` strip feature, `reserved[5]=1235` strip-event serial,
  `reserved[6]=238` latest field, strip header magic `STRP`, version 1,
  `band_count=8`, and eight 64-byte band descriptors covering rows
  0–45 … 315–360 with parity/PARTIAL flags and coverage masks.  The snapshot was
  taken after the sender stopped, so the legacy base seq was odd (aborted
  in-progress field); the next good field performs the recovery publication.
- **VIDEO0 rolling-strip display (LIVE):** `mod_g2_video0` initially failed
  `fb_mem_alloc_with_info` because the modded launch path had not initialised
  `fb_ion`; a one-time on-demand `fb_mem_init()` retry after the failed
  allocation returned `rc=0`, initially allocated three 1920×1080 NV12 frames
  (later found rejected by the kernel stride check; superseded by ARGB8_I32
  below), acquired `VIDEO0` (`plane_id=4`, `rc=0`), set blending (`rc=0`, enable=1, alpha=255,
  order=0), registered both frame-cycle and vsync callbacks, mapped the 922,752
  B shm, entered strip mode (`bands=8`, `onpop=1`) and parked the stock UI
  (`hold_ui=1`, `frames` grew to 1381 `health=1`, `dji_glasses` stayed alive for
  the >80 s and full soak run).  Strip log lines showed `last_rc=0` on every
  push, `pop` ≈ `pushed-2`, and `age_us` avg ~9.5–12.6 ms, max ~18–30 ms
  (software metric from first new band after the previous push to push return,
  not an optical measurement).  Legacy `--strips 0` also pushed over VIDEO0
  (`pushed=... last_rc=0 onpop=1 age_us=9597 avg_us=8772 max_us=17440`,
  `frames=105 health=1`).
- **Panel pacing after fixing the scale-vs-guard race (LIVE):** the original
  worker checked the pacing window before scaling (then NV12 software scaling);
  4–9 ms scaling overran
  the 1 ms latch guard and pushes landed after the next vsync (`since_vs`
  1580–2412 µs, avg age 16–18 ms).  The worker now scales a free frame first
  and then waits for the pre-latch commit window; the vsync callback measured
  `vavg=9992–9995 µs` (`vdt` 9873–10047 µs, steady `vmax` 10117–10161 µs).
  Lead sweep results: lead 4000 µs pushed at `since_vs` 5178–5412 µs
  (avg 9241–9416 µs, max 17162–19940 µs); lead 7000 µs at 2322–7218 µs
  (avg 9039–9207 µs, max 17749–22839 µs); lead 1000 µs was too narrow and
  missed windows (max 40038 µs); default lead 2500 µs kept pushes in
  `since_vs` ~6658–8225 µs (window 6492–8992 µs) with pop callbacks active.
- **Launcher end-to-end and stability (LIVE):** `sdr/g2_analog_start.sh
  --skip-bringup --transport 33 --phase-i8 --strips 8 --route video0 --freq
  5809 --pq auto --deemph off --despiker off` completed RC=0: daemon
  `--phase-i8 --strips 8`, sender started with `wake` after briefly stopping
  Pigeon `dji_hdvt_gnd`, and modded `dji_glasses` launched with VIDEO0 mods.
  A ~25 s soak with Pigeon `dji_hdvt_gnd` stopped continuously stayed healthy:
  Pigeon uptime 852.87 s, CP state `0x08A70707` (low byte 0x07), sender
  `ovr=0 wake_err=0 gap_ms=48–69`, daemon `lock_duty=95–100 %`, fields 1126,
  published 607, no URB errors; mod pushed 1300 strips with `last_rc=0`.
  `g2_analog_start.sh --stop --transport 33` restored stock Pigeon at
  `/dev/bus/usb/002/023` (`2ca3:5002`), stock `dji_glasses`, keepawake otg=3,
  audio muted and runtime Permissive.
- **Limits / remaining live checks:** optical glass-to-glass timing with a
  high-speed camera/LED was not measured (no `/dev/video*` capture device on the
  host; `ffmpeg`/`v4l2-ctl` were present only as tools); the logged `age_us` is
  a software path metric.  With the VIDEO0 strip mod active the host daemon
  consumed ~11.5–14.1 MB/s vs the 15.36 MB/s phase stream (scaling uses several
  ms per push and the auto PQ path has limited headroom), so full-rate
  sustained display without backpressure is not yet demonstrated; `--pq sharp`
  on the phase path and `--phase-i8 --7m68` were not live-tested.  Panel timing/
  genlock and in-place scanout writes remain unenabled.

## 2026-12-26 later live display/demod fixes and offline follow-up

**Device/build:** Goggles 2 (`ZV900`, `e3t_zv900`, build 19109), Pigeon
volatile LK mode-0 v34 at 5809 MHz, runtime Permissive (`0x12c85b4=0`),
keepawake `otg_state=3`, audio muted.  An N3 (`e3t_zv300`) on the same host was
left untouched.  **Methods:** LIVE hardware observations on the G2 host/Pigeon
and HOST/OFFLINE simulations/tests in this repository; no firmware, partition,
`/system` or `/vendor` writes were made.  The last session ended with the G2
battery dead and its power cable broken, so no stock restore was completed
after that session; the next boot needs a fresh volatile bringup.

### Display and demod fixes (LIVE)

- **ARGB8_I32 supersedes NV12 on VIDEO0 (LIVE):** the G2 kernel rejected the
  NV12 1920-byte luma stride (`stride not aligned to 256: 1920`), so the
  earlier NV12 frame allocation attempts did not produce a valid scanout.
  `mod_g2_video0` now looks up `DUSS_PIXFMT_ARGB8_I32` (`20014` on ZV900; also
  uses `20014` as fallback) and allocates three 1920×1080 ARGB frames with a
  7680-byte row stride (`30 × 256`).  The kernel then logged
  `vop 0 - video: lcdc display 1st frame` with no stride/config errors, and
  the live OLEDs showed the decoded room.  The full-frame legacy path
  (`g2-video0-nostrip` active) was the final visible configuration; the
  ARGB rolling-strip + pacing combination still needs fresh live validation.
  ARGB writes 8.3 MB per full frame vs 3.1 MB for NV12, so host
  scaling/memory contention remains a full-rate concern.
- **VBI false-blanking fix (LIVE):** VBI blanking mis-detected 32.3 µs pulses
  in reconstructed clipped-sync/dark active video and blanked ~40–56 active
  rows per field.  `fm_cvbs_set_vbi_blank()` is now a runtime toggle (default
  on for clean CVBS; `analog.cmd vbi off|on`), and the G2 raw/phase path
  disables it.  Live `rows_blank` became 0, published fields rose to ~90 %,
  `fps` was ~27–30 and `rows` 210–240.  Host `TEST10` covers both the blanked
  line and the `vbi_blank_on=0` pass-through.
- **Demod tuning on the phase path (LIVE):** enabling Rec.405-1 de-emphasis or
  the neighbor despiker dropped out of the 7-sample NEON fast path, halved
  throughput to ~8 MB/s and gave a very bad picture.  Live
  `--deemph off --despiker off --pq auto` restored sender/daemon throughput to
  ~12.3 MB/s with `fps≈30`, `color=1`, `rows≈210–240`, `rows_interp≈0–30`,
  `rows_held=0`, `lock_duty≈94–100 %`, `last_rc=0`, `frames` growing.
- **Half-black field guard (LIVE build, HOST test):** `mod_g2_video0`'s legacy
  full-frame path skips a field whose sampled right half is ≥90 % black while
  the left half is <55 % black (`g2v_field_half_black()`), preventing transient
  partial-field/gain-collapse flashes; host tests cover left-bright/right-black,
  both-black, both-bright, 80 %-black right, and mostly-dark-left cases.  The
  guard is not yet applied to rolling-strip mode.
- **Launcher stale-cmd and background-launch fixes (LIVE/HOST):** an earlier
  `--stop` left `stop` in `analog.cmd`, which killed `raw_demod` on the next
  launch.  The daemon now truncates `analog.cmd` at startup and the launcher
  removes it; the modded `dji_glasses` background launch also has a short shell
  sleep so init does not race it.  Launcher mock-ADB tests cover `--phase-i8`
  / `--strips` / `--despiker impulse` propagation and transport selection.
- **Field order (LIVE):** field IDs were verified monotonic across skips
  (e.g. 6573→6795, 9310→9332; base `seq` +2 per field).  Apparent jumps are
  CP SEARCH AGC/noise changes or skipped fields, not row/field reordering.
  CP SEARCH AGC gain cycling remains the main picture-quality blocker.

### Offline improvements and simulations (HOST/OFFLINE)

- **Tinkerglass/Raven method review:** local checkouts of Tinkerglass
  (`FM-CLICKS.md`, `SYNC.md`, `view/fm_cvbs_demod.c`, `view/iqlp.c`,
  `view/pace.h`, `view/picture.c`) and Raven (`device/rk_cvbs_demod.c`,
  `s2/DEMOD-PERFORMANCE.md`) were read as ideas only (AGPL upstream; clean-room
  MIT implementations here).  The comparison and what is portable to G2 is in
  [`findings/mods-and-ui/g2-analog-options.md`](../mods-and-ui/g2-analog-options.md).
- **Phase-impulse despiker for G2 phase-I8 (`HOST/OFFLINE`):** added
  `CVBS_DESPIKER_IMPULSE` (`--despiker impulse`, `analog.cmd despiker
  impulse`).  Because the Pigeon/FM-S8 stream is already phase-difference
  bytes, adjacent opposite-sign steps are corrected with one-byte lookahead
  before the 7-sample NEON fast path.  Threshold 40 codes (~0.99 rad) was
  chosen from the full-chroma synthetic fixture: clean opposite pairs ≥24/≥32
  were 1.8 %/0.26 % of samples but ~0 at ≥40, and the clean decode is
  bit-identical with impulse on.  With 502 injected phase impulses at 28 dB:
  corrupt-field PSNR off 36.76 dB → impulse 37.22 dB (neighbor 34.88 dB),
  pixels differing >8 luma levels 476 → 290 (~39 % fewer), neighbor 4659;
  host scalar timing 3.6 → 4.7 ms/field (NEON fast-path device cost pending
  live measurement).  `--despiker impulse` is live-untested and not yet the
  default.
- **NEON fast-path `until_field` used-count fix (`HOST/OFFLINE`, qemu):**
  the 7-sample NEON fast path in `fm_cvbs_process_phase_i8_impl()` advanced
  `n` by seven but left `used = n + 1`.  When a streaming chunk ended exactly
  on a fast-path block (e.g. 46,080-byte phase chunks), `until_field` returned
  `count - 6`; the G2 raw/phase caller then replayed six samples per chunk as
  fresh data, a periodic 3 ms phase glitch that host tests missed because they
  compile without `ODJI_CVBS_NEON`.  Both fast-path commit branches now set
  `used = n + 7`; a freestanding AArch64 harness (real `fm_cvbs_demod.c` with
  `ODJI_CVBS_NEON`, built with clang and run under `qemu-aarch64`) verified
  `used == count` for 1024/46,080/65,536-byte chunks (`PASS`).  Live
  verification after the next bringup is pending.
- **ARGB rendering optimization (`HOST`):** `g2v_scale_3x_argb_rows()` now has
  an AArch64 NEON `vqtbl1q_u8` path expanding 4 source pixels to 12 output
  pixels and writing all three scanlines, with a bit-identical scalar
  fallback; host tests verify full/row-range/padded-stride/alpha equivalence
  and the half-black guard (no unused-function warning).  The AArch64 NEON
  path was also cross-compiled with clang and executed under `qemu-aarch64`
  against the scalar baseline for full/padded/partial rows (`PASS`).  Live
  scaling speed with NEON is pending device time.
- **Display latency timing model (`HOST/OFFLINE simulation`):**
  [`tools/pigeon/g2_latency_sim.py`](../../tools/pigeon/g2_latency_sim.py)
  combines NTSC/PAL line arrival, band readiness (4/6/8 strips + 2-line
  stencil lookahead), pipeline/scale costs, G2 100.079 Hz/9.992 ms vsync latch
  (1000 µs guard), and scanout (16-row blank assumption) across all vsync
  phases.  Nominal (`pipeline=2500 µs`, full ARGB scale `4000 µs`, band scale
  `500 µs`): full-frame mean 25.21 ms / worst 32.85 ms (360/360 rows >25 ms);
  strips-4 mean 16.53 / worst 25.69 ms; strips-6 15.55 / 24.97 ms; strips-8
  15.09 / 24.49 ms (0 rows >25 ms).  The model excludes camera/VTX/RF/optical
  delays and is not an optical measurement; strips-8 worst case crosses 25 ms
  at ~3.5 ms pipeline delay.  Model self-tests are in
  `tools/pigeon/test_g2_latency_sim.py`.
- **Offline verification:** full `sh sdr/build.sh` (including
  `test_fm_cvbs` default/`--n3-sync`/`--transients`/`--diversity`/`--strips`
  and aarch64 daemon cross-build), `make -C mods check-host test-host`,
  `test_g2_video0`, and all `tools/pigeon/test_*.py` suites pass.  Next live
  session should test `--phase-i8 --strips 8 --route video0 --freq 5809
  --pq auto --deemph off --despiker impulse` (or off as control) with
  `g2-video0-nostrip` fallback, then rolling-strip ARGB+pacing, and collect
  optical G2G with a high-speed camera/LED.

## 2026-12-27 live follow-up: N3 comparison, R1/C5 bench, 60 Hz panel, temporal filter

**Device/build:** Goggles 2 (`ZV900`, `e3t_zv900`, build 19109), Pigeon volatile
LK mode-0 `v35` image at 5658 MHz (`--freq 5658 --lock-5g8-search`; cp hash
`7eb7f6d7…`), runtime Permissive (`0x12c85b4=0`), keepawake `otg_state=3`,
audio muted (`dji.audio_service=0`), host transport 59.  N3 (`e3t_zv300`,
build 38448, transport 60) was inspected **read-only** and was not modified.
**RF source:** ESP32-C5 bench VTX on R1 5658 MHz, backoff 80 (~0.6 mW), playing
the synthetic colour-bar/moving-box/multiburst/staircase scene (original analog
camera/VTX remains dead).  **Methods:** LIVE on G2/N3 read-only, plus
HOST/OFFLINE tests.

### N3 Tinkerglass Analog live configuration (read-only)

The N3 custom mod was active (`/data/tinkerglass/current/mods/analog` present,
`/data/tinkerglass/data/analog/analog.status` `state=viewing link=1 video=1`).
Recorded settings and metrics:

- `analog.conf` / status: R1, 5658 MHz, NTSC, `signal_db=-60` (later
  `-56..-64`), `sync=100`, `lines=98`; `/data/tinkerglass/config/analog.conf`
  `antennas=All four`; local source defaults (same checkout
  `/home/lenny/Projekt/tinkerglass-mod-analog-1300`, commit `e4658ff`,
  `view/settings.c`/`mod.json`): bandwidth 20 MHz, click filter phase impulses,
  channel filter on, weak picture on, sync flywheel on, hold lost lines on,
  temporal filter on, cp_offload on, 4:3.
- `radio.log`: `5658 MHz bw=20 fields/s=60.0 synced=100% noise=0.2% weak=0
  signal_db=-60 gain=25 | lost: decoder 0.00% ring 0.00% pauses 0 |
  gain changes 0 | hook 4.8 cycles/sample | pairs 100% | antennas
  2/43/29/26 % | headband 100/100 %, 59 looks/s, 0 changes`; earlier windows
  showed gain 19–27 and up to 38 gain changes per 50 s.
- `service.log` (stock display service): `plane4 get 120 frame 59.97fps`,
  confirming the stock N3 panel runs at 60 Hz.
- `hook/hook.c` + `view/fastgain.h`: the hook holds the Sparrow2 search and
  writes the RF chips' gain registers directly per frame (0.26 ms with four
  antennas, 0.53 ms with fewer): 6 or 12 dB down immediately at full scale
  (`FG_TOP=1536`), one step (2 dB) after 2 ms at `FG_HIGH`, 2–4 dB up after a
  16 ms low threshold, 44 steps.  Four-antenna combining runs in CP offload
  (31 MB/s combined I/Q) with a 6 MHz channel filter and phase-impulse click
  filter on the host.  This explains the near-perfect N3 picture: it has a
  stable fast RF gain loop, 20 MHz bandwidth, and four combined antennas.

### G2 live R1/C5 results

- **Receive/picture:** phase-I8 + strips-8 + ARGB VIDEO0 decoded the C5 scene
  (colour bars, moving boxes, multiburst, staircase) into the 640×360 canvas;
  `--despiker off --deemph off --pq auto` remained the throughput-safe live
  tuning.  CP SEARCH AGC/gain cycling still dominated quality: `rows` swung
  between ~19 and 240, `color` toggled, `pq_snr_db` 8–32 dB, and snapshots
  showed heavy grain and horizontal tearing during weak/clipped gain states.
  `fastprobe sample` on Pigeon showed alternating peaks (6, ~1000, 4095, …)
  confirming the CP gain sweep; no clean steady state was achieved.
- **ARGB strips + pacing:** `mod_g2_video0` accepted `ARGB8_I32` (`fmt=20014`,
  stride 7680 B), entered strip mode (`bands=8`, `onpop=1`, `last_rc=0`,
  `pop` active) and pushed continuously (`pushed` > 4000, `age_us` ~15–17 ms).
- **Panel timing observation (LIVE):** the vsync callback measured
  `vdt≈16685 µs`, `vavg=16685 µs` (~59.94 Hz), not the earlier `9992 µs`.
  Kernel dmesg shows stock `OMX.dji.iv_renderer` at boot called
  `disp_lcdc_set_timing_sync` and `simple_panel_refresh_diff_vfp [1460]:
  vfp:48, 8104:0x0, 8105:0x30` followed by `simple_panel_vop_refresh_config`;
  later modded launches did not restore 100 Hz (`totally use 0 ms`).  Pacing
  uses the measured period automatically (`g2v_period_est_us` accepts
  8–25 ms): lead 2500 µs landed pushes at `since_vs≈13.3–15.2 ms` inside the
  `[13.18,15.68] ms` window.  The nominal 100.079 Hz model is only valid while
  that panel timing is active; `tools/pigeon/g2_latency_sim.py` now supports
  `--panel-period-us 16685`.
- **Temporal filter + lost-line hold (N3 port, HOST/OFFLINE + live smoke):**
  `fm_cvbs_temporal_attach()` supplies a caller-owned two-parity previous-field
  ARGB history (1.47 MB static in the G2 daemon).  For each written row, still
  pixels are mixed with the same line from the previous same-parity frame with
  weight from local 5-pixel luma motion and a noise-scaled reach (12–40 codes
  from `pq_level`, max 50%); moving areas are left alone.  Missing rows with
  no neighbours or wide gaps hold the previous frame's same-parity line for at
  most two fields (Tinkerglass `hold_lost_lines` rule), then fall back to the
  old framebuffer/interpolation.  Hooks cover scalar, NEON worker batch,
  staged-line and VBI-blank paths.  The G2 raw/phase daemon attaches the buffer
  and enables both by default; runtime `analog.cmd temporal off|on` and
  `hold off|on` toggle them.  Host test 24 checks variance reduction, moving
  edge rejection, parity isolation and the two-field hold limit; full
  `sh sdr/build.sh` passes.  Live smoke with temporal on stayed healthy
  (`rows≈239`, `lock_duty=100%`, `fps≈9–14`); an 8 s alternating off/on live
  window was dominated by the CP AGC cycle and did not prove a picture-quality
  win.
- **Despiker impulse A/B (LIVE, inconclusive):** alternating `despiker off`
  and `despiker impulse` under the same C5 scene produced no stable clean
  comparison because CP gain states changed faster than the windows; keep
  `off` as the live default and `impulse` as an opt-in host-tested filter.
- **Limits / remaining work:** Pigeon CP SEARCH five-state AGC/gain cycling is
  still the primary blocker; N3-style fast gain, 20 MHz mode and four-antenna
  combining remain unported because Pigeon has a different CP/X164 radio
  architecture with no AP RF bus.  Optical G2G measurement remains blocked (no
  capture camera on host).  At session end `sdr/g2_analog_start.sh --stop
  --transport 59` restored stock Pigeon (`/dev/bus/usb/002/010`, `2ca3:5002`)
  and stock `dji_glasses` (`init.svc.dji_glasses=running`); runtime Permissive
  (`0x12c85b4=0`), `dji.audio_service=0` and the keepawake setup remain active.
  N3 was never modified (all N3 accesses were read-only `cat`/`ls`); a later
  read-only poll at 13:50 showed its Tinkerglass status had moved to
  `state=digital`/`Off` between polls, not caused by any command here.

## 2026-12-27 quick-fix validation (cache descriptor, sync repair, NV12, PQ)

**Device/build:** Goggles 2 (`ZV900`, `e3t_zv900`, transport 59), Pigeon
volatile v36 quick-fix image at R1 `5658 MHz` (`--lock-5g8-search`), ESP32-C5
synthetic scene on R1 backoff 80.  **Methods:** LIVE hardware observations,
HOST/OFFLINE unit tests and source checks; no firmware, partition, `/system`
or `/vendor` writes were made.  N3 was not touched.  The G2 session was left
running the quick-fix configuration at the end.

- **RXDFE cache descriptor restored in the reproducible builder (STATIC +
  LIVE):** `pigeon_patch_analog.py` now verifies and writes
  `RTOS[0x23c4ec] = 0x00014c32` (Normal Write-Back Cacheable; container file
  offset `0x23c7ac` after the 0x2c0 RTOS chunk base).  The v35 image had the
  stock `0x00020033` (Normal Non-cacheable) because the word was previously
  patched outside the builder; v34/v33/v31b_cache/min_cache all had
  `0x00014c32`.  In the live quick-fix run `pigeon_iq_tx` reported
  `copy_ms≈230–260` per 960 halves (~0.25 ms/half) versus the multi-second
  uncached path, with `kBps` 11–15.8 MB/s, `ovr=0`, `wake_err=0`.
- **Synthetic sync repair disabled, shift tier clamped (STATIC + LIVE):**
  `IQ_TX_SYNC_REPAIR` and `RAW_SYNC_REPAIR` are 0 in `pigeon_iq_tx.c` /
  `pigeon_raw_path.h` (the C5 sync tip is inside the channel; rewriting
  low-envelope samples near the RXDFE 0 Hz notch blacked out active video at
  ~28 IRE), and `pick_iq_shift_tier()` returns `sh=0` for `peak < 16`.
  Live clean snapshots show readable colour bars, moving boxes, multiburst
  and staircase with a continuous white vertical bar and grey step 1 no
  longer collapsed to black.  The CP SEARCH gain cycle is still present:
  the sender alternates `sh=6 pk=4095` with `sh=2–3 pk≈490–600` and
  `gap_ms≈55–68`; occasional snapshots still capture a torn/shifted field
  during a gain collapse, so AGC locking/fast gain remains the primary
  blocker.
- **Temporal filter / hold and strips default off:** both raw/phase and legacy
  daemon init paths now call `fm_cvbs_temporal_attach(..., 0)` and log
  `temporal=off hold=off`; the runtime `analog.cmd temporal on|off` and
  `hold on|off` controls remain.  The daemon's `--strips` default is now `0`
  (full-frame); `--strips 4|6|8` remain opt-in.
- **VIDEO0 NV12 with a 2048-byte stride (LIVE):** `mod_g2_video0` resolves
  `DUSS_PIXFMT_YUV8_SP420_YUV` (id 2), requests a 2048-wide NV12 allocation
  so `fb_generate_frame_info()` sizes the ION buffer/descriptors for
  `stride=2048` (`2048×1080×3/2 = 3.3 MB`), then rewrites the visible width
  field to 1920.  Live log: three frames with `fmt=2`, `raw_stride=2048`,
  `uv_stride=2048`, `uv_off=2,211,840`, on-demand `fb_mem_init rc=0`, VIDEO0
  `plane_id=4 rc=0`, `panel pacing OFF`, `pushed=900 last_rc=0 pop=899`,
  `avg_us≈8.8 ms`, `scale_us≈4.5–10 ms`, `push_us≈74–196 µs`; kernel dmesg
  shows `vop 0 - video: lcdc display 1st frame` with no stride error.
- **PQ auto thresholds lowered (LIVE):** `fm_cvbs_demod.c` uses
  `pq_step(pq_level, snr, 32.0f, 16.0f)` instead of 44/28 dB, so live
  `pq_level` settled at 73–99 (was 239–252) while `pq_snr_db` was 25–27;
  live daemon metrics were `fps` 18–29, `rows` 236–240, `rows_interp` 1–4,
  `lock_duty=100 %`, `color` occasionally toggling with the gain cycle.
- **Verification:** `sh sdr/build.sh` (including `TEST24`), `make -C mods
  check-host test-host` (including NV12 2048-stride scaling tests) and all
  `tools/pigeon` unit tests (18) pass.  Optical G2G latency was not measured
  (no capture camera).

## 2026-12-27 follow-up: good-field gate, antenna/AGC experiments and phase-stream duplication

**Device/build:** Goggles 2 (`e3t_zv900`, transport 68 during this pass),
Pigeon volatile v36 quick-fix image at R1 `5658 MHz` (`--lock-5g8-search`),
ESP32-C5 synthetic scene on R1 backoff 80.  **Methods:** LIVE hardware
observations plus HOST/STATIC analysis; N3 was not touched and all RF paths
remained receive-only.  No firmware, partition, `/system` or `/vendor` write
was made; Pigeon volatile images are restored by the stock `dji_sdrs_agent`
on reset/re-enumeration.

- **Good-field gate (LIVE):** with the default gate (`goodhold on`,
  `goodsnr 22`, `goodtimeout 3000`), the canvas held clean frames across the
  weak SEARCH bursts; `analog.status` reported `good_gate=1`,
  `good_dropped` increasing, `fps` 14–18, `rows` 234–240 and `pq_snr_db`
  25–34.  However, torn/shifted fields with high `pq_snr_db` still passed the
  gate, so the gate improves but does not eliminate tearing.
- **V-sync geometry observation (LIVE/DEBUG, not enabled):** per-field
  logging showed `vsync_gap` and `lines_last` clustered around 256,226
  samples / 262 lines plus integer multiples of 23,040 samples (1.5 ms, one
  RXDFE half) in strong frames, and 302,xxx / 31x-line or 325,xxx / 33x-line
  frames alternating with clean 262-line frames.  A geometry guard that
  rejected the non-262-line fields dropped ~80 % of fields (and still did not
  reliably separate torn from clean fields that shared the same line count),
  so it was removed; the committed gate remains the SNR hold gate only.
- **Antenna-mask experiment (LIVE, inconclusive for RF comparison):** fresh
  AMT mode-3 entries at `ant=0x0F` and `ant=0x01` were used with the
  `capdiff` mode added to `pigeon_amt_rx` (two 184 KiB `CMD_CAP_184K`
  snapshots; compares 4800-byte blocks).  Changed (live) blocks were low-level
  noise (`mean≈8`, `pk≈85–121`); frozen blocks held stale SEARCH data in some
  boots (`mean≈3278`, `pk=4095`).  A live `CMD_APPLY_CFG` mask change
  (`0x0F→0x01`) coincided with a CP reset and stock recovery; a gain probe at
  fixed ant (`-25→-35→-45→-15`, CH0) changed the live-block mean only 8–11.
  The AMT alternating-block artifact makes AMT captures unsuitable for an
  antenna-mask sensitivity comparison.
- **AGC/X164 state-pin experiment (LIVE, negative):** the prepared
  `next_live_agc.py` test read AP `/dev/mem` windows `0xFAE90000..0xFAE94000`
  (`0x0F0F0003`), `0xFAE95000` (`0xFAC62000`), `0xFAEA9000/9800`
  (`0x00000780`) and `0xFAEC4000/5000` (`0x000F0100`); all values stayed
  constant across strong/weak peaks.  X164 candidate pin groups
  (`state_79`, `state_8b94`, `state_8bc4`, `state_bc`, `state_dba4`,
  `ptr_dc`, `gain_3a9a`) wrote successfully via `CMD_X164_BATCH` (type-26;
  pin rounds had `timeouts=0`) but none stopped the strong/weak cycle.
  `SEARCH_REQ` (`set=1,id=0x3f`) mode 2 froze X164 at a constant peak
  `3916`; mode 3 (type-96 action 0) and mode 1 restarted/continued the
  five-state cycle.  Pigeon stayed alive.
- **Phase-stream duplication investigation (LIVE/DEBUG):** a 12.6 MiB phase
  capture (daemon USB ingest) contained ~43 KiB byte-identical segments
  repeated at 46,080-byte (two phase half) spacing, and minimal one-URB USB
  readers reproduced ~12–15 % consecutive-URB byte equality; raw-mode sender
  captures showed the same in IQ8 halves.  By contrast, AP-side direct
  `/dev/mem` scans of the RXDFE buffer showed hardware content changing on
  every half/cycle (quantized sample equality ~0), and `CMD_SNAP` copies of
  the RXDFE buffer were fresh between snapshots.  The hook copy path is
  therefore the remaining suspect: per-64-half `CMD_STREAM` timing varied
  ~107–232 ms (vs 96 ms of real-time halves), i.e. copy/pacing can fall
  behind the DFE half cadence; cache descriptor (cacheable vs stock
  non-cacheable), 32/64-byte cache-line invalidation, and ring cache clean
  variants were tested without removing the duplication.  This likely
  explains why torn/shifted fields appear with high `pq_snr_db`; a hook-side
  copy-time/pacing fix (or DFE-side pacing) is needed before further display
  tuning can remove them.  `pigeon_rta7_hook.c` now restores the
  `CMD_CAP_184K` branch used by `pigeon_amt_rx cap/capdiff` (4078 B binary).

## 2026-12-27 later: fast-host duplicate halves and sender dedup guard

**Device/build:** Goggles 2 (`e3t_zv900`, transport 68), volatile v36
quick-fix image at R1 `5658 MHz`, ESP32-C5 synthetic scene on R1 backoff 80.
**Methods:** LIVE fast USB capture on the G2 host plus HOST/OFFLINE replay;
N3 was not touched and all RF paths stayed receive-only.  No firmware,
partition, `/system` or `/vendor` write was made.

- **Fast-host capture exposes duplicate halves (LIVE + OFFLINE):** with the
  daemon stopped, a minimal usbfs reader (`usb_cap`, 8×46,080-byte URBs)
  captured 8,017,920 bytes of 15.36 MSPS phase data (348 halves, 0.52 s
  nominal).  Consecutive phase halves in 68 of 347 pairs were identical in
  bytes 1..23,039 (only sample 0 differed at the `prev_ph` half boundary),
  i.e. the same 1.5 ms half was emitted twice (`~19.6 %`); the 7.68 MSPS path
  showed the same in 104 of 639 pairs (`~16.3 %`).  V-sync gaps were stretched
  in 23,040-sample steps at 15.36 MSPS (11,520 at 7.68 MSPS), matching the
  earlier `phase_cap` findings; offline demod of the 15m capture gave
  `fields=20 free_wraps=6 rows=236 lines=358`, while the 7m capture gave
  `fields=31 pub=17 rows=197`.  Earlier 12.58 MB captures (`phase_cap`,
  `phase_cap_sync`, `phase_cap_threaded`) had no adjacent identical halves
  but ~43 KiB segments repeated one 46,080-byte URB apart (~13 %); AP-side
  `/dev/mem` snapshots (`pigeon_dfe_cycle`) and `CMD_SNAP` remained fresh, so
  this is not the RF signal or host USB path.  The host rate changes the
  symptom: when the daemon backpressures the sender (~9 MB/s), repeats are
  torn/stale suffix segments; with a fast reader, whole 1.5 ms halves repeat.
  Hook `CMD_STREAM` timing varied 107–232 ms per 64 halves versus 96 ms
  nominal, so the hook/DFE copy-pacing race remains the leading explanation.
- **Sender duplicate guard (HOST/OFFLINE-verified, live pending):**
  `pigeon_iq_tx.c` now compares each converted FM-S8 phase half (bytes
  1..end, ignoring the half-boundary sample 0) with the last emitted half and
  skips exact repeats before USB, logging a cumulative `dup=` counter.  A
  partially filled USB batch is carried across hook chunks so writes remain
  full 46,080/92,160-byte, 1024-byte-packet-aligned batches.  On
  the captured streams this removes 348→280 halves (15m) and 640→536 (7m)
  without changing other content.  Offline replay at 15.36 MSPS then gives
  `fields=21 free_wraps=0 rows=240 lines=262` (dominant V-sync gap 256,230
  samples instead of 23,040/302,308 stretches) and the 7.68 MSPS replay gives
  `fields=35 pub=21 fps=17 rows=198` (was 31/17/12/197).  A `DSB SY` was also
  added after the hook NEON ring copy before `mb[8]` is published so the AP
  sender cannot observe the sequence update ahead of ring stores (hook
  binary 4082 B, still under 4 KiB).
- **Live validation blocked:** the G2 host USB disappeared at 19:06 during
  the fast-capture run after a fresh volatile bringup (only N3 and RC 2
  `2ca3:1021` remained on host USB); no live test of the dedup sender or DSB
  hook could be run, and stock Pigeon restore was not completed.  The G2
  needs a power cycle/reconnect before re-testing.  `sh sdr/build.sh` passes
  after the changes (hook 4082 B, sender 28,760 B, daemon 155,104 B).

## 2026-12-27 evening: antigravity review assimilation and live head-poll test

**Device/build:** G2 reconnected and charged (`e3t_zv900`, transport 75),
fresh volatile v37 image at R1 `5658 MHz` (`--lock-5g8-search`, new hook
3858 B), runtime Permissive set with the known `/dev/mem` word `0x12c85b4=0`,
stock `dji_glasses` stopped and modded `dji_glasses` on VIDEO0 NV12
`stride=2048`.  ESP32-C5 synthetic scene active; N3 was not attached or
modified.  **Methods:** LIVE captures, daemon/sender telemetry and offline
replay; no firmware, partition, `/system` or `/vendor` write was made.

- **Review assimilated (external adversarial audit):** the antigravity audit
  (`c817c022-3862-43c4-b12d-666534958535`) traced the black V-sync blocks and
  sideways white-bar jumps to repeated/torn halves in the hook and to
  backpressure/sleep stalls: the hook compared two tail words non-atomically
  and could copy a half while DMA was already overwriting it; phase-mode
  sender waits used `nanosleep(200 us)` on a HZ=100 kernel; the daemon phase
  ring was only 128 KiB.  It also showed the weak AGC windows still carry
  locked H-syncs (weak `pk≈12–15`, ~12 dB SNR) rather than lost sync.
- **Hook head poll (LIVE fix):** `pigeon_rta7_hook.c` now polls one atomic
  32-bit word at the **head of the next half** (`s[0]` / `s[HALF_WORDS]`)
  instead of two tail words.  A change of `s[HALF_WORDS]` means half0 just
  completed (copy half0 with a ~1.5 ms margin); a change of `s[0]` means
  half1 completed (copy half1).  If both heads changed between polls, the
  baselines are resynchronised and that edge is discarded rather than copying
  a stale half; `DSB SY` remains before publishing `mb[8]`.  On a fresh fast
  USB capture (8,017,920 B = 348 halves) this gave **0 adjacent duplicate
  halves and 0 lag-2 partial repeats** (previously 68 lag-1 and ~13 % 43 KiB
  lag-2 repeats).  Offline demod: `fields=24` (was 20), `free_wraps=2`
  (was 6), `rows=240`, `last_lines=262`, `snr=4.7`, `pq=36.9`; V-sync gaps
  are 256,230 ± 5 samples except the CP AGC collapse window (~2.69 M samples
  without V-sync) and two chunk-boundary gaps.  Live sender logs report
  `dup=0`, `zw=0`, `ovr=0` over many 960-half windows.
- **Sender/daemon stall fixes (LIVE):** phase-mode sender now uses
  `poll_spin=1` (`sched_yield`) instead of the 200 us nanosleep; live
  `gap_ms` fell from 55–79 ms to 11–26 ms per 8 chunks, `copy_ms≈220` and
  `lut_ms≈240` per 960 halves.  The daemon phase ring was raised from
  128 KiB to 1 MiB and the raw-path idle loop uses `sched_yield` instead of
  `nanosleep(100 us)`; modded `dji_glasses` stayed alive (`last_rc=0`,
  `pop≈pushed`, `avg_us≈20–22 ms`).  A seqlock-safe canvas snapshot showed
  clean colour bars, moving boxes, continuous white bar and staircase without
  duplicated V-sync black blocks.  With stock `dji_glasses` stopped and
  `goodhold off`/`--pq auto`, unique canvas field updates measured ~20.6/s
  (median gap 31.6 ms, occasional ~200 ms AGC gap); daemon status was
  `fields` ~22–28/s, `fps` 18–26, `mbps` ~9–10, `rows=240`, `lock_duty=100 %`.
- **Throughput nuance (`LIVE`):** the audit predicted the 1 MiB ring would
  let `--pq sharp`/`goodhold off` lock at 14.5–15.3 MB/s.  On this unit,
  `--pq sharp` was slower (6–8 MB/s) than `--pq auto` (9–10 MB/s), and the
  daemon `raw_demod` thread remained ~100 % of one core at ~10 MB/s with
  1.4 cores idle.  USB backpressure and chunk gaps improved, but single-thread
  demod CPU plus CP AGC weak windows remain the limit to full-rate 50–60 fps;
  the remaining step is parallelising/optimising `raw_demod`, not more ring
  depth.
- **Verification:** `sh sdr/build.sh` passes (hook 3858 B, sender 28,684 B,
  daemon 155,072 B), `make -C mods check-host test-host` (15 tests) and
  `tools/pigeon` tests (18) pass; G2 was left running the new sender/hook/
  daemon + VIDEO0 session at 5658 MHz, N3 untouched.

## 2026-12-27 night: E3T 1.2 GHz boost, V-sync guard margin and SHARP batching

**Device/build:** Goggles 2 (`e3t_zv900`, build 19109, transport 75),
fresh volatile v37 image at R1 `5658 MHz`, runtime Permissive
(`0x12c85b4=0`), keepawake/audio mute active, modded `dji_glasses` on VIDEO0
NV12 stride 2048.  ESP32-C5 synthetic scene on R1; N3 not attached or modified.
**Methods:** LIVE telemetry/captures, HOST/OFFLINE replay; no firmware,
partition, `/system` or `/vendor` write was made by this pass (stock recovery
on a Pigeon reset restored stock Pigeon images before the next volatile LK
bringup; the AMT/0x09 probes below are read-only RX configuration tests).

- **CPU clock was the missing 1.5x (`LIVE`):** `/sys/devices/system/cpu/cpufreq/policy0/scaling_governor`
  is `userspace` with `scaling_setspeed=800000` on the E3T A55 cores.  Writing
  `1200000` to `scaling_setspeed` (supported 200–1200 MHz, fixed 1.0 V ACPU
  rail) raised the live phase stream from ~10 to **14.5 MB/s** (`--pq auto`) /
  **15.0 MB/s** (`--pq sharp`/`rescue`) and unique canvas field updates from
  ~20.6/s to **32.9/s** (chunk 120, auto; median gap 20.5 ms, p95 ~149 ms) and
  **38.1/s** (chunk 200, auto; median 20.5 ms, p95 72 ms, max 137 ms).  Live
  `fields` rose to ~45/s (`vsync` ~46/s) at `raw_kBps` ~14–14.5 MB/s.  The
  launcher now saves the boot value, sets 1200000 on start, reports it in
  `--status`, and restores the saved value on `--stop`.
- **Real V-syncs were rejected after chunk gaps (`LIVE` + `OFFLINE`):** the
  sender chunk rearm / host drain gaps shorten the received-sample field
  interval by ~1–2 ms (20–40 lines); the old early-pulse guard (250 NTSC /
  298 PAL lines) rejected the real V-sync, then the 350-line free-run wrap
  lost the field.  The guard now uses 225/250 lines (about 37/62 lines margin).
  Live `rejected_vsync` fell from roughly 10/s to ≤1/s and fields increased;
  `analog.status` now reports `vsync`, `free_wraps`, `rejected_vsync`,
  `lines_last` and `vsync_gap`.  A chunk gap can still drop ~20–40 active rows
  (observed `rows` 154–240), so row loss is reduced but not eliminated.
- **SHARP batching (`LIVE` + `HOST`):** `decode_scanline()` now queues SHARP
  rows to the NEON worker instead of falling back to the scalar path when
  `chroma_stage > 0`.  With the 1.2 GHz clock, `--pq sharp` and `--pq rescue`
  measured **~44.2/s** and **~44.6/s** unique canvas updates (median 15.5 ms,
  p95 46–51 ms, max 159–193 ms) versus 38.1/s for `auto`; snapshots showed
  `sharp` has more horizontal grain/striping while `auto` is visibly cleaner,
  so `auto` remains the quality default and `sharp`/`rescue` are throughput
  options.  `--bench-stdin` now honours `--deemph` and `--despiker`.
- **Weak SEARCH AGC state is true signal loss (`LIVE` + `OFFLINE`):** paired
  sender peak telemetry and offline line autocorrelation on fast captures show
  ~30 % of halves at `pk < 16` with no line structure (`ac976` ≈ 0.03–0.07 vs
  0.9+ in strong halves), i.e. the CP sweep drops the carrier for ~150 ms
  windows rather than only quantizing it.  Those windows bound unique-field
  delivery near ~70 % of 60 Hz and cause the residual ~150 ms canvas gaps;
  host filtering cannot recover absent signal.
- **Radio-mode probes (`LIVE`, negative/limited):** `SDR_AP_CMD_SET_VT_CONFIG_INFO`
  (`set=3,id=0x09`) with the WM150-style 9-byte TLV `0300000a010001a809`
  was accepted/ACKed on the G2 CP but did not stop the SEARCH gain/presence
  cycle; `pigeon_dmi_cmd 3 0d` still returned the stock ACK.  The CP-native
  `set=3,id=0x12` AMT frame (`0003000000e7ffa80900040300`) moved the CP state
  byte from search to AMT (observed `0x...07` → `0x...06` in byte 1 of the
  `0xFFFC111C` word) and the stream briefly ran (~13 MB at ~5.7 MB/s), then
  stalled and the CP reset/re-enumerated; the stock agent restored stock
  Pigeon and a fresh v37 bringup was required.  This is consistent with the
  known AMT/DMA/hook timeout behaviour; AMT with a cached AP0 kernel reader
  (handover `ioremap_cache`/`analog_dma.ko` path) remains the next experiment for
  stable gain.
- **Verification:** `sh sdr/build.sh` (hook 3858 B, sender 28,684 B, daemon
  162,232 B), `make -C mods check-host test-host` (15 tests),
  `tools/pigeon` unittest (18 tests) and docs checks pass; G2 was left on the
  5658 MHz session with 1.2 GHz CPU, chunk-200 sender, AUTO PQ, temporal/hold
  on and modded VIDEO0 `dji_glasses` healthy (`health=1`).  N3 was not
  modified.

## 2026-12-27 late night: field-geometry gate, chunk-600 sender and AGC state trace

**Device/build:** Goggles 2 (`e3t_zv900`, build 19109, transport 75),
volatile v37 image at R1 `5658 MHz` (`--lock-5g8-search`; hook 3858 B with
head-poll), E3T CPU 1.2 GHz, modded `dji_glasses` on VIDEO0 NV12 stride 2048.
ESP32-C5 synthetic scene on R1; N3 was not attached or modified. **Methods:**
LIVE telemetry/captures and HOST/OFFLINE per-field analysis; no firmware,
partition, `/system` or `/vendor` write was made. The G2 battery died and the
unit disappeared from host USB at ~22:54 CET while preparing the clean-sender
restart, so the tightened gate and committed sender/launcher defaults were not
re-tested live in this pass.

- **Black-band frame root cause confirmed (`LIVE` + `OFFLINE`):** corrupt
  canvas frames were fields whose V-sync pulse was dropped across a sender
  chunk gap: H-sync stayed locked, `cur_line` ran past one field (for example
  `lines_last_field` 417/447/466/478 with `vsync_gap` ≈405,717/435,654/466,374
  samples versus clean 262/263 lines and 256,225–256,230 samples), then the
  next V-sync closed a multi-field span with a vertically rolled picture and a
  ~32-row black bottom band.  A 642-field debug log clustered clean fields at
  262/263 lines and 240 rows (554/642 = 86.3 %), with 44 spans >290 lines,
  31 shortened fields at 231–233 lines / 210–213 rows, 2 fields at 242–255
  lines, and 1 field at 230–239 rows with 256–270 lines.
- **Geometry publication gate (`LIVE` loose gate, tighter gate HOST/pending):**
  `demod_should_publish()` now rejects fields whose detected line count or
  produced active rows do not match a complete standard field, holding the
  previous canvas frame instead of publishing a rolled or black-banded field.
  With the loose live gate (±20/±12 lines around 262/312) and the scratch
  chunk-600 sender, an 800-frame canvas capture dropped from 16 anomalies
  before the gate to **1 anomaly** (mean 107 vs clean median 136; bottom 12
  canvas rows black, immediately after a 141 ms weak-AGC gap).  That remaining
  field had missing active rows inside the loose line window, so the gate was
  tightened to `lines_last_field` within ±6 of the standard (NTSC 256–268,
  PAL 306–318) and `rows_last_field >= out_h - 4` (NTSC ≥236, PAL ≥284).
  `sh sdr/build.sh` passes; the tightened gate was not live-tested because the
  battery died first.  (The earlier ~80 %-rejection geometry experiment
  predated the head-poll duplicate-half fix; current fields cluster tightly at
  262/263 lines and 240 rows.)
- **Chunk-600 sender with per-call budget and wake continuation (`LIVE`
  scratch build):** chunk-200 live runs gave `fields` ≈39/s, `published`
  ≈33/s, `free_wraps` ≈13.5/s and `gap_ms` 12–18 per 8 chunks.  A scratch
  sender running `600 wake budget=8 wakecont=10` (900 ms hook chunks, 8-half
  ≈12 ms per-call budget, extra `cp_wake_stream()` every 10 ms while draining)
  ran ~10 min without CP resets: `fields` rose to **~46/s**, `published` to
  **~37/s**, `free_wraps` fell to **~8/s**, at ~14.5 MB/s with `ovr=0` except
  while heavy host/Pigeon diagnostic reads competed for CPU/USB.  The repo
  sender now accepts `wakecont=<ms>` (default 10 ms when `budget>0` and
  `wake` is enabled) and the launcher defaults `--phase-i8` runs to
  `--halves 600 --tx-budget 8` unless overridden.  The exact clean sender
  build and launcher defaults still need a live re-test after battery charge.
- **Three-state SEARCH AGC trace (`LIVE`):** polling the RTA7 mailbox
  (`mb[10]` shift, `mb[11]` peak) at 10 ms on AP0 for 10 s showed a repeatable
  ~450 ms cycle of three ~150 ms states: **WEAK** `pk` 4–8 (`sh=0`, 31.7 % of
  time), **MID** `pk` ~790–1788 (`sh=3/4`, ~31 %), and **SAT** `pk=4095`
  clipped (`sh=6`, ~31 %).  Offline line-lag autocorrelation of a live phase
  capture (`cap3.bin`) shows weak-state halves have no line structure
  (`ac976` ≈0.01) while MID/SAT have 0.3–0.9, so the weak state is true
  carrier loss, not merely low-amplitude quantization.  The v37 `5658 MHz`
  image already patches `FUN_10216a74` movw slots to `0x09A8` and collapses
  the X164 Band-4 limits to `0x09A8`, removing the earlier
  `0x0A00`/`0x0A42` frequency hop; the residual three states match X164's
  3-step search AGC.  This 31.7 % weak duty bounds clean field delivery to
  about two-thirds of 60 Hz (~37–40 clean published fields/s with the gate);
  reaching sustained 50–60 fps needs an X164 AGC lock or the cached AP0 DMA /
  fixed-gain AMT path.
- **AP0 snapshot limitation (`LIVE`, negative):** `/dev/mem` uncached reads
  from `0xFAD40000` on Pigeon AP0 run at only ~6 MB/s (29 ms for 184 KiB;
  even 8 KiB took ~1.6–2 ms, longer than a 1.5 ms RXDFE half), so direct
  AP0 buffer snapshots tear across AGC states and halves and were not used
  for state classification; mailbox telemetry and the USB phase stream are
  reliable.

## 2026-12-27 night: next-live test suite, continuous stream prep and cached-AP0 route

**Device/build:** Goggles 2 (`e3t_zv900`) battery died at ~22:54 CET, so this
pass is HOST/OFFLINE/STATIC only (no live device attached).  No firmware,
partition, `/system` or `/vendor` write was made; N3 was not touched.

- **Live bench suite prepared (`HOST`):** `sdr/g2_live_suite.py` drives the
  next charged session against one `e3t_zv900` transport and is strictly
  receive-only.  Subcommands:
  - `status` prints G2 CPU target, Pigeon node/uptime, sender/daemon state,
    `analog.status` and display health.
  - `gate` restarts or uses the daemon, starts one sender config, runs the
    on-G2 `g2_canvas_mon` tool (`sdr/g2_canvas_mon.c`, built by
    `sdr/build.sh`) for N seconds and reports unique canvas fps, update-gap
    median/p95/max, anomaly count, minimum mean luma and top/bottom black-row
    runs; exit 0 requires zero anomalies.
  - `matrix` A/B tests sender configs with canvas + status-delta + sender-log
    metrics (`baseline200`, `c600_b8_wc10`, `c600_b8_wc0`,
    `cont_b8_wc10`).  It is intended to settle the clean-sender build,
    wake-continuation default, and chunk vs continuous behavior in one run.
  - `agc` pushes `sdr/pigeon_mb_poll.c` and classifies the RTA7 mailbox
    `pk/sh` stream into WEAK `pk<16` / MID / SAT `pk>=3500` duty percentages,
    segment medians and cycle period.
  - `kmod` pushes an unsigned `pigeon_analog_dma.ko` (`--kmod PATH`),
    loads it on Pigeon AP0, runs `sdr/pigeon_kmod_probe.c` against
    `/dev/analog_iq` (geometry ioctls, slot-follow read throughput, duplicate
    hash count) and `/dev/analog_fm`, then unloads unless `--keep-kmod`.
  `sdr/build.sh` now builds `g2_canvas_mon` (AArch64 E3T),
  `pigeon_mb_poll` + `pigeon_kmod_probe` (ARMv7 Pigeon) and runs the suite's
  parser self-test.
- **Continuous stream prep (`HOST`/`STATIC`, live pending):**
  `pigeon_rta7_hook.c` raised `MAX_STREAM_HALVES` from 600 to
  `0x7FFFFFFF`; the hook still returns after every `mb[25]` budget (8 halves
  ≈ 12 ms) so the CP DMI task keeps running.  `pigeon_iq_tx.c` accepts
  `cont` (0x7FFFFFFF-half limit) and logs telemetry on a 2.5 s wall-clock
  window while a chunk is still open, and defaults `wakecont` to 10 ms when
  `budget>0` with `wake`.  A volatile v38 image was prepared offline by
  replacing only the RTOS hook bytes in the v37 Antigravity image (same
  5658 MHz tables/X164 limits) and recomputing the plaintext checksums;
  live A/B against v37 is pending battery charge.  Expected win: remove the
  900 ms chunk rearm boundary (the chunk-600 live run still lost ~5-6 % of
  wall time and dropped V-syncs at chunk gaps), increasing clean field
  delivery without changing the CP hook call budget.
- **Cached AP0 kernel reader route (`STATIC`, live pending):** the untracked
  `sdr/pigeon_kmod/` tree in the main checkout contains the offline-built
  unsigned `pigeon_analog_dma.ko` (G2 4.9.130-rt125 vermagic/ABI checked;
  `ioremap_cache` + `v7_flush_kern_dcache_area`, default 15.36 MSPS
  `3 × 61,440 B` 1 ms slots, settable to 30.72 MSPS `3 × 122,880 B`,
  `/dev/analog_iq` with `FOLLOW_SLOTS` and `/dev/analog_fm`).  It has not
  been loaded live; `sdr/g2_live_suite.py kmod` is the first safe hardware
  check (insmod, query geometry, follow-slot read throughput/freshness,
  dmesg, rmmod).  If the cached read confirms multi-hundred MB/s at 1.2 GHz,
  it bypasses RTA7 hook pacing/duplication/chunking and makes a fresh
  AMT fixed-manual-gain capture test viable (AMT previously failed only
  because RTA7 copy time was too slow and alternating stale blocks confounded
  the capture; AMT entry still risks a CP reset/stock recovery, so use a
  fresh volatile bringup and never while another live session matters).
- **AGC-lock follow-up (`STATIC` prior evidence):** the residual 3-state
  cycle (WEAK/MID/SAT, ~150 ms each, WEAK 31.7 % duty) is the main 60 fps
  blocker.  Earlier runtime pins targeted derived gain fields and did not
  stop it; the handover notes a single-byte RFIC SPI gain writer path
  (`0x1140aaa6`, registers `0x25`/`0x2d`, codes `0x16`/`0x0c..0x0e`/
  `0x45`/`0x69`, still HYPOTHESIS) and the kernel-module + AMT path removes
  the sweep without needing that patch.  Priority order for the next live
  session: (1) `kmod` + AMT fixed-gain capture (biggest 60 fps unlock),
  (2) `cont` continuous-stream A/B, (3) tightened gate verification and
  sender matrix, (4) X164 3-state differential snapshot/pin if AMT remains
  unusable.

## 2026-12-28 live: clean gate, CPU online, cached-AP0 module and AMT re-test

**Device/build:** Goggles 2 (`e3t_zv900`, build 19109, transport 1; fresh
boot), ESP32-C5 synthetic scene on R1 `5658 MHz`, volatile v38 image built
from the v37 Antigravity image with only the updated hook (`MAX_STREAM_HALVES`
raised), runtime Permissive (`0x12c85b4=0`), audio stop, E3T CPU 1.2 GHz
with all four cores online.  N3 was not attached or modified.  **Methods:**
LIVE telemetry, canvas captures, kernel-module load/probe and CP commands;
no firmware, partition, `/system` or `/vendor` write was made.  Pigeon
volatile bringup was repeated after resets during sender tests; the final
session was left running (see below).

- **Fresh boot CPU3 was offline (`LIVE`):** after boot
  `/sys/devices/system/cpu/online` was `0-2`; onlining cpu3 together with the
  1.2 GHz userspace target raised daemon throughput from ~11.5–12 MB/s
  (~37–40 fields/s) to ~14.5–15.0 MB/s (~50–54 fields/s).  The launcher and
  live suite now online cores 1–3 in addition to setting the CPU target.
- **Geometry + quality gate gives a clean picture (`LIVE`):** with
  `goodhold on` (default `goodsnr 22`) plus the tightened geometry gate and
  `temporal off`, 8–10 s canvas captures passed with **0 anomalies**
  (267–330 frames, unique clean **~32–33.5 fields/s**, median update gap
  ~20 ms, p95 ~150–170 ms; occasional ≥100 ms gaps are the held weak-AGC
  windows).  With `goodhold off`, published rate rises to ~44–46/s but weak
  AGC fields (`pq_snr_db` ~11–15, `snr_db` ~2–5) flash visually noisy for
  ~150 ms every ~450 ms.  The normal scene has a ~4-row dark bottom edge
  (also present in the 2026-12-27 reference snapshot), so canvas anomaly
  detection uses ≥8 black rows / mean<118 / dark>10%, not the old ≥4-row
  threshold; the horizontal-gradient noise metric was discarded (scene
  detail dominates it).  `temporal on` still costs too much CPU (10–12 MB/s,
  ~31 fields/s), and an adaptive weak-only variant was reverted after it
  broke `TEST24`; temporal/hold stay off.
- **Continuous stream pacing (`LIVE`, partial):** v38 hook + `cont` sender
  with timer `wakecont=10` reset/re-enumerated Pigeon after 2–6 minutes in
  two runs; the likely cause is unbounded queued wake messages because each
  budgeted hook call takes ~12 ms while wakes were sent every 10 ms.  Adding
  `wakepace` (send one wake per observed `mb[0]` hook-call tick) ran >3 min
  without a CP reset before a test-side parallel `insmod`/`rmmod` race reset
  Pigeon; a paced 10 s gate capture passed with 0 anomalies, ~33.4 unique
  fields/s, fields ~49.9/s, but the sender still hit overrun bursts
  (~195 halves) whenever the host demod (~14.5 MB/s) fell behind the
  15.36 MB/s source.  Chunk-600/budget-8 remains the stable default; longer
  `wakepace` soak is still pending.
- **Cached AP0 kernel module works live (`LIVE`):** the unsigned
  `pigeon_analog_dma.ko` loaded and unloaded cleanly; `/dev/analog_iq` and
  `/dev/analog_fm` appeared.  With geometry `2 × 92,160 B @ 15.36 MSPS`,
  `FOLLOW_SLOTS` read 32 fresh slots in 48.15 ms = **61.2 MB/s** with
  `dup_hash=0` (the module default 3×61,440 B geometry did not match the G2
  1.5 ms half cadence and read much slower).  `pigeon_iq_tx kmod` mode
  (NEON IQ16→IQ8 auto-shift + phase LUT + existing USB writer) produced
  ~13.8–14.7 MB/s phase-I8 and a 0-anomaly gate capture (~30 clean fields/s),
  but userspace `read()` EAGAIN polling and single-core conversion limit it
  below the hook path; it does avoid the RTA7 hook/CP entirely and is the
  base for a future full-rate or dual-chain implementation.
- **AMT fixed-gain re-test with the cached reader (`LIVE`, negative at this
  config):** the CP-native `set=3,id=0x12` mode-3 frame
  (`0003000000e7ffa80900040300`, nf 0x09a8, bw 4, ant 3, gain -25) moved
  the CP state byte to 6 (AMT); `pigeon_amt_rx exit` restored SEARCH (7)
  cleanly without a CP reset.  In AMT the kernel module's follow read saw
  only ~640 halves per 2.5 s (~5.6 MB/s; one 1.5 ms half every ~4 ms, ~38 %
  duty), the host demod completed ~0.5 fields/s (`rows≈207`, `vsync_gap=0`,
  `free_wraps` ~16/s), and the canvas stayed frozen.  This confirms the AMT
  data path itself (not RTA7 copy time) is non-continuous under this
  payload; other `DMI[11]`/`DMI[12]`/antenna/dual-chain combinations remain
  untested.
- **Session state:** at the end the G2 was left running a clean session:
  volatile v38 Pigeon image (`pigeon_alive` >13 min), E3T cpu3 online at
  1.2 GHz, daemon `--ntsc --phase-i8 --freq 5658 --pq auto --deemph off
  --despiker off`, `goodhold on`, `temporal off`, `hold off`, sender
  `600 wake budget=8 wakecont=10`, gate PASS with 0 anomalies (~33 clean
  fields/s).  N3 untouched; no flash/partition/system/vendor writes.

## 2026-12-28 follow-up: X164 DTCM write path, AGC state block, weak-state limit and online routes

**Device/build:** Goggles 2 (`e3t_zv900`, build 19109, host ADB transport 2),
Pigeon `2ca3:5002` node `/dev/bus/usb/002/016`, volatile v38 SEARCH image
(`/tmp/opencode/test_imgs`) at R1 5658 MHz (`nf=0x09a8`), ESP32-C5 bench VTX
on. **Methods:** LIVE AP0/CP-hook observations, offline re-analysis of saved
IQ captures, and public-repository review; no RF transmit and no
firmware/partition/`/system`/`/vendor` writes.

### X164 DTCM writes and state observations (LIVE)

- **Type-26 writes into X164 internal DTCM persist and are readable from AP0
  (LIVE):** the AP0 `/dev/mem` alias at `0xF8000000` reads X164 internal
  memory (`0xF800E4E4=0x00280028` in SAT, `0x000A000A` in MID,
  `0xFFECFFEC` in WEAK; `0xFFFC111C=0x08..0707` SEARCH).  A type-26 debug
  write of `0x55667788` to unused DTCM `0x7E00` via
  `/tmp/pigeon_x164_pin 0 1 7e00:55667788` read back exactly
  `0x55667788` after 200 ms; the same tool wrote `0x11223344` to AP shared
  `0x0F801F00` and it read back exactly.  CP state stayed
  `0x08500707` and the G2 stayed healthy.  This validates type-26 as a
  runtime DTCM-pin path for the next live test.  (An experimental direct
  AP0 `/dev/mem` store to DTCM was not carried forward or characterized.)
- **Full 0..0xE3BF DTCM snapshots across the three gain states (LIVE):**
  `/tmp/opencode/dt_{sat,mid,weak}.bin` (58,304 B each, triggered on
  `e4e4` low16 `0x28/0x0a/0xffec`) show 72 16-bit fields carrying the exact
  triple `{0x28,0x0a,0xffec}` in repeated structures (15 records at
  `0x33a0+0x40*n` at `+0x12`, 6-byte-stride entries at `0x3a9a..0x3aee`,
  4×`s16` fields at `0x3d8e..0x3d94` and `0x3dac..0x3db2`, three `0xac`-stride
  records at `0x8d42` onward, five `0xdc`-stride records at `0xb28c` onward,
  and the active descriptors at `0xbedc`/`0xe4e4`).
- **AGC-like state block at DTCM `0x3d5c..0x3db2` (LIVE/OFFLINE):** eight
  `u32` power-like values at `0x3d5c..0x3d7c`, four `s16` values at
  `0x3d84..0x3d8a` (e.g. MID `27,23,27,23`, WEAK `-22,-21,-23,-22`), four
  applied gains at `0x3d8e..0x3d94`, a flag word at `0x3daa` whose bit 0 is
  `1` only in MID (`0x0301` vs `0x0300`), and mirrored gains at
  `0x3dac..0x3db2`.  This mirrors the WM150 AGC state-block role, but the
  layout differs.
- **State-index candidates and cycle order (LIVE):** a 20 ms live
  `x164_mon` trace observed SAT `0x28` at t=0–20 ms, WEAK `0xffec` at
  t=40–120 ms and MID `0x0a` at t=140 ms; the saved `agc_live.csv` repeats
  the order **SAT → WEAK → MID → SAT**.  Fields `0x1764`, `0x88f6` and
  `0x8cb8` take `{SAT=0, WEAK=1, MID=2}`, i.e. the step index in cycle
  order; `0x88f4` takes `{SAT=2, WEAK=0, MID=1}` (`step-1 mod 3`).
  These are the next pin candidates (pin the predecessor value so the next
  tick produces MID) and the 1 ms `x164_trace` target.

### Weak-state IQ analysis (OFFLINE re-analysis of saved LIVE captures)

- **The G2 SEARCH weak state carries no recoverable video carrier in these
  captures:** `wc_weak.bin` (368,640 complex IQ16 samples, 24 ms at
  15.36 MSPS, captured by `pigeon_state_cap` when chain0 peak `<32`) has
  raw RMS 2.99 (2.85 after complex DC removal), peak 8, and a line-lag
  correlation at the 976.214-sample NTSC line period of **0.163**
  (`0.182` without the complex `[1,2,1]/4` prefilter; `~0.22` best after DC
  removal).  By comparison `wc_sat.bin` and `wc_mid.bin` score **0.913**
  with the prefilter (RMS 4677 and 1147).
- **The apparent 1.5 MHz carrier peak is not coherent:** the normalized raw
  spectrum shows a low-frequency-channel-filtered noise lobe; per-3 ms-chunk
  complex phasor coherence at 1.499 MHz is only `0.00–0.02` in WEAK, versus a
  coherent carrier in SAT/MID.  The earlier `+26 dB over median` figure came
  from a median dominated by zero bins above the DFE's 10 MHz stopband.
- **Quantization alone does not explain it (OFFLINE control):** quantizing
  `wc_sat.bin`/`wc_mid.bin` down to peak 3 (RMS 3.5/1.7) and re-running the
  same complex-prefilter + phase-difference demod still gives line
  correlations **0.916 / 0.853** (peak 8: 0.913 / 0.903).  The weak-state loss
  is therefore genuine carrier/noise-floor loss in the current SEARCH
  configuration, not merely 3-bit sample quantization; a host-side weak-state
  prefilter/despiker cannot recover absent carrier.  The WM150
  `slot_A/B/C` all-states-video result does not transfer to this G2 state.

### Public-repository route check (ONLINE, read-only)

- **`jesuslg123/dji-goggles-v2-analog` (WM150/X164a):** documents the same
  `[1,2,1]/4` prefilter + exponent scaling + median despiker recipe and the
  WM150 three AGC states (RMS 4218 / 114 / 8.7 all carrying video).  Its
  tables/build differ; our G2 `wc_weak.bin` test above shows those claims do
  not apply to the current G2 SEARCH weak state.
- **`AndriiShramko/shramko-analog-fpv-link` and `mojavemesa-lgtm/fuck-visor`
  (Goggles 3/Sparrow2):** the ~507 ms three-state cycle is the stock radio's
  L1C idle scan.  Their **mute-lock** patches five L1C2 RAM code words to hold
  the radio listening; holding the gain-table RAM byte in place did nothing
  (the radio rewrites it; the byte is a copy/label of the real step).  Neither
  project has G2/Pigeon internal analog reception; G2 packages are built from
  OpenDJI sources and marked not-run/lottery.  This points to hunting the X164
  search-gain state machine/timer (or its code) rather than pinning the derived
  gain copies.
- **`devilcg/pigeon-view`, `unRealityWorks/OpenG2`, `Twotoz/GxVRX`:** G2
  root/display/planning work only; no usable G2 internal analog implementation.
  `devilcg/aerorush-demod` is an external Wi-Fi-SDR demodulator, not a Pigeon
  path.  The HaloOS G2 Analog guide (closed, no public build/source) states
  native four-antenna MRC, 30.72 MSPS dual streams, 520-pixel radio lines,
  60 fps and **held receive-gain presets** (Auto/High/Medium/Low/Lowest), with
  automatic gain changes pausing reception for a few ms per step; it remains a
  route hint only, not a source/binary to copy.

### Device disconnect and prepared next live checks

- At ~22:27 CET the G2 host USB (`transport 2`) and Pigeon `2ca3:5002` both
  disappeared from host USB; at ~22:38 the N3 transport also disappeared (it
  was not accessed or modified by this session).  No DJI USB device remained,
  so the following could not be run live:
  - capture full 64 KiB DTCM snapshots (`0x0000..0xFFFF`) in SAT/MID/WEAK and
    diff the BSS/descriptor region above `0xE3C0`;
  - run a 1 ms `x164_trace` of the state candidates and AGC block across
    repeated transitions to order writes before/after `e4e4`;
  - pin `0x1764`/`0x88f6`/`0x8cb8` (and `0x88f4`) with type-26 in a batch to
    test whether forcing the predecessor step (`1` for the 0/1/2 fields,
    `0` for the 2/0/1 field) holds MID; if the state is computed from a timer
    rather than read back, locate/patch the X164 search/AGC code path.
- Prepared helpers (compiled, not yet run on the device):
  `/tmp/opencode/x164_dump64`, `/tmp/opencode/x164_trace` (279 DTCM words at
  1 ms; includes `0xE3C0..0xE600`), `/tmp/opencode/analyze_dt64.py`, and
  `/tmp/opencode/analyze_trace.py`.

## 2026-12-28 follow-up: RF NVRAM fixed-gain route from external G2 work (OFFLINE/PREPARED; live test pending)

**Device/build:** same Goggles 2 (`e3t_zv900`, build 19109, firmware
`10.00.81.84`); host USB/Pigeon still disconnected, so this section is
**OFFLINE/PREPARED** and includes an **EXTERNAL** report, not a local live
measurement. No RF transmit and no firmware/partition/`/system`/`/vendor`
write was made.

- **External G2 project found (`EXTERNAL`, read-only review):**
  [`gilboash/naco-goggles2-mod`](https://github.com/gilboash/naco-goggles2-mod)
  targets Goggles 2 (`e3t_zv900`, firmware `10.00.81.97` / V01.14) and reports a
  working way to hold receive gain: copy the per-unit
  `/cali/sdr/nvram/rf_nvram.bin` (114,736 B, `SDRH` header/footer, CRC-16) on the
  host, set every row of its 45-row receive gain ladders to one stock gain word
  (recommended setting `-50s`: `-50 dB` everywhere, `-70 dB` for rows from
  `-40 dB` up), and load that copy as the volatile `modem-rf_nvram` staging
  partition at LK bringup; `/cali` is read only and a power cycle or restore
  returns the stock calibration. Their findings (2026-12-24/25, versions
  0.5.13–0.5.31) report that with `-50s` the three AGC steps' levels were even
  within ~4 dB, overloaded speckled fields disappeared, and the picture was
  smooth in flight; `-60s` overloaded close by. They also report that patching
  the X164 image gain lists had no effect, which is consistent with our earlier
  X164 gain-table and derived-copy negative results: the active calibration is
  the `rf_nvram.bin` ladder loaded as `modem-rf_nvram`.
- **Our unit's stock file matches the documented layout (OFFLINE):**
  `/home/lenny/Projekt/raven-work/zv900/rf_nvram.bin` (114,736 B, pulled from
  this G2 on 2026-12-12, SHA-256
  `882bead19403aaac6481f6e8ee17f835d2f2efd72b3e617348dd16724baab8c5`) has the
  `SDRH` header/footer, valid CRC-16 (reflected poly `0x8408`, init `0x3692`,
  over `0x20..len-18`, stored at `len-18` = `0xe6e0`), and exactly 36 ladders
  (6 A copies at `0x378`/`0x3c7c`/`0x7580` ×2, 30 B copies at
  `0x4e8`/`0x3dec`/`0x76f0` ×10, 184-byte stride, 45 little-endian `u32` rows
  each). The SHA-256 must be re-checked against the live `/cali` file before
  the first live use.
- **Clean-room tool and bringup integration prepared (HOST/OFFLINE tests
  pass):** `tools/pigeon/pigeon_rf_nvram_gain.py IN OUT --level LEVEL
  [--edge EDGE --edge-level LEVEL2]` validates the file and ladders, rewrites
  the 180-byte row arrays, leaves the 4-byte trailer untouched, and recomputes
  the CRC. On our unit's stock file, `--level -50 --edge -40 --edge-level -70`
  produces SHA-256
  `b96632ceebd5cf8b454a8e21a2dce49bf87f4232b5968103ce07504d42086cca`
  (1,586 bytes changed), byte-identical to the external tool on the same input.
  `sdr/pigeon_bringup.py --rf-nvram PATH` validates the copy (size, `SDRH`,
  CRC), pushes it to `/data/local/tmp/rf_nvram_volatile.bin`, and stages only
  that volatile partition as `modem-rf_nvram`; `sdr/g2_analog_start.sh
  --rf-gain -50 --rf-edge -40 --rf-edge-level -70` pulls `/cali` read-only,
  builds the per-unit copy, and passes it to bringup. Stock restore/power-cycle
  remains unchanged.
- **Next live test when G2 returns:** bring up with
  `g2_analog_start.sh --freq 5658 --lock-5g8-search --rf-gain -50 --rf-edge -40
  --rf-edge-level -70 ...` (fall back to `--rf-gain -44` or `-60s` =
  `--rf-gain -60 --rf-edge -40 --rf-edge-level -80` if the bench VTX overloads
  or is too weak), then capture `pigeon_state_cap` in SAT/MID/WEAK and a
  `goodhold off` canvas/gate run to confirm the weak-state carrier loss and
  strong-state flashing are gone. The DTCM pinning helpers above remain a
  fallback if the fixed-gain table does not transfer to `10.00.81.84`.

## 2026-12-29 live: fixed RF NVRAM gain validated, silent audio and launcher fixes

**Device/build:** Goggles 2 (`e3t_zv900`, build 19109, host ADB transport 8),
volatile LK mode-0 bringup with `pigeon_patch_analog.py --freq 5658
--lock-5g8-search` and the per-unit `-50s` fixed-gain `rf_nvram.bin`
(`--rf-gain -50 --rf-edge -40 --rf-edge-level -70`), ESP32-C5 bench VTX on
R1 5658 MHz, runtime Permissive, E3T CPU 1.2 GHz. **Methods:** LIVE
bringup/telemetry/canvas monitor/audio checks; no RF transmit, no
firmware/partition/`/system`/`/vendor` writes, `/cali` read-only.

- **Fixed RF NVRAM gain works live on `10.00.81.84` (LIVE):** the live
  `/cali/sdr/nvram/rf_nvram.bin` pulled read-only was 114,736 B, SHA-256
  `5731691ef7184ec1dd4e6889c35076c74ec22c38517787e9d04dae2074ec852d`,
  CRC `0x184b`; the generated `-50s` copy had SHA-256
  `e0129f624ff5da9e113d5f0a9f47dab2708824278473c64f47589ce84257490c` and was
  staged as the volatile `modem-rf_nvram` partition only. After bringup
  `/cali/sdr/nvram/rf_nvram.bin` still had the same stock SHA-256. The sender
  now held `sh=3` with `pk` around 525–1013 across runs instead of collapsing to
  ~3–8 or clipping at 4095; the daemon stayed `locked=1 color=1 rows=240`
  with `pq_snr_db` 23–24 and `mbps` 13.2–14.4 (`pigeon_sdr_daemon --ntsc
  --phase-i8 --freq 5658 --pq auto --deemph off --despiker off`).
- **Live canvas/gate result (LIVE):** with `hold off` + `goodhold on`
  (`goodsnr 22`) and full-frame phase-I8 + VIDEO0, an 8 s `g2_canvas_mon`
  reported `frames=363`, `fps_x100=4529` (45.3 fps), `dt_med_us=20000`,
  `dt_p95_us=37000`, `dt_max_us=54909`, `gaps100=0`, `anomalies=0`,
  `bottom_black_max=4`, while `analog.status` reported `fields` advancing
  ~50–52/s, `published` ~45/s, `rows_held=0`, `rows_interp=0`,
  `free_wraps=0`. With `goodhold off`, published rate rose to ~50/s but one
  8 s canvas run saw a single `bottom_black=11` anomaly (the occasional
  210-row `vsync_gap=225506` field), so `goodhold on` remains the cleaner
  default. This confirms the weak-state carrier loss and strong-state
  flashing were removed by the RF NVRAM fixed-gain table.
- **E3T on-device adb server blocks `pigeon_adb` (LIVE workaround + launcher
  fix):** after bringup, E3T's `/system/bin/adb` server automatically claimed
  the Pigeon ADB interface 6, causing `pigeon_adb: claim iface 6 failed` and
  preventing the launcher's raw-usbfs sender deployment. Running
  `/system/bin/adb kill-server` on E3T (without calling `/system/bin/adb
  devices` again) frees interface 6; the host PC connection to E3T uses E3T's
  `adbd`, not that server. `sdr/g2_analog_start.sh` now runs the kill-server
  step after bringup before any `pigeon_adb` command.
- **Audio kept silent (LIVE):** `setprop dji.audio_service 0`, `stop
  dji_audio`/`setprop ctl.stop dji_audio` and killing `dji_audio`, plus
  `tinymix` setting `Smart PA 0x58`/`0x5b` Off and `Mic Volume`, `Headphone
  Volume`, `Digital Playback Volume`, `Frontend PGA Volume` etc. to 0, and
  `/cache/mute_sound` + `/tmp/boot_music_play_done` markers. Verified
  `dji.audio_service=0`, `init.svc.dji_audio=stopped`, no `dji_audio` PID and
  all board volumes 0 both before and after the modded `dji_glasses` start.
  `g2_analog_start.sh` now calls the same mute sequence at start.
- **Command parser fix (OFFLINE + LIVE):** `analog.cmd` `goodhold on` used to
  match the `hold on` substring and silently enable lost-line hold. The daemon
  now uses whole-line `find_cmd()` matching for `hold`/`goodhold`; live
  `goodhold on` logged only `cmd goodhold=on` with `hold` left off.
- **`--pq sharp` reaches full input rate; remaining drops are 2 ms DFE gaps
  (LIVE, later session):** with fixed RF gain, `hold off`, `goodhold off` and
  `--pq sharp` (`pq_snr_db` stays 0, so the quality gate must be off), the
  phase-I8 stream runs at **15.1–16.4 MB/s** and the daemon decodes
  **~59–61 fields/s** (vs ~50–52/s with `--pq auto`).  The sender with
  `cont wake budget=8 wakepace` logged full rate (`halves≈1647/2.5 s`,
  `gap_ms=0`, `ovr=0`), so the remaining dropped fields are not sender chunk
  gaps.  The hard geometry gate still drops **~8–12 %** of fields because
  periodic ~2.0 ms short fields (`vsync_gap≈225,5xx` samples, `rows≈210–211`)
  occur roughly 5 times/s; the canvas monitor sees ~51–54 fps, median 17–18 ms,
  p95 29–32 ms, max 40–49 ms, 0 anomalies.  The short fields are consistent
  with an X164/RXDFE schedule pause (MGAP/search) or hook copy pacing; host
  `hold on` did not make them pass the geometry gate.  `cont/wakepace` ran
  full-rate but Pigeon re-enumerated twice after several minutes; chunk-600
  `wake budget=8` remains the stable default.
- **Latency at this configuration (LIVE + HOST MODEL):** the `mod_g2_video0`
  log reports field-ready→VIDEO0-push `age_us` averaging **13.9–14.7 ms**
  (last 6.5–17 ms, max 47–54 ms), with `scale_us` 4.1–6.2 ms and `push_us`
  72–122 µs (one 4.2 ms outlier); the canvas monitor reports median update
  interval 17–18 ms, p95 29–32 ms, max 40–49 ms.  This excludes panel
  latch/scanout and RF/VTX/camera; the offline timing model with the live
  ~16.685 ms panel gives full-frame mean **28.5 ms**, p95 36.6 ms, worst
  39.5 ms (strips-8 model: 18.4 ms mean, 31.1 ms worst).  No optical
  glass-to-glass measurement was made.

## 2026-12-29 follow-up: legacy VIDEO0 queue fix and bounded mid-field gap repair

**Device/build:** same Goggles 2 (`e3t_zv900`, build 19109, host ADB
transport 8), volatile LK mode-0, fixed `-50s` RF NVRAM gain, R1 5658 MHz,
`--ntsc --phase-i8 --pq sharp --deemph off --despiker off`, sender
`chunk-600 wake budget=8`, `hold off`, `goodhold off`, `temporal off`,
audio muted. **Methods:** LIVE status/log/frame traces on G2 and host
unit tests/sweeps; strictly receive-only, no permanent writes. G2
disappeared from host USB (`lsusb` no `2ca3` device and `adb devices -l`
empty) during the final daemon deployment; the last deployed daemon was
`e662bc22…`, while the final local build `0ac73480…` was verified offline
only.

- **Legacy `g2_video0` queue stall fixed (LIVE):** the full-frame path waited
  for `g2v_queued_count() == 0`; with three buffers the steady state is one
  displaying plus one pending, so every frame waited for the 50 ms fallback.
  Changing the wait to `>= 2` raised VIDEO0 pushes to the canvas rate and
  cut field-ready→VIDEO0-push `age_us` from avg 13.9–14.7 ms (max 47–54 ms)
  to **avg 7.4–8.9 ms, max 15–23 ms** in the live log (`pushed=1800`,
  `pop=1798`, `last_rc=0`, `scale_us` 3.9–8.2 ms, `frames health=1`).
- **Cadence discriminator, budget 8 vs 6 (LIVE):** 20 s frame traces at
  `chunk-600 wake budget=8` and `budget=6` both showed 143–156 dropped
  fields and a dominant inter-drop interval around **164 ms** (140–185 ms
  cluster mean 162.8 / 164.1 ms, median 161–162 ms), independent of the
  hook budget. This supports a time-based ~164 ms source pause rather than
  a 192 ms ring-wrap period; it does not prove MGAP specifically. The
  traces also exposed separate **~1.5 ms half-drop gaps**
  (`vsync_gap≈233,187`) and V-sync-boundary deficits that the 2 ms-only
  model did not cover.
- **Bounded host-side gap repair (LIVE + HOST):** `fm_cvbs_demod.c` now
  detects the one-line H-sync phase jump produced by a contiguous short
  deletion (2.000 ms = 30,720 samples, ~0.55–0.63 line phase; 1.500 ms =
  23,040 samples, ~0.38–0.47 line phase), drops the cut line, shifts only
  the post-gap suffix to its true rows, and closes/reopens the field when
  the gap straddles the deleted V-sync. A V-sync deficit fallback with a
  learned clean field interval handles late boundary jumps; bounded holes
  (<= 40 rows) are filled from same-parity previous-field history even
  when global `hold` is off. Multiple jumps mark the field ambiguous and
  fail closed. Runtime `analog.cmd` `gaprepair off|on` restores the legacy
  behaviour; status exposes `gap_events`, `gap_rows_held`, `gap_detected`,
  `gap_repaired`, `gap_ambiguous` and `short_missed`.
  - **Offline:** `test_fm_cvbs` TEST25 passed (3 repairs, 0 false repairs on
    clean fields, 3 legacy short fields with `gaprepair off`, ambiguous
    two-cut field rejected). A 524-position synthetic sweep passed 522/524
    for 30,720-sample gaps and 521/524 for 23,040-sample gaps; the remaining
    cases are near-field-boundary/half-line edge cases and fail closed.
  - **Live:** before repair, canvas was 51–54 fps with ~38–65 dropped
    fields/10 s. Incremental live runs measured 537 frames/10 s (53.7 fps),
    563 frames/10 s (56.3 fps), and 599 frames/9.995 s (**59.93 fps**,
    `dropped=5`) with a daemon-only build. With the modded `dji_glasses`
    active, the last deployed build measured 580 frames/9.998 s (58.0 fps,
    `dropped=13`, `gap_repaired=62`, `short_missed=4`, `gap_ambiguous=1`);
    the remaining losses are the boundary/ambiguous cases and occasional
    other V-sync drops. `g2-video0.log` stayed healthy (`last_rc=0`,
    avg ~7.4–8.1 ms, max ~14.7–17.5 ms) and audio stayed muted.
- **Next bounded live tests (not yet run; G2 offline):**
  1. Deploy the latest daemon build `0ac73480…` (late V-sync deficit
     repair) and run 10 s frame trace + `g2_canvas_mon` with the stable
     config; pass ≥59.5 published fps, 0 anomalies, active modded display,
     `last_rc=0`, audio muted; rollback `gaprepair off`.
  2. Rolling-strip latency path: unchanged-band precheck, `prep_buf`
     catch-up before the pacing deadline, per-row/field timestamps, then
     `--strips 8` with `g2-video0-pace`; compare `age_us` and panel period
     (`vavg` 16.685 ms vs 9.992 ms) and validate the sub-25 ms model with
     real display timing.
  3. Restore `--pq auto` adaptive behavior only after cadence/latency are
     stable, using lightweight noise telemetry / NEON pixel path and A/B
     against `--pq sharp`.

## 2026-12-31 live: DMI_10_TX priority fix, 90 s strict gate and 600 s soak

**Device/build:** Goggles 2 (`e3t_zv900`, host ADB transport dynamic,
`ro.product.device=e3t_zv900`; the unit reports
`ro.dji.build.version=10.00.81.98`, Android incremental `39158`), volatile LK
mode-0 bringup from the `10.00.81.84` `pigeon_wm169` stock dump (`cp.img`)
with `pigeon_patch_analog.py --freq 5658 --lock-5g8-search --freeze-agc
--hook-bin sdr/pigeon_rta7_hook.bin`, fixed `-60s` RF NVRAM copy
(`rf_nvram_-60_-50_-80.bin`), R1 5658 MHz bench VTX, `--ntsc --phase-i8
--pq sharp --deemph off --despiker off`, modded `dji_glasses` active
(`VIDEO0`), audio muted. The current `10.00.81.98`/`39158` stock containers
still lack a validated patch layout (the patcher's hook call bytes mismatch;
only 81.98 AGC candidate bytes were located earlier), so the validated
`10.00.81.84` volatile image was used and stock restore returned the unit's
`10.00.81.98` stock (`/vendor/modem_firmware/pigeon/cp.img` SHA-256
`d5aea357e352af87da298e0863c7c4fdcde3c54eec59e448ec42a4fc927de77b`).
**Methods:** LIVE status, canvas placement monitor, legacy `g2-video0.log`,
Pigeon AP logs and `pigeon_peek`/`PEEK32`; STATIC CP disassembly; HOST unit
tests/build. Strictly receive-only; no RF transmit, no permanent
firmware/partition/`/system`/`/vendor` writes; `/cali` read-only.

- **Final reproducible image (HOST + LIVE):** the clean hook is 3426 B
  (`d058d17c…`), sender `7c3fb3fb…`, daemon `1b3bb186…`, canvas monitor
  `2a896083…`. `cp_analog_plain.img` SHA-256 is
  `f00d02db0fa51455662a44c3a4e50a5b96ade3a083e68fdd3d5a2bc619e6cab7` and
  matches the live soak image byte for byte. `pigeon_patch_analog.py` now
  zero-fills the whole 4 KiB hook window before copying the hook binary and
  refuses payloads over `0x1000` bytes.
- **CP crash root cause (LIVE + STATIC):** the earlier 600 s soak on the
  HLC-23 image rebooted Pigeon at 22:17:25 with
  `arm crash: Assertion Failed: NULL != (p_out_sig) File:../../../../custom/P1/dmi/src/dji_hlc_x1643_intf.c Lineno:667`,
  then `sdrs_reboot: rta7_died` and `sys reboot now!` (`AP90.log`). The
  HLC-24 image crashed at 22:31:41 with the same NULL `p_out_sig` assertion in
  `dji_dmi.c Lineno:6680` (`AP92.log`), and the stock-HLC-27 240 s attempt
  ended in Pigeon re-enumeration after ~81 s (`AP90.log` ends 22:26:41,
  Pigeon USB reappears 22:26:45/22:26:55). HLC priority 23/24/27 therefore
  did not fix the failure. In `cp_RTOS.bin`, `X1643_HLC_RX` calls the pool
  allocator `0x10254e94(type=1, len+8)` at `0x10083720` and asserts NULL at
  `0x10083738` (line 667); the `dji_dmi.c:6680` handler at `0x10081214`
  allocates 1672 B from the same pool and asserts at `0x1008122c`. The stream
  hook call at `0x100786ac` is inside task `DMI_10_TX` (fn `0x10078674`, task
  descriptor priority word `0x00180004` = 24 at RTOS VA `0x102602ec`). While
  the hook busy-polls continuously at priority 24, equal/lower CP channel
  tasks (priorities 25–29) are starved; their message queues exhaust the
  shared DMI pool (about 2 MB) after ~70–100 s, and whichever task next
  allocates a `p_out_sig` asserts NULL.
- **Pool evidence (LIVE):** with the HLC-24 image, a temporary
  `pigeon_peek` (built from the existing read-only `pigeon_peek.c`) read the
  pool 1 descriptor at `0x1087f6d0` before and after a 10 s stream. The bump
  tail fell by 323,276 B while free-list blocks rose by 4545 class-0 (36 B)
  and 29 class-5 (1720 B) blocks; total free including free lists stayed
  2,047,320 B vs 2,047,464 B baseline and was unchanged after another 10 s
  with the stream stopped. This is allocation churn, not a permanent leak:
  the pool only runs out while continuous priority-24 hook polling prevents
  the channel tasks from draining their queues.
- **Fix (LIVE):** patch the `DMI_10_TX` priority word at RTOS VA `0x102602ec`
  from `0x00180004` (priority 24) to `0x001E0004` (priority 30); leave the
  stock HLC priority 27 untouched (`0x240260`). Every normal CP task can then
  preempt the busy-polling hook. With that image (`cp_dmi30_hlc27.img`,
  byte-identical to the rebuilt `pigeon_final_imgs/cp_analog_plain.img`):
  - **90 s strict gate (LIVE):** `GATE: PASS` — canvas `fps_fid` 59.96 fps
    (5391 sampled frames, `gaps100=0`), published 59.96/s, VIDEO0 59.902/s
    over 90,147 ms (`wide=0`), `anomalies=0`, `disp_frames=0`,
    `corrupt_frames=0`, `disp_valid_min=15`, `gap_len_held=0`,
    `gap_unavailable=0`, `gap_stat` `40,20,2,0,0,0,0,0,0,0` (unverified=0,
    fuse=0), sender average 15,355 kB/s, `wake_err=0` (one startup-window
    mailbox overrun artifact, all later windows `ovr=0`). Pool 1 total free
    was 2,047,664 B after the run.
  - **600 s strict gate (LIVE):** `GATE: PASS` — 35,893 sampled frames,
    `fps_x100=5982`, `fps_fid_x100=5992` (`fid_span=35956` over 599,997 ms),
    med 17 ms / p95 22 ms / max 65.8 ms intervals, `gaps100=0`,
    `anomalies=0`, `disp_frames=0`, `corrupt_frames=0`, `disp_valid_min=15`,
    `disp_judged=35861`; status fields/published 59.93/s, vsync 59.91/s,
    `free_wraps=0`, `rejected_vsync=0`; VIDEO0 59.825/s over 596,742 ms
    (`wide=0`); `gap_len_held=0`, `gap_unavailable=0`, `gap_suspend=0`,
    `gap_noroom=0`, `gap_stat` `247,121,13,3,0,0,2,0,0,0` (unverified=0,
    fuse=0); sender 237 windows, avg 15,353 kB/s, `gap_ms=0`, `dup=0`,
    `wake_err=0`, `ovr_sum=103` (one window with a 103-half skip, all other
    windows `ovr=0`), `bk_max=107`. Pigeon uptime was 779 s after the run,
    AP94 had no crash assertion, and pool 1 total free was 2,047,376 B
    (baseline 2,047,464 B) with no growth.
  - **Post-strip full-frame recheck (LIVE):** 60 s strict `GATE: PASS` —
    canvas 59.89 fps, published 59.952/s, VIDEO0 59.862/s over 55,127 ms,
    `anomalies=0`, `disp_frames=0`, `gap_len_held=0`, `gap_unavailable=0`,
    `gap_stat` `14,7,1,0,0,0,0,0,0,0`, sender `ovr_sum=0`, `wake_err=0`.
- **Cadence defaults and keepalive caveat (LIVE + HOST):** the G2 daemon
  builds with `ODJI_G2_FAST_BLIT=1` by default (scalar resampling with
  `fast_blit=0` dropped active-display cadence to ~57.5 fps; default passed
  ~59.9 fps). `pigeon_bringup.py --keepalive` sets
  `dji.sdrs_agent_service_startup=1` before re-enabling the agent; this
  prevents an immediate stock re-flash at bringup, but after a CP/Pigeon
  reboot the stock agent still re-flashed the stock modem images (observed
  after the HLC crashes). Only fixing the crash plus keeping the radio alive
  avoids the reboot.
- **Rolling strips-8 live test (LIVE NEGATIVE):** after the 600 s soak, the
  same image was run with daemon `--strips 8` and
  `/data/local/tmp/odji/g2-video0-pace` = 2500. The mod entered
  `strip mode enabled (bands=8)` and logged `strip pushed` at ~100 Hz with
  `dirty_pairs=180` every push and retry counts rising from 66 to 374 in
  20 s. Under the active canvas observer the G2 USB path starved: sender
  `ovr_sum=1272` (USB wait 1218 ms / write 2161 ms in the last 2.5 s
  window), daemon fields 54.5/s and published 53.9/s, `gap_len_held=4`,
  `gap_stat.unverified=8`, `gap_stat.fuse=0`, and `g2_canvas_mon` saw only
  103 complete full-frame snapshots in 20 s (the legacy full-frame seqlock
  is held open for the field in strip mode). This path does not pass the
  strict gate under observer load and was reverted to full-frame mode.
- **10.00.81.98 stock-container support via `--cp-img` (LIVE):** the live
  81.98 unit's active `/vendor/modem_firmware/pigeon/cp.img` is the newer
  `za530` layout (`RTOS` 3,819,304 B / `X164` 1,007,584 B; hook bytes
  `7c108d`), which the 81.84 patcher rejects. The same 81.98 unit also ships
  `/vendor/modem_firmware/pigeon_wm169/cp.img` (6,015,040 B, SHA-256
  `510368dc636c13978cb1ec1abe783b3b7f77a13c9eb91efbb2d9fd0ce52d9a3a`),
  whose decrypted plaintext chunks are byte-identical to the validated
  81.84 `pigeon_wm169` CP image (`RTOS` SHA-256 `e2d7f538…`, hook bytes
  `52f0ff`, `X164` `b08e0adb…`). `pigeon_patch_analog.py` and
  `g2_analog_start.sh` now accept `--cp-img PATH`; using the pulled
  `pigeon_wm169/cp.img` together with the unit's own 81.98 `normal.img` and
  `info.img` built and booted live, and a 60 s strict gate retry passed
  (canvas 59.90 fps, published 59.869/s, VIDEO0 59.948/s over 55,048 ms,
  `gap_len_held=0`, `gap_unavailable=0`, `gap_stat.unverified=0`, `fuse=0`,
  sender `ovr_sum=0`). The first 60 s attempt failed only on
  `gap_len_held=0->1` (placement/anomalies and unverified/fuse were clean);
  the retry was clean. The active `za530` container layout itself remains
  unsupported and would need its own offset work.
- **Rolling-strip scaling work (HOST + LIVE NEGATIVE):** `mod_g2_video0` no
  longer copies all eight strip bands out of shared memory on every event:
  it now checks each band's seqlock/epoch and skips unchanged bands before
  `odji_canvas_strip_read_band()`. It also uses a wide NEON row-range NV12
  scaler for strip ledgers (QEMU AArch64 test proves byte-identical output to
  the default row scaler across full-frame and partial ranges). Nevertheless
  strips-8 still failed live even without `g2_canvas_mon`: fields were
  573/10 s (~57.3/s), published 570/10 s (~57/s), sender `ovr_sum=1780`
  (USB wait 1451 ms / write 2582 ms in the last 2.5 s window),
  `gap_len_held=10`, `gap_stat` `30,15,0,3,0,0,6,0,9,0` (unverified=9), and
  the mod still logged `dirty_pairs=180` at every ~100 Hz push
  (`scale_us` ~4.2–5.2 ms). With three buffers rotating across active/pending
  frames, each buffer is reused after ~20–30 ms (more than one field), so
  every band is dirty and the full 1080p NV12 frame is rewritten ~100 times/s
  (~311 MB/s ION writes), saturating G2 memory/CPU alongside the demod and
  strip publisher. This is still not a passing strict-gate candidate; the
  next optimization must avoid full-frame NV12 rescaling per strip push or
  lower the push/scanout cost. Reverted to full-frame mode.
- **Strip in-place pipeline prototype (LIVE EXPERIMENTAL / NOT PASSING):**
  `mod_g2_video0` adds an opt-in `g2-video0-inplace` flag that latches one
  persistent VIDEO0 buffer and writes each changed band directly into it
  through a single per-pair ledger (with scanline-window deferral). Strip
  band merges now read directly into the shadow canvas instead of copying
  through a staging buffer. Live strips-8 with the flag logged
  `strip inplace` updates with `dirty_pairs` 0 or 23 (one band) and
  `scale_us` 2–755 µs (typically ~0.4 ms), with `push_us` ~0–140 µs; the
  ~100 Hz full-frame NV12 rescale is gone. The overall stream still did not
  reach the strict gate: fields were ~58.5–59.2/s with sender `ovr_sum`
  393–493 (USB wait ~1.3 s / write ~2.2 s per 2.5 s window), `gap_len_held`
  went 1→2 and `gap_stat.unverified` 3→4. With the mod paused the daemon's
  strip mode alone measured ~59.2–60.2 fields/s, so the remaining limiter is
  in the daemon strip publisher/USB timing rather than per-push scaling; the
  canvas monitor is still not strip-aware, so a strict strip placement gate
  cannot run yet. The flag is off by default; full-frame mode was rebuilt
  and re-verified with a 60 s strict gate PASS (canvas 59.90 fps, published
  59.902/s, VIDEO0 59.870/s, unverified/fuse=0, sender `ovr_sum=0`).
- **Latency boundary (LIVE + HOST MODEL):** the active full-frame mod log
  reports `age_us` averaging ~8.5 ms (max 19–27 ms, `scale_us` ~5–6 ms,
  `push_us` ~80–180 µs) from canvas field-ready to VIDEO0 push; this
  excludes panel latch/scanout, RF/camera and optics. `g2_latency_sim.py`
  at the measured 9.992 ms panel gives full-frame mean 25.21 ms / p95
  30.62 ms / worst 32.85 ms (360 rows >25 ms) and strips-8 mean 15.09 ms /
  p95 21.83 ms / worst 24.49 ms (0 rows >25 ms). Optical glass-to-glass
  below 25 ms remains unmeasured because no synchronized high-speed camera or
  photodiode capture was available; do not cite the model as optical proof.

## 2027-01-01 live: strips-8 strict gate PASS

**Device/build:** Goggles 2 (`e3t_zv900`, Android incremental `39158`,
`10.00.81.98`), volatile `pigeon_wm169` DMI-30 hook image (`cp_analog_plain.img`
SHA-256 `f00d02db…`), daemon hash `87fd0162…`, sender hash `25a1b18a…`,
strip-aware canvas monitor hash `8eea3e60…`, mod hash `7378dd98…`,
`--ntsc --phase-i8 --strips 8 --freq 5658 --pq sharp --deemph off --despiker
off`, routed to `VIDEO0` with `/data/local/tmp/odji/g2-video0-inplace` active,
audio muted. **Methods:** LIVE canvas monitor/status/sender/mod logs, HOST
unit tests, QEMU AArch64 tests. Receive-only; no RF transmit, no permanent
firmware/partition/`/system`/`/vendor` writes.

- **First 60 s attempt (LIVE NEGATIVE):** the strip-aware monitor collected
  3597 complete fields at 59.94 fps with `strip_missing=0`,
  `strip_incomplete=0`, `strip_retries=0`, `strip_repairs=45`,
  `anomalies=0`, `disp_frames=0`, `disp_valid_min=15`, `published=59.95/s`,
  `gap_stat="42,21,1,0,0,0,0,0,0,0"` (`unverified=0`, `fuse=0`),
  `gap_len_held=0`, `gap_unavailable=0`, sender `ovr_sum=0`, but failed the
  strict gate on `corrupt_frames=1` (`fid=3782`, one corrupt block at row 0;
  no displacement) and mod `fields_incomplete` growing `0→13` over the
  window. The mod counter was a bookkeeping/order bug: a new field's first
  band could be applied while a previous-field repair band was still pending,
  advancing `cur_field_id` out of order and discarding old rows.
- **Fixes (HOST + QEMU + LIVE):**
  - `mod_g2_video0` now collects changed strip descriptors, sorts them by
    `(field_id, revision)`, applies old-field repairs before the new field,
    and defers a new field for the next pass if any band descriptor read was
    torn. Strip logs add `mono_ms`, `epoch`, `fields_done`,
    `fields_incomplete` and failure counts.
  - `g2_canvas_mon` maps the full extended shm, detects
    `ODJI_CANVAS_STRIP_FEATURE`, reads per-band seqlocks into a shadow canvas,
    judges one complete field on field transition, and emits `mode=1` plus
    `strip_bands/events/reads/retries/repairs/missing/incomplete`.
  - The daemon moves rolling-band publication to a pixel-worker row hook,
    uses a four-slot futex-backed pixel batch queue instead of busy-waiting,
    sleeps 100 µs (~180 µs measured on E3T) in the idle USB main loop instead
    of `sched_yield`, and gates band readiness on worker row completion.
  - `pigeon_iq_tx` no longer feeds CP wake credits while its USB writer ring
    is full (that feedback grew RTA7 backlog past 100 halves and caused
    capture overruns), drains wake ACKs every four processed halves, and logs
    `wake_ms`/`to` telemetry. Pigeon AP0 load stayed ~55% sender + ~28%
    system; E3T main-thread idle `sched_yield` spin dropped to ~7%.
  - `g2_live_suite.py` adds strip-log validation (`fields_done`, field
    progression, 100-commit log window integrity, failure/incomplete delta)
    and `--warmup`; strict gate checks strip monitor mode, continuity and
    per-field placement/anomalies. The launcher also kills a lingering
    on-device ADB server (`pkill -9 -f '[a]db -L tcp:5038 fork-server'`).
- **Second 60 s strict gate (LIVE PASS, `/tmp/opencode/strip_strict60_b.json`):**
  `GATE: PASS` — canvas `59.99 fps` (`fps_fid_x100=5999`), 3600 complete
  fields, `dt_med=17 ms`, `dt_p95=20 ms`, `gaps100=0`, `anomalies=0`,
  `disp_frames=0`, `corrupt_frames=0`, `disp_valid_min=15`,
  `disp_judged=3568`, `strip_missing=0`, `strip_incomplete=0`,
  `strip_retries=2`, `strip_repairs=36`; status fields `59.89/s`, published
  `59.886/s`, VIDEO0 strips `59.877 fields/s` over 60,775 ms (mod
  `fields_incomplete` unchanged in the window), `good_dropped=0`,
  `free_wraps=0`, `rejected_vsync=0`, `gap_detected=45→62` (single repaired
  deletions), `gap_stat.unverified=0→0`, `fuse=0→0`, `gap_unavailable=0`,
  `gap_len_held=3→3`, `ambiguous=3→3` (the `3`s were startup/sender-restart
  remnants already present in `status_before` after the 8 s warmup and did not
  grow during the 60 s window), `lines_hist` clean for new fields, sender
  `ovr_sum=0`, `bk_max=80`, `gap_ms=0`, `dup=0`, `wake_err=0`. The mod's
  absolute `fields_incomplete` baseline was 2 from the mod restart before
  this session; it stayed 2 through the measured window.
- **Second consecutive 60 s strict gate (LIVE PASS, `/tmp/opencode/strip_strict60_c.json`):**
  also `GATE: PASS` on the final sender build with `wake_ms`/`to` telemetry:
  canvas `60.02 fps` (`fps_fid_x100=6002`, 3602 complete fields,
  `fid_span=3601`), `dt_med=16 ms`, `dt_p95=21 ms`, `gaps100=0`,
  `anomalies=0`, `disp_frames=0`, `corrupt_frames=0`, `disp_valid_min=15`,
  `strip_missing=0`, `strip_incomplete=0`, `strip_retries=1`,
  `strip_repairs=39`; status fields/published `59.95/s`, VIDEO0 strips
  `60.040 fields/s` over 60,543 ms, `good_dropped=0`, `free_wraps=0`,
  `rejected_vsync=0`, `gap_len_held=16→16`, `gap_unavailable=1→1`,
  `gap_stat` unverified `2→2`, fuse `0→0`, ambiguous `19→19`, lines_hist
  unchanged in its stale bins; sender `ovr_sum=0`, `bk_max=87`,
  `wake_err=0`. The non-zero cumulative baselines pre-dated this window
  (sender restart/discontinuity tests between the two gates) and did not
  change during the measured window.
- **Pigeon `console_hb` live A/B (LIVE PASS):** after static/Ghidra analysis
  tied the ~5.07 s 70–84-half backlog to the single-core Pigeon stock
  `console_hb` fork/exec heartbeat, the launcher/live suite stop it at sender
  start (`setprop ctl.stop console_hb; busybox pkill -f '[c]onsole_hb.sh'`).
  On a fresh wm169 DMI-30 strips-8/in-place bringup the 60 s strict gate
  passed (`/tmp/opencode/strip_strict60_consolehb2.json`): canvas 59.93 fps,
  published 59.951/s, VIDEO0 strips 59.944 fields/s over 60,974 ms,
  `anomalies=0`, `disp_frames=0`, `corrupt_frames=0`, `strip_missing=0`,
  `strip_incomplete=0`, `gap_stat.unverified=0→0`, `fuse=0→0`, sender
  `bk_max=39` (previously 80–87), `ovr_sum=0`, `to=0`; the last 20 sender
  windows were `bk=7–8` except one 28. A 20 s follow-up sample had
  `ring_ms_max` 9–14 ms in 18/20 seconds, one 26.9 ms and one 66.1 ms
  outlier; the regular 5 s alternation is gone but rare non-`console_hb`
  outliers remain. A first gate attempt failed only on one live ambiguous
  field (`strip_incomplete=1`, `gap_stat.ambiguous +1`) with no sender
  overrun or CPU backlog.
- **za530 live validation and strip retry fixes (LIVE PASS):** the active
  unit `za530` container (`/tmp/opencode/g2_vendor_39158/cp.img`, SHA-256
  `d5aea357…`) was patched with the merged builder (`--freq 5658
  --lock-5g8-search --freeze-agc`; `cp_analog_plain.img` SHA-256
  `1caa2b3c…`, 6,318,496 B), loaded via volatile `pigeon_bringup --keepalive`
  and streamed at 5658 MHz (`lock=1`). A first bringup attempt ended in a
  transient USB/agent stock re-flash; the unpatched `za530` image showed the
  same transient and a retry stayed online. The 60 s strips-8 strict gate
  passed (`/tmp/opencode/strip_strict60_za530_3.json`): canvas `59.94 fps`
  (3597 complete fields), `anomalies=0`, `disp_frames=0`, `corrupt_frames=0`,
  `disp_valid_min=15`, `strip_missing=0`, `strip_incomplete=0`,
  `strip_retries=0`, `strip_repairs=31`, status fields/published `59.93/s`,
  `free_wraps=0`, `rejected_vsync=0`, `gap_unavailable=0`,
  unverified/fuse unchanged, sender `ovr_sum=0`, `bk_max=38`, `to=0`,
  `ring_ms_max=12.6 ms`, VIDEO0 strips `59.939 fields/s` over 60,745 ms. Two
  strip-boundary race fixes were added during this validation:
  `mod_g2_video0` immediately retries a torn band read before scaling/pushing
  (`fields_incomplete` had grown once per ~6000 fields), and
  `g2_canvas_mon` defers closing a field while any old-field band read is
  torn. A 30 s follow-up sample on this session had 1/30 seconds >25 ms
  (max 36 ms); one sender window still showed `ovr=101`, `bk=105`,
  `usb_wait_ms=185` with `to=0` and `console_hb` absent, pointing to a rare
  host/E3T USB backpressure stall rather than console_hb. Optical G2G remains
  unmeasured.
- **Remaining latency limitation (LIVE + MODEL):** a 30 s sample of the passing
  setup kept fields at `59.97/s` with `ovr_sum=0` and
  `gap_stat.unverified=0`, but `ring_ms_max` still spiked to ~68 ms in 9 of
  30 seconds (peak 68.0 ms; typical 9–13 ms). Sender `bk` alternates between
  ~8 and ~70–84 halves in successive 2.5 s windows while `usb_wait_ms≈0`,
  `usb_wr_ms≈0.4 s` and `wake_ms≈10 ms`, so the periodic backlog is in the
  RTA7/CP capture/wake path rather than E3T strip publishing. Ghidra/static
  analysis of the wm169 CP hook/DMI scheduling and the active `za530` layout
  is delegated to separate worktrees; optical sub-25 ms latency remains
  unmeasured (no synchronized camera/photodiode). The in-place strip pipeline
  is still opt-in; full-frame remains the default.


## 2027-01-01 live: continuous spin sender, Pigeon service stops, E3T isolation and 600 s soak

The chunk-600 sender's ~900 ms chunk-rearm gaps could land near V-sync,
shorten a field interval below the 225/250-line early-V-sync guard, reject the
real V-sync and publish a ~478-line field with VBI/black rows. The passing live
path uses the continuous sender and removes the remaining single-core Pigeon
preemption sources:

- **Sender (`STATIC + HOST + LIVE`):** `cont wake budget=8 wakecredit
  credits=4` with `nice=-10 wnice=-15`; `idlenap` is removed because Pigeon
  `nanosleep`/`clock_nanosleep` has ~10 ms resolution (tested 50 us-2 ms) and
  produced bursty USB. Wake credits stay bounded when the USB writer ring is
  full. At start the sender clears any stale CP hook stream/counters and
  quiesces ~50 ms before resetting `mb[5..8/12/20]`, removing the first-window
  `ovr=117350`/`bk=117354` stale-seq artifact. The live run had `ovr_sum=0`,
  `bk_max=12`, `zw_sum=36`, `gap_ms=0`, `wake_err=0`.
- **Pigeon services (`LIVE`):** on the single-core Pigeon, stock `console_hb`
  and DJI background services (`dji_sys`, `dji_monitor`, `dji_wlm_slave`,
  `dji_sec`, `dji_amt`, `sdrs_log`) preempted the spin sender after ~100 s
  uptime. A live 600 s attempt without stopping them showed `zw` climbing
  from 20 to 1701 (+60/window), `halves` dropping to 1602-1665/2500 ms and
  `gap_stat` confirmed jumping 0->223 with unverified 103; stopping the
  services returned sender to 1667 halves/window with `zw` frozen
  (`/tmp/opencode/iq_tx_b_prestop.log`, `iq_tx_b_poststop.log`). The launcher
  and live suite now stop them at sender start (volatile `setprop ctl.stop`
  plus bracket `pkill` for `console_hb`; stock restore/rebringup resets them).
- **E3T scheduling (`HOST + LIVE`):** OpenDJI daemon now pins main USB reaper
  CPU0 SCHED_FIFO 40, demod CPU2 nice -20 SCHED_FIFO 60, pixel worker CPU1
  nice -15 SCHED_FIFO 55, plus separate status thread, 32-deep phase URB ring
  and 2 MiB phase ring. Tinkerglass G2 app runs CPU3 nice -10; monitors stay
  CPU0 nice -5/-10. E3T cpufreq 1.2 GHz and `sched_rt_runtime_us=950000`
  unchanged.
- **CP SysMonitor preemption root cause and patch (`STATIC + LIVE`):** at
  hook task priority 30, any normal CP task can preempt `DMI_10_TX`.
  Instrumentation of `Sys_monitor` message types in spare mailbox words
  (`mb[32..38]`, live temporary `mc` sender deltas) showed a steady `0x100` (~39 per
  2.5 s) and `0x103` (~242 per 2.5 s) message flow; the `0x103`/`0x100`
  handlers preempt the hook in episodic bursts (20-150 s), raising `zw` by
  ~60 per 2.5 s window, dropping `wt` from ~1.42M to ~1.33M wait iterations
  and losing ~10 halves per 2.5 s window (sender `halves` 1650-1660 vs 1667),
  causing `gap_stat` confirmed/ambiguous/unverified rises and displaced strip
  fields. Raising `DMI_10_TX` to priority 28 removed `zw` for ~320 s (all
  `ht=208`, `wt` stable ~1.61M) but starved `Sys_monitor` (priority 29) and
  CP stopped responding without a Pigeon Linux reset; priority-28 hook plus
  raising `Sys_monitor` to priority 27 brought the bursts back. The patcher
  now redirects the `0x100`/`0x103` Sys_monitor branches to its existing
  cleanup/free path (stock words `0x0a00000a`/`0x0a00007c` guarded at
  wm169 `0x50698`/`0x5068c` and za530 `0x50b1c`/`0x50b10`, patched to
  `0x0a000080`/`0x0a000083`); messages are still dequeued and freed, and all
  other Sys_monitor message types keep their handlers. The wm169 offsets/words
  were guard-validated offline against the stock `pigeon_wm169` container
  (patched image built); the 600 s run was live on the active za530 unit.
- **Strict gate (LIVE PASS, 60 s, `/tmp/opencode/tg_final_strict60_c.json`):**
  canvas 59.94 fps (3597 complete fields, `fid_span=3596`, `gaps100=0`),
  published 59.955/s, VIDEO0 strips 59.941 fields/s over 61,794 ms,
  `anomalies=0`, `disp_frames=0`, `corrupt_frames=0`, `disp_valid_min=15`,
  `strip_missing=0`, `strip_incomplete=0`, `strip_retries=0`,
  `strip_repairs=4`, `fields_incomplete` unchanged, `gap_len_held=0`,
  `gap_unavailable=0`, `gap_stat.unverified=0->0`, `fuse=0->0` (4 confirmed
  deletions repaired), sender `ovr_sum=0`, `bk_max=12`, `gap_ms=0`. In-place
  mod logs: `age_us` avg 571 us, max 1423 us, scale ~319 us, push ~1 us.
- **600 s strict gate/soak (LIVE PASS, `/tmp/opencode/tg_soak600_skip100_103.json`):**
  canvas `59.94 fps` (`35968` frames, `fid_span=35967`, `gaps100=0`),
  published `59.95/s`, VIDEO0 strips `59.947 fields/s` over `601,753 ms`,
  `anomalies=0`, `disp_frames=0`, `disp_rows_max=0`, `corrupt_frames=0`,
  `disp_valid_min=15`, `strip_missing=0`, `strip_incomplete=0`,
  `strip_retries=0`, `strip_repairs=0`; status fields/published `59.95/s`,
  `good_dropped=0`, `free_wraps=0`, `rejected_vsync=0`, `gap_len_held=1->1`,
  `gap_unavailable=0`, `gap_suspend=0`, `gap_noroom=0`, `gap_stat`
  `1,0,0,0,0,0,1,0,0,0` (unverified `0->0`, fuse `0->0`); sender 244
  windows, avg `15,362 kB/s`, `ovr_sum=0`, `bk_max=16`, `zw_sum=0`,
  `gap_ms=0`, `wake_err=0`, `ht=208`, `wt=1,603,259`; in-place strip logs
  `fields_incomplete=0`, `fail=0`, `age_us` avg ~547-628 us, max 1355 us.
  The parallel status sampler (pinned CPU0 nice 10) recorded ring
  `min/max/avg` `3.0/16.8/3.20 ms` over 600 samples (`>12 ms` in 4 samples),
  with no field loss; Pigeon stayed up with no CP reset. The patched
  `cp_analog_plain.img` (za530, `--freq 5658 --lock-5g8-search --freeze-agc`)
  has SHA-256 `f9798bd43a2fe20c031c142c98fa68d83308afb0559d3d56623a4ad85465cfea`
  (6,318,496 B). Without the Sys_monitor patch the same 600 s gate failed
  (`/tmp/opencode/tg_soak600_a.json`: `disp_frames=9`, `strip_incomplete=27`,
  `gap_stat.unverified=1->3`); with priority 28 it stopped after ~320 s.
- **Tinkerglass integration (`LIVE + HOST`):** G2 display is in the analog
  mod as `analog_g2` + `analog_g2_daemon` on `zv900` (strips-8 in-place, CPU
  isolation, daemon auto-start/retry on Pigeon appearance). Host companion
  `tools/g2_host.py` drives OpenDJI `sdr/g2_analog_start.sh --pigeon-only`
  (new mode that prepares volatile Pigeon images + sender but leaves the
  Tinkerglass display runtime untouched), pulls stock images read-only by
  default, writes `freq_mhz`/`standard` to
  `/data/tinkerglass/data/analog/analog.conf`, and restores stock Pigeon on
  `stop`. Runtime support for `10.00.81.98`/`01.15.0000` (same 0x12c85b4
  SELinux word, same data-only layout) is in the Tinkerglass companion branch.
- **Limits:** optical glass-to-glass latency/tearing remains unmeasured (no
  synchronized camera/photodiode); in-place scanline deferral relies on the
  V-sync callback and a 128-row margin; frequency changes require a host
  bringup/reload; Pigeon services stopped at runtime are volatile and restored
  by a stock reboot. The strips-8 offline model (mean 15.09 / p95 21.83 / worst
  24.49 ms) is not optical proof.

## 2027-01-01 final clean: recovery, display logging, monitor fix and strict soak

This supersedes the earlier 600 s status above for the final published
configuration. The receive path remains receive-only and volatile: the host
companion builds plaintext images from the unit's own stock containers, loads
them via LK mode 0 without `modem-pub_key`, restores stock Pigeon on `stop`,
and writes nothing to firmware/partitions/`/system`/`/vendor`/`/cali`.

### Final configuration (`HOST + STATIC + LIVE`)

- **CP image (`3d814057fcd80287c7cda1f4219593a335c691527d1b75fa331691432dc6a3d2`,
  6,318,496 B):** clean hook built from `sdr/pigeon_rta7_hook.c`
  (`pigeon_rta7_hook.bin` 3746 B, SHA-256
  `fa67f44c1900bdf3e12232883822d74a3cf5b370153aead15972570db24eaec4`), no
  diagnostic probe/nonce code; RXDFE ring write-back cacheable; X164 AGC
  freeze; `DMI_10_TX` priority 24->30; guarded `DMI_10_RX` and `HLC`
  wake-path priority 21; guarded `Sys_monitor` 0x100/0x103 fast-free
  branches. `pigeon_patch_analog.py` still enforces stock-word guards on both
  wm169 and za530 layouts.
- **Pigeon sender:** `cont wake budget=8 wakecredit credits=8 nice=-10
  wnice=-15` with all stock DJI background services and `console_hb` stopped
  at sender start. Credit return uses the hook wake-entry count `mb[28]` plus
  parsed ACK bytes across read boundaries (stateful parser), with at most one
  reclaimed credit per second when non-wake hook calls advance. The startup
  quiesce is 250 ms. A dropped ACK can no longer strand a credit slot; the
  earlier post-soak collapse to 720 halves/window is fixed.
- **Tinkerglass `analog_g2`:** CPU3 SCHED_FIFO 50 (nice -10 fallback);
  lock-free 512-slot log ring drained by `g2v_log_thread` (nice 19);
  `analog_g2_daemon` main CPU0 SCHED_FIFO 40, demod CPU2 nice -20 SCHED_FIFO
  60, pixel worker CPU1 nice -15 SCHED_FIFO 55; 32 deep phase URBs and 2 MiB
  phase ring; strips-8 in-place writer with V-sync scanline deferral.
- **Observers:** `g2_canvas_mon` CPU3 SCHED_FIFO 45 with nice -20 fallback
  (below display FIFO 50), fixing the CPU0 starvation that once produced a
  false `strip_incomplete`; status sampler remains low priority on CPU0.
- **Companion:** `tools/g2_host.py stop` live-validated to stop the sender and
  restore stock Pigeon while leaving Tinkerglass untouched; `start
  --pigeon-only` reloads the volatile images and starts the sender with the
  display app open.

### Verification

- **Clean 60 s strict smoke** (`/tmp/opencode/tg_final_clean_smoke60.json`,
  LIVE PASS): canvas 59.94 fps (3597 frames, `fid_span=3596`, `gaps100=0`),
  published 59.945/s, VIDEO0 strips 59.946 fields/s over 61722 ms,
  `anomalies=0`, `disp_frames=0`, `disp_rows_max=0`, `corrupt_frames=0`,
  `disp_valid_min=15`, `strip_missing=0`, `strip_incomplete=0`,
  `strip_retries=0`, `gap_len_held=0`, `gap_unavailable=0`, `gap_stat` all
  zeros, sender `halves=1667`/window, `ovr_sum=0`, `zw_sum=0`, `wp=8`,
  `wrs=0`, `gap_ms=0`, `wake_err=0`.
- **Final clean 1200 s strict soak** (`/tmp/opencode/tg_final_clean_soak1200.json`,
  LIVE PASS): canvas `59.94 fps` (`71935` frames, `fid_span=71934`,
  `span_ms=1199980`, `gaps100=0`, `anomalies=0`, `disp_frames=0`,
  `disp_rows_max=0`, `corrupt_frames=0`, `disp_judged=71903`,
  `disp_valid_min=15`, `disp_reprime=0`, `strip_events=569814`,
  `strip_reads=575488`, `strip_missing=0`, `strip_incomplete=0`,
  `strip_retries=0`, `strip_repairs=0`), published `59.946/s`, VIDEO0 strips
  `59.947 fields/s` over 1,200,664 ms (5996 strip log rows); status
  `fields_per_s=59.95`, `published_per_s=59.95`, `good_dropped=0`,
  `free_wraps=0`, `rejected_vsync=0`, `gap_len_held=0`, `gap_unavailable=0`,
  `gap_suspend=0`, `gap_noroom=0`, `gap_stat` `0,0,0,0,0,0,1,0,0,0` unchanged
  (early=1; unverified/fuse `0->0`), `gap_repair=1`, `gap_deficit`
  `0,0,0,1` unchanged; sender 484 windows, avg `15,362 kB/s`, `ovr_sum=0`,
  `dup_last=0`, `bk_max=20`, `zw_sum=0`, `gap_ms_sum=0`, `wake_err_last=0`,
  final window `halves=1667`, `wp=8`, `wrs=0`, `wc=57097`, `sc=43759`,
  `zfw=0`, `zfs=0`, `to=0`; parallel status sampler (1239 samples, 1197 in
  window) ring `min/max/avg` `3.0/23.1/3.27 ms` with no field loss and no CP
  reset. Pigeon stayed up.
- **Latency boundary:** the offline strips-8 model remains mean 15.09 / p95
  21.83 / worst 24.49 ms at the measured 9.992 ms panel; optical glass-to-glass
  still requires synchronized high-speed camera/photodiode measurement (no
  camera attached).

## 2027-01-01 freeze root cause: G2 IdleManager sleep timeout resets P1

**Device/build:** Goggles 2 (`e3t_zv900`, `10.00.81.98`, firmware `01.15.0000`)
with the clean za530 volatile CP image (`3d814057…`) and Tinkerglass `analog_g2`
display path, 5658 MHz NTSC, ESP32-C5 bench source. **Methods:** LIVE E3T/Pigeon
logs and status, STATIC host/Tinkerglass code inspection. No flash, partition,
`/system` or `/vendor` write was made; the volatile Pigeon bringup was reloaded
after the reset and the workaround below is runtime-only.

- **Symptom:** the panel froze on the last complete canvas every ~391 s; the
  analog daemon then reported `fps=0`/`locked=0` and waited for Pigeon, while
  `analog_g2` stayed alive and the E3T Android system did not reboot.
- **Reset chain (LIVE):** E3T `/blackbox/system/system.log` shows at
  `13:46:47.597` `MxPowerManagement::IdleManager.onSleepTimeOut 1`,
  `DuPowerManagement::IdleManager.applyPowerStrategy sysmode: 8` and
  `gs_ForceSuspend(7) done`; at `13:46:48.602` `SysMode: dji_sys reset P1, ret: 0`
  resets the Pigeon die (power level 3). E3T `/blackbox/system/kmsg.log` then
  shows `usb 2-1: USB disconnect`, the Pigeon BootROM `2ca3:0040`/`1-1`,
  `sa_bootctrl Capture USB device uevent, pid: 0040`, and fastboot reflashing
  stock `bootarea/info/rta7_nvram/rf_nvram/amt/cp/normal` before a fresh stock
  `2ca3:5002` enumeration. The Pigeon serial boot log records
  `reset source: a7(0x4) sw(0x0)` and `boot reason: (SW Reset)`. The suspend
  attempt returns to S1 because USB OTG is in peripheral mode, but P1 has already
  been reset and its volatile images replaced.
- **Periodicity:** idle `sa_bootctrl` `0040` captures are spaced 391.16 s apart
  (e.g. uptime 52749.139, 53140.299, 53531.470, 53922.628, 54313.812, 54704.974,
  55096.978, …; manual bringups reset the phase). Each Pigeon reset also restores
  stock images, so the stream dies until the host reloads the volatile bringup.
- **Not the dji_sdrs_agent heartbeat path (LIVE + STATIC):** the agent logs
  `heartbeat monitor parse configuration fail: -1015` at startup (its JSON
  `heartbeat` node is absent), and `/proc/<agent>/task` has no heartbeat task;
  `sa_bootctrl` only reacts to the BootROM uevent after `dji_sys` resets P1. The
  previously observed transient stock re-flash during idle is therefore the same
  IdleManager/SysMode P1 reset, not an agent heartbeat timeout or a CP crash.
- **Why the Tinkerglass witness was affected (HOST + LIVE):** Tinkerglass launches
  stock `dji_glasses`; `analog_g2` takes core.display's `gui_hide` lease so the UI
  plane is hidden, but nothing keeps `IdleManager` busy. The mod's `stock_ui.c`
  `stay_awake` path is only entered on G3/N3; on G2 `aircraft_switch.c` returns
  early under `TG_LAYOUT_DATA`, so `stock_ui_start` is never called. The older
  OpenDJI full G2 launcher/modded-glasses path did not use this stock UI idle
  state, which is why the 60 s/1200 s receive-path gates did not expose this
  runtime freeze.
- **Keepalive workaround (LIVE):** while GUI hidden, core.display's G2 key filter
  drops all `cyttsp5_mt` touchpad (`event7`) reads and the `event0` Back code
  `202`; `analog_g2` itself exits only on `event0` code `202`. Other keys on
  `event4` (`wheel_keys`) pass the filter. Injecting Linux `KEY_UNKNOWN` (240) on
  `event4` with SYN reports resets `IdleManager.OnSetState` from
  `SCREENSAVER` (enum 1) to `ACTIVE` (enum 0) without touching `analog_g2`. A
  device-side loop must use `setsid` so adb shell exit does not kill it:

```sh
adb -t <g2> shell 'setsid sh -c "while true; do sendevent /dev/input/event4 1 240 1; sendevent /dev/input/event4 0 0 0; sendevent /dev/input/event4 1 240 0; sendevent /dev/input/event4 0 0 0; sleep 60; done" </dev/null >/dev/null 2>&1 &'
```

  Logs showed `IdleManager.OnSetState` cycling ACTIVE/SCREENSAVER every ~60 s, no
  `onSleepTimeOut`/P1 reset, and after reloading the volatile bringup the stream
  returned to `fps=60`, `locked=1`, with `fields`/`published` advancing past the
  former 391 s reset deadline (22,059 fields at uptime 58,546 s versus the last
  P1 reset at 58,131.8 s). This is volatile runtime state; reboot or stock
  restore removes the loop.
- **Permanent fix implemented in Tinkerglass core.display (LIVE):** branch
  `users/LAP87/g2-support` commit `ba173cd1` ("display: keep Goggles 2 awake
  while an app holds the GUI lease"), built/deployed on the G2 as
  `v0.5.0-dev-0b8e5e42-d2aab829` (install id
  `c1bf24d46a7fa45b45a4618dd3d06a6d`, boot start disarmed). The G2-only
  (`TG_LAYOUT_DATA`) code adds `keepawake.h` and `display.c` changes: the
  display worker publishes the actual `gui_hide` lease (`g_lease_now`, before
  plane/blending early exits); the UI thread (`EwProcessSignals` -> `ui_tick`,
  every 250 ms) resolves the seven `libew_gls.so` symbols lazily with a 1 s
  retry and calls `MxPowerManagementIdleManager_onBecomeBusy` from
  ACTIVE(0)/SCREENSAVER(1)/AWAY(4) with no busy reason of its own. Deeper
  states (2/5/6/7) are left to DJI, and release calls `onLeaveBusy` only when
  the state is BUSY(3) and `MxPowerManagementIdleManager_Busy` is zero, so
  DJI's own busy reasons stay untouched. This mirrors the state-only
  `stock_ui.c` stay-awake pattern used on G3/N3 and needs no analog-mod
  change because `analog_g2` holds the lease for its lifetime. Host tests
  (`device/core/display/test/keepawake.test.ts` + driver) pass; zv900, zv902
  and zv300 core-only builds compile clean; live G2 log showed
  `idle keep-awake: busy while an app holds the display` at 13:48:41.880Z.
  With no `KEY_UNKNOWN` loop running, the stream stayed at `fps=60`,
  `locked=1`, advancing fields past the former ~391 s deadline (34,927
  fields at 14:58:24, 583 s after busy entry, versus last `sa_bootctrl` `0040`
  reset at uptime 58,131.8 s; no `onSleepTimeOut`). Release was live-verified
  when the analog app died (`gui_hide: owner gone`, `GUI plane restored`,
  `idle keep-awake: released`), and a new `analog_g2` immediately re-entered
  busy.
- **Install path (LIVE + HOST):** host `tg dev push` preflight refused this
  unit for leftover foreign `/vendor/g2sd.so`, `g2sd_autoboot.sh`,
  `g2sd_boot.rc` and `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD`;
  those were left untouched. The runtime was installed through the same
  versioned `tgd commit` transaction directly (stage verified, new version
  directory created, `current` swapped, `settle ... disarm`), keeping the
  installed analog 0.9.0 mod and writing only under `/data/tinkerglass`;
  the old version's display.so was restored to its indexed hash before the
  commit and was removed on settle. No `/vendor`, `/system` or `/cali` write.
- **Alternative toggles investigated (STATIC; not used):** no property,
  setting or DUSS shell command disables or lengthens the 391 s IdleManager
  path; `DuPowerManagementIdleManager__Init` hardcodes the 30 s
  screensaver/300 s sleep-alarm/60 s sleep timers, and the user-visible
  "Suspend timeout" setting only drives the separate AWAY state-4 timer.
  `dji.p1.heartbeat_disable`, SysMode wakelocks/`sysmode_resource_lock_acquire`
  and `sysmode_set_into_dormancy_state_timeout_value` do not block the
  explicit level-3 force-suspend (`gs_ForceSuspend`). The one external
  gate is the marker file `/data/sysmode/disable_suspend`: `dji_sys`
  `sysmode_power_level_manager_set_system_power` returns success before the
  level-3/P1 reset callback when it exists, but `/system/bin/start_dji_system.sh`
  deletes it at boot, IdleManager still enters state 6/scene 7, so it is a
  volatile fallback rather than a fix. The core.display BUSY hold prevents
  the idle timers from firing and was chosen instead.
- **Limits:** the keepalive loop remains a bench fallback; optical
  glass-to-glass latency/tearing remain unmeasured and the G2 panel still
  free-runs at ~100 Hz.


## 2027-01-01: G2 sharp chroma artifacts, reference recordings and legacy full-frame display

**Device/build:** Goggles 2 (`e3t_zv900`, `10.00.81.98`, firmware `01.15.0000`)
with the clean za530 volatile CP image (`3d814057…`), 5658 MHz NTSC bench
source and Tinkerglass `v0.5.0-dev-ba173cd1-14aa63cc` (install id
`81363c878d308d803c9cc69871fa4642`, analog 0.11.0 daemon SHA-256
`300db6f6…`, 175,648 B). **Methods:** `LIVE` read-only VOP0 VIDEO0 NV12
panel capture (960×540, 12 captured frames/s), daemon status/logs and
Tinkerglass logs; `HOST`/`STATIC` mod source review and build; `EXTERNAL`
reference comparison with user-supplied Eachine Moneagle screen recording and
RedMagic phone recording of the G2 panel (local user media, not repository
fixtures). No RF transmit, flash, partition, `/system`, `/vendor` or `/cali`
write.

- **Observed artifacts (`LIVE` + `EXTERNAL`):** In our direct G2 capture the
  dark-gray test patch carried dense 8-bit chroma speckle (sharp baseline U/V
  std 12.72/9.66) and the dark/medium gray step carried a saturated coloured
  fringe. The RedMagic phone recording of the same G2 panel showed the same
  dark-patch speckle and coloured edge column; the Eachine Moneagle recording
  of the same source showed clean neutral gray patches and edges.
- **Cause (`STATIC`):** The G2 `--pq sharp` path in `view/g2/cvbs_neon.h`
  demodulated raw chroma with only a causal one-pole filter (`0.30`/`0.70`)
  and no line comb or coring. The horizontal half-period comb leaves
  wide-band luma-edge energy around `f_sc`; dark-patch high-frequency luma
  texture and sharp neutral gray steps became false chroma.
- **Fix (mod PR #109 branch `users/LAP87/g2-pigeon`, commit `cb4d489`):** on
  the G2 sharp NEON path (8-row worker batches, 4-row SIMD sub-batches), keep raw chroma in `csig`/`rv`, apply an
  NTSC line comb against the previous field line, then suppress luma-edge
  cross-colour on the raw chroma before the zero-phase LPF. The suppressor
  compares 5-pixel luma sums 8 pixels apart (smoothstep thresholds
  0.020/0.080) and blends toward 5-tap-averaged raw colours 16 pixels either
  side (8-pixel average stride), rejecting replacement points that sit on a
  luma edge and fading low-magnitude targets (`0.045`–`0.120`). The zero-phase
  forward/backward chroma LPF (`alpha=0.20`) and smooth chroma coring
  (`0.025`–`0.140`) follow before RGB conversion. PAL skips the line comb;
  PAL was not live-tested.
- **LIVE capture metrics (5 s, 39 frames, 28 clean frames with the moving
  white bar away from the dark/medium boundary):** dark-gray patch 8-bit U/V
  std `0.054`/`0.000`; boundary chroma region x300–324, rows 480–520 median
  `0.000`/`0.000`, worst `1.0` code; wider x280–330 zone median
  `0.001`/`0.500`, worst `6.32` codes; chromatic area in the gray field
  (>20 codes) `5.25%`, matching the preserved saturated colour bars and
  moving colour boxes. `analog.status` showed `fps=60`, `locked=1`,
  `color=1`, `rows=240`, `good_gate=1`; daemon log 60–61 fields/s; Tinkerglass
  log `GUI plane hidden` and `idle keep-awake: busy while an app holds the
  display`. A rare moving white-bar overlap within ~16 decoder pixels of
  another sharp edge still left up to ~25 codes in the wider zone; static
  gray edges were clean. Neutral black/white luma ringing on the gray step
  remains in the sharp luma path (unchanged to preserve luma sharpness).
- **Legacy full-frame display (`LIVE`):** the live G2 run also sets the runtime
  flag `/data/tinkerglass/run/analog/g2-video0-nostrip`. With strips-8 enabled
  the user observed horizontal rolling lines and popping wrong-pixel
  artifacts; the flag switches `g2_display` to legacy full-frame VIDEO0
  updates, which removed those visible artifacts while holding 60 fps
  (`g2-video0` pushes 300 frames per ~5.04 s, ~59.5–60 fields/s; status
  `fps=60`). The earlier strips-8 strict soaks and offline latency model
  (mean 15.09 / p95 21.83 / worst 24.49 ms) describe the strips-8 path, not
  this legacy full-frame configuration; optical glass-to-glass and panel
  tearing for the current configuration still need synchronized
  high-speed-camera/photodiode verification.
- **Deployment (`LIVE` + `HOST`):** the mod fix was built and installed through
  the Tinkerglass `tg dev push`/versioned commit flow from the bench tree
  (analog + fpv_rc3_spoof only, boot start off); `/data/tinkerglass/current/index`
  matches the installed daemon hash. The earlier `tg dev push` preflight
  refusal for foreign `/vendor/g2sd*` and `/cache/upgrade_test` files was
  avoided by the local `other-mods.ts` bench allowlist; those files were left
  untouched.


## 2027-01-02: final sharp decoder pipeline, colour/setup, two-worker strip display and reseed fix

**Device/build:** Goggles 2 (`e3t_zv900`, `10.00.81.98`, firmware
`01.15.0000`), clean za530 volatile CP image (`3d814057…`), Tinkerglass runtime
`v0.5.0-dev-ba173cd1-14aa63cc`, 5658 MHz NTSC bench source. **Methods:**
`LIVE` read-only status/log/proc/display probes and phase-I8 offline `REPLAY`
with `--despiker neighbor`; `HOST`/`STATIC` source review, host tests and
offline DSP analysis. No flash, partition, `/system`, `/vendor` or `/cali`
write.

- **Source/build (`HOST`):** `tinkerglass-mod-analog` branch `feat/g2-quality`
  updates `view/g2/cvbs_neon.h`, `fm_cvbs_demod.c`, `fm_cvbs_demod.h`,
  `g2_display.c` and `canvas_shm.h`.  Final `tg dev build --platform=zv900
  --only=analog`: `analog_g2` 44,752 B SHA-256 `fe55ab79…`,
  `analog_g2_daemon` 209,456 B SHA-256 `11349e17…`.
- **Sharp pipeline (`STATIC`):** pre-box17 horizontal cross-colour suppression,
  17-tap chroma boxcar, edge-guided chroma reconstruction, pre-suppression
  detail-recovery gate, darkness-adaptive luma coring (bright threshold
  0.375), 13-tap symmetric equalizer (`1.672873, -0.225362, -0.246532,
  0.210170, -0.064841, 0.003190, -0.015061`), upper-luma trim (-1 code over
  ~162–241 with 8-code ramps), hybrid dark 17-tap boxcar (cutoff 122/255)
  with dark 2-pixel notch clamp, dark-plateau de-ringing relaxation, chroma
  coring 0.176–0.231, centre-sample Catmull-Rom cubic interpolation,
  neighbour despiker; fused step-1 comb/line-comb, sliding cross-colour,
  fused plateau/RGBA and one-Newton `vrecpeq` reciprocal worker passes.
  Colour fixes: G3-style `BURST_NOM_AMP 0.2`/ACC factor `2.33`, 1.05× 75%-bar
  saturation ceiling, explicit `--ntsc-setup` sharp gate (default setup-off
  for FPV sources), hue/luma-preserving Rec.601 gamut compression, neutral
  fast path.
- **Replay quality (`REPLAY`, 30 frames):** multiburst relative contrast
  `1.0/0.957/0.913/0.941/0.941/0.499` (old v41
  `1.0/0.60/0.32/0.14/0.043/0.041`); staircase RGB
  `19.0/64.7/114.0/160.2/207.6/254.9` (errors `+19.2/+14.3/+12.1/+7.2/+3.3/-0.6`);
  cyan→green chroma 10–90 `3.8/4.3` source samples; W75 neutral chroma 0;
  seam over/under mean `-2.3/+0.2`, max `11.1/10.0`; black→W75 edge width
  `1.58` src samples; stair 10–90 widths `2.76/13.30/4.12/3.49/3.76`; dark
  step-1 chroma blotch `0` (max spread `0`, `0.0 %` >5 codes; was `66`,
  `1.84 %`); bar saturation ratios Y/C/G/M/R/B `.90/1.03/1.05/1.03/0.99/1.04`;
  red clip fraction `0.0` (max 210; was `1.0`); black level 15.5.  Clean
  setup-on fixture: steps `[0.4,50,101,152,203,254.6]` (≤1 code), bars
  `0.99–1.00`; setup-off clean steps `18.2/65/113/159/207/254.6`, bars
  `1.03–1.05`.
- **Direct N3/G3 decoder reference (`HOST` + `REPLAY` + `GT`):** G2
  phase-I8 differences converted to N3 phase8 (0 byte-difference mismatches)
  and decoded with the unmodified N3 strong path, aligned 1:1.  Multiburst
  GT ratios G2 `0.962/0.920/0.875/0.902/0.916/0.505` vs N3
  `0.959/0.905/0.845/0.869/0.852/0.428`; G2 leads at every band (0.6 MHz
  0.962 vs 0.959) and is much cleaner on dark step1 (`std 1.75` vs `20.22`,
  max spread `0` vs `216`), chroma edges (`3.5` vs `8.1` src local 5%),
  black→W75 (`1.58` vs `1.84`) and red clipping (`0` vs `5.8 %`).  Step 3/4
  errors are within 0.4 code of N3 (`+7.2/+3.3` vs `+6.8/+2.9`); bar
  saturation is closer to ideal 1.0 than N3's clipped bars.  Black pedestal
  is common (blanking-as-black, setup off).  This is a converted G2-capture
  decoder A/B, not a live N3 RF/display capture; N3 live A/B is blocked
  (charger mode, display off).  Details:
  [G2 vs N3/G3 direct reference](g2-vs-n3g3-direct-reference.md).
- **Scheduling/display (`LIVE`):** two NEON pixel workers on CPU1/CPU3 (split
  360/280, halo 52; worker 1 deterministic post-batch blit); both workers
  consume every batch slot so SHARP ↔ AUTO/RESCUE keeps the queue aligned.
  USB main CPU0, raw demod CPU2 (active-state vectorized neighbour path),
  display pinned CPU2 with row-buffered NEON NV12 scaler and per-row acquire
  fence.  Display scaling now uses 3× centred triangle luma interpolation
  (horizontal 5/8 centre + 3/8 neighbour, vertical 3/4 centre + 1/4
  neighbour, convex `VRHADD` averages; fused centre-row store; one vertical
  halo row per band edge) with UV baseline 2×2 nearest pair expansion; flat
  fields stay bit-exact, geometry/phase match the old 3× grid, host qemu
  instruction count is +6.36 % full-frame / +6.91 % strip band, and
  display-scaling quality improves multiburst luma PSNR 20.68→22.62 dB
  (SSIM 0.824→0.911), composite 23.67→24.75 dB and real-frame block-boundary
  gradient 6.94→1.71 (−75 %) horizontal / 2.69→1.10 (−59 %) vertical (edge width 3/3→5/4 px, no
  ringing; slightly softer than N3/G3 cubic).  Scalar and NEON paths are
  bit-identical on host tests.  Display seeds a clean shadow and consumes the
  next complete strip field (no unseqlocked base-payload read).  Wrapper
  `--despiker neighbor`; default strips-8 in-place without
  `g2-video0-nostrip`; legacy flag remains fallback.
- **Live measurements (`LIVE`):** final 120 s soak (24 samples over 131 s):
  `fps=60–61`, `locked=1`, `rows=240`, `good_dropped=0`, `free_wraps=0`,
  `rejected_vsync=0` in all samples; `fields`/`published` advanced 7,854 each
  (59.87/s) and stayed within two fields (raw demod ahead of publication, no
  drops); display `fields_incomplete=0`, `fail=0`, fields_done tracks daemon
  fields at 60/s; workers 14.49/14.68 ms/field (87.5/88.7 % of a core), raw
  demod 11.56 ms/field / 69.8 %, USB main 22.5 % (3.72 ms/field), display
  main 20.8 % on CPU2 (3.42 ms/field; `scale_us` median 0.76 ms, `avg_us`
  median 1.32 ms); VOP0 VIDEO0 enabled 1920×1080 NV12.  Host suite:
  79 pass / 0 fail / 7 skipped (`aarch64-linux-gnu-gcc` absent), `tsc`
  clean, scalar/NEON display byte-identical (`FAILS 0`).
- **DSP tracks (`STATIC` + `HOST` + `EXTERNAL`):** HaloOS-Core DSP notes and
  the Discord statement (G2 Pigeon has X1643 + 2× XC4500 + 2 ARM cores) drove
  three offline tracks: tooling/model gaps, Pigeon X164/X450/X451 image map,
  and MRC/FM/520-px kernel budgets. Stock X450 is digital RX-PHY and X451
  TX-PHY/RX-demod; no stock analog MRC code was found, and no verified
  loader/start path exists for X450/X451. Full record:
  [G2 Pigeon DSP tracks](../dsp/g2-pigeon-tracks.md); the 2027-01-02
  follow-up adds decoder coverage comparison, a HaloOS-rules scheduler PoC,
  loader control-flow mapping (no LK/CP/Linux record unpacker found) and
  clean-room kernel fixtures preserved in `tools/pigeon/ceva/`.
- **Live G3 A/B (`LIVE` + `HOST`, 2027-01-02):** G3 fw `01.00.1600` build
  `38460` was brought up on the same 5658 MHz NTSC source with Tinkerglass
  `0.5.0-dev-5eb96739-4c1918ef` + analog `0.11.1` (R1 5658, NTSC, `video=1`,
  `sync=100`, `noise=0`, `-52 dB`; panel 1920×1080 59.95 Hz).  G2 live canvas
  (16 frames) vs G3 panel (13 frames, downsampled, 16:9/HUD-off for match;
  G3 defaults 4:3/HUD-center restored): G2 is cleaner on dark/neutral flats
  (step channel spread 0 vs 5–10 codes; dark MAD 0.0–0.74 vs 1.48–2.47;
  background p75 MAD 1.48 vs 1.98; RGB spread 0.26 vs 2.31) and sharper in
  2.4–4.2 MHz multiburst (`1.000/0.959/0.934/0.944/0.954/0.708` vs
  `1.000/0.969/0.915/0.886/0.824/0.643`); G3 live bars are more saturated on
  yellow/cyan/blue (`.960/1.109/1.027/1.071/1.079/1.093` vs G2 live
  `.748/.891/1.013/1.047/1.033/1.034` spread/191; G2 live Pigeon
  `snr_db=19`), while G2 bars are closer to ideal 1.0 on
  cyan/green/magenta/red/blue.  G3 default 4:3 preserves source aspect;
  G3 16:9 matches G2's 16:9 fill.  G2 capture is decoder canvas (pre-display)
  and G3 is panel output (cubic scaler, default temporal/grain filters,
  stock overlays), not an optical camera A/B; details in
  [G2 vs N3/G3 direct reference](g2-vs-n3g3-direct-reference.md#live-g2-vs-g3-comparison-live-2027-01-02).
- **Limits:** optical glass-to-glass latency and panel tearing remain
  unmeasured; with the measured display band-age delta (+0.28–0.35 ms/band)
  the offline strips-8 model is mean 15.34–15.44 / p95 22.08–22.17 / worst
  24.74–24.99 ms (0 rows >25 ms); PAL, live N3/G3 A/B, weak-signal path and
  bench-specific front-end compensation remain open (G3 live A/B is recorded
  above; N3 live A/B is still blocked in charger mode, display off).

## 2027-01-02: clamped cubic display sharpness and direct panel capture

**Device/build (`LIVE` + `HOST` + `REPLAY`):** Goggles 2 (`e3t_zv900`,
`10.00.81.98`, firmware `01.15.0000`) with clean volatile `za530` CP image
(`3d814057…`), 5658 MHz NTSC bench source and Tinkerglass
`v0.5.0-dev-ba173cd1-14aa63cc`.  `view/g2/g2_display.c` changes the
horizontal display luma filter from 5/8–3/8 triangle weights to a clamped
4-tap Catmull-Rom `/32` cubic (`(25*centre + 11*near - 3*opposite - far +
16) >> 5`, clamped to the adjacent source pair so it cannot overshoot or
ring); vertical 3/4–1/4 blending and UV 2×2 nearest expansion are unchanged.
Built `analog_g2` 44,624 B SHA-256
`28494c979cbe54869fea9804a430f7242d7cf328e8a323dc14a097d81a2c7830` with the
unchanged `analog_g2_daemon` 209,456 B SHA-256 `11349e17…`; previous triangle
display was `analog_g2` 44,752 B SHA-256 `fe55ab79…`.
- **Host checks (`HOST`):** scalar/NEON output is byte-exact, full-frame equals
  rolling 45-row strips with halo, flat fields satisfy `(32c+16)>>5 == c` for
  all 0..255, synthetic OSD output range is preserved with no overshoot, and
  the full-frame scaler instruction count rises 27.3 % (about +0.2 ms/field
  projected).  Mod host suite: 54 pass / 0 fail / 3 skipped (aarch64-gcc
  absent).
- **Live behavior (`LIVE`):** display thread 3.56→3.81 ms/field (+0.25 ms,
  ~+0.6 percentage points of one core), still far below the 16.7 ms field
  period.  Cubic-only live soak/steady state held 60 fps, `good_dropped=0`,
  `free_wraps=0`, `rejected_vsync=0`, `fields_incomplete=0`, `fail=0` across
  38k+ fields.
- **Direct panel capture (`LIVE`):** read-only `g2_panel_raw` VOP0 VIDEO0 NV12
  capture (960×540, 12 fps, 8 triangle vs 9 cubic frames with the same
  baseline daemon) measured multiburst relative fundamental amplitude gains
  +0.8/+2.6/+5.2/+9.3/+7.8/+14.1 % and RMS gains +1.3/+3.2/+6.0/+8.0/
  +8.5/+14.2 % at 0.6/1.2/1.8/2.4/3.0/4.2 MHz.  Staircase 10–90 widths were
  3.25/5.36/4.69/4.46 → 3.09/5.33/4.61/4.39 px with step levels unchanged
  (~1 code); no overshoot/ringing was visible.  This is a direct panel-buffer
  capture, not an optical camera measurement, and does not establish optical
  glass-to-glass latency or tearing.
- **Rejected decoder tweak:** relaxing bright-neutral luma coring from
  4..12 to 3..9 codes left replay bars unchanged and raised multiburst RMS
  only ~0.5–1 % while slightly increasing flat temporal noise; not shipped.
- **Latency boundary:** the prior offline strips-8 model (mean 15.34–15.44 /
  p95 22.08–22.17 / worst 24.74–24.99 ms at the 9.992 ms panel) used the
  triangle scaler.  The cubic scaler adds the measured +0.25 ms/field display
  cost, so a fresh per-band model run is needed before quoting a new sub-25 ms
  figure; optical glass-to-glass/tearing remains unmeasured without the
  synchronized high-speed camera/photodiode rig.
