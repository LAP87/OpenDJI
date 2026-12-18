# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| The N3 `0900` boot hook and flat Enforcing layout were verified live: the stock `upgrade_test` saved command ran at ~9 s in `u:r:start_dji_system:s0`, `ctl.loadrc /vendor/raven_boot.rc` was parsed by init, and a `dji.*` property trigger started an init service running stock `dji_glasses` with `LD_PRELOAD` in `dji_services`. `sys_perf`-only cold boot differed between test runs; the `upgrade_test` trigger re-armed the hooks after boot. The `/dev/mem` and write-primitive matrix across N3/G3/O4/G2 was consolidated on 2026-12-17. | ✅ LIVE (N3 `0900`/`29024`) + ⚠️ synthesis | [devmem and writes](root-and-security/devmem-and-writes.md), [17–18 December log](log/2026-12-17-to-18.md) |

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
