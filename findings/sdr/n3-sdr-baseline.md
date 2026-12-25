# N3 SDR baseline, runtime USB descriptors and passive kprobe observability (Phase 5)

[SDR](README.md) · [Permissive SDR host](permissive-sdr-host.md) · [N3 bench](n3-bench.md) · [N3 analog cadence](n3-analog-cadence.md) · [N3 USB host/OTG baseline](../digital-video/n3-usb-host-otg-baseline.md)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, fw `01.00.0900`, build `29024`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024`, stock Enforcing slot 2, boot_id `1f995947-2f49-4a4a-9ddc-471357b85a5f` |
| Date | 2026-12-22 (descriptor/offline), 2026-12-23 00:0x CET (passive tracer window), 2026-12-23 07:5x–08:05 CET (approved volatile-hook bench) |
| Method | **LIVE** read-only root-ADB (`adb -t 13`, `su:s0`) sysfs/descriptor/SPI/GPIO/CPUfreq census; **LIVE** passive GPL v2 kprobe module on stock Enforcing via the labelled ext4 carrier; **LIVE** approved stock volatile-hook bench (`s2_ap_bringup.py --allow-size-mismatch --stage-dir /data/local/tmp/odji`, default TX/RX hook and pool-widen hook, `ODJI_PROFILE=1` daemon sync vs `--usb-async`, `s2_usb3_ctl` pool/bench/demods8, daemon `gate-scan`); **STATIC** code/export analysis of `s2_sdr_daemon`, `s2_usb3_ctl`, `usb_bulk`/`usb_async`, `s2_ap_hook`, `s2_ap_bringup`; **HOST-TEST** fake-ioctl/QEMU tests of the opt-in daemon async adapter; existing 2026-12-22 SD-OS profile data reused as **LIVE SD-OS**. Staging was limited to `/data/local/tmp/odji` and removed; no `/system`, vendor-slice, RPMB/OTP/efuse or persistent changes. |
| Evidence | **LIVE** N3 runtime USB descriptors, SPI/GPIO/CPU state, passive kprobe counters, TX/RX TXDFE write, daemon sync-vs-async snapshots, pool widen bench, N3 `demods8` ap8 rate, coarse N3 `gate-scan` cycle; **LIVE N3 `1000`** fw1000 AP/L1C plaintext dump, volatile-hook bring-up/scan/tune/bw/restore, two fresh-hook daemon host16 sync-vs-async pairs and forced post-stream synchronous-command stall follow-up (§9); quiet-window probe, quiet-ring streaming, hold/gain/DC layout, pool-widen hook/bench/live route, ap8 `demods8` and fine `gate-scan` (§11); **LIVE N3 `1300`** radio plaintext parity/active pwr block (§10), strict 1300 bring-up/parity, quiet-window probe, hold/gain/DC restore (hold branch/clamp exact, checked gain/DC words), quiet-ring streaming/`demods8`, four fresh-hook host16 sync/async arms, forced post-stream stall follow-up, pool widen/revert, widened route, gate-scan cadence and `dji_services` privileged RT/IRQ/xHCI debugfs metrics under Enforcing (§13); **STATIC/HOST-TEST** daemon/pool/stream analysis, opt-in async adapter, post-stream sync-after-async drain tests and TX-path/gate mapping; **OPEN** N3 `0900` repeatable controlled daemon A/B and live post-stream USB stall root cause, N3 `1000`/`1300` D-cache, live TX waveform, N3 `1100` live validation |

## 1. Runtime USB descriptors of `2ca3:1020` (LIVE)

On stock N3 (`adb -t 13`, root ADB, read-only) the internal radio is `/sys/bus/usb/devices/2-1`, path `.../soc/f0000000.ahb/f9000000.usb/xhci-hcd.1.auto/usb2/2-1`: `2ca3:1020`, `bcdUSB=0310`, `bcdDevice=0404`, `bDeviceClass=ef/02/01`, `bNumConfigurations=1`, `bNumInterfaces=11`, `speed=5000` (`usb2` root hub `5000`, `usb1` `480`), `urbnum=160828` at capture.

The raw `/sys/bus/usb/devices/2-1/descriptors` blob is **412 bytes**, SHA-256 `4c1087d8c520d3caffda118d4b00fe1619519feef7b500fce5602cf84b9a4e85` (fixture: [`tools/field/tests/fixtures/n3_2ca3_1020_descriptors.hex`](../../tools/field/tests/fixtures/n3_2ca3_1020_descriptors.hex), parser [`tools/field/usb_descriptor_parse.py`](../../tools/field/usb_descriptor_parse.py), 7 host tests).

- Configuration descriptor: `wTotalLength=394`, `bNumInterfaces=11`, `bConfigurationValue=1`, `bmAttributes=0x80`, `bMaxPower=1` (8 mA in USB3 units).
- 11 interfaces, all alternate 0, each `bNumEndpoints=2`, class `ff/43/01`; all 22 endpoints are **bulk** (`bmAttributes=0x02`), `wMaxPacketSize=0x0400` (**1024**), `bInterval=0`.
- Endpoint pairs per interface: `0:01/81, 1:02/82, 2:03/83, 3:84/04, 4:05/85, 5:06/86, 6:07/87, 7:08/88, 8:09/89, 9:0a/8a, 10:0b/8b`. Interface 10 is the free candidate pair `0x0b` OUT / `0x8b` IN.
- **Every endpoint has a SuperSpeed endpoint companion** (`06 30 00 00 00 00`): `bMaxBurst=0`, `bmAttributes=0x00`, `wBytesPerInterval=0`. Per `include/uapi/linux/usb/ch9.h` `usb_ss_max_streams()`, `bmAttributes & 0x1f == 0` means **0 streams**; Bulk Streams are not advertised by the runtime device.
- Driver bindings: interfaces **4, 7, 8, 9 are held by `usbfs`** (the `dji_sdrs_agent`/bulk paths); interfaces **0, 1, 2, 3, 5, 6, 10 are unbound**; iface 10 has no driver symlink.
- `/sys/kernel/debug/usb` exists but is not listable from `su:s0` under Enforcing; xHCI stream capability is not exposed via sysfs and was not probed through debugfs.

This **corrects** earlier statements in [permissive-sdr-host.md](permissive-sdr-host.md), [usbdev-bulk-pool.md](usbdev-bulk-pool.md), [urb-pool.md](urb-pool.md) and [m7-usb-throughput.md](m7-usb-throughput.md) that the runtime descriptor advertises `wMaxPacketSize=512` and lacks a companion descriptor. The static firmware DWC3 endpoint synthesis at `0x376cc` writes 512 and the static `max_streams=15` field is not what the host sees; the reason for the static-512/runtime-1024 discrepancy is unresolved, while the live runtime descriptor is authoritative for the host. **Bulk Streams are DISPROVEN as a current device capability** (`MaxStreams=0`, `bMaxBurst=0`), so a host Bulk Streams driver cannot be justified now.

## 2. Phase 5.1 existing measurements and gap

### 2.1 Daemon vs bench depth-N async

- **Before the Phase 5.1 integration, `sdr/s2_sdr_daemon.c` had no depth-N async path**: it defined only `USBDEVFS_BULK`/`CLAIMINTERFACE`/`RELEASEINTERFACE`; `bulk_xfer()` is one blocking ioctl, `bulk_read_exact()` loops in ≤64 KiB chunks, and `receive_ap8()` was serial. **Now host-verified opt-in integration** adds `sdr/usb_async.c/.h` and `--usb-async` for large bulk-IN payloads while leaving default synchronous behavior and progressive AP8 unchanged; see §7 below.
- Depth-N async in the bench/tool path: `sdr/usb_bulk.c`/`usb_bulk.h` (`usb_bulk_stream`, 98 host checks in `sdr/test_usb_bulk.c`), `sdr/s2_usb3_ctl.c` `async_submit/reap/cancel`, enabled by `s2_usb3_ctl bench-async [addr_hex] [bytes_hex] [chunk_dec] [depth_dec]` (defaults `0x731d8000 0x800000 8192 8`) and `streamraw ... async [chunk] [depth]`; `demods8` is synchronous-only.

### 2.2 Live N3 measurements already in repo

- **Stock depth-N usbfs** (N3 `0900`/29024, 2026-12-12, `bench-async` 8 MiB from `0x731d8000`, daemon stopped): 8 KiB depth 1/8/16/32 = **11.0 / 29.5 / 28.8 / 32.6 MiB/s**; 16 KiB d16 = 30.3; 32 KiB d8/d16 = 30.4/30.1; 64 KiB d1/d8 = 8.9/28.4. Depth ≥8 saturates the stock 5×2 KiB device pool at ~30–34 MB/s ([urb-pool](urb-pool.md) §5).
- **N3 SD-OS live route profile** (2026-12-22, F4 5800 MHz, `window=1,966,080`, `ODJI_PROFILE=1`, `host16` route): 22 frames / ~8.15 s = ~2.70 fps, `loop_ms=144–145`, `in_mbps=13.5`, `cpu_busy=78%` (`cpu_usb=70%`, `cpu_demod=8%`, `cpu_canvas=0%`), `/proc` CPU 34.3%; `host8` stalled in `D` (`free_wraps +18`); `ap8` row was a transient route switch (`loop_ms=1133`, `in_mbps=1.4`, `ap8_commands=0`) and is **not** an ap8 ceiling ([n3-analog-cadence](n3-analog-cadence.md)).
- **CPU clocks** live stock read-only: CPUs 0–3 online, governor `userspace`, `scaling_setspeed`/`scaling_cur_freq`/`cpuinfo_cur_freq` = **1,200,000 kHz**, min 200 MHz, max 1.2 GHz, driver `cpufreq-dt`, transition latency 200,000 ns.
- **G3-only measurements**: pool widen 44–59 MB/s (bare pipe 91–94) on G3 1600; ap8 4.27/4.44 MB/s and arithmetic-stub 4.3–4.9 MB/s on G3; ~507 ms L1C2 cycle on G3 1400/1600; none of these are N3 `0900` measurements.
- **N3 live volatile-hook bench** (2026-12-23 07:5x–08:05 CET, stock Enforcing slot 2, boot_id `1f995947…`, default TX/RX hook 9,121 B and pool-widen hook 9,621 B; full tables and cleanup in §8): host16 daemon sync 122–127 ms loop / 15.3–16.0 MB/s / `cpu_usb` 83–86% vs async (`8192×8`) 118 ms / 16.5 MB/s / `cpu_usb` 72%, 56 streams, 110,100,480 B, `usb_high_water=8`, `usb_errors=0`, `usb_fallbacks=0`; a separate async session stalled after one stream at the next synchronous USB command (open reliability issue). Pool widen 16384 raised `bench-async` 8 MiB from 31.84 to 96.13 MB/s (chunk 8192) and 97.79 MB/s (chunk 16384), revert restored 2 KiB / 5 elements. N3 `demods8` ap8 was 4.08–4.10 MB/s at 1.5 MiB and 4.32 MB/s at 512 KiB. `gate-scan` 150 samples/19.5 s estimated an N3 high-burst cycle of ~530 ms (median inter-cluster ~538 ms, sampling 97–192 ms), distinct from the G3 ~507 ms figure. Default TX/RX hook accepted `w32 0x52080000 = 0xc4680000` → `rb=0xc4680000`; no live TX waveform was radiated.

### 2.3 Still missing / open after the active bench

- **Privileged RT/IRQ/debugfs metrics** remained denied to root ADB `su:s0` on N3 `0900` under stock Enforcing: `/proc/sys/kernel/sched_rt_runtime_us`, `sched_rt_period_us`, `/proc/interrupts`, `/sys/kernel/debug/rtmon`, `/sys/kernel/debug/offcpu_trace` and `runcon u:r:dji_services:s0` failed with permission denied; readable RT knobs were `sched_rt_latency_limit=15`, `sched_rt_pull_count=0`, `sched_rt_push_count=10`, `sched_rt_thro_sig=37`. `CONFIG_RT_MON`, `CONFIG_RT_THROTTLE_MON`, `CONFIG_OFFCPU_TRACE`, `CONFIG_LTCMON` are built in; `CONFIG_RT_GROUP_SCHED` is absent (global RT tunables remain). **N3 `1300` closed the read gap without runtime permissive (LIVE, 2026-12-25, §13):** a temporary stock `sys_perf` `dji_services` shell under Enforcing read `sched_rt_runtime_us=950000`/`sched_rt_period_us=1000000`, `/proc/interrupts` (IRQ12 xhci affinity `0-3`, all observed on CPU0), `/proc/softirqs`, `/proc/stat`, `/proc/modules`/`/proc/iomem`, debugfs `rtmon`/`offcpu_trace` configs and xHCI debugfs register dumps (`HCCPARAMS1=0x0220fe6c`, `MaxPSASize=0xf` host stream-array capability vs device `MaxStreams=0`).
- **Repeatable daemon async A/B and USB stability**: one 8 s async session completed 56 streams cleanly; another advanced one stream and then stalled with the daemon in `D` at `usb_start_wait_urb` on the following synchronous command after the hook stopped answering. The hook was re-brought-up; a controlled repeated A/B (identical fresh hook, signal, canvas/state equality, chunk/depth sweep) is still open. Host regression tests now assert the adapter's success path drains every kernel-owned URB (out-of-order live `8192×8` / `1,966,080 B` shape), a synchronous bulk transfer after the stream sees no active URB and preserves byte offset, consecutive streams accumulate stats, and a status-0/actual-0 completion is topped up; these rule out a host success-path URB leak in the fake backend but do not reproduce the live device-side stop. The old failing status (`usb_calls=1`, `frames=47`, `dma_ptr=0`, `video_sticky=1`) is consistent with later zero-length captures being treated as successful `-110` frames while the DMA was dead, rather than a host async leak; the exact hook/device trigger still needs a repeatable fresh-hook A/B with USB trace.
- **N3 `1000` SDR/async A/B and follow-ups (LIVE, 2026-12-23, §9–§11):** the stock N3 `1000`/32056 unit has a distinct radio image set (`za530_lite` `ap.img=317344 B` md5 `9c06b4b1…`, `l1c.img=647072 B` md5 `ceb95f5d…`) and L1C build. A live LK dump yielded valid AP/L1C plaintext (`sum32` `0x97e58c22` / `0x9f52c600`), enabling a verified `TARGET_N3_1000` hook profile (true `omc_init` `0x8a0=0x22d91`; G3 1400-style packed scan record `0x712863a0..b8`; `L1C_RF_CUR_NF=0x7124888c` low16; Band-4 check `0x71047430`). Live bring-up needed no `--allow-size-mismatch`; two fresh-hook interleaved host16 pairs ran sync and `--usb-async` cleanly (`usb_calls=148..152`, exact `N×1,966,080 B`, `high_water=8`, 0 errors/fallbacks, `captures_short/empty=0`), and the forced post-stream synchronous-command stall follow-up did not reproduce the N3 `0900` stall. Follow-ups (§11): 30-sample quiet-window probe CONFIRMED (0 changed quiet bytes, moving HARQRAM0), quiet ring enabled by default with live streaming validation (`dump_dst=0x73340000`), hold/gain/DC layout derived and live-validated (`hold on/off`, `gain 44 slowdc`/`gain stock`, exact restore), `ODJI_USB_POOL_WIDEN=1` N3 1000 hook with live `bench-async` 94.57 MB/s and widened host16 route 65–70 ms/27.9–30.1 MB/s, ap8 `demods8` 4.00–4.30 MB/s, and fine `gate-scan` median cycle ~510 ms at 58 ms sampling. Evidence: `/home/lenny/.opendji-safe/n3-1000-live-20261223/{lk-preflight,ap-l1c-dump,sdr-async-ab-20261223,followups-20261223}/`; earlier dry-run: `/home/lenny/.opendji-safe/n3-1000-live-20261223/logs/n3-1000-s2-bringup-dryrun.txt`.
- **N3 `1300` SDR parity and metrics (LIVE, 2026-12-25, §13):** the shared `TARGET_N3_1000` hook on `1300`/38448 passed strict bring-up, scan/tune/bw/restore, hold/gain/DC restore (hold branch/clamp exact, checked gain/DC words), quiet-window CONFIRMED (0/524,288 quiet bytes), quiet-ring streaming and `demods8` 4.25–4.38 MB/s, four host16 sync/async arms (sync 148/140 captures; async-1/2 `usb_calls` 140/152 at 17 s, exact `N×1,966,080 B`, 0 errors/fallbacks), forced post-stream digital-toggle follow-up (4→7→28→31, clean), pool widen/revert (sync 92.73 / async 92.99 MB/s; widened live route 59–65 ms/29.9–32.9 MB/s), `gate-scan 200` (Otsu median 518 ms, high-burst cluster median 510 ms), and privileged `dji_services` RT/IRQ/xHCI debugfs metrics under Enforcing. Evidence: `/home/lenny/.opendji-safe/n3-reground-20261225/1300-live/`.
- **Live TX waveform (POC 2.1)**: default hook TXDFE write was accepted and read back; TX descriptor/DMA/power-table bring-up and any radiation test remain unexercised. N3 `1000` L1C/L1C2 TX mapping is static (`+0x280` BLLK shift, L1C2 TX block, `pwr.bin` 123,248 B `a3b6ba7e…`) and the host-only fail-closed gate (`tools/field/n3_tx_poc21_gate.py`, targets `n3-0900`/`n3-1000`/`g3-1400`/`g3-1600`), shared guard header/test (`sdr/s2_write_guard.h`, `sdr/test_tx_guard.c`) and offline blockers are documented in [tx-path.md](tx-path.md); no TX command exists and no radiation was attempted.
- **N3 pool widen live route / finer cycle sampling**: N3 `1000`/`1300` now have widened live `host16` route measurements (§11/§13) and finer 55–58 ms-sampled `gate-scan` cadence (median ~510–518 ms, cluster ~510 ms; §11/§13); the N3 `0900` coarse ~530–538 ms estimate remains less resolved, and widened pool must always be reverted before bring-up stop/restart.
- **UVC/VBUS/data and missing-chip items** from Phase 4.3 remain separate bench items; TXDFE is writable and CP/TX release `0x50013150..0x5001315f` stays guarded in every build.

## 3. Phase 5.3 decision: native bulk-IN module NOT triggered

The conditional native host `.ko` for `2ca3:1020` iface 10 is **not built**:

1. Existing usbfs depth-N already saturates the device-side 5×2 KiB pool at ~30–34 MB/s on N3; live pool widen 16384 on N3 reached 96.13–97.79 MB/s in `bench-async` (8 MiB, depth 8), showing the device element size was the cap and a host driver cannot lift it.
2. Live daemon async (`--usb-async`, 8192×8, host16) completed 56 streams / 110,100,480 B with `usb_high_water=8`, `usb_errors=0`, `usb_fallbacks=0`, reported 118 ms loop / 16.5 MB/s / `cpu_usb` 72% vs sync 122–127 ms / 15.3–16.0 MB/s / `cpu_usb` 83–86%; a separate async session exposed a post-stream USB stall, so a remaining host-USB driver benefit and the stall cause are not established.
3. The Bulk Streams branch is **false** in live descriptors: every SS companion advertises `bMaxStreams=0`/`bMaxBurst=0` and all bulk endpoints `wMaxPacketSize=1024`; `usbfs` cannot submit streams and `usb_alloc_streams` is GPL-only.
4. N3/G3 ap8 ceilings (~4.1–4.4 MB/s; N3 live 4.08–4.32 MB/s), N3 ~530 ms coarse cycle and the 916 ms/1001 ms replay CPU-budget deficit are not host-USB-driver solvable; a GPL v2 module carrying GPL-only USB exports adds crash/recovery/ABI risk for unproven gain.

Re-open 5.3 only if a repeatable controlled daemon depth-N async A/B shows meaningful remaining CPU/jitter over usbfs after fixing the post-stream stall, or runtime descriptors are changed to advertise streams and a host xHCI stream capability is confirmed.

## 4. SPI / GPIO / timing read-only surface

- SPI: `spi1.0` (`spi@f802b000/master_nrf52810_rx@0`, modalias `spi:wl-nrf52810-master`) is bound to driver `dji,wl-nrf52810-master` (`spi_nrf52810_rx`, live coresize 24576, srcversion `95C8E75F1D2294FE00010BE`). Modules `spi_slave_nrf52810_rx` (live, refcnt 2, coresize 290816, srcversion `312F50CCE780AB6C240FCEB`, no params), `spi_slave_core` and `spi_slave_syns` are loaded; `spi-dw-slave` bound at `f8048000.spi_slave`. `/proc/modules` and debugfs are denied to `su:s0` under Enforcing; module state was read from `/sys/module/*`.
- GPIO sysfs exports read-only: `gpio0=out/1`, `gpio56=out/1`, `gpio83=out/1`, `gpio91=out/0`, `gpio93=out/1`, `gpio96=out/1`, `gpio99=out/1` (active_low=0, edge=none); chips `gpiochip0..3` bases 0/32/64/96. The read-only census made no exports/unexports or value writes; the approved volatile-hook bench later used `s2_ap_bringup.py` GPIO0 reset and `odji_analog_start.sh --stop` restore (GPIO0 back to `1`); GPIO 96/99 were not touched.
- Access: `/proc/sys/kernel/sched_rt_runtime_us`, `sched_rt_period_us`, `/proc/interrupts`, `/proc/stat`, `/proc/uptime`, `/proc/config.gz`, `/sys/kernel/debug/*` (usb/rtmon/offcpu_trace) are denied to root ADB `su:s0` under Enforcing; those need `dji_services` context or permissive for later observation. `unrd` counters/slots remain baseline (`crash_counter=0`, etc.).

## 5. Phase 5.2 passive kprobe observability (LIVE)

[`tools/kernel/n3_usb_spi_trace.c`](../../tools/kernel/n3_usb_spi_trace.c) + [`n3_usb_spi_trace_symvers.txt`](../../tools/kernel/n3_usb_spi_trace_symvers.txt) + [`test_n3_usb_spi_trace.py`](../../tools/kernel/test_n3_usb_spi_trace.py) (7 host tests): GPL v2, raw spinlock, 256-entry ring, `/proc/n3_usb_spi_trace` `0444`. Handlers only timestamp and read scalar fields; no target function is called, no USB/SPI/GPIO/display state is touched, and no MMIO/debugfs/sysfs write exists. Required probes: `usb_submit_urb`, `usb_hcd_giveback_urb` (filter `2ca3:1020`), `spislave_sync_xfer`, `dw_slave_irq`, `dji_display_wait_vsync`, and four `gpiod_set_*` setters filtered by cached `gpio_to_desc(0/96/99)` pointers. Best-effort optional probes: `dma_rx_done_irq_rear`, `spislave_nrf52810_{irq,write,read,ioctl}`.

Live run (2026-12-23 00:0x CET, stock N3 `0900`/29024, `dji_services` Enforcing, labelled ext4 carrier, `insmod_rc=0`, module 19,728 B SHA-256 `23c7f589245022f8ed0d9037c423f3ce906f0d5a2972cd1aa93492a4168c0c62`, carrier image `ab0aee48aaa992ec3931df244f8ae4bf387526029728ffec2b8a975bf698b6a0`):

- All **9 required probes** resolved with exact address `match=1`: `usb_submit_urb` `0xffffffc010624bfc`, `usb_hcd_giveback_urb` `0xffffffc0106220b0`, `spislave_sync_xfer` `0xffffffc0105f9ea0`, `dw_slave_irq` `0xffffffc0105fada0`, `dji_display_wait_vsync` `0xffffffc0104417f8`, `gpiod_set_value_cansleep` `0xffffffc01040e480`, `gpiod_set_value` `0xffffffc01040e620`, `gpiod_set_raw_value_cansleep` `0xffffffc01040e6e0`, `gpiod_set_raw_value` `0xffffffc01040ecfc`. **All 5 optional module-local probes resolved** (`dma_rx_done_irq_rear` `0xffffffc008b3a364`, `spislave_nrf52810_irq` `0xffffffc008b3a000`, `_write` `0xffffffc008b3b118`, `_read` `0xffffffc008b3ada8`, `_ioctl` `0xffffffc008b3b3b4`); `gpio_ready=3`.
- `/proc/n3_usb_spi_trace` snapshots (about 1 s / +2 s / +2 s after load; ring shows last 256 of all events, counters saturate only at u64 max):

| Snapshot | total | usb_submit | usb_giveback | spislave_sync | dw_slave_irq | vsync_wait | gpio_set | opt_local | `2-1/urbnum` |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| pre-load | — | — | — | — | — | — | — | — | `393315` |
| proc_1 (≈1 s) | `1988` | `425` | `423` | `588` | `0` | `0` | `0` | `552` | `393757` |
| proc_2 (+2 s) | `4857` | `1016` | `1014` | `1430` | `0` | `0` | `0` | `1397` | `394346` |
| proc_3 (+2 s) | `7754` | `1621` | `1619` | `2272` | `0` | `0` | `0` | `2242` | `394952` |

- USB cross-check: snapshot deltas `usb_submit` **+591 / +605** vs `2-1/urbnum` **+589 / +606** (≈1–2 boundary events), submit≈giveback (2 in flight), ~**295–302 submits/s**. Ring sample for `2ca3:1020`: ep8 IN bulk `len=12288` dominant (`actual` median 4042–4044, range 4000–4088), ep5 small control OUT/IN (`len` 13/14/29/103) and ep5 IN `len=65536` with `actual` 14–24, occasional ep9/ep10 IN `len=65536` `actual=0` `status=-2` (`ENOENT`, unlinked URBs). Interface mapping from §1: ep8 IN = iface 7 (usbfs), ep5 = iface 4 (usbfs), ep9 IN = iface 8 (usbfs), ep10 IN = iface 9 (usbfs); iface 10 (`0x0b`/`0x8b`) was not bound and saw no events.
- SPI slave: `spislave_sync_xfer` **~421 calls/s** (`detail=0/1` pairs), `opt_local` **~422/s**. Ring shows a repeating order each ~**5.00–5.01 ms** (range 4.33–5.64 ms, ≈**200 Hz**): `dma_rx_done_irq_rear` (`detail=0`) → `spislave_sync_xfer(flag 0)` → `spislave_sync_xfer(flag 1)` → `spislave_nrf52810_read` (`detail=3`); `spislave_nrf52810_write` (`detail=2`) appeared once, `_ioctl` and `spislave_nrf52810_irq` zero (the latter consistent with boot “no sync gpio provided”), and `dw_slave_irq` zero. This is a live N3 SPI-slave callback cadence observation, **not** a measurement of the G3 ~507 ms cycle or display cadence and not proof of any SPI-to-RF relation.
- `dji_display_wait_vsync` entry count was **0** during this stock window (no active consumer calling it in the sampled interval); `gpio_set` count was **0** (no setter writes to GPIO 0/96/99 during the window; existing values out/1 unchanged); `dw_slave_irq` 0. The module itself made no setter/getter/GPIO export calls and no target calls.
- Cleanup (**LIVE**): `rmmod_rc=0`, module absent from `/proc/modules`, `/proc/n3_usb_spi_trace` gone, dmesg `unloaded`; carrier unmounted, vendor slice zeroed/verified, dmslice removed, `/data/dji` stage removed, `/vendor` `ro` 14 entries, TCP 4444 closed, same boot_id `1f995947…`, Enforcing slot 2, `otg_state=3`/UDC configured, crash/wipe/lk counters 0, internal `2-1` `2ca3:1020` still present. No panic/pstore record.

## 6. Safe next steps

1. **Controlled daemon async A/B and post-stream stall (N3 `1000`/`1300` done 2026-12-23/25, §9/§13; N3 `0900` repeat open):** N3 `1000` completed two fresh-hook interleaved sync/`--usb-async` host16 pairs and a forced post-stream synchronous-command follow-up without reproducing a stall; N3 `1300` repeated four fresh-hook arms plus a forced 4→7→28→31 digital-toggle follow-up cleanly. Repeat on N3 `0900` if needed for cross-generation comparison and keep investigating the live stall trigger with USB trace. Default sync path unchanged; progressive AP8 remains sync.
2. **TX/RX live TX waveform (POC 2.1):** default TX/RX hook TXDFE write is verified live; a minimal TX descriptor/power/DMA test has not been radiated. Keep CP/TX core release registers guarded and follow bench practice.
3. **Privileged metrics:** N3 `1300` read `sched_rt_runtime_us`/`period_us`, `/proc/interrupts`, xHCI IRQ affinity, debugfs `rtmon`/`offcpu_trace` configs and xHCI debugfs register dumps via a temporary stock `sys_perf` `dji_services` shell under Enforcing (§13); no runtime permissive was needed. N3 `0900` SD-OS/permissive comparison remains optional if wider debugfs coverage is needed.
4. **UVC/VBUS/data items** from Phase 4.3 remain separate active bench items; use the default hook build (TXDFE writable, CP/TX release guarded).

The wider remaining queue (bootloader/TEE context, N3 `1100` readiness, `0900` decision, analog field/panel gaps, M7 D-cache audit, TX/POC 2.3, persistence/OS/mods and cross-device tracks) is consolidated in [N3 remaining coverage tracks](../firmware/n3-remaining-tracks.md).

## 7. Daemon depth-N async opt-in (host-verified)

- **Files:** [`sdr/usb_async.h`](../../sdr/usb_async.h), [`sdr/usb_async.c`](../../sdr/usb_async.c), [`sdr/test_usb_async.c`](../../sdr/test_usb_async.c); daemon wiring in [`sdr/s2_sdr_daemon.c`](../../sdr/s2_sdr_daemon.c); launcher env in [`sdr/odji_analog_start.sh`](../../sdr/odji_analog_start.sh); build/CI/test wiring in `sdr/build.sh`, `sdr/test_n3_ap8.sh`, `.github/workflows/test.yml`.
- **Flags/env:** default off (`usb_async_config_init` sets `enabled=0 chunk=8192 depth=8`). `--usb-async` enables; `--usb-async-chunk` accepts strict digits 1024..65536; `--usb-async-depth` accepts strict digits 1..32; tuning without enable or invalid values exits 2 before USB open. Launcher exposes `ODJI_USB_ASYNC=1`, `ODJI_USB_ASYNC_CHUNK`, `ODJI_USB_ASYNC_DEPTH` with matching bash validation; startup prints `s2_sdr_daemon: usb_async enabled chunk=... depth=...`.
- **Data path:** OUT requests, 16-byte response headers, small/control payloads and progressive `receive_ap8` remain synchronous. When enabled, `s2_cmd_impl` routes large bulk-IN payloads (`len >= 16384`, commands 5 `IQ_CAPTURE`, 12 `IQ_STREAM_I8`, 13 `IQ_STREAM_RAW`, 15 `IQ_DEMOD_S8`) through `usb_async_stream` (depth-N pool with one spare buffer, `usb_bulk_stream` state machine, EP 0x8b bulk URBs with submit/Ndelay-reap/cancel, idle timeout from command `tmo`, exact-size sink into the payload buffer, synchronous fallback for submit refusal). Failure returns error; no partial payload is accepted. Host tests performed no target hardware, register, GPIO or service operations; same claimed iface 10 fd. If cancellation cannot reap every submitted URB (ioctl error/reap deadline), the static URB/pool adapter is poisoned (`-EBUSY` on later streams) and `bulk_xfer()` rejects all synchronous bulk I/O on that fd too, until the daemon closes the usbfs fd and calls `usb_async_reset()`; Linux `USBDEVFS_DISCARDURB` enters usbfs `proc_unlinkurb()` → `usb_kill_urb()`, which may itself block in the kernel on a wedged endpoint, so the adapter's poll deadline bounds only completion reaping, not the discard syscall itself.
- **Status:** when enabled, `analog.status` adds `usb_async=1`, `usb_chunk`, `usb_depth`, `usb_calls`, `usb_bytes`, `usb_high_water`, `usb_fallbacks`, `usb_fallback_bytes`, `usb_errors` (documented in `docs/reference/odji-sensor-api.md`; 9 new flow-index `status-usb_*` records). Always emitted are cumulative `captures_ok`/`captures_short`/`captures_empty` counters from `sdr/capture_diag.h`: only successful `CMD_IQ_CAPTURE` (`cmd 5`) replies after magic/cmd and payload validation are counted; expected length follows the hook default `0x78000`, clamps to `0x1e8000` and rounds down to 8-byte pairs; zero-length replies count only as `captures_empty`, and transport failures/overlong replies count none. This is observability only (no behavior change) and adds 3 flow-index `status-captures_*` records. When disabled no `usb_*` keys change.
- **Host verification:** `sdr/test_usb_async.c` fake-ioctl suite passes config/parse validation (including leading zeros), pure async out-of-order byte-exact stream (high-water=depth, no sync fallback), initial submit refusal full fallback, mid-stream refusal prefix+fallback exact bytes, failed URB prefix/cancel (discard pointer identity + reapable cancelled completion), reap idle timeout and incomplete-cancel poison plus close/reset recovery, sink error cancel/prefix, short-URB FIFO top-up byte order, max depth 32 / max chunk 65536 streams, sync-after-async with zero active kernel URBs and preserved sync offset, live-shape `8192×8` / `1,966,080 B` out-of-order stream followed by sync, consecutive streams cumulative stats, zero-length completion top-up and persistent-zero `-9` cancel/reap with no poison, fake active-slot reuse rejection, and disabled/sync-failure handling. `test_capture_diag.c` passes expected-length/classify/accounting edge cases (only `cmd 5`, `a1=0` default, clamp/round, empty/short/ok/invalid, non-capture ignored). `test_tx_guard.c` passes CP/TX-release boundary and TXDFE writable cases. `test_usb_bulk.c` 106/106 checks pass (including fallback zero-completion retry and persistent-zero `-5` bound); `test_sdr_stage_dir.py` 7/7 passes (includes async env args, invalid env rejection before builds/deploy/adb, leading-zero acceptance); `test_n3_ap8.sh` QEMU builds scalar+parallel with `usb_bulk.c usb_async.c`, runs all `--verify-ap8*` modes with matching scalar/parallel hashes (e.g. fixture verify `hash=3181742927056550983`), and checks `--usb-async` help/invalid rc2 without opening USB. Contract tests updated; `flow_index.py --write` now 189 records / 30 source files and snapshot `cce626c51e99`.
- **Live bench (2026-12-23, §8):** opt-in async `host16` snapshot 118 ms loop / 16.5 MB/s / `cpu_usb` 72% / `usb_calls=56` / 110,100,480 B / `usb_high_water=8` / 0 errors / 0 fallbacks vs sync 122–127 ms / 15.3–16.0 MB/s / `cpu_usb` 83–86%; a separate async session stalled after one stream at the next synchronous USB command.

## 8. Live N3 volatile-hook bench (2026-12-23, approved)

Stock N3 `0900`/29024, Enforcing slot 2, boot_id `1f995947-2f49-4a4a-9ddc-471357b85a5f`, root ADB `adb -t 13`. `s2_ap_bringup.py --allow-size-mismatch --stage-dir /data/local/tmp/odji` (the `za530_lite` `ap.img=330,848 B` mismatch was expected) installed the default TX/RX hook `s2_ap_hook.bin` 9,121 B (`s2_usb3_ctl` 43,328 B, `die_probe` 26,848 B) and later the pool-widen hook 9,621 B. `ODJI_PROFILE=1` daemon 294,496 B, IPC/output `/data/local/tmp/odji/ipc` with `--canvas-shm`, analog command `set-mode analog band R ch 4 freq 5806`.

- **TX/RX write guard (LIVE):** default hook `w32 0x52080000 0xc4680000` returned `rb=0xc4680000` (accepted and read back; old default guard answered `0xe0000001`). Default hook `pool report`: `status=0 can_widen=0 widened=0 cfg0=2048/5`, five elements `cap=2048`. Pool-widen hook: `can_widen=1`. TX descriptor/waveform was not radiated (TX path POC 2.1 open).
- **Daemon `host16` sync vs `--usb-async` (8192×8, live snapshots):**

| Mode | uptime | `signal_db` | `loop_ms` | `in_mbps` | `cpu_busy` | `cpu_usb` | `cpu_demod` | async stats |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| sync | 7 s | `-80` | `127` | `15.3` | `95%` | `86%` | `9%` | — |
| sync | 17 s | `-97` | `122` | `16.0` | `95%` | `83%` | `12%` | — |
| async | 8 s | `-96` | `118` | `16.5` | `73%` | `72%` | `1%` | `calls=56`, `bytes=110100480` (`56 × 1,966,080`), `high_water=8`, `fallbacks=0`, `fallback_bytes=0`, `errors=0` |

  The two modes were separate short sessions with different signal levels, not a tightly matched A/B set; `stall=0` and nonzero `dma_ptr` in both. In a separate async session the first stream completed (`usb_calls=1`, `usb_bytes=1,966,080`, `usb_high_water=8`, `usb_errors=0`) and the next synchronous USB command hung in `usb_start_wait_urb` (`D` state) after the hook stopped answering; the hook was recovered by re-bring-up. This reliability issue is open.
- **Pool widen `bench-async` (8 MiB from `0x731d8000`, depth 8, pool-widen hook):** pre-widen sync `bench` 23.42 MB/s; async `chunk=8192` 31.84 MB/s. `pool widen 16384` returned `status=0 widened=1` with all five element caps `16384`; post-widen async reached **96.13 MB/s** (`8192×8`, 83.2 ms) and **97.79 MB/s** (`16384×8`, 81.8 ms). `pool revert` returned `widened=0` and caps `2048`. These are pure memory-stream bench rates, not live route throughput.
- **Clean N3 ap8 ceiling (`s2_usb3_ctl demods8`, `ant=0x0c`, `word=0`, pool reverted to stock):** 1,572,864 B in 367.5 ms / 365.1 ms = **4.08 / 4.10 MB/s**; 524,288 B in 115.7 ms = **4.32 MB/s**. Comparable to G3 4.27–4.44 MB/s; synchronous transport.
- **N3 cycle (`gate-scan` 150 samples / ~19.5 s, host16):** 32 high-burst clusters; median inter-cluster interval ~538 ms, best-fit period ~530–531 ms; sampling interval 97–192 ms (typical ~110–130 ms). This is a coarse N3 estimate distinct from the G3 ~507 ms figure and needs finer sampling.
- **Privileged metrics (LIVE, blocked under stock Enforcing):** `sched_rt_runtime_us`, `sched_rt_period_us`, `/proc/interrupts`, `/sys/kernel/debug/rtmon`, `/sys/kernel/debug/offcpu_trace` and `runcon u:r:dji_services:s0` all returned permission denied from root ADB `su:s0`; readable RT knobs were `sched_rt_latency_limit=15`, `sched_rt_pull_count=0`, `sched_rt_push_count=10`, `sched_rt_thro_sig=37`.
- **Cleanup (LIVE):** daemon stopped, `odji_analog_start.sh --stop` reset the radio (`2ca3:1020` present, `dji.sdrs_agent_service=1`, `s2_usb3_ctl ping` no longer answers), `/data/local/tmp/odji` (all staged files incl. `ipc`, `ipc2`, `test.iq`) removed, `/data/local/tmp` pre-existing files untouched; boot_id unchanged `1f995947…`, slot 2, `crash_counter=0`, `/vendor` `ro` 14 entries, dmslice absent, TCP 4444 closed, `gpio0=1`, daemon absent. No `/system`, vendor-slice, RPMB/OTP/efuse or persistent writes.

## 9. Live N3 1000 radio plaintext, hook profile and daemon async A/B (2026-12-23)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, fw `01.00.1000`, build `32056`, stock Enforcing slot 1, boot_id `12a92066-f075-45d4-8086-d1be31aeb16c`, root ADB `u:r:su:s0`; radio `za530_lite` `ap.img=317344 B` md5 `9c06b4b1…`, `l1c.img=647072 B` md5 `ceb95f5d…`, `bootarea.img` md5 `9aff6620…` |
| Method | **LIVE** volatile LK dump of stock signed radio images (no flash/OTP/RPMB writes), offline derivation from N3 `0900`/G3 `1400` plaintext, new `TARGET_N3_1000` hook profile, fresh-hook interleaved daemon `host16` sync vs `--usb-async` (`8192×8`) A/B, forced post-stream synchronous-command follow-up, stock restore and staging cleanup |
| Evidence | Raw files outside the repository under `/home/lenny/.opendji-safe/n3-1000-live-20261223/`: `lk-preflight/` (`lk_1000_bllk.bin`, `lk_1000_blfa.bin`), `ap-l1c-dump/` (`ap_bllk.bin`, `l1c_bllk.bin`, `l1c_l1c2.bin`, `lk_uart_stage.log`, `MANIFEST.txt`), `logs/n3-lk-*.txt`, `sdr-async-ab-20261223/` (`build.log`, `03-bringup-*.log`, `arm-*-runner.log`, status/canvas/daemon logs, `cleanup-*.txt`) |

**Plaintext dump and validation (LIVE):** Session A booted LK from `bootarea.img`, verified the 32-byte `tbb` dispatch table at `0x6110bcc0` matched N3 `0900` (`0a2d58d8…4a2d49`), and dumped `lk_1000_bllk.bin` 87,088 B (`sha256 2c05acf7…`) and `lk_1000_blfa.bin` 128 B. Session B patched `mb 0x6110bcc9 0x57` and `mb 0x6110bccf 0x57`, staged `modem-pub_key` (`bootarea.img`), `modem-sparrow-l1c` (`za530_lite/l1c.img`) and `modem-sparrow-ap` (`za530_lite/ap.img`), and dumped via LK UART: AP BLLK 316,716 B, sum32 `0x97e58c22` (header match), SHA-256 `5c136590…`; L1C BLLK 314,476 B sum32 `0xd84dc0d1`; L1C2 331,920 B sum32 `0xc705052f`; combined L1C sum32 `0x9f52c600` (header match). UART logs show `Verify success` for `l1c` and `ap` with no `kick off l1c` / `LK Boot System End.` lines. Offline TBIE decryption of these fw1000 N3 containers is impossible with the available keys (`verify-out`/`decrypted-all` artifacts fail `plain_cksum`; only container metadata was valid), so the live LK dump was required. Details: [sparrow2-architecture](sparrow2-architecture.md), [sparrow2-container-encryption](sparrow2-container-encryption.md).

**Offline profile derivation (STATIC from live plaintext):** N3 `1000` AP is 99.9% byte-identical to G3 `1400` AP (356/316,716 differing bytes); all nine hook AP entry addresses match G3 `1400`, but N3 `1000` patches the true `omc_init` row `0x89C`/`0x8A0 = 0x00022d91` (`bsp_version_init` is `0x894`/`0x898 = 0x0000a625`). N3 `1000` L1C is built from the G3 `1400` codebase with N3 DTCM relocations: `L1C_DUMP_BASE_PTR=0x712020e8` (live value `0x50020000`), `L1C_RXDFE_DUMP_CTL=0x71202f9c`, 5-word packed scan record `0x712863a0..b8` (stock `0x00040a00`, `0x08560001`, `0x00000005`, `0x00040a00`, `0x00050856`), `L1C_RF_CUR_NF=0x7124888c` (low 16 bits), and one Band-4 table at `0x71047430` (stock `0x0a8009eb`) with 8 patches. The initial §9 A/B ran with `ODJI_RING_QUIET=0`; the follow-up quiet-window probe (§11) CONFIRMED `0x73340000..0x733bffff` is quiet, so `TARGET_N3_1000` now uses the quiet streaming ring by default while the one-shot host16 snapshot path remains at `0x731d8000`.

**Hook bring-up and command checks (LIVE):** `ODJI_PROFILE=1 sh sdr/build.sh` produced `s2_ap_hook_n3_1000.bin` 9,181 B SHA-256 `caeb704f…`; `s2_ap_bringup.py --stage-dir /data/local/tmp/odji` auto-selected the N3 `1000` profile (`ap.img 317344B(9c06b4b1…)`, `l1c.img 647072B(ceb95f5d…)`, no `--allow-size-mismatch`), verified pre-patch `dw 0x89c 8` -> `0004b990 00022d91`, installed the hook at `0x51000`, expanded Band 4, and booted AP (`[ODJI-AP] omc_hook ret=0 task_rc=0`, `omc_init init done index 16`, `usb0bulk10 OPEN OK ... base=0x50020000`). `ping` returned PONG; `pool report` stock `cfg0=2048/5`, `can_widen=0`; `bw 4` -> `reg=0x00040a00`; `tune 0xa36` -> status 0, `cur_nf=0xa36`, `lock_ms=92`; `scan 0xa36 0x3c000` -> `nsamp=16384`, `rms2=3.08`, `rms3=4.84`, `dt_ms=80`, `r32 0x5002005c=0x731d8000`; `restore` -> status 0, `scan_bw=0x00040a00`, stock scan words restored exactly.

**Controlled daemon host16 A/B (LIVE):** `ODJI_PROFILE=1` `s2_sdr_daemon` (`298,728 B` sha256 `b5987ec8…`), route `host16 --ant rx0 --target n3`, command `set-mode analog band 4 ch 5 freq 5800`, 20 s runs; fresh bring-up before each arm. Canvas header in every arm was `OSDR` 640×360 mode 1 freq 5800 ant_sel 3 (hsync 96–100).

| Arm | `usb_calls`/bytes (17 s) | `high_water` | fallbacks/errors | `captures_ok/short/empty` | `loop_ms` t7/t17 | `in_mbps` t7/t17 | `cpu_busy`/`cpu_usb` t17 |
|---|---:|---:|---:|---|---:|---:|---:|
| sync-1 | — | — | — | 56/0/0 -> 132/0/0 | 126/126 | 15.5/15.5 | 94/80 |
| async-1 | 148 / 290,979,840 (152 / 298,844,160 final) | 8 | 0/0 | 60/0/0 -> 148/0/0 (152 final) | 110/112 | 17.8/17.4 | 94/83 |
| sync-2 | — | — | — | 48/0/0 -> 112/0/0 | 146/154 | 13.3/12.7 | 79/67 |
| async-2 | 132 / 259,522,560 | 8 | 0/0 | 52/0/0 -> 132/0/0 | 140/121 | 13.9/16.1 | 95/79 |

Async bytes were exact multiples of the 1,966,080 B host16 window; no async arm emitted `usb_fallbacks`, `usb_errors`, `captures_short` or `captures_empty`, and `ps` after each arm showed the daemon absent and `s2_usb3_ctl ping` PONG. Signal/video state varied between pairs (sync-1/async-1 locked a live video signal at ~-50 dBm; sync-2/async-2 had `cvbs=0`/no new fields), so the table is not a tight signal-matched CPU comparison; in both pairs async reduced loop time 12–25% while `cpu_usb` was not reduced (higher in the video-locked pair).

**Post-stream stall follow-up (LIVE):** after a fresh hook, an async `host16` daemon was forced to execute synchronous `set-mode digital` immediately after the first async streams (`usb_calls` 4 -> 7), then switched back to analog (`usb_calls` 24) and digital again (`usb_calls` 25). All four status snapshots showed `usb_errors=0`, `usb_fallbacks=0`, `captures_short=0`, `captures_empty=0`, `stall=0`; `ps` showed the daemon in `R`/`hrtimer_nanosleep` (never `D`/`usb_start_wait_urb`), and after stopping the daemon the synchronous `s2_usb3_ctl ping` returned PONG. The N3 `0900` post-stream stall was therefore not reproduced on N3 `1000` across two 20 s async arms (148–152 streams each) and this forced-synchronous follow-up; the underlying trigger remains open. No TX/RF command was issued and `pool widen` was not used.

**Caveats and cleanup (LIVE):** AP `r32` on L1C ITCM `0x71047424` reset the AP hook (radio re-enumerated; no persistent change); L1C ITCM is only read/patch-checked through LK `dw`/`mw`, while scan/DTCM addresses are AP-readable. At the time of §9 `CMD_SEARCH_HOLD`/`CMD_SET_GAIN` were fail-closed `ODJI_ERR_UNSUPPORTED_LAYOUT`; the follow-up §11 derived and live-validated them. After stopping the daemon and running `odji_analog_start.sh --stop`, `/data/local/tmp/odji` was removed, stock radio `2-1 2ca3:1020` returned at 5000M, `dji.sdrs_agent_service=1`, `gpio0=1`, boot_id unchanged `12a92066…`, slot 1, `/vendor` `ro` 14 entries with `build.prop` SHA-256 `57552aca…`, dmslice/b.sh/lock/hooks/TCP 4444/adb-forward absent; pre-existing `/data/local/tmp` files were untouched.

## 10. N3 1300 radio plaintext parity, bring-up and active pwr block (2026-12-25)

**LIVE**, N3 `e3t_zv300` build `38448` (fw `01.00.1300` generation), root ADB `u:r:su:s0`.
Read-only LK session A verified the 32-byte `tbb` table at `0x6110bcc0` matches N3
0900/1000 and dumped `lk_bllk.bin` 87,088 B (md5 `a3c175886e22c5c9ddac47d8e591a4d4`).
Session B patched `mb 0x6110bcc9 0x57` / `mb 0x6110bccf 0x57`, staged
`modem-pub_key`/`modem-sparrow-l1c`/`modem-sparrow-ap` from `za530_lite`, and dumped
via LK UART:

| Image | Size | md5 | Parity |
|---|---:|---|---|
| `ap_bllk.bin` | 316,716 B | `7496ace034dd2190b26c8501306b7697` | byte-identical to N3 1000; sum32 `0x97e58c22` |
| `l1c_bllk.bin` | 314,476 B | `99238098df74f8905437de275448bc29` | byte-identical to N3 1000; sum32 `0xd84dc0d1` |
| `l1c_l1c2.bin` | 331,920 B | `084556fd476a7cf29ad80449233f63b3` | byte-identical to N3 1000; sum32 `0xc705052f` |

Combined L1C sum32 `0x9f52c600` matches the container header. The 1300 `IM*H` signed
wrappers differ from 1000 (`ap.img` md5 `fd48d1548bf3c4db636fd6114f100e86`, `l1c.img`
md5 `1d3c9e2b2aaa2ddb7c53164fa2484ab8`), but plaintext is unchanged, so a strict
`e3t_zv300_1300` profile shares `s2_ap_hook_n3_1000.bin` (`TARGET_N3_1000`). Volatile
bring-up succeeded twice (`[ODJI-AP] omc_hook ret=0`, `usb0bulk10 OPEN OK`, pre/post
`PONG`). Evidence: `/home/lenny/.opendji-safe/n3-1300-live-20261225/` (raw dumps,
`logs/03-bringup-1300*.log`, `NOTES.md`).

**Active power table (LIVE):** AP log prints `cp request change power table, index: 0`
at boot; AP RAM `0x20002bec` reads `0`; live `/cali/sdr/nvram/share_info.bin` byte 13
is `01` (stock archive `06`). `read 0x73000000 0x1e000` matches stock `00329298…`
block 0 for bytes `0x0000..0x1cd3`; the sub-GHz region is normalized to 448 u32 records
`00 00 00 9c` through `0x730023d3`. L1C2 is at `0x73018000`, `rf_nvram` at `0x73002800`
and `amt` at `0x73005000`; blocks 1–14 are not resident stock tables. `CMD_W32` /
`CMD_W32_BATCH` (`w32batch` added to `s2_usb3_ctl`) wrote and restored block 0
volatilely; disabling all selector rows for `nf = 0xa36` did not block `tune 0xa36`
(`status=0`) and the baseline block md5 was restored byte-exactly. A read length of
`0x1e8000` reset the AP hook (safe limit `0x1e000`); the radio re-enumerated stock.
No flash writes; `/data/local/odji` was removed and stock `2ca3:1020` restored.
Mechanism, consumer layout and open RF blockers:
[`pwr-tables.md`](pwr-tables.md).

## 11. N3 1000 follow-up: quiet ring, hold/gain/DC, pool widen, ap8 and cadence (2026-12-23)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, fw `01.00.1000`, build `32056`, stock Enforcing slot 1, boot_id `12a92066-f075-45d4-8086-d1be31aeb16c`, root ADB `u:r:su:s0` |
| Method | **LIVE** `quiet_window_probe.py` (30 samples), `TARGET_N3_1000` hook default/quiet-ring and `ODJI_USB_POOL_WIDEN=1` builds, live `s2_usb3_ctl` scan/tune/bw/restore/demods8/stream/streamraw/pool/hold/gain checks, async `host16` daemon arm and `gate-scan`; all volatile hook RAM, stock restore and staging cleanup |
| Evidence | `/home/lenny/.opendji-safe/n3-1000-live-20261223/followups-20261223/` (`02-quiet-probe.json`, `03/06/12/16-*build*.log`, `05-quiet-ring-streaming-check.txt`, `08d-pool-widen-live.txt`, `09/10-pool-widen-route-*.txt`, `14-hold-gain-dc-live.txt`, `15-demods8-live.txt`, `17-gate-scan-n3-1000.txt`, `17-gate-scan-status.txt`, `18-antsurvey-live.txt`, `19-cleanup-final-state.txt`), raw quiet-streaming and hold/gain/DC checks under the same follow-up directory |

**Quiet window and streaming ring (LIVE):** `sdr/quiet_window_probe.py --adb 987654321ABCDEF --samples 30 --interval-ms 100` returned `CONFIRMED`: quiet `0x73340000..0x733bffff` 524,288 B had **0 changed bytes / 0 changed pairs**, while positive control `harqram0` `0x73200000..0x73277fff` moved 10,328,861 bytes across 29 pairs (first 0, last 491519) and the old ring bottom `shareram` `0x731d8000..0x731f7fff` moved 949,440 bytes across 20 pairs. `TARGET_N3_1000` now defaults to the quiet ring (`ODJI_RING_QUIET=1`, 4 × 122,880 B = 491,520 B at `0x73340000` + 32 KiB frame buffer). Live validation after rebuild (`s2_ap_hook_n3_1000.bin` 9,185 B): `scan 0xa36 0x3c000` still uses snapshot `0x731d8000`; `demods8 0x40000 0x04 0` -> `262,144 B` in 59.9 ms (4.17 MB/s), `streamraw 0x100000 0x04 4 1 -` sync -> `1,048,576 B` in 41.7 ms (23.97 MB/s), async `8192×8` -> `1,048,576 B` in 40.2 ms (24.87 MB/s, `high_water=8`), `stream 0x100000 2 0 0 -` -> `1,048,576 B` in 172.6 ms (5.79 MB/s); `ping` reported `dump_dst=0x73340000`, `r32 0x5002005c=0x731d8000` after snapshot, and `restore` returned `scan_bw=0x00040a00` with ping PONG. That live run used the default D-cache-off hook. The 2026-12-25 static AP MPU audit added `M7C_TARGET_N3_1000_1300`, the exact 12-entry table fixture and T12 host model test under `-DODJI_M7_DCACHE=1` (see [m7-dcache §2.5](m7-dcache.md)); N3 `1300` live D-cache preflight/A-B was completed later on 2026-12-25 (§14; N3 `1000` remains pending) and `ODJI_M7_DCACHE=0` is unchanged.

**Hold/gain/DC layout (STATIC from L1C2 plaintext + LIVE):** N3 1000 L1C2 is G3 1400-derived with relocated L1C2/DTCM objects: hold branch `0x7302a6ec` (stock `0xe027e146`, patch `0xe11ae11b`), ANT clamp `0x7302f904` (stock `0xfe1ff7fb`, patch `0xbf004608`), gain table base `0x71276d58` stride `0x13c` ×5 (word_a stock `0x0aec1900`; word_b stock `0x06121e2d` except record 3 `0x06121e28`), DC words `0x7120e4d4` stride `0x1c` ×8 (stock `0x01000100`, slow `0x00000100`), RX power `0x52041018` threshold `0x1000`. Live stock state before writes: hold branch/clamp exactly the stock words; all five gain word_a `0x0aec1900` and word_b as above; all eight DC words `0x01000100`. `hold status` returned `active=0 branch=0xe027e146 clamp=0xfe1ff7fb rxpwr=0x1ad0`; `hold on` returned `active=1 branch=0xe11ae11b clamp=0xbf004608 rxpwr=0x1230`, `scan 0xa36 0x3c000` ran while held (`nsamp=16384`, rms2 34.72/rms3 9.04); `hold off` restored stock words and active=0; `gain 44 slowdc` returned `tbl0_a=0x2c2c1900 tbl0_b=0x06121e2c` (live readback of `0x71276d58` matched), `gain stock` returned `tbl0_a=0x0aec1900 tbl0_b=0x06121e2d` and restored all five gain tables and all eight DC words byte-for-byte; `restore` status 0 `scan_bw=0x00040a00`, ping PONG. (The scan RMS did not increase in this low-signal condition; active/patch words and exact restore were verified.)

**Pool widen and live route (LIVE):** `ODJI_USB_POOL_WIDEN=1` builds `s2_ap_hook_n3_1000_pool.bin` (9,685 B SHA-256 `7f9b0845…`). With the pool-widen hook up and daemon stopped: pool report `delta=0x1c class=0x6100cac0 cfg0=2048/5 cfg1=2048/5 count=5 caps=2048`; `bench` 1,966,080 B from `0x731d8000` sync 25.33 MB/s; `bench-async 0x731d8000 0x1e0000 8192 8` 27.98 MB/s; `pool widen 16384` -> `status=0 widened=1` all five caps 16,384; `bench-async` 8192×8 **94.57 MB/s** (19.8 ms) and 16384×8 **82.24 MB/s** (22.8 ms); `streamraw 0x100000 0x04 4 1 ... async 8192 8` returned exactly 1,048,576 B in 30.6 ms (32.63 MB/s, `high_water=8`, sha256 `30e56d7c…`); `pool revert` -> `widened=0` caps 2048 and `bench-async` 26.93 MB/s; ping PONG and hook alive. Live `host16` daemon async (`8192×8`) with pool widened: t7/t17 `loop_ms=68/65`, `in_mbps=28.7/30.1`, `cpu_busy=91/91`, `cpu_usb=75/70`, `cpu_demod=16/21`, `usb_calls=104/240` (`248` final), `usb_bytes=204,472,320/471,859,200` (487,587,840 final = exact `N×1,966,080`), `usb_high_water=8`, `usb_fallbacks=0`, `usb_errors=0`, `captures_ok/short/empty=248/0/0`, `stall=0`, `dma_ptr=1931400224`, canvas `OSDR 640×360 mode1 freq5800 ant_sel3 hsync100`. This is the first N3 widened live route measurement: compared with the unwidened async arm (§9: loop 110–112 ms / 17.4–17.8 MB/s / `cpu_usb` 83), widening the radio pool cut loop time ~40% and raised route throughput to ~28–30 MB/s; pool was reverted immediately after the arm.

**ap8 and cycle cadence (LIVE):** quiet-ring default hook `demods8` (`ant=0x04`, `word=0`) on N3 `1000`: 1,572,864 B 4.20/4.30 MB/s (two runs), 524,288 B 4.18/4.00 MB/s, 262,144 B 4.20/3.92 MB/s (one earlier run 4.17 MB/s); this matches the N3 `0900` 4.08–4.32 MB/s and G3 4.27–4.44 MB/s range. `gate-scan 200` in the widened async `host16` daemon ran 200 samples over 13,831 ms (median sample dt 58 ms, range 46–134 ms); 26 high-burst clusters gave median inter-cluster interval **510 ms** (range 397–612 ms, one 1054 ms outlier), consistent with G3 ~507 ms and finer than the earlier N3 `0900` coarse ~530–538 ms estimate; daemon status during the scan: `loop_ms=67`, `in_mbps=29.3`, `cpu_usb=73`, `usb_calls=204`, `usb_bytes=401,080,320`, `usb_high_water=8`, `captures_ok=204`, `captures_short/empty=0`, `stall=0`. `antsurvey 0xa36 n3` on the same unit returned weak singles (rms0 42/41) and pair `0x0c` rms0/1 290/290 corr 212 sign +1; not a substitute for a live VTX survey.

**Caveats and cleanup (LIVE):** `CMD_BENCH_TX` reads directly from the AP-view source address; on N3 `1000` the AP MPU maps `0x73000000..0x733fffff`, and a source outside that mapped normal-RAM range reset the hooked AP (radio re-enumerated; no persistent change). Use a source inside mapped SHARERAM, e.g. `0x731d8000` length `0x1e0000`, for `bench`/`bench-async`; note `bench` takes `<total_hex> <src_hex>` while `bench-async` takes `<src_hex> <total_hex>`. Live TX was not attempted (no TX command; hardware/approval blockers remain). Cleanup stopped daemon, ran `odji_analog_start.sh --stop`, removed `/data/local/tmp/odji`; final state: stock `2-1 2ca3:1020` 5000M, `dji.sdrs_agent_service=1`, `gpio0=1`, boot_id/slot unchanged, `/vendor` `ro` 14 entries, `build.prop` SHA-256 `57552aca…`, dmslice/b.sh/lock/hooks/TCP 4444/adb-forward absent; pre-existing `/data/local/tmp` files untouched.

## 12. N3 1000 → 0900 rollback and sys_perf hook ordering (2026-12-23)

| Field | Value |
|---|---|
| Device / result | N3 `e3t_zv300`, `01.00.1000`/build `32056` slot 1 (`boot_id` `12a92066-f075-45d4-8086-d1be31aeb16c`) → `01.00.0900`/build `29024` slot 2 (`boot_id` `4fc8bad1-0b36-4515-8f76-d3c97fe0b6bd`), Enforcing |
| Method | **LIVE** preflight env/slot readback and fresh block backups, `dji_services` slot switch (`unrd` + `mmc_utils bootpart enable 2 1 /dev/block/mmcblk0`), EXT_CSD `PARTITION_CONFIG` readback, dji_services reboot, post-boot identity/slot/vendor/radio/residue verification; **STATIC** disassembly of `sys_perf_monitor`; **HOST** transport fix + tests |
| Evidence | Raw logs in `/home/lenny/.opendji-safe/n3-1000-live-20261223/followups-20261223/` (`20`–`42` files, `env-post-slot-switch-20261223.img`, `rce-logs/`); backups in `/home/lenny/.opendji-safe/n3-1000-live-20261223/backup/` and `/home/lenny/goggles-backup/n3-20261223-n31000-boot/` |

**Preflight (LIVE):** `slot show` read `boot.mode=none`, `force_ota=no`, bind 1/2, `slot_1` active/bootable/successful 1/1/1, `slot_2` active/bootable/successful 0/1/1, crash/wipe/bootrom counters 0, `slot_switched` absent, `startup_counter=0x2fd`, `lk_log_num=0`, `androidboot.slot_suffix=1`. Fresh env dump SHA-256 `d4b452fa…` matched live; fresh `boot0` `5c423178…` (the old backup `664fdc90…` differed only in the tail marker `ii`/`im` at `0x3FFE00`), `boot1` `435cc087…` matched the 0900 LK backup; the full backup verified core images and slot 2 `system_2`/`vendor_2` build `29024`.

**`sys_perf` hook ordering finding (STATIC disassembly + LIVE):** The 16-hook `n3_rescue.py slot switch --slot 2 --yes` attempts failed twice at `start_sys_perf_shell` after 90 s with no listener despite all 16 hooks being created and cleaned. Disassembly of stock `sys_perf_monitor` (`85bd05f0…`, same binary on 0900/1000) shows `log_roll_back_loop` calls `keep_Nlog` every ~60 s; it scans the active flight dir for names containing `ktop.log.`, sorts by `extract_index_by_name` (tokenizes on the characters of `"ktop.log."` and returns `atoi` of the last token), deletes the oldest `count - log_slices_num(8)` entries, then compresses entries in `[delete_count, count - compress_threshold(3))` whose names lack `.tar.gz`. With 8 existing logs in active dir 0 (5 `.tar.gz` archives + 3 uncompressed) plus 4 hooks (12 total), `delete_count=4` removed the hooks before the compression band; archive names and the old `999990N` hook names both resolve to index 0, so qsort tie order decided retention. Live workaround: move one archive out of active dir 0 (keeping count 8 with one hook), create one hook named `ktop.log.5;x=${PATH:0:1};busybox nc -ll -p 4444 -e ${x}system${x}bin${x}sh & #.5` (80 B; trailing ` #.5` makes parsed index 5, sorting after index-0 archives and before uncompressed 10+); the listener answered as `uid=0 u:r:dji_services:s0` in 44.6 s (second run 8.5 s), and the monitor removed the hook source after `system()`. The held archive was restored with matching SHA-256 before reboot. `tools/root/sys_perf_transport.py` now appends a trailing ` #.9999` index marker to its hook names so hooks sort after existing logs and updated `test_n3_selinux_transport.py`; that multi-hook fix is host-tested, while this live rollback used the single-hook workaround.

**Slot write and reboot (LIVE):** Over the `dji_services` shell ran the exact `slot_switch_commands('2')` sequence: `unrd -s boot.mode none`, counters `crash_counter`/`wipe_counter`/`bootrom_change_num` 0, `unrd -d slot_switched` (printed `unrd_delete failed` because absent), `slot_1.status_active 0`/`bootable 1`/`successful 1`, `slot_2.status_active 1`/`bootable 1`/`successful 1`, `mmc_utils bootpart enable 2 1 /dev/block/mmcblk0`, and `mmc_utils extcsd read` saved to `/data/dji/.n3_rescue_extcsd.txt`. Root readback matched all expected values; EXT_CSD showed `PARTITION_CONFIG=0x50` (boot partition bits 2); post-write env dump SHA-256 `0f757259…`. `adb reboot` failed `(reboot,adb) failed`, `su` `busybox reboot -f` returned `Operation not permitted`, and `/system/bin/reboot` printed "Success" without rebooting; `dji_services` `sync; /system/xbin/busybox reboot -f` performed the reboot. Before reboot the listener/forward were stopped/removed, hook count was 0, and the held archive was restored and hash-matched; normal stock log rotation during the session removed `ktop.log.4.tar.gz` and compressed `.9`.

**Post-reboot verification (LIVE):** The unit came up as stock `2ca3:0020` with ADB off. DUML `19/31` `--probe` returned `e8` (0900 handler alive) and `foo;sh /data/dji/boot-adb.sh` restored root ADB `u:r:su:s0` in ~3 s. Verified `e3t_zv300`, build `29024`, `dji.prop.external_version=01.00.09.00`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024`, `androidboot.slot_suffix=2`, Enforcing; `slot show` showed `slot_1` active 0/bootable/successful 1, `slot_2` active/bootable/successful 1, counters 0, `slot_switched` absent, `startup_counter=0x2fe`, `lk_log_num=0`; EXT_CSD read via the `dji_services` RCE (`00`) showed `PARTITION_CONFIG=0x50` (boot partition 2 enabled). `/vendor` on `mmcblk0p16` was `ro` with 14 entries, `build.prop` SHA-256 `0a3d7e1a…`, `default.prop` `fd8116d7…`; internal radio `2-1 2ca3:1020` was `5000M` product C5, `dji.sdrs_agent_service=1`/`_startup=1`; no dmslice, stage, TCP 4444, adb forward or `/data/local/tmp/odji` remained. `boot-adb.sh` re-armed its 16 persistent hooks; all 16 were removed and hook count verified 0, leaving root ADB active for the current boot and `/data/dji/boot-adb.sh`/`usb_adb.sh` present. No `/system`, bootloader, RPMB/OTP/efuse or `/vendor` writes were made.

## 13. N3 1300 SDR parity, daemon A/B, pool/gate cadence and privileged metrics (LIVE, 2026-12-25)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300` build `38448` (fw `01.00.1300` generation), active slot 2, stock Enforcing, root ADB `u:r:su:s0`, boot_id `36e65f83-0d24-421e-8b6d-29d40e4995a9`; internal radio `2ca3:1020` 5000M product C5 |
| Method | **LIVE** strict `e3t_zv300_1300` volatile bring-up with the shared `TARGET_N3_1000` hook (`s2_ap_hook_n3_1000.bin` 9,185 B; pool hook `s2_ap_hook_n3_1000_pool.bin` 9,685 B), `quiet_window_probe.py` (30 samples), base scan/tune/bw/restore, hold/gain/DC restore (hold branch/clamp exact, checked gain/DC words), quiet-ring streaming/`demods8`, four fresh-hook host16 daemon sync/async arms + forced post-stream synchronous-command stall follow-up, pool widen/revert, widened route, `gate-scan 200`, antsurvey and privileged `dji_services` RT/IRQ/debugfs reads via the stock `sys_perf` transport; stock radio restore and staging cleanup |
| Evidence | `/home/lenny/.opendji-safe/n3-reground-20261225/1300-live/`: `01-bringup-1300.log`, `02-quiet-probe.json`, `03-base-parity.log`, `04-hold-gain-dc.log`, `07-quiet-ring-streaming.log`, `08-antsurvey.log`, `11-pool-widen-live.log`, `ab/` (`sync-1/async-1/sync-2/async-2` arms, `stall-*`, `async-widen-1`, `17-gate-scan-n3-1300.txt`, `17-gate-scan-status.txt`, `bad-stop/`), `12`–`14` privileged metrics/xHCI debugfs logs, `15-cleanup-radio.log`, `15-cleanup-final-state.txt`, `16-post-cleanup-readonly.txt` |

**Quiet window and bring-up parity (LIVE):** `quiet_window_probe.py` with `ODJI_STAGE_DIR=/data/local/odji` returned `CONFIRMED`: `quiet` `0x73340000..0x733bffff` 524,288 B had **0 changed bytes/0 changed pairs**, while positive control `harqram0` 491,520 B moved 10,289,666 bytes across 29 pairs (offsets 0..491,519) and the old ring bottom `shareram` 131,072 B moved 901,968 bytes across 19 pairs. Strict bring-up (no `--allow-size-mismatch`) verified pre-patch `0x89c` `0004b990 00022d91`, installed the hook at `0x51000`, expanded Band 4 (`0x08ec..0x0adf`), logged `omc_hook ret=0 task_rc=0`, `usb0bulk10 OPEN OK base=0x50020000`, enumerated `2-1 2ca3:1020` 5000M, and returned pre/post-agent `PONG` (`dump_dst=0x731d8000`). `ping`/`pool report` (`cfg0=2048/5`, `can_widen=0`), `bw 4` (`reg=0x00040a00`), `tune 0xa36` (`status=0`, `lock_ms=151`), `scan 0xa36 0x3c000` (`nsamp=16384`, `rms2=522.16`, `pk2=2195`, `rms3=461.24`, `pk3=2413`) and `restore` (`status=0`, `scan_bw=0x00040a00`) succeeded; `r32 0x5002005c` `0` → `0x731d8000` across scan.

**Hold/gain/DC restore (LIVE):** stock hold branch/clamp at `0x7302a6ec`/`0x7302f904` read `0xe027e146`/`0xfe1ff7fb`; all five gain words at `0x71276d58` stride `0x13c` were `0aec1900 06121e2d` (record 3 `06121e28`), and all eight DC words at `0x7120e4d4` stride `0x1c` were `0x01000100`. `hold on` returned `branch=0xe11ae11b clamp=0xbf004608` and a held scan (`nsamp=16384`, `rms2=1017.64`, `rms3=1043.60`); `hold off` restored the exact stock words. `gain 44 slowdc` gave `tbl0_a=0x2c2c1900 tbl0_b=0x06121e2c` with readback `0x71276d58=2c2c1900 06121e2c` and `0x7120e4d4=00000100`; `gain stock` restored the checked table0/table3/DC0/DC7 words exactly (`0aec1900 06121e2d`, `0x06121e28`, `0x01000100`) and `restore` returned status 0/`scan_bw=0x00040a00` with ping PONG.

**Quiet-ring streaming and `demods8` (LIVE):** `demods8 0x40000/0x80000/0x180000 0x04 0 -` returned 262,144 B in 58.6 ms (4.26 MB/s), 524,288 B 117.6 ms (4.25 MB/s), 1,572,864 B 341.8 ms (4.38 MB/s). `streamraw 0x100000 0x04 4 1 -` sync 1,048,576 B in 41.3 ms (24.21 MB/s); async `8192×8` 39.5 ms (25.32 MB/s, `high_water=8`); `stream 0x100000 2 0 0 -` 1,048,576 B in 171.0 ms (5.84 MB/s). After streams `ping` reported `dump_dst=0x73340000`, `r32 0x5002005c` showed `0x733b3870`/`0x733adea8`, and `restore` returned scan_bw `0x00040a00`.

**Daemon host16 A/B and stall follow-up (LIVE):** fresh bring-up preceded each 20 s arm; all four arms had `captures_short=0`, `captures_empty=0` and `stall=0`; only `async-1`/`async-2` enabled the async path and both had 0 errors/fallbacks, `high_water=8` and exact `N×1,966,080` bytes.

| Arm | t17 captures_ok | loop_ms t17 | in_mbps t17 | cpu_busy/usb/demod t17 | signal/link/cvbs t17 |
|---|---:|---:|---:|---|---|
| sync-1 | 148 | 119 | 16.4 | 95/82/13 | -48/L1/C1 |
| async-1 | 140 | 113 | 17.2 | 94/81/13 | -73/L1/C0 |
| sync-2 | 140 | 124 | 15.7 | 95/80/15 | -97/L0/C0 |
| async-2 | 152 | 115 | 17.0 | 95/78/17 | -48/L1/C1 |

Async final counts/bytes were 144/283,115,520 and 156/306,708,480; every canvas header was `OSDR 640×360 mode 1 freq 5800 ant_sel=3` with `hsync_score=100`. Signal/video state varied between arms; async did not materially reduce `cpu_usb` at t17 (78–81 vs 80–82) and loop time was mixed at t7 before 113–115 ms (async) vs 119–124 ms (sync) at t17. Forced post-stream synchronous `set-mode digital` toggles advanced `usb_calls=captures_ok` 4→7→28→31 with exact bytes 7,864,320→13,762,560→55,050,240→60,948,480, 0 errors/fallbacks/short/empty, `stall=0`; `ps` showed `D usb_start_wait_urb` only before the first digital toggle while captures advanced and `S hrtimer_nanosleep` afterwards; post-stop sync ping returned PONG. No persistent 0900-style stall reproduced.

**Pool widen, live route and gate cadence (LIVE):** pool hook reported `can_widen=1`; stock pool `2048/5`. Bench 1,966,080 B: sync 27.69/async 28.62 MB/s stock; after `pool widen 16384` (5×16,384 caps) sync 92.73, async 8192×8 92.99, 16384×8 92.34 MB/s; widened `streamraw` async 1,048,576 B/14.9 ms (67.20 MB/s, `high_water=8`); `pool revert` restored 2048/5 and async bench 28.28 MB/s. Widened async host16 arm: t7/t17/final `captures_ok` 104/256/264, `loop_ms` 62/59/65, `in_mbps` 31.3/32.9/29.9, `cpu_busy/usb/demod` 90/69/21, 90/71/19, 91/68/23, `usb_calls` 104/256/264 with exact bytes 204,472,320/503,316,480/519,045,120, `high_water=8`, 0 errors/fallbacks, `stall=0`; `ps` caught a transient `D usb_start_wait_urb` at t17 while captures advanced (no stall), and pool was reverted after the arm. `gate-scan 200` under widened async ran 200 samples over 13,622 ms (median sample dt 55 ms, range 46–138 ms); `tools/gate_stats.py` Otsu reference c3 threshold 375,276, 21 rising edges, median period **518 ms** (core 445–1020 ms, lockstep 188/200, DMA zeros 0); high-burst clusters on `max(c0..c3) >200k` gave 25 clusters median 510 ms (linear fit ~526 ms), consistent with G3 ~507 ms and N3 1000 ~510 ms. Status at scan end: `loop_ms=74 in_mbps=26.2 cpu_busy=90 cpu_usb=64 cpu_demod=26 usb_calls=204 usb_bytes=401,080,320 captures_ok=204 stall=0`. `antsurvey 0xa36 n3` returned singles rms0 139/143, pair `0x0c` rms0/1 3977/4049 corr 288 sign +1 (strong live pair; raw observation only).

**Privileged RT/IRQ/debugfs metrics under Enforcing (LIVE):** temporary stock `sys_perf` `dji_services` shells (`uid=0 context=u:r:dji_services:s0`, kernel `5.4.123-rt59-g4d0cc6697013-ab38448 #4 SMP PREEMPT_RT`, Enforcing) read `sched_rt_runtime_us=950000`, `sched_rt_period_us=1000000` (95 %), `sched_rt_latency_limit=15`, `sched_rt_pull_count=0`, `sched_rt_push_count=10`, `sched_rt_thro_sig=37`, `sched_latency_ns=10000000`, `sched_min_granularity_ns=2250000`, `sched_wakeup_granularity_ns=2000000`, `sched_migration_cost_ns=500000`, `sched_nr_migrate=8`, `sched_rr_timeslice_ms=20`, `sched_child_runs_first=0`, `sched_tunable_scaling=0`; `/proc/interrupts` (1 s delta: arch_timer +5852 across CPUs; dwc3 IRQ11 +20; xhci-hcd:usb1 IRQ12 +214; mmc0 IRQ13 +235; omc IRQ63 +311; c2d IRQ67 +96; h264enc IRQ70 +95; ddr_trace/SPI 0), `/proc/softirqs`, `/proc/stat`, `/proc/modules` readable and `/proc/iomem` 3277 B; `/proc/kallsyms` remained 0 B. xHCI IRQ12 affinity was `0-3` and all xHCI interrupts were observed on CPU0; CPUs 0–3 ran `1200000 kHz`/`userspace`. Debugfs state: `rtmon/enable=0` (latency `enable=0 overtime=1000 pid=0 print_cn=3 prio=999`, runtime `enable=0 dump_on=0 overtime=2000 pid=0 print_cn=3 prio=999`, `tick_check/enable=1`), `offcpu_trace enable=0 pid_to_trace=0 threshold_ns=10000000`. `/sys/kernel/debug/usb/xhci/xhci-hcd.1.auto` exposed `reg-cap`, `reg-op`, `reg-runtime`, `reg-ext-*` and ring/port directories: `HCCPARAMS1=0x0220fe6c` has `MaxPSASize=0xf` (host controller stream-array capability present) while runtime device descriptors still expose `MaxStreams=0`; `HCSPARAMS1=0x02000140` (64 slots, 1 interrupter, 2 ports), `USBCMD=5`, `CONFIG=0x40`, `IR0_IMOD=0xa0`, protocol 00 rev `0x02000402` and protocol 01 rev `0x03000002`.

**Anomalies and cleanup (LIVE):** an initial ungraceful daemon kill (before the runner sent `set-mode digital` before `kill`) left the hook wedged (`post_ping -75bulk IN`, then stock re-enumeration); it is preserved under `ab/bad-stop/` and excluded from results. Final cleanup ran `restore` status 0, `odji_analog_start.sh --stop` reset Sparrow2 to stock `2-1 2ca3:1020 5000M C5`, removed `/data/local/odji`, and verified `/system`/`vendor` `ro` (`mmcblk0p16`, 29 entries, `build.prop` SHA-256 `4169a1c4…`), boot_id/slot unchanged, Enforcing, stock `pwr.bin` md5 `00329298…`, no daemon/dmslice/stage/`adb forward`, 0 hooks and no TCP 4444 listener in `16-post-cleanup-readonly.txt` (the 17-hook count in `15-cleanup-final-state.txt` was a transient unrelated Tinkerglass `sys_perf` test process, confirmed gone ~43 s later in `16-post-cleanup-readonly.txt`). N3 1000 D-cache live validation (N3 1300 completed in §14) and live TX remain open; N3 1100 awaits live validation.

## 14. N3 1300 M7 D-cache live preflight, quiet probe and A/B (LIVE, 2026-12-25)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, build `38448`, slot 2, Enforcing, root ADB `u:r:su:s0`, boot_id `9545f76b-364e-44f5-8868-89c9bd4b8945` |
| Method | **LIVE** `ODJI_M7_DCACHE=1` hook build/stage, full read-only 16-region AP MPU/CCR preflight, `quiet_window_probe.py` (30 samples), smoke, 8 interleaved 256 KiB `demods8` pairs, 3 x 1.5 MiB pairs, phase-stream corruption analysis, post-run MPU/CCR re-check, stock radio restore and stage cleanup; fresh minimal backup (`env`, `boot0`, `boot1`, `panic`) |
| Evidence | `/home/lenny/.opendji-safe/n3-reground-20261225/dcache-live-20261225/` (`02b-build-artifacts.txt`, `04-bringup-1300-dcache.log`, `05-preflight-ccr-mpu-head.txt`, `06-mpu-table-live.txt`, `07-quiet-probe.json`, `08-smoke.txt`, `09-ab-8pairs.log`/`.json`, `10-corruption-analysis.*`, `10b-long-correlation-detail.txt`, `11-long-1536k.txt`, `11b-long-repeat-pairs.txt`, `12-post-mpu-table.txt`, `13-pre-cleanup.txt`, `14-cleanup-radio.log`, `15-final-device-readonly.txt`, `ab/`) |

**Preflight and build (LIVE):** `ODJI_M7_DCACHE=1 sh sdr/build.sh` built
`s2_ap_hook_n3_1000.bin` 10,044 B SHA-256 `e4f2b707e8fbc88eb4d2b48df9db0eeab0d09047bc3aedbe85ac50a9cae4f2b1`
(entry `0x51000`, 0 undefined symbols). Live `CCR=0x00040200`, `MPU_TYPE=0x00001000`,
`MPU_CTRL=0x00000001`, `MPU_RNR=0x0c`, `CCSIDR=0xf007e019`; the full 16-region
table matched the static §2.5 audit (R0..R11 exact, R12 base `0x73000000` RASR
`0x1308002b`, R13..R15 disabled) and was unchanged after all runs. Strict
`e3t_zv300_1300`/`za530_lite` volatile bring-up succeeded (`omc_hook ret=0`,
`usb0bulk10 OPEN OK`, pre/post PONG). The unit's active root radio set at session
start was `wa020` (`pigeon_current_type=wa020`, root `ap.img` 315,264 B md5
`fc61e678…`, `l1c.img` 628,032 B md5 `fd4d4f47…`, active `cp_nvram.bin` md5
`b1cc545f…`), predating this session; see [m7-dcache §2.6](m7-dcache.md) for the
CP-NVRAM side effect (`b1cc545f…` → `1b66394c…`) when the stock service ran with
the staged `za530_lite` set. No `/vendor` or `/cali` write was issued by the
harness.

**Quiet probe and A/B (LIVE):** `quiet_window_probe.py --adb 987654321ABCDEF
--samples 30 --interval-ms 100` with `ODJI_STAGE_DIR=/data/local/odji` returned
`CONFIRMED`: quiet `0x73340000..0x733bffff` 0 changed bytes/0 pairs, `HARQRAM0`
10,202,129 changed bytes/29 pairs, `shareram` 1,091,856 changed bytes/23 pairs.
Smoke uncached/cached: 262,144 B both (4.24/4.12 MB/s). Interleaved 8 pairs at
`bw=4`, `ant=0x04`, 256 KiB: uncached median **3.83 MB/s** (3.35–4.18) vs cached
**4.64 MB/s** (4.32–4.92), +21%; all 16 runs exact 262,144 B, no refusal/
`0xe0000005`/bulk `-108`, and every `ping`/`restore`/CCR/R13/RNR check passed.
Three 1.5 MiB pairs: uncached/cached **4.32/4.93**, **4.20/4.68** and **4.24/4.93
MB/s** (1,572,864 B each). Every phase file had unique 32-byte blocks
(8,192/8,192 short, 49,152/49,152 long); short raw lag ACF |r|≤0.0073,
ring/frame lags; two of three long cached runs raw lag spikes ≤0.0026 and
first-difference |r|≤0.0009. One initial cached long capture showed a slow
DC-bias transient (raw r=0.0368/0.0408 at 61,440/32,768) with first-difference
0.0012/0.0004 and two clean repeat runs; noted as non-reproduced slow bias, not
sample-level periodic corruption. Cleanup restored stock `2ca3:1020` 5000M
product C5, `dji.sdrs_agent_service=1`, removed `/data/local/odji`, kept
`/vendor` ro 29 entries/build.prop unchanged, boot_id/slot/Enforcing unchanged,
no hooks/listener/forward; stock UI was untouched and PWM buzzer stayed disabled
(`enable=0`, `duty_cycle=0`). Daemon bit-25 route and 30-minute soak remain
follow-ups; `ODJI_M7_DCACHE` remains off by default. N3 `1000` live D-cache and
the slot round trip were completed later the same day (§16).

## 15. N3 1300 all Sparrow2 variant plaintexts + read-only telemetry (LIVE, 2026-12-25)

After the operator switched the UI target back to O4 Air Unit
(`pigeon_current_type=za530_lite`, root AP/L1C hardlinked to `za530_lite`,
active CP NVRAM linked to `nvram_za530_lite`), all eight Sparrow2 variant sets
on N3 `1300` were staged volatilely through LK and dumped over UART:
`universal`, `wa020`, `wa030`, `wa520`, `wa521`, `wa530`, `za530_lite` and
`za530_pro`. Every AP and L1C chunk matches its `IM*H` container `plain_cksum`;
the full per-variant sizes, MD5s, load addresses and archive comparisons are in
[`zv300-1100-1300-plaintext.md` §7](../firmware/zv300-1100-1300-plaintext.md#7-n3-1300-sparrow2-variant-plaintexts-live-2026-12-25).
`wa020`/`wa520`/`wa521` are identical to the 0900 P5 plaintexts, `wa530`
changed, `universal`/`wa030` are new in `1300`, `za530_lite` equals the prior
live `1300` dump, and `za530_pro` differs from `za530_lite` by 66 AP + 8 L1C
BLLK bytes with identical L1C2 (no live hook validation yet; only
`za530_lite` has the verified `TARGET_N3_1000` profile). Each LK session restored
stock `2ca3:1020`; no `/vendor`, `/cali` or flash writes were issued by the
dumps. Evidence: `/home/lenny/.opendji-safe/n3-all-variants-20261225/`
(`SUMMARY.txt`, `plaintext/`, `logs/`, `telemetry/`).

A read-only `omc-v1` snapshot on stock `1300` decoded cleanly with
`n3_telemetry.py` (`start=4`, median SoC `55.0 °C`, pack `6569.44 mV` from
`voltage1=304 mV`, key `release`, diopter `1372/1170 mV`; one stock-state
sample; the M7 `0x0d/0x1a`/`0x0d/0x02` payloads were captured later, see
[telemetry](radio-control-and-telemetry.md)). Read-only SD-OS preflight
confirmed slots `slot_1 0/1/1` (1000 fallback), `slot_2 1/1/1` active, SD labels
`N3BOOT/N3ROOT/N3VIDEO/N3VENDOR`, `kexec_loaded=0`/`crash_loaded=1`; its two
`FAIL`s are expected old-`0900` build/vendor-count assertions
(`38448`/29 entries), not device faults. Because the pack read ~6.57 V (low),
reboot/flash/slot-switch/SD-OS kexec and RF/TX gates were not attempted in this
session. The PWM buzzer was kept muted via an on-device `pwm1` unexport loop
plus host reconnect watchdog; no beeps were triggered by the automation and the
loop remains active until the operator ends the session.

## 16. N3 1000 slot round trip, live D-cache and 1300 SD-OS kexec (LIVE, 2026-12-25)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`: slot 1 build `32056` (`bccdcbc8…`) for D-cache, then slot 2 build `38448` (`cf7f3798…`, then `6b0a00e8-8eae-4ddc-a6f5-0ff773d84c4e` after SD-OS rollback), Enforcing, root ADB `u:r:su:s0` |
| Method | **LIVE** verified-backup slot switch, strict volatile D-cache bring-up/preflight/quiet probe/A-B on N3 `1000`, stock radio restore, guarded slot return to `1300`, raw ext4 card payload verification, controlled one-shot SD-OS `kexec -e` and rollback with DCS recovery |
| Evidence | `/home/lenny/.opendji-safe/n3-live3-20261225/` (`slot-switch-1000/`, `slot-switch-back-1300-01.txt`, `dcache-1000/`, `sd-card-raw/`, `sd-os-kexec-01-…07-*.txt`, `24`–`26-*`, `cali_*_final_za530.bin`) |

**M7 telemetry and codec logger.** Temporary stock `dji_services` shells under
Enforcing captured live M7 `0x0d/0x1a`/`0x0d/0x02` payloads (`real_soc=63%`,
`7280→7300 mV`, `27.0 °C`, flags 0; dynamic `soc_pct=63`, other fields zero;
`0x0d/0x27=01`, `0x0d/0x44 data=02=000000`, `0x0d/0x60` timeout `-1002`) and a
repeat `omc-v1` snapshot (median `61.0 °C`, `voltage1=305 mV` → decoded pack
`6591.05 mV`, key release, diopter `1341/1084 mV`; M7 vs OMC pack values kept
separate). Details: [telemetry](radio-control-and-telemetry.md). An active
`e3t_h264_testenc` logger bench on stock `1300` Enforcing encoded PAL
`640×288@50` and NTSC `640×240@60` 10-frame H.264 High `yuv420p` (19,246 B each,
ffmpeg decode clean, logged/unlogged PAL byte-identical) with 73 decoded ioctl
records per run (24 `codec-h264e`, 41 `ion`, 8 `codec-cdma`; all 19
`0x80086301..0x80086313` cdma requests mapped from module DWARF/disassembly);
`dji_services` preload mapping failed and the `/tmp` tmpfs path was blocked for
both `dji_services` and `su`, so staging used `/data/local/odji/codec`.
Details: [Analog DVR design §7](analog-dvr-design.md#live-codec-logger-active-bench-2026-12-25-n3-1300-stock-enforcing).

**Slot switch 1300 → 1000 and live D-cache.** Pre-boot backups (`env`
`5dfbda19…`, `boot0` `5c423178…`, `boot1` `ee3a51f8…`, `panic` `b1dcfe03…`)
matched the live partitions. `slot_switch_commands('1')` via a temporary
`dji_services` shell set `slot_1.active/bootable/successful=1/1/1`,
EXT_CSD `PARTITION_CONFIG=0x48`, `boot.mode=none` and zero counters; the cold
reboot did not bring ADB back within 160 s, so the DCS tar fallback
(`odji_sw1.tar`) recovered root ADB on slot 1 build `32056`, boot_id
`bccdcbc8…`. Slot 1 verified `pigeon_current_type=za530_lite`, root AP md5
`9c06b4b1…`, L1C md5 `ceb95f5d…`, `/vendor` ro 14 entries, radio
`2ca3:1020` 5000M C5, and active CP-NVRAM changed to `bc2e5e83…` (prior 1300
value `fb363ef9…`; original pre-D-cache `9f9ce196…` not restored). The strict
`e3t_zv300_1000` volatile bring-up loaded the 10,044 B D-cache hook
(`e4f2b707…`) with 12 stock images (`0x89c=0004b990 00022d91`), expanded L1C
Band 4, logged `omc_hook ret=0`, `usb0bulk10 OPEN OK` and pre/post PONG.
Pre/post MPU/CCR table matched the §2.5 audit (`CCR=0x00040200`, `MPU_TYPE=
0x1000`, `MPU_CTRL=1`, RNR restored `0x0c`, R12 `0x73000000`/`0x1308002b`,
R13–R15 disabled). Quiet probe `CONFIRMED` (quiet 0 changed bytes/0 pairs;
`harqram0` 10,293,417 bytes/29 pairs; `shareram` 949,440 bytes/20 pairs). Smoke
uncached/cached 262,144 B at 3.66/4.69 MB/s; 8 interleaved 256 KiB pairs median
**3.92 → 4.545 MB/s** (+16%, ranges 3.64–4.29 vs 4.18–4.81); 3 x 1.5 MiB pairs
uncached/cached **4.18/4.51**, **4.27/4.60**, **4.11/4.57 MB/s**. All bytes
exact, no refusal/`0xe0000005`/bulk `-108`, every `ping`/`restore`
(`scan_bw=0x00040a00`)/CCR/R13/RNR clean; all 32-byte blocks unique and
first-difference lag correlation ≤0.0070 short / ≤0.0034 long (raw slow-bias
up to 0.048 in cached and uncached long runs, matching the 1300 note). Stock
radio restored on slot 1; guarded switch back to slot 2 (EXT_CSD `0x50`) plus
DCS fallback (`odji_sw2.tar`) returned build `38448` slot 2 boot_id
`cf7f3798…` with `za530_lite` AP `fd48d154…`/L1C `1d3c9e2b…`, `/vendor` ro 29
entries, hashes `4169a1c4…`/`faf80fc5…`, 0 hooks and mute loop alive. Full
D-cache tables: [m7-dcache §2.7](m7-dcache.md#27-n3-1000-live-d-cache-ab-and-slot-round-trip-live-2026-12-25).
The N3 `1300` daemon bit-25 AP8 route and 30-minute soak were completed on
2026-12-25/26 (§17).

## 17. N3 1300 daemon bit-25 D-cache route and 30-minute AP8 soak (LIVE, 2026-12-25/26)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, build `38448`, slot 2, Enforcing, root ADB `u:r:su:s0`, boot_id `6b0a00e8-8eae-4ddc-a6f5-0ff773d84c4e` (no device reboot) |
| Method | **LIVE** strict volatile D-cache hook bring-up, 15 s uncached/cached AP8 daemon arms, continuous 30-minute cached AP8 daemon soak with periodic `analog.status`/`omc-v1`/PWM-mute sampling, post-run ping/restore/CCR/RNR/R13 checks and stock radio restore; no UI/audio interaction |
| Evidence | `/home/lenny/.opendji-safe/n3-live4-20261225/` (`03-bringup-1300-dcache-live4.log`, `04-dcache-smoke.txt`, `05-daemon-ap8-short/`, `06-daemon-ap8-soak30/`, `12-codec-named/`, `13-final-telemetry-services.txt`, `15-post-soak-state.txt`, `18-final-cleanup-state.txt`) |

**Wiring and host checks.** `sdr/s2_sdr_daemon.c` sends a3 bit 25 on the
non-progressive AP8 `read_ap8_window` route for N3 and G3 when built with
`ODJI_M7_DCACHE=1`, retries once uncached on hook refusal (`0xe0000005`), and
reports `m7_dcache`/`m7_dcache_fallbacks` in `analog.status` only in that build.
The default build leaves the flag zero and is unchanged; progressive
`receive_ap8` was left unchanged (a short exploratory run did not complete in
10 s and is not counted). `ODJI_PROFILE=1 ODJI_M7_DCACHE=1 sh sdr/build.sh`
built the daemon 323,448 B SHA-256 `b0f0de3c…`; the profile default daemon was
319,240 B SHA-256 `07e77df1…`. `sdr/test_n3_ap8.sh`, `test_n3_sdr_contract.py`,
`test_codec_abi.c` and `test_n3_codec_log.py` pass; flow index updated to 203
records (adding `status-m7_dcache`/`status-m7_dcache_fallbacks`). The strict
`e3t_zv300_1300` bring-up with the 10,044 B D-cache hook (`e4f2b707…`) returned
`omc_hook ret=0`, `usb0bulk10 OPEN OK`, radio `2ca3:1020` 5000M and pre/post
PONG; `demods8` smoke was 4.03 MB/s uncached vs 4.35 MB/s cached
(`CCR=0x00040200` at rest).

**Short AP8 arms.** Same D-cache hook, `--route ap8 --ant rx0 --target n3
--canvas-shm`, `band 4 ch 5 5800 MHz`, 15 s each: uncached daemon frames 22,
`in_mbps=3.3`, `loop_ms=474`, `signal_db=-73`, `ap8_commands=23`; cached daemon
`m7_dcache=1`/fallbacks 0, frames 26, `in_mbps=3.5`, `loop_ms=437`,
`signal_db=-71`, `ap8_commands=32`; both had `stall=0`, post `ping` PONG,
`pwm1` absent and mute loop alive (single pair, not interleaved).

**30-minute soak.** Cached daemon ran continuously 23:44:23–00:14:23
(`uptime_s=1798`, 59 sampled points): final `frames=3707`, `in_mbps` median
**3.6** (3.5–3.6 after startup), `loop_ms` median **433** (one 696 ms
transient), `signal_db=-74`, `temp_c=72`, `ap8_commands=3730`,
`ap8_published=46`, `fields=47`, `fields_qualified=47`, `fields_short=18`,
`fields_empty=12`, `free_wraps=14890`, `stall=0`, `m7_dcache=1` and
`m7_dcache_fallbacks=0` in every sample; sampled SoC median 69.333–71.75 °C
(median 71.25 °C), `voltage1` 325–411 mV; every sample saw `pwm1_absent` and
`mute_loop_alive`. Post-soak `ping` PONG (`dump_dst=0x73340000`), `restore`
`status=0`/`scan_bw=0x00040a00`, `CCR=0x00040200`, `RNR=0x0c`, R13
`RASR=0`; cleanup restored stock `2ca3:1020` 5000M C5 with no daemon.

**Named codec logger + final telemetry.** A follow-up named-logger PAL run as
`su` (library 12,488 B SHA-256 `d1ec1632…`, still under `/data/local/odji`)
produced the same 19,246 B stream SHA-256 `14860142…` and captured live CDMA
values: `CDMA_GET_REG_BASE=0xf3c0d000`, `CDMA_GET_REG_SIZE=4096`,
`CDMA_GET_AVC_CHAIN_ADDR=0x20906000`, `CDMA_GET_AVC_CHAIN_SIZE=1024`, reserve
AVC chain IDs 34/35 and release 34/35 (73 records). Final read-only M7 payloads
read `real_soc=54%`, `6982 mV`, `31.0 °C`, `flags_raw=2`; final OMC snapshot
median `71.0 °C`, `voltage1=381 mV` (key release 1713 mV, diopter 1226/961 mV).
Active `za530_lite` CP-NVRAM was refreshed again by stock service starts to
`8fc140d6293077eb6e774b53488f3984` (pulled as
`cali_cp_nvram_final_live4_8fc140d6.bin`), inactive `nvram_wa020` remains
`1b66394c…`. Final state: stock build `38448` slot 2 boot_id `6b0a00e8…`,
Enforcing, `/vendor` ro 29 entries, radio `1020` 5000M C5, no daemon, 0 hooks,
no adb forward, `/data/local/odji` removed, `/tmp` custom test dirs removed,
`pwm1` absent, mute loop alive. The `/tmp` codec tmpfs path was tested and is
blocked under stock Enforcing (`dji_services` cannot map the preload from
`dji_services_tmpfs`; `su` cannot read/write `/tmp` files). See
[m7-dcache §2.8](m7-dcache.md#28-n3-1300-daemon-bit-25-route-and-30-minute-ap8-soak-live-2026-12-2526).

**Raw SD-card gate and 1300 one-shot SD-OS kexec/rollback.** Mounting SD
`mmcblk1p2` read-only was denied for both `dji_services` and `su`, so a
read-only raw ext4 parser over root-ADB block reads verified `.n3-boot`
without mounting: `DISABLED` present, `payload.sha256` 5/5 (`Image`
`499e8c61…`, DTB `0fb1ce83…`, rootfs `c86db7a0…`, bootargs `bf4978c2…`,
root_uuid `34fcf6db…`), and `n3_sdos_preflight.py --card-root` passed 3/0/0.
Stock preconditions on `1300`/38448 (`kexec_loaded=0`/crash 1/disabled 0, crash
region `01e00000-029fffff`, slot 2 active/EXT_CSD `0x50`, `/vendor` ro 29,
pwm1 absent) were recorded; `kexec -c -l` from staged `/data/local/odji/n3boot`
gave `kexec_loaded` 0→1→0 with crash slot staying 1, and `kexec -c -e` booted
SD OS in ~9 s as `N3SDADB` (boot_id `1118694d…`, build `29024`, Permissive,
`init_rc=/sdsvc.x`, eMMC absent, N3ROOT `/data` rw, pstore `console-ramoops-0`
47,472 B preserved, `pwm1` absent, dmesg `N3DM_FAILED`). `/system/xbin/busybox
reboot -f` returned stock; ADB was off and DCS fallback (`odji_sw3.tar`)
restored root ADB after ~75 s. Final stock `1300` slot 2 build `38448`
boot_id `6b0a00e8…`: Enforcing, `init_rc` empty, `kexec_loaded=0`/crash 1,
`/vendor` ro 29 entries (`build.prop` `4169a1c4…`, `default.prop`
`faf80fc5…`), radio `2ca3:1020` 5000M C5, EXT_CSD `0x50`, `crash_counter=0`/
`wipe_counter=0`/`bootrom_change_num=0`/`lk_log_num=0`, `slot_switched` absent,
0 hooks, DCS/stage removed, `pwm1` absent and one mute loop alive (pid 2027).
Active `za530_lite` CP-NVRAM ended at `6dfec10e…` (pulled copy
`cali_cp_nvram_final_za530.bin`), inactive `nvram_wa020` stayed `1b66394c…`;
post-rollback raw card check repeated `DISABLED` + payload 5/5 unchanged, while
SD-OS mounted the data tree rw so data-tree logs may have changed. Cold-boot
stress, kill/cancel/card-absent and residual eMMC delta/dvr gates remain open;
the newer host-staged `c84c71cb…` card payload remains undeployed.
