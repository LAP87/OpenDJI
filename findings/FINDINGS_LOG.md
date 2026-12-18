# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| Raw `/dev/tee0` TEE client from adb root (`LOGIN_PUBLIC`, no auth) drives the N3 AMT trustlet `e91c9402-64a0-470f-88e7-bf5d3c606b6a`; vendor quirks solved (SHM_ALLOC returns mappable fd; TA requires `num_params=4`/`ATTR_NONE` padding). ~30 TA commands mapped (unrd RW, RPMB key inject, keyrepo, key derivation, flyctrl filter, eFuse, secure-debug/RPMB-clear message flows). Live: anti-rollback `0xdc610000` (counter 0), flyctrl-filter gate is client-side only (cmd 87 `ret=0` with `sec_debug_state=0`), log/ADSB key-derivation oracle (32-byte keys), `amt_test_cmd` full 7-command CLI, `/vendor/ta` + `/factory_data` readable (TA containers sealed under all 6 public TBIE keys; `device.p12` password-protected). Scoped negative: `/proc/cmdline` bind-mount override denied (SELinux). Tool: `tools/root/tee_probe.c`. | ✅ live (N3 `fw 0900`, 2026-12-18) + ⚠️ static | [n3-tee-amt-ta.md](root-and-security/n3-tee-amt-ta.md), [log](log/2026-12-16-to-18.md) |

## 2026-12-17

| Finding | Status | Source |
|---|---|---|
| G2 rooted over ADB (correct `[len][name]` SSID framing; DUML `reboot` works, no manual power cycle; returns as `2ca3:0021` with ADB `uid=0`; `e3t_zv900` Android 9 userdebug, 3xA55, PREEMPT_RT kernel). Its Pigeon X450/X451 DSP pair carries the O4 ground-side modem (sync/channel-est + MIMO demod); numerology cluster FFT 128-4096 cross-validated on N3 Sparrow2 (64-8192). Bandwidth rides as an index through tables. | LIVE root + STATIC images | [ZV900 recon §2b](root-and-security/zv900-goggles2-recon.md), [Pigeon O4 PHY](o4/pigeon-o4-phy.md) |

## 2026-12-16

| Finding | Status | Source |
|---|---|---|
| The N3 0900 image and G3 1600 share vector stubs. The G2 X164 spot check also supports CEVA-X. Custom DSP demodulation remains unverified. | ⚠️ Archived image and offline comparisons | [DSP verification](dsp/n3-live-verification.md) |
| A continuous NTSC fixture produced 59 publications. Declaring unknown DMA gaps on identical bytes reduced this to 56. No duplicated field IDs in 18 emulated ARM runs. | ⚠️ Offline | [N3-01F/G](sdr/n3-bench.md) |
| The earlier N3 RAM replay averaged 59.943 fields/s but missed 212 of 1,799 deadlines. Four simultaneous analog inputs remain unconfirmed. | ⚠️ Device replay and stored windows | [Cadence](sdr/n3-analog-cadence.md), [antenna evidence](sdr/antenna-paths-and-combos.md) |
| The G3 scheduling experiment improved several counters without a visible picture gain. | ⚠️ External G3 test | [Receive cycle](sdr/analog-receive-cycle.md) |

## Earlier observations

- [16–18 December 2026](log/2026-12-16-to-18.md)
- [12–15 December 2026](log/2026-12-12-to-15.md)
- [8–11 December 2026](log/2026-12-08-to-11.md)
- [1–7 December and earlier observations 2026](log/2026-12-01-to-07.md)
