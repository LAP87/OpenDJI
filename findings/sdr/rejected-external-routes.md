# Evaluated External Analog Routes (Historical Record)

Early in the investigation (2026-11-30 to 2026-12-03), before the Sparrow2 BootROM/LK console and internal `RXDFE2/3` I/Q stream were unlocked, several external hardware and proprietary software paths were researched. The five routes below were evaluated on 2026-12-06; the project direction chose a 100% internal, open-source Sparrow2 SDR implementation. All routes remain documented here for reference and potential future re-evaluation.

| ID | Route | Evaluation Notes |
|---|---|---|
| **R1** | `kepyur`, `wifi-sdr`, `devourer` (Realtek Wi-Fi chip as SDR) | Works externally on PC/Android; requires external RF hardware rather than using the goggles' built-in Sparrow2 radio. |
| **R2** | RTL8812BU / RTL8822B USB Wi-Fi dongles (e.g. Archer T3U Plus) | Tested externally in third-party `goggles3-analog` setups; requires hanging an external dongle off USB-C OTG (which also drops ADB). |
| **R3** | OpenVRX / C5VRX or other external analog receivers | External VRX pucks use the goggles as a monitor rather than unlocking internal reception. |
| **R4** | HDMI / AVIN adapters, UVC capture, or "PC in the loop" for analog | Note: `pc-display` (TCP 5572 H.264 OMX tunnel) remains valid for **digital PC-to-goggles video display**, not as an analog RF solution. |
| **R5** | Paid / device-locked proprietary plugin ecosystems | Incompatible with OpenDJI's MIT open-source model (no accounts, no device-locked binaries). |

With [`sparrow2-architecture.md`](sparrow2-architecture.md), [`rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md), and [`analog-fm-cvbs-and-ui.md`](analog-fm-cvbs-and-ui.md) proven live on retail N3 hardware, analog 5.8 GHz reception runs inside the goggles' own Sparrow2 + E3T SoC. External routes remain part of the research landscape.
