# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| **N3 `gps.default.so` loader edge confirmed:** `/system/lib64/libduml_hal.so` (`944,976 B`, SHA-256 `3df35f7d…`) contains `/vendor/lib64/gps.default.so` and `dlopen`/`dlsym`; `analog-n3`/tinkerglass PR #228 swap the 15-byte `DT_SONAME` to `DT_NEEDED` `/vendor/b.so` (stock MD5 `3d165…`, patched MD5 `18512…`) and report N3 `0900`/29024 cold starts. | ✅ host artifact + external hardware | [N3 loader edge](root-and-security/n3-root-and-persistence.md#3-vendor-so-dt_needed-carrier-survey-2026-12-08) |
| **N3 `/dev/mem` System-RAM reads return `EPERM`; `/dev/fmem` is the read-only physical-memory path.** A 29,839,360-byte production kernel dump (fw `0900` build `29024`, `5.4.123-rt59-g9f5c230d0af7-ab29024`) was read via `/dev/fmem`; the earlier `/dev/mem` md5 was toybox `dd`'s error string. | ✅ live N3 `0900`/29024 | [Mask ROM and readable memory](sdr/sparrow2-maskrom-and-bootrom.md#what-is-readable) |
| **N3 SD-card OS (`second-sight`) port assessment:** `/dev/fmem` warm-kernel dump and FDT checks are compatible; the `.init` capture, N3 kernel patcher offsets, G3-specific initramfs, `/dev/mem` hardware-quiesce checks and `/vendor` auto-boot layout need N3 porting; `kexec` from `dji_services` is policy-allowed but not yet exercised. | ⚠️ Live + static + external | [N3 SD-card OS](firmware/n3-sd-card-os.md) |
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
