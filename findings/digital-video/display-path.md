# Display Path — Getting Other Video Into DJI Goggles

DJI Goggles 2, Integra, Goggles 3 and N3 have **no HDMI input**. External video reaches the
lenses over USB or Wi-Fi, rendered by a DJI mode or a mod. This page maps those paths, the
projects that implement them, and what they mean for HDZero / ArtLynk.

Status key: ✅ live-verified by the project · ⚠️ partial / firmware-specific.

---

## 1. Paths

| Path | Goggles | Stock? | Direction |
|---|---|---|---|
| **Virtual Flight** | G2, Integra | yes | PC → goggles |
| **PC Display** (tinkerglass) | G3 | no, mod | PC → goggles, head pose back |
| **Wireless Streaming** | G3 | yes | PC/phone → goggles over Wi-Fi |
| **USB video out** | G3 | yes | goggles → PC |
| **HDMI capture** | all | external | any HDMI source → PC → goggles |

### 1.1 Virtual Flight (G2 / Integra)

The goggles expose a USB video mode intended for the DJI flight simulator. A host captures
a screen or window, encodes H.264, and sends it over USB; the goggles decode and display it.
No root, no mod, stock firmware.

| Project | Host | Notes |
|---|---|---|
| `Ammaar-Alam/goggles-bridge` | Windows, macOS | 1080p100, median monitor-to-lens ~12 ms (Windows) / ~10 ms (macOS); detects G2 vs Integra |
| `xzandor/G2SimLink` | Apple Silicon macOS | native SwiftUI/ScreenCaptureKit/VideoToolbox; 60/75/90/100 fps |
| `jakub-nev/dji-goggles2-usb-stream` | Windows, Linux reference | window or full desktop; 25 Mbit/s default, ~35 Mbit/s at 100 fps |
| `Lrnoxium/ray-goggles-stream` | Windows | USB for simulators, Wi-Fi for viewing |

G2 decoder constraints recorded by G2SimLink: **1920×1080 point-to-point, 0 B-frames, no
AUD, BT.709, ≤56 KB per frame**. Cable direction matters: use USB-A (host) to USB-C
(goggles), or a one-way OTG C-to-C cable; a plain C-to-C cable lets the goggles take the
host role.

### 1.2 PC Display (Goggles 3, tinkerglass)

The tinkerglass mod adds a *PC Display* entry and a video service on the goggles. The host
sends encoded frames over the mod's USB video interface (`ff/54/03`, WinUSB on Windows) or
`adb forward` / TCP `42420`; head attitude comes back at 100 Hz.

| Project | Role |
|---|---|
| `tinkerglass-org/tinkerglass` | goggles-side mod platform and PC Display bridge |
| `tinkerglass-org/eyepiece-pc` | host capture/encode, head pose → `opentrack`, ~13–14 ms capture-to-shown with KMS + NVENC |

### 1.3 Goggles as a source (the other direction)

| Project | What it does | Latency |
|---|---|---|
| `wllm-rbnt/third-eye` | G3 live H.264 over USB to Linux: HDMI, file, network, command | — |
| `YLabs-FPV/YStreamer` | Raspberry Pi 4: goggles or USB camera → HDMI, browser, RTSP/SRT/RTMP/UDP, recording | — |
| `Nilssonfpv/QuestVisor` | G3 live video to a Meta Quest 3 virtual screen | +23 ms (PC arrival → headset) |
| `AlBozi/goggles-live` | G3/G2 live picture on Windows, record, HDMI out, stream | — |

`third-eye` is the open counterpart to closed streaming products and is a useful reference
for the G3 USB video protocol.

### 1.4 Wireless Streaming (G3)

Stock G3 can stream to a PC over Wi-Fi. `goggles-live` reports ~10 Mbit/s on stock
firmware and ~60 Mbit/s with the Visor mod over USB. Quality and latency are below the
wired Virtual Flight / PC Display paths.

## 2. Latency summary

| Path | Reported |
|---|---|
| G2 Virtual Flight, 1080p100 | ~12 ms Windows, ~10 ms macOS (monitor → lens) |
| G3 PC Display, KMS + NVENC | ~13–14 ms capture → shown |
| QuestVisor (G3 → Quest 3) | ~23 ms PC arrival → headset |
| HDMI capture chain (VRX → capture → PC → goggles) | adds capture + encode + the path above |

These are project-reported, not our measurements.

## 3. HDMI-capture chain for HDZero / ArtLynk

Because the goggles have no HDMI in, the practical way to fly a non-DJI digital system on
them is:

```text
HDZero VRX ──HDMI──► USB HDMI capture ──► PC / RPi ──► Virtual Flight or PC Display ──► goggles
ArtLynk ground unit ──HDMI──┘
```

What you get:

- The external system's picture on the goggles' lenses.
- No DJI OSD, no link control, no recording integration.
- Extra latency from capture + encode + USB.
- A PC or Pi in the middle.

What you do **not** get:

- RF reception by the goggles. The VRX/ground unit still does the radio work.
- Any interaction with DJI's O4 link, channel plan or telemetry.

## 4. Per-goggle support

| Goggle | Virtual Flight | PC Display | Wi-Fi in | USB out |
|---|---|---|---|---|
| Goggles 2 (`ZV900`) | ✅ | — | — | — |
| Goggles Integra (`ZV901`) | ✅ | — | — | — |
| Goggles 3 (`ZV902`) | — | ✅ (tinkerglass) | ✅ | ✅ (`third-eye`) |
| Goggles N3 (`ZV300`) | — | — | — | — |

The N3 has no **publicly documented** display-in path; its stock video modes are DJI-link
only. That is consistent with the N3's locked-down firmware position in
[`../firmware/o3-compat-on-goggles.md`](../firmware/o3-compat-on-goggles.md).

## 5. Caveats

- These paths carry **video only**. None of them makes the goggles a receiver for another
  vendor's RF link.
- Firmware and mode names change between releases; the Virtual Flight entry is a DJI mode,
  not a public API.
- The G3 PC Display path requires the tinkerglass mod; a stock G3 does not expose a generic
  UVC input.
- Latency numbers are per-project and hardware-dependent; treat them as ballpark.
- 4:3 streams are not uniformly supported. QuestVisor records that only 16:9 was tested and
  the one 4:3 stream seen (O4 Pro race mode, 1440×1080) may not start.

## 6. Related

- [`README.md`](README.md) — systems and layers.
- [`hdzero.md`](hdzero.md) — the one RF path that bypasses all of this on G3.
- [`artosyn-artlynk.md`](artosyn-artlynk.md) — the system that needs this path today.
- [`../mods-and-ui/display-compositor-and-ui.md`](../mods-and-ui/display-compositor-and-ui.md) — the goggles' own compositor and `VIDEO0` plane.
