# N3 SDR baseline, runtime USB descriptors and passive kprobe observability (Phase 5)

[SDR](README.md) · [Permissive SDR host](permissive-sdr-host.md) · [N3 bench](n3-bench.md) · [N3 analog cadence](n3-analog-cadence.md) · [N3 USB host/OTG baseline](../digital-video/n3-usb-host-otg-baseline.md)

| Field | Value |
|---|---|
| Device / firmware | N3 `e3t_zv300`, fw `01.00.0900`, build `29024`, kernel `5.4.123-rt59-g9f5c230d0af7-ab29024`, stock Enforcing slot 2, boot_id `1f995947-2f49-4a4a-9ddc-471357b85a5f` |
| Date | 2026-12-22 (descriptor/offline), 2026-12-23 00:0x CET (live tracer window) |
| Method | **LIVE** read-only root-ADB (`adb -t 13`, `su:s0`) sysfs/descriptor/SPI/GPIO/CPUfreq census; **LIVE** passive GPL v2 kprobe module on stock Enforcing via the labelled ext4 carrier; **STATIC** code/export analysis of `s2_sdr_daemon`, `s2_usb3_ctl`, `usb_bulk`/`usb_async`, `s2_ap_hook`, `s2_ap_bringup`; **HOST-TEST** fake-ioctl/QEMU tests of the opt-in daemon async adapter; existing 2026-12-22 SD-OS profile data reused as **LIVE SD-OS**. Passive read-only pass: no GPIO writes, `dji_sdrs_agent` changes, module writes to hardware or card/eMMC changes. |
| Evidence | **LIVE** N3 runtime USB descriptors, SPI/GPIO/CPU state, passive kprobe counters; **STATIC/HOST-TEST** daemon/pool/stream analysis and opt-in async adapter; **HYPOTHESIS/OPEN** live daemon depth-N A/B, N3 pool widen, clean N3 ap8 ceiling and N3 ~507 ms cycle |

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

### 2.3 Still missing / blocked without active bench

- **Daemon depth-N async live A/B**: the opt-in adapter is implemented and host-tested (§7), but no live N3 `cpu_usb`/`loop_ms`/`in_mbps` A/B was run; that needs an approved SD-OS or volatile-hook bench. Also pending: live `sched_rt_runtime_us`/`sched_rt_period_us` (denied to `su` under Enforcing; need `dji_services` or permissive), actual `SCHED_FIFO`/`CAP_SYS_NICE` A/B, xHCI IRQ affinity and `RT_MON`/`OFFCPU_TRACE` readings. `CONFIG_RT_MON`, `CONFIG_RT_THROTTLE_MON`, `CONFIG_OFFCPU_TRACE`, `CONFIG_LTCMON` are built in; debugfs `rtmon`/`offcpu_trace` directories exist but are denied to `su`. `CONFIG_RT_GROUP_SCHED` is absent (global RT tunables remain).
- **N3 `ODJI_USB_POOL_WIDEN=1`**: radio-side hook `CMD_USB_POOL` id 19 (`ODJI_POOL_MAGIC 0x0d1b0001`, default `ODJI_USB_POOL_WIDEN=0` / `ODJI_USB_POOL_NODE=16384`, size 512-aligned `0x1000..NODE`, status 6 on invalid); `s2_ap_bringup.py --allow-size-mismatch` is needed because live N3 `ap.img=330,848 B` vs `EXPECTED_AP_SIZES["e3t_zv300"]=298688`. This requires volatile radio bring-up (stops `dji_sdrs_agent`, pulses GPIO0, writes AP/L1C RAM and stages `/data/local/tmp`), which was **not** done in this read-only pass.
- **Clean N3 ap8 ceiling, N3 ~507 ms cycle**: need hook bring-up + live RF/DFE or a faster sampler than the daemon's ~7 Hz loop; not available read-only and not performed. Do not confuse G3 values with N3.
- **Missing-chip/other**: this passive pass made no radio register writes; the default hook leaves TXDFE `0x52080000..0x5209ffff` writable for TX/RX and blocks only CP/TX release `0x50013150..0x5001315f`.

## 3. Phase 5.3 decision: native bulk-IN module NOT triggered

The conditional native host `.ko` for `2ca3:1020` iface 10 is **not built**:

1. Existing usbfs depth-N already saturates the device-side 5×2 KiB pool at ~30–34 MB/s on N3; a host driver cannot lift the device pool.
2. There is no daemon depth-N baseline; current `cpu_usb` 70–88% is synchronous depth-1 wall time, so any residual cost above userspace async is unmeasured.
3. The Bulk Streams branch is **false** in live descriptors: every SS companion advertises `bMaxStreams=0`/`bMaxBurst=0` and all bulk endpoints `wMaxPacketSize=1024`; `usbfs` cannot submit streams and `usb_alloc_streams` is GPL-only.
4. G3 ap8/cycle/DFE limits and the 916 ms/1001 ms replay CPU-budget deficit are not host-USB-driver solvable; a GPL v2 module carrying GPL-only USB exports adds crash/recovery/ABI risk for unproven gain.

Re-open 5.3 only if a daemon depth-N async A/B shows meaningful remaining CPU/jitter over usbfs, or runtime descriptors are changed to advertise streams and a host xHCI stream capability is confirmed.

## 4. SPI / GPIO / timing read-only surface

- SPI: `spi1.0` (`spi@f802b000/master_nrf52810_rx@0`, modalias `spi:wl-nrf52810-master`) is bound to driver `dji,wl-nrf52810-master` (`spi_nrf52810_rx`, live coresize 24576, srcversion `95C8E75F1D2294FE00010BE`). Modules `spi_slave_nrf52810_rx` (live, refcnt 2, coresize 290816, srcversion `312F50CCE780AB6C240FCEB`, no params), `spi_slave_core` and `spi_slave_syns` are loaded; `spi-dw-slave` bound at `f8048000.spi_slave`. `/proc/modules` and debugfs are denied to `su:s0` under Enforcing; module state was read from `/sys/module/*`.
- GPIO sysfs exports read-only: `gpio0=out/1`, `gpio56=out/1`, `gpio83=out/1`, `gpio91=out/0`, `gpio93=out/1`, `gpio96=out/1`, `gpio99=out/1` (active_low=0, edge=none); chips `gpiochip0..3` bases 0/32/64/96. **No exports/unexports or value writes were made**; do not write GPIO 0/96/99 (reset/power/FEM).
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

1. **Daemon depth-N async live A/B (implemented, host-verified; live pending):** on an approved SD-OS or volatile-hook bench with IPC/output under `/tmp`/SD rootfs, build with `ODJI_PROFILE=1`, run the same route/window with `ODJI_USB_ASYNC=0` and `ODJI_USB_ASYNC=1` (`ODJI_USB_ASYNC_CHUNK=8192 ODJI_USB_ASYNC_DEPTH=8`, `ODJI_ROUTE=host16`), and compare `analog.status` `cpu_usb`, `loop_ms`, `in_mbps`, frames, `usb_*` stats and canvas/state equality. Default sync path unchanged; progressive AP8 remains sync. Only then revisit 5.3.
2. **N3 pool widen / clean ap8 ceiling / ~507 ms cycle** need an approved volatile hook bring-up (GPIO0/service state) or SD-OS boot; not done in this read-only/passive step.
3. **Read-back privileged metrics**: read `sched_rt_runtime_us`/`period_us`, xHCI IRQ affinity and debugfs `rtmon`/`offcpu_trace` via `dji_services`/permissive during an analog run to separate CPU-budget vs scheduling-tail effects.
4. **UVC/VBUS/data items** from Phase 4.3 remain separate active bench items; use the default hook build (TXDFE writable, CP/TX release guarded).

## 7. Daemon depth-N async opt-in (host-verified)

- **Files:** [`sdr/usb_async.h`](../../sdr/usb_async.h), [`sdr/usb_async.c`](../../sdr/usb_async.c), [`sdr/test_usb_async.c`](../../sdr/test_usb_async.c); daemon wiring in [`sdr/s2_sdr_daemon.c`](../../sdr/s2_sdr_daemon.c); launcher env in [`sdr/odji_analog_start.sh`](../../sdr/odji_analog_start.sh); build/CI/test wiring in `sdr/build.sh`, `sdr/test_n3_ap8.sh`, `.github/workflows/test.yml`.
- **Flags/env:** default off (`usb_async_config_init` sets `enabled=0 chunk=8192 depth=8`). `--usb-async` enables; `--usb-async-chunk` accepts strict digits 1024..65536; `--usb-async-depth` accepts strict digits 1..32; tuning without enable or invalid values exits 2 before USB open. Launcher exposes `ODJI_USB_ASYNC=1`, `ODJI_USB_ASYNC_CHUNK`, `ODJI_USB_ASYNC_DEPTH` with matching bash validation; startup prints `s2_sdr_daemon: usb_async enabled chunk=... depth=...`.
- **Data path:** OUT requests, 16-byte response headers, small/control payloads and progressive `receive_ap8` remain synchronous. When enabled, `s2_cmd_impl` routes large bulk-IN payloads (`len >= 16384`, commands 5 `IQ_CAPTURE`, 12 `IQ_STREAM_I8`, 13 `IQ_STREAM_RAW`, 15 `IQ_DEMOD_S8`) through `usb_async_stream` (depth-N pool with one spare buffer, `usb_bulk_stream` state machine, EP 0x8b bulk URBs with submit/Ndelay-reap/cancel, idle timeout from command `tmo`, exact-size sink into the payload buffer, synchronous fallback for submit refusal). Failure returns error; no partial payload is accepted. Host tests performed no target hardware, register, GPIO or service operations; same claimed iface 10 fd. If cancellation cannot reap every submitted URB (ioctl error/reap deadline), the static URB/pool adapter is poisoned (`-EBUSY` on later streams) and `bulk_xfer()` rejects all synchronous bulk I/O on that fd too, until the daemon closes the usbfs fd and calls `usb_async_reset()`; Linux `USBDEVFS_DISCARDURB` enters usbfs `proc_unlinkurb()` → `usb_kill_urb()`, which may itself block in the kernel on a wedged endpoint, so the adapter's poll deadline bounds only completion reaping, not the discard syscall itself.
- **Status:** when enabled, `analog.status` adds `usb_async=1`, `usb_chunk`, `usb_depth`, `usb_calls`, `usb_bytes`, `usb_high_water`, `usb_fallbacks`, `usb_fallback_bytes`, `usb_errors` (documented in `docs/reference/odji-sensor-api.md`; 9 new flow-index `status-usb_*` records). When disabled no status keys change.
- **Host verification:** `sdr/test_usb_async.c` fake-ioctl suite passes config/parse validation (including leading zeros), pure async out-of-order byte-exact stream (high-water=depth, no sync fallback), initial submit refusal full fallback, mid-stream refusal prefix+fallback exact bytes, failed URB prefix/cancel (discard pointer identity + reapable cancelled completion), reap idle timeout and incomplete-cancel poison plus close/reset recovery, sink error cancel/prefix, short-URB FIFO top-up byte order, max depth 32 / max chunk 65536 streams, and disabled/sync-failure handling. `test_usb_bulk.c` 98/98 checks pass; `test_sdr_stage_dir.py` 7/7 passes (includes async env args, invalid env rejection before builds/deploy/adb, leading-zero acceptance); `test_n3_ap8.sh` QEMU builds scalar+parallel with `usb_bulk.c usb_async.c`, runs all `--verify-ap8*` modes with matching scalar/parallel hashes (e.g. fixture verify `hash=3181742927056550983`), and checks `--usb-async` help/invalid rc2 without opening USB. Contract tests updated; `flow_index.py --write` updated 186 records and snapshot. **Not yet live-verified**: no daemon async A/B on N3 hardware in this pass.
