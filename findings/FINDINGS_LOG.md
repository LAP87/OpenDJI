# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-16

| Finding | Status | Source |
|---|---|---|
| The N3 0900 image and G3 1600 share vector stubs. The G2 X164 spot check also supports CEVA-X. Custom DSP demodulation remains unverified. | ⚠️ Archived image and offline comparisons | [DSP verification](dsp/n3-live-verification.md) |
| A continuous NTSC fixture produced 59 publications. Declaring unknown DMA gaps on identical bytes reduced this to 56. No duplicated field IDs in 18 emulated ARM runs. | ⚠️ Offline | [N3-01F/G](sdr/n3-bench.md) |
| The earlier N3 RAM replay averaged 59.943 fields/s but missed 212 of 1,799 deadlines. Four simultaneous analog inputs remain unconfirmed. | ⚠️ Device replay and stored windows | [Cadence](sdr/n3-analog-cadence.md), [antenna evidence](sdr/antenna-paths-and-combos.md) |
| The G3 scheduling experiment improved several counters without a visible picture gain. | ⚠️ External G3 test | [Receive cycle](sdr/analog-receive-cycle.md) |
| RC Motion 3 (`2ca3:1021`) speaks plain DUML on IF0 (`0x01`/`0x81`; IF1 has no endpoints) from module `0x06` (`rc3221`) without handshake or root: unprompted heartbeats `00/81`+`00/82` and status `06/1e`; read polls `06/f5` (~35 Hz, three uint16 LE, idle ≈1674/1666/1692) and `06/40` (temperature/charge candidate) answer. [LIVE, 2026-12-16, unlinked] | LIVE | [Motion 3 USB DUML](protocol/motion3-usb-duml.md) |
| Motion 3 physical controls are not yet mapped: a scripted repeat with full thumbstick deflections, dial and buttons produced no wire changes, and one unreproduced session recorded an `f5` channel dip during a left-deflection window. Device tilt does not affect `f5`. Button events may require an aircraft link. [DISPROVEN only for tilt→f5 and unlinked button reporting; otherwise open] | OPEN | [Motion 3 USB DUML](protocol/motion3-usb-duml.md) |

## Earlier observations

- [12–15 December 2026](log/2026-12-12-to-15.md)
- [8–11 December 2026](log/2026-12-08-to-11.md)
- [1–7 December and earlier observations 2026](log/2026-12-01-to-07.md)
