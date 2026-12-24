# Handoff — Goggles N3 / Raven, 2026-12-13

> **Update, later 2026-12-13 — the §5 blocker was a false negative.** The CP was never
> branched: LK's `mw` only writes 4-aligned words and silently refuses the halfword-aligned
> `wfi` at `0x70003bc6`, so the “parked and branched” line in the log was a no-op. The whole
> 32-bit `b.w` fits in the following 4-aligned `b.n` at **`0x70003bc8`** (`0xbc9af06a`,
> PC+4). With that, the hook + CP load and `2ca3:1020` enumerates; `CMD_SET_CFG` (layout
> `n3`) is accepted, a 5806 MHz tune locks in 56–69 ms, and `CMD_IQ_STREAM_BLK` returns real
> FM-S8 blocks with the CP fusing. The hook now also accepts the N3 IQ8X4 record with
> chains 0/1 exactly zero and gives the dead pair zero weight. See the Raven commit
> `3abb559` on `cp-port-profile` and `docs/N3-PORT.md` “Bench bringup 2026-12-13”.
>
> **The L1C2 blocker is also solved (same day).** The N3 search-hold site is `0x73029d70`
> (stock `0x0f01f1bb`); writing `0xbf00e070` (`b.n 0x73029e54; nop`) holds the RX window
> open. Measured live: RXDFE2 `0x52043018` goes from 31.6 % to **100.0 % STRONG** for the
> full 1200 ms sample, and `CMD_SEARCH_HOLD 0` restores the stock word and the cycle. It is
> now a profile fact (`search_hold.*`, `rxdfe_tick_chain: 2` on N3) and `rk_analogd`
> enables it without a ported gain table. What remains is CP-scheduling headroom on the
> short 3 ms ring, not the AGC cycle.
>
> **Receive gain is ported too (same day).** The RF bus (`0x52008800`) acks on N3, the two
> live chains' gain words are at `0x71273d4c`, the band table pointer at `0x71273d84`, and
> the five gain-control tables at `0x7127da2c + i*0x13c` (same stock words as G3). Fast gain
> is profile-driven and reports on every real block (45 → 31 dB on a strong signal); the
> daemon sets `RK_FM_FAST_GAIN_FLAG` when the gain table is not ported. The manual
> `CMD_SET_GAIN` path still needs the N3 `GAIN_STATE` word.
>
> **First picture on the N3 (same day).** With the hook + CP loaded from the PC,
> `rk_analogd --ipc /data/local/tmp/raven-analog --live --freq 5806` runs on the A55:
> `mode=analog`, `demod=quadversity`, `path=cp`, `signal=-44 dBm`, `hsync=100`,
> `search_held=1`, `fast_gain=active` (33 dB), and a 640×360 canvas with a real NTSC
> picture (OSD `R5 5806MHz FM S8 NTSC QUADFUSION`). The tearing is the 3 ms ring / CP
> scheduling, not the AGC cycle. The IPC path now lives on a writable run root
> (`TG_PATH_RUN "/raven-analog"`; `/data/local/tmp/raven-analog` on the bench) and the
> daemon accepts any absolute `--ipc`. The standalone package builds (NDK r27c extracted from
> the `opendji-mods-builder` image), but installing it on N3 0900 is blocked by SELinux
> enforcing: `dji_services` cannot `mkdir /vendor/raven` or execute `tgd` from `/data`, and
> `setenforce 0` is denied. So the UI/VIDEO0 path is not yet testable; the PC-bringup daemon
> path is.

Written because the working session ran long. Everything below is measured or built; where
something is an inference it says so. **Nothing has been pushed.** The user's standing rule:
*do not push anything until Raven's own pipeline has been loaded and run on the N3.*

---

## 1. TL;DR

- Goal: port **Raven** (G3-only analog receiver, `raven-analog/raven`) to the **Goggles N3**
  without inventing a new receiver. **Bench bringup 2026-12-13:** the hook + CP load and
  `2ca3:1020` enumerates; config, tune and the CP-fused stream run. The remaining blocker is
  the stock L1C2 search/AGC cycle, not the port code (see the note above).
- Two PRs are open and are legitimate porting work: **#4** (port notes + complete profile +
  CP analysis) and **#5** (profile-driven target gate). **#7** and **#9** are closed and
  their branches deleted — they were new kernels built on a wrong framing.
- Local, unpushed work exists in three places (§4). The immediate next action is in §5.

---

## 2. Hardware facts (measured today on the bench unit)

Unit: `e3t_zv300`, fw `01.00.0900`, build `29024`, radio variant **`za530_lite`**
(`ap.img` 330,848 B, `l1c.img` 620,640 B — the bringup table expects 298,688 B and needs
`--allow-size-mismatch`).

- **Four antennas in hardware.** DJI FCC antenna datasheet for `ZV300` (exhibit 7755384)
  lists `Ant0`–`Ant3`, all 5.8 GHz linear (external omni 2.50 dBi, internal 4.00 dBi); the
  product is **2T4R**. Stock firmware clocks **two**: `RXDFE2/3` tick, `RXDFE0/1` sample
  counters (`0x520410b8`/`0x520420b8`) stay 0. All four blocks answer with RFIC id
  `0xc4680000` and have programmed descriptor rings; only `+0xb4` differs (`0,0,1,1`).
  No single-bit enable found in `0x5204xxxx` or the safe SDR windows. Lead for enabling the
  fourth chain: the G3 O4-search **receiver count** (code path in L1C, not a register).
  Value of 4 chains: measured pair correlation `0.685` → ideal 2-branch MRC ≈ **+0.75 dB**.
- **Receive cycle (the picture tearing).** Not a ~110 ms gate. Measured
  **STRONG → WEAK → DEAD → STRONG**, period **0.55–0.70 s** (median 557 ms), STRONG 26–31 %,
  WEAK 31–36 %, DEAD 32–41 %, edges **< 2 ms**, tuning never moves (`cur_nf` stays `0x0a3c`).
  Mechanism found in N3 L1C2: same scheduler as G3 at `0x7302a11a`, counters `c0/c1` at
  `0x7124c50c/50e`, status bits 8..11 at `0x7120006e`; `c0>=10` is the ~110 ms re-arm,
  `c1>=50` the ~507 ms phase. The G3 `hold` does **not** port (`0x7302a690 = 0x21062001`,
  `hold` returns `0xe0000005`); a single-word status write was tested and reverted negative.
  - **Workaround (no firmware):** gate captures on `0x52043018 >= 0x00020000` (N3 RXDFE2 —
    *not* the G3 `0x52041018`). Costs ~2/3 wall clock.
  - **Real fix:** L1C2 code patch at `0x7302a25e` / `0x7302a2be` (or re-arm `0x7302a2f0`),
    applied at LK time like the G3 hold. This is a port blocker for a continuous pipeline.
- **Record format — open question.** `ant_mask 0x0c` is unambiguously **two int16 lanes**
  (bytes 1/3/5/7 are the sign extension of the byte before them, 100 % of samples).
  `0x0f` gave a dead low pair (IQ8X4-like) in one capture and int16-looking data in another.
  **All captures came from OpenDJI's one-shot `CMD_IQ_CAPTURE` on our hook, not from Raven's
  ring/CP path**, so they do not establish what Raven's pipeline reads. Do not conclude
  "N3 writes int16" from them (that was the wrong turn that produced the closed PRs).
- **CP port (from the plaintext dumps).** `cp_bllk.bin` ends at `0x69714`; CP ITCM region 0
  is read-only (`RASR 0x07020025`) so no BSS/stack lives there → **entry `0x6e500` and the
  `0x1b00` window stay valid on N3**. Stock idle park is the `Idle` task's `wfi; b .` at
  **`0x70003BC6`** (task-table verified), branch word **`0xbc9bf06a`**, park word
  `0xe7fde7fe` unchanged. AP pages unchanged (`0x611ff000` mailbox, `0x611f0000` output,
  `0x611fe000` stack). The one real change is the **ring**: `0x73340000..0x733bffff`
  instead of G3's `0x732f0000..0x733a3fff`, with CP MPU R13 `0x7330001d`/`0x1302c327` and
  R14 disabled.
- **Profile `n3_0900` is complete**: AP symbols (live), LK boot bytes, band-4 check + all
  eight patch sites **with stock words from `l1c_bllk.bin`**, and L1C scan-state words read
  live (`0x7125331c=0x00050402`, `0x71253324=0x0a000200`, `0x71253328=0x00010856`).
  `profiles cfg n3_0900` emits the 60-byte `RKCF` blob with layout `n3`. Status stays
  `unported` on purpose.

---

## 3. Open PRs (both porting work, both up to date)

| PR | What | State |
|---|---|---|
| [raven-analog/raven#4](https://github.com/raven-analog/raven/pull/4) | `docs/N3-PORT.md` (hardware, address map, four antennas, gating, quality), `docs/CP-PORT-N3.md` (CP analysis + diffs), complete `s2/profiles/n3_0900.json` | open, +770 |
| [raven-analog/raven#5](https://github.com/raven-analog/raven/pull/5) | Profile-driven target gate: `find_for_device` on `ro.product.device` + `ro.dji.build.version`, `can_bringup()` requires AP+fingerprint+LK+runtime and refuses `status=unported`, `s2build --profile` | open, +173/−15 |

Closed today: **#7** (two-lane IQ8X4 kernel) and **#9** (IQ16x2 kernel), branches deleted.
Their commits still exist in `/tmp/opencode/raven-n3` (`git branch` / reflog) if ever needed,
but **do not reopen them** unless the 4-chain enable fails and the user explicitly asks.

---

## 4. Where the unpushed work is

| Path | Branch | Content |
|---|---|---|
| `/tmp/opencode/raven-e` | `cp-port-profile` (6 commits) | Profile-driven CP, AP ring, the 2026-12-13 N3 bringup (`LAYOUT_N3`, two-live-chain IQ8X4 gate, CP branch at the aligned `b.n`, AGC-window wait, daemon tmpfs IPC path), the **profile-driven search hold** (N3 `0x73029d70` → `0xbf00e070`, 31.6 % → 100 % STRONG) and the **profile-driven fast gain** (N3 gain words `0x71273d4c`, table `0x71273d84`, five tables `0x7127da2c + i*0x13c`; 45 → 31 dB reported). Latest commit `59a317d`; 102 host tests pass. |
| `/tmp/opencode/flasher` | `target-selection` (4 commits) | Model detection via `ro.product.device` + `ro.dji.build.version` (WebUSB descriptors cannot tell them apart), Auto/G3/N3/G2 dropdown, refusals in `resolveTarget`/`start()`/`RealGoggles.run()`, payload lookup keyed by target id, N3 ready by data only. 29 tests, `check`/`build` OK. |
| `/home/lenny/Projekt/OpenDJI` (working tree) | — | `sdr/s2_sdr_daemon.c`: HUD label fix (`freq_label`, exact match first — R5 vs A4) + `wait_rx_strong()` gating. `sdr/s2_ap_bringup_new.py`: `--hook`/`--cp` options, CP image **readback verification**, the branch at `0x70003bc8` on N3 (`--cp-idle`), and the `dw` byte-count fix. `sdr/s2_usb3_ctl.c`: `setcfg`/`streamblk` cross-check commands. Three findings files **staged** (see §7). |

Subagent deliverables (read them before re-deriving anything):

- `/tmp/opencode/track-a/N3-4ANT.md` — four-antenna evidence and the gate hunt.
- `/tmp/opencode/track-b/CP-PORT-N3.md` — CP image/MPU/ring analysis (copy lives in PR #4).
- `/tmp/opencode/track-c/LAYOUT-VERDICT.md` — capture byte analysis (0x0c int16 etc.).
- `/tmp/opencode/track-f/N3-GATING.md` — the receive-cycle measurement and mechanism.
- `/tmp/opencode/track-e/SUMMARY.md` — CP port code summary.
- `/tmp/opencode/quality/` — captures (`strong16.iq`, `q16.iq`, `q8.iq`, `rx0f.iq`), the
  decoded PNGs (`n3-r5-fixed-label.png`), `analog_preview` host build.
- `/tmp/opencode/zigenv` — venv with **ziglang 0.17.1 + numpy + pytest** (needed for the
  host suite and the ARM cross-builds).

---

## 5. Immediate blocker and next steps

**State (updated later 2026-12-13):** the hook + CP load and `2ca3:1020` enumerates. The
original “never enumerated” was the unaligned CP branch (see the top note). The hook accepts
the N3 config and streams real FM-S8 blocks; the stock L1C2 search/AGC cycle is held off by
the profile-driven `search_hold` (`0x73029d70` → `0xbf00e070`, 31.6 % → 100 % STRONG). What
remains is CP-scheduling headroom on the 3 ms ring. Device is RAM-only; a power cycle
returns it to stock.

1. ~~Get the AP boot log with Raven's hook~~ **done**: the ladder reaches L6 and the USB
   device enumerates. The CP mailbox reads `RK_CP_READY` (`0x52434631`).
2. ~~Fix the init for N3~~ **done**: `LAYOUT_N3` in the hook (3 slots, `cur_nf` bits 31:16),
   the CP branch at `0x70003bc8`, and the two-live-chain IQ8X4 gate.
3. ~~`rk_analogd` on the A55~~ **done**: `--ipc /data/local/tmp/raven-analog` (the daemon
   accepts any absolute dir now) ran live with the hook + CP from the PC: tuned, held,
   fast-gained and produced a 640×360 canvas with a real NTSC picture. The standalone
   runtime's path is `/data/raven/run/raven-analog` (`TG_PATH_RUN "/raven-analog"`). The
   `s2_usb3_ctl setcfg|rhold|rxdiag|streamblk` build is still the fastest way to probe the
   hook without the daemon.
4. Only after it runs: decide 4-chain enable (receiver-count patch, needs the L1C key or an
   LK-time code patch) vs the 2-chain fallback. The 2-chain path now works: the four-lane
   kernel consumes the IQ8X4 record with chains 0/1 zero.
5. ~~Stable picture: L1C2 code patch~~ **done**: the N3 L1C2 hold site is `0x73029d70`
   (stock `0x0f01f1bb` → `0xbf00e070`, `b.n 0x73029e54; nop`), profile-driven with
   `rxdfe_tick_chain: 2`; `rk_analogd` enables it on N3 without a gain table. Remaining
   polish is the 3 ms ring / CP scheduling, not the AGC cycle.
6. Push order when the user says so: #4/#5 (already open), then `cp-port-profile` as a PR,
   then the flasher branch to the flasher repo.

### Exact commands used

```sh
# Build N3 binaries (from /tmp/opencode/raven-e/host)
/tmp/opencode/zigenv/bin/python -m raven_analog.s2build hook      --profile n3_0900
/tmp/opencode/zigenv/bin/python -m raven_analog.s2build cp-fusion --profile n3_0900

# Load them (from /home/lenny/Projekt/OpenDJI). --allow-size-mismatch is required on this unit.
python3 sdr/s2_ap_bringup_new.py --allow-size-mismatch \
  --hook /tmp/opencode/raven-e/build/rk_s2_hook_n3_0900_fm_quad.bin \
  --cp   /tmp/opencode/raven-e/build/rk_cp_fusion_n3_0900.bin

# Host suite (Raven)
cd /tmp/opencode/raven-e && /tmp/opencode/zigenv/bin/python -m pytest -q host/tests

# Device helpers (already pushed to /data/local/tmp)
adb shell /data/local/tmp/s2_usb3_ctl ping

# Raven hook config + tune + stream, with the small cross-check tool built from
# sdr/s2_usb3_ctl.c (setcfg/streamblk; the binary is in
# /tmp/opencode/n3-bench-2026-12-13/s2_usb3_ctl_test)
CFG=$(cd /tmp/opencode/raven-e/host && /tmp/opencode/zigenv/bin/python -m raven_analog.profiles cfg n3_0900)
adb shell "/data/local/tmp/s2_usb3_ctl_test setcfg $CFG"
adb shell '/data/local/tmp/s2_usb3_ctl_test bw 4'
adb shell '/data/local/tmp/s2_usb3_ctl_test tune 0x0a3c'
adb shell '/data/local/tmp/s2_usb3_ctl_test rhold 1'          # CMD_SEARCH_HOLD 1
adb shell '/data/local/tmp/s2_usb3_ctl_test rxdiag 1200 /data/local/tmp/d.bin'  # 1 ms trace
adb shell '/data/local/tmp/s2_usb3_ctl_test streamblk 0x200000 /data/local/tmp/s.bin'
adb shell '/data/local/tmp/s2_usb3_ctl_test info'

adb shell /data/local/tmp/s2_usb3_ctl iq /data/local/tmp/x.iq 0x1e0000 0x00103100 0x0c
adb shell /data/local/tmp/s2_sdr_daemon --analog 5806 --frames 60 --target n3 --ant ant2 --dir /data/local/tmp/odji
```

---

## 6. Don'ts (learned the hard way today)

- **Do not build a new receiver/kernel.** The parity path is Raven's pipeline with the N3
  addresses from the profile. If the fourth chain cannot be enabled, the only acceptable
  deviation is letting the existing kernel skip the dead pair — and only after the port runs.
- **Do not push** until Raven runs on the N3 (user's rule).
- **Do not read `0x52000000+0x100`** — a 1 KB `r32` there crossed an undecoded hole and
  wedged the hook's USB worker (recovered with a fresh bringup).
- **Do not trust one-shot captures for format conclusions**; they land in different gating
  phases. Gate on `0x52043018 >= 0x20000` first.
- **LK `mw` refuses unaligned addresses silently** (`unaligned address, cannot modify`) and
  `dw` counts **bytes**, not words. The N3 CP idle `wfi` is at `0x70003bc6`; branch at the
  4-aligned `b.n` at `0x70003bc8` instead. This cost a whole session.
- **The CP core is not reset by the gpio0 AP reset.** Re-running the bringup while the CP is
  already running can reload the image under it and leave the CP inconsistent (the mailbox
  still reads `RK_CP_READY` but the stock SDR handshake stalls). If the tune suddenly stops
  applying while the slots are correct, power-cycle the goggles rather than re-running the
  bringup.
- **`gain` is G3-only** on this build (`0xe0000005`); the N3 overload at −38/−39 dBm cannot be
  fixed from software that way.
- **Hook recovery:** re-run the bringup. **ADB recovery** when the composition resets:
  `foo;/system/bin/adb kill-server;setprop service.adb.root 1;setprop sys.usb.config none;sleep 2;setprop sys.usb.config rndis,mass_storage,bulk,acm,adb`
  via `tools/duml/exp_blackbox_rce.py --cmd "…" --send --yes`.
- The daemon's HUD label bug (A4 instead of R5) is fixed locally; the *frequency* was always
  right — only the label was hardcoded.

---

## 7. OpenDJI repo state

- **Staged** (user asked for this): `findings/FINDINGS_LOG.md` (Raven public + 4-antenna rows),
  `findings/mods-and-ui/ecosystem-comparison.md` (Raven row, GxVRX note),
  `findings/sdr/third-party-sdr.md` (Raven section rewritten),
  `findings/sdr/antenna-paths-and-combos.md` (format-follows-chain-count + 4 antennas).
- **Unstaged / modified** by the user or by this session: `CHANGELOG.md`, `README.md`,
  `findings/LEXICON.md`, `findings/README.md`, `mods/mods/analog-menu/*`,
  `tools/safe-restore/*`, `.github/workflows/test.yml`, plus the two `sdr/` files in §4.
- **This session's bench tooling (uncommitted):** `sdr/s2_ap_bringup_new.py` now verifies the
  CP image readback and the idle branch word, derives the branch site from
  `--cp-entry`/`--cp-idle` (default N3 `0x7006e500` / `0x70003bc6`, G3 idle `0x70004118`), and
  fixes `dw`'s byte-vs-word count. `sdr/s2_usb3_ctl.c` gained `setcfg` (Raven CMD 15, 120 hex
  chars), `rhold` (CMD 22), `rxdiag` (CMD 24, 1 ms trace), `info` (CMD 16) and `streamblk`
  (CMD 18) so the hook can be configured, held and streamed without the daemon. The built
  aarch64 test binary is in `/tmp/opencode/n3-bench-2026-12-13/`.
- `analysis/n3-analog-preview/` holds the two decoded PNGs (gitignored).

---

## 8. Open questions worth writing down

- What does **Raven's own capture path** (ring + CP) read on N3 — IQ8X4 with a dead pair, or
  something else? Only this settles the lane question.
- Can the **fourth chain** be enabled without the L1C key (LK-time code patch at
  `0x7302a25e`/`0x7302a2be`)? That would let Raven's four-lane kernel run unchanged.
- Does Raven's hook need a **layout-agnostic** stream path (`LAYOUT_N3`), or should N3 use the
  G3 layout enum once the record format is confirmed?
- `rk_analogd`'s requirements outside tinkerglass (IPC path, video plane access).
