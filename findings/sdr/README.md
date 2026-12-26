# Receiver research

[All findings](../README.md) · [Receiver software](../../sdr/README.md) · [G2 bench guide](../../docs/guides/g2-analog.md)

Start with [Pigeon](pigeon-zv900-architecture.md) for Goggles 2 or
[Sparrow2](sparrow2-architecture.md) for N3 and Goggles 3.
For measurements, check the device, build and method in the linked report.

## Follow the signal

| Stage | Evidence | Implementation |
|---|---|---|
| Antenna selection | [Paths and gain](antenna-paths-and-combos.md) · [G3 four-antenna study](tinkerglass-4ant-20mhz.md) | [Diversity](../../sdr/rx_diversity.c) |
| IQ capture and DMA | [Capture boundaries](field-aligned-capture.md) · [Tinkerglass transport](tinkerglass-iq-transport.md) | [Sample reader](../../sdr/s2_sdr_daemon.c) |
| Transport | [USB measurements](m7-usb-throughput.md) | [Bulk transfers](../../sdr/usb_bulk.c) |
| FM and CVBS | [Sync and colour](analog-intake-chroma-snr.md) · [CPU budget](cpu-budget-and-fast-path.md) | [Decoder](../../sdr/fm_cvbs_demod.c) |
| Display and recording | [Field cadence](n3-analog-cadence.md) · [DVR design](analog-dvr-design.md) | [Viewer](../../mods/mods/sdr-view/README.md) |

## N3 validation

The [N3 bench](n3-bench.md) separates earlier device replay from the newer
offline decoder tests. The 59.943 fields/s average includes 212 missed deadlines
in 1,799 attempts. The [N3-01H boundary audit](n3-analog-01h.md) explains the
three synthetic DMA-boundary fields as boundary-truncated tails rejected by
the existing qualification rule; the unknown-gap control remains at 56 fields.
The [four-input comparison](n3-quad.csv) uses synthetic data.
A [separate N3 hardware report](third-party-sdr.md#four-chain-reception-and-field-timing)
records four active lanes. Local verification of input independence, antenna
mapping and per-field delivery is still open.

[Regression script](../../sdr/test_n3_ap8.sh) · [Open experiments](poc-backlog.md) · [External designs](third-party-sdr.md)

## Capture and timing

For gaps between captures, start with the [corrected offline test](rx-timing.md#corrected-test20).
Compare the [timing replay](rx-timing.md) with the [field alignment design](field-aligned-capture.md).
The [transient tests](rx-transients.md) cover synchronization within a damaged picture.

| Document | Summary | Status |
|---|---|---|
| [`sdr/rxdfe-and-iq-streaming.md`](rxdfe-and-iq-streaming.md) | Volatile AP hook (`0x00051000`, `usb0bulk10` `27.37 MB/s`), `RXDFE2/3` → `0x50020000` Ch1 DMA → `0x731d8000`, `15.36/30.72/61.44 MSPS` 2×2 MIMO I/Q, Band 4 expansion (`5470.5–5969.5 MHz`), L1C `bw_code` & `g_link_ctx`, zero-copy `CMD_IQ_STREAM_RAW` | ✅ / ⚠️ |
| [`sdr/dump-engine-cfg.md`](dump-engine-cfg.md) | What the dump engine cfg word actually selects: stock writes only `0x00103100` (post) and `0x00130001` (raw); no stride/divider/window register; sweep plan and recovery | ⚠️ static |
| [`sdr/field-aligned-capture.md`](field-aligned-capture.md) | Capture-then-slice V-sync alignment, why arm-after-detection cannot work (1 ms tick vs 15.36 MSPS), timing budget and correlation test | ⚠️ offline |
| [`sdr/n3-0900-static.md`](n3-0900-static.md) | N3 `0900` static layout derivation: dual-word search-hold (`0x73029d70`/`0x73029de4`), clamp `0x73030650`, guarded gain `0x7127da2c` and fail-closed DC `0x731d1ba8`; AP MPU table audit (byte-identical to 1000/1300, non-cacheable, R13 free), quiet-window status, older `0900` L1C/pwr layout and four `pwr.bin` payloads; no-reflash rationale and hardware-only checks | ⚠️ STATIC/HOST; live `0900` D-cache/hold/DC/pwr read optional |

## Antennas and gain

Read the [gain measurements](analog-receive-cycle.md#radio-gain-measurements) alongside the receive cycle.
For clipped samples, see [antenna diversity](clip-diversity.md).

| Document | Summary | Status |
|---|---|---|
| [`sdr/analog-receive-cycle.md`](analog-receive-cycle.md) | `~507 ms` radio receive cycle (period reproduced on G3 fw `1400`: `511/519 ms`, all 4 chains in lockstep), `0x5002005c` DMA-pointer capture stall, gain table at `0x71216180`, dead-phase antenna behaviour | ✅ period / ⚠️ rest external |
| [`sdr/antenna-paths-and-combos.md`](antenna-paths-and-combos.md) | Complete antenna map: 4 single chains, all 6 two-chain pairs x MIMO/DIV/COMBINE, raw mask specs, route interaction, lane mapping, `ant-survey`, live N3 `30/30` + `23/23` and G3 `115/115` matrix cells | ✅ / ✅ |

## Analog video

[Processing budget](cpu-budget-and-fast-path.md) · [Host CPU observations](../firmware/analog-cpu-re.md)

| Document | Summary | Status |
|---|---|---|
| [`sdr/analog-fm-cvbs-and-ui.md`](analog-fm-cvbs-and-ui.md) | `s2_sdr_daemon`, 47-ch scanner, `<100 ms` `DIGITAL ↔ ANALOG`, ODJI UI IPC bridge, freestanding NTSC/PAL FM-CVBS demodulator (noise-gated colour killer, capture-gap line placement, interlace relock, VBI blanking; 11-test host suite), linear-polarization note | ✅ / ⚠️ |
| [`sdr/analog-intake-chroma-snr.md`](analog-intake-chroma-snr.md) | Intake contract (`fm_cvbs_push_*`, gap semantics), real `est_snr_db`, published 30..0 dB degradation curve ([CSV](fm-cvbs-snr-sweep.csv)), progressive chroma (full/2-line/4-line/mono) | ✅ host |
| [`sdr/n3-analog-01h.md`](n3-analog-01h.md) | N3-01H synthetic DMA-boundary explanation (59 continuous vs 56 unknown-gap fields: 3 short boundary tails rejected), per-boundary/QEMU trace, known/unknown-gap sweep, shared per-field trace record, remaining analog hardware rig map | ✅ REPLAY/STATIC (host/QEMU); live pending |
| [`firmware/analog-cpu-re.md`](../firmware/analog-cpu-re.md) | Analog CPU RE: stock CPU pinning (`dji_glasses` CPU3, `dji_media_server` CPU1+2), `sys_perf_monitor`, event-driven EW/compositor, hardware DVR, `dji.media_server` stop, ACPU 1.2 GHz hint, M7 P1/P2/P4, c2d limits | ⚠️ static |

The [G3 measurement at 5865 MHz](analog-intake-chroma-snr.md#12-pal-live-on-g3-timing-path-verified-but-the-source-is-not-a-vtx-2026-12-10)
locked onto the ESP32-C5 noise pattern without recovering a picture.
Check image structure as well as timing when evaluating a new decoder.

## USB throughput

Start with [M7 throughput](m7-usb-throughput.md), then compare the host and device queues.

| Document | Summary | Status |
|---|---|---|
| [`sdr/urb-pool.md`](urb-pool.md) | Ordered depth-N host bulk-IN path (`sdr/usb_bulk.c`): K URBs of S bytes, sequence-ordered reassembly, refill-before-consume, sync fallback; host tests prove ordering/short/failed-URB/fallback; `bench-async` chunk × depth matrix and the 31/67/94 MB/s pool-dependent prediction | ⚠️ host-verified (no hardware yet) |
| [`sdr/usbdev-bulk-pool.md`](usbdev-bulk-pool.md) | **The device-side cap.** The stock `f_bulk` class moves one `0x800`-byte pool element per DMA (`usbd_bulk_init` 0xa458 stores `(0x800,5)` twice; `usbd_bulk_write` 0xab80 loops `min(cap, remaining)`), so 64 KiB is 32 submissions and the saturation is 62.8 µs/element = ~31 MB/s. `CMD_USB_POOL` (id 19) reports the five elements read-only and, in an `ODJI_USB_POOL_WIDEN=1` build, rewrites `buf`/`cap` to widen them; live N3 0900/1000/1300 bench/route runs widened 16384 and reverted | ✅ live N3 bench/route; static device code |
| [`sdr/permissive-sdr-host.md`](permissive-sdr-host.md) | What runtime permissive + a resident host `.ko` can/cannot change for SDR/USB: device pool/ap8/507 ms ceilings, usbfs depth-N baseline, coherent ring/mmap and Bulk Streams hypotheses, SCHED_FIFO/IRQ-affinity vs CPU budget, passive kprobe/usbmon/GPIO/VOP observability checks | ⚠️ static/host + replay; driver/tracing hypotheses |
| [`sdr/n3-sdr-baseline.md`](n3-sdr-baseline.md) | Phase 5 N3 `0900` baseline: live 412-byte `2ca3:1020` runtime descriptors (22 bulk EPs `wMaxPacketSize=1024`, 22 SS companions `MaxStreams=0`/`bMaxBurst=0`), opt-in daemon depth-N async adapter (`--usb-async`, host tests + QEMU CLI smoke + live host16 snapshot: 118 ms/16.5 MB/s/`cpu_usb` 72% with 56 calls, 0 errors/fallbacks; one separate async session stalled), live pool widen (`widen 16384` 96.13–97.79 MB/s `bench-async`, reverted), N3 ap8 `demods8` 4.08–4.32 MB/s, coarse N3 `gate-scan` ~530 ms cycle, live default TX/RX TXDFE write, privileged metrics denied under Enforcing, 5.3 native driver not triggered, live passive `n3_usb_spi_trace` kprobe counters (URB submit/giveback, SPI-slave ~200 Hz cycle, GPIO/VSync zero), clean unload/carrier/stock restore; **N3 `1000` live §9:** volatile LK dump of fw1000 AP/L1C plaintext (AP 316,716 B sum32 `0x97e58c22`; L1C BLLK+L1C2 sum32 `0x9f52c600`), `TARGET_N3_1000` hook profile (true `omc_init` `0x8a0=0x22d91`, packed scan record `0x712863a0..b8`, Band-4 `0x71047430`, 9,181 B initial / 9,185 B quiet-ring hook), bring-up/scan/tune/bw/restore, two fresh-hook host16 daemon sync-vs-async (`8192×8`) pairs (`usb_calls=148..152`, exact `N×1,966,080 B`, `high_water=8`, 0 errors/fallbacks) and forced post-stream synchronous-command stall follow-up (no stall, sync ping OK); **N3 `1000` follow-up §11:** quiet-window probe CONFIRMED (0 changed quiet bytes) with quiet ring enabled, hold/gain/DC layout live-validated, pool-widen hook live (`bench-async` 94.57 MB/s, widened host16 65–70 ms/27.9–30.1 MB/s, reverted), ap8 `demods8` 4.00–4.30 MB/s, fine `gate-scan` median ~510 ms at 58 ms sampling; **N3 `1300` live §10/§13:** radio plaintext byte-identical to 1000, quiet-window CONFIRMED (0/524,288 changed), scan/tune/bw/restore and hold/gain/DC restore (hold exact, checked gain/DC words), quiet-ring `demods8` 4.25–4.38 MB/s, `streamraw` sync 24.21/async 25.32 MB/s, host16 sync/async A/B, forced post-stream stall clean, pool widen 92.73–92.99 MB/s bench / 59–65 ms 29.9–32.9 MB/s route / reverted, `gate-scan` 518 ms Otsu median, and privileged RT/IRQ/xHCI debugfs metrics read as `dji_services` under Enforcing | ✅ live descriptors + passive kprobe + volatile-hook bench + N3 `1000`/`1300` A/B/follow-ups; ⚠️ N3 `0900` repeatable async/stall, N3 `1000` D-cache live validation (N3 `1300` passed 2026-12-25 §14), live TX waveform, N3 `1100` update/SELinux live-closed 2026-12-26; LK/SDR/pwr blocked by no serial; `captures_ok/short/empty` capture-response diagnostics and host-only POC 2.1 TX gate added |
| [`sdr/m7-dcache.md`](m7-dcache.md) | Ring moved out of stock's `HARQRAM0` into the quiet 512 KiB at `0x73340000` (4 subframes = 4 ms at `bw=4` + 32 KiB frame buffer, default on, `-DODJI_RING_QUIET=0` reverts); clean-room M7 write-back D-cache window in MPU `R13` with overlap + core-wide interlocks, default off (`-DODJI_M7_DCACHE=1` + `a3` bit 25 + CCSIDR set/way fix); `quiet_window_probe.py` bench step with a positive control; G3 `1600` quiet-window probes CONFIRMED, fixed D-cache hooks live-validated on `universal`/`wa030`/`wa530` (cached ~4.5–5.0 vs uncached ~3.9–4.3 MB/s), G3 1400 refuses; N3 `1000`/`1300` static AP MPU audit + `M7C_TARGET_N3_1000_1300` + exact 12-entry table fixture/T12 model test; **N3 `1300` live validation 2026-12-25**: exact 16-region MPU/CCR preflight, quiet probe `CONFIRMED`, 8 interleaved pairs uncached 3.83 vs cached 4.64 MB/s median, three 1.5 MiB pairs 4.20–4.32 vs 4.68–4.93 MB/s, clean restore/CCR/R13 checks; active variant anomaly/CP-NVRAM caveat recorded; daemon route/soak and N3 1000 pending | ✅ live 1600 + N3 1300 preflight/A-B; D-cache off by default |

## Radio architecture and telemetry

[Radio service](radio-control-and-telemetry.md#radio-service-observations) · [Research backlog](poc-backlog.md) · [Prior receiver designs](third-party-sdr.md)

| Document | Summary | Status |
|---|---|---|
| [`sdr/pigeon-zv900-architecture.md`](pigeon-zv900-architecture.md) | Goggles 2 (`ZV900`) **Pigeon** die: `2ca3:5002` USB map, `gpio0` → BootROM `2ca3:0040` → `brload` → LK `18d1:d00d`, `IM*H` PRAK/TBIE plaintext (`TZOS/KERN/LRFS/LDTB` + `RTOS/M0IM/X164/X450/X451`), Pigeon DTB/ICC map, `dji_hdvt_gnd` `SDR_AP_CMD_SDR_DEBUG_READ/WRITE`, ADB-off condition, offline reader `tools/pigeon/`; live LK bringup + `getvar` (`eagle-fpga`, `version:0.5`) and recovery | ✅ live + ✅ offline |
| [`sdr/pigeon-sdr-command-map.md`](pigeon-sdr-command-map.md) | Pigeon SDR command map: `0xFEEDFACE` hdvt AP→CP frame, all 27 `SDR_AP_CMD_*` set/id values (debug read 3/0x06, write 3/0x07), `hdvt_sdr_debug_read/write` payloads, DUSS route tables, `dji_amt` `popen(cmdstr)` at `vt_gnd/2`, shared status block, live LK path | ⚠️ static + ✅ LK live |
| [`sdr/sparrow2-architecture.md`](sparrow2-architecture.md) | Internal `2ca3:1020` C5 die, `gpio0` → BootROM `2ca3:0040` → `usbfs` `brload` → LK `18d1:d00d` (`eagle-fpga`), `/dev/ttyS1` 20-cmd console, plaintext decryption of all 6 die images (`1.77 MB`) | ✅ |
| [`sdr/radio-control-and-telemetry.md`](radio-control-and-telemetry.md) | `dji_sdrs_agent` (`0x8e`), `hdvt_gnd` (`0x0e`), `set 0x09` gating (`09/0d`, `09/45`, `09/2c`, `09/55`), WLM (`0xee`), `/dev/ttyS1` telemetry, `S2Whole`, GFSK `1403` RE; Pigeon power-off decoded (`0x0049xx` = `dst_host`+`attrib`, `0x0904` = `vt_air:4`), relay path proven dead on stock | ✅ / ❌ |
| [`sdr/pwr-tables.md`](pwr-tables.md) | `pwr.bin` SDRH format (15 selectable 8192-byte blocks, `-100` sentinel), live N3 1300 block 0 read + volatile `w32batch` write/restore, CP `0x802f` → AP loader → `0x73000000` active-block selection, `share_info[13]`, L1C 1000/1300 10-row/32-record layout, CP/AP consumers, overlap map and open RF blockers | LIVE + STATIC; RF unlock open |

## Sparrow2 build comparisons

[Build inventory](sparrow2-firmware-map.md) · [SCP observations](sparrow2-scp-firmware.md) ·
[Container formats](sparrow2-container-encryption.md) · [Design options](custom-sdr-firmware-options.md)

| Document | Summary | Status |
|---|---|---|
| [`sdr/sparrow2-g3-live-surface-scan.md`](sparrow2-g3-live-surface-scan.md) | Live census of a production G3: firmware rip vs offline corpus (byte-identical), on-unit `SDRH` blobs, host SoC and partition map, security posture, radio-die efuse window behaviour, LK console/fastboot surface | ✅ |
| [`sdr/sparrow2-g3-1600-variants-and-selinux.md`](sparrow2-g3-1600-variants-and-selinux.md) | G3 `01.00.16.00` (`38460`) `za530_pro`/`wm1695` MD5s, verified `wm1695` AP+L1C symbols & Band 4 live tests, stock `plat_sepolicy.cil`/`vendor_sepolicy.cil` path matrix (`su:s0` vs `adbd` vs `dji_services`), stage-dir defaults, `universal`/`wa030`/`wa530` profiles (tune/scan/bw/hold/gain/restore, quiet-window CONFIRMED, fixed D-cache live) and `wm1695` dual-branch hold/gain/DC live verification (2026-12-23) | ✅ live |
| [`sdr/sparrow2-maskrom-and-bootrom.md`](sparrow2-maskrom-and-bootrom.md) | Mask-ROM reachability on `zv902`/`zv300`: `keymgr_get_rom*` proven to be efuse/OTP (`0x48043004/08/18`) + hardware AES, `0x00200000`/`0x08000000` shown to be a bitmask-table artifact, BootROM `2ca3:0040` download-only, live hard-fault matrix, N3 AP System RAM (`00000000-3b9fffff`, 954 MiB) readable read-only via `/dev/fmem` (`/dev/mem` reads `EPERM`) | ✅ static + live |

The [original analysis bundle](../reversing/raw/g3-maskrom/README.md) accompanies the mask-ROM report.


## Related investigations

- [Earlier receiver choices](third-party-sdr.md#earlier-receiver-choices) and [transmit research](tx-path.md)
- [Sparrow2 and Pigeon comparison](sparrow2-dsp-vs-pigeon-ceva.md) and [later DSP verification](../dsp/n3-live-verification.md)

[ELRS research](elrs-tx-research.md) records the separate transmitter investigation.
