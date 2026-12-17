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
| Die ownership | Volatile LK mode-0 (`0x214`, `modem-pub_key` omitted) on `10.00.81.84` via [`tools/pigeon/pigeon_patch_analog.py`](../tools/pigeon/pigeon_patch_analog.py) + [`sdr/pigeon_bringup.py`](../sdr/pigeon_bringup.py); `--restore` returns 100% stock |
| IQ source | Read-only RTA7 hook ([`sdr/pigeon_rta7_hook.c`](../sdr/pigeon_rta7_hook.c)) with 4-tier 5-instruction `ubfx` auto-shift (`0/2/4/6`) copies 1.5 ms IQ16 halves from `0xFAD40000` into a 128-slot IQ8 ring at `0x0F000000` via bounded `CMD_STREAM` (44 halves = 66 ms, `ovr=0`, zero watchdog trips) |
| Discriminator | [`sdr/pigeon_iq_tx.c`](../sdr/pigeon_iq_tx.c) `2×`-unrolled `clz`-normalized 16 KiB L1-LUT FM-S8 on Pigeon AP0 (`127` codes = π rad), 92 KB batched writes over `/dev/usb-ffs/bulk10` (iface 10, ep `0x8b`) |
| Host demod | [`sdr/pigeon_sdr_daemon.c`](../sdr/pigeon_sdr_daemon.c) 16-URB async `usbfs` ring + `20 ms` chunk-gap reset feeds `fm_cvbs_push_phase_i8()` into `fm_cvbs_demod.c` (`analog.status`/`analog.cmd` IPC, 2 s lock holdover) |
| Display (Route C) | `sdr-canvas.shm` → [`mod_g2_video0.so`](../mods/mods/g2-video0/README.md) + `mod_display_hook.so` acquires `VIDEO0` (`plane_id=4`, `ARGB8_I32=20014`, `1920×1080`) directly under stock `GRAP0` OSD (`last_rc=0`, 1200+ pushed frames verified live) |
| Picture & Tuning | Full `rows=240` fields, `color=1` NTSC lock verified on G2 OLEDs; `CMD_SET_NF` (`DACR`+`VBAR`-safe) updates all 89 `RTOS` + 43 `X164` DDR slots with `faults=0`, while live R5 (`5804` vs `5826 MHz`) testing showed CEVA `X164` caches its channel in private TCM after boot, so channel changes use `pigeon_patch_analog.py --freq <MHz>` + ~30 s LK reload |
| One-command launcher | [`sdr/g2_analog_start.sh`](../sdr/g2_analog_start.sh) (`--start`, `--status`, `--stop`/`--restore`) |

## 2026-12-14 afternoon follow-up (display soak + X164 5.8 GHz search diagnosis)

- **Fullscreen `GRAP0` display soak verified (`ui_held=1`, zero background flash):**
  `mod_display_hook.so` adds mutex serialization, `odji_display_hook_repush_with_pre()`, and `odji_display_hook_set_hold_ui(1)` (parking `GFX-Client` after boot); `mod_sdr_view.so` opt-in `/data/local/tmp/odji/g2-fullscreen` scales `640×360 → 1920×1080` synchronously in `pre_push` on `dji_glasses`'s exact `g_last_buf` pointer (`setsid` launch avoids `adbd` PTY exit). Live-verified for `1,860+` / `60+` frames (`rc=0`, `health=1`) with zero stock-wallpaper flicker. (Note: suppressing stock `push_frame` or passing copied `frame_buf` structs returns `-1001` at ~240 pushes, and `VIDEO0` plane 4 lies behind the opaque idle `GRAP0` layer.)
- **RTA7 `sh=8` + `7.68 MS/s` decimation + `0x0E8DDC` root cause:**
  Live `mb[11]=peak` / `mb[12]=zero_wait` telemetry showed `zw=0` at `15.36 MS/s`, `pk` swinging `2 → 581 → 29 → 182`, and `live_15m_sh8.png` alternating clean Betaflight OSD with static noise bands. Inspecting `cp.img` revealed `pigeon_patch_analog.py` pinned the 2.4 GHz search list (`0x0E8DC4..0x0E8DDA`) but missed the adjacent 12-entry **5.8 GHz search list (`0x0E8DDC..0x0E8DF4`)** and two 5.8 GHz channel tables (`0x0E8C24..0x0E8C3A`, `0x0E8CA4..0x0E8CD8`) plus trailing `cp_RTOS.bin` slots (`0x2BEDDC..0x2BEE70`). These extra slots are now exposed behind `--lock-all-tables` in `pigeon_patch_analog.py` / `g2_analog_start.sh` (and `7.68 MS/s` behind `--7m68`) for live bench verification.

## 2026-12-17 AMT continuous RX bench notes

- **Who owns `/dev/dmi_msg_amt_cmd`:** `dji_hdvt_gnd`, not `dji_amt`. Opening the
  AMT device while `dji_hdvt_gnd` runs returns `EBUSY` (-16). Stop it, send the
  `0x0608` frame, and restart it (or leave it stopped); `dji_amt` must stay up
  to service the CP "glass mode" session.
- **Only one DMA half advances in AMT:** the second half (`+0x16800..+0x2D000`)
  updates while the first half's tail marker stays static. The RTA7 hook now
  follows whichever half advanced instead of a fixed ping-pong; with that fix
  `CMD_STREAM` in AMT runs without tripping the CP watchdog (`lock=1`
  continuously, `zw=0`).
- **Gain:** AMT mode 2 (auto AGC) at `bw=4` saturates the ADC (`pk=4095`,
  ~9 % clipped) → noise. Mode 3 (manual) uses the payload `i16` at `+5`:
  `-34` gives a clean, unclipped level (`pk≈188`, `p_mean≈91`), `-40` gives
  `mean≈40`. Mode 3 and/or `bw=3` entries reset the CP intermittently; mode 2
  `bw=4` was stable.
- **Throughput gap:** at `bw=4` the buffer content is 15.36 MSPS (NTSC line ≈
  975 samples) but the hook delivers one 1.5 ms half every ~4.2 ms (~5.5 MS/s,
  36 % duty) in both SEARCH and AMT. In SEARCH the demod still locks
  (`rows=240`), while in AMT it only reaches `rows≈157` (below the daemon's
  `rows>=180` publish gate, so `fps=0`). Next step is either a faster hook copy
  or checking whether the RXDFE cadence is flow-controlled.
- **Copy vs cadence (measured):** `pigeon_amt_rx bench <src> <n>` sends
  `CMD_STREAM` and prints the hook's `wait`/`seq` counters. Against a static
  source the hook burns its 600000-spin timeout: 1.8 M iterations in 1424 ms →
  ~0.79 µs per poll iteration. Combined with the live `wait/seq≈2000` that
  splits the 4.2 ms half cycle into **~1.57 ms polling wait + ~2.63 ms copy**
  (the RXDFE fills a 1.5 ms half and holds while the hook copies it, so the
  sample stream is contiguous but runs at ~36 % of real time).
  Removing the 720-line `DCCIMVAC` clean loop cut the cycle to ~3.5 ms
  (~6.6 MS/s, `zw=0`) and the canvas still advances (ring stores are coherent
  without it). A two-`ldmia` pipelined copy measured 3.2–3.9 s per 960 halves
  with `zw=118` (no better; Device/ordered reads do not overlap) and was
  reverted to the single 8-word burst. Note: the 600000-spin timeout
  (~0.5 s/half, four times) can itself trip the CP watchdog; shortening it is
  advisable.
- **AMT overwrite:** in AMT the RXDFE free-runs and rewrites the single
  1.5 ms half while the hook needs ~1.9 ms to read it, so ~35 % of samples are
  lost (`rows≈157` = 240×0.65). In SEARCH the DFE paces itself against the
  hook, so the stream stays contiguous (`rows=240`). Getting a clean AMT field
  requires the copy to fit inside 1.5 ms.
- **Publish gate override:** `analog.cmd` now accepts `rows N` (clamped 32..240,
  default 180) so AMT partial fields can be published. With `rows 100` in AMT
  (bw=4, manual gain −34) the daemon reaches `lock=1`, `rows≈238`, `fps=3-7`,
  but the canvas is pure horizontal-noise weave — confirming the samples are
  overwritten mid-copy rather than merely missing rows.
- **`bw=3` (7.68 MS/s) in AMT is a dead end:** mode 2 auto gain yields no
  signal at all (buffer `mean≈5`, `p99≈25`) and mode 3 (`-34`) resets the CP.
  Single uncached word reads cost ~2 µs (`cap` on `0xFAD40000` ≈ 58-124 ms for
  184 KB), while the 8-word `ldmia` burst manages ~0.5 µs per 32 B (~66 MB/s)
  — bursts work, the bus is just slow.
- **AMT entry flakiness:** the same stop-hdvt → `0x0608` → start-hdvt recipe
  gives a strong signal (`pk≈123-315`) on some boots and a weak one
  (`pk≈25-60`) on others, and the CP resets intermittently within seconds of
  the entry. The RF gain/LNA is only configured when hdvt starts after the
  entry; starting hdvt later does not restore it.
- **NEON copy & bandwidth limit:** `CPACR=0x00F00000` (cp10/cp11 full
  access) is already enabled by the CP firmware, so the RTA7 hook now uses a
  NEON copy (`vldmia` 64 B → `vshr.u16` → `vmovn.u16` → `vstmia` 32 B,
  d0-d11 saved with `vpush/vpop`; verified byte-identical to the scalar
  `ubfx` reference for all five shift tiers under `qemu-arm`). Hook binary
  shrank to 3240 B. On hardware the AMT half copy only improved 2.63 → 2.41 ms
  (`wait/seq≈2400` → 1.9 ms wait of the 4.3 ms cycle) and SEARCH stayed
  3.3-3.5 ms/half. Reason: at 15.36 MS/s the RXDFE DMA writes 61 MB/s into
  the same buffer while the hook reads ~92 KB + writes ~46 KB per half from
  the same port (~66 MB/s observed for reads). Total demand (~150 MB/s)
  exceeds the port, so AMT cannot be drained in real time by any copy
  instruction; SEARCH's self-pacing is what keeps its fields contiguous.
- **X164 Band 4 descriptor is not a scan range:** tried collapsing the X164
  Band 4 descriptor (`0x09A010`: `<HHI` min_nf, max_nf, base_khz) and its five
  limit pairs (`0x0E8A90` / `0x0E8BB0`) to the target frequency to stop the
  SEARCH sweep. `(min=max=nf, base=5804000)` and `(nf-2..nf+2,
  base=5802000)` both killed reception completely (`pk≈2`), while the widened
  `5470..5969 MHz` descriptor still tunes (occasional `pk` 3100–4095). With
  `--lock-all-tables` the descriptor is now centered on the target with the
  stock 149 MHz span (`0x09F0..0x0A84`, base 5730000 → 5730..5878 MHz,
  center 5804.0): reception returns (`pk` 5×4095 / 11×~100–280 / 14×~2–11 in
  30 samples at 0.2 s), so ~150 MHz is enough for the PLL/VCO and the span is
  not what causes the alternation.
- **SEARCH alternation is an AGC/gain hunt:** `pk` samples at 0.2 s alternate
  between `4095` (saturated), `~100–280` (usable) and `~2–11` (almost
  nothing) with the channel pinned — the CP sweeps gain rather than retuning
  away every sample. With the NEON hook the SEARCH stream gives `rows≈159–240`,
  `color=1` (`rows=159`/6.8 MB/s/fps 6), `fps 8` with `rows=240`, and a
  recognizable but banded scene in `sdr-canvas` (std≈102); the tearing tracks
  those gain swings/dropouts.
- **Display flicker root cause (dmabuf capture):** even with `ui_held=1`
  parking the stock `GFX-Client` push thread, the EW GUI keeps rendering the
  home wallpaper and the "Connection failed. Try to link goggles to aircraft…"
  dialog into the SAME 1920×1080 dmabufs the mod scales the canvas into
  (capture frames show wallpaper/dialog bands over the analog picture). An
  own-frame push path was added (`sv_own_ok`, gated by
  `/data/local/tmp/odji/g2-ownframe`; allocates 2×1920×1080 ARGB8_I32 via
  `fb_mem_alloc_with_info` and pushes with `odji_display_hook_push_direct` to
  `odji_display_hook_get_plane()` = plane 5, `own=1`, `rc=0`, 124–174 frames) —
  it removes the shared-buffer fight, but the `dji_glasses` process exits
  ~40–50 s later with `DjiGuiMwHandleMsg error!`. Follow-ups: single-buffer
  reuse (no flip) still exits at ~99–107 frames; on-demand `fb_mem_init` (alloc
  fails without it) still exits; GRAP1 (plane 6) acquire returns rc=-1001
  (plane 255), so no free upper plane. The default `pre_push` + `repush` path
  stays alive (385+ frames / 60 s), so the own-frame path stays off (flag
  removed on device) until the app-exit issue is understood.
- **Display flicker fix (EW render park):** the EW renderer (`libewrte_gfx_soft`)
  calls `EwBspDisplayCommitBuffer(void *fb_handle)` from `GfxEndUpdate` after
  every paint into the GRAP0 dmabuf; the compositor push thread being parked
  did not stop it. `mod_display_hook` now also interposes
  `EwBspDisplayCommitBuffer` (resolves the real symbol in
  `libewplatform_unity.so` via `dlopen(RTLD_NOLOAD)` and forwards the x0
  handle) and parks the EW render thread while `hold_ui` is set. Verified:
  `ui_held=1`, 6/6 dmabuf captures over ~10 s show both surfaces staying on
  the analog canvas (no stock wallpaper / "Connection failed" dialog
  re-appearing), `dji_glasses` stays alive (`frames` 123+ and growing).
- **Display fix verified live:** after the EW-render park, `frames` grew
  steadily (177 -> 367 over 60 s, `health=1`, `dji_glasses` stayed alive),
  `fps=4-6 locked=1`, and consecutive dmabuf captures (~1.3 s apart) differ
  (md5 `fdc39c5d` -> `7fcde1de`, mean pixel diff 36.3) — the canvas is what is
  pushed and it keeps updating; remaining tearing is the analog signal itself.
- **Gain via CP's own AMT mode-3 command:** re-tested `0x0608` mode 3 (−34)
  via `pigeon_amt_rx` with the stream stopped: reply ok (`cp_state` changed),
  `alive` at +2 s, then the CP reset again (device re-enumerated, `devnum`
  jumped to 37, `alive: False`). The CP-native manual-gain path is therefore
  flaky as well, not only the hook-side direct write.
- **hdvt `SDR_AP_CMD` frame path (offline):** CP receive loop at `0x1007c778`
  checks magic `0xFEEDFACE` at frame[0], `data_size <= 1599`, takes
  `cmd_set` from word2 bits[15:14], `cmd_id` from byte[6], and copies the
  payload into the message at `+72` (`0x1018ccf0(..., 0x6f)`).
  `dji_hdvt_gnd` `SDR_AP_CMD_SET_ANALOG_MODE` call site (`0x10d08`):
  `hdvt_send_cmd_to_cp(fd=[ctx+0xc4], set=1, id=0x2e, payload=arg+0x14,
  u16=[arg+0x10])` — the payload bytes come from a runtime struct that has
  not been recovered, so no blind `0xFEEDFACE` frame was sent (low battery on
  the bench unit; a wrong frame already reset the CP once).
- **hdvt frame ABI (decoded):** `hdvt_send_cmd_to_cp` (`0x226d4` Thumb):
  `r0=fd`, `r1=cmd_set`, `r2=cmd_id`, `r3=payload`, stack `[sp+0x510]=u16 len`,
  `[sp+0x514]=log id`. It emits `CE FA ED FE`, byte4=`(len+1)&0xFF`,
  byte5=`((len+1)>>8) | (cmd_set<<6)`, byte6=`cmd_id`, payload at byte 7.
  The `SDR_AP_CMD_SET_ANALOG_MODE` sender (`0x10d08`) passes
  `payload=arg+0x14`, `len=u16[arg+0x10]`, `set=1`, `id=0x2e`, log id `0x57`;
  the `arg` struct comes from a runtime caller that has not been located yet
  (no direct `bl` targets, literal-pool or relocation references found), so
  the payload bytes are still unknown and no `0xFEEDFACE` frame has been sent
  live (avoiding another CP reset on the low bench battery).
- **SET_ANALOG_MODE caller search (dji_hdvt_gnd):** no ARM or Thumb-2 `BL/BLX`
  targets `0x10d08/0x10d09`; no literal-pool word, no `R_ARM_RELATIVE`, no
  `movw/movt` pair references it. The only occurrence is the pointer word
  `0x10d09` at `.data 0x58144` inside a sparse ops-like struct with
  `0x11811` (`SET_SDR_SILENT`) at `0x5815c` and `0x11109`/`0x91c5` at
  `0x580d8/0x580e4`; the runtime caller remains unresolved. `.ARM.exidx`
  gives 410 function starts (`0x10d08`, `0x10d98` included) if a full
  mixed-mode callgraph pass is needed.
- **Full exidx pass (`dji_hdvt_gnd`):** all 410 `.ARM.exidx` functions decode
  as Thumb; the pass collected 5,825 PC-relative/literal references, only two
  into `.data` (`0x56948`, `0x5617e`) and none in `0x58000..0x58250`.
  `.rel.dyn` has 312 `R_ARM_RELATIVE` entries but `0x58144` (`0x10d09`) is
  not among them (nor any addend pointing at the ops region), so the
  `SET_ANALOG_MODE` sender reference is runtime-populated or fixed-base — the
  caller and thus the `arg+0x14` payload layout remain unresolved. Live
  `0xFEEDFACE` test still pending a charged battery.
- **Runtime read of `dji_hdvt_gnd` (Pigeon root):** `setenforce 0` on Pigeon
  makes `/proc/232/mem` readable. Runtime layout: text at `0x7f580000`, data
  at `0x7f5d6000` (file offset `0x55000`). The sparse ops table resolves to a
  dense 12-byte-entry table at `0x7f5d9000` with `{fn_ptr, ctx/lib_ptr, flag}`:
  entry 27 (`0x7f5d9144`) = `0x7f590d09` (`SET_ANALOG_MODE` sender
  `0x10d09`), entry 29 (`0x7f5d915c`) = `0x7f591811` (`SET_SDR_SILENT`
  `0x11811`). The `SET_ANALOG_MODE` function forwards its caller's message
  payload verbatim (`u16 len` at `arg+0x10`, bytes at `arg+0x14`) to
  `hdvt_send_cmd_to_cp(set=1, id=0x2e)` — the payload layout is owned by the
  DUSS sender (numeric id, no matching string in E3T `/system`).
- **DUSS sender search (runtime+offline):** scanning the runtime text
  (`0x7f580000..0x7f5d5000`) and `.data` for addresses into the ops table
  region (`0x7f5d8000..0x7f5d9200`) yields 0 references; `.data` has no
  pointers to rodata strings beyond `/dev/ion` (no name-descriptor table).
  `dji_sys`'s `antenna_analog`-like strings are only the unrelated ADSB
  `set_antenna` path. The DUSS id/sender that invokes table entry 27 is still
  unknown, payload layout unrecovered, no live `0xFEEDFACE` sent.
- **CP message table (runtime dump via hook `cap`):** the CP's msg router
  `0x1018ccf0` tables (RAM `0x1104c904..`) were zero in the dump, but a dense
  handler table at `0x10a79af4` (indexed by msg id, default stub `0x107ff740`)
  has special entries e.g. index 111 (`0x6f`, the `0xFEEDFACE` frame msg) →
  `0x1080efa4`. That region is outside `cp_RTOS.bin` (loaded at `0x10020000`,
  3.6 MB) and a `cap 0x1080EE00` dump shows mostly zeros with a descriptor-like
  `{0, 0x1080efa4, 0x0004006f, 0x0004001b}` at `0x1080efa4` — the SDR command
  sub-dispatch was later located at `0x101a0978` (see below).
- **CP msg-descriptor region (cap dump `0x10800000`):** the handler-table
  entries at `0x1080xxxx` are 16-byte descriptors `{0, self_ptr, u32 a, u32 b}`,
  e.g. `0x108007c4` → `{0, self, 0x00040001, 0x00040001}` (a.lo = index 1),
  `0x1080efa4` → `{0, self, 0x0004006f, 0x0004001b}` (a.lo = 0x6f=111,
  b.lo = 0x1b=27), `0x10802c14` (index 3, b.lo=0x1d), `0x108034ac` (index 4,
  b.lo=0x1a). The region is descriptor data (mostly zeros), not code; the
  default handler `0x107ff740` and the sub-dispatch code live elsewhere.
- **Descriptor layout decoded (`0x1080xxxx`):** the 16-byte prefix is part
  of a task/subscriber descriptor: `+0x00=0`, `+0x04=self`, `+0x08=u32`
  (hi16=4, lo16=msg id, e.g. `0x0004006f`), `+0x0c=u32` (hi16=4/1, lo16=
  second id `0x1b`/`0x1d`/`0x1a`), `+0x18=fn` (cp_RTOS task/message loop:
  HLC `0x101949a0`, Sys_monitor `0x10070648`, Diag_recv `0x10070930`),
  `+0x1c=ctx` (`0x110563b8` for HLC), `+0x24=u32` (0x2e for HLC, 0xe7 for
  Diag_recv), `+0x28=name ptr`, `+0x38=inline name` (`"HLC"`, `"Sys_monitor"`,
  `"Diag_recv"`). `0x101949a0` dispatches on `[msg+0x10]` with a jump table
  for ids `0x502..0x533`; id `0x2005` is decoded arithmetically and routed to
  `0x1019507c` → SDR sub-dispatcher `0x101a0978` (see below).
- **hdvt uses `/dev/dmi_msg_remote_cmd`, not `amt_cmd`:** runtime fd inspection
  on Pigeon (SELinux permissive in the volatile boot) shows `dji_hdvt_gnd`
  (pid 229) holds `/dev/dmi_msg_remote_cmd` (fd 33) plus `/dev/dmi_data_hs`,
  `/dev/dmi_data_video`, `/dev/dmi_data_video2`. The earlier assumption that
  `0xFEEDFACE` frames go to `/dev/dmi_msg_amt_cmd` is wrong; the AMT "MT"
  frames use `amt_cmd`, while hdvt's `SDR_AP_CMD_*` frames belong on
  `remote_cmd` (must be written with `dji_hdvt_gnd` stopped / fd free).
- **CP SDR sub-dispatcher found (`0x101a0978`):** tracing the HLC loop
  `0x101949a0` shows msg id `0x2005` (set by the `0xFEEDFACE` receive loop)
  is decoded arithmetically: `0x2005-0x533=0x1ad2`, then `-0x9ce=0x1104`,
  matching the `0x1104` branch at `0x10194c54` → `0x1019507c`. That handler
  loads `flags=[msg+0x20]` (frame byte5 bits2..3), `len=[msg+0x1c]`
  (byte4 + byte5 bits0..1 = payload+id len), `set=[msg+0x24]` (byte5
  bits6..7), `buf=[msg+0x48]` (id + payload) and calls the SDR command
  dispatcher `0x101a0978(flags, len, set, buf)`. The dispatcher switches on
  `buf[0]` (frame byte6, cmd id) via a 58-entry jump table at `0x101a09e4`
  (ids `0x06..0x3f`) plus secondary tables; after a set==1 command it calls
  `0x1019ad64(cmd_id, unsupported)` (ack, with `unsupported=1` set only on the
  default stub). Key CP handlers:
  - `0x19` (`SET_SDR_SILENT`) → `0x1019f82c`: payload[0]==0 calls
    `0x1019d6d4` + 100 ms sleep + `0x1019f740`; payload[0]==1 runs
    `0x101d6428(6)`/`0x101d8834` + 100 ms + stops/resets several subsystems.
  - `0x2e` (`SET_ANALOG_MODE`) → `0x101a0f24`: **log-only stub** (calls
    `0x1006d190(0x2358, 2, 0)` and returns; acked with `unsupported=0`).
    So the hdvt `SET_ANALOG_MODE` frame (`set=1, id=0x2e`) does not change
    any gain/mode in this Pigeon CP RTOS — its payload is ignored by the
    handler (expected layout is still hdvt arg+0x14, u16 len at arg+0x10),
    and `0xFEEDFACE` frames for it are low-risk for CP stability (no-op+ack).
  - Other mapped ids: `06` debug read, `07` debug write, `0d` rt status,
    `0e` freq energy, `10` sdr log, `12` rf cert config, `13` push FC OSD,
    `14` GPS cfg ack, `15` GPS info, `19` silent, `1c` VT config,
    `1e` channel test, `1f` factory, `2e` analog mode (stub), `2f` and
    `30` (payload[0]==1 → CP msg 0x53 via `0x101de69c`), `32`, `33`/`34`
    country code, `39`-`3b` MAC/PHY params, `3f` search req, `40` select UAV,
    `45` watch mode, `46` signal strength, `4b`, `53` DFS CAC, `5b` MU FPV,
    `64` peer cancel, `65` relay freq, `69` relay func, `6c`/`6d` etc.
  - The hdvt `bl 0x226d4` (`hdvt_send_cmd_to_cp`) call-site scan yields the
    full id map of SDR_AP_CMD senders in `dji_hdvt_gnd` (e.g. `set=1,id=0x19`
    silent, `set=1,id=0x2e` analog mode, `set=3,id=0x0d` rt status,
    `set=3,id=0x06/0x07` debug read/write, `set=3,id=0x3f` search req).
  - Device was offline at the end of this session (G2 `2ca3:0021` no longer
    enumerated on host USB; only a separate G2/N3 `2ca3:0020` present), so no
    live `0xFEEDFACE` frame was sent; next time a test can use
    `pigeon_dmi_cmd` against `/dev/dmi_msg_remote_cmd` with `dji_hdvt_gnd`
    stopped (set=1,id=0x2e is a safe no-op probe; set=1,id=0x19 silent has
    real side effects).
- **Gain pin experiment:** `CMD_PIN_GAIN` (cmd 8) in the RTA7 hook writes the RX
  context gain fields `puVar4[6]/[7]` (`ctx = *(0x101d6a74)`,
  `ctx+0x20F1C+0x10/0x12`) to the requested u16 every 29 Hz tick
  (`pigeon_amt_rx pin ffde` = −34). With the pin active SEARCH `pk` settled to
  a steady ~100–240 (no 2–11 / 4095 swings) for several seconds, but the CP
  reset shortly after (unpin returned `PIN ok=0`, then USB gone). A single-write
  mode (`pin ffde once`, mb[4]=2) crashed the CP immediately (`PIN ok=0`, USB
  gone) — writing the RX context gain fields from the hook is not safe; hook
  default remains pin-off.
- **CP MMU (short-descriptor, `TTBCR=0x20` → N=0, `TTBR0=0x113b8000`):**
  `CMD_MMU_INFO` (cmd 7 in the RTA7 hook, `pigeon_amt_rx mmu <va>`) reads the
  L1 descriptor. Mailbox `0x0F800000` section is `TEX=110, C=0, B=0` (Normal
  Non-cacheable) — that is why the ring/mailbox need no dcache clean. The
  RXDFE buffer `0xFAD40000` L1 entry (`0x2c052105`) is a page-table
  descriptor; its L2 table lives at PA `0x2c052000`, which is not mapped in
  the CP VA space (`safe_read32_asm` faults) and is unreachable from the AP's
  `/dev/mem` too. A temporary 1 MB section remap in the CP L1 table to read the
  leaf reset the CP — do not retry without an offline page-table dump.
- **Display:** the `dji_glasses` restart in `g2_analog_start.sh` can lose the
  race against init's stock service (`init.svc.dji_glasses` must be `stopped`
  before the manual `LD_PRELOAD` launch, otherwise it exits `rc=1` with an
  empty `glasses.log`). `ui_held=1` + fullscreen canvas removes the stock UI
  flicker; screen captures of both 1920×1080 dmabufs contain only the analog
  canvas.

Still open: runtime CEVA `X164` frequency-change path without LK reload, and the stock `libOmxMdcSenderSink` liveview injection path ([`findings/mods-and-ui/g2-display-and-liveview.md`](../findings/mods-and-ui/g2-display-and-liveview.md)).

DJI's [Goggles 2 FAQ](https://www.dji.com/support/product/goggles-2) lists no
stock analog video input. This describes the product's supported functions.
It does not settle what a future receiver implementation could do. The
existing [OpenDJI SDR stack](../sdr/README.md) targets Sparrow2 on N3/G3.
The G2 uses Pigeon. This review found no G2 sample producer in the
application code inspected. Do not select an N3/G3 hardware backend for G2.

## Evidence by stage

| Stage | Observation | Boundary |
|---|---|---|
| Input from the actual G2 (2026-12-12) | At 23:14:09 and 23:14:11 CET, analog.status, sdr-canvas.shm, sdr-canvas.bin and capture_*MHz.iq were absent from OpenDJI's default data directory. | Superseded by the 2026-12-13 live run above; at that time the Pigeon die path was not open. |
| Decoder | A continuous synthetic 15.36 MS/s single-channel IQ16 stream produced 102 PAL fields and 123 NTSC fields on the host. | Two separate runs. These are test patterns. |
| Short reference captures | s8_6.iq yielded a 112-line strip. Both lanes of t_a0c.iq yielded 101 lines each. s8_1.iq and s4_3.iq were rejected. | Local shramko-analog-fpv-link demod/data test fixtures at 15.36 MS/s, around 11 ms each. None is a full field or attributable to the attached G2. |
| Display | A 1280×720 H.264 host preview of the test patterns decoded successfully. | No G2 display path was tested. |
| Portability | The preview compiled and linked for Android 9 ARM64 and ran on Linux x86-64. | No installation, firmware change or execution on the goggles. |

## Run the receiver-independent preview

The [preview](../sdr/analog_preview.c) takes an existing, continuous stream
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

The missing link is a documented, available G2 sample source. For the first
replay, record the layout, rate, channel count, continuity and provenance.
A useful initial fixture would contain at least 100 ms of uninterrupted IQ
from a known changing test pattern. Confirm the pattern changes with the
camera, that consecutive fields remain synchronized, and that stopping the
source stops new video. Treat on-screen playback and latency as separate tests.
