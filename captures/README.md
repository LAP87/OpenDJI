# Captures — raw I/Q from the Goggles 3 Sparrow2 for offline (VTX-less) testing

Raw I/Q recorded over the `usb0bulk10` pipe (`2ca3:1020`, iface 10) with the AP hook
streaming the RXDFE dump ring, then `adb pull`ed to the PC. Purpose: run the decoders
(ap8 `demods8`, host16raw, `fm_cvbs`) offline without a live VTX.

Capture tool: `sdr/s2_usb3_ctl streamraw <total> <ant> <bw> <tap> <out> async <chunk> <depth>`
(NOT `s2_usb_bench` — that tool wedges the endpoint; see m7-usb-throughput §12).

---

## `cap_vtx_5658_iq16.bin`

| | |
|---|---|
| Recorded | 2026-12-15, Goggles 3 `e3t_zv902` build `38460`, SN `753XM747026X2U` |
| Source | analog VTX, Raceband 1 = 5658 MHz, tuned `nf=0x9a8` (locked) |
| Route | host16raw (`CMD_IQ_STREAM_RAW`), `bw=4` (15.36 M), `tap=1` (post-filter), `ant=0x08` (single RXDFE chain 3) |
| Capture | `async 8192 32` (chunk 8 KiB, depth 32) |
| Size | 74,040,704 B = **9,255,088 samples** |
| Requested vs delivered | asked 128 MiB, got 70.6 MiB (`rc=-1`, stream ended early; hook survived) |
| RXDFE signal at capture time | chain rms ~18–19 k (strong); I/Q amplitude mean ~1050 (≈3 % of full scale) |

### Sample format — dual-IQ16, 8 bytes per sample

The dump engine always writes the **dual-lane** layout, even for a single-chain capture:

```
byte  0..1 : I   int16  little-endian   (lane 0 — the captured chain, real data)
byte  2..3 : Q   int16  little-endian   (lane 0)
byte  4..7 : 00 00 00 00               (lane 1 — dead for a single-chain capture)
```

Verified across all 9,255,088 samples: the lane-1 word is zero in **100 %** of them
(a pair capture, `ant=0x03`-style, would fill lane 1 too).

**To decode:** stride 8 bytes and read `int16 I, int16 Q` from bytes `[0:4]`; ignore
`[4:8]`. Reading it as plain 4-byte IQ16 instead yields alternating real/zero samples
(half the words are the dead lane) and will decode at half rate with gaps.

```python
import struct
d = open('cap_vtx_5658_iq16.bin','rb').read()
iq = [struct.unpack('<hh', d[s*8:s*8+4]) for s in range(len(d)//8)]  # [(I,Q), ...]
```

### Caveats — read before trusting a decode

- **Decimated / possibly discontinuous.** The host drained at ~9.3 MB/s over ~8 s while
  the bw=4 DFE produces far faster, so the quiet ring (480 KiB) overflowed and the hook's
  `avail > 3/4 ring` skip dropped most of the DFE output. ~10.7 % of consecutive sample
  boundaries show a >1 rad phase step. Some of that is ring-skip discontinuity; some is
  **phase wrap** from the wide analog-FM deviation (±MHz-scale deviation at a ~7.68–15.36
  Msps I/Q rate pushes instantaneous dphi past π, which `atan2` wraps). Treat the
  **timebase as approximate** — confirm against the decoder's line/field lock, not wall clock.
- **Amplitude is not constant** (mean ~1050, stdev ~780, max ~2895). Expected for a real
  (noisy, fading) analog capture, but it is *not* a clean constant-envelope reference.
- **Carrier offset.** Mean dphi ≈ −0.23 rad/sample implies a sizeable carrier offset at
  the assumed I/Q rate; verify the VTX is exactly on 5658 MHz and the tune is centred
  before judging demod quality.
- This is a **single-chain** capture (chain 3). For an MRC / two-lane reference, re-capture
  with a pair (`ant=0x03` or `0x09`, corr ~840 in the survey) so both lanes carry data.

### Re-capture options (if a cleaner reference is needed)

- **Lower decimation:** `bw=3` (7.68 M) halves the DFE rate so the host drain keeps up
  better; trade-off is half the I/Q bandwidth.
- **Guaranteed-continuous short snapshot:** the one-shot capture path
  (`CMD_IQ_CAPTURE` / `run_iq_capture`, ~1.95 MiB max) snapshots the ring without the
  streaming skip logic — clean but short (~0.1–0.25 s).
- **Two-lane MRC reference:** `ant=0x09` (chains 0+3), pair corr ~836.
- Keep each `streamraw` total ≤ ~64 MiB; the 128 MiB run ended early (`rc=-1`).