# Digital Video on DJI Goggles

Landscape of **third-party digital FPV systems** and how they relate to DJI goggles. The
short version: a DJI goggle is not a generic digital receiver. It can show an external
digital system only as *video*, through a USB or Wi-Fi display path — with one alpha
exception, HDZero on Goggles 3, which uses the goggles' own Sparrow2 radio.

Status key: ✅ live-verified · ⚠️ third-party / static / alpha · ❌ disproven.

---

## 1. The three layers

```text
RF link            demod + FEC + video decode            display
─────────          ───────────────────────────           ───────
DJI OcuSync/O4  →  goggles' own firmware              →  lenses
HDZero          →  ? (external VRX, or alpha mod)     →  HDMI / USB
Artosyn ArtLynk →  external ground unit               →  HDMI / USB
analog FM-CVBS  →  our Sparrow2 stack                 →  VIDEO0
```

A system "runs on DJI goggles" only if it reaches the last column. There are three ways to
do that, and only one of them touches the radio:

| Path | What it uses | Works on | Status |
|---|---|---|---|
| **Internal radio** | Sparrow2 + DJI firmware | DJI OcuSync/O4, analog (our work), HDZero (alpha mod) | mixed |
| **USB display** | stock Virtual Flight, or tinkerglass PC Display | G2 / Integra / G3 | ✅ |
| **HDMI capture → USB** | external VRX + PC/RPi | all, through the display path | ✅ |

## 2. Systems covered

| System | Radio/SoC | Native goggles | On DJI goggles | Document |
|---|---|---|---|---|
| DJI OcuSync / O4 | Sparrow2 / S2 | DJI | native | [`../o4/`](../o4/README.md) |
| **HDZero** | DM5680 baseband | HDZero Goggle / BoxPro | **alpha receiver mod on G3** (Sparrow2, narrowband only) | [`hdzero.md`](hdzero.md) |
| **Artosyn ArtLynk** | AR8030 / AR9201 / AR9311 | Ascent, BETAFPV, Walksnail, Skydroid | no RF path; display-only via HDMI capture | [`artosyn-artlynk.md`](artosyn-artlynk.md) |
| Analog 5.8 GHz | none (FM-CVBS) | any | native via Sparrow2 (our stack) | [`../sdr/analog-fm-cvbs-and-ui.md`](../sdr/analog-fm-cvbs-and-ui.md) |
| Display bridges | — | — | G2 / Integra / G3 | [`display-path.md`](display-path.md) |

## 3. What is actually possible

**Radio-level reception by the goggles:**

- DJI's own link: yes, by definition.
- Analog FM-CVBS: yes, our stack, live on N3 and G3.
- HDZero: yes in principle, because the waveform fits a 20 MHz capture; the public mod is
  host-tested only and covers 540p60 narrowband. See [`hdzero.md`](hdzero.md).
- ArtLynk / Walksnail / other OFDM links: no public receiver. The waveforms are different
  (AR8030: 20 MHz, 2048-FFT, LDPC; AR9201: its own radio), and no one has published a
  Sparrow2 demod for them.

**Display-level reception:**

- Any external system with an HDMI output can be shown on the goggles through a capture
  device and a USB display path. That is a monitor, not a receiver: no DJI OSD, no link
  control, extra latency.

## 4. Why "just port the firmware" does not work

The goggles' radio is not a software-defined radio with an open API. Three separate things
would have to line up for a new digital system:

1. **Waveform fit.** Capture bandwidth, sample rate and front-end filter must cover the
   signal. The public HDZero mod uses Sparrow2's `bw=5` 20 MHz mode at 30.72 MS/s, which
   fits HDZero narrowband and analog, but not HDZero wideband (27 MS/s / 23.41 MHz). Wider
   L1C codes exist in the goggles' table, but the USB link is the practical ceiling.
2. **Demodulator.** OFDM sync, channel estimation, FEC and video decode must run on the
   goggles' CPU/DSP within the USB and CPU budget. HDZero's mod needed a four-thread split
   and an M7 hook to fit.
3. **Display integration.** The decoded frame must reach a display plane the stock UI will
   show. HDZero uses `VIDEO0` through the tinkerglass platform; our analog stack does the
   same.

ArtLynk is not blocked by bandwidth alone: the AR8030 downlink is 20 MHz, which would fit
the same capture mode. It is blocked at step 2 — the public work has a qualified MCS8
profile and research decoders, not a complete on-goggle receiver, and the AR9201 products
use a different radio path.

## 5. Documents

| Document | Covers |
|---|---|
| [`hdzero.md`](hdzero.md) | HDZero OFDM/data-link/video parameters, the Goggles 3 Sparrow2 mod, CPU budget, status and limits |
| [`artosyn-artlynk.md`](artosyn-artlynk.md) | AR8030/AR9201/AR9311 products, open host stacks, qualified waveform, what a DJI port would need |
| [`display-path.md`](display-path.md) | Virtual Flight, PC Display, USB/Wi-Fi streaming, HDMI-capture chain, latency, per-project support |

## 6. Reference trees

| Tree | Contributes | Licence |
|---|---|---|
| `0x796935/tinkerglass-mod-hdzero` | HDZero receiver mod for G3: M7 hook, OFDM/Viterbi/DCT decoder, `VIDEO0` output | AGPL-3.0 |
| `JnKTechstuff/BandOS` | Goggle runtime/plugin platform (Integra first target); host app only, no on-device installer yet | MIT |
| `hd-zero/hdzero-vtx`, `hd-zero/hdzero-goggle` | HDZero VTX (DM5680/8051) and goggle/BoxPro firmware | see repos |
| `gehee/ar_libre` | AR8030 host driver + `libar8030_client.so` replacing the vendor stack | GPL-2.0 |
| `henkwiedig/ar8030-transport` | Video bridge over AR8030 `bb_socket` to PixelPilot | MIT |
| `henkwiedig/FreeArtLynk` | `arlink_fpv` reimplementation for AR9301/OpenIPC | GPL |
| `gehee/kestrel-gnd` | fpvOS ground application (RK3568, DRM/KMS, OSD, DVR) | see repo |
| `mh1412/Artosyn-Reverse-Engineering` | Device studies, AR8030 waveform/registers, AR9201 radio, SDR decoders | none declared |
| `aj22r/walksnail-root`, `Fire18Parrot/Walksnail-Open` | Walksnail Avatar goggles (AR9201) root and open firmware | see repos |
| `Ammaar-Alam/goggles-bridge`, `xzandor/G2SimLink`, `jakub-nev/dji-goggles2-usb-stream`, `Lrnoxium/ray-goggles-stream` | Virtual Flight display path for G2/Integra | GPL / mixed |
| `tinkerglass-org/eyepiece-pc`, `tinkerglass-org/tinkerglass` | G3 PC Display + head tracking | see repos |
| `wllm-rbnt/third-eye`, `YLabs-FPV/YStreamer`, `Nilssonfpv/QuestVisor`, `AlBozi/goggles-live` | Goggles as a video source | mixed |


## Full index summaries (from findings/README.md)

Third-party digital systems and the display paths that carry them. Category index:
[`digital-video/README.md`](README.md).

| Document | Summary | Status |
|---|---|---|
| [`digital-video/hdzero.md`](hdzero.md) | HDZero on Goggles 3 via the onboard Sparrow2: OFDM (1024 FFT, CP 32, 889 carriers), narrowband 17 MS/s vs wideband 27 MS/s, data-link/OSD, DCT video, M7 3:2 hook, CPU budget, alpha limits | ⚠️ host-tested |
| [`digital-video/artosyn-artlynk.md`](artosyn-artlynk.md) | Artosyn AR8030/AR9201/AR9311, products, open host stacks (`ar_libre`, `ar8030-transport`, `FreeArtLynk`, `kestrel-gnd`), qualified 20 MHz/MCS8 waveform, why no DJI port | ⚠️ third-party |
| [`digital-video/display-path.md`](display-path.md) | No HDMI in: Virtual Flight (G2/Integra), PC Display (G3/tinkerglass), Wi-Fi, USB video out, HDMI-capture chain, latency, per-goggle support | ✅ / ⚠️ |
