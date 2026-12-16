# OpenDJI Findings Index

Master index of verified research on **DJI Goggles N3 (`ZV300`)**, **DJI Goggles 3 (`ZV902`)** and **DJI Goggles 2 (`ZV900`)**.
Status badges: ✅ live-verified on hardware · ⚠️ static RE / host-verified / partial · ❌ disproven (scoped by date & method).

- **Quick lookups:** [`LEXICON.md`](LEXICON.md) (addresses, registers, frames, paths) · [`FINDINGS_LOG.md`](FINDINGS_LOG.md) (chronological ledger) · [`reversing/README.md`](reversing/README.md) (function index across N3 and G3 builds)

---

## 1. Sparrow2 SDR & Analog Reception

[Receiver research](sdr/README.md) covers G2 Pigeon and N3/G3 Sparrow2, from sample capture to analog video.

<details>
<summary>Earlier index entries</summary>

| Document | Summary | Status |
|---|---|---|
| [`sdr/tinkerglass-iq-transport.md`](sdr/tinkerglass-iq-transport.md) | How the Tinkerglass analog mod moves I/Q: usbfs bulk, 128 URBs × 8/16/32 KiB, 1 B/sample phase (8 B/instant for 4 antennas), class pool widened 2→32 KiB gives `31 → 94 MB/s`; decomposition of our 25 MB/s wall into depth-1 host latency + per-transfer cost + ~110 MB/s copy | ⚠️ static (their tree) |
| [`sdr/esp32-c5-test-vtx.md`](sdr/esp32-c5-test-vtx.md) | XIAO ESP32-C5 + `esp-sdr-zephyr` `rfprobe`: built/flashed the app image at `0x2000`, `probe tx paint` test image at `5865 MHz`, received on the G3 SDR at `-42 dBm`; host paint script in `tools/esp-c5-vtx/` | ✅ live |
| [`sdr/rejected-external-routes.md`](sdr/rejected-external-routes.md) | Why external dongles/receivers (`kepyur`, RTL8812BU, OpenVRX, AVIN, paid plugin ecosystems) were rejected in favor of 100% internal Sparrow2 SDR | ❌ (policy) |
| [`sdr/sparrow2-firmware-map.md`](sdr/sparrow2-firmware-map.md) | Static census of all radio images: core set, memory map, per-core module inventory (AP/CP/L1C/L1C2/CP2/DSP/SCP), L1C band table, TXDFE register interface, `pwr.bin` decoding, IPC queues, cross-release identity | ⚠️ |
| [`sdr/tx-path.md`](sdr/tx-path.md) | TXDFE chain end to end (descriptor builder, TX DMA, power tables, FEM enables), the `ODJI_TX_ENABLE` build, and the links that remain unverified | ⚠️ static |

</details>

## 2. Root, SELinux, Recovery & Crypto

[Boot and recovery research](root-and-security/README.md) groups the reports by recovery question and device.

## 3. Mods, Display & Ecosystem

[Display and UI research](mods-and-ui/README.md) covers the compositor and module framework.

<details>
<summary>Earlier index entries</summary>

| Document | Summary | Status |
|---|---|---|
| [`mods-and-ui/ecosystem-comparison.md`](mods-and-ui/ecosystem-comparison.md) | Open tools (E420Z, toolya, natartos, tinkerglass, OpenDJI) compared by target, license and capability | ✅ |
| [`mods-and-ui/analog-ecosystem-and-borrowables.md`](mods-and-ui/analog-ecosystem-and-borrowables.md) | Survey of tinkerglass PR #84, `tinkerglass-upstream` and AnalG3N: architecture, licence boundary, and a ranked list of documentation/features to re-implement clean-room | ⚠️ survey |

</details>

## 4. Protocol & Firmware

[Protocols and USB](protocol/README.md) covers DUML, DUSS and field hosts.

[Firmware and media](firmware/README.md) covers build comparisons, storage and playback.
