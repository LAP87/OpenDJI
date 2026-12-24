# Goggles 3 vs Goggles N3 — RF/GPIO differences and N3 OFDM reception notes

**Date:** 2026-12-23  
**Scope:** synthesis of OpenDJI findings and a static comparison of Goggles 3 (`ZV902`, fw `01.00.1400`) and Goggles N3 (`ZV300`, fw `01.00.0900` / `1000`) configs. This is a research note, not a live measurement of new GPIO effects.

---

## TL;DR

- **The RF power/reset GPIO map is identical on G3 and N3.**
  - `reset_pin` = G0/P0/I0 → GPIO 0
  - `sys_power_pin` = G3/P0/I0 → GPIO 96
  - `fem_power_pin` = G3/P0/I3 → GPIO 99
- **No G3-only FEM/LNA GPIO is documented.** GPIO 99 is the safe front-end power lever (the AP survives); its effect on RX is still unmeasured.
- **The real G3 ↔ N3 RF difference is active RX chains:** G3 clocks all four `RXDFE0..3`; stock N3 clocks only `RXDFE2/3` even though N3 is **2T4R with four 5.8 GHz antennas** in hardware.
- **N3 `RXDFE0/1` are idle by firmware state, not missing hardware:** all four blocks answer with the RFIC ID and have descriptor rings; only `+0xb4` differs (`0,0,1,1`). No single-bit enable was found in `0x5204xxxx` / `0x5200xxxx`.
- **Lead for boosting N3 OFDM reception:** the L1C receiver-count path (same class as G3's clamp at `0x7302f8a8`, patched in the Tinkerglass prototype), not another GPIO. N3 `1000` plaintext L1C is now dumped and is G3-`1400`-lineage with relocated DTCM, so the analogous clamp can be located statically. An external Raven report claims four live chains on N3 `0900`, but OpenDJI has not reproduced it.
- **Caveat on expected gain:** analog 2-chain correlation (`0.685`) implied ideal 2-branch MRC ≈ **+0.75 dB**. Four chains likely buy multipath/diversity robustness more than a dramatic headline SNR increase.

---

## 1. RF/GPIO pin map (G3 vs N3)

From `system/etc/dji.json` (`sdrs_agent_service.configuration`) on G3 `1400` and N3 `0900`:

| Pin | Group/Port/Index | GPIO | Role |
|---|---|---:|---|
| `reset_pin` | G0/P0/I0 | 0 | Shared Sparrow2/Pigeon reset; pulsing enters BootROM / removes `2ca3:1020` |
| `sys_power_pin` | G3/P0/I0 | 96 | Modem/system power rail; low takes the Sparrow2 AP off USB and needs a full bring-up to restore |
| `fem_power_pin` | G3/P0/I3 | 99 | RF front-end (FEM) power control via `sa_rf_power_pin_ctrl`; low leaves the AP alive |

Both units use the same GPIO numbers and `power_level: high`. N3 live read-only census showed `gpio0=out/1`, `gpio96=out/1`, `gpio99=out/1`. A passive N3 kprobe saw **0 writes** to GPIO 0/96/99 during the sampled stock window; the RF effect of toggling GPIO 99 has not been measured.

### Other GPIO/config deltas found

- **GFSK 2.4 GHz agent (`gfsk_agent_cfg.json`):**
  - Both use `reset_pin` GPIO 56, `fem_pin` GPIO 91, `sync_pin` GPIO 83, `dtm_uart_pin` GPIO 93.
  - Difference: `dtm_uart_pin.config` is `1` on N3 `0900` and `0` on G3 `1400`.
- **Wi-Fi/WLM:**
  - G3 `wlm_cfg.json`: `wifi_enable: 1`, `wifi_hw_attach: 1`; G3 rootfs carries `sprdwl_ng` / `uwe5622_bsp_sdio` / `sprdbt_tty`.
  - N3 `0900`: `wifi_enable: 0`, `wifi_hw_attach: 0`; those modules are absent.
  - `dji_wlm` has antenna-control/GPIO parsing code on both, but different revisions:
    - G3 `1400`: `wlm_rm_parse_ante_gpio_list`, `antenna_ctrl`, `gpio_list`, `time_sync`, `antenna_physical_switch_owner`.
    - N3 `0900`: older `ante_control` path (`ANTE_CTRL_CMD_TABLE_SAFE`, `request_hdvt_action_ante_control`, etc.).
  - Neither stock `wlm_cfg.json` in the compared trees contains an `antenna_ctrl` object, so that config path appears dormant.

---

## 2. RX chain / antenna difference

| Chain | Mask | N3 stock | G3 |
|---|---:|---|---|
| `RXDFE0` | `0x01` | idle | active |
| `RXDFE1` | `0x02` | idle | active |
| `RXDFE2` | `0x04` | active | active |
| `RXDFE3` | `0x08` | active | active |

- N3 `RXDFE2/3` tick at `1000 Hz`; `RXDFE0/1` stay idle (`+0xb8 == 0`).
- G3 `RXDFE0..3` all tick at `1000 Hz`; probing `ant=0x03` confirmed `RXDFE0/1` receive live 5.8 GHz.
- N3 FCC antenna datasheet (`ZV300`, exhibit `7755384`) lists `Ant0`–`Ant3` (all 5.8 GHz linear) and the product is **2T4R** — so four antennas exist in hardware.
- On N3, all four RXDFE blocks answer with the RFIC ID `0xc4680000`, all four have programmed descriptor rings (`+0xa4`/`+0xac`), and only `+0xb4` differs (`0,0,1,1`). No single-bit enable was found in `0x5204xxxx` or the safe `0x5200xxxx` windows.
- The G3 precedent is a code path, not a register: the O4 search computes a receiver count (clamped to two at `bw=5`). Tinkerglass replaces the call at `0x7302f8a8` (`0xfe1ff7fb` → `0xbf004608`, i.e. `mov r0, r1; nop`) to keep all four chains. `analog-receive-cycle.md` also identifies this site on G3 `1400`/`1600` as clamping `[r4+0xa9]` to 2 RX chains when `mode == 5 && ant_cnt > 2`.
- **N3 static progress:** N3 `0900` `l1c.img` was `IM*H` with a non-public generation key, but a live LK dump on N3 `1000` produced plaintext AP/L1C; N3 `1000` L1C is built from the G3 `1400` codebase with N3 DTCM relocations (e.g. `L1C_RXDFE_DUMP_CTL=0x71202f9c`, `L1C_RF_CUR_NF=0x7124888c`). This gives a concrete binary to find the N3 receiver-count clamp.
- **External data point:** Raven's N3 `0900` report (17 Dec 2026) says a modified receiver had counters advancing on all four RXDFE chains and lanes 0/1 active in IQ8×4. OpenDJI's archived N3 windows still showed two usable lanes and has not reproduced the four-chain trial; a matched same-unit two/four-lane capture remains open.

---

## 3. OFDM reception implications

If the goal is better N3 reception in OFDM, the GPIO map is probably not the missing lever:

1. **Receiver-chain count / 4-chain enable** — main candidate. N3 firmware keeps `RXDFE0/1` idle; G3 enables all four through the L1C count path. Find the N3 `1000` / `0900` analogue of `0x7302f8a8` and test a fail-closed live patch.
2. **Antenna mapping** — FCC lists four antennas, but enclosure antenna order has not been traced to DMA lanes. Verify per-antenna response with selective shielding/attenuation before assuming which pair is active.
3. **Duty cycle / AGC / gain** — the stock O4 search gates the 5.8 GHz receiver on a ~51 ms ON / ~60 ms OFF cycle (G3 `1400`; `~110 ms` observed), and gain/AGC state lives in L1C tables. N3 `1000` hold/gain/DC support is currently `UNSUPPORTED_LAYOUT`.
4. **Front-end GPIO test** — GPIO 99 (`fem_power_pin`) is the safe pin to test whether an external FEM/LNA is gated, but its RF effect is genuinely unmeasured on N3; do not use GPIO 0/96 for passive experiments (they take the die/AP down).

**Expected value:** four chains on analog gave a measured pair correlation of `0.685`, implying ideal two-branch MRC around **+0.75 dB**. In OFDM, four-chain diversity may help more in multipath/blockage than in raw SNR; measure with a matched two/four-lane capture on the same unit before assuming a large link-budget gain.

---

## 4. Open questions / next steps

- Locate and compare the N3 `1000` L1C receiver-count routine against G3 `1400` `0x7302f8a8`; build a guarded `code_swap` only if the site matches.
- Dump/inspect N3 `0900` L1C2 (live SHARERAM overlay) if the `1000` patch behaves differently.
- Run a matched N3 OFDM two-lane vs four-lane capture (same channel, input, bandwidth) with per-lane activity/correlation and field timing.
- Bench-test GPIO 99 on N3 with an external RF measurement to settle whether it controls a FEM/LNA on the 5.8 GHz path.
- Trace physical antenna port order to RXDFE/lane order (selective shielding with fixed source).

---

## References

- `findings/sdr/antenna-paths-and-combos.md` — hardware model, N3 vs G3 chains, FCC 2T4R note, MRC estimate.
- `findings/sdr/rxdfe-and-iq-streaming.md` — active chains, RXDFE registers, G3 verification, 20 MHz follow-up.
- `findings/sdr/tinkerglass-4ant-20mhz.md` — four-receiver patch, `0x7302f8a8`, receiver count caveats.
- `findings/sdr/analog-receive-cycle.md` — L1C clamp site, duty cycle, gain/AGC.
- `findings/sdr/radio-control-and-telemetry.md` §5.3 — RF power pins reachable from userspace, GPIO 96/99 behavior.
- `findings/sdr/sdrs-agent-surface.md` §1 — `dji.json` pin map and `sa_rf_power_pin_ctrl`.
- `findings/sdr/sparrow2-g3-live-surface-scan.md` — G3 live surface census.
- `findings/sdr/permissive-sdr-host.md` — N3 live GPIO census and passive kprobe observation.
- `findings/sdr/third-party-sdr.md` — external Raven four-chain N3 report and reconciliation caveats.
- `findings/sdr/n3-sdr-baseline.md` §9 — N3 `1000` L1C plaintext dump and G3 `1400` lineage.
- `findings/root-and-security/g3-root-and-comparison.md` — G3 vs N3 hardware/firmware comparison.
