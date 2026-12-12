# HANDOVER — 2026-12-12 (end of session)

Copy this file's path into the new thread: `HANDOVER.md`.

Main is at `5b6ce37`. Everything below is either merged or explicitly marked
local/open. Read the linked findings before acting; they carry the evidence.

---

## 1. What this session shipped (all merged to main)

| PR | What it established |
|---|---|
| #43 | A +30 dB overload that clips one lane damages **31 PAL / 32 NTSC rows in 2 ms** while the H-sync counter does not move. Normalising a clipped vector cannot recover the angle. |
| #44 | Gap-tolerant field phase (312.5/262.5-line sample phase) + V-sync slicing. Offline PAL, 4 ms windows / 57 ms gaps: **38 → 242 rows, 4.77 → 13.32 dB**. |
| #45 | Timing replay: ±8/±100 µs jitter, ±100 ppm skew, row age. **Exactly 60 ms is pathological for PAL** (three fields, same rows). Full coverage can still hide **793 ms old** rows. |
| #46 | Tinkerglass maps: "four antennas" is **selection**, not a sum, and not four chains at once; 20 MHz is **free on the wire** (M7 averages pairs, still 1 byte/sample); **the gap is the D-cache**. |
| #47 | Their I/Q transport: 128 pre-queued URBs, **94 MB/s measured**. Our 25 MB/s was a **depth-1 host round trip** (~1.8 ms per 64 KiB), not a copy ceiling. |
| #48 | Clipping-aware diversity (`sdr/rx_diversity.c`, default off): **31 → 0 damaged rows**, +1–3 dB. |
| #49 | Ordered depth-N bulk-IN pipeline + `bench-async`; 98 host checks incl. out-of-order completions, short URBs, failed URB, fallback. |
| #50 | **N3 measurement**: depth 1 → 11 MB/s, depth 8/16/32 → ~30–32 MB/s, saturating. The old 25 MB/s was host-limited; the new ceiling is **device-side**. |
| #51 | The 2.4 GHz GFSK keeps transmitting in analog mode (SpectrumV6 capture: 2460/2472 MHz, −25 dBm). |
| #52 | **The dump engine has no decimation/window/rate field.** Stock writes only `0x00103100` (post) and `0x00130001` (raw); `0x00123100` is a hook **hybrid**, not stock. A cfg sweep buys **0 %**. |
| #53 | Correction: the goggles' 2.4 GHz is **not** the RC path (a RadioMaster talks to the aircraft directly). |
| #54 | All DUML attempts to stop it are ignored (`0x00/0x36`, `0x09/0x0d`, `0x00/0x8d`); Android has no WiFi/BT at all in analog mode. |
| #55 | RF power pins are reachable: **GPIO 96** (`sys_power_pin`) removes Sparrow2 and needs a bring-up; **GPIO 99** (`fem_power_pin`) is safe; **GPIO 0** (`reset_pin`) is shared. |
| #56 | Correction: the 2.4 GHz emitter is **Pigeon (P1)**, a separate module over USB CDC, not Sparrow2 (S1, the 5.8 GHz SDR). |
| #57 | The exact agent path: `sa_relay_shutdown_pigeon()` sends a DUSS event; `sa_power_off_modem()` drives both power pins; `sa_hold_modem_reset()` drives the shared reset. |
| #58 | **DUSS event id = `(cmd_set << 16) \| cmd_id`.** Shutdown Pigeon = `0x0000000B` (`0x00/0x0B` reboot-device) + `0x00400904` + seq + `2` + `0x0200`. Reset `0x00400907`, profile `0x00400900` with `0x09/0xFB`. |

Also published: two comments on tinkerglass-org/tinkerglass **issue #137** (the
2.4 GHz emission), the second one with the id format and the exact frames.

---

## 2. Open items, in priority order

### 2.1 Pigeon shutdown — one unknown left
`findings/sdr/radio-control-and-telemetry.md` §5.5–§5.6.

- **Known:** the frame (`0x0000000B`, `0x00400904`, seq, `2`, `0x0200`) and that
  `sa_event_wlm_pwr_ctrl_set()` takes a power level 0–6 at payload `+0x18`.
- **Unknown:** what the `0x0049xx` word selects, and whether the relay client
  handle is the agent event table or **Pigeon's CDC channel**.
- **Next:** `duss_shell` exists at `/system/bin/duss_shell`, but it needs a route
  pair that exists in the compiled MB table — `glass_service/gls_sdr` is the
  known-good one. Then `msg_send ... cmd_set=0x00 cmd_id=0x0b data=...`.
  Alternative: capture the agent's own event on the wire while it runs
  `sa_relay_try_open`.
- **Blocked by:** `/proc/<pid>` is SELinux-protected and `dji_sdrs_agent` is not
  visible via `ps`/`pidof` even though `init.svc` says running.

### 2.2 N3 transport is now device-limited at ~32 MB/s
`findings/sdr/urb-pool.md` §5. Host depth is solved (PR #49/#50). The next lever
is **how the AP writes to the endpoint** — CherryUSB pool size, `DEV_WRITE`
chunking, or the class ring — not the host. Compare with
`findings/sdr/tinkerglass-iq-transport.md` (their 94 MB/s).

### 2.3 M7 D-cache port — built, not merged
Local branch **`feat/m7-dcache`**, commit **`71d05d5`**, worktree
`/home/lenny/Projekt/OpenDJI-dc`. `sdr/m7_cache.h` + `sdr/test_m7_cache.c` with
two interlocks (window range, no other cacheable region) and a simulated MPU.

- **N3:** the stock DTCM table names the aperture (`CPIOT 0x73000000+512K`,
  `SHARERAM 0x73100000+1M`, `HARQRAM0 0x73200000+1M`, `HARQRAM1 0x73300000+1M`)
  and two code paths bound stock's pool at `0x73340000`. The only quiet
  512 KiB is **`0x73340000..0x733bffff`** — the cached path moves the ring there.
- **G3:** refuses (`M7C_ERR_RANGE`) — every G3 M7 image is encrypted, so the
  range cannot be verified. **Do not enable on G3 blind.**
- **Bench step 1 needs no cache at all:** prove `0x73340000..0x733bffff` is
  quiet at run time before enabling anything.

### 2.4 Our ring overlaps stock buffers
Our 1.5–1.9 MB ring at `0x731d8000` spans `SHARERAM`, all of `HARQRAM0` and the
bottom of `HARQRAM1`. Stock writes `HARQRAM0` (`0x73200000`). Moving the ring to
`0x73340000` (4 subframes = **2 ms** at bw=4, two lanes) is likely a correctness
fix, not just a cache prerequisite.

### 2.5 Flywheel not wired on device
The demod API exists (`fm_cvbs_set_gap`) but the daemon passes no gap. One
change: before each capture, `gap = (loop_ms - window_ms) * 15.36e6 / 1000`, then
compare `cvbs` duty and canvas PSNR against today's reset behaviour.

### 2.6 507 ms L1C2 scheduler — unverified
`slot-watch` runs (301 samples) but **reads zeros** on this unit (N3 build
`29024`, modem `za530_lite`); only the mode byte reads (`0x10`). The documented
addresses are build-specific. A 2.4 GHz GFSK control-link schedule is a
*plausible* owner but nothing ties them yet.

### 2.7 Digital video track (ArtLynk)
`references/digital-video/` (local, gitignored). ArtLynk is **publicly
reverse-engineered**: `mh1412/Artosyn-Reverse-Engineering` has a validated
offline SDR decoder (two decoded 1920×1080 HEVC pictures), `henkwiedig/FreeArtLynk`
and `ar8030-transport`. Gated on **22.4 MS/s complex = 45–90 MB/s**, i.e. the
transport work above. HDZero is deprioritised (FPVDroid already implements it).

### 2.8 2.4 GHz confirmation needs a receiver
No local SDR covers 2.4 GHz. Designed test: toggle **GPIO 99** every few seconds
while an external analyser watches 2460/2472 MHz. If they blink, it is the SDR
front end; if not, a clock/LO or another device. `GPIO 96` must not be used for
this — it costs a bring-up per cycle.

---

## 3. Device facts worth not rediscovering

- **N3 needs a variant:** `ODJI_STAGE_DIR=/data/local/tmp/odji-stage
  ODJI_MODEM_VARIANT=za530_lite python3 sdr/s2_ap_bringup.py --variant za530_lite`.
  The default profile expects `za530_pro` (`ap.img` 298688) and the unit has
  `za530_lite` (330848).
- **Killing the daemon strands the AP** ("Sparrow2 AP hook ping failed"); plan a
  bring-up after any hard kill. `CLAIMINTERFACE(10)` means the daemon still owns
  the interface — kill it first.
- **Bring-up is volatile** (~40 s, power cycle restores stock).
- **`/tmp` is a full 8 GB tmpfs.** Use `/home` for worktrees; `sdr/build.sh`
  writes to `sdr/.build` (`ODJI_BUILD_TMP` to override).
- Worktrees from this session: `OpenDJI-n3`, `-div`, `-urb`, `-dump`, `-timing`,
  `-cfg`, `-rfp`, `-pig`, `-pid`, `-tg4`, `-tgiq` (all under
  `/home/lenny/Projekt/`).
- Tinkerglass is cloned at `/home/lenny/Projekt/Tinkerglass` with `refs/pr/*` and
  `refs/remotes/fork-MacieGx/*`; 44 third-party repos live in
  `references/repos/` (gitignored), indexed in `references/repos/INDEX.md`.

## 4. Numbers to keep straight

| Item | Value |
|---|---|
| AP→host, depth 1 | 11 MB/s (8 KiB) / 8.9 (64 KiB) |
| AP→host, depth 8–32 | ~30–32 MB/s (device-limited) |
| Tinkerglass, widened pool | 94 MB/s measured |
| M7 packer, uncached | 2.8–4.9 MB/s |
| M7 packer, their cached | 15.36 MSPS |
| Raw DFE at bw=4, 2 chains | 245 MB/s |
| ArtLynk real-time need | 45–90 MB/s |
| PAL field | 312.5 lines, 20.00 ms |
| PAL rows recovered offline | 38 → 242 of 288 |

## 5. Suggested first move in the new thread

Pick **one**: (a) finish Pigeon (§2.1) — one unknown, high visibility, already
posted publicly; (b) the ring move + D-cache (§2.3/§2.4) — correctness plus the
M7 ceiling; (c) the device-side USB path (§2.2) — the only route to realtime.
Do not start all three.
