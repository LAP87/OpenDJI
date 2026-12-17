# FINDINGS_LOG — Chronological Discovery Ledger

Newest first. Status: ✅ live-verified on hardware · ⚠️ static / host-verified / partial · ❌ disproven (scoped by date and method).

---

## 2026-12-17

| Finding | Status | Source |
|---|---|---|
| **Goggles 2 (ZV900) rooted over ADB, and its Pigeon DSP pair carries the O4 ground-side PHY.** The earlier "marker planted" was false — `setSsid` takes `[len][name]` but we sent the bare name, so the module read the first byte as length (39 > 32) and silently ignored every set; with correct framing `'\ntouch /data/enable_uvc\n'` + `'\nsync\n'` execute at set time, `'\nreboot\n'` **reboots the goggles over DUML** (module shell has reboot rights — no manual power-cycle, which GxVRX's flow still requires), and the unit returns as `2ca3:0021` with ADB `uid=0`. System map: `e3t_zv900`, Android 9 **userdebug/test-keys**, 3× Cortex-A55, Linux `4.9.130-rt125` PREEMPT_RT, MTK-style A/B eMMC, `dji_sdrs_agent` running; SELinux denies `/dev` and `/proc/meminfo` even to the su domain. On the same unit, `cp.img` (pulled read-only, decrypted with the public TBIE-2020-02 key, `plain_cksum` verified) yields the O4 modem cores: **X450 = XC4500_0 sync + channel estimation** (PDSCH/BCH/RACH sync, RxChEst 1.2/1.0 ms deadlines, UL CA combine, "do not support bw<=5Mhz" gate), **X451 = XC4500_1 MIMO demod companion** ("DdMimoMemAllocLookup", "R1 don't soupport MIMO!", AlgoSc2RxPri/SecTask), plus a six-entry numerology cluster at X450 `0x58030` — **FFT {128…4096}** (4096 = beyond LTE 20 MHz: the 40 MHz/61.44 MSPS class, with doubled SCS the 80 MHz mode), CP families `144·2^k` + 160/320 first-symbol variants, Q15 twiddles. No N_RB/rate literals anywhere: bandwidth rides as `bw idx` through indexed tables — a XC4500 disassembler or live `P_DIAG_HLC_ACCESS_MEMORY_REQ` probing is the next step. | ✅ live root + ⚠️ static (decrypted images) | [zv900-goggles2-recon](root-and-security/zv900-goggles2-recon.md) §2b, [pigeon-x450-o4-phy](sdr/pigeon-x450-o4-phy.md) |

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
