# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-20

| Finding | Status | Source |
|---|---|---|
| New local MIT repo `odji-vr-shim` provides a unified host pose bridge for G2 (root GFLY TCP helper, 200 Hz quaternion) and G3 (OpenTrack UDP adapter), with shared recentering/signs and OpenTrack UDP output (4242 games, 4243 Monado/`eyepiece-xr`). Live G2 test delivered 1,000 packets in 5.00 s (200.0 Hz); offline GFLY decoder, `gfly_live` diagnostic and CSV/print capture tools added (15/15 tests, AArch64 builds pass). | ✅ live G2 + host tests; G3 UDP path host-tested | [odji-vr-shim](mods-and-ui/odji-vr-shim.md), [20 December log](log/2026-12-20.md) |
| G3 VR reference review: tinkerglass hub uses DUSS `0x15/0x31` start and 100 Hz `0x15/0x32` quaternion stream via `dji_media_server`/`test:3`; eyepiece-pc/eyepiece-xr export OpenTrack UDP/Monado OpenXR; G2 lacks this path and uses GFLY. AGPL-3.0 reference projects are not copied into the MIT shim. | ⚠️ static/external reference; no G3 device test | [odji-vr-shim § G3](mods-and-ui/odji-vr-shim.md#g3-vr-shim-landscape-reference-review), [20 December log](log/2026-12-20.md) |

## 2026-12-18

| Finding | Status | Source |
|---|---|---|
| G2 (`ZV900`, build `10.00.81.84`) head-tracking DUSS messages, payload layouts, enable flow and M7 300 s disable window were verified; exact `0x15/0x08` frames and an exhaustive condition sweep were delivered and ACKed, a synthetic `0x15/0x02` validated the `dji_sys` handler, but native `0x15/0x02` capture remains pending. | ⚠️ static + live partial; `0x15/0x02` capture pending | [G2 head tracking](protocol/g2-headtracking.md) |
| G2 `dji.json` maps PC hosts `0xa0`–`0xa3` to `/bulk/pc` interface 4 while the rooted diagnostic composition exposes only `uvc,adb` (no bulk interface 4). External GitHub Issue #84 reports a ~200 Hz CRC-valid USB IMU orientation stream in batches of 16 and a 300.002 s stop matching M7 disable on rooted G2 V01.14; requested capture method/trigger/sample in comment `7848703874`. | ⚠️ static route + external report; local capture pending | [G2 USB composition and PC route](protocol/g2-headtracking.md#usb-composition-and-pc-route) |
| G2 `gls_flyctrl` GFLY logs were decoded live (`0x4A4D` 200 Hz / `0x089C` 50 Hz) with a unit orientation quaternion and streamed over root ADB (~200.79 Hz) while the `0x15/0x02` `glass imu` log stayed absent, proving a reversible root userspace shim path; rootless acquisition and the 300 s M7 auto-disable remain limits. | ✅ live decode + shim proof (rooted) | [G2 head tracking](protocol/g2-headtracking.md#gfly-gls_flyctrl-orientation-source-and-userspace-shim-path) |
| Periodic `dji_glasses` restarts every ~43 s kept M7/ICC/GFLY alive continuously for 579 s (beyond the 300 s auto-disable) with 115,893 fast records (~200 Hz), 28,973 slow records (~50 Hz), no tick gaps >5.033 ms, and unit quaternions; a TCP pose shim prototype was validated at ~200 Hz over `adb forward`. | ✅ live keepalive/shim; UI impact and rootless path open | [G2 head tracking](protocol/g2-headtracking.md#gfly-gls_flyctrl-orientation-source-and-userspace-shim-path) |
| External Issue #84 follow-up clarified the 200 Hz records were reconstructed from a USB-exported GFLY log, reported counts/rates matching our GFLY029, and asked whether GFLY records while `0x15/0x02` is absent; local evidence confirms it does. | ⚠️ external + local confirmation | [G2 head tracking](protocol/g2-headtracking.md#external-issue-84-report) |
| Offline G2 head-track codec, probe module and ICC probe were added with host tests; no live DUSS capture yet. | ⚠️ host tests | [tools/headtrack](../tools/headtrack/README.md) |
| ICC channel-0 reset/receive probe on the G2 left a process in kernel `icc_irq_send` sleep and was followed by an ADB drop; open/close probing remained clean. | ⚠️ scoped negative (live incident) | [17–18 December log](log/2026-12-17-to-18.md) |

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
