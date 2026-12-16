# Sparrow2 SDR & Analog Reception

Category index for findings under `findings/sdr/`. Status badges follow [`findings/README.md`](../README.md).

| Document | Summary | Status |
|---|---|---|
| [`sdr/sparrow2-architecture.md`](sparrow2-architecture.md) | Internal `2ca3:1020` C5 die, `gpio0` → BootROM `2ca3:0040` → `usbfs` `brload` → LK `18d1:d00d` (`eagle-fpga`), `/dev/ttyS1` 20-cmd console, plaintext decryption of all 6 die images (`1.77 MB`) | ✅ |
| [`sdr/pigeon-zv900-architecture.md`](pigeon-zv900-architecture.md) | Goggles 2 (`ZV900`) **Pigeon** die: `2ca3:5002` USB map, `gpio0` → BootROM `2ca3:0040` → `brload` → LK `18d1:d00d`, `IM*H` PRAK/TBIE plaintext (`TZOS/KERN/LRFS/LDTB` + `RTOS/M0IM/X164/X450/X451`), Pigeon DTB/ICC map, `dji_hdvt_gnd` `SDR_AP_CMD_SDR_DEBUG_READ/WRITE`, ADB-off condition, offline reader `tools/pigeon/`; live LK bringup + `getvar` (`eagle-fpga`, `version:0.5`) and recovery | ✅ live + ✅ offline |
| [`sdr/pigeon-sdr-command-map.md`](pigeon-sdr-command-map.md) | Pigeon SDR command map: `0xFEEDFACE` hdvt AP→CP frame, all 27 `SDR_AP_CMD_*` set/id values (debug read 3/0x06, write 3/0x07), `hdvt_sdr_debug_read/write` payloads, DUSS route tables, `dji_amt` `popen(cmdstr)` at `vt_gnd/2`, shared status block, live LK path | ⚠️ static + ✅ LK live |
| [`sdr/rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md) | Volatile AP hook (`0x00051000`, `usb0bulk10` `27.37 MB/s`), `RXDFE2/3` → `0x50020000` Ch1 DMA → `0x731d8000`, `15.36/30.72/61.44 MSPS` 2×2 MIMO I/Q, Band 4 expansion (`5470.5–5969.5 MHz`), L1C `bw_code` & `g_link_ctx`, zero-copy `CMD_IQ_STREAM_RAW` | ✅ / ⚠️ |
| [`sdr/dump-engine-cfg.md`](dump-engine-cfg.md) | What the dump engine cfg word actually selects: stock writes only `0x00103100` (post) and `0x00130001` (raw); no stride/divider/window register; sweep plan and recovery | ⚠️ static |
| [`sdr/field-aligned-capture.md`](field-aligned-capture.md) | Capture-then-slice V-sync alignment, why arm-after-detection cannot work (1 ms tick vs 15.36 MSPS), timing budget and correlation test | ⚠️ offline |
| [`sdr/analog-fm-cvbs-and-ui.md`](analog-fm-cvbs-and-ui.md) | `s2_sdr_daemon`, 47-ch scanner, `<100 ms` `DIGITAL ↔ ANALOG`, ODJI UI IPC bridge, freestanding NTSC/PAL FM-CVBS demodulator (noise-gated colour killer, capture-gap line placement, interlace relock, VBI blanking; 11-test host suite), linear-polarization note | ✅ / ⚠️ |
| [`sdr/analog-intake-chroma-snr.md`](analog-intake-chroma-snr.md) | Intake contract (`fm_cvbs_push_*`, gap semantics), real `est_snr_db`, published 30..0 dB degradation curve ([CSV](fm-cvbs-snr-sweep.csv)), progressive chroma (full/2-line/4-line/mono) | ✅ host |
| [`sdr/tinkerglass-iq-transport.md`](tinkerglass-iq-transport.md) | How the Tinkerglass analog mod moves I/Q: usbfs bulk, 128 URBs × 8/16/32 KiB, 1 B/sample phase (8 B/instant for 4 antennas), class pool widened 2→32 KiB gives `31 → 94 MB/s`; decomposition of our 25 MB/s wall into depth-1 host latency + per-transfer cost + ~110 MB/s copy | ⚠️ static (their tree) |
| [`sdr/urb-pool.md`](urb-pool.md) | Ordered depth-N host bulk-IN path (`sdr/usb_bulk.c`): K URBs of S bytes, sequence-ordered reassembly, refill-before-consume, sync fallback; host tests prove ordering/short/failed-URB/fallback; `bench-async` chunk × depth matrix and the 31/67/94 MB/s pool-dependent prediction | ⚠️ host-verified (no hardware yet) |
| [`sdr/m7-dcache.md`](m7-dcache.md) | Ring moved out of stock's `HARQRAM0` into the quiet 512 KiB at `0x73340000` (4 subframes = 4 ms at `bw=4` + 32 KiB frame buffer, default on, `-DODJI_RING_QUIET=0` reverts); clean-room M7 write-back D-cache window in MPU `R13` with overlap + core-wide interlocks, default off (`-DODJI_M7_DCACHE=1` + `a3` bit 25); `quiet_window_probe.py` bench step with a positive control; G3 refuses | ⚠️ offline (model + probe, no hardware) |
| [`sdr/usbdev-bulk-pool.md`](usbdev-bulk-pool.md) | **The device-side cap.** The stock `f_bulk` class moves one `0x800`-byte pool element per DMA (`usbd_bulk_init` 0xa458 stores `(0x800,5)` twice; `usbd_bulk_write` 0xab80 loops `min(cap, remaining)`), so 64 KiB is 32 submissions and the saturation is 62.8 µs/element = ~31 MB/s. `CMD_USB_POOL` (id 19) reports the five elements read-only and, in an `ODJI_USB_POOL_WIDEN=1` build, rewrites `buf`/`cap` to widen them | ⚠️ static + build; bench plan, no hardware run |
| [`firmware/analog-cpu-re.md`](../firmware/analog-cpu-re.md) | Analog CPU RE: stock CPU pinning (`dji_glasses` CPU3, `dji_media_server` CPU1+2), `sys_perf_monitor`, event-driven EW/compositor, hardware DVR, `dji.media_server` stop, ACPU 1.2 GHz hint, M7 P1/P2/P4, c2d limits | ⚠️ static |
| [`sdr/analog-receive-cycle.md`](analog-receive-cycle.md) | `~507 ms` radio receive cycle (period reproduced on G3 fw `1400`: `511/519 ms`, all 4 chains in lockstep), `0x5002005c` DMA-pointer capture stall, gain table at `0x71216180`, dead-phase antenna behaviour | ✅ period / ⚠️ rest external |
| [`sdr/esp32-c5-test-vtx.md`](esp32-c5-test-vtx.md) | XIAO ESP32-C5 + `esp-sdr-zephyr` `rfprobe`: built/flashed the app image at `0x2000`, `probe tx paint` test image at `5865 MHz`, received on the G3 SDR at `-42 dBm`; host paint script in `tools/esp-c5-vtx/` | ✅ live |
| [`sdr/antenna-paths-and-combos.md`](antenna-paths-and-combos.md) | Complete antenna map: 4 single chains, all 6 two-chain pairs x MIMO/DIV/COMBINE, raw mask specs, route interaction, lane mapping, `ant-survey`, live N3 `30/30` + `23/23` and G3 `115/115` matrix cells | ✅ / ✅ |
| [`sdr/radio-control-and-telemetry.md`](radio-control-and-telemetry.md) | `dji_sdrs_agent` (`0x8e`), `hdvt_gnd` (`0x0e`), `set 0x09` gating (`09/0d`, `09/45`, `09/2c`, `09/55`), WLM (`0xee`), `/dev/ttyS1` telemetry, `S2Whole`, GFSK `1403` RE; Pigeon power-off decoded (`0x0049xx` = `dst_host`+`attrib`, `0x0904` = `vt_air:4`), relay path proven dead on stock | ✅ / ❌ |
| [`sdr/rejected-external-routes.md`](rejected-external-routes.md) | Why external dongles/receivers (`kepyur`, RTL8812BU, OpenVRX, AVIN, paid plugin ecosystems) were rejected in favor of 100% internal Sparrow2 SDR | ❌ (policy) |
| [`sdr/sparrow2-firmware-map.md`](sparrow2-firmware-map.md) | Static census of all radio images: core set, memory map, per-core module inventory (AP/CP/L1C/L1C2/CP2/DSP/SCP), L1C band table, TXDFE register interface, `pwr.bin` decoding, IPC queues, cross-release identity | ⚠️ |
| [`sdr/tx-path.md`](tx-path.md) | TXDFE chain end to end (descriptor builder, TX DMA, power tables, FEM enables), the `ODJI_TX_ENABLE` build, and the links that remain unverified | ⚠️ static |
| [`sdr/sparrow2-maskrom-and-bootrom.md`](sparrow2-maskrom-and-bootrom.md) | Mask-ROM reachability on `zv902`/`zv300`: `keymgr_get_rom*` proven to be efuse/OTP (`0x48043004/08/18`) + hardware AES, `0x00200000`/`0x08000000` shown to be a bitmask-table artifact, BootROM `2ca3:0040` download-only, live hard-fault matrix, AP DRAM (`00000000-3b9fffff`, 954 MiB) readable via `/dev/mem` | ✅ static + live |
| [`sdr/sparrow2-g3-live-surface-scan.md`](sparrow2-g3-live-surface-scan.md) | Live census of a production G3: firmware rip vs offline corpus (byte-identical), on-unit `SDRH` blobs, host SoC and partition map, security posture, radio-die efuse window behaviour, LK console/fastboot surface | ✅ |
| [`sdr/sparrow2-g3-1600-variants-and-selinux.md`](sparrow2-g3-1600-variants-and-selinux.md) | G3 `01.00.16.00` (`38460`) `za530_pro`/`wm1695` MD5s, verified `wm1695` AP+L1C symbols & Band 4 live tests, stock `plat_sepolicy.cil`/`vendor_sepolicy.cil` path matrix (`su:s0` vs `adbd` vs `dji_services`) | ✅ |

## Additional reports

| Document | Summary | Status |
|---|---|---|
| [`elrs-tx-research.md`](elrs-tx-research.md) | ELRS transmit research report (moved from `docs/`). | see document |

## Additional documents

| Document | Summary | Status |
|---|---|---|
| [`custom-sdr-firmware-options.md`](custom-sdr-firmware-options.md) | Custom SDR firmware options. | see document |
| [`fast-gain-in-radio.md`](fast-gain-in-radio.md) | Fast gain in the radio. | see document |
| [`tinkerglass-4ant-20mhz.md`](tinkerglass-4ant-20mhz.md) | Four-antenna 20 MHz analog notes. | see document |
