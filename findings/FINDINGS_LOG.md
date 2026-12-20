# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-20

- [20 December 2026](log/2026-12-20.md) — SELinux-permissive SD-card OS booted and evaluated; AP proc/debugfs/files/capabilities exposed but no reduction of remaining AP boot-chain, TBIE key/keyrepo, Sparrow2 SWD/JTAG or CEVA-X blockers.

## 2026-12-19

- [19 December 2026](log/2026-12-19.md) — final late keysearch2 scan completed (6,152,634 files; 1,249 raw IM*H hits / 942 valid rows / 697 unique containers; 0 keyrepo pack, 0 JSON IM*H, no new key).

## 2026-12-18

- [18 December 2026](log/2026-12-18.md) — N3 Sparrow2 P5 checksum caveat resolved by clean LK kickoff-skip capture (35/35 containers, 48/48 chunks verified) and clean CP2/SCP reindex.

## 2026-12-17

- [16–17 December 2026](log/2026-12-16-to-17.md) — N3 `01.00.0900` decompilation coverage closeout and post-closeout deep dives (STATIC/LIVE evidence; external blockers documented).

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
