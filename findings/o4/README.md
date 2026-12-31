# O4 research

[SDR 2 role profiles and USB observations](sdr2-dt501-role-profiles.md) · DT501 build 35728 · LIVE

[All findings](../README.md) · [Goggle compatibility](../firmware/o3-compat-on-goggles.md)

| Question | Evidence | Scope |
|---|---|---|
| Which goggles list the Air Units? | [O3 and O4 matrix](../firmware/o3-compat-on-goggles.md) | Manufacturer documentation |
| What hardware, USB, DUML and modem firmware does the SDR 2 receiver run? | [SDR 2 (`DT501` RX) hardware](sdr2-dt501-hardware.md) | `LIVE` + `STATIC` (`eagle4_dt501`, build `35728`) |
| What hardware, USB, DUML and modem firmware does the O4 Air Unit run? | [O4 Air Unit (`ZA530_LITE`) hardware](o4-air-unit-hardware.md) | `LIVE` + `STATIC` (`e3t_za530`, build `29696`) |
| Can a stock O4 Air Unit switch its live RF stream to H.264, and which DUSS command triggers it? | [O4 H.264 codec negotiation](o4-h264-codec-negotiation.md) | `LIVE` + `STATIC` (`ZA530_LITE` `29696` ↔ G2 `19109`) + `EXTERNAL` (`#103`) |
| What are the O4 TDD numerology, bandwidth codes, framing and cross-device matrix? | [O4 TDD and baseband tables](o4-tdd-and-baseband.md) | `STATIC` + `LIVE` (G3 / N3 / O4 AU / SDR 2) |
| How do we prepare owned O4 / O4 Pro bench and drone tests? | [O4 drill-down and drone test plan](o4-drone-test-plan.md) | Preparation (no new live O4 Pro run yet) |
| What else is in scope: Motion 3 / RC-N3, G3 non-binding aircraft, O4+/Avata 360? | [Scope additions](scope-additions.md) | Scope and test questions only |
| Which O4+ radio variants exist and why do some O3/O4/O4+ aircraft not bind to G3? | [O4+ / Avata 360 and G3 binding](o4plus-avata360-g3-binding.md) | Public survey + local G3 1600 capture (no new pairing test) |
| What did third-party receivers observe? | [Video-link measurements](o4-link-phy.md) · [CSV](data/o4-phy.csv) | Aircraft IQ recordings |
| Why might recorded motion jump? | [Gyro metadata](o4-gyro-telemetry.md) | External reports about air-side MP4 files |
| Can other video reach the display? | [Digital video paths](../digital-video/README.md) | Receiver and display evidence by model |

Keep the aircraft, FPV Air Unit and headset firmware identities separate.
The [SDR Transmission 2 case study](https://github.com/LAP87/OpenDJI/blob/7c8c744/findings/o4/sdr-transmission-2.md)
concerns a separate camera link. Its observations provide no O4 Air Unit
compatibility result. Likewise, DroneID observations concern a different
broadcast from the video link.

The [original survey](https://github.com/LAP87/OpenDJI/tree/7c8c744/findings/o4)
is the provenance for these external observations. No new RF tests were performed.
