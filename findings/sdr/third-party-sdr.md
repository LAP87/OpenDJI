# SDR receiver implementations and evidence

[Jump to earlier receiver choices](#earlier-receiver-choices)

External implementations provide comparisons. Timing figures below belong
to the cited implementation unless explicitly identified as OpenDJI measurements.

## Quad-channel processing in the public G3 implementation

The public [Raven source](https://github.com/raven-analog/raven)
([project site](https://ravenanalog.org/), AGPL-3.0-or-later) was available
on 2026-12-13 (reviewed revision `f118ed2`). It derives from `wiekstras/DJIGoggles3Analog` and the
Tinkerglass analog mod. Source inspection supersedes the preliminary
2026-12-12 account of where demodulation and fusion execute.

| Processing stage | Evidence in the reviewed tree |
|---|---|
| AP phase demodulation | `quad_iq16_phase` in `s2/demods/fm_quad/quad_phase.S` takes about 21.9k cycles per 1024 samples on the M7. |
| E3T video decoding | `device/rk_cvbs_demod.c` uses fixed-point NEON. The tree includes OpenDJI's `fm_cvbs_demod.h` under `third_party/opendji/`. |
| CP fusion | `s2/rk_cp_fusion.c` takes 28–36k cycles per 1024 samples. The CP overlaps this work with the AP phase step for the previous chunk. |
| Combining | `quad8_weights` probes the envelope by block. `quad8_iq` combines four lanes coherently before demodulation and retains phase across blocks in `state->previous`. |
| CP–AP handoff | A mailbox job at `0x611ff000` points to two 4 KiB output slots at `0x611f0000`. Sample data resides in the slots. |

OpenDJI independently measured the M7 phase and A55 decode stages. Its
host-side `combine` modes operate after demodulation. The AP8 path peaked at
about 5 MSPS of phase output even with arithmetic stubbed out
([capture measurements](analog-intake-chroma-snr.md), §15.1). That result
motivates evaluating the CP separately. It does not establish a universal
limit on AP throughput.

The reviewed ring spans `0x732f0000..0x733a3fff`, with six 1 ms subframes
at 10 MHz or three at 20 MHz. On N3 0900, stock L1C stores live I/Q in
HARQRAM0 and ends its pool at `0x73340000`. The observed quiet 512 KiB
window was `0x73340000..0x733bffff`. The reviewed tree shipped only
`g3_1600.json`. Its layout cannot be assumed safe on N3 (`zv300`).
See the [N3 port notes](https://github.com/raven-analog/raven/pull/4).
The comparison uses published measurements. No AGPL implementation code
was imported into OpenDJI.

## Goggles 2 (Pigeon) third-party analog work (checked 2026-12-18)

The public G2 analog ecosystem is moving quickly. None of the following third-party
projects is part of OpenDJI, and none has been live-tested here; treat all claims as
third-party evidence until reproduced on our unit.

| Project / source | What is public | G2 relevance and limits |
|---|---|---|
| **HaloOS** (`halo.racecopter.io`) | [Native Analog guide](https://halo.racecopter.io/analog.html) describes a test version **0.9.124** for Goggles 2 and Goggles Integra: all four receive antennas combined (maximal-ratio combining, 4,000 updates/s) in the radio's own processor core before video decode; 48 channels in six bands; band scan 5640–5950 MHz; 60 fps colour; ~30 s start; channel change without restart; 4:3 picture; PAL/NTSC; DVR; receive-only. The [public installer](https://halo.racecopter.io/installer.html) currently serves **v0.9.26.1**, whose manifest has no analog module; the site states Native Analog is not in the public build yet. | The implementation and source are not published; the installer is server-backed with tester access codes, and the [terms](https://halo.racecopter.io/terms.html) prohibit sharing/bypassing gated binaries. Public pages say the radio's own processor core performs the antenna combining; a user/community report attributes the demod to the DSP, but there is no public code or firmware to verify the exact CEVA-X/DSP split. Forum reports (IntoFPV, 2026-12-14) say a beta is planned before the end of 2026. |
| **OpenG2** (`unRealityWorks/OpenG2`) | Root for G2 on V01.05 and carried through the official update to V01.14 (one unit 2026-12-09; confirmed in issue #5); `probe.py` read-only Integra/stock-G2 DUML sweep; `doom/` userspace GRAPH0 example. | Status says **Analog SDR is in progress, nothing to use yet**; no analog source in the repository. Root path is separate from OpenDJI's volatile Pigeon bring-up. |
| **OpenG2 fork `350d/OpenG2`** | Post-root code on V01.14: SELinux permissive via one `devmem` word, `ptrace`+`dlopen` injection into `dji_glasses`, DisplayPort `attr` covert channel, `upgrade_test load_cmd` autostart, screenshot tool. | Not an analog receiver itself; useful for display/OSD injection and service-domain experiments. Addresses are build-specific; fork reports `10.00.81.84` while other V01.14 reports give `10.00.81.97`. |
| **`devilcg/pigeon-view`** | AGPL-3.0 scaffold for fullscreen analog display via `test_disp`/display-plane 6 injection (Stage B), plus task backlog for internal Pigeon reception (Stage C). | Explicitly research/scaffold, not run on G2; Stage C is not solved there. Its `test_disp` grammar and `dji_glasses` injection notes overlap our display work. |
| **`Twotoz/GxVRX`** | Browser WebUSB root-ADB tool for G2 V01.05, public source; README says G2 analog "Not yet", G3 not started. Last upstream push 2026-12-04. | Root vector source for OpenG2; no analog implementation published. |
| **`neonlightzz/goggles-v2-analog-sdr`** | Working passive-RX analog PoC for the older **DJI FPV Goggles V2 (GP150, `gp150_01.00.0606`)**, not the ZV900 Goggles 2: reads `/dev/mem` ring `0xFAD76780`, ARM Cortex-A7 NEON FM/CVBS decode, RAM-only; detailed findings and firmware audit. | Adjacent Pigeon-family reference, not G2 firmware; documents 3–4 ms locked-DSP TDMa pauses and TrustZone restrictions. Do not confuse its Goggles V2 results with ZV900 G2. |
| **`AndriiShramko/shramko-analog-fpv-link` issue #75** | G3/N3 analog stack; issue #75 collects G2 port status and confirms G2 radio is Pigeon/RTA7, not Sparrow2. | Decode side portable; G2 receive path is specific to Pigeon. |

No public HaloOS code, analog DSP patch, or G2 rootfs dump of `01.14.0000` was found in
GitHub code/repository searches on 2026-12-18. The public G2 record now covers root on
V01.14 and display/OSD injection; native four-antenna analog remains closed/test-only.

## Gain and receiver transients

The Tinkerglass analog mod pull requests were reviewed locally on 2026-12-12.
[Receiver transient measurements](rx-transients.md) compare published bench
figures with local observations. The [gain register analysis](fast-gain-in-radio.md)
covers the register interpretation.

## HDZero / Artosyn ArtLynk

See also [digital video reception](../digital-video/README.md).

## Earlier receiver choices

### Evaluated & Rejected External Analog Routes (Historical Record)

Early in the investigation (2026-11-30 to 2026-12-03), before the Sparrow2 BootROM/LK console and internal `RXDFE2/3` I/Q stream were unlocked, several external hardware and proprietary software paths were researched. All five routes below were **explicitly rejected** as project direction on 2026-12-06 in favor of a 100% internal, open-source Sparrow2 SDR implementation.

| ID | Rejected Route | Why Evaluated / Why Rejected |
|---|---|---|
| **R1** | `kepyur`, `wifi-sdr`, `devourer` (Realtek Wi-Fi chip as SDR) | Works externally on PC/Android, but requires external RF hardware and does not use the goggles' built-in Sparrow2 radio. |
| **R2** | RTL8812BU / RTL8822B USB Wi-Fi dongles (e.g. Archer T3U Plus) | Tested externally in third-party `goggles3-analog` setups; requires hanging an external dongle off USB-C OTG (which also drops ADB) instead of solving internal SDR. |
| **R3** | OpenVRX / C5VRX or other external analog receivers | External VRX pucks only use the goggles as a display for a separate RF receiver. |
| **R4** | HDMI / AVIN adapters, UVC capture, or "PC in the loop" for analog | Note: `pc-display` (TCP 5572 H.264 OMX tunnel) remains valid for **digital PC-to-goggles video display**, not as an analog RF solution. |
| **R5** | Paid / device-locked proprietary plugin ecosystems | Incompatible with OpenDJI's goals (MIT open source, no accounts, no device-locked binaries). |

With [`sparrow2-architecture.md`](sparrow2-architecture.md), [`rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md), and [`analog-fm-cvbs-and-ui.md`](analog-fm-cvbs-and-ui.md) verified on retail N3 hardware, analog 5.8 GHz reception runs inside the goggles' own Sparrow2 + E3T SoC with zero external RF hardware.
