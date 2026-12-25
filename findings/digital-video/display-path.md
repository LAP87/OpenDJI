# Getting decoded video onto a headset

[Digital video](README.md) · [Compositor](../mods-and-ui/display-compositor-and-ui.md)

**EXTERNAL** · These timings come from the [display survey](https://github.com/LAP87/OpenDJI/blob/7c8c744/findings/digital-video/display-path.md).
Different measurement endpoints prevent direct ranking.

| Headset and route | Reported time | Measurement boundary |
|---|---:|---|
| G2 / Integra Virtual Flight bridge | ~10–12 ms | Monitor to lens, host OS dependent |
| G3 PC display with KMS and NVENC | ~13–14 ms | Host capture to displayed image |
| G3 output to QuestVisor | ~23 ms | PC arrival to Quest display, reverse direction |

For N3 see the local [PC display module](../../mods/mods/pc-display/README.md).
For G2 see the [VIDEO0 presenter](../../mods/mods/g2-video0/README.md).
Neither source establishes the above external timings on a different headset.

For an external receiver include RF decoding, HDMI capture, encoding, transport,
queueing and presentation. Record the input cadence, distinct displayed frames,
median and tail latency, and dropped frames over the same interval. A nominal
60 Hz panel refresh allows about 16.67 ms between refreshes. Pipeline latency
can exceed that interval even while throughput stays at 60 frames/s.

## Related

[USB host drivers and external modules](usb-host-driver-options.md) surveys the
evidence for external UVC, USB network/serial and Wi-Fi drivers on N3 and G3,
the USB-C host-role and VBUS open questions, and the scope boundary. Generic
N3 host role, external xHCI enumeration and built-in
`cdc_acm`/`cdc_ether`/`rndis_host` bindings are **LIVE** (2026-12-22); UVC
binding/capture, data throughput, external chip drivers, Wi-Fi monitor mode
and G3 host mode remain unverified. External UVC,
HDMI/AVIN and external-receiver routes were temporarily set aside during
internal Sparrow2 analog bring-up so that track stayed focused rather than
permanently barred; they remain valid separate optional tracks
alongside internal Sparrow2 analog reception and the live N3 PC display over
TCP 5572 ([receiver choices](../sdr/third-party-sdr.md#earlier-receiver-choices)).
