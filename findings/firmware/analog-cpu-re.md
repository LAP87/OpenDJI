# Analog CPU: static RE of the stock E3T system (fw 0900)

**Scope:** static reverse engineering of the N3 `V01.00.0900` system image and the
decompiled `system/bin` / `system/lib64` set, aimed at one question: **where can CPU be
reclaimed for analog FPV without hardware in the loop?** Everything here is read from
`/home/lenny/Projekt/opendji-archive/artifacts/zv300-0900/` (rootfs + `decomp/` +
`decomp-rest/`). Hardware confirmation is deferred to the checklist in §8.

> All binaries and configs below are target data. Values are quoted, not executed.

---

## 1. The stock system already pins the hot processes

`system/bin/product_config.sh` (`product_debug_late_config`) runs at boot:

```sh
taskset -ap 6 `pgrep dji_media_serve`   # CPUs 1+2
taskset -ap 8 `pgrep dji_glasses`       # CPU 3
```

So the four A55 cores are already partitioned:

| Core | Owner |
|---|---|
| CPU 3 | `dji_glasses` — EW UI render + the `sdr-view`/`analog-menu` overlay blits |
| CPU 1+2 | `dji_media_server` — O4 decode, DVR, liveview/stream graph |
| CPU 0 | everything else (`dji_sys`, `dji_sdrs_agent`, `dji_wlm`, `dji_agent`, `dji_amt`, `dji_ftpd`, `dji_fcdump`, `dji_charger`, `dji_arhome`, `dji_gfsk_agent`, `dji_sec`, `dji_lte`) plus **our unpinned `s2_sdr_daemon`** |

**Consequence:** the daemon currently competes with the misc services on CPU 0 while the
display mod owns CPU 3. Pinning the daemon to a core the media server is *not* using is
the cheapest possible scheduling win, and it needs no code change.

`sys_perf_monitor` is also put in its own cgroup at **10 % of one core**
(`cpu.cfs_quota_us=10000`, `cpu.cfs_period_us=100000`).

---

## 2. `sys_perf_monitor` is started unconditionally

`system/bin/dji_e3t_platform_config.sh` (`platform_service_late_config`) contains a bare:

```sh
start sys_perf_log
```

`init.e3t.rc` defines `service sys_perf_log /system/bin/sys_perf_monitor` (marked
`disabled`, but the script above starts it). `/etc/sys_perf_common.conf` has:

```
enable       = 1
period_ms    = 500
log_path     = /blackbox/system/sys_perf
max_loading  = 10
```

So a 500 ms CPU/DDR sampler writes to `/blackbox` for the whole session, capped at 10 %
of one core. That is **~0.1 core plus flash writeback that we never use**. Disabling it
(`enable = 0`, or `setprop ctl.stop sys_perf_log`) is a free win; verify the process is
running first (`pidof sys_perf_monitor`).

`trace_mmc.sh` is started in the same function (`trace_mmc.sh &`) and killed in
`product_debug_late_config` (`kill -9 \`pgrep trace_mmc.sh\``). It reads the eMMC/SD
`mrq_trace` in a `while true; sleep 2` loop, so **confirm it is actually gone** on
device (`pidof trace_mmc.sh`); a surviving `cat` child would keep reading trace nodes.

---

## 3. The EW UI renderer and the compositor are event-driven

This kills the "software renderer repaints 1080p at 60 fps" hypothesis.

- `libew_gls.so` `ew_gui_thread` (`external/ew/platform/ew_framework.c`) processes
  input, timers and signals, then checks `CoreRoot__DoesNeedUpdate`. Only if it returns
  true and `EwBspHasAvailableBufferForRender()` is true does it run
  `EwBeginUpdate → CoreRoot_UpdateGE20 → EwEndUpdate` (the software render). Otherwise
  it sleeps (`usleep(2000)`, or a 10 ms pause loop) and logs
  `EW-PLATFORM: PROF: GUI Update Time %lu ms` only when it *does* render.
- `liblw_compositor.so` `CompositorPrivThread` loops on
  `CompositorPriv::needUpdate()`. `needUpdate()` walks every `CompositorClientPriv` and
  returns true only if a client has a frame queued (`getFrameQueSize > 0`) or a pending
  command (`peepFrontCmd`). Otherwise it waits on
  `duss_osal_event_wait(..., 20000, ...)` — the 20 ms is the **timeout**, not a
  recompose cadence.

So a static UI (menu closed, analog canvas written straight into the dmabuf) should
render/compose almost nothing. If the device shows otherwise, something is invalidating
continuously; the EW log line `GUI Update Time` and the `ew_rendering` FPS counter
(`prof_cacl_fps(0xe,"ew_rendering")`) are the evidence to look for.

Our overlay does not enter that path at all: `sdr-view` writes the dmabuf and calls
`odji_display_hook_repush()`, which interposes `duss_hal_display_push_frame` — the
direct display-plane push (the same call `test_disp` uses to drive a plane from a timer).
It is not a compositor client submission, so a 20 Hz overlay push does not trigger a
1080p recomposite.

---

## 4. The DVR is a hardware OMX graph

`/etc/recorder_cfg.json`:

```json
"NormalRecord":       { "IsEnable": true,  "HasOmxGraph": true },
"BackgroundRecord":   { "IsEnable": true,  "HasOmxGraph": false, "ShareOmxGraphWith": "NormalRecord" },
"RecordStreamSink":   { "IsEnable": true,  "HasOmxGraph": false, "ShareOmxGraphWith": "NormalRecord" },
"RecSrc":  { "Name": "video_reader.mdc", "MdcChannelList": [
              { "ChlName": "zv900_liveview_lcdc_chn" }, { "ChlName": "zv900_liveview_pigeon_chn" } ] }
```

and the encoder components registered in the image are:

```
OMX.dji.video_encoder.avc.vc8000e
OMX.dji.video_encoder.hevc.vc8000e
```

The recorder therefore takes the **LCDC/liveview writeback** as its source and encodes
on the **Hantro `vc8000e` hardware encoder** — not a CPU encoder. Turning the DVR off
will not recover a core; it removes graph plumbing and buffer copies only. The
interesting part is that `RecordStreamSink` and `BackgroundRecord` are enabled and share
the `NormalRecord` graph, so the media graph exists even when the user is not recording
to a file.

---

## 5. `dji_media_server` can be stopped on purpose

`dji_media_server.rc` is property-driven:

```
on property:dji.media_server=1   start dji_media_server
on property:dji.media_server=0   stop  dji_media_server
```

The stock `wlm_cfg.json` **test** block does exactly `stop dji_media_server` /
`start dji_media_server` around a liveview test, and `dji_sys` itself sets
`property_set("dji.media_server", ...)` in the AG80X low-power entry path
(`sys_platform_v1_ag801.c`). Both prove it is a supported, recoverable operation. In analog mode the O4 link is gone, so the media server's
decode/stream graph has no useful input. Stopping it frees **CPU 1+2** (the cores it is
pinned to), which can then host the daemon. This is the single largest scheduling lever
found in the RE and is testable with one property.

Caveat: confirm nothing in the analog display path lives in `dji_media_server`. The EW
UI, the compositor and the dmabuf overlay are in `dji_glasses`; the media server is the
O4/DVR/liveview pipeline.

---

## 6. The ACPU is probably 1.2 GHz, not 1.8 GHz

`system/bin/dji_cpu_pll_frequency_check.sh` hard-codes the expected ACPU PLL per product:

| Product | ACPU PLL |
|---|---:|
| `e3t_udp`, `e3t_ac103` | **1200 MHz** |
| `eagle2_*` | 1600 MHz |
| `full_e1e_wm232` | 2150 MHz |
| other `full_e1e_*` | 1600 MHz |

The goggles report `ro.product.name=e3t_zv300` (`/system/build.prop`), which is not in
the table, so the check is skipped — but the **E3T family value is 1200 MHz**. If the
real `acpu_pll` is 1.2 GHz, every cycle estimate in
[`../sdr/cpu-budget-and-fast-path.md`](../sdr/cpu-budget-and-fast-path.md) should be
scaled by 1.5×, and the historical "160 ms CPU/field" is far less implausible.
**Verify on device before trusting any per-field timing.**

---

## 7. What this does *not* explain

The compositor and EW are event-driven, and the DVR is hardware, so the "all four cores
at 90–95 %" observation is **not** explained by the obvious suspects. Candidates left:

- `dji_media_server` still running its liveview/stream graph with no consumer.
- `dji_wlm` / `dji_sdrs_agent` polling (many `wlm_*` tasks; `dji_sdrs_agent` has
  `usleep(param_2 * 1000)` command handlers and a radio proxy loop).
- `sys_perf_monitor` (10 %) + `trace_mmc.sh` if it survived.
- The daemon itself plus the display mod's 20 Hz blit.
- A low CPU OPP (1.2 GHz) making normal work look like 90 %.

The point of §8 is to replace this list with numbers.

---

## 8. Hardware checklist (tonight)

Run in analog mode with a live VTX, one step at a time, and record before/after:

```sh
# 0. clock + governor (settles the 1.2 vs 1.8 GHz question)
cat /sys/kernel/debug/clk/acpu_pll/clk_rate
cat /sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq
cat /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor
cat /sys/devices/system/cpu/cpu*/cpufreq/scaling_max_freq

# 1. per-core and per-thread load
mpstat -P ALL 1 5
top -H -b -n 1 -p $(pidof dji_glasses)
top -H -b -n 1 -p $(pidof dji_media_server)
top -H -b -n 1 -p $(pidof s2_sdr_daemon)

# 2. what is actually running
pidof sys_perf_monitor trace_mmc.sh
ps -A -o pid,comm,args | grep -E "dji_|sys_perf|trace_mmc"

# 3. reclaim the sampler, measure
setprop ctl.stop sys_perf_log        # or enable=0 in /etc/sys_perf_common.conf
# compare daemon cpu_busy / loop_ms / frames

# 4. stop the media pipeline in analog, measure
setprop dji.media_server 0
# compare; restore with: setprop dji.media_server 1

# 5. pin the daemon to a core the media server is not using
taskset -p 4 $(pidof s2_sdr_daemon)  # CPU 2 (or 2/4 = CPU1, after step 4)
# compare cpu_busy / loop_ms / frames

# 6. EW/compositor actually idle?
logcat -d | grep -E "GUI Update Time|ew_rendering|COMPOSITOR-PRIV"
```

Expected, in order of confidence: **step 4** frees two pinned cores; **step 5** removes
cross-core contention; **step 3** recovers ~0.1 core + flash writes. None require a
code change; all are reversible. If step 4 breaks the analog canvas, restore
`dji.media_server 1` and stop there.

---

## 9. Follow-ups for REA (binary-level, when useful)

- `liblw_compositor.so` `CompositorPriv::doComposing` — count the per-frame work and
  confirm the postprocess callback can drop a frame before the LCDC push.
- `libOmxC2dCompositor.so` / `libOmxEagleC2d.so` / `/dev/c2d` — the 2D accelerator API
  for a hardware 640×360 → 1280×720 scale instead of the mod's CPU blit. The EW addon
  `libc2d_eng.so` (`C2dEngine::doScale` / `doComposing`, opened on `/dev/dji_c2d`) is
  the in-process implementation to target.
- `libwl_codec.so` / `libduml_vcodec.so` `bgRecTask` / `wl_venc_async_send_task` — how
  much of the media graph runs when no client consumes the stream.
- `dji_sdrs_agent` radio-proxy loop — its polling rate and whether it can be throttled
  while the AP hook owns `usb0bulk10`.

---

## 10. The 507 ms receive cycle — what this RE did *not* find

The external report in
[`../sdr/analog-receive-cycle.md`](../sdr/analog-receive-cycle.md) describes a steady
507 ms receive cycle (three ~169 ms phases) that keeps running with the daemon stopped.
It is radio-side, so it was worth a quick look in the Sparrow2 plaintext images
(`artifacts/sparrow2-plaintext/{ap,cp,l1c}_bllk.bin`).

- A raw scan for a `507 ms` timer value found `0x40E5` (= 507 ms at a 32.768 kHz tick)
  twice in `l1c_bllk.bin` at `0x4baca` / `0x4bad2`. **They are not timers.** The
  surrounding bytes (`… 0x40`, `… 0x0240`, `… 0x0340`, `… 0x0540` …) are a table of
  IEEE-754 doubles; `0x40E5` is just part of a mantissa. The hit is recorded here so it
  is not re-chased.
- 507 ms ≈ **50 × 10.13 ms**, and the report itself notes the 10.13 ms / 5.634 ms frame
  as a lead. The cycle is more likely a **protocol superframe / paging schedule** than
  a single timer, which means patching it is a scheduler change in CP/L1C, not a
  constant edit.
- Starting points if this becomes a workstream: the AP `pwr_ctrl` state machine
  (`dtx`/`tx0`/`tx1`/`pwr_level`, `eirp_power_tab`) and the L1C `g_link_ctx` gain bytes
  (`+0x11..+0x18` / `+0x2f..+0x30`, the `0x0a → 0x2b → 0xec` steps in the report). The
  gain-state triple is the most distinctive search key; it did not appear as a literal
  byte sequence in the three images, so it is computed, not tabled.

This does not change the host-side plan in §8: the scheduling and sampler wins are
independent of the radio cycle, and they are measurable tonight.
