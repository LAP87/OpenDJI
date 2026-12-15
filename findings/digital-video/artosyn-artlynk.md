# Artosyn / ArtLynk

The Artosyn family behind several third-party digital FPV systems: **AR8030** (radio
baseband), **AR9201 "Sirius"** (application + radio SoC) and **AR9311** (AArch64 host).
"ArtLynk" is the link stack built on them. None of it has a public receiver on DJI goggles;
this page records what exists and what a port would need.

Sources: `gehee/ar_libre`, `henkwiedig/ar8030-transport`, `henkwiedig/FreeArtLynk`,
`gehee/kestrel-gnd`, `mh1412/Artosyn-Reverse-Engineering`. ⚠️ third-party.

---

## 1. Products

| Product | Role | Host / SoC | Notes |
|---|---|---|---|
| Ascent VRX / Gnd485 | ground | AR9311, AArch64 Linux | separate SDIO radio firmware |
| Ascent Lite VTX / Sky482 | air | ARMv7/musl, Hi3516CV610 SDK | firmware not ABI-compatible with Gnd485 |
| BETAFPV P1 Air | air | — | P1 SKY/GND pipeline |
| BETAFPV P1 VRX Nano | ground | — | HDMI out |
| BETAFPV VR04 HD goggles | ground/goggle | — | own LCD/keypad |
| Avatar Moonlight VTX | air | AR9201 + AR8003 transceiver | FreeRTOS on CPU3 |
| Walksnail Avatar HD Goggles V1 (Fat Shark Dominator HD) | ground/goggle | AR9201 | open-firmware RE project |
| Skydroid G11 | ground | Linux | stock platform study |

The common architecture is roles, not one packet format: camera → host encode → radio →
RF → radio → host decode → display. Host CPU, transport, media framing and firmware differ
per product.

## 2. The three SoCs

| SoC | Role | Evidence |
|---|---|---|
| **AR8030** | radio/baseband; attaches to a host over USB (ground) or SDIO (air) | driver, host protocol and SDR decode documented |
| **AR9201 / Sirius** | 4× Cortex-A7 (2 active on Moonlight), Linux 4.9.38 + A7 FreeRTOS on CPU3, external AR8003 transceiver | firmware + live registers |
| **AR9311** | AArch64 Linux application host (Ascent Gnd485) | device study |

AR8030 and AR9201 are not interchangeable: AR8030 is a separate radio processor with its
own instruction set, loader and host boundary. Replacing AR9201's RTOS with the AR8030 image
is not binary-compatible.

## 3. Open host stacks

| Project | What it provides | Licence |
|---|---|---|
| `ar_libre` | `arlink.ko` replacing `artosyn_drv.ko` (USB) and `artosyn_sdio.ko` (SDIO); `libar8030_client.so` replacing the vendor daemon + library; `/dev/arlink0` frame pipe; USB/SDIO protocol docs; `usbcap`, `arframe.py`, `sdiospy` | GPL-2.0 |
| `ar8030-transport` | video bridge over the AR8030 **non-IP** `bb_socket` channel: TX on the air unit next to `waybeam`, RX on the ground next to `PixelPilot`; 22-byte chunk header (magic, frame seq, chunk index/count, length, IDR/GDR/enhance flags, codec, pts, CRC16); no ACK/NACK/FEC | MIT |
| `FreeArtLynk` | reimplementation of `arlink_fpv` for AR9301/OpenIPC: H.265 capture via `libldrt_pipeline.so`, RTP/UDP H.265 (RFC 7798) to a GCS | GPL |
| `kestrel-gnd` / fpvOS | ground application on RK3568: H.265/H.264 via RK MPP, DRM/KMS output, OSD on a separate plane, DVR, link control, `FE A5` sky protocol, MSP telemetry | see repo |
| `mh1412/Artosyn-Reverse-Engineering` | device teardowns, AR8030 waveform + registers, AR9201 radio study, SDR decoders | none declared |

`kestrel-gnd`'s data path is worth recording: `libar8030_client.so` → TCP `127.0.0.1:50000`
→ `/ar8030soc/daemon` → usbfs → AR8030. Baseband sockets, slot 0: port 3 video, port 2
control + telemetry (`FE A5` sky protocol, MSP teed off the same stream).

## 4. AR8030 waveform (qualified profile)

| Parameter | Value |
|---|---|
| Experiment centre | 5805 MHz (not a mandatory protocol frequency) |
| Downlink width | 20 MHz |
| Qualified profile | MCS8 / internal 10, 16-QAM, rate 3/4 |
| Capture | 32 MS/s, 24 MHz analog receive bandwidth |
| Decoder rate `F` | 22.4 MS/s (resample 7/10) |
| FFT `N` | 2048 |
| Cyclic prefix `C` | 128 samples, `C/N = 1/16` |
| Symbol stride `L` | 2176 samples |
| Subcarrier spacing | 10.9375 kHz |
| Active carriers | `−864…−1, +1…+864`, DC excluded |
| Active / reserved / data per row | 1728 / 192 / 1536 |
| Pilots | 96 strong + 96 weak |
| Rows per burst | 2 FCH + 24 payload, two banks of 12 |
| FEC | QC-LDPC, graph related to WiMAX but not a WiMAX format |

Limits stated by the source:

- 64-QAM / MCS10 has table and synthetic validation only, not real-RF qualification.
- The 192 coded FCH bits per row are extracted, but the full FCH information and FEC
  interpretation remain unknown.
- The original whitening generator and universal mask transfer are unknown; the decoder
  uses effective corrections.
- Continuous live decoding and all radio modes are not established.

## 5. Why there is no DJI-goggle ArtLynk receiver

| Requirement | State |
|---|---|
| Capture bandwidth | AR8030's 20 MHz downlink fits Sparrow2 `bw=5` (20 MHz at 30.72 MS/s) |
| USB budget | 20 MHz of I/Q is ~20 MB/s at 1 byte/sample, inside the ~25 MB/s link |
| Demod + FEC | 2048-FFT OFDM, 16-QAM, QC-LDPC; research decoders exist, no complete on-goggle implementation |
| Video | H.265 over the link; would need a decoder stage and `VIDEO0` integration |
| AR9201 products | different radio path (A7 RTOS + AR8003), not AR8030; one decoder does not cover both |
| Public completeness | one qualified MCS8 profile, FCH partially unknown, no continuous live decode |

So the gap is the demodulator/decoder and product coverage, not the antenna or the capture
mode. A port is conceivable for the AR8030 20 MHz profile and would look like the HDZero
mod (M7 decimation hook + A55 decode + `VIDEO0`), but it is a research project, not a
configuration change.

## 6. What this means for OpenDJI

- ArtLynk is a **different OFDM family** from both DJI OcuSync and HDZero. Nothing in our
  analog or O4 work transfers except the capture/display plumbing.
- The `bb_socket` chunk header and the `FE A5` sky protocol are useful references if we ever
  want to carry non-DJI video over a DJI link, but they are not DJI protocols.
- The open host stack (`ar_libre`) is the closest thing to a vendor-independent receiver in
  this space, and it runs on its own ground hardware — not on a DJI goggle.

## 7. Open questions

- Is there a complete AR8030 decoder outside the qualified MCS8 profile?
- Does any AR9201 product expose the same `bb_socket`/`FE A5` surface as AR8030?
- Would a 20 MHz Sparrow2 capture plus an A55 LDPC decoder keep up in real time?
- Can the AR8030 ground unit's decoded stream be injected into the goggles' display path
  without a full HDMI capture chain?
