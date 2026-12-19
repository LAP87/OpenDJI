# N3 TX/Emissions Exploration Plan — POC 2.1 Bring-up, 2.4 GHz Coverage, and Emissions Audit

**Track T17 · 2026-12-19 · planning/documentation only.**
Worktree: `research/n3-unexplored @ 08baaed` (Goggles N3 `e3t_zv300`, fw `01.00.0900`,
`za530_lite`). **No TX, no register writes, no device mutations, and no state-changing
tests were executed for this document.** Evidence labels follow
[findings/README.md](../README.md#reading-the-evidence): **LIVE** physical measurement,
**REPLAY** recorded/synthetic input, **STATIC** code/file analysis, **EXTERNAL**
third-party material, **HYPOTHESIS** untested inference.

> **Scope warning (read first).** The hazard register records H12 operator direction
> (2026-12-19): TX allowed, regulatory responsibility rests with the operator; no TX
> has been performed and `geo_country_code` has not been flipped
> ([n3-operational-hazards.md](n3-operational-hazards.md) §1 H12). This worktree's
> [AGENTS.md](../../AGENTS.md) §1 still says **"Keep RF work receive-only."** Therefore
> this document is a plan only. Any hardware TX step belongs to a separately authorized
> session on an operator-approved branch, with the bench and regulatory gates in §6.
> Several offline TX tools exist only on another branch
> (`integration/vibe-2026-12-19`, commit `8e1b4cb`/`1b19a14`); they are **not present**
> on `research/n3-unexplored @ 08baaed` and were not run.

---

## 1. Current status from the repository

### 1.1 TX path map

| Element | Location / value | Evidence | Status / gap |
|---|---|---|---|
| **TXDFE block** | `0x52080000..0x5209ffff` | **STATIC** L1C disassembly; **LIVE** write-refusal on G3 (`0xe0000001`, [g3-root-and-comparison.md](g3-root-and-comparison.md) §2; [log 2026-12-01-to-07.md](../log/2026-12-01-to-07.md)) | Register map only partially decoded; never shown to radiate. |
| **TX descriptor builder (N3 decode)** | `0x71017b90..0x7101821a`, 1,676 B; packs a **0x90-byte** record from a source struct and copies it to caller-supplied destination `r2` via `0x71002dca` | **STATIC** N3 plaintext `l1c_bllk.bin` md5 `2f5b169d…`, 322,636 B, base `0x71000000` | Caller/destination unresolved in L1C BLLK; earlier worktree docs quote G3 `0x71018298` / 13-bit × 4 paths. Destination memory and consumption still unknown. |
| **TX DMA engine** | `0x52081000 + ch*0x3000`; trigger `+0x64`; L1C helper `0x71018290` (literal pool `0x710182a8` = `0x52081000`) | **STATIC** N3 L1C; earlier **LIVE** TXDFE guard only | Only one direct L1C literal to this base. TXDMA channel registers are also written by stock L1C2 (§4.2). |
| **TXDFE IRQ masks / status** | `+0x14/+0x28/+0x3c` written `0x0fffffff` (`0x71017b7c`); `+0x10/+0x24/+0x38` written `0x0fffffff` (`0x7101827c`) or `0` (`0x710185dc`); status `+0x1c` four nibbles (`0x7101856c`) | **STATIC** N3 L1C re-decode | Polarity/function of the two mask sets is inferred from the L1C call sequence; no live TXDFE status/register read recorded in this worktree. |
| **Power tables** | `pwr.bin` → `0x73000000 + k*0x2000`, 15 × 8192 signed `int8`, sentinel `-100` (`0x9c`) | **STATIC** file bytes; `findings/sdr/pwr-tables.md` (on `integration/vibe-2026-12-19`, not in this worktree); N3/archive files | Format and variants known; **loader/consumer semantics unknown** (see §1.4). Values are small integers, not dBm. |
| **FEM/PA enables** | `fem_power_pin` G3/P0/I3 = GPIO 99; `sys_power_pin` G3/P0/I0 = GPIO 96; `reset_pin` GPIO 0 (`etc/dji.json`, `sa_rf_power_pin_ctrl`) | **STATIC** agent binary; **LIVE** pin export/read in [radio-control-and-telemetry.md](../sdr/radio-control-and-telemetry.md) §5.3 | Agent-owned front-end power pins; pin level on/off effect not measured. `sys_power_pin` low removes the AP (`2ca3:1020`); `fem_power_pin` is the safe-ish lever but still state-changing. |
| **CP/TX core release** | `0x50013150..0x5001315f` | **STATIC** `s2_ap_hook.c`; L1C/CP refs | Hook guard refuses writes in both default and `ODJI_TX_ENABLE` builds; stock CP writes it at boot. Releasing under a running CP is documented as die-corrupting risk. |
| **CP TDD / PA timing** | CP protocol core owns TDD framing, airtime and PA-enable timing | **STATIC** [tx-path.md](../sdr/tx-path.md) §3; [sparrow2-firmware-map.md](../sdr/sparrow2-firmware-map.md) §3.2 | An "idle CP" TXDFE write has no defined effect; CP cooperation/state is unresolved. |
| **1403 2.4 GHz module** | Separate GFSK MCU `ZV300_GFSK v48.00.07.47` (`dji_gfsk_agent` `0x0e03`), SPI command counters, DTM strings | **STATIC** firmware RE; **LIVE** DUML identity | DTM/TX never exercised; SPI master and DTM wire command unresolved. |

### 1.2 Current software blocker (this worktree)

- **Default hook build is receive-only by construction.** `is_write_forbidden()` in
  `sdr/s2_ap_hook.c` (s2_ap_hook.c, integration branch) (lines ~367–378) returns error
  `0xe0000001` for any `CMD_W32`/`CMD_W32_BATCH` write in:
  - `TXDFE` window `0x52080000..0x520a0000` (comment: TXDFETOP/TXDFE/TXSRP/TXBRP),
  - CP/TX core release window `0x50013150..0x50013160`.
- **TX-enabled build exists but only lifts the TXDFE guard.** `ODJI_TX_ENABLE=1 ./build.sh`
  builds `s2_ap_hook_tx.bin`, `s2_ap_hook_g3_tx.bin`, `s2_ap_hook_g3_wm1695_tx.bin`
  (`sdr/build.sh` (build.sh, integration branch) lines 76–86); in `#ifdef ODJI_TX_ENABLE` the CP/TX
  release window stays blocked. This build is not shipped/built by default and has **no
  TX command** in the hook.
- **Bring-up script does not select a TX hook.** `sdr/s2_ap_bringup.py` (s2_ap_bringup.py, integration branch)
  profiles hard-code `s2_ap_hook.bin` / `s2_ap_hook_g3.bin` / `s2_ap_hook_g3_wm1695.bin`
  (lines ~39/57/75); there is no profile/env switch for `*_tx.bin`. Loading a TX image
  would require an explicit operator change to the staging flow.
- **Host CLI has raw MMIO write only.** `sdr/s2_usb3_ctl.c` (s2_usb3_ctl.c, integration branch)
  exposes `w32` (line ~760) and the hook implements `CMD_W32_BATCH` (id 8) but the CLI
  usage does not list a `w32batch` command; no descriptor builder or TX sequence exists in
  the host tool or daemon on this branch. Any TX experiment therefore needs new code,
  not just an unblocked hook.
- **Other branch (offline only, not in this worktree):** `integration/vibe-2026-12-19`
  commit `8e1b4cb`/merge `1b19a14` removes `is_write_forbidden()` entirely and adds
  `CMD_TX_BRINGUP` (id 65, `"TXAR"` token, step log, channel-local 0x80-byte window,
  arm/disarm), daemon `--tx-bringup`, `sdr/tx_bringup_bench.sh`, `sdr/pwr_tables.py`, and
  `findings/sdr/pwr-tables.md` (all on `integration/vibe-2026-12-19`, not in this worktree). Its own status text marks every
  bench step **unrun / nothing transmitted**. Note that on that branch the CP/TX release
  window is also writable (documented risk only) and the default descriptor is a single
  unvalidated word inside the channel window.

### 1.3 Power tables (`pwr.bin`) — what is known vs open

- **STATIC (confirmed independently and in `findings/sdr/pwr-tables.md` on `integration/vibe-2026-12-19`):**
  `pwr.bin` is an `SDRH` container, 123,248 B; 15 tables × 8192 signed `int8` at
  `0x73000000 + k*0x2000`; `-100` (`0x9c`) is the dense disabled sentinel; record marker
  `0x014a42` repeats; N3 `0900` has 4 file groups; only tables 0/6/8/10/14 differ between
  variants; table 14 contains values below the sentinel (`-121` etc.), so "larger number
  = more power" is **not** established. The N3 `za530_lite` file in the lab archive
  (`~/Projekt/raven-work/track-a/pwr_n3.bin`, md5 `7f26df5654b963fa43202a4cd6151a1e`)
  matches `pwr.bin` structure; table 0 has 5,131 non-sentinel entries with values 0..57.
- **STATIC:** the only L1C literal to `0x73000000` is in the 8-way switch at
  `0x7102951e` (pool `0x71029718`); no `0x2000`/`0x1e000` immediates; CP is CEVA-X so the
  ARM literal scan does not rule out a CP loader. **Knowledge gap:** who loads/uses the
  bank and what value means which power/antenna/NF slot.
- **STATIC:** AP binary strings show `[pwr_ctrl] ... dtx:%d tx0:%u tx1:%u pwr_level:%u`,
  `eirp_power_tab[%d]`, `cp request change power table, index: %d`, `PA temperature report:
  ch[0..3]` (N3 `ap_bllk.bin` @ offsets `0x1caa7`, `0x4c9c0`, `0x18f9b`, `0x4d794`);
  this is a power-policy surface, not a decoded TX register path.
- **Open:** whether AP can re-point the TX path at the tables without CP cooperation;
  whether `pwr_step` in `CMD_TX_BRINGUP` affects hardware (it is logged metadata only).

### 1.4 FEM/PA and antenna control

- `etc/dji.json` + `dji_sdrs_agent` static map:
  `fem_power_pin` = G3/P0/I3 → GPIO 99 (`sa_rf_power_pin_ctrl`); `sys_power_pin` =
  G3/P0/I0 → GPIO 96; shared `reset_pin` = GPIO 0. Live N3 reads show GPIO 96/99 exported
  and high in the stock state ([radio-control-and-telemetry.md](../sdr/radio-control-and-telemetry.md)
  §5.3; source pin map in §“Radio service observations” §1).
- **STATIC / HYPOTHESIS:** GPIO 99 is front-end **power**, not a TX-only enable; the PA
  enable timing is owned by CP/L1C2/RF-front-end logic. No repo evidence shows a separate
  public TX-enable GPIO.
- Antenna physical path: FCC `ZV300` antenna datasheet (exhibit `7755384`) lists four
  SDR antennas `Ant0..Ant3`, linear, **2.4–2.483 / 5.15–5.25 / 5.725–5.85 GHz**
  specifications, plus a **separate 2.4 GHz GFSK antenna**; N3 is 2T4R
  ([antenna-paths-and-combos.md](../sdr/antenna-paths-and-combos.md) §1; full datasheet
  table in lab archive `~/Projekt/raven-work/track-a/N3-4ANT.md` §1.1, **EXTERNAL**).
  Which physical antenna is soldered to which RXDFE index is not established.

### 1.5 Dummy-load / attenuator and measurement setup — what exists vs missing

- **Repo rule of thumb (engineering practice, not a policy):** lowest power first, dummy
  load / attenuator between a TX and anything shared, no shared-spectrum runs while a
  bench transmission is live ([poc-backlog.md](../sdr/poc-backlog.md) lines 17–21).
  Integration-branch runbook: antennas removed, dummy load or attenuator on the antenna
  port, named reference receiver (`ODJI_TX_REF`), one goggle at a time, no second
  transmitter, thermal/current watch, disarm on exit and power-cycle before next run
  (`git show 8e1b4cb:findings/sdr/tx-path.md` §5).
- **Missing in repo:** exact coaxial/IPEX connector part and removal procedure for N3;
  dummy-load/attenuator rating and attenuation budget (TX power unknown, analyzer max
  input unknown); shielding/coupling instructions; calibrated spectrum-analyzer settings
  and acceptance thresholds; no automated measurement loop in `tx_bringup_bench.sh`
  (it only requires the `ODJI_TX_REF` string; no RF reading/acceptance is in the script);
  no thermal/current instrumentation procedure; no `pwr.bin` table semantic calibration.

---

## 2. Emissions-audit gaps

### 2.1 No measurement proving zero TX during bring-up

- What exists: software refusal response `0xe0000001` verified live on G3 for the default
  guard ([g3-root-and-comparison.md](g3-root-and-comparison.md) §2;
  [log 2026-12-01-to-07.md](../log/2026-12-01-to-07.md) §1) and the hook's default build
  blocking TXDFE writes. This proves only that the hook rejects the command; it does
  **not** measure RF output, and it does not cover stock CP/L1C2 activity, LK/fastboot,
  the 1403 GFSK module, or another nearby emitter.
- **Missing:** any conducted/radiated spectrum measurement during stock boot, LK/fastboot,
  hook install (`s2_ap_bringup.py`), analog receive, and restore; any 5.8 GHz spurious/
  harmonic sweep; any calibrated power measurement; any baseline at 2.4 GHz. All live
  measurements in the repo are receive-side ([tx-path.md](../sdr/tx-path.md) §3 item 4).
- **Static risk reminder:** TXDFE range is not untouched by stock firmware. N3 L1C2
  initialization writes TXDMA/TXDFE-region registers (`0x52081000+ch*0x3000` offsets
  `+0x50..+0x60`, `+0x78`, and queued targets in `0x52081500`/`0x52083900`; see §4.2), so
  the hook guard is not a hardware quiescence proof.

### 2.2 The 2460/2472 MHz experiment never ran

- **EXTERNAL (user-supplied capture, not locally reproduced):** a SpectrumV6 capture
  centred 2440.808 MHz, span 244.8 MHz, while the goggles decoded analog video, showed
  two strong carriers at about **2460 and 2472 MHz, −25 dBm**, plus a broad hump near
  2415–2425 MHz ([radio-control-and-telemetry.md](../sdr/radio-control-and-telemetry.md)
  §5.1). Android WiFi/BT was ruled out live in that state (no `wifi_on`/`bluetooth_on`,
  no WiFi/BT processes, `/sys/class/net` only `lo`/`rndis0`, no SDIO/ieee80211/bluetooth).
- **Attribution is unresolved in the current repo text:**
  - §5.1 says it is the **1403 GFSK control link** (separate MCU over SPI, independent of
    Android/AP takeover), not the RC link.
  - §5.4 says the emitter is **Pigeon, a separate module**; the correction in §5.4 then
    records that no `/dev/ttyACM*`/second CDC device exists on N3 and
    `/vendor/modem_firmware/pigeon/` does not exist (only `sparrow2/`), so the “Pigeon”
    identification is not live-confirmed.
  - §5.2/§5.3/§5.5–§5.9: commands to turn the link off (`00/36`, `09/0d`, `00/8d`,
    `0x0904` reboot route) were ignored or unroutable (`-1007`); WLM `0x51/0x1D` power
    frame is a candidate; `dji_gfsk_agent` reports level 0 continuously in logs while
    calling `gfsk_gpio_pwr_ctrl(...,0)`. §5.9 explicitly says “Not established: whether
    the 2.4 GHz carriers are the SDR/modem at all.”
  - **Decisive RF test is still undone:** power the goggles fully off and re-measure the
    same span; if carriers persist they are not the goggles (likely nearby O4 air unit
    or RC, which would also fit −25 dBm). If they disappear, blink the front-end lever
    (`fem_power_pin` GPIO 99) or correlate 1403 SPI/burst timing with the ~507 ms L1C2
    cycle. No local 2.4 GHz receiver exists in the repo, so this needs external test
    equipment. None of the carrier/GPIO tests were run here.
- **1403 DTM path:** static strings in the archived 1403 image
  `zv300_1403_v48.00.07.47_20260113.pro.fw_1403.bin` (87,512 B) include
  `Enter DTM mode.`, `DTM Fix Freq:%d`, sleep/activate counters; DTM/TX is **never
  exercised** and no wire command/SPI master is mapped. Treat as an unmeasured emitter
  until proven otherwise.

### 2.3 Other emissions/regulatory gaps

- `geo_country_code` (`/data/us.db` runtime 28 vs `/data/us_factory.db` 2) is *believed*
  to be the RF-regulation selector; **no consumer was traced** and it was not flipped
  ([n3-config-survey-2026-12-19.md](n3-config-survey-2026-12-19.md) §3).
- Whether 2.4 GHz harmonics/intermod land in the 5.8 GHz passband, or whether 2.4 GHz
  bursts perturb analog AGC, is unmeasured (§5.1).
- Power limits, duty cycles, PA thermal limits and SAR/EMC/regulatory masks are not
  documented in the repo; operator holds regulatory responsibility under H12.

---

## 3. 2.4 GHz receive coverage — evidence and gaps

| Item | Evidence | Status / implication |
|---|---|---|
| L1C band table row 0 | **STATIC** N3 `l1c_bllk.bin` @ `0x71047e0c`: `{nf_min=1001, nf_max=1200, base=2,400,500 kHz, step=1000 kHz}` → **2400.5–2599.5 MHz**, 1 MHz steps; records are **12 B** not 16 B. Other rows: 5130–5249, 5250–5349, 5470–5724, 5725.5–5874.5, 5875.5–5925.5, 820–930, 1400–1480 MHz. | Synthesizer/frequency-plan row exists in L1C table only; it does not prove RFIC/FEM/filter/antenna path works at 2.4 GHz. |
| Antenna capability | **EXTERNAL** FCC ZV300 antenna datasheet (exhibit 7755384, via lab artifact `N3-4ANT.md`): SDR antennas `Ant0..Ant3` list 2.4–2.483 / 5.15–5.25 / 5.725–5.85 GHz; a separate 2.4 GHz GFSK antenna exists. | Antenna elements may physically pass 2.4 GHz, but SDR PA/LNA/FEM/switch connectivity and calibration are unverified. |
| Hook tuning | **STATIC** `sdr/s2_ap_hook.c` (s2_ap_hook.c, integration branch) `is_valid_n3_5g_nf()` only allows `0x0810..0x0887` and `0x08ec..0x0adf`; `CMD_TUNE_5G` rejects band 1 NF (1001–1200 / `0x03e9..0x04b0`) with `0xe0000002`. | **2.4 GHz tuning is not implemented in the hook.** |
| Capture tool | **STATIC** `sdr/rc_link_capture.py` (rc_link_capture.py, integration branch): `--freq`/`plan` computes NF `1001 + round(f - 2400.5)` (2440 MHz → NF 1041); `run` writes sidecar `"applied": false` and comments that the RXDFE band/NF register is unverified; it captures current tuning only via `odji:iq 50020000 731d8000 ...`; `snapshot` reads `0x5002000c/10/24`, `0x52081050`, `0x5211a010` (note `0x52081050` is actually TXDMA channel 0 + 0x50, mislabeled `RXDFE_CH0_50`). | Arithmetic/analyser work; **no frequency switch**. The guide [`docs/guides/rc-and-motion-usb.md`](../../docs/guides/rc-and-motion-usb.md) lines 67–74 claiming the goggles can receive band 1 at 1 MHz granularity is ahead of the implementation and should be read as a goal, not a verified capability. |
| L1C2/RF front end | **STATIC** N3 L1C2 `l1c_seg1.bin` has no direct literal to the L1C band base; band 1 calibration/RFIC support not mapped. N3 stock analog scan slots are populated only for 5.8 GHz (Band 4 expansion patch in `s2_ap_bringup.py` touches entries 3/4/5). | Whether L1C2 accepts band 1 NF without assert/reset, and whether RFIC FEM is 2.4-capable, is **unverified**. |
| 1403 path | Separate 2.4 GHz GFSK module (`0x0e03`/`dji_gfsk_agent`); WLM advertises `freq_band_2_4G` capability field | Not a general-purpose SDR receive path; GFSK demodulation/SPI access not mapped. |
| Cross-check | `/data/upgrade/device_info.json` names module `zv300_1403_v48.00.07.47…`; N3 vendor tree only has `sparrow2/` | Confirms a 1403 module is present on N3; 2.4 GHz carriers could be unrelated to Sparrow2. |

**Bottom line:** 2.4 GHz receive is currently **table-only / plan-only**; no live 2.4 GHz
RF path, no verified tuning register, and no 2.4 GHz capture exist in the repo.

---

## 4. Static/offline analysis performed in T17 — what it closes now

All analysis below was offline on lab-archive plaintext files (read-only; nothing written
to the device or repo except this document). The N3 plaintext set used:
`~/Projekt/opendji-archive/artifacts/sparrow2-plaintext/l1c_bllk.bin`
(md5 `2f5b169dbbf84897a6404b5408d639ff`, 322,636 B, base `0x71000000`),
`l1c_seg1.bin` (md5 `5e064c895236a2e79f95c2d2af20f20e`, 297,332 B, base `0x73018000`),
`ap_bllk.bin` (md5 `2bf735095bc32df537dc399576adc7be`, 330,212 B), `cp_bllk.bin`
(md5 `29698ed852d46d147feb100166dec962`, 431,892 B); plus lab archive
`~/Projekt/raven-work/l1c_dtcm_512k.bin` (recorded read-only N3 DTCM dump),
`~/Projekt/raven-work/track-a/pwr_n3.bin`, and the archived 1403 firmware image. These
plaintext files are **outside the current repo worktree**; their addresses match the N3
image sizes, not the G3 1400 sizes stated in some older findings.

### 4.1 TXDFE/L1C decode (STATIC — closes address/function unknowns)

- **Corrected N3 L1C function map** (confirmed independently; matches integration-branch
  `8e1b4cb` re-decode):
  - `0x71017b7c`: `ldr r0,=0x52080000; mvn r1,#0xf0000000; str r1,[r0,#0x14/#0x28/#0x3c]; bx lr`
    → sets all-three mask set to `0x0fffffff`.
  - `0x7101827c`: sets `+0x10/+0x24/+0x38` to `0x0fffffff`; `0x710185dc`: clears
    `+0x10/+0x24/+0x38` to 0.
  - `0x7101856c`: reads `TXDFE+0x1c`, extracts four nibbles (paths 0..3) and calls
    `0x71017b7c`.
  - `0x71018290` (literal pool `0x710182a8` = `0x52081000`): computes
    `0x52081000 + ch*0x3000`, issues `isb; dsb`, writes `r1` to `+0x64`.
- **Earlier worktree addresses in `tx-path.md` (tx-path.md, integration branch) and
  `sparrow2-firmware-map.md` (sparrow2-firmware-map.md, integration branch) §5** (`0x71018284`,
  `0x71018984`, `0x71018dd0`, TXDMA ref `0x71018b0c`, builder `0x71018298`) do not match
  this N3 plaintext; they likely belong to a different build/generation. On this branch
  they are stale; fix only in a separate documentation change.
- **Descriptor builder (new detail):** function starts `0x71017b90` (`push {r4,r5,lr};
  sub sp,#0x94`), ends `0x7101821a` (`pop {r4,r5,pc}`), 1,676 B. It reads fields from a
  source struct in `r1` (offsets up to ~`+0x128`), packs 13-bit fields and flags into a
  **0x90-byte stack record** (`sp+0x00..0x8c`), then calls `0x71002dca` with `r0=r4`
  (third argument = destination pointer), `r1=sp`, `r2=0x90` (inference: byte copy of the
  record to caller's destination). No direct `bl` calls to `0x71017b90` were found in
  L1C BLLK and no literal pointer to it was found in the recorded DTCM dump; **caller and
  destination remain the key unresolved TX descriptor gap.**
- **Strings (STATIC):** N3 L1C BLLK contains `[DumpCfg] tx_rx:%d, point:%d, path:%d, …`,
  `[DumpCfg] txdfe desc gen, path:%d, dump_bmp:%d, dp:%d, burst_type:%d, cc:%d, link:%d`,
  `txbrp0_int0`, `txbrp1_int0`, `txdfe_int0` around `0x7104c1d0..0x7104c3a0`. This proves
  L1C has TXDFE interrupt names and a TXDFE descriptor-generation debug path; its caller
  / register semantics are not yet mapped. **Next static target** for descriptor format.

### 4.2 Stock L1C2 already programs TXDMA/TXDFE-region registers (STATIC — new risk/lead)

N3 L1C2 (`l1c_seg1.bin`) function `0x73018bd8` is called from `0x7301d2a0` and `0x73047ae0`.
Its decode shows direct writes for each channel `ch` (arg in `r0`):

- `r1 = 0x52081000 + ch*0x3000` (literal pool `0x73018c94` = `0x52081000`; `0x73018be2`
  `r5 = 3*ch`, `lsl #12`).
- Writes `r1+0x50 = 1`, `r1+0x54 = 0x7120e100 + ch*0x480`, `r1+0x58 = 8`,
  `r1+0x5c = 0x7120f300 + ch*0x180`, `r1+0x60 = 8`, `r1+0x78 = 0x80080080`
  (from literals `0x73018c98..0x73018ca4`: `0x80080080`, `0x2000e100`,
  `0x51200000`, `0x2000f300`).
- Writes `0x50013000+0xd8` and `+0xdc` with `(1 << (ch+1)) + 1` (3, 5, 9, 17 for ch 0..3).
- Calls `0x7305a8ac` with `r0 = 0x52083f00 + ch*0x3000`, `r1 = 0x73191f70`, `r2 = 0x100`
  (channel-tail area at +0x2f00, likely a descriptor template/copy; inference).
- Calls `0x73018b1a` and `0x73018ab8`, which build 0x24-byte records and submit them to
  `0x7305a884`: the records pair pointer `0x73192070`/`0x73192470` with addresses
  **`0x52081500 + ch*0x3000 + …`** and **`0x52083900 + ch*0x3000 + …`** and constants
  `0xc00`/`0x200` (likely queued register writes through `rffe`/register queue; exact
  queue semantics not decoded).

**Facts vs inference:** the direct `str` offsets and constants are STATIC facts; the
meaning of the fields (ring pointers, count, enable, RF config) and the queued records is
HYPOTHESIS pending codec/queue RE. **Consequences for a future TX test:**
1. The stock firmware may already have TXDMA channel registers initialized at boot; read
   them back before any write.
2. Integration-branch `CMD_TX_BRINGUP` permits host writes over the channel's entire
   `+0x00..+0x7f` window, which includes the stock-written `+0x50..+0x60` and `+0x78`
   fields — arbitrary descriptor words can clobber stock TXDMA configuration. Gate/verify
   or narrow the window before any authorized run.
3. L1C2's `0x52081500`/`0x52083900` targets are inside the guard's TXDFE window
   `0x52080000..0x520a0000`, so stock L1C2 can touch the range the hook guard was meant
   to protect.

### 4.3 Other static checks (STATIC)

- **`pwr.bin`** structure, sentinel, variant groups and table anomalies independently
  confirmed; `sdr/pwr_tables.py` / `pwr-tables.md` on `integration/vibe-2026-12-19` are
  the reference tool/record. Consumer/loader remains open (only L1C literal `0x73000000`
  is the 8-way switch `0x7102951e`; CP CEVA-X not settled by ARM scan).
- **Band table** confirmed at `0x71047e0c` (8 × 12-byte records, band 1 row verified).
- **Live DTCM dump** (`l1c_dtcm_512k.bin`, base `0x71200000`) shows candidate TX block
  pointers `0x71200078=0x52090000`, `0x7120007c=0x52091000`, `0x712000b4=0x52092000`,
  `0x712000b8=0x52093000` (4 × `0x1000`-spaced) — **HYPOTHESIS:** likely per-path
  TXDFE/DFE base pointers; not verified live.
- **1403 firmware** archive image contains DTM/sleep/activate strings; no command/SPI
  map; DTM never exercised.

**What static analysis can close now vs cannot:** it can close address/function layout,
descriptor packer/record size, L1C2 TXDMA initialization, pwr table format, band-table
layout and firmware string/feature inventory. It **cannot** prove radiation, output power,
spectral occupancy, CP cooperation, real PA/antenna path, or RF silence during bring-up —
those require the hardware-bench measurements in §6.

---

## 5. Prioritized plan — safe/read-only first, hardware bench later

| Priority | Work (no device writes unless stated) | Exact files / tools / targets | Closes / knowledge gap |
|---|---|---|---|
| **P0 — offline/static, safe now** | 1. Reconcile branch scope: keep this worktree receive-only; plan TX steps for the operator-approved branch (`integration/vibe-2026-12-19` has the offline half). 2. Map descriptor builder caller/destination + full 0x90-byte layout; map `[DumpCfg] txdfe desc gen` code path. 3. Decode L1C2 `0x73018bd8`/`0x73018b1a`/`0x73018ab8` queue records (`0x7305a884`/`0x7305a8ac`) and `0x73191f70`/`0x73192070`/`0x73192470` tables; identify TXDMA reg semantics. 4. Resolve TXDFE register map beyond `+0x10..+0x3c/+0x64`; locate PA/RF gain/enable. 5. Locate pwr loader/index mapping (CP CEVA-X or L1C switch `0x7102951e`). 6. Map band-1 path in L1C2/RFIC (NF calculation/scan-slot acceptance/calibration). 7. Decode 1403 DTM/sleep/SPI command path. 8. Correct stale doc claims later in separate review. | Plaintext N3 files in lab archive: `l1c_bllk.bin`, `l1c_seg1.bin`, `ap_bllk.bin`, `cp_bllk.bin`; `~/Projekt/raven-work/l1c_dtcm_512k.bin`; `~/Projekt/raven-work/track-a/{l1c_n3.img,pwr_n3.bin,rf_nvram_n3.bin,N3-4ANT.md}`; `~/Projekt/opendji-archive/artifacts/fw-1000/zv300_1403_v48.00.07.47_20260113.pro.fw_1403.bin`; tools: capstone 5.x, `sdr/rc_link_capture.py` plan, `sdr/pwr_tables.py` (other branch), `git show 8e1b4cb:...` | Descriptor destination, TXDMA/TXDFE semantics, pwr consumer, band1 feasibility, 1403 off switch; **no hardware risk**. |
| **P1 — read-only device probes (if hook/ADB already up; no writes)** | Record `ping`; read `TXDFE+0x1c`, `TXDMA+0x50..0x78`, scan slots/RFIC status with `s2_usb3_ctl r32` on known-safe aligned addresses; `rc_link_capture.py plan/snapshot/run` (run only captures current tuning and is receive-only; it still configures RX dump engine, so use a stopped/known hook state and probe hygiene); read GPIO 96/99 direction/value; record serial/fw/slot; check no other agent owns device. Avoid decode holes (`0x52000000+0x100`), 1 KB reads across holes, and never write. | `sdr/s2_usb3_ctl.c` (`r32`, `ping`), `sdr/rc_link_capture.py`, `sdr/rc_link_analyze.py`, `sdr/iq_inspect.py`, `tools/root/n3_reentry.sh` (transport recovery), [hazards](../root-and-security/n3-operational-hazards.md) §2–3 | Baseline stock TXDMA/TXDFE status, current tuning, pin state; confirm read risk and hook health. |
| **P2 — hardware bench, emissions audit only (no TX, requires operator + analyzer)** | A. Power-off control; B. stock boot; C. LK/fastboot window; D. default hook bring-up + analog decode; E. restore. At each stage record 2.4 GHz and 5.8 GHz spans with calibrated analyzer/receiver, dummy load/antenna removed where required, raw trace/log; separately resolve 2460/2472 ownership (power-off comparison first; only with explicit authorization try GPIO99 blink/WLM pin path or 1403 sleep). | Operator bench procedure (§6); `findings/sdr/radio-control-and-telemetry.md` §5; `docs/guides/rc-and-motion-usb.md`; `sdr/tx_bringup_bench.sh` gates only if a TX run is later authorized | Closes “zero TX during bring-up” and 2460/2472 emitter ownership; no TX. |
| **P3 — hardware bench TX bring-up (separate authorized branch/worktree only)** | Only after P0–P2 and H12 authorization: use validated descriptor words (never the placeholder); prefer lowest safe `pwr.bin` step only once semantics/side-effects are known; snapshot/restore TXDMA/TXDFE baseline; armed single run with dummy load/attenuator + calibrated receiver/spectrum analyzer; disarm + power cycle; repeat emissions audit. | Other branch: `sdr/s2_ap_hook.c` `CMD_TX_BRINGUP` (id 65), `sdr/s2_sdr_daemon.c` `--tx-bringup`, `sdr/tx_bringup_bench.sh`, `sdr/pwr_tables.py`, `findings/sdr/tx-path.md` §4–5, `findings/sdr/pwr-tables.md`; current branch: `sdr/build.sh` (`ODJI_TX_ENABLE=1`) + manual hook staging (not `s2_ap_bringup.py` profiles) | First proof of radiation/power/spectrum; **blocked** until descriptor + pwr semantics + bench gates. |
| **P4 — 2.4 GHz receive / RC-link investigation (read-only/static first)** | Static band-1 NF/RFIC path work; then only if separately authorized, a minimal tune attempt with recovery plan and receive-only capture at band 1 (NF 1001–1200), verify no L1C assert/watchdog and measure GFSK burst/baud; never flip `geo_country_code` without explicit authorized RF session. | `sdr/rc_link_capture.py`, `sdr/rc_link_analyze.py`, `sdr/s2_ap_hook.c` (`is_valid_n3_5g_nf`/scan slots), L1C/L1C2 plaintext, lab `l1c_n3.img`, `pwr_n3.bin`, `rf_nvram_n3.bin`; `N3-4ANT.md` | 2.4 GHz tuning register + RF path feasibility; no TX. |

---

## 6. Safety/regulatory gates and measurement criteria

### 6.1 Gates (all required before any hardware TX; read-only work only needs G0/G1)

- **G0 — authorization & scope.** Written operator authorization for the session; H12
  acknowledges regulatory responsibility rests with operator; confirm the branch/worktree
  policy allows TX (this worktree's AGENTS.md does not; documentation only here).
  No firmware/partition writes; no CP/TX release (`0x50013150..0x5001315f`) writes; no
  `geo_country_code` flip without separate approval.
- **G1 — device & recovery readiness.** Record unit serial, fw/slot, active hook image
  and md5; confirm not in use by another agent (H13); confirm recovery path: power cycle
  restores stock; `s2_ap_bringup.py` / `sdr/odji_analog_start.sh`; `tools/root/n3_reentry.sh`
  for ADB/transport loss (hazards §3). Ensure no untracked shared edits; one device at a
  time.
- **G2 — physical RF load.** Remove antennas (verify IPEX/U.FL adapter and grounding);
  attach rated **dummy load or dummy load + fixed attenuator chain** sized for worst-case
  TX power and analyzer maximum input, with extra margin; measure continuity/attenuation
  before power-up; keep goggles in shielded/controlled area; **no shared-spectrum runs**;
  no second transmitter. (Repo lacks a connector/attenuator table — operator supplies and
  records it.)
- **G3 — instrumentation preflight.** Calibrated spectrum analyzer or reference receiver
  with known frequency, amplitude accuracy, cable/attenuator loss and noise floor
  recorded; start capture/log **before** enabling/installing anything; verify 2.4 GHz and
  5.8 GHz spans, appropriate RBW/VBW, max-hold and time-domain burst capture; baseline
  with goggles off first.
- **G4 — software path.** For TX only use the separately authorized script (`CMD_TX_BRINGUP`
  token, step log, readback, arm/disarm trap) or an equivalent reviewed path — never raw
  `CMD_W32`/`CMD_W32_BATCH` to TXDFE/CP-release. Snapshot stock TXDFE/TXDMA registers
  first; **do not overwrite L1C2-initialized fields `+0x50..+0x60/+0x78`** with arbitrary
  descriptor words until their semantics are decoded; use validated descriptor words;
  `pwr_step` is metadata only until the power-table loader is proven. Use the lowest
  credible power step; no bare trigger; keep per-write readback log.
- **G5 — stop conditions.** Any `CMD_TX_BRINGUP` nonzero status; `TXDFE+0x1c` baseline
  zero/unexplained nibble change; any unexpected carrier frequency/bandwidth/spur on the
  reference receiver or analyzer; unexpected heat, current spike, `dji_sdrs_agent` restart
  or USB/ADB drop. **Abort, disarm, power the goggles off; do not retry in the same
  session.**
- **G6 — evidence & restore.** Preserve raw analyzer traces/screenshots, step log,
  serial/fw/date/method/limitations; power-cycle and re-run emissions audit; record LIVE
  vs hypothesis; keep any follow-up in an approved worktree and update indexes separately.

### 6.2 Measurement acceptance criteria

1. **Zero-TX emissions audit (default build/analog):** calibrated noise floor + margin
   criterion defined before run (e.g., no measurable carrier above recorded baseline at
   5.8 GHz and 2.4 GHz across power-off, stock boot, LK/fastboot, hook bring-up, analog
   decode); any 2460/2472 MHz carriers compared against power-off control; all existing
   emissions attributed or explicitly left unresolved. Software refusal check
   `0xe0000001` recorded alongside RF measurement but not substituted for it.
2. **TX bring-up (authorized):** measured carrier frequency equals commanded channel
   within analyzer resolution; conducted power at dummy load/attenuator consistent with
   lowest `pwr.bin` step and below regulatory limit with margin; occupied bandwidth and
   spectral mask/spurious levels within expected/legal limits; burst/TDD timing matches
   documented CP/DFE behavior; `TXDFE+0x1c` transitions reproducible; thermal/current
   stable; disarm restores baseline; power-cycle restores stock and emissions baseline.
3. **2.4 GHz read-only / receiver investigation:** `plan` arithmetic matches band table
   (e.g., 2440 MHz → NF 1041); no tuning register write until verified; capture shows
   GFSK burst occupancy/baud with no TX from goggles; if a later authorized tune causes
   L1C assert/watchdog or hook wedge, power-cycle/re-bringup and record negative result.

---

## 7. Evidence index / references

- **Repo, current worktree:** `findings/sdr/tx-path.md` (tx-path.md, integration branch),
  `findings/sdr/poc-backlog.md` (poc-backlog.md, integration branch) §2,
  `findings/sdr/sparrow2-firmware-map.md` (sparrow2-firmware-map.md, integration branch) §4–6,
  `findings/sdr/radio-control-and-telemetry.md` (radio-control-and-telemetry.md, integration branch)
  §5.1–5.9 and “Radio service observations”,
  `findings/sdr/antenna-paths-and-combos.md` (antenna-paths-and-combos.md, integration branch) §1,
  `findings/sdr/rxdfe-and-iq-streaming.md` (rxdfe-and-iq-streaming.md, integration branch) §2,
  `findings/sdr/elrs-tx-research.md` (elrs-tx-research.md, integration branch) §A.1/A.3,
  [`findings/root-and-security/n3-operational-hazards.md`](n3-operational-hazards.md) H12/§2–3,
  [`findings/root-and-security/n3-config-survey-2026-12-19.md`](n3-config-survey-2026-12-19.md) §3,
  [`findings/root-and-security/g3-root-and-comparison.md`](g3-root-and-comparison.md) §2,
  [`findings/log/2026-12-01-to-07.md`](../log/2026-12-01-to-07.md),
  [`docs/guides/rc-and-motion-usb.md`](../../docs/guides/rc-and-motion-usb.md),
  `sdr/s2_ap_hook.c` (s2_ap_hook.c, integration branch), `sdr/build.sh` (build.sh, integration branch),
  `sdr/s2_ap_bringup.py` (s2_ap_bringup.py, integration branch), `sdr/s2_usb3_ctl.c` (s2_usb3_ctl.c, integration branch),
  `sdr/rc_link_capture.py` (rc_link_capture.py, integration branch),
  `sdr/rc_link_analyze.py` (rc_link_analyze.py, integration branch).
- **Other branch (read-only `git show`, not checked out):** `integration/vibe-2026-12-19`
  commit `8e1b4cb` (merged `1b19a14`): `findings/sdr/tx-path.md` §4–5 (CMD_TX_BRINGUP
  id 65 / bench runbook), `findings/sdr/pwr-tables.md`, `sdr/pwr_tables.py`,
  `sdr/tx_bringup_bench.sh`, `sdr/s2_ap_hook.c`, `sdr/s2_sdr_daemon.c`; owner policy
  commit `74f277d` on `research/zv902-decompilation`. Nothing from these was run here.
- **Offline lab artifacts used for static analysis (outside repo; hashes recorded in §4):**
  `~/Projekt/opendji-archive/artifacts/sparrow2-plaintext/l1c_bllk.bin` (N3 0900,
  md5 `2f5b169d…`), `l1c_seg1.bin` (md5 `5e064c89…`), `ap_bllk.bin`, `cp_bllk.bin`;
  `~/Projekt/raven-work/l1c_dtcm_512k.bin`; `~/Projekt/raven-work/track-a/pwr_n3.bin`,
  `N3-4ANT.md` (FCC exhibit `7755384`), `l1c_n3.img`;
  `~/Projekt/opendji-archive/artifacts/fw-1000/zv300_1403_v48.00.07.47_20260113.pro.fw_1403.bin`.
- **Limitations:** this document did not perform live adb queries, register reads, TX,
  or hardware tests; static addresses are for N3 `01.00.0900` plaintext unless noted as
  external/G3; no claim is made that the 1403 or Pigeon module exists/transmits on the
  tested unit beyond the recorded strings/observations.
