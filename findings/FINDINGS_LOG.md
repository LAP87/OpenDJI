# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| The O4 air-unit root vector is validated externally on hardware: session ADB through the stock `dji_blackbox` `19/31` export on `za530` fw `01.00.0400` (build `29696`), recon-gated, with SELinux permissive unavailable and `runcon u:r:dji_services:s0` as the working domain. Boot start and USB mode switch on air-unit hardware remain unvalidated. | ⚠️ External report, validated 2026-12-15 | [O4 air-unit plan](root-and-security/o4-airunit-attack-plan.md) §8 |
| `za530_lite`/`za530_pro` are goggles modem-profile names, not air-unit module names; the air-unit packages are `za530_0802_…`/`za5305_0802_…` and the FCC models `DF3L2904`/`DF3P2904`. | ⚠️ Source review | [O4 air-unit plan](root-and-security/o4-airunit-attack-plan.md) §1 |
| A modified N3 receiver reported four active lanes. Per-field delivery remains unverified locally. | ⚠️ External N3 test | [Receiver comparison](sdr/third-party-sdr.md#four-chain-reception-and-field-timing) |
| The G3 TX buffer trial improved throughput while the FM stream still skipped samples. | ⚠️ External G3 test | [Transport](sdr/usbdev-bulk-pool.md#external-g3-throughput-measurements) |
| Two N3 boot reports limit the December 8 survey's negative conclusion. | ⚠️ External reports, build 29024 | [Evidence review](root-and-security/n3-root-and-persistence.md#3-vendor-so-dt_needed-carrier-survey-2026-12-08) |
| The daemon can report 42 °C without a sensor reading. | ⚠️ Source review | [Telemetry](sdr/radio-control-and-telemetry.md#temperature-and-battery-provenance) |

## 2026-12-16

| Finding | Status | Source |
|---|---|---|
| The N3 0900 image and G3 1600 share vector stubs. The G2 X164 spot check also supports CEVA-X. Custom DSP demodulation remains unverified. | ⚠️ Archived image and offline comparisons | [DSP verification](dsp/n3-live-verification.md) |
| A continuous NTSC fixture produced 59 publications. Declaring unknown DMA gaps on identical bytes reduced this to 56. No duplicated field IDs in 18 emulated ARM runs. | ⚠️ Offline | [N3-01F/G](sdr/n3-bench.md) |
| The earlier N3 RAM replay averaged 59.943 fields/s but missed 212 of 1,799 deadlines. Four simultaneous analog inputs remain unconfirmed. | ⚠️ Device replay and stored windows | [Cadence](sdr/n3-analog-cadence.md), [antenna evidence](sdr/antenna-paths-and-combos.md) |
| The G3 scheduling experiment improved several counters without a visible picture gain. | ⚠️ External G3 test | [Receive cycle](sdr/analog-receive-cycle.md) |

## Earlier observations

- [12–15 December 2026](log/2026-12-12-to-15.md)
- [8–11 December 2026](log/2026-12-08-to-11.md)
- [1–7 December and earlier observations 2026](log/2026-12-01-to-07.md)
