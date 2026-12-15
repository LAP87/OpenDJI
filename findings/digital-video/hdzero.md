# HDZero on DJI Goggles

HDZero is Divimath's low-latency digital FPV system. Its VTX and goggle firmware are public.
The interesting development for this repo is a **Goggles 3 receiver mod that uses the
goggles' own Sparrow2 radio** — no external VRX, no HDMI capture.

Source: `0x796935/tinkerglass-mod-hdzero` (alpha, 2026-12-14), plus `hd-zero/hdzero-vtx`
and `hd-zero/hdzero-goggle`. ⚠️ host-tested, **not yet validated with a live VTX on
physical Goggles 3**.

---

## 1. The system

| Part | Detail |
|---|---|
| Vendor | Divimath |
| Baseband | DM5680 (VTX firmware runs on its built-in 8051) |
| VTX families | Whoop, Whoop Lite, Race V1/V2, Freestyle |
| Goggle firmware | open (HDZero Goggle / BoxPro) |
| Native goggles | HDZero's own hardware, not DJI |

HDZero's own goggle is separate hardware. It can output HDMI, but DJI goggles have no HDMI
input, so "HDZero on DJI goggles" is either an RF receiver inside the goggles or an
HDMI-capture chain (see [`display-path.md`](display-path.md)).

## 2. The Goggles 3 mod

| Item | Value |
|---|---|
| Target | DJI Goggles 3 (`ZV902`), fw `01.00.1600` |
| Platform | tinkerglass mod framework |
| Radio | onboard Sparrow2 O4 radio, `bw=5` (20 MHz, 30.72 MS/s) |
| External module | none |
| Licence | AGPL-3.0 |
| Status | **alpha**: host-tested end-to-end against a synthetic transmitter |

Chain:

```text
HDZero VTX ))) Sparrow2 (bw=5, 20 MHz, 30.72 MS/s)
                 └─ Cortex-M7 hook: 3:2 decimator + saturating IQ44 → 20.48 MS/s
                      └─ USB bulk (~20.48 MB/s) ─► hdzero_view
                           (C11 OFDM + Viterbi OSD + DCT → NV12) ─► VIDEO0
```

### 2.1 OFDM and coding

| Parameter | Value |
|---|---|
| FFT | 1024 |
| Cyclic prefix | 32 samples |
| Symbol length | 1056 samples |
| Subcarriers | 889, `K = −444…+444` |
| DC hole | `−8…+3` |
| Continual pilots | 24 (timing + carrier/PI tracking) |
| Comb/scattered pilots | 112 (channel equalisation) |
| Data modulation | 16-QAM, XOR-scrambled per 4-symbol pilot cycle |
| Narrowband (`540p60`) | 17 MS/s OFDM rate, 14.74 MHz occupied |
| Wideband (`720p60`, `960×720p60`, `540p90`, `540p90 crop`, `1080p30`) | 27 MS/s, 23.41 MHz occupied |

### 2.2 Data link and OSD

Three carriers (`K = −9…−11`) carry a rate-1/2 Viterbi-coded stream with CRC8 packets:

- `0xFF` — VTX status
- MSP DisplayPort OSD — 50×18 or 53×20 grid

### 2.3 Video coding

Variable-length DCT macroblocks, 16×8 pixels: two 8×8 luma and two 8×8 chroma halves,
decoded directly to NV12 for the `VIDEO0` plane. No H.264/H.265 stage.

## 3. Fitting it into Sparrow2

| Constraint | Value | Consequence |
|---|---|---|
| RF filter / mode | `bw=5` = 20 MHz at 30.72 MS/s | fits narrowband; wideband 27 MS/s is outside |
| USB bulk budget | ~25 MB/s | 20.48 MS/s × 1 byte = 20.48 MB/s fits |
| M7 hook | `IQP_FMT_IQ44_20M` (`IQP_F_HDZ20`) | phase-symmetric 3:2 decimator: `shadd16` (`(3·s0+s1)/4` at `t=0.25`, `(s1+3·s2)/4` at `t=1.75`), then `ssat #4` 4+4-bit packing |
| Live target | 540p60 narrowband | 100% of the 14.74 MHz signal captured |
| Wideband | decoder-only (`--band wide` / `--replay`) | does not fit the 20 MHz filter or USB budget |

The M7 decimator is linear interpolation — cheap enough for the M7, with some distortion at
the band edges. 4-bit samples cap EVM near −18 dB, so low-priority bits fail before
high-priority bits as the link weakens.

## 4. CPU budget on the goggles

Four Cortex-A55 at 1.2 GHz, in-order, 128-bit NEON at ~1 instruction / 2 cycles, ~512 KB
cache. DJI's own programs use ~0.9 core. The receiver is split so no thread needs a whole
core (SCHED_FIFO, under the radio reader), measured at 540p60 from a recording:

| Thread | Work | Priority | CPU |
|---|---|---|---|
| radio reader | USB frames into the ring | FIFO 10 | 0.2 |
| main | 4-bit unpack, DC removal, resample to 17 MS/s (NEON) | FIFO 7 | 0.4 |
| tracker | timing, CFO, FFT (half precision, 8 lanes), pilots | FIFO 6 | 0.8 (0.6 searching) |
| equaliser | channel estimate, cells, data link, frame assembly | FIFO 5 | 0.85 |
| picture | cells → NV12, OSD, badge | normal | 0.85 at 60 fps |

Before the split, one thread did tracker + equaliser + picture: ~4 cores, half the samples
dropped, no lock. Wideband needs ~1.6× and does not keep up when locked.

## 5. Fixes recorded in the alpha

| Area | Before → after |
|---|---|
| Channel table | L5–L8 were 4 MHz low (5506/5543/5580/5617 vs 5510/5547/5584/5621); L4 (5473) missing. One table now, host-checked against fpvDROID |
| 4-bit quantiser | 1–2 octaves too low, −15 dB EVM → −18.5 dB |
| Hook pause | 24-byte reads never reached a pause on a 16-byte grid → empty frames and ring overrun |
| Channel search | ran at 0 dB gain regardless of setting; now counts only hits within 12 dB of the strongest |
| DC offset | 4-bit path never removed LO leakage; acquisition needs the centre carriers empty |
| Antenna | used to switch every millisecond; now picks the strongest on tuning and holds it, re-picks after 3 s without lock |
| CPU | ~4 cores → split threads; no USB overruns or decoder drops while running |

## 6. Status and limits

- **Alpha.** Tested on the host against `fpvDROID`'s synthetic transmitter. A lock on a
  live VTX is explicitly "not yet tested".
- **Narrowband only for live use.** Wideband modes are decoder-supported but outside the
  radio's filter and USB budget.
- **One antenna.** No diversity in the current path.
- **No N3 port.** G3 fw `1600` profile only.
- **Licence boundary.** AGPL-3.0; fpvDROID/kepyur are GPL-2.0. Nothing here can be copied
  into our MIT tree; the measured numbers are engineering input.

## 7. What this changes for OpenDJI

- It is the first public **third-party digital demod** on the goggles' own radio. Our analog
  stack proved the receive path; this proves the same path can carry a non-DJI digital
  waveform.
- It uses the same `VIDEO0` display integration and the same M7 hook pattern we use, which
  is independent confirmation of that architecture.
- It does **not** change the O4/OcuSync picture: HDZero is a different waveform, and the
  mod does not decode DJI video.

## 8. Open questions

- Does a live VTX lock on hardware, and at what SNR?
- Can the 20 MHz capture be widened enough for 720p60, or is the USB link the hard ceiling?
- Is an N3 port possible given the different quiet window and two live chains?
- Can the same M7 hook pattern host a second digital waveform (e.g. ArtLynk) without a
  second radio?
