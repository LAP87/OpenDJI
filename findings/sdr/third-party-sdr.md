# Third-party SDR stacks: what is public, what is secondhand

[Jump to earlier receiver choices](#earlier-receiver-choices)

Notes on other people's digital/analog video work, kept separate from OpenDJI's
own measurements. Nothing here is a specification of our hardware.

## Twotoz — Raven (public 2026-12-13)

On 2026-12-12 a Discord conversation between Twotoz and Corradon reported the project
as unshared ("when it's a bit better"). It is now public:
[raven-analog/raven](https://github.com/raven-analog/raven), AGPL-3.0-or-later,
site [ravenanalog.org](https://ravenanalog.org/), a fork lineage of
`wiekstras/DJIGoggles3Analog` with tinkerglass' analog mod. What he described, next to
what the tree actually contains:

| Reported 2026-12-12 | In the public tree |
|---|---|
| Demodulation on the AP (M7) | Confirmed: `quad_iq16_phase` (`s2/demods/fm_quad/quad_phase.S`), ~21.9k cycles per 1024 samples measured on hardware. |
| Decoding on the e3t with NEON | Confirmed: `device/rk_cvbs_demod.c`, fixed-point NEON; our `fm_cvbs_demod.h` is vendored under `third_party/opendji/`. |
| "AP is powerful enough to do demod, fusion is too much" | Resolved the other way: fusion runs on the **CP** (`s2/rk_cp_fusion.c`), 28–36k cycles per 1024 samples, overlapped with the AP phase step of the previous chunk. |
| Open question then: per-sample combining or selection? | Neither switching nor post-demod blending: `quad8_weights` takes per-block envelope probes, `quad8_iq` combines the four lanes coherently with phase tracked across blocks (`state->previous`). |
| Open question then: CP↔AP transport? | A mailbox job (`0x611ff000`) plus two 4 KiB output slots at `0x611f0000`, not a sample stream. |

Why this matters to us: it confirms the split we measured independently (M7 phase, A55
decode) and shows the one thing our host-side `combine` modes never did — combining
**before** demodulation on a second core. Our ap8 route caps at roughly 5 MSPS of phase
output even with the arithmetic stubbed out
(`findings/sdr/analog-intake-chroma-snr.md` §15.1), which is why the fusion cannot sit on
the AP in either project. Its ring layout
(`0x732f0000..0x733a3fff`, six 1 ms subframes at 10 MHz, three at 20 MHz) is **not** the
window our N3 capture map uses: on N3 0900 stock L1C keeps live I/Q blocks in HARQRAM0 and
bounds its own pool at `0x73340000`, so the only quiet 512 KiB is
`0x73340000..0x733bffff`. It ships one profile only (`g3_1600.json`), so there is no N3
(`zv300`) path to borrow — see the [N3 port notes](https://github.com/raven-analog/raven/pull/4)
for what a port needs. The AGPL tinkerglass lineage keeps the code out
of this MIT tree; the measured budget numbers are usable as engineering input.

## MacieGx — Tinkerglass analog mod (public)

Public PRs, reviewed and cloned locally on 2026-12-12. See
`findings/sdr/rx-transients.md` for what we measured against his reported
bench numbers, and `findings/sdr/fast-gain-in-radio.md` for the gain-register
background.

## HDZero / Artosyn ArtLynk

Separate track: digital video reception (outside this analog survey).

## Earlier receiver choices

### Evaluated & Rejected External Analog Routes (Historical Record)

Early in the investigation (2026-11-30 to 2026-12-03), before the Sparrow2 BootROM/LK console and internal `RXDFE2/3` I/Q stream were unlocked, several external hardware and proprietary software paths were researched. All five routes below were **explicitly rejected** as project direction on 2026-12-06 in favor of a 100% internal, open-source Sparrow2 SDR implementation.

| ID | Rejected Route | Why Evaluated / Why Rejected |
|---|---|---|
| **R1** | `kepyur`, `wifi-sdr`, `devourer` (Realtek Wi-Fi chip as SDR) | Works externally on PC/Android, but requires external RF hardware and does not use the goggles' built-in Sparrow2 radio. |
| **R2** | RTL8812BU / RTL8822B USB Wi-Fi dongles (e.g. Archer T3U Plus) | Tested externally in third-party `goggles3-analog` setups; requires hanging an external dongle off USB-C OTG (which also drops ADB) instead of solving internal SDR. |
| **R3** | OpenVRX / C5VRX or other external analog receivers | External VRX pucks only use the goggles as a dumb monitor rather than unlocking internal reception. |
| **R4** | HDMI / AVIN adapters, UVC capture, or "PC in the loop" for analog | Note: `pc-display` (TCP 5572 H.264 OMX tunnel) remains valid for **digital PC-to-goggles video display**, not as an analog RF solution. |
| **R5** | Paid / device-locked proprietary plugin ecosystems | Incompatible with OpenDJI's goals (MIT open source, no accounts, no device-locked binaries). |

With [`sparrow2-architecture.md`](sparrow2-architecture.md), [`rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md), and [`analog-fm-cvbs-and-ui.md`](analog-fm-cvbs-and-ui.md) now proven live on retail N3 hardware, analog 5.8 GHz reception runs 100% inside the goggles' own Sparrow2 + E3T SoC with zero external RF hardware.
