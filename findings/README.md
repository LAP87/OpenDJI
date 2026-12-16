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

| Document | Summary | Status |
|---|---|---|
| [`mods-and-ui/mod-framework-and-bionic.md`](mods-and-ui/mod-framework-and-bionic.md) | `odji-mods` loader (`flock` crash guard, `0.02` load delta), bionic API 28 `LD_PRELOAD` deadlock rule, render health signal, `aw99703-bl` powersave | ✅ |
| [`mods-and-ui/display-compositor-and-ui.md`](mods-and-ui/display-compositor-and-ui.md) | `libew_gls.so`, `dji_display` (51 `'D'` ioctls), `CompositorPriv`, `analog-menu` v0.3.0 + `sdr-view` + `input-guard`, `buzzer-mute`, 1080p60 OMX PC tunnel | ✅ / ⚠️ |
| [`mods-and-ui/ecosystem-comparison.md`](mods-and-ui/ecosystem-comparison.md) | Open tools (E420Z, toolya, natartos, tinkerglass, OpenDJI) compared by target, license and capability | ✅ |
| [`mods-and-ui/analog-ecosystem-and-borrowables.md`](mods-and-ui/analog-ecosystem-and-borrowables.md) | Survey of tinkerglass PR #84, `tinkerglass-upstream` and AnalG3N: architecture, licence boundary, and a ranked list of documentation/features to re-implement clean-room | ⚠️ survey |

## 4. Protocol & Firmware

| Document | Summary | Status |
|---|---|---|
| [`protocol/duml-and-duss.md`](protocol/duml-and-duss.md) | DUML v1 + iAP2/CAN demux, DUSS `logiid2packid`, service & `mb_route_table` map, `duss_event_shell` (`00/89`→`00/8a`), `setup_usb.sh`, AOA `0x53` | ✅ |
| [`protocol/duml-commands-reference.md`](protocol/duml-commands-reference.md) | 404 DUML commands extracted from DJI Fly 1.21.8 | ✅ |
| [`protocol/otg-host-and-field-control.md`](protocol/otg-host-and-field-control.md) | USB-C dual-role hosting (debugfs `mode`, Type-C/TCPM, VBUS regulator), stock `2ca3:0020` composition (RNDIS + mass storage + DUML), rooted `acm,adb`, radio die `2ca3:1020`, and the `tools/field` controller | ⚠️ host-side |
| [`firmware/zv900-firmware-matrix.md`](firmware/zv900-firmware-matrix.md) | ZV900 (Goggles 2) public firmware catalog: `01.01.0000`–`01.13.0000`, sizes/SHA-256, 01.05 root target, 01.13 module, bench build `10.00.81.84` gap; packages kept off-repo | ✅ downloaded/verified |
| [`firmware/zv900-ghidra-pass.md`](firmware/zv900-ghidra-pass.md) | Full offline Ghidra 12.2 pass over ZV900: 9 host ELFs + 132 Pigeon rootfs ELFs + 6 ARM raw images (147 programs, 139,550 functions), key SDR/DUSS/AMT/boot functions, raw load addresses; DSP `X164/X450/X451` unsupported | ✅ offline |
| [`firmware/zv300-firmware-matrix.md`](firmware/zv300-firmware-matrix.md) | ZV300 `0112`–`1300` SHA-256 catalog (`antirollback=0`), 12-dimension security audit (`otacerts` testkey, `/xbin/su`), `0900→1000` diff, downgrade routes | ✅ |
| [`firmware/decompilation-map.md`](firmware/decompilation-map.md) | ZV300 `0900` 601-ELF inventory (`335,189` functions), subsystem map, `wlm_cfg.json` & `disp_agent` glue | ✅ |
