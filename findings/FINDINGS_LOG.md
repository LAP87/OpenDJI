# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2027-01-02

See [2 January 2027](log/2027-01-02.md).

## 2027-01-01

See [1 January 2027](log/2027-01-01.md).

## 2026-12-31

See [31 December 2026](log/2026-12-31.md).

## 2026-12-29

See [29 December 2026](log/2026-12-29.md).

## 2026-12-28

See [28 December 2026](log/2026-12-28.md).

## 2026-12-27

See [27 December 2026](log/2026-12-27.md).

## 2026-12-26

See [26 December 2026](log/2026-12-26.md).

## 2026-12-25

See [25 December 2026](log/2026-12-25.md).

## 2026-12-24

See [24 December 2026](log/2026-12-24.md).

## 2026-12-23

See [23 December 2026](log/2026-12-23.md).

## 2026-12-22

See [22 December 2026](log/2026-12-22.md).

## 2026-12-21

See [21 December 2026](log/2026-12-21.md).

## 2026-12-20

See [20 December 2026](log/2026-12-20.md).

## 2026-12-17

See [17 December 2026](log/2026-12-17.md).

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
