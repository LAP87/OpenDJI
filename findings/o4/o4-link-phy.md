# O4 / O4+ Video-Link PHY

Physical-layer observations for the **OcuSync video link** on O4-generation airframes, from
recorded IQ. This is the video/control link, **not** DroneID — the DroneID broadcast is a
separate waveform documented in [`o4-droneid.md`](o4-droneid.md).

Source: `huangjiansheng321-cloud/dji-drone-ocusync-research` (2026-10-14), independent
MATLAB receivers over anechoic-chamber captures. ⚠️ third-party, example captures only.

---

## 1. Models covered

| Retail | Link generation | Tested airframe |
|---|---|---|
| DJI Air 2S | O3 | `O3/Air2s_data/` |
| DJI Air 3S | O4 | `O4/air3s_data/` |
| DJI Mini 5 Pro | O4+ | `O4+/mini5pro_data/` |

The repo is explicit that these are *working receiver configurations*, not an official
protocol specification, and that a recovered constellation is not a decoded payload.

## 2. PHY parameters

| Parameter | Air 2S (O3) | Air 3S (O4) | Mini 5 Pro (O4+) |
|---|---|---|---|
| Baseband rate | 30.72 MS/s | 30.72 MS/s | 30.72 MS/s |
| FFT size | 2048 | 1024 | 2048 |
| Subcarrier spacing | 15 kHz | 30 kHz | 15 kHz |
| Active subcarriers | −600…+600 | −300…+300 | −600…+600 |
| Active bins (incl. DC) | 1201 | 601 | 1201 |
| ZC structure | dual comb, even/odd branches | single 601-length ZC | 1201-length ZC, multiple positions |
| ZC sequence length | 601 per branch | 601 | 1201 |
| ZC root (in receiver) | estimated per branch | 330 | 232 |
| CP lengths (samples) | 144 / 160 | 72 / 88 | 144 / 160 |
| Constellations recovered | QPSK, 64QAM | QPSK, 64QAM | QPSK, 64QAM |
| Channel estimation | dual-comb + adjacent-subcarrier SFBC/Alamouti | Gold-pilot assisted, decision-directed | multi-ZC, time interpolation |

Machine-readable copy: [`data/o4-phy.csv`](data/o4-phy.csv).

### ZC lengths vs roots

Four sequence lengths are considered across the broader work: **293, 601, 1201, 2399**.
Only 601 and 1201 are implemented. Length is not root, and the same length can use different
roots in different configurations. A ZC length alone is **not** a model identifier.

## 3. Receiver chain

```text
recorded IQ
  → channel search, digital downconversion, resample to 30.72 MS/s
  → ZC reference generation + matched filtering
  → burst detection, OFDM timing, CP analysis, CFO correction
  → reference/pilot-assisted channel estimation and equalisation
  → QPSK / QAM symbol recovery and constellation visualisation
```

No machine-learning classification is used. The waveforms are LTE-like (OFDM, CP, ZC
references, QPSK/QAM) but the repo does not claim 3GPP conformance.

## 4. Dataset format

MATLAB `.mat`, structure `seg`:

| Field | Meaning |
|---|---|
| `seg.iq` | complex IQ, sometimes two-column I/Q |
| `seg.fs` | original SDR acquisition rate |
| `seg.fc` | RF centre frequency, Hz |

Two traps worth recording:

- The receivers resample to 30.72 MS/s; that is a **processing** rate, not `seg.fs`.
- Duration is `numel(iq)/fs`. Some files named `*200ms*` actually hold ~20 ms.

## 5. What this gives us, and what it does not

**Gives us:**

- A concrete per-model starting point for OFDM timing and ZC correlation on O4.
- Evidence that O4 Air 3S uses **30 kHz** spacing with a 1024 FFT, while O4+ Mini 5 Pro
  returns to **15 kHz** with a 2048 FFT — generation is not a single waveform.
- Gold-pilot and multi-reference structures to look for in our own captures.

**Does not give us:**

- Bit-exact framing, FEC, or payload decryption. Constellations are visual recoveries.
- Any statement about the air unit's own TX chain (not exercised in this repo).
- A validated link between these video-link parameters and the goggles' L1C table.

## 6. Relation to our SDR work

Our goggles' L1C band table stops at `bw_code 6` (61.44 MSPS ≈ 40 MHz) while O4 air units
advertise 10/20/40/60/80 MHz modes (see the attack plan §1). The 60/80 MHz modes therefore
imply at least one `bw_code` the goggles' table does not carry. The PHY parameters above are
the receive-side counterpart of that gap: to demodulate a 60/80 MHz O4 link from the goggles
we would need both the extra `bw_code` and a sample path wider than the current 61.44 MSPS
ceiling.

Cross-reference: [`../sdr/rxdfe-and-iq-streaming.md`](../sdr/rxdfe-and-iq-streaming.md),
[`../sdr/sparrow2-firmware-map.md`](../sdr/sparrow2-firmware-map.md).
