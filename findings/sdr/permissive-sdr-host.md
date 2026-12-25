# Runtime permissive and host kernel-driver scope for Sparrow2 SDR/USB

**22 December 2026.** Scope: Goggles N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`) host
Linux (`5.4.123-rt59-g9f5c230d0af7-ab29024`, arm64, SMP PREEMPT_RT), plus Goggles 3
(`e3t_zv902`, fw `01.00.1400` build `32055`, and `01.00.1600` build `38460`) evidence
where cited. This page is a documentation synthesis: no host kernel driver, usbmon capture
or kprobe trace on an N3 is recorded in this repository. Driver and tracing proposals are
marked **HYPOTHESIS** unless noted otherwise. Kernel configuration and N3 `0900`
export facts added on 2026-12-22 come from embedded `autoconf.h` in `kheaders.ko`
(N3 `0900`, G3 `1400`/`1600`) and the N3 `0900` production kernel
`__ksymtab`/`__ksymtab_gpl` (**STATIC**).

**Terminology.** The repository calls the Sparrow2 radio die's Cortex-M7 application core
(`SDRAP`) the **AP**. It runs FreeRTOS with CherryUSB; there is no Linux `.ko` interface
on it. The PR #92 `.ko` and the host driver discussed here run on the **E3T** host SoC
(quad Cortex-A55, Android 9 / Linux `5.4.123-rt59`). Radio-side changes use the volatile
`s2_ap_hook` ITCM hook (`sdr/s2_ap_hook.c`), not a Linux module.

## 1. What runtime permissive and a resident host `.ko` can change

### 1.1 Runtime permissive (PR #92)

**LIVE** on one N3 (`e3t_zv300`, fw `01.00.0900`, build `29024`), 2026-12-21 and
the hardened stock-Enforcing validation 2026-12-22, tool
[`tools/root/n3_selinux.py`](../../tools/root/n3_selinux.py), documented in
[SELinux runtime permissive](../root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module)
and [n3_selinux hardening §6.2](../root-and-security/n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22).

| Item | Observed or documented behaviour |
|---|---|
| Mechanism | A kernel module writes `0` or `1` to `/sys/fs/selinux/enforce`, then returns `-ECANCELED` so nothing stays loaded. |
| Loading path | `dji_services` may load modules only from `system_file`-labelled files; the tool builds a 4 MiB ext4 image with that label in an all-zero slice of the inactive vendor slot, maps it read-only with `dm-linear` (the kernel has no loop driver), and loads the module from it. |
| Module | `tools/root/n3_selinux_mod.c`; `license=MIT`, freestanding, no kernel headers, hard-coded `struct module` offsets for kernel `5.4.123-rt59` arm64, `import_ns=VFS_internal_I_am_really_a_filesystem_and_am_NOT_a_driver` for `kernel_write`. |
| Commands | `status`, `enable`, `disable`, `restore` work end to end on the tested unit; `restore` zeroes only a slice holding this tool's image and removes `dmslice` from active `/vendor` (when absent it temporarily installs the host helper from `--build` and removes it again). `/system` is not written. |
| Persistence | Permissive state lives in RAM; after reboot the unit is Enforcing again. `enable` writes the image and `dmslice` to disk until `restore`. |
| Prerequisites and limits | Profiles pin N3 `0900` (`e3t_zv300` / build `29024`) and N3 `1000` (`e3t_zv300` / build `32056`; live runtime `dji.prop.external_version` can be stale `01.00.09.00`), live G3 `1600` (`e3t_zv902` / build `38460`) and G3 `1400` (`e3t_zv902` / build `32055`) (runtime property absent on both, warning only); N3 `1000` and G3 `1600`/`1400` replace the closed `19/31` RCE with the stock `sys_perf` hook transport and loopback `adb forward`. Both built module vermagics are checked against the profile. N3 `1000` was live-validated 2026-12-23 ([Phase 6 §8](../root-and-security/phase6-offline-targets.md#8-n3-1000-live-validation-2026-12-23)); G3 `1600` and G3 `1400` runtime-permissive toggles and LSM-wall comparisons were live-validated 2026-12-24 ([Phase 6 §9](../root-and-security/phase6-offline-targets.md#9-g3-1600-runtime-permissive-toggle-and-lsm-wall-comparison-live-2026-12-24), [§10](../root-and-security/phase6-offline-targets.md#10-g3-1400-live-audit-slot-2-runtime-permissivelsm-and-slot-1-return-live-2026-12-24)). |

**Limits:** runtime permissive changes SELinux enforcement only. It does not change kernel
capabilities, module ABI/vermagic checks, the radio die, USB hardware/speed, CPU
throughput, or persistent boot state. See the safety notes in
[§7](#7-radio-safety-limits).

### 1.2 Loading a resident host module

PR #92 deliberately leaves no resident module. A long-lived driver would be a separate
module with these additional requirements (all **HYPOTHESIS** / not verified on N3 unless
stated):

- **SELinux vs. kernel checks.** Under Enforcing, `dji_domain` may `module_load` only
  `system_file`-labelled files, and no writable path has that label. Under permissive,
  SELinux denials are logged rather than enforced, so that label gate should no longer
  block a module from another accessible path. A file still needs to be readable by the
  loading domain, the process needs `CAP_SYS_MODULE` (a Linux capability, not granted by
  permissive), and the kernel still checks vermagic. **LIVE** on stock N3 Enforcing
  (2026-12-22): a resident GPL v2 no-op loaded/unloaded from the `system_file`-labelled
  ext4 image as `dji_services`, while the same file from `/tmp`
  (`dji_services_tmpfs`) and `/data/local/odji` (`system_data_file`) was denied
  `module_load` (`permissive=0`). Loading from a non-ext4 path after `enable` is
  **not verified**; the repo's proven workflow is the labelled ext4 image.
- **Vermagic and signature.** Embedded `autoconf.h` from `kheaders.ko` for N3 `0900`
  and G3 `1400`/`1600` has no `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE` or
  `CONFIG_MODVERSIONS` (**STATIC**), so module signature is not enforced by config.
  The module must still carry the exact vermagic of the target kernel
  (`5.4.123-rt59-g9f5c230d0af7-ab29024` on N3 `0900`); PR #92 copies it from a stock
  `.ko`. Loading still requires `CAP_SYS_MODULE`, the `module_load`/SELinux path and a
  compatible kernel ABI.
- **ABI and build.** `kheaders.ko` is present in the firmware trees and provides
  build-specific headers and configuration, but no `Module.symvers`, `.config` or
  kernel source is recorded. The repo reconstructs the N3 kernel image and
  85,855-symbol kallsyms from `/dev/fmem`
  ([N3 SD-card OS](../firmware/n3-sd-card-os.md)), but records no driver build tree.
  PR #92's tiny freestanding module and hard-coded `struct module` offsets are not a
  template for a resident USB/DMA driver.
- **License and GPL-only symbols.** The PR #92 module uses `license=MIT`; a non-GPL
  license taints the kernel until reboot and cannot resolve GPL-only exports. N3 `0900`
  production kernel `__ksymtab`/`__ksymtab_gpl` verification (**STATIC**) shows
  GPL-only `usb_register_driver`, `usb_alloc_coherent`, `usb_alloc_streams`,
  `usb_submit_urb`, `register_kprobe` and `pwm_request`; non-GPL `__ioremap`,
  `memremap`, `prepare_kernel_cred`, `override_creds`, `revert_creds`, `__put_cred`,
  `kernel_write`, `input_register_handler` and 18 `dji_display_*` symbols. `put_cred`
  is `static inline` in `include/linux/cred.h`; only `__put_cred` is exported.
  `kallsyms_lookup_name` exists in kallsyms but is not exported; with
  `CONFIG_KPROBES=1` and GPL-exported `register_kprobe`, a GPL-compatible module could
  resolve arbitrary kallsyms symbols via a kprobe-based lookup (**HYPOTHESIS** until
  built and tested).
- **Observation note.** `/proc/kallsyms` is denied to `su:s0` on N3 but readable in
  `dji_services` per [N3 SD-card OS](../firmware/n3-sd-card-os.md); the reconstructed
  kallsyms from the `/dev/fmem` kernel dump is also available offline, but offline
  reconstruction does not make a symbol exported.

### 1.3 What a host driver can and cannot address

| Target | Host `.ko` on E3T | Evidence / status |
|---|---|---|
| `2ca3:1020` iface 10 host transport (`usb0bulk10`, EP `0x8b` IN) | Could replace usbfs per-URB ioctls/polling/wakeups with a kernel pipeline; coherent DMA ring + mmap, async drain and interrupt/event completion are **HYPOTHESIS**; USB APIs (`usb_register_driver`, `usb_alloc_coherent`, `usb_alloc_streams`, `usb_submit_urb`) are GPL-only on N3 `0900`, so a GPL-compatible license is required. | usbfs depth-N already reaches the device cap; see §2. **LIVE** N3/G3. |
| Stock device throughput cap ~30–32 MB/s | **Cannot change from the host.** One 2 KiB CherryUSB pool element per DMA, 5 elements. Radio-side hook has a widen lever (`ODJI_USB_POOL_WIDEN=1`, `CMD_USB_POOL` id 19); live N3 `0900` widen 16384 reached 96.13–97.79 MB/s `bench-async` (reverted to 2048/5). | **STATIC** N3 `0900` image; **LIVE** N3 depth sweep + N3 widen (2026-12-23, pure bench); **LIVE** G3 widen. |
| `ap8` route ceiling ~4.3–4.4 MB/s | **Cannot change.** M7 ring-read + serial demod (~5 MB/s even with arithmetic stubbed), upstream of USB. | **LIVE** G3 `1600`; [analog-intake §18](analog-intake-chroma-snr.md). |
| ~507 ms receive cycle | Host can observe/timestamp/synchronize to it, but the cycle is L1C2 radio firmware. Radio-side hold patches changed strong-window duty on G3 `1600`; N3 `0900` layout is unsupported and unverified. | **LIVE** G3 `1400/1600`; **STATIC** L1C2; [analog-receive-cycle](analog-receive-cycle.md). |
| Mask ROM / non-USB die paths | Cannot make mask ROM reachable or enable a CSI path; die transport is USB-only on the tested G3. | **LIVE/STATIC** [mask ROM](../sdr/sparrow2-maskrom-and-bootrom.md) and [G3 surface scan](sparrow2-g3-live-surface-scan.md). |
| A55 decode budget (212 missed deadlines on replay) | `SCHED_FIFO` + IRQ affinity can target tail latency, not the 916 ms work per 1,001 ms input budget; host USB CPU savings would need measurement. | **REPLAY** [n3-bench](n3-bench.md); see §5. |
| SuperSpeed Bulk Streams | Only if endpoint companion descriptor, device DWC3, host xHCI controller and a host driver all support streams; `usbfs` cannot submit streams and `usb_alloc_streams` is GPL-only on N3 `0900`. **DISPROVEN** as a current device capability: the live N3 runtime descriptors advertise MaxStreams=0. | **LIVE N3 2026-12-22:** all 22 SS companions are `06 30 00 00 00 00` (`bMaxBurst=0`, `bmAttributes=0` → MaxStreams=0, `wBytesPerInterval=0`); all bulk EPs `wMaxPacketSize=1024`; iface 10 `0x0b`/`0x8b`; [m7-usb-throughput](m7-usb-throughput.md) §2.2(b), §4 item 6; [N3 SDR baseline](n3-sdr-baseline.md). |
| Runtime SELinux permissive | Lifts SELinux policy enforcement only; volatile until reboot; does not grant capabilities or bypass module ABI/vermagic. | **LIVE** N3 `0900`/`29024`; §1.1. |

### 1.4 Corrections to the external SDR/USB claim list

| Claim | Verdict | Correction and basis |
|---|---|---|
| "50 µs `REAPURBNDELAY` polling" | Partly correct, narrowly | **STATIC** [`sdr/s2_usb3_ctl.c`](../../sdr/s2_usb3_ctl.c): `async_reap` polls `USBDEVFS_REAPURBNDELAY` and calls `sleep_us(50)` only when no completion is returned (`EAGAIN`/`EINTR`), with a 5 s idle deadline. It is a bounded idle wait, not a fixed 50 µs sleep per transfer; completions during an active stream return immediately. A kernel driver could still remove the per-reap syscall loop; gain unmeasured. |
| "leaked URB locks" from usbfs | **DISPROVEN** as a general usbfs defect | The wedge came from the `s2_usb_bench` tool breaking its reap loop without discarding outstanding URBs. `s2_usb3_ctl`'s async path calls `USBDEVFS_DISCARDURB` and reaps cancellations; **LIVE** G3 verification completed 16 `bench-async`, 4 `streamraw` and 2 `demods8` runs without wedging ([m7-usb-throughput](m7-usb-throughput.md) §12). |
| Host driver + permissive "solves" the AP-side SDR bottlenecks | Overstated | A host `.ko` changes only E3T-side USB handling. Device-side caps (30–32 MB/s pool, ap8 ~4.3–4.4 MB/s), 507 ms L1C2 cycle, mask ROM and CPU decode budget are not solved by it. Pool widening is a radio-side hook lever, measured on G3 `1600` only. |
| `usb_alloc_coherent` + mmap directly to `s2_sdr_daemon` | **HYPOTHESIS** | No driver or code exists in the repo. N3 `0900` exports `usb_alloc_coherent` and `usb_submit_urb` GPL-only (**STATIC**), so a GPL-compatible license is required; DMA/IOMMU/cache coherency, mmap lifetime and userspace ABI remain unverified. Whether usbfs/HCD adds payload copies or bounce buffering here is also unmeasured. |
| Bulk Streams already supported because `max_streams=15` | **DISPROVEN** for stock N3 `0900` runtime descriptors | `max_streams=15` is a static field in the firmware DWC3 endpoint object, but the **LIVE** 412-byte N3 `2ca3:1020` descriptor (SHA-256 `4c1087d8…`) has an SS companion on all 22 endpoints with `bmAttributes=0x00` → MaxStreams=0 (bMaxBurst=0, wBytesPerInterval=0) and all bulk endpoints `wMaxPacketSize=1024` (not 512). `usbfs` cannot submit streams; a driver/descriptor change would be required and the device pool still dominates. |
| `SCHED_FIFO` + xHCI IRQ affinity "cuts 212 missed deadlines / 107.60 ms tail" | Tail reduction **HYPOTHESIS**; throughput cause misattributed | The 212/1,799 misses, 3.17 ms median lag and 107.60 ms slowest field are **REPLAY** observations. 916 ms work per 1,001 ms synthetic input leaves ~8.5 % headroom, so missed deadlines are mainly a CPU-budget deficit. Scheduling/IRQ affinity may reduce tails but cannot close the budget or lift source ceilings. Embedded configs have `CONFIG_RT_GROUP_SCHED` absent (no per-cgroup RT files), but global `sched_rt_runtime_us`/`sched_rt_period_us` still exist and current N3 values are unmeasured; see §4. |
| "~507 ms L1C2 cycle is a hard circuit limit" on N3 `0900` | Scope and mechanism correction | The cycle is a frame-counted L1C2 firmware state machine, not a timer/circuit constant. Repository live measurements are on G3 `1400`/`1600`; G3 `1600` search-hold raised strong duty to 100 % on `za530_pro`. **LIVE N3 2026-12-23:** coarse `gate-scan` (150 samples/19.5 s, loop sampling 97–192 ms) estimated a ~530–538 ms high-burst period, distinct from G3 ~507 ms and awaiting finer sampling; N3 `0900` still returns unsupported layout for search-hold. A host `.ko` can observe or schedule around it, not remove it. |
| "Sparrow2 Mask ROM and disabled `csi_dev`" | Valid facts, scope correction | Mask ROM is not software-reachable on either G3 or N3 (**LIVE/STATIC**, [mask ROM](../sdr/sparrow2-maskrom-and-bootrom.md)); BootROM is download-only. `csi_dev@f3500000` disabled is documented live on G3 `1400` only, not on N3; no enabled parallel/MIPI die↔SoC path was found there, so transport is USB-only. A host `.ko` cannot reach either. |

## 2. Evidence table: measured limits relevant to a host driver

| Limit / finding | Value | Label | Device, build, method, source | Implication for host `.ko` |
|---|---|---|---|---|
| USB link | `2ca3:1020`, 5000M SuperSpeed, 11 vendor ifaces; iface 10 = `usb0bulk10`, EP `0x0b` OUT / `0x8b` IN | **LIVE** | N3 `0900`/`29024`, G3 `1400`/`32055`, G3 `1600`/`38460`; enumeration; [sparrow2-architecture](sparrow2-architecture.md), [m7-usb-throughput](m7-usb-throughput.md) | Link is not the ~27 MB/s wall; host depth/driver targets transfer overhead, not link rate. |
| Depth-1 usbfs wall | 25.5–27.5 MB/s for 64 KiB blocking `USBDEVFS_BULK` (2.45 ms/transfer) | **LIVE** | N3 and G3; `CMD_READ_MEM`, `CMD_BENCH_TX`, `CMD_IQ_STREAM_RAW`; [m7-usb-throughput](m7-usb-throughput.md) §1 | A property of depth-1 host discipline, removed by depth-N usbfs; not a reason by itself for a kernel driver. |
| Host depth-N pipeline (N3) | 8 KiB: depth 1 = 11.0, depth 8 = 29.5, 16 = 28.8, 32 = 32.6; 16 KiB d16 = 30.3; 32 KiB d8 = 30.4, d16 = 30.1; 64 KiB d1 = 8.9, d8 = 28.4 (tool prints MiB/s; ~4.9 % below MB/s) | **LIVE** | N3 `e3t_zv300` build `29024`, `za530_lite`, 2026-12-12; `bench-async`, 8 MiB from `0x731d8000`, daemon stopped; [urb-pool](urb-pool.md) §5 | Depth ≥ 8 saturates the device pool at ~30–34 MB/s (28.4–32.6 MiB/s). usbfs is not the throughput cap. |
| Host depth-N pipeline (G3) | Pure USB depth 1 = 9–11.5, depth ≥ 8 = flat 24–29 MiB/s across 8–64 KiB chunks; live `host16raw` 16.5 → 20.9 → 23.8 MB/s at depth 1 → 8 → 32; depth 128 8 KiB wedges (1 MiB in flight > 480 KiB quiet ring) | **LIVE** | G3 `e3t_zv902` build `38460`, 2026-12-15; `s2_usb3_ctl … async`, weak VTX; [m7-usb-throughput](m7-usb-throughput.md) §12 | Practical depth 8–32. Device pool, not host, limits throughput; stock `can_widen=0` on default hook. |
| Daemon depth-N async (N3 `1000`/`1300`) | N3 `1000`: fresh-hook host16 pairs sync vs `--usb-async` (`8192×8`): async 148–152 × 1,966,080 B clean (`high_water=8`, 0 errors/fallbacks, `captures_short/empty=0`), loop 110–140 ms vs sync 126–154 ms; forced post-stream synchronous-command stall follow-up clean (no `D`/`usb_start_wait_urb`, post-stop sync ping PONG); with pool widened 16384: loop 65–70 ms, 27.9–30.1 MB/s, `cpu_usb` 70–75. N3 `1300`: four fresh-hook arms (`sync-1/async-1/sync-2/async-2`) had t17 captures 148/140/140/152 with 0 short/empty/stall, loop 113–115 ms async vs 119–124 ms sync, 17.0–17.2 vs 15.7–16.4 MB/s, `cpu_usb` 78–81 vs 80–82; only async-1/async-2 (140/152 calls) had exact `N×1,966,080` bytes, high_water=8 and 0 errors/fallbacks; forced `4->7->28->31` stream/digital toggle clean; widened pool arm 59–65 ms/29.9–32.9 MB/s/`cpu_usb` 68–71. | **LIVE** | N3 `1000`/32056 and N3 `1300`/38448 stock, 2026-12-23/25; [n3-sdr-baseline §9](n3-sdr-baseline.md#9-live-n3-1000-radio-plaintext-hook-profile-and-daemon-async-ab-2026-12-23), [§11](n3-sdr-baseline.md#11-n3-1000-follow-up-quiet-ring-holdgaindc-pool-widen-ap8-and-cadence-2026-12-23), [§13](n3-sdr-baseline.md#13-n3-1300-sdr-parity-daemon-ab-poolgate-cadence-and-privileged-metrics-live-2026-12-25) | Signal/video state varied between pairs; `cpu_usb` was not lower in unwidened runs, but widened pool reduced loop/USB cost. N3 `0900` post-stream stall trigger remains open; N3 `1000`/`1300` quiet ring/hold/gain/DC now live-validated, D-cache and live TX untested. |
| Stock CherryUSB pool cap | `usbd_bulk_init` stores `(0x800,5)` twice; `usbd_bulk_write` copies and queues one element per DMA (`0x83c`-byte node, `buf=node+0x3c`); 2048 B / 32.6 MB/s = 62.8 µs/element; third-party G3 `1600` stock 31 MB/s | **STATIC** N3 `0900` image `ap_BLLK.bin`; **LIVE** N3 depth sweep; **EXTERNAL** 31 MB/s; **LIVE** G3 `pool` report `cfg0=2048/5`, `can_widen=0` default | [usbdev-bulk-pool](usbdev-bulk-pool.md), [urb-pool](urb-pool.md) §5–6, [m7-usb-throughput](m7-usb-throughput.md) §11 | Host driver cannot lift this ceiling. Radio-side `CMD_USB_POOL` id 19 is the known lever; default build reports only (`ODJI_USB_POOL_WIDEN=0`). |
| Pool widening (radio-side hook) | G3 `1600`: width 8192/16384 live build `can_widen=1`; live route 16 → 44–59 MB/s (best 58.66, high variance, occasional early URB `-75`); bare pipe 91–94 MB/s; 61.44 MB/s continuity not reached. N3 `0900` 2026-12-23: default `can_widen=0`, `pool widen 16384` `status=0 widened=1`; pure `bench-async` 8 MiB rose from 31.84 to 96.13 MB/s (chunk 8192) / 97.79 MB/s (chunk 16384); `pool revert` restored `2048/5`; live route not tested widened. N3 `1000` 2026-12-23: pool-widen hook `can_widen=1`; baseline `bench-async` 1.875 MiB 27.98 MB/s, after `widen 16384` 94.57 MB/s (8192×8) / 82.24 MB/s (16384×8); `revert` restored 2048/5; widened async host16 live route 65–70 ms loop / 27.9–30.1 MB/s / `cpu_usb` 70–75 (unwidened 110–112 ms / 17.4–17.8 MB/s / 83). N3 `1300` 2026-12-25: baseline sync/async 27.69/28.62 MB/s; widened sync 92.73 / async 92.99 (8192×8) / 92.34 (16384×8); streamraw async 67.20 MB/s; revert 28.28 MB/s; widened live route 59–65 ms / 29.9–32.9 MB/s / `cpu_usb` 68–71, 264/0/0 captures | **LIVE** | G3 `1600`/`38460`, 2026-12-15; N3 `0900`/29024, 2026-12-23 (volatile hook bench; [n3-sdr-baseline §8](n3-sdr-baseline.md#8-live-n3-volatile-hook-bench-2026-12-23-approved)); N3 `1000`/32056, 2026-12-23 ([n3-sdr-baseline §11](n3-sdr-baseline.md#11-n3-1000-follow-up-quiet-ring-holdgaindc-pool-widen-ap8-and-cadence-2026-12-23)); N3 `1300`/38448, 2026-12-25 ([§13](n3-sdr-baseline.md#13-n3-1300-sdr-parity-daemon-ab-poolgate-cadence-and-privileged-metrics-live-2026-12-25)); `ODJI_USB_POOL_WIDEN=1`, `pool widen/revert`, `s2_usb3_ctl bench-async`; [m7-usb-throughput](m7-usb-throughput.md) §13 | Requires radio-side hook; host driver cannot do it. N3 `0900` values are pure memory-stream bench; N3 `1000`/`1300` also have live widened host16 route measurements. Never leave the pool widened across bring-up; revert after bench. |
| `ap8` route ceiling | G3 `1600`: 4.27 MB/s uncached / 4.44 MB/s with write-back D-cache window (256 KiB complete); stock 2.8–3.0 MB/s; arithmetic-stubbed 4.3–4.9 MB/s; M7 demod ~5 MB/s ceiling. **LIVE N3 `0900` 2026-12-23:** `demods8` 4.08–4.10 MB/s (1.5 MiB) and 4.32 MB/s (512 KiB); `demods8` is synchronous-only | **LIVE** G3 `1600`/`38460`, 2026-12-15; **LIVE** N3 `0900` 2026-12-23 | [m7-usb-throughput](m7-usb-throughput.md) §12.3, [analog-intake](analog-intake-chroma-snr.md) §15–§18, [n3-sdr-baseline §8](n3-sdr-baseline.md#8-live-n3-volatile-hook-bench-2026-12-23-approved) | Ceiling is upstream of USB (M7 uncached ring read + serial demod); N3 matches G3 ~4.1–4.4 MB/s. No USB depth, pool or host driver change lifts it. |
| ~507 ms receive cycle | G3 `1400`: median 511/519 ms at two channels, ~0.33 strong duty, four chains lockstep 298/300. G3 `1600` `za530_pro`: rising edges 510/504 ms, strong windows 168–171 ms (35 %); `wm1695`: 493/528/543 ms, strong 176–186 ms (30 %). Static L1C2: 50 × 10.13 ms = 506.5 ms frame-counted branch (confidence 0.6–0.7). G3 `1600` `za530_pro` search-hold: 300/300 strong; POC 1.4 patch lengthened 343 → 514 ms with no visible gain. **LIVE N3 `0900` 2026-12-23:** `gate-scan` 150 samples/19.5 s estimated ~530–538 ms high-burst period (sampling 97–192 ms) | **LIVE** G3 `1400`/`1600`, `gate-scan` / 200 Hz trace, 2026-12-08..15; **LIVE** N3 `0900` coarse 2026-12-23; **STATIC** L1C2; **EXTERNAL** POC 1.4 | [analog-receive-cycle](analog-receive-cycle.md); [N3 cadence](n3-analog-cadence.md); [n3-sdr-baseline §8](n3-sdr-baseline.md#8-live-n3-volatile-hook-bench-2026-12-23-approved) | Radio/L1C firmware behaviour. Host can only observe or align scheduling; N3 `0900` hold returns unsupported layout; N3 cycle needs finer sampling. |
| Mask ROM / CSI | Mask ROM unreachable in software on G3/N3; BootROM `2ca3:0040` download-only; `csi_dev@f3500000` disabled on live G3 `1400` device tree, no enabled parallel/MIPI path | **LIVE/STATIC** | [mask ROM](../sdr/sparrow2-maskrom-and-bootrom.md), [G3 live scan](sparrow2-g3-live-surface-scan.md) §3 | Outside host driver scope; no host-side bridge. N3 `csi_dev` state not recorded. |
| Runtime permissive | `status`/`enable`/`disable`/`restore` and hardened stock-Enforcing ext4 carrier validated; volatile; one-shot module unloads | **LIVE** | 2026-12-21/22; [SELinux doc](../root-and-security/selinux-and-injection.md#4-runtime-permissive-via-a-labelled-module), [hardening §6.2](../root-and-security/n3-selinux-hardening.md#62-stock-n3-0900-enforcing-validation-2026-12-22) | Unlocks SELinux policy for a resident module only while enabled; does not change hardware or kernel ABI checks; non-`system_file` module loads denied under Enforcing. |

## 3. Host kernel-driver hypothesis

### 3.1 What it could do (HYPOTHESIS)

- Bind only `2ca3:1020` interface 10 (`usb0bulk10`); leaves interfaces 4, 7, 8 and 9 owned
  by `dji_sdrs_agent`.
- Implement a bulk-IN URB pipeline in the kernel, replacing usbfs
  `USBDEVFS_SUBMITURB`/`REAPURBNDELAY` per-URB setup, wakeups and the 50 µs idle sleep
  loop with kernel-side queueing and completion notification (interrupt/eventfd/poll).
- Provide a coherent DMA ring (`usb_alloc_coherent`/`dma_alloc_coherent`) and `mmap` to
  `s2_sdr_daemon`, optionally with a shared producer/consumer cursor. This is a design
  hypothesis, not existing code; `usb_alloc_coherent` is GPL-only on N3 `0900`
  (**STATIC**), while cache coherency, IOMMU and lifetime rules are unverified.
- Keep URBs posted while the A55 is busy decoding ("async drain"), buffering completed
  transfers in the kernel/ring instead of stalling the USB pipe on a synchronous read.
  The live daemon currently uses synchronous `USBDEVFS_BULK` depth 1
  (`sdr/s2_sdr_daemon.c` lines 414–444); the depth-N async implementation exists in
  `sdr/s2_usb3_ctl.c`/`sdr/usb_bulk.c` for bench and `streamraw … async`, not in the daemon.
  Adopting the userspace async path in the daemon is a cheaper first test than a module.
- Enable SuperSpeed Bulk Streams only if device endpoint companion descriptors, DWC3,
  host xHCI controller streams and a matching host driver all support them; `usb_alloc_streams`
  is GPL-only on N3 `0900`. Currently **HYPOTHESIS** and not an end-to-end capability.

### 3.2 Expected benefits vs cost and risk

| Item | Expected benefit | Cost / risk | Status |
|---|---|---|---|
| Throughput at stock pool | ~None: usbfs depth ≥ 8 already hits ~29–32 MiB/s N3 / ~24–29 MiB/s G3 device cap | Bench time and driver complexity; cannot exceed M7 pool cap | **HYPOTHESIS** (negative from LIVE evidence) |
| Host CPU and jitter | Could remove per-URB ioctl/reap syscalls, polling sleep/wakeups and kernel/user transitions; size unmeasured | Needs A/B CPU accounting (`/proc/<pid>/stat`, `ODJI_PROFILE` `cpu_usb`) against existing usbfs async | **HYPOTHESIS** |
| Coherent ring + mmap | Potential lower per-URB pin/map overhead and shared-buffer hand-off to daemon | DMA/cache/IOMMU correctness on arm64; mmap ABI; `usb_alloc_coherent`/`usb_submit_urb` are GPL-only on N3 `0900` (GPL-compatible license needed); kernel ABI/vermagic; lifetime on teardown | **HYPOTHESIS** |
| Async drain under decode spikes | Kernel keeps posting URBs while decoder runs; could reduce drops/latency spikes | Backpressure still reaches device pool; if ring/consumer falls behind, data is dropped or stalls just as with usbfs depth-N | **HYPOTHESIS** |
| Bulk Streams | Multiple hardware streams could hide per-transfer latency and allow independent rings | **LIVE N3 2026-12-22:** all endpoints `wMaxPacketSize=1024`, SS companions present but `bMaxBurst=0`, `bmAttributes=0` (MaxStreams=0) and `wBytesPerInterval=0`; no stream support in current descriptors. `usb_alloc_streams` is GPL-only; would require firmware/descriptor changes and host driver; device pool remains the cap | **DISPROVEN** as current capability; changes would be **HYPOTHESIS** |
| IRQ affinity / RT reader | Tail-latency shaping only; see §4 | Global RT throttling (`sched_rt_runtime_us`/`sched_rt_period_us` exist; no per-cgroup RT files because `CONFIG_RT_GROUP_SCHED` is absent), `CAP_SYS_NICE`, cpuset conflicts with display/radio work, thermal/DVFS | **HYPOTHESIS**; REPLAY baseline shows CPU deficit |

**Kernel module caveats (STATIC).** Embedded configs for N3 `0900` and G3
`1400`/`1600` have no `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE` or
`CONFIG_MODVERSIONS`, so module signing is not enforced by config; loading still
requires `CAP_SYS_MODULE`, `module_load`/SELinux and exact vermagic/ABI, and
`kheaders.ko` provides headers/config but no `Module.symvers`. On N3 `0900` the USB
APIs `usb_register_driver`, `usb_alloc_coherent`, `usb_alloc_streams` and
`usb_submit_urb` (plus `register_kprobe` and `pwm_request`) are GPL-only; `__ioremap`
and `memremap` are non-GPL; `kallsyms_lookup_name` is unexported (a kprobe-based
resolver is **HYPOTHESIS**).

### 3.3 Validation and benchmark plan (when hardware time is available)

1. **Read-only preflight.** Record N3 kernel `uname -r`/vermagic from a stock `.ko`
   or `kheaders.ko` metadata; check `CAP_SYS_MODULE` in the loading domain, the
   `module_load`/SELinux path, exported symbols and GPL markings (N3 `0900`: USB APIs
   GPL-only; `__ioremap`/`memremap`/`input_register_handler`/`dji_display_*` non-GPL;
   `kallsyms_lookup_name` unexported; module signature is not enforced by config but
   exact vermagic/ABI is still required; `kheaders.ko` has no `Module.symvers`),
   `lsusb -v -d 2ca3:1020` for iface 10 (including SuperSpeed endpoint companion
   descriptors, `wMaxPacketSize`, `bMaxStreams`), xHCI controller/driver and stream
   capability, and `s2_usb3_ctl pool` report (`cfg0=2048/5`, `can_widen=0` on default
   hook). Record `/proc/interrupts`, xHCI IRQ affinity, global `sched_rt_runtime_us`
   and `sched_rt_period_us` (these exist even though `CONFIG_RT_GROUP_SCHED` is
   absent, so no per-cgroup RT files), `scaling_cur_freq` and raw
   `thermal_zone0/temp`.
2. **usbfs baseline first (no module).** On N3 `0900`/`29024`, daemon stopped, run
   `s2_usb3_ctl bench-async 0x731d8000 0x800000 <chunk> <depth>` for chunks 8/16/32/64 KiB
   and depths 1/8/32/128; record throughput, `high_water`, mode, CPU time and completion
   timestamp spread. The separate N3 pool-widen bench was executed on 2026-12-23 (shape
   check, idle-only, revert after; never leave widened across bring-up; see
   [n3-sdr-baseline §8](n3-sdr-baseline.md#8-live-n3-volatile-hook-bench-2026-12-23-approved)).
   Then run the live `streamraw … async` route and a byte-identical `cmp` against sync
   read. Also measure the daemon's synchronous loop and `ODJI_PROFILE` `cpu_usb` as the
   baseline for any driver claim.
3. **Prototype driver comparison.** Only after preflight, implement/minimal-load a
   bulk-IN-only driver for iface 10 after permissive (or via the labelled ext4 image),
   verify `CAP_SYS_MODULE`/vermagic and use a GPL-compatible license because the USB
   APIs are GPL-only (module signature is not enforced by config), and compare the same
   8 MiB bench, CPU time, completion tail latency, and live stream against usbfs async.
   Require byte-identical output and clean teardown/rmmod/rebind. Treat any crash as a
   bench failure; recovery is reboot/full bring-up.
4. **Streams.** Only after step 1 confirms descriptor and xHCI stream support; test
   endpoint companion descriptor, stream allocation and stream rings; compare against
   stock and widened pool. Do not claim stream support from the static `max_streams=15`
   field alone.
5. **Report** device, firmware build, kernel, hook build, pool state, USB descriptors,
   method and limitations for every measurement.

## 4. SCHED_FIFO, IRQ affinity and RT throttling

**REPLAY** baseline from [n3-bench](n3-bench.md) (N3 `e3t_zv300` build `29024`, 2026-12-14..16;
synthetic signed phase at 15.36 MS/s, 1,001 ms colour NTSC fixture; excludes file read,
USB, display and panel):

| Metric | Value |
|---|---:|
| Scalar with profile counters | 2,022 ms |
| NEON + parallel worker, worker CPU1 / producer CPU0 | 916 ms |
| Work per 1,001 ms input | 91.5 % (~8.5 % headroom) |
| Paced run average | 59.943 fields/s |
| Missed deadlines | 212 / 1,799 |
| Median field lag | 3.17 ms |
| Slowest field lag | 107.60 ms |
| Kernel | `5.4.123-rt59-g9f5c230d0af7-ab29024 SMP PREEMPT_RT` |

**Interpretation.** The replay leaves only ~85 ms of headroom per second before any live
RF, USB or display work. The 212 missed deadlines are therefore primarily a CPU-budget /
throughput deficit, not merely scheduler jitter; a single 107.60 ms tail already exceeds
the headroom. `SCHED_FIFO` and xHCI IRQ affinity can reduce scheduling latency and tail
spread (**HYPOTHESIS**, not measured) but cannot close the 916 ms vs 1,001 ms deficit or
lift the `ap8`/DFE source ceilings.

**RT throttling and prerequisites (open checks).** Embedded configs (N3 `0900` and
G3 `1400`/`1600`) have `CONFIG_RT_GROUP_SCHED` absent, so per-cgroup RT limit files do
not exist; the global `sched_rt_runtime_us`/`sched_rt_period_us` sysctls still exist
(mainline defaults `950000` per `1000000`, 95 % RT bandwidth), but the N3 values and
whether throttling is active are not recorded in this repo. If an RT thread runs
continuously, throttling can introduce periodic stalls. Check
`/proc/sys/kernel/sched_rt_runtime_us` and `/proc/sys/kernel/sched_rt_period_us`.
`SCHED_FIFO` also requires `CAP_SYS_NICE` (or a permitted scheduler policy); permissive
SELinux does not grant capabilities. Verify IRQ affinity controls via `/proc/interrupts`
and `smp_affinity_list`/cpuset files, and account for
stock pinning (`dji_glasses` CPU3, `dji_media_server` CPU1+2 per
[analog CPU RE](../firmware/analog-cpu-re.md)) and thermal/DVFS (`scaling_cur_freq`).
The external Tinkerglass reader uses a `SCHED_FIFO` priority-10 thread, but that is
**EXTERNAL** static source evidence, not a local measurement. Keep any RT consumer bounded
(finite runtime/watchdog) so it cannot starve the display or radio services.

## 5. Passive observability plan and open kernel checks

**Verified kernel configuration and exports (STATIC).** Embedded `autoconf.h` from
`kheaders.ko` for N3 `0900` and G3 `1400`/`1600` defines `CONFIG_KPROBES=1` and
`CONFIG_DEBUG_FS=1`, but `CONFIG_KPROBE_EVENTS`, `CONFIG_FTRACE`,
`CONFIG_FUNCTION_TRACER`, `CONFIG_TRACEPOINTS`, `CONFIG_TRACING`, `CONFIG_USB_MON`
and `CONFIG_BLK_DEV_IO_TRACE` are absent, so tracefs, tracepoints and usbmon are not
compiled. In the N3 SD-OS permissive evaluation (**LIVE**, 2026-12-20, not stock PR #92;
[runtime permissive surface](../root-and-security/runtime-permissive-surface.md)),
debugfs shows `kprobes/{list,enabled,blacklist}`, `dji_lcdc_debug`, `dma_buf`, `ion`,
`ccree` and `dynamic_debug` with no `tracing` directory, and mounting tracefs returns
`ENODEV`, consistent with the absent config. `CONFIG_SECURITY_YAMA`,
`CONFIG_RT_GROUP_SCHED` and `CONFIG_DEBUG_CREDENTIALS` are absent (no Yama
LSM/`ptrace_scope` and no per-cgroup RT files, though global
`sched_rt_runtime_us`/`sched_rt_period_us` sysctls still exist);
`CONFIG_SECURITY_SELINUX_DISABLE=1` and `CONFIG_SECURITY_WRITABLE_HOOKS=1` are
present. N3 `0900` also builds `CONFIG_RT_MON`, `CONFIG_RT_THROTTLE_MON`,
`CONFIG_OFFCPU_TRACE`, `CONFIG_LTCMON`, `CONFIG_DJI_KEE_ISR_MONITOR`,
`CONFIG_DJI_REG_TRACER`, `CONFIG_DJI_POWER_MONITOR`, `CONFIG_DDR_TRACE`,
`CONFIG_DJI_BPF`, `CONFIG_DRM_DJI`, `CONFIG_DRM_DJI_VOP_V4` and
`CONFIG_VIDEO_DJI_VTX` in-kernel; G3 `1400`/`1600` have `CONFIG_DJI_BPF` and
`CONFIG_DRM_DJI` but not `CONFIG_RT_MON` (do not assume the other N3 options on G3).

The N3 `0900` production kernel `__ksymtab`/`__ksymtab_gpl` exports (**STATIC**) mark
`register_kprobe`, `usb_register_driver`, `usb_alloc_coherent`, `usb_alloc_streams`,
`usb_submit_urb` and `pwm_request` GPL-only; `__ioremap`, `memremap`, `__put_cred`,
`prepare_kernel_cred`, `override_creds`, `revert_creds`, `kernel_write`,
`input_register_handler` and 18 `dji_display_*` symbols are non-GPL. `put_cred` is
`static inline` in `include/linux/cred.h` (only `__put_cred` is exported), and
`kallsyms_lookup_name` exists in kallsyms but is not exported. A kprobe-based module
path therefore needs a GPL-compatible license because `register_kprobe` is GPL-only;
resolving arbitrary kallsyms symbols through a kprobe is **HYPOTHESIS** until built
and tested. Permissive SELinux does not supply missing kernel configuration or module
symbols. `/proc/kallsyms` is denied to `su:s0` but readable in `dji_services` per
[N3 SD-card OS](../firmware/n3-sd-card-os.md), and the repo reconstructs N3 kallsyms
from the `/dev/fmem` kernel dump. Verify first:

| Open check | What to record |
|---|---|
| Kernel exports / kprobe resolver | N3 `0900` exports and configs are verified; G3 `1400`/`1600` configs are verified but per-build exports are not. Confirm whether a GPL-compatible module using `register_kprobe` can resolve arbitrary kallsyms symbols (**HYPOTHESIS**) and record return values/dmesg. |
| debugfs/tracefs | `CONFIG_DEBUG_FS=1` and debugfs exists (saved SD-OS permissive listing has `kprobes/{list,enabled,blacklist}`, `dji_lcdc_debug`, `dma_buf`, `ion`, `ccree`, `dynamic_debug`). On stock N3 `0900` record mount point, permissions and access from `su` vs `dji_services`; no `tracing`/tracefs exists (`CONFIG_TRACEPOINTS`/`CONFIG_FTRACE` absent; mount returns `ENODEV`) and no `usbmon` device exists (`CONFIG_USB_MON` absent). |
| Module loading | Exact vermagic/ABI (`kheaders.ko` has build headers/config but no `Module.symvers`), `CAP_SYS_MODULE`, whether a module from a non-ext4 path is permitted under permissive, and whether the loading domain has `module_load`; signature is not enforced by config (no `MODULE_SIG`/`MODULE_SIG_FORCE`/`MODVERSIONS`); a GPL-compatible license is required for GPL-only symbols (`register_kprobe`, USB APIs, `pwm_request`). |
| USB host/streams | xHCI controller, IRQ number/affinity, SuperSpeed endpoint companion descriptor and stream capability for iface 10. |
| Display / GPIO tracing | Tracepoints are absent (`CONFIG_FTRACE`/`CONFIG_TRACEPOINTS`/`CONFIG_KPROBE_EVENTS` absent); record `dji_lcdc_debug` debugfs access, `dji_display_*` exports, and `GPIO_SYSFS=1`/`INPUT_EVDEV=1`/`INPUT_UINPUT=1`/`PWM_SYSFS=1` sysfs access; read-only or a GPL kprobe module (**HYPOTHESIS**); no GPIO writes. |

**Passive observation targets** (core tracer is now **LIVE** in [N3 SDR baseline](n3-sdr-baseline.md):
GPL v2 `n3_usb_spi_trace` resolved 9/9 required + 5/5 optional probes and observed URB/SPI cycles
with no writes; remaining correlations are **HYPOTHESIS**; no writes, no claiming `dji_sdrs_agent`
interfaces, no stopping services):

| Target | Passive method | Repository evidence and caveats |
|---|---|---|
| `spi-slave-nrf52810-rx.ko` vs. the ~507 ms cycle | Confirm module is a stock file and loaded; tracefs/tracepoints/usbmon are not compiled, so trace its entry/exit or SPI transfers with a GPL-compatible kprobe module (`register_kprobe` is GPL-only; arbitrary kallsyms resolution is **HYPOTHESIS**) and correlate timestamps with `gate-scan`/RXDFE cycle. | The stock N3 file hash (`00bfc2e6…`) is recorded in [N3 SD-card OS](../firmware/n3-sd-card-os.md); [FUNCTION_INDEX](../reversing/FUNCTION_INDEX.md) lists `spi-slave-nrf52810-rx.ko` and `spi-nrf52810-rx.ko` without analysis. Its purpose/relation to the 507 ms cycle is **not established**. **LIVE N3 2026-12-23:** passive `n3_usb_spi_trace` resolved `dma_rx_done_irq_rear`/`spislave_nrf52810_{irq,read,write,ioctl}` and saw a repeating ~5.00 ms (~200 Hz) `dma_rx_done_irq_rear -> spislave_sync_xfer(0/1) -> spislave_nrf52810_read` cycle; no 507 ms correlation claimed. [Radio control §5.1](radio-control-and-telemetry.md) notes the 1403 GFSK link as a weak candidate owner of the 507 ms branch and proposes correlating SPI traffic with slot counters. The cycle itself is live-measured on G3 only; `n3-analog-cadence.md` says check N3 separately. |
| `dji_sdrs_agent` iface 4 `/bulk/s2` | Passive `usbmon` is unavailable (`CONFIG_USB_MON` absent); URB submit/complete tracing would require a GPL-compatible kprobe module on exported USB/kallsyms-resolved paths. Inspect only, do not bind/claim iface 4/7/8/9. | **LIVE/STATIC**: iface 4 is held by `dji_sdrs_agent`; it carries DUML v1-framed muxed traffic, not raw I/Q; stock liveview relay is on iface 4 ([log 2026-12-11](../log/2026-12-08-to-11.md), [sparrow2-architecture](sparrow2-architecture.md)). **LIVE N3 2026-12-23:** `n3_usb_spi_trace` URB kprobes observed `2ca3:1020` ep5/ep8/ep9/ep10 submits/givebacks passively (ep8 IN 12288 B dominant, ~295–302 submits/s; `urbnum` cross-check matched); no claim/stop of iface 4/7/8/9. Stopping `dji_sdrs_agent` resets the die to BootROM `2ca3:0040` and needs full bring-up; do not stop it for tracing. |
| GPIO toggles (USB hub reset / RX FEM) | Passive read of `/sys/class/gpio` values (`CONFIG_GPIO_SYSFS=1`); gpiolib tracepoints are not compiled, so kernel tracing would need a GPL-compatible kprobe module. Timestamp against cycle/USB events. | Static map in [radio control §5.3](radio-control-and-telemetry.md#53-the-rf-power-pins-are-reachable-from-userspace): `fem_power_pin` GPIO 99 (G3/P0/I3, same map on N3), `sys_power_pin` GPIO 96, `reset_pin` GPIO 0; USB hub reset appears in agent code strings but its pin number is not in the recorded `dji.json` excerpt. **LIVE N3 2026-12-23:** cached `gpio_to_desc(0/96/99)` pointer filter installed (`gpio_ready=3`), `gpiod_set_*` probes saw **0** writes to those pins during the window; existing values out/1. Live effect of toggling FEM/hub pins on the cycle is **not measured**. Do not write GPIO 0/96/99 for passive observation (0/96 take the die down). |
| Real VOP / V-sync cadence | Timestamp existing decoder V-sync/field and shm canvas publication (`analog.status`, `fields`/`frames`/`ap8_published`, canvas field ID/epoch, `sdr-view.log`) alongside USB completion; verify panel scanout with an optical counter/high-speed camera (VOP tracepoints are not compiled; `dji_lcdc_debug` debugfs and exported non-GPL `dji_display_*` symbols are candidates, module use **HYPOTHESIS**). | [n3-bench](n3-bench.md) and [N3 cadence](n3-analog-cadence.md): HAL success or a fresh decoder ID does not prove a displayed frame; N3 panel cadence is unqualified; external 60 fps reports do not distinguish unique fields. VOP tracepoints are absent (`CONFIG_FTRACE`/`CONFIG_TRACEPOINTS` absent). |
| Scheduler / IRQ / RT state | Read global `sched_rt_runtime_us`/`sched_rt_period_us` and `/proc/interrupts`/affinity/frequencies (no per-cgroup RT files or tracefs/tracepoints; IRQ/event timing would need a GPL kprobe module, **HYPOTHESIS**). | Values not recorded for N3; see §4. |

## 6. Open hypotheses and verification tests

| Hypothesis / open question | Current status | Test that would verify or falsify it |
|---|---|---|
| Host driver lowers USB CPU/jitter vs usbfs async | **HYPOTHESIS** | Same-device A/B bench-async depth 8/32 vs driver; measure MB/s, `/proc/<pid>/stat` CPU, completion tail, daemon deadlines; require byte-identical bytes. |
| Coherent DMA ring + mmap to daemon helps | **HYPOTHESIS** | N3 `0900` exports `usb_alloc_coherent`/`usb_submit_urb` GPL-only and has no `MODULE_SIG`/`MODVERSIONS` config; build a GPL-compatible module with exact vermagic/ABI (`kheaders.ko` has no `Module.symvers`), verify `CAP_SYS_MODULE`; minimal driver with mmap ring; compare CPU/latency and teardown; measure whether usbfs has any payload copy/bounce here. |
| Bulk Streams usable end to end | **DISPROVEN** for current N3 `0900` runtime descriptors | Live 412-byte `2ca3:1020` descriptor (2026-12-22/23, SHA-256 `4c1087d8…`): all 22 SS companions `bMaxBurst=0`, `bmAttributes=0` → MaxStreams=0, `wBytesPerInterval=0`; all bulk EPs `wMaxPacketSize=1024`; iface 10 `0x0b`/`0x8b`. Stream support would require device descriptor/class/firmware changes + host driver; device pool remains the cap; see [N3 SDR baseline](n3-sdr-baseline.md). |
| Pool widening on N3 `0900` | **LIVE** pure bench 2026-12-23; live route widened and `cmp` open | N3 `0900` `ODJI_USB_POOL_WIDEN=1` `can_widen=1`, `widen 16384` reached 96.13–97.79 MB/s `bench-async` and `revert` restored `2048/5`; live route + byte-identical `cmp` and `high_water`/CPU still pending; never leave widened across bring-up. |
| `SCHED_FIFO` + xHCI IRQ affinity reduces 107.60 ms tail / misses | **HYPOTHESIS** | N3 REPLAY A/B with `chrt`/affinity/IRQ affinity and measured global `sched_rt_runtime_us`/`sched_rt_period_us` (per-cgroup RT files absent; `CONFIG_RT_GROUP_SCHED` absent); expect tail change at best, not closing 916 ms vs 1,001 ms; then separate live run. |
| N3 `0900` has the ~507 ms cycle and an N3-equivalent radio-side hold | **LIVE** coarse N3 cycle 2026-12-23; hold still unsupported | Coarse `gate-scan` estimated ~530–538 ms N3 period (sampling 97–192 ms); map N3 L1C2/radio layout before any hold (current hold returns layout error on N3 `0900`). |
| `spi-slave-nrf52810-rx.ko` or 1403 SPI traffic correlates with 507 ms | **PARTIAL LIVE** (passive trace live; 507 ms correlation **HYPOTHESIS**) | **LIVE N3 2026-12-23:** GPL v2 `n3_usb_spi_trace` resolved module-local `dma_rx_done_irq_rear`/`spislave_nrf52810_{irq,write,read,ioctl}` and observed a ~5.00 ms (~200 Hz) `dma_rx_done_irq_rear -> spislave_sync_xfer(0/1) -> spislave_nrf52810_read` cadence; no correlation with G3 ~507 ms cycle measured; no GPIO/RF writes. |
| `usbmon`/tracefs/tracepoints on N3 | **Not compiled (STATIC)** | `CONFIG_USB_MON`, `CONFIG_FTRACE`, `CONFIG_TRACEPOINTS`, `CONFIG_KPROBE_EVENTS` and `CONFIG_TRACING` are absent; debugfs exists with `kprobes/{list,enabled,blacklist}` (N3 SD-OS permissive **LIVE**, 2026-12-20, not stock PR #92) and no `tracing`; tracefs mount returns `ENODEV`. **LIVE N3 2026-12-23:** passive GPL v2 kprobe module `n3_usb_spi_trace` loaded/read/unloaded cleanly under stock Enforcing via labelled carrier (see [N3 SDR baseline](n3-sdr-baseline.md)). |
| GPL kprobe module resolves arbitrary kallsyms symbols | **LIVE** (N3 2026-12-23, bounded module) | `CONFIG_KPROBES=1` and GPL-only `register_kprobe` are present; `kallsyms_lookup_name` remains unexported. `n3_usb_spi_trace` resolved non-exported built-in `dw_slave_irq` (`0xffffffc0105fada0`) and all 5 loaded `spi_slave_nrf52810_rx` local functions by `symbol_name` and captured live events with no radio/GPIO/service changes; `dji_display_wait_vsync` was resolved but saw 0 calls in the window. |
| N3 panel cadence / unique fields | **HYPOTHESIS** / unqualified | Common-clock timestamps for capture, decode, submit and presentation; optical counter/high-speed camera or VOP trace; report unique fields, gaps, repeats and misses. |
| `ap8` ceiling on N3 vs G3 | G3 **LIVE** 4.3–4.4 MB/s; **LIVE N3 `0900` 2026-12-23** `demods8` 4.08–4.10 MB/s (1.5 MiB), 4.32 MB/s (512 KiB) | N3 `0900` live volatile hook, `s2_usb3_ctl demods8 ant=0x0c word=0` (pool reverted to stock), 2026-12-23 ([n3-sdr-baseline §8](n3-sdr-baseline.md#8-live-n3-volatile-hook-bench-2026-12-23-approved)). Earlier **LIVE N3 SD-OS (2026-12-22)** `host16` 2.70 fps (`in_mbps=13.5`, `loop_ms=144–145`, 34.3 % of one core, `free_wraps=0`), `host8` stalled, and `ap8` switched mid-window (`loop_ms=1133`, `in_mbps=1.4`, `ap8_published=0`); `ant-survey` `ANT3` ≈31× `ANT2`, `omc-v1` 60–61 °C ([n3-analog-cadence](n3-analog-cadence.md#live-vtx-route-profiling-2026-12-22-sd-os-090029024), [antenna-paths-and-combos](antenna-paths-and-combos.md#9-live-n3-5800-mhz-vtx-survey-2026-12-22-sd-os-090029024)). N3 ap8 now matches G3 ~4.1–4.4 MB/s, confirming the M7-bound ceiling. |

**Related live N3 SD-OS telemetry (2026-12-22).** Live display/backlight/PWM and
hardware-H.264 telemetry is recorded in
[permissive-mod-surface](../mods-and-ui/permissive-mod-surface.md) and
[display & compositor](../mods-and-ui/display-compositor-and-ui.md#4-live-n3-display-backlight--interrupt-profile-2026-12-21-sd-os-090029024). It does
not change the USB host-driver or M7-ceiling analysis above.

## 7. Radio safety limits

- **TX and RX RF.** The default hook build leaves `TXDFE` (`0x52080000..0x5209ffff`)
  writable for both TX and RX; only the CP/TX-release registers (`0x50013150..0x5001315f`)
  stay write-guarded, with `is_write_forbidden()` in `sdr/s2_ap_hook.c` returning
  `0xe0000001` there ([rxdfe-and-iq-streaming](rxdfe-and-iq-streaming.md), [sensor API](../../docs/reference/odji-sensor-api.md),
  [repository scope](../../README.md)). The previous default guard also refused `TXDFE`
  with `0xe0000001`. Bench practice applies before any live TX: lowest power first and a
  dummy load/attenuator ([tx-path.md](tx-path.md)).
  This host/USB work uses bulk-IN transfers and issues no radio/die register or control
  writes; a host driver should keep control writes separate from that data path.
- **Do not stop or freeze stock services.** Stopping `dji_sys` tears down the USB gadget
  and needs a power cycle; stopping `dji_glasses` kills the stock UI and can trip the
  loader health watchdog; stopping `dji_sdrs_agent` resets the die to BootROM `2ca3:0040`
  and requires full bring-up ([cpu-budget-and-fast-path](cpu-budget-and-fast-path.md) §8,
  [sparrow2-architecture](sparrow2-architecture.md)). Passive tracing must not claim
  interfaces 4/7/8/9.
- **No GPIO/reset writes for passive observation.** Do not pulse `reset_pin` (GPIO 0),
  drive `sys_power_pin` (GPIO 96) or toggle `fem_power_pin` (GPIO 99) as part of a passive
  trace; GPIO 0/96 remove the die/require bring-up.
- **Runtime permissive and module handling.** Permissive lasts until reboot; run
  `n3_selinux.py restore` before a firmware update or factory reset; the tool checks
  the exact device/version/build profile and both module vermagics, and writes only its
  inactive vendor slice and `dmslice` (never `/system`); N3 `1000` and G3 `1600`/`1400` use
  the `sys_perf` transport. A resident
  kernel module can panic/reboot the device; test on owned hardware with a recovery path
  (power cycle/full bring-up), keep modules matched to the exact kernel build/ABI and use
  a GPL-compatible license where GPL-only exports are needed, and restore the slice/tool
  state when finished.
