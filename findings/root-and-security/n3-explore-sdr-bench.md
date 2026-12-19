# N3 SDR / radio bench-work map — consolidated status and prioritized queue

**Date:** 2026-12-19  
**Branch:** `research/n3-unexplored` @ `08baaed`  
**Scope:** analysis and documentation only. No device writes, reboots, TX, DUSS/TA calls, or new
measurements were performed for this memo. The governing constraint is receive-only RF work and
no boot/partition/`/system` writes (`AGENTS.md` §1). Host tests below were compiled into
`/tmp/opencode/t14` so the worktree was not modified.

**Evidence labels** (per `findings/README.md`): **LIVE** = local hardware measurement;
**REPLAY** = recorded/synthetic input; **STATIC** = code/image analysis; **EXTERNAL** =
third-party result; **HYPOTHESIS** = untested; **DISPROVEN** = failed under the stated test.

> **Worktree vs upstream note.** `origin/main` `9874738` (2026-12-18, "reconcile N3 four-chain
> reports, G3 transport results and platform evidence") is not an ancestor of this worktree's
> `08baaed`. It adds an external four-chain N3 receiver report and external G3 TX-buffer numbers
> (see §2.9, §2.2, §2.12). This memo uses the worktree files as the primary state and marks
> `9874738` additions explicitly as **EXTERNAL / upstream-only**.

---

## 1. Status at a glance

| # | Track | Worktree state | Host-only vs bench | Main gate / dependency | What closes it |
|---:|---|---|---|---|---|
| 1 | **M7 D-cache stage 2** | Ring moved to quiet `0x73340000` (default ON); quiet-window probe **LIVE** on N3 (`0` changed quiet bytes vs `9,918,554` in HARQRAM0 positive control); D-cache default OFF, model test **REPLAY** PASS; N3 packer A/B not run (`m7-dcache.md:48-54,243-271,318-419`) | Host build + **bench** (`demods8 --dcache`) | `-DODJI_M7_DCACHE=1` hook; daemon N3 plumbing; MPU/corruption checks | N3 cached-vs-uncached gain with zero corruption/stock damage and clean restore |
| 2 | **USB pool widen (67/83/94 MB/s predicted)** | Depth-N host pipeline merged/tested; stock pool N3 depth≥8 saturates ~30–32.6 MB/s **LIVE** (`urb-pool.md:417-446`); widen build merged default OFF; G3 1600 widen **LIVE** 44–59 live / 91–94 bare (`m7-usb-throughput.md:761-803`); N3 widen **not measured** | Host build + **bench** (`pool report/widen`, `bench-async`, `streamraw async`) | Shape check (`delta=0x1c`, `cfg0=2048/5`); 32 KiB does not fit `.bss` | N3 `pool` report, 8/16 KiB widen matrix, byte-identical stream, clean revert |
| 3 | **Dump-engine cfg sweep (32 points; tooling unmerged)** | Analysis says no stride/decimation/start-window register; stock cfg only `0x00103100` / `0x00130001`; expected 0 % frame-rate gain (`dump-engine-cfg.md:121-163,151-163`). `CMD_DUMP_CFG`/`CMD_DUMP_REGS`/`dumpregs` not in HEAD; unmerged branch has mask and ID bugs (`rx-timing.md:197-206`) | Host tooling fix + **bench** with PAL VTX | Must use whitelisted cfg values; current `iq` has no guard; wedge risk | 32-point capability map (or corrected set) with decode/spectrum check; no valid decimation field or a confirmed one |
| 4 | **Field-aligned capture** | Capture-then-slice command 20 merged default OFF; `fm_sync_detect` host **REPLAY** PASS; `align` CLI exists; **LIVE** correlation never run; docs' metadata/flags response is stale vs current code (`s2_ap_hook.c:1645-1671`, `field-aligned-capture.md:102-163`) | Host fix (metadata optional) + **bench** (static PAL VTX) | PAL V-sync in 16 ms snapshot (~80 % at bw=4); status-1 retry | Aligned pair first-line corr > 0.9, unaligned/offset negative controls fail, residual < ~10 samples |
| 5 | **Clip-diversity (154/156 synthetic, no hardware)** | Selector merged default OFF on `host16`/`host16raw` MIMO/DIV; synthetic results reproduced **REPLAY** (NTSC 156→0, PAL 154→0 affected rows); no **LIVE** run (`clip-diversity.md:106-123,149-206`) | Host/offline done; **bench** with VTX + overload | Verify 12-bit rail (~2047/2040 threshold); two live lanes | Real overload switches lane, improves rows/PSNR, seam/CPU/fallback measured |
| 6 | **wm1695 search-hold** | G3 `wm1695` target exists; `CMD_SEARCH_HOLD`/`CMD_SET_GAIN` validate only `za530_pro` words and return `0xe0000005` on `wm1695` (words read 0); live `wm1695` L1C2 overlay dumped; analogous state machine located, not patched (`analog-receive-cycle.md:57-59,149,245`) | Host static + **G3 bench** | Locate wm1695 hold/clamp words and write guarded protocol/host test | Guarded hold works on G3 wm1695, holds RX continuous, clean release |
| 7 | **Capture stall 106–249 s** | **EXTERNAL** only (DMA ptr `0x5002005c` sticks at 0 after 106–249 s; one clean 446 s); daemon watchdog + status exists; **not reproduced in short runs**; several mitigations untried (`analog-receive-cycle.md:100-117`, `s2_sdr_daemon.c:860-865,1323-1340,3065-3095`) | Host log analysis + **N3 long soak** | >250 s (ideally 450 s+) receive-only capture run | Reproduce/characterize trigger; watchdog/avoidance/in-device restart; recover or flag |
| 8 | **Fast-gain to N3** | Findings-only redirect (`fast-gain-in-radio.md`); no code in `sdr/`; register/table addresses recorded in the report are not verified for N3; N3 L1C-side addresses unknown; needs search-hold (`analog-receive-cycle.md:252-340`) | Host static first; **bench** only after mapping + hold | N3 hold words, gain-mirror words/table, RF bus base/offsets | Guarded N3 register-write path changes gain in samples without picture loss/assert |
| 9 | **Two dead RX chains / 2T4R + L1C key blocker** | N3 has 4 antennas (FCC) and 4 RXDFE blocks/rings; only RXDFE2/3 run; masks `0x01/0x02` return `len=0`; no single-bit register enable found; N3 `l1c.img` public keys fail (`plain_cksum`), so live 0900 clamp site is unmapped (`antenna-paths-and-combos.md:39-59`, `n3-bench.md:124-151`). Upstream `9874738` adds an **EXTERNAL** modified-receiver four-lane report | Host static (needs live N3 L1C/L1C2 map) + **bench** | Obtain/dump live N3 `l1c.img`/L1C2; locate receiver-count clamp; avoid `0x52000100` hole | RXDFE0/1 tick, all 4 lanes independent, matched 1/2/4-lane comparison |
| 10 | **Raven N3 port (unported)** | Worktree docs: `n3_0900.json` status unported, `profiles complete` exits 1, `cfg` refuses; AP/L1C symbols move, only 2 chains tick, Raven ring `0x732f0000..0x733a3fff` unsafe on N3, CP unported (`third-party-sdr.md:8-38`, log `2026-12-12-to-15.md:29`). Upstream `9874738` adds **EXTERNAL** N3 four-chain trial/CP port notes | Host port/analysis + **bench** after port | 2-lane vs 4-lane; CP entry/mailbox; AGPL clean-room; quiet ring is ours | N3 profile complete and measured locally (2-lane or 4-lane) |
| 11 | **Analog receive-cycle leads not tried** | G3 1600 cycle resolved ~507 ms (za530_pro) / ~525 ms (wm1695); search-hold gives 100 % strong on za530_pro; N3 cycle/gaps unmeasured; scheduler P1–P3/POC 1.4 no visible gain; leads 2/3/4 untried (`analog-receive-cycle.md:23-163,167-235`) | Host/offline + **bench** | N3 `gate-scan`; lead-specific harness | Each lead tried/closed; N3 periodic gap behavior known |
| 12 | **Third-party SDR comparison** | Raven/Tinkerglass/OpenN3Display/TamairNV/external claims reviewed; N3-02/quad synthetic comparisons exist; no matched local same-capture comparison (`third-party-sdr.md`, `n3-bench.md:95-122,216-232`) | Host matrix/replay + **bench** matched capture | Same input bytes/geometry; licence boundary (AGPL/GPL no copy) | Decision matrix + matched 2/4-lane capture + per-field timing |
| 13 | **Custom firmware L3 options** | Analysis only: L1 hook shipping; L2 persistent AP patch cryptographically feasible but not attempted; L3 own stack blocked by unproven S2 DSP execution + L1C RF calibration; recommendation predates pool-widen/dump-cfg results (`custom-sdr-firmware-options.md:14-20,41-73,95-104`) | **Host/static only** | `AGENTS.md` forbids boot/partition/`/system` writes; DSP execution unproven | Updated decision record; no bench until blockers resolved and operator authorizes |

---

## 2. Track details

### 2.1 M7 D-cache stage 2

**Current state.** **STATIC + LIVE (stage 1).** The streaming ring is moved by default to the
quiet 512 KiB window `0x73340000..0x733bffff` (`sdr/s2_ap_hook.c:121-174`, `IQ_RING_SUBFRAMES 4` →
491,520 B ring + 32 KiB frame buffer = 4 ms at bw=4 / 2 ms at bw=5). `sdr/m7_cache.h` implements
exact-subregion MPU R13 planning, overlap and core-wide cacheable-region interlocks, invalidate
before enable, clean+disable on exit; `sdr/test_m7_cache.c` model test T1–T10 passes (**REPLAY**).
`quiet_window_probe.py` sampled the N3 with the AP hook loaded (2026-12-12): quiet window
**0** changed bytes, HARQRAM0 positive control **9,918,554** changed bytes across 29/30 pairs, old
ring bottom 0 changed (`m7-dcache.md:243-259`). The probe verdict logic is covered by `--selftest`
in CI.

The cache itself is **default OFF** (`ODJI_M7_DCACHE=0`, hook `a3` bit 25 plus build flag
`-DODJI_M7_DCACHE=1`). On N3, the daemon's AP8 reader only requests the cache bit when
`g_target_g3` is true (`sdr/s2_sdr_daemon.c:1806`), so even a D-cache build does not use it on N3
without a one-line plumbing change or manual `demods8 --dcache`.

**Measurements.** G3 (`e3t_zv902` fw 01.00.1600) reports two different small gains:
`m7-usb-throughput.md:735-747` says `demods8 --dcache` 4.44 vs 4.27 MB/s (+4 %);
`analog-intake-chroma-snr.md:722-725` says 4.73–4.85 vs 4.30 MB/s (~+10 %), field ceiling
unchanged. N3 stage-2 A/B has **not** been run; `m7-dcache.md:318-419` says "nothing here has been
run" while §0/§2.3 record the quiet probe as measured — treat §4/§6 "unverifiable" text as
stale/partial, and `findings/sdr/README.md:72` ("offline, no hardware") as stale.

**Exact files/tools/measurements needed.** Host: build hook with `ODJI_M7_DCACHE=1 bash
sdr/build.sh` (or compile `s2_ap_hook.c fm_fe_m7.c fm_sync_detect.c` with `-DODJI_M7_DCACHE=1`,
`-T s2_ap_hook.ld`), stage via `sdr/s2_ap_bringup.py` (bench), keep `sdr/s2_usb3_ctl`,
`r32`, `ping`. Bench session: step 0 refusal gate (`demods8` uncached vs `--dcache`; refusal
`0xe0000005` if gate fails), step 2 interleaved `demods8 0x80000 0x04 0 --dcache` vs uncached (8
runs each), step 3 corruption suite: `signal_db`, phase autocorrelation lag 61,440 / 32 KiB,
32-byte block repetition, sync counters, stock health/`ping`/`restore`, reversibility
(`r32 0xe000ed14 1` CCR.DC clear, `r32 0xe000eda0 1` RNR=13 RASR=0, `r32 0xe000ed98 1` = 12), step 4
long run + daemon route + 30 min soak only if 1–3 pass (`m7-dcache.md:318-419`).

**Safety/constraints.** Core-wide `CCR.DC` is the highest-risk lever in this list; the code
refuses if any other enabled MPU region is Normal-cacheable, but a stock ISR touching the window,
a missed clean, or a wrong window corrupts silently. Never enable on G3 1400 (code refuses;
`m7_cache.h:201-213`, target accepted only N3_0900/G3_1600). Never enable cache on the old
`0x731d8000` ring. Note current code inconsistency: `m7-dcache.md:288-293` says both G3 targets
refuse; `m7_cache.h` accepts G3_1600 only; `analog-intake-chroma-snr.md:716-718` says both accept.
Receive-only; hook volatile; full bring-up recovers a wedged hook.

**What closes it.** N3 A/B gives a measured MB/s gain (predicted 8–12 MB/s from 2.8–3.0 MB/s,
ceiling 15.36 MB/s if divider is removed; `m7-dcache.md:373-388`), with zero corruption, clean
`ping`/`restore`, and confirmed CCR/MPU restoration; then optionally daemon N3 plumbing and soak.
If gain is ~4–10 % like G3, record that the discriminator/USB is the next wall.

---

### 2.2 USB pool widen (predicted 67/83/94 MB/s)

**Current state.** **STATIC + host-verified + LIVE (N3 stock pool, G3 widen).**
- Host depth-N pipeline `sdr/usb_bulk.c` (98 checks, `test_usb_bulk.c`) and `s2_usb3_ctl
  bench-async` / `streamraw … async [chunk] [depth]` merged (`urb-pool.md:44-55`).
- N3 2026-12-12 live depth matrix (build 29024, `za530_lite`, 8 MiB from `0x731d8000`): depth 1
  8 KiB = 11.0 MB/s; depth 8/16/32 = 29.5/28.8/32.6 MB/s; 64 KiB depth 1 = 8.9, depth 8 = 28.4;
  ceiling ~30–32 MB/s = stock 2 KiB pool (`urb-pool.md:417-446`).
- `CMD_USB_POOL` (id 19) report exists in every build; widen action only in
  `ODJI_USB_POOL_WIDEN=1` build, magic `0x0d1b0001`, 512-aligned 4 KiB..16 KiB, five `.bss`
  replacement buffers (~184 KiB total `.bss`, ends `0x611ad0c0`; verified by our build),
  revalidated revert (`usbdev-bulk-pool.md:169-265`; `sdr/s2_ap_hook.c:272-290,1159-1445`).
- Predicted from third-party fit (`47 µs + 9.2 ns/B`): 8 KiB 66.9, 16 KiB 82.9, 32 KiB 94.0 MB/s
  (`usbdev-bulk-pool.md:28-48,146-165`; `urb-pool.md:195-223`).
- G3 1600 (`e3t_zv902` build 38460) live pool-widen measurements: widen 16384 live route
  44–59 MB/s (best 58.66), pure USB 91.43/93.77 MB/s; widen 8192 live 39–50; 61.44 still not
  reached; instrumented stream loop shows wait ≈ 0–2 ticks and skips >0, so cap is send loop not
  ring supply; `/data` full produces silent `rc=-6`; die degrades (`-71`) after each streamraw
  (`m7-usb-throughput.md:761-857`).
- N3 pool-widen itself is **unmeasured**. Upstream `9874738` adds an **EXTERNAL** G3 report
  (build 38460, 128 MiB): 2 KiB 28.4–30.1, 8 KiB 73.4–74.6, 16 KiB 97.3–97.9, 32 KiB
  114.5–117.9 MB/s; a separate 30 s FM_S8 no-TX run gave 2.43 MS/s at 2 KiB → 14.04 MS/s at
  32 KiB with skips still 8.2 % (`git show 9874738:findings/sdr/usbdev-bulk-pool.md`
  §External G3 throughput measurements).

**Exact files/tools/measurements needed.** Read-only `s2_usb3_ctl pool` on N3 default hook
(records `delta`, class, `cfg0=2048/5`, element caps). Then pool-widen hook build
(`ODJI_USB_POOL_WIDEN=1`), `pool widen 8192` / `16384`, `bench-async 0x731d8000 0x800000 8192 32`
(expect ~67 / ~83 MB/s), chunk × depth grid `8/16/32/64 KiB × depth 1/8/32`, `streamraw … async`
byte-identical `cmp`, then `pool revert` and repeat baseline (`usbdev-bulk-pool.md:269-325`).
Note tool prints MiB/s (~4.9 % lower than MB/s; `urb-pool.md:194-200`, `m7-usb-throughput.md:686-688`).

**Safety/constraints.** Rewrites stock `f_bulk` element `buf/cap` pointers in RAM; shape-checked,
range-checked, magic-gated, idle-only, revert-revalidated. A wrong shape must stop (report
`delta=0` or unexpected caps) — do not widen. If wedged, full bring-up (~45 s). Widen immediately
before bench and revert immediately after; do not leave widened across bring-up. 32 KiB needs
buffers outside `.bss` (SHARERAM `0x73340000` or linker change) and would collide with the
D-cache/quiet-ring window, so keep 8/16 KiB first. Receive-only; daemon stopped; check `/data`
free before captures.

**What closes it.** N3 `pool` report matches stock shape; widen 8/16 KiB produces the predicted
curve (or falsifies: still ~31 MB/s means pool is not the cap); stream byte-identical; revert
restores baseline. This separates N3 live route vs bare pipe, and decides whether to pursue
32 KiB out-of-`.bss` or bypass CherryUSB class.

---

### 2.3 Dump-engine cfg sweep (32 points; tooling not merged)

**Current state.** **STATIC.** `findings/sdr/dump-engine-cfg.md` establishes:
- Stock L1C2 overlay programs only `0x00103100` (post-filter, dst `0x731d8000`, len `0x1e8000`)
  and `0x00130001` (raw ADC, dst `0x731ffc00`, len `0x171400`); hook hybrid `0x00123100` is not
  stock (`dump-engine-cfg.md:61-77`).
- No stride/divider/start-offset/sample-count register; output rate is set by `bw`
  (`l1c_bllk` table 7.68/15.36/30.72/61.44 MSPS for bw 3/4/5/6); only bit0, bit8, bits14:12,
  bits17:16, bit20 vary; 14:12 cannot be a fixed decimation ratio because post/raw ratio changes
  with `bw` (`dump-engine-cfg.md:121-163`).
- Expected frame-rate gain from the sweep itself: **0 %**; it is a capability probe for a
  decimation/output-rate field that would cut bytes the M7 touches (`dump-engine-cfg.md:151-163`).
- 32 points = `14:12` in 0..7 × `17:16` in 0..3; run low-risk candidates 0–7 first, one candidate
  per command, `ping` + engine register snapshot after each; record `+0x0c/+0x10/+0x14/+0x18/
  +0x48/+0x4c` before touching (`dump-engine-cfg.md:169-237`).
- Discriminator checks: byte rate (`122.88 B/ms` at bw=4 1-ant; `245.76` at bw=5), RMS not zero,
  PAL decode line rate, and spectrum (`sdr/iq_inspect.py`) — PAL chroma carrier must stay at
  4.43 MHz; a shift to 2.2 MHz is real decimation; aliased decimation passes RMS/byte-rate but
  fails spectrum (`dump-engine-cfg.md:206-228`).

**Tooling gap.** In this worktree, `s2_ap_hook.c` has `CMD_IQ_CAPTURE` (cfg in `a0`) and
`s2_usb3_ctl iq <out> <len> <cfg> <ant> <sfc>` can pass an arbitrary cfg (`s2_usb3_ctl.c:780-796`;
`run_iq_capture` uses cfg at `s2_ap_hook.c:1465-1510`). `ping` returns `dump_cfg`/`dump_dst`; `r32`
reads engine words. There is **no** `dumpregs`, no daemon `dump-cfg`, and **no cfg sanity guard**
in current `CMD_IQ_CAPTURE` — so a manual sweep must restrict values by hand.

Unmerged branch `feat/dump-engine` @ `a362253` adds `CMD_DUMP_CFG` (id 19), `CMD_DUMP_REGS`
(id 21), daemon `dump-cfg`, and `s2_usb3_ctl dumpregs`. Two **STATIC defects** block a naive
merge: (a) its whitelist constant `~0x00133F01u` allows bits 9–11 and excludes bit 14 instead
of allowing `bit0|bit8|14:12|17:16|bit20` (`0x00137101`); `rx-timing.md:197-206` notes this;
(b) id `19` collides with current `CMD_USB_POOL` (id 19) and must be renumbered (e.g. 22).
`dump-engine-cfg.md:202-204` claiming the hook refuses candidates 8+ is true only for that
unmerged, mis-masked command, not current `iq`.

**Exact tools/measurements needed.** Either (host-only) fix/renumber the unmerged tooling and
add host tests, or use `s2_usb3_ctl iq`/`r32` with the 32-value whitelist and explicit register
readback. Bench: PAL VTX on, daemon stopped, hook staged; baseline `iq 8 ms` + dump of registers;
one candidate per command; check ping/registers; on `ping` fail, frozen `+0x5c`, `len=0`, or cfg
readback mismatch stop and re-bring-up (`s2_ap_bringup.py` ~45 s); never leave candidate across
mode change.

**Safety/constraints.** Writing engine cfg can wedge RXDFE (bw=3 precedent); never write bits
outside the known fields; use only candidate table values; receive-only. `CMD_RESTORE_DIGITAL`
plus `restore` or re-bring-up recovers. No speculative register sweep without whitelist.

**What closes it.** A recorded table of all 32 (or corrected allowed) points with cfg, latched
cfg, bytes/ms, RMS, decode + spectrum result, and engine register state; either every point is
ruled out (no rate/decimation field; expected), or a coherent decimated stream is found and
characterized (`dump-engine-cfg.md:206-228`).

---

### 2.4 Field-aligned capture

**Current state.** **STATIC + host REPLAY; not live.** Implemented default-OFF in the AP hook:
`CMD_IQ_CAPTURE_ALIGN` (20) captures one linear 16 ms snapshot, walks it oldest-first and runs
`fm_sync_window` (integer-only V-sync detector in `sdr/fm_sync_detect.c/.h`, libgcc-free, 1172 B)
then slices `[edge + offset, +win)` without re-arming DMA (`s2_ap_hook.c:1645-1671`;
`field-aligned-capture.md:32-65`). Host tests pass: PAL/NTSC/bw3 detector edge error 0.0–0.1 µs,
worst period error 0–1 sample, chunk invariant; synthetic aligned captures land on PAL row 8 /
NTSC row 11 (we re-ran `test_fm_sync_detect`: ALL PASS). Detector resolution
`stride=4` samples = 0.26 µs; scan cost ~18 ms at 6.4 MSPS / ~61 ms at 4 MSPS on a 16 ms snapshot;
PAL hit probability 80 % at bw=4 16 ms ring vs 20 ms field (`field-aligned-capture.md:37-65`,
`rx-timing.md:175-195`).

**Doc vs code mismatch (important for bench).** `field-aligned-capture.md:102-163` and §6 say
`CMD_IQ_CAPTURE_ALIGN` accepts `flags` bits (bw/tap/invert/word offset) and returns 8 metadata
words (`vsync_at`, `window_at`, …); current code accepts `a0=win, a1=ant_mask in {4,8,12},
a2=signed offset, a3=lane 0/1`, fixes cfg `0x00103100`/bw4, and returns only `odji_rsp` header +
window; `s2_usb3_ctl align` prints only `ALIGN status=`. `rx-timing.md:175-195` correctly says
command 20 returns bytes and status, not edge position/absolute time. `fm_sync_window` hardcodes
15360000 in detector init (`fm_sync_detect.c:133-135`).

**Exact tools/measurements needed.** Bench (daemon stopped, PAL VTX static scene): two plain
`iq` captures a/b; two `align 0` captures c/d (offset 0); two `align 30720` e/f (2 ms offset),
`align <out> <bytes_hex> <offset_samples> [ant] [lane]`; compare first PAL line (983 samples,
7864 B) correlation via numpy script (`field-aligned-capture.md:102-152`); repeat status-1
retries until `st=0` (~20 % miss at bw=4). Negative control: align offset 0 vs 30720 must not
correlate at first line. If residual-vs-field-period check is wanted, either add the metadata
field to hook + CLI or compute the edge offline from captured IQ.

**Safety/constraints.** Diagnostic one-shot only, default off, not called by daemon; uses the
16 ms snapshot path in HARQRAM0 (`0x731d8000`) which the quiet-window positive control showed
stock writes continuously (`m7-dcache.md:478-496`) — note this confounder if alignment looks
unstable. Status 1 = no broad pulse (retry), 2 = empty snapshot, 3 = invalid/outside window.
Receive-only; hook volatile.

**What closes it.** Live correlation test passes: aligned pairs corr > 0.9 on static scene,
unaligned and 2 ms-offset pairs lower; repeated `vsync_at` residual < ~10 samples (after tool
metadata fix); then decide whether to use it in DVR/capture diagnostics (not streaming).

---

### 2.5 Clip-diversity (154/156 synthetic, no hardware)

**Current state.** **REPLAY only; code merged default OFF.** `sdr/rx_diversity.c/.h` implements
per-256-sample block rail detector (default threshold 2040, `rx_diversity.h:60`), 4× vote
improvement, 2-block hysteresis, silent/both-clip hold, per-lane DC removal, integer/freestanding
and libgcc-free. `sdr/s2_sdr_daemon.c:749-756,1631-1690` wires `set-diversity 0|1` /
`--diversity`; only `host16`/`host16raw` with MIMO/DIV pair (not COMBINE, host8, ap8, raw),
status exposes `diversity`, `div_active`, `div_lane`, `div_switches`, `div_blocks`, `div_clips`
(`clip-diversity.md:63-91`). Host tests pass (`test_rx_diversity.c`, `test_fm_cvbs --diversity`).
Synthetic table: NTSC 10 ms overload 156 affected rows → 0, PSNR 21.69 → 25.08 dB; PAL 10 ms
154 → 0, 22.09 → 24.83 dB; clean 0/0 unchanged (`clip-diversity.md:106-123`; our rerun reproduced
156/154 and values; a GCC 14.2 review rerun once gave 155 vs 156 on one row, `n3-analog-cadence.md:63-65`).
No hardware run; no real rail measurement (`clip-diversity.md:149-176`).

**Exact files/tools/measurements needed.** Bench with VTX + variable attenuator/power step on one
path so only one chain clips: (1) verify rail histogram `|I|/|Q|` via `host16` `mimo` `capture`;
adjust `ODJI_DIV_DEFAULT_CLIP` if rail not ~2047; (2) `set-diversity 0` vs `1`, record status
counters and compare affected rows/PSNR vs reference decode on real overload; (3) measure lane
phase/delay (extend `ant_survey` correlation to lag) and check seam on static chart; (4) noisy
second lane; (5) moving chart + PAL/NTSC on N3 mask `0x0c` and G3 pairs; (6) CPU with
`ODJI_PROFILE=1`; (7) pull one lane/zero mask mid-run, confirm fallback and old path when
disabled (`clip-diversity.md:178-206`; `rx_diversity.c`/`test_fm_cvbs.c --diversity`).

**Safety/constraints.** Receive-only; external VTX/power step, no goggles TX. Selection only, not
combining; synthetic backup is optimistic (1/16 exact copy, same noise/delay), real weak lane may
be noisy; threshold assumes 12-bit rail. Two lanes only; on N3 currently only RXDFE2/3 active.

**What closes it.** Live rail verified, real overload causes `div_switches>0`, PSNR/affected-row
improvement matches synthetic direction, seam artifact evaluated, CPU cost small, fallback and
default-off byte-identical path verified.

---

### 2.6 wm1695 search-hold

**Current state.** **STATIC + LIVE baseline on G3 wm1695; not patched.** `TARGET_G3_WM1695`
exists in hook/build/bringup (`sdr/s2_ap_hook.c:41-90`, `sdr/s2_ap_bringup.py:73-90`), with verified
AP symbols and L1C DTCM map (`sparrow2-g3-1600-variants-and-selinux.md:47-115`). Search-hold words
for `za530_pro` are `0x7302a690: 0xe027e146→0xe11ae11b` and `0x7302f8a8: 0xfe1ff7fb→0xbf004608`
(`search_hold_proto.h:5-18`); `search_hold_apply` and `gain_dc_apply` require exact stock or
patched signatures and return `ODJI_ERR_UNSUPPORTED_LAYOUT (0xe0000005)` on non-matching images
(`s2_ap_hook.c:454-570`; `test_search_hold.c:24-37` rejects wm1695 zero words). On G3 wm1695
those addresses read `0` and gain tables/DC words read `0/unrelated`, so both commands refuse
before writing (`analog-receive-cycle.md:59,149,245`).

Live wm1695 baseline (`38460`, 5806 MHz, 200 Hz trace): strong windows 176–186 ms, rising-edge
intervals 493/528/543 ms, duty 90/300 (30 %), ~525 ms vs za530_pro ~507 ms. Live L1C2 overlay
dumped at `0x73190000`, 256 KiB; analogous search state machine at `0x731a13bc` / Case 2
`0x731a1522`, open at `0x731a15f6` vs close `#0xbb` at `0x731a1580`; not live-patched
(`analog-receive-cycle.md:57-59`).

**Exact files/tools/measurements needed.** Host/static first: from the dumped 256 KiB wm1695 L1C2
overlay, identify the hold words/state variables and analogous clamp word(s), then add a
`wm1695`-specific validated protocol (new constants or profile in `search_hold_proto.h`), host
tests for stock/patched/corrupt/zero states, and a guarded hook path. Bench (G3 wm1695 unit):
`hold on` with wait-active flag, fast trace `gate-scan`/equivalent and `ant 0 g3` / `antsurvey`
to confirm continuous RX across all four chains as done on za530_pro (`analog-receive-cycle.md:153-163`),
then `hold off`/`restore` and verify stock hopping returns.

**Safety/constraints.** Volatile RAM patch of L1C2 code/state word in SHARERAM mapped by R12;
must validate exact stock/patched words before writing; receive-only; clean release restores
stock words; full bring-up (~45 s) recovers. Requires G3 wm1695 hardware, not the N3.

**What closes it.** Guarded wm1695 hold command accepted on live unit, continuous strong RX
(e.g. ~100 % samples vs 30 % baseline), all chains active, clean release returns O4 hopping;
host tests cover refusal paths. Note gain tables/DC on wm1695 need separate mapping if
`CMD_SET_GAIN` is also wanted.

---

### 2.7 Capture stall 106–249 s

**Current state.** **EXTERNAL only; N3/G3 short runs clean.** Reported onset after 106–249 s of
capturing (one run clean 446 s); signature RX-dump DMA write pointer `0x5002005c` drops to 0 and
stays; other registers unchanged, radio answers commands; first change at first capture after an
empty window in the dead phase; recovery full bring-up ~45 s. Tried unsuccessful: re-arm DMA,
re-tune, bandwidth change, `CMD_RESTORE_DIGITAL` from daemon (0 recoveries in 594 s), resending
settings, daemon-only restart (loses hook). Ruled out USB hang, read flooding, extra re-arm flag.
Untried: in-goggles full radio restart when pointer reads 0 (no host round trip); find what feeds
DMA rather than pointer; hook reports DMA-start timeout as error; avoid requesting capture right
after empty dead-phase window (`analog-receive-cycle.md:100-117`).

**Existing instrumentation.** `run_iq_capture` now aborts after 60 ms without first sample /
15 ms without progress and returns actual filled bytes (`s2_ap_hook.c:1465-1565`); daemon
watchdog checks `0x5002005c` every ~16 windows (~0.5 s), requires 3 zero hits, attempts one
`CMD_RESTORE_DIGITAL` + re-tune + `CMD_SET_BW_EX bw=4`, then sets `stall=1`/`stall.flag` if still
zero (`s2_sdr_daemon.c:860-865,1323-1340,3065-3095`); `gate-scan` samples RX power registers and
DMA pointer, `slot-watch` samples L1C DTCM counters (`s2_sdr_daemon.c:1245-1320`); `analog.status`
has `stall`, `stall_checks`, `dma_ptr` (`analog-fm-cvbs-and-ui.md:63-66`). Also note the 16 ms
snapshot path still writes HARQRAM0 at `0x731d8000`, which the quiet-window positive control
showed stock writes continuously (`m7-dcache.md:478-496`) — a corruption confounder, not the
pointer-to-zero signature.

**Exact files/tools/measurements needed.** Bench long soak on N3: daemon or direct capture loop,
`gate-scan 300`, status polling, DMA pointer + RX power + phase, at least 450 s (ideally >600 s),
`df` check for `/data` space, one bring-up budget. Host: analyze logs for onset relative to
dead-phase/empty-window capture, test avoid-empty-dead-phase scheduling and hook error reporting;
bench test in-device restart if feasible. Record unit/build/firmware/temperature; distinguish
endpoint `-71` degradation from pointer=0 stall.

**Safety/constraints.** Receive-only, no state change; watchdog recovery only uses existing
restore/re-tune; full bring-up via approved volatile path; serialize device access; USB drop
recovery via `tools/root/n3_reentry.sh` (`n3-operational-hazards.md` H5).

**What closes it.** Reproduce pointer=0 on N3 in a logged soak with timestamp/phase/status,
identify trigger (e.g. first capture after empty dead-phase window), and either prevent it
(scheduling/hook error) or recover without whole-device bring-up; or falsify/report not observed
on N3 under the tested duration/conditions.

---

### 2.8 Fast-gain to N3

**Current state.** **EXTERNAL/analysis only; no code in `sdr/`.** `fast-gain-in-radio.md` is a
redirect to `analog-receive-cycle.md#radio-gain-measurements` (lines 250-340). Reported design:
write a radio chip's own gain register while search is held; changes appear in samples within two
frames (0.26 ms four antennas, 0.53 ms fewer), no picture loss; 12,600 back-to-back writes ran on
bench without restart, whereas table-path changes cost ~200 µs picture and at 10 MHz four
receivers asserted/restarted after 256, 467, 995, 1598 changes. Addresses recorded:
`RF_BUS(i)=0x52008800+0x800*(i>>1)`, `RF_GAIN_REG(i)=0x2d00 odd / 0x2500 even`,
`L1C_GAIN_WORD(i)=0x7126c028+4*i`, `L1C_GAIN_TABLE=0x7126c0e0` (`analog-receive-cycle.md:252-283`).
Loop rules: peak ≥1536 (or ≥4 components) → 12 dB down; ≥1408 for 2 ms → 2 dB step down; ≤896
for 16 ms then every 2 ms → one step up; ≤224 → two steps up; one gain for all four inputs;
floor clipped components at `FG_HIGH` (`analog-receive-cycle.md:296-311`). Safe only while search
is held and L1C is not talking on the shared serial bus; external amplifier left alone; if a
window cannot be prepared or chip does not answer, stock path takes over within ~0.5 s
(`analog-receive-cycle.md:285-294`).

**N3 gap.** N3 carries the same `za530_pro` radio stack, so register layout is expected to match
while L1C-side addresses move; N3 L1C image has a same-shape register block (`0x52000c10/14`,
`0x52001410/14`, `0x52001c10/14`, `0x52002410/14`, `0x52002c10/14`, spaced `0x800`) but not the
bus base/offsets used here; mapping must be redone per image (`analog-receive-cycle.md:326-335`).
N3 also lacks a working search-hold command today (see §2.6/§2.9).

**Exact files/tools/measurements needed.** Host/static: locate on N3 L1C/L1C2 (plaintext/dump or
live DTCM) the hold/clamp words, the per-input gain mirror words and gain table, and the RF bus
base/offset; write a guarded proto + host tests analogous to `search_hold_proto.h` /
`test_search_hold.c` before any write. Bench: with N3 search held, verify read-back mirror,
single-step gain change appears in captured samples within expected frames, picture continuity,
long stress no L1C assert/restart, fallback/restore works.

**Safety/constraints.** Writes shared radio serial bus registers — only while search held and
L1C idle; wrong address could assert/reset radio; receive-only; volatile hook; full bring-up
recovery. Do not port `za530_pro` addresses to N3 blindly; do not touch external amp.

**What closes it.** N3 mapping proven by read-back and guarded writes; bench shows gain movement
in samples with no picture loss and no radio restart over stress; clean fallback/restore.

---

### 2.9 Two dead RX chains / 2T4R + L1C key blocker

**Current state.** **LIVE observations + STATIC blocker; external report upstream.**
- N3 has four 5.8 GHz linear antennas per DJI FCC datasheet (exhibit 7755384; Ant0/Ant1 external
  omni 2.50 dBi, Ant2/Ant3 internal 4.00 dBi; product 2T4R) (`antenna-paths-and-combos.md:46-59`).
- All four RXDFE blocks answer RFIC id `0xc4680000` and have programmed descriptor rings; only
  `+0xb4` differs `0,0,1,1`; `+0xb8/+0xbc` counters run only for RXDFE2/3. No single-bit enable in
  `0x5204xxxx`/safe `0x5200xxxx` windows; masks `0x01/0x02` produce `len=0`; lead is G3's
  receiver-count code path, not a register (`antenna-paths-and-combos.md:39-59`; lab
  `N3-4ANT.md` §2–3).
- Static confirmation for live N3 `za530_lite` is blocked: `l1c.img` is `IM*H v2 PRAK/TBIE`,
  entropy ~8.00, all five public o-gs keys fail `plain_cksum`; N3 carries a non-public
  generation key (`antenna-paths-and-combos.md:54-55`; `sparrow2-container-encryption.md:34-42`). Note:
  lab archive has plaintext N3 images from earlier live LK dumps (`artifacts/sparrow2-plaintext`,
  older builds; `m7-usb-throughput.md:121-132` warns addresses are version-stable but re-locate
  for the live image), and `dump-engine-cfg.md` uses N3 L1C/L1C2 plaintext; the live 0900
  `za530_lite` L1C2 receiver-count call site is still unmapped.
- Dump format follows chain count: `0x0c` → dual IQ16, `0x0f` → IQ8X4 with dead pair exactly zero
  (`antenna-paths-and-combos.md:39-44`; `n3-bench.md:134-151` found lanes 0/1 zero across 133,120
  records in `rx0f`/p8 windows).
- Pair correlation 0.685 → ideal 2-branch MRC ≈ +0.75 dB is a **HYPOTHESIS** from a single-run
  survey; later single-chain captures showed noise while pair was strong, so per-chain RMS is
  unreliable and the single-chain anomaly is unresolved (lab `N3-4ANT.md` §4–5; `n3-bench.md:146-151`).
  Do not promise large dB gain; value may be diversity/robustness via external antennas.
- Upstream `origin/main` `9874738` adds **EXTERNAL** 2026-12-17 modified N3 receiver report: all
  four RXDFE chain counters advancing, activity on lanes 0/1 in IQ8×4, four lanes selected for
  fusion, 60 fps on VIDEO0, 36 status samples/72 s, zero reported drops; independent verification,
  antenna mapping, and matched picture comparison remain open (not in this worktree;
  `git show 9874738:findings/sdr/third-party-sdr.md` §Four-chain reception and field timing).

**Exact files/tools/measurements needed.** Host/static: obtain/decrypt live N3 `l1c.img`/L1C2
(e.g., LK volatile staging dump per `sdr/sparrow2_lk_dump.py`, or live L1C DTCM read via AP hook —
DTCM only, never L1C ITCM runtime write), locate receiver-count computation/clamp analogous to
G3 `0x7302f8a8` (`bl 0x7302b4ea` clamp `[r4+0xa9]` to 2 when mode==5 && ant_cnt>2,
`analog-receive-cycle.md:53-59`), map antenna↔chain. Re-run single-chain capture experiment
(tune/wait/`iq 0x04`, `iq 0x08`, post + raw cfg) before per-chain claims. Bench: guarded
volatile patch of N3 L1C2 word(s) (validated stock value, restore), confirm all four RXDFE tick,
test IQ8X4 `0x0f` with selective attenuation/shielding per physical antenna, record per-lane
counters/coherence/delay/noise covariance, compare single vs pair vs all four on same samples.

**Safety/constraints.** Receive-only; L1C2 overlay in SHARERAM is writable via R12, L1C ITCM is
not (runtime read/write causes hardfault/watchdog reset, `rxdfe-and-iq-streaming.md:87-90`);
avoid reading `0x52000100` hole (lab `N3-4ANT.md` §8.5 wedged hook with 1 KB read); full bring-up
recovers; no partition/boot writes; validate exact stock word before any patch. Note N3 antenna
numbering vs DMA mask order unproven.

**What closes it.** Live N3 clamp located and neutralized (volatile, guarded), all four chains
tick and show independent response to selective attenuation; four-lane capture verified; matched
1/2/4-lane quality comparison shows real benefit (or not). Until then four-chain is unverified
locally; Raven/external reports remain **EXTERNAL**.

---

### 2.10 Raven N3 port (unported)

**Current state.** **STATIC/EXTERNAL; not locally ported.** In this worktree:
`third-party-sdr.md:8-38` reviews Raven (`raven-analog/raven`, AGPL-3.0-or-later, `f118ed2`):
AP phase `quad_iq16_phase` ~21.9k cycles/1024 samples, NEON CVBS decode `device/rk_cvbs_demod.c`,
CP fusion `s2/rk_cp_fusion.c` 28–36k cycles/1024, `quad8_weights` block envelope + `quad8_iq`
coherent combine with phase state, CP↔AP mailbox job at `0x611ff000` + two 4 KiB slots at
`0x611f0000`, ring `0x732f0000..0x733a3fff` (G3 1600), vendors our MIT `fm_cvbs_demod.h`.
PR #4 adds `docs/N3-PORT.md` + `s2/profiles/n3_0900.json` `status: unported`; `profiles complete`
exits 1, `cfg` refuses. Against live N3 0900 every AP symbol/L1C DTCM address moves
(`omc_init 0xa625→0x28781`, `L1C_DUMP_BASE_PTR 0x71202780→0x71201ddc`, `RXDFE_DUMP_CTRL
0x71203634→0x71202e64`, scan slots `0x71286ab0→0x7125331c`); only RXDFE2/3 tick on `za530_lite`
so QuadFusion four-lane cannot run as is; Raven ring is not quiet on N3 (our
`0x73340000..0x733bffff` is); CP entry/mailbox (`0x6e500`, `0x611ff000`) are G3 facts and
`cp.img` is 96 KiB smaller on N3 (log `2026-12-12-to-15.md:29`).

Upstream `9874738` adds **EXTERNAL** report that a modified N3 receiver trial (Raven
`docs/N3-PORT.md#four-chain-live-verification-2026-12-17`) reports four active chains and CP port
analysis (`docs/CP-PORT-N3.md`), with G3 CP fusion caching/cycle counts; it also updates
ecosystem table to "G3 1600 and N3 0900" with the original N3 gap partly superseded. Not verified
locally; this worktree still lacks the port.

**Exact files/tools/measurements needed.** Host-only port work in a separate (clean-room,
AGPL-boundary-aware) tree: N3 profile symbols/window (use our quiet window), scope two-lane vs
four-lane (depends §2.9), CP entry/mailbox/layout mapping from N3 `cp.img`/CP2, decoder integration
with our MIT demod; define acceptance metrics (per-field IDs, gaps, duplicates, misses, latency,
optical/panel cadence). Bench: run ported receiver on N3 alongside OpenDJI captures; compare with
matched same-capture test.

**Safety/constraints.** AGPL-3.0-or-later source: do not copy code into MIT tree; algorithms and
measurements only clean-room. No external RF hardware routes (R1–R5 rejected,
`third-party-sdr.md:53-65`). Receive-only; no persistent flash; volatile bring-up; avoid unsafe
L1C ITCM/runtime writes.

**What closes it.** N3 profile passes Raven's profile checks (`profiles complete`), a two-lane
and/or four-lane path runs on N3 with known addresses/window/CP, and local matched-capture
measurement verifies per-field behavior and picture vs OpenDJI baseline. External four-chain
claims need local reproduction.

---

### 2.11 Analog receive-cycle leads not tried

**Current state.** **LIVE on G3; N3 unknown; several leads open.** The ~507 ms G3 receive cycle
was measured on G3 1400 (511/519 ms, all 4 chains lockstep, duty ~0.33) and resolved at ~200 Hz on
G3 1600 (`za530_pro` 510/504 ms, duty 35 %; `wm1695` 493/528/543 ms, duty 30 %). Static L1C2 slot
scheduler explains the cadence: `c1=50` × 10.13 ms = 506.5 ms; `10 × 10.13 = 101.3 ms`; switch
table `0x7302a688..92` Case 4/5; `0x7302f8a8` also clamps RX chains to 2 on G3 za530_pro; three
~169 ms phases are RFE/AGC re-acquisition, not a separate timer (`analog-receive-cycle.md:23-74,167-203`).
Search-hold on G3 za530_pro makes 100 % samples strong (35 %→100 %; all 4 chains alive in
single/pair probes) and clean release restores O4 hopping (`analog-receive-cycle.md:153-163`).
The N3 has not been measured for this cycle/gap behavior; `n3-analog-cadence.md:43-44` says check
periodic gaps separately on N3.

**The six leads from `analog-receive-cycle.md:89-98`, current status:**
1. **Cycle edges multiples of 5.634/10.13 ms (offline from logs).** STATIC supports
   50×10.13 ms and 10×10.13 ms; confidence 0.6–0.7 on premise worker runs once per air frame.
   `slot-watch` now reads AP-bus L1C DTCM (`0x7124c3a0`, `0x7120006c`, `0x712070a0`), but no live
   `slot-watch` confirmation is recorded in the repo; offline check of preserved gate-scan logs
   still open. **Host-only.**
2. **Line-addressed frame store keeping last good line per row through dead phase.** Not
   implemented; overlaps decoder gap/row hold (`fm_cvbs_reset_line`, `fm_cvbs_set_gap`,
   `interpolate_missing` 40 rows) and N3-01G (`n3-bench.md:303-331`). Can be prototyped/tested
   offline **REPLAY** with gap suite, then bench with moving chart. **Host + bench.**
3. **Link-context gain lock with RMS feedback at `+0x11` of link block.** Untested (listed in
   `rxdfe-and-iq-streaming.md:14,60-70`; `g_link_ctx 0x71252a18`, `+0x11..+0x18`/`+0x2f..+0x30`
   per-antenna gain/control bytes; stock AGC byte-sweep was invalid). Potentially superseded by
   G3 search-hold/table gain and fast-gain, but N3 mapping still unknown. **Host static + bench
   write.**
4. **Wideband capture during `0xec` with a carrier on: LO moved or input muted?** Not tried;
   needs gate-scan phase timing + raw IQ capture across strong/low/`0xec` + `sdr/iq_inspect.py`
   spectrum/LO check. **Bench (receive-only).**
5. **Compare bring-up image sets with 525 ms cycle.** Partially done on G3 1600: `wm1695` ~525 ms
   vs `za530_pro` ~507 ms; static wm1695 L1C2 overlay/state machine found (`analog-receive-cycle.md:57-59`).
   N3 comparison/cycle measurement still open.
6. **Find 507 ms timer in radio code dump and patch at bring-up; re-run scan.** Static found
   L1C2 scheduler; P1/P2/P3 patch candidates (`0x7302a2c2 cmp #50→#2`, `0x7302a2bc cmp #10→#1`,
   `0x7302a2b2` NOP) listed with risk that saturating `c1` never resets and state machine may never
   return to idle; test one word at LK/bring-up only (`analog-receive-cycle.md:223-235`). POC 1.4
   trial on G3 build 38460 (link PR #78) increased synchronized observations 43/300→290/300 and
   completed fields 1.7/s→4/s but operator reported no visible gain and cycle grew ~343→514 ms;
   **no basis for enabling on N3** (`analog-receive-cycle.md:5-10`). On G3 1600 search-hold
   already addresses dead phase; on N3 not available.

**What closes each.** Lead 1: log/slot-watch proof or refutation of 10.13 ms cadence. Lead 2:
replay/bench row recovery through ≥100 ms dead phase with row age/PSNR. Lead 3: guarded N3
gain write holds level without drop. Lead 4: answer LO shift vs mute. Lead 5: N3 cycle measured
and compared with G3/wm1695. Lead 6: scheduler patch tested safely or retired as no-gain.

---

### 2.12 Third-party SDR comparison

**Current state.** **STATIC/EXTERNAL review; no matched local comparison.** Sources:
- **Raven** (`raven-analog/raven`, AGPL-3.0-or-later, `f118ed2`): G3 1600 full receiver; CP
  fusion, AP phase, NEON CVBS, VIDEO0; N3 port status as §2.10; upstream `9874738` adds external
  N3 four-chain trial and CP/G3 cycle/caching notes (`third-party-sdr.md:8-38`; log
  `2026-12-16-to-18.md:28-29`; `git show 9874738:findings/sdr/third-party-sdr.md`).
- **Tinkerglass**: 4-ant 20 MHz branch (G3 1600 only): one chain per DMA, 4 live receivers metered
  and selected mid-ring, absolute phase/8-bit IQ, D-cache ring, non-integral ring penalty 5 %;
  pool widened 32 KiB claim 94 MB/s; 117 MB/s ring→pool; D-cache partial coverage bug (their R13
  misses last 144 KiB ring + frame buffer, `m7-dcache.md:129-158`); fast-gain PR #125; 20 MHz
  cost/risk; AGPL files must not be copied (`tinkerglass-4ant-20mhz.md`, `tinkerglass-iq-transport.md`).
- **OpenN3Display** (N3): CP discriminator (adjacent-sample averaging/lag-one dot products),
  NV12 FPS count, host false-lock recovery reports; no per-field panel proof
  (`n3-analog-cadence.md:21-46`, `n3-bench.md:74-93`).
- **TamairNV/analog-n3**: one 0900 build 29024 unit, AP sparse complex-correlation phase,
  10.24 MS/s AP path, hybrid gain/dual-single controller, CP DUAL 2+3 at 15.36 MS/s reported;
  code/claims need per-path verification (`n3-bench.md:74-93`, `n3-analog-cadence.md:38-46`).
- **External evidence / surveys**: RAVEN flasher early-alpha N3, djAI untested, TWGlass/ArmasF31
  instrumentation, O3 research, openfpvcast/N3Live/DSP notes; 75-repo search inventory
  (`n3-analog-cadence.md:17-27,111-120`); earlier rejected external RF routes R1–R5
  (`third-party-sdr.md:53-65`).
- **Local synthetic comparisons**: `n3-bench.md:95-122,216-232` (36 matched synthetic trials;
  power selection, quadrant rotation, differential sum, guarded differential, four simulated
  branches known gains; balanced luma PSNR 23.27/23.68/23.94 vs 4-branch oracle 24.36; delayed
  branch quadrant 7.12 vs guarded 22.96; four-way gains +0.38 balanced/+0.63 fade/clip/+1.29
  delayed per earlier table, later `matched2` +0.38/+0.63/+0.63/+0.91/0.00 and chroma trade-off).
  These are synthetic, not executions of external binaries (`n3-bench.md:107-122`).
- **Upstream `9874738` external G3 transport** (Raven USB-TX-POOL 9 Dec, build 38460): 2 KiB
  28.4–30.1, 8 KiB 73.4–74.6, 16 KiB 97.3–97.9, 32 KiB 114.5–117.9 MB/s; 30 s FM_S8 no-TX
  2.43→14.04 MS/s with skips 8.2 % at 32 KiB; separate from OpenDJI measurements.

**Exact files/tools/measurements needed.** Host-only: build a comparison matrix with source,
target/firmware, licence, claim type (LIVE/EXTERNAL/STATIC), overlap with OpenDJI tracks, and
open verification. Replay existing captures under identical conditions (N3-02/N3-03-style
`test_fm_cvbs` options, `iq_inspect.py`, `n3_lanes.py`). Bench-required for new claims: matched
same-unit/same-channel/same-input capture, fixed gain/antenna/shielding, record receiver state,
sample format, per-lane counters/correlation, per-field source ID/gaps/decode/presentation,
unique fields/duplicates/misses, PSNR/chroma, CPU and latency.

**Safety/constraints.** Read external repositories as untrusted data; AGPL/GPL code does not
enter this MIT tree; only clean-room algorithms/measurements. Receive-only; no external RF
hardware routes; record unit/firmware/conditions per claim.

**What closes it.** A maintained comparison table with explicit local-vs-external status and a
reproducible matched-capture protocol that can adjudicate the four-chain/20 MHz/CP-fusion/field
rate claims on one N3 unit.

---

### 2.13 Custom firmware L3 options

**Current state.** **STATIC analysis; no bench.** `custom-sdr-firmware-options.md:14-20`
defines:
- **L1** RAM hook (`s2_ap_hook.c` volatile AP ITCM via LK) — shipping.
- **L2** persistent AP patch (write modified `ap.img` to `ap` partition) — container crypto not
  a blocker (`IM*H` v2 has no asymmetric signature, only checksum+SHA-256; re-encrypt with same
  key and recompute verifies), but needs a full AP image that still brings up DDR/clocks/RFIC/
  USB PHY; feasible, not attempted (`custom-sdr-firmware-options.md:25-39`; `sparrow2-container-encryption.md`).
- **L3** own SDR stack replacing RXDFE/DSP/L1C — blocked because S2 DSP custom execution is
  unproven and L1C owns per-channel RF calibration; out of reach today (`custom-sdr-firmware-options.md:18-20,52-60`).
  `findings/dsp/n3-live-verification.md:109-122` confirms no DSP instruction was executed by us and
  the internal DSP is not reachable for our code; DSP image is verified/disassembled only.
  (Branch-only `7906832` N3 DSP load-path note is not in this worktree.)

L2 would buy: custom USB gadget (bypass stock CherryUSB class), boot-time DFE/dump config,
direct display plane push, firmware field-aligned capture. It would not buy realtime M7 demod
(uncached read ceiling), S2 DSP, or RF calibration (`custom-sdr-firmware-options.md:41-60`).
The recommendation (`custom-sdr-firmware-options.md:95-104`) is partly stale: it calls the
25 MB/s wall a stock sync-bulk ceiling and suggests finding a dump-engine decimation field;
current work shows depth-N + pool widen moves the G3 route to 44–59 live / 91–94 bare
(`m7-usb-throughput.md:761-803`) and `dump-engine-cfg.md` finds no decimation field.

**Exact files/tools/measurements needed.** None bench-ready. Host/static only if the track is
revisited: update decision record with current throughput/pool/dump-cfg evidence; DSP execution
needs a load/run proof on owner-controlled hardware (not established); L2/L3 would require
operator authorization and violate current `AGENTS.md` (no boot/partition/`/system` writes,
receive-only). Any L2 study must stay offline/static until policy change.

**What closes it.** A dated decision document: L3 remains blocked by DSP execution + L1C
calibration and policy; no L2/L3 bench scheduled until those lift. If policy changes, L2 would
be evaluated first as a patched stock AP image, not from-scratch stack.

---

## 3. Overlaps, duplicates and stale statements

**Shared surfaces / dependencies**
- All AP-side tracks touch `sdr/s2_ap_hook.c` and share the 256 KiB `HOOK_RAM`/ITCM budget. Pool
  widen uses ~184 KiB `.bss` ending `0x611ad0c0` (`usbdev-bulk-pool.md:374-385`); 32 KiB widen
  needs buffers outside `.bss`, and the only obvious free SHARERAM is `0x73340000`, which is the
  D-cache/quiet ring window — do not co-locate without redesign. Do not stack pool-widen + D-cache
  + new features in one build until each passes alone.
- `0x7302f8a8` on G3 `za530_pro` is both the search-hold/antenna-clamp word and the 4-receiver
  clamp used by Tinkerglass 20 MHz (`analog-receive-cycle.md:53-59,143`;
  `tinkerglass-4ant-20mhz.md:230-255`). On `wm1695` that address reads 0; the analogous L1C2
  layout is at `0x73190000` (`analog-receive-cycle.md:57-59`). On N3 the equivalent is unmapped
  (L1C key/live map gap).
- N3 four-chain unlock (§2.9), Raven N3 port (§2.10), fast-gain N3 (§2.8), wm1695 hold (§2.6) and
  analog receive-cycle lead 6 (§2.11) all depend on live L1C/L1C2 layout knowledge; solve the
  live N3 L1C map once and reuse.
- Capture stall (§2.7), receive-cycle dead phase (§2.11), field-aligned capture (§2.4) and the
  16 ms snapshot path's HARQRAM0 exposure (`m7-dcache.md:478-496`) all affect field/row continuity
  and can share one long N3 soak (gate-scan + DMA pointer + status + HARQRAM0 probe).
- Dump-engine cfg (§2.3), bw/sample-rate, field-aligned capture and rx-timing all target the same
  engine; `dump-engine-cfg.md` rules out a rate register while `field-aligned-capture` is
  capture-then-slice, not a rate fix. Do not run speculative cfg values; bw=3 streamraw is broken
  (`-108`) and bw=5 is unstable on N3 (`rxdfe-and-iq-streaming.md:98-101`, `m7-usb-throughput.md:853-855`).
- Clip-diversity (§2.5), N3-02 synthetic pair/quad trials (`n3-bench.md:95-122,216-232`) and
  four-chain (§2.9) are all two/four-lane selection/composition at different stages (pre-demod
  hardware rail vs post-demod/simulated). Don't double-count synthetic gains; all need live
  matched captures.
- Third-party comparison (§2.12) overlaps every external-claim item (Raven, Tinkerglass,
  OpenN3Display, TamairNV, external N3 four-chain, external G3 TX buffer); keep one evidence
  ledger.

**Stale or contradictory statements to fix in docs (not edited here)**
- `findings/sdr/README.md:70-72`: says `urb-pool.md` "no hardware yet", `usbdev-bulk-pool.md`
  "no hardware run", `m7-dcache.md` "offline (model + probe, no hardware)". Superseded by N3
  depth run (`urb-pool.md:417-446`), N3 quiet probe (`m7-dcache.md:243-259`), G3 pool-widen
  (`m7-usb-throughput.md:761-877`), though N3 widen/D-cache A/B remain open.
- `findings/sdr/m7-dcache.md`: §4 "nothing here has been run" and §6 "quiet window unverifiable
  offline" contradict §0/§2.3 measured N3 CONFIRMED; §2.4 says G3 1400 and 1600 refuse, while
  `m7_cache.h:201-213` accepts G3_1600 (wm1695) and refuses G3_1400; `analog-intake-chroma-snr.md:716-718`
  says both G3 targets accept.
- `findings/sdr/urb-pool.md:3-7` header "Nothing here is measured on hardware yet" vs §5 live
  N3 2026-12-12 run at lines 417-446.
- `findings/sdr/usbdev-bulk-pool.md:3-5` header "No hardware run yet" vs `m7-usb-throughput.md`
  §13 G3 widen measurement (and upstream `9874738` external G3 report); N3 widen still unmeasured.
- `findings/sdr/field-aligned-capture.md:154-163` claims flags bits + 8 metadata words; current
  hook accepts lane arg/ant 4/8/12 and returns only header + window (`s2_ap_hook.c:1645-1671`,
  `s2_usb3_ctl.c:803-819`). `rx-timing.md:175-195` matches actual behavior.
- `findings/sdr/dump-engine-cfg.md:202-204` claims hook refuses candidates outside known fields;
  current `CMD_IQ_CAPTURE` has no guard, and unmerged `feat/dump-engine` `dump_cfg_is_sane` mask
  `0x00133F01` is wrong (allows bits 9–11, excludes bit 14; intended `0x00137101`), and its
  `CMD_DUMP_CFG=19` collides with `CMD_USB_POOL=19` (`rx-timing.md:197-206`).
- `findings/sdr/custom-sdr-firmware-options.md:47,95-104` calls 25 MB/s the ceiling and recommends
  finding dump-engine decimation first; both superseded by pool/depth results and
  `dump-engine-cfg.md`.
- `findings/sdr/analog-receive-cycle.md:12` status says capture stall external/un-reproduced (still
  accurate), but `poc-backlog.md:17-21` still states "transmit experiments are in scope" — current
  `AGENTS.md` §1 and this worktree are receive-only; TX items (2.1, 2.3, 2.4 with own TX) are not
  in the receive-only bench queue.
- `findings/sdr/fast-gain-in-radio.md` is a redirect to `analog-receive-cycle.md#radio-gain-measurements`
  and has no `sdr/` code; the bench measurements in that section are recorded without a local
  N3/G3 device label and must be treated as reported/external until reproduced.
- `third-party-sdr.md` in this worktree predates upstream `9874738` four-chain N3 external report;
  upstream ecosystem doc already changes Raven target to "G3 1600 and N3 0900". Read `origin/main`
  before treating "unported" as still true externally.
- `poc-backlog.md:5` references N3-01H; that and N3-03…N3-06 material live on unmerged branch
  `test/n3-field-audit` (`d22b3b8`…`3422e56`), not in this worktree. They are relevant context for
  field cadence/fusion work but are not part of the current HEAD state.

---

## 4. Host build/test checks run for this memo

All work done in `/tmp/opencode/t14`; `git status` showed only the pre-existing untracked
`n3-explore-*.md` files and this new memo. No device commands were run; full `sdr/build.sh` and
`test_n3_ap8.sh` QEMU suite were not run.

**Passed host tests (GCC):**
- `analog_routes` (`ALL PASS`, 23 modes/6 G3 pairs)
- `rx_diversity` (`ALL PASS`, 40 checks)
- `usb_bulk` (`98 checks, 0 failure(s)`)
- `video_state` (`ALL PASS`)
- `search_hold` (`ALL PASS`)
- `fm_s8_ap` (`ALL PASS`)
- `m7_cache` model (`ALL PASS`, T1–T10 model only)
- `fm_sync_detect` (`ALL PASS`, PAL/NTSC/bw3, alignment, wrap arithmetic)
- `fast_math` (`PASS`; fast_atan2f max err 0.00021 rad)
- `iq_wrap` (`ALL PASS`; 3.46× two-segment speedup host)
- `canvas_shm_race` (`500 snaps, 0 torn, ALL PASS`)
- `quiet_window_probe.py --selftest` (`ALL PASS`, verdict logic only)
- `test_fm_cvbs` default + `--transients` + `--diversity` + `--n3-pairs` + `--n3-quad` +
  `--n3-sync` + `--timing` all pass. `--diversity` reproduced NTSC 156→0 / PAL 154→0 affected
  rows (selected clips 209/256, 2 switches; PSNR 25.08/24.83 dB). `--n3-sync` recovered 65.41 dB
  NTSC / 68.00 dB PAL worst.
- `python3 sdr/test_n3_lanes.py` (3 tests OK), `test_n3_replay_summary.py` (3 tests OK; ran from
  source paths in `/tmp`).

**Cross-builds (no repo writes):** `s2_usb3_ctl` (43,712 B) and `s2_sdr_daemon` (273,400 B)
freestanding aarch64 with clang/lld; N3 hook default `s2_ap_hook` binary 9,149 B, entry
`0x00051000`; `ODJI_M7_DCACHE=1` variant 10,008 B; `ODJI_USB_POOL_WIDEN=1` variant 9,649 B with
`__bss 0x61180000..0x611ad0c0` (184,512 B, matches `usbdev-bulk-pool.md:383`).

---

## 5. Prioritized bench queue (receive-only, operator-approved)

### P0 — session hygiene and hard constraints (apply to every item)
- Receive-only: external VTX as signal source only; never lift `TXDFE` guard, never write
  `0x52080000..0x5209ffff` or CP/TX release regs (`s2_ap_hook.c:358-374`). No TX, DUSS/TA,
  reboot, partition/boot/`/system` writes. Do not run TX backlog items 2.1/2.3/2.4 with own TX.
- One device session at a time (H13); record unit, firmware/build, serial, date, method,
  temperature provenance (`42 °C` fallback is not a measurement, upstream `9874738`).
- Bring-up is volatile only (`s2_ap_bringup.py` or `odji_analog_start.sh`); budget one full
  bring-up (~45 s) per risky run; recovery via power cycle/`setprop dji.sdrs_agent_service 1`;
  USB/adb drop recovery `tools/root/n3_reentry.sh` (H5 in `n3-operational-hazards.md`).
- Safety: do not read `0x52000100` hole (`N3-4ANT.md` §8.5); do not read/write L1C ITCM
  `0x710xxxxx` from AP hook runtime (`rxdfe-and-iq-streaming.md:87-90`); no out-of-band NF;
  use bw=4 only on N3 (bw=5 unstable, bw=3 streamraw broken).
- Use `s2_usb3_ctl … async` with `DISCARDURB` teardown, not old `s2_usb_bench` (wedged endpoint
  artifact, `m7-usb-throughput.md:666-680`); check `/data` free and clean staging before sweeps
  (`rc=-6` silent truncation, `m7-usb-throughput.md:839-844`); stop/owner of iface 10 documented.
- Verify hook `ping`/`dump_dst` before each test; restore/revert after each; never leave
  widened pool or cache command active across bring-up.

### Ordered bench queue

1. **N3 USB pool report + widen (lowest risk, quickest closure).** Default hook `pool` report
   first; if shape matches, pool-widen build, `pool widen 8192`/`16384`, `bench-async` matrix and
   `streamraw async` byte-identity, `pool revert`. Closes §2.2 prediction on N3; expected 8 KiB
   ~67, 16 KiB ~83 MB/s (third-party fit) vs current ~30–32; also measures N3 live route. No VTX
   needed for `bench-async`; VTX optional for `streamraw`.
2. **N3 M7 D-cache stage 2 (highest value on AP8 path, higher risk).** Build `ODJI_M7_DCACHE=1`,
   run refusal gate, interleaved uncached vs `demods8 --dcache` A/B, corruption suite and
   CCR/MPU restoration; only then long run + daemon N3 one-line plumbing + soak. Quiet window
   already N3 CONFIRMED; expected 8–12 MB/s if cache removes read wall but G3 only gave +4–10 %.
   Needs VTX for meaningful `signal_db`/sync-corruption checks.
3. **N3 long soak: capture stall + receive cycle + snapshot exposure.** One ≥450 s (ideally
   600 s) receive-only capture with `gate-scan 300`, DMA pointer/status polling, periodic
   HARQRAM0 vs quiet-window sample check; log onset/phase/empty-window context and test
   avoid-capture-after-empty-dead-phase plus watchdog/error path. Closes/characterizes §2.7;
   gathers first N3 receive-cycle/gap data for §2.11; lower load than packet sweeps.
4. **N3 clip-diversity hardware validation.** External VTX + controlled overload/attenuator on
   one path; rail histogram first (adjust threshold if needed), then `set-diversity 0/1`,
   counters/PSNR/rows, lane delay/seam, weak backup, moving chart/PAL+NTSC, CPU profile, fallback.
   Closes §2.5 from synthetic to live. Share VTX session with #5.
5. **Field-aligned capture live correlation.** Static PAL VTX; 2 plain + 2 offset-0 + 2 offset-2 ms
   `align` captures; first-line correlation and negative control; add metadata/edge reporting
   only if residual check required. Closes §2.4. Same VTX session as #4; daemon stopped.
6. **Dump-engine cfg capability sweep (32 points).** Host first: either fix/renumber unmerged
   tooling (mask `0x00137101`, `CMD_DUMP_CFG` avoid id 19) or drive whitelisted values through
   `iq` + `r32`; bench: record registers, baseline, one candidate per command, ping/register
   readback, byte-rate/RMS/decode/spectrum, stop/re-bring-up on failure. Expected no frame-rate
   gain; closes §2.3 search for a decimation/output-rate field. Do after ready-feature tests
   because engine wedge costs a bring-up.
7. **Two dead RX chains / 2T4R unlock (high value, blocked on static map).** Host/static first:
   obtain live N3 0900 L1C/L1C2 plaintext/DTCM map; locate chain-count clamp analogous to G3;
   map antenna/chain; re-run single-chain capture anomaly with post/raw cfg. Then bench guarded
   volatile L1C2 patch, confirm all four tick, IQ8×4 `0x0f` selective attenuation, single/pair/
   quad matched comparison. Closes §2.9; unblocks Raven/fusion/local four-lane claims. Higher
   risk/effort: schedule only after #1–#6 establish baseline throughput/quality.
8. **N3 fast-gain (after #7/N3 hold).** Host/static mapping of N3 hold/gain words/table/RF bus;
   guarded protocol + host tests; bench only while search held, register readback, step
   response, picture continuity, stress, fallback/restore. Closes §2.8. Not before N3 hold works.
9. **wm1695 search-hold (G3 wm1695 hardware; not N3).** Host static from dumped L1C2 overlay;
   add validated wm1695 constants/tests; G3 bench hold on, 200 Hz/gate-scan and chain probes,
   clean release. Closes §2.6. Separate hardware dependency.
10. **Analog receive-cycle leads (host first, then targeted bench).** Offline: lead 1 log/frame
    multiple check; lead 2 line-addressed frame-store replay; lead 5 N3/G3 comparison. Bench:
    lead 4 wideband capture during `0xec` (LO vs mute); lead 3 link-context gain lock (N3 mapping
    needed); lead 6 scheduler P1–P3 or POC 1.4 only as controlled G3 test, not N3 default (no
    visible gain already reported; risk of permanent re-arm). Closes individual leads.
11. **Raven N3 port + third-party comparison (host-only first, bench after port).** Port N3
    profile/two-lane vs four-lane/CP mapping in clean-room AGPL boundary; build comparison matrix
    and matched-capture protocol; bench verification on N3 (can share matched captures with #4/#5/
    #7). Closes §2.10/§2.12 external claims only when locally reproduced.
12. **Custom firmware L3 (no bench).** Update decision record using current pool/dump-cfg
    evidence; L3 remains blocked by DSP execution + L1C calibration and by `AGENTS.md`; L2 not
    scheduled without explicit operator authorization and policy change. Closes §2.13 as a
    documented no-go/conditional path.

### What not to bench now
- TXDFE carrier bring-up, `pwr.bin` re-point, cross-bench with own TX (`poc-backlog.md` 2.1/2.3/
  2.4): out of scope for receive-only worktree; separate operator-approved branch required.
- bw=5/20 MHz on N3 (known unstable: 3.04 MB/s then `bulk IN -108`/hook unresponsive), bw=3
  `streamraw` (broken `-108`, `rxdfe-and-iq-streaming.md:97-102`), `0x52000100` scans, L1C ITCM
  runtime writes, `sys_power_pin`/GPIO experiments, stop/restart of stock `dji_sys`/`dji_glasses`/
  `dji_sdrs_agent` outside documented bring-up.
- Persistent AP/L2/L3 firmware, partition/boot writes, DUSS/TA/OP-TEE probes: forbidden by
  `AGENTS.md`/task rules; also not needed to answer the open SDR bench questions above.
