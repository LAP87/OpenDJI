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
| The stock N3 boot chain runs a root shell executor at ~9 s uptime: `start_dji_system` → `product_config.sh:239` → `start_upgrade_test.sh -r` → `upgrade_test load_cmd` executes `/cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD` via `system()` as uid 0. Three-file arming on `/cache`; also a no-host rescue vector. Arming not yet executed. | LIVE chain evidence + STATIC decomp | [upgrade_test trigger](root-and-security/n3-upgrade-test-trigger.md) |
| A N3 left by an analog session showed no dji processes in `ps` while all services ran: `/proc` is `hidepid=2` and SELinux hides dji domains from `su:s0`. The parked state (only `dji_glasses` dead) was recovered live: kill the analog stack, `ctl.restart dji_glasses`, `detect` = HEALTHY-ROOT, `rearm`. New matrix mode 13. | LIVE (N3 fw 0900) | [rescue-matrix](root-and-security/rescue-matrix.md) mode 13 |
| N3 `01.00.1300` fetched and verified from the Assistant-2 cache (DDD 404s for 1100+), but the payload is `UFIE`-encrypted with an unpublished key — no offline system/vendor extraction. 0900↔1000 re-verified instead: `19/31` closed by the whitelist gate, `0x54/0x30` and `upgrade_test` bit-identical. | STATIC (fetch verified; sweep UFIE-blocked) | [fw1300-sweep](root-and-security/fw1300-sweep.md) |
| Community persistent-root methods mapped (OpenGoggles, OpenG3, GogglesRoot-OpenDJI): same G3 DUML door as ours, `/cache` upgrade_test trigger, `gps.default.so` carrier, cross-boot watchdog discipline; GogglesRoot rebuilds our artifacts (artifact-name contract documented). G3 method does not transfer to N3 as a whole; the upgrade_test trigger does. | STATIC source read | [community-methods-comparison](root-and-security/community-methods-comparison.md) |

## Earlier observations

- [12–15 December 2026](log/2026-12-12-to-15.md)
- [8–11 December 2026](log/2026-12-08-to-11.md)
- [1–7 December and earlier observations 2026](log/2026-12-01-to-07.md)
