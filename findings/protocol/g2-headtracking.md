# Goggles 2 (ZV900) head-tracking DUSS messages and M7 lifecycle

[Protocols and USB index](README.md) · [Discovery log](../FINDINGS_LOG.md) ·
[Tools](../../tools/headtrack/README.md)

## Scope and status

| Field | Value |
|---|---|
| Device | DJI Goggles 2 (ZV900), `ro.product.device=e3t_zv900` |
| Firmware | `ro.dji.build.version=10.00.81.84`, incremental `19109` (Android 9 userdebug/test-keys) |
| Date | 2026-12-15 to 2026-12-23 (live bench + GitHub Issue #84 cross-report + static closure + physical calibration) |
| Method | **STATIC** disassembly of AP binaries (`dji_sys`, `libapp_util.so`, `libduml_hal.so`, `libduml_osal.so`), `dji.json` routes and kernel module (`icc_chnl.ko`); **LIVE** root ADB on the bench G2, `/blackbox/system/system.log`, `/proc/driver/icc`, `GFLY*.DAT` blackbox logs and controlled DUSS framing through an experimental `dji_upgrade`-domain harness; **EXTERNAL** GitHub Issue #84 reports from other G2 owners; **HOST** parser and codec tests |
| Evidence status | **STATIC** message/layout, lifecycle, route and consumer analysis; **HOST** tests pass; **LIVE** exhaustive `0x15/0x08` injection matrix delivered/ACKed with no native `0x15/0x02`; **LIVE** M7 300 s disable and ICC state transitions observed; **LIVE** GFLY `0x4A4D`/`0x089C` IMU records decoded (200/50 Hz, unit quaternion), streamed to a PC over root ADB/TCP, and kept continuous for 579 s with periodic `dji_glasses` restarts and >330 s with a held `fg_pm` reference, with a real 300 s `dji_glasses` timer crossing observed (extra reference, usage 2->1) while ICC stayed OPEN and GFLY stayed continuous; **HOST** tick-paced output option verified live; **STATIC** closure: `0x15/0x02` is an aircraft-gimbal-only command gated by FC/UAV link and UI, not a pose stream, and GFLY supersedes it for VR |

The G2 head-tracking path is internal DUSS/ICC traffic between the MCU, `dji_sys`
and `dji_glasses`. No stock USB/RNDIS pose stream was found in the inspected AP
messages. This note records the message identifiers, payload layouts and
lifecycle logic found in the G2 build above.

## DUSS messages and routing

### Glass IMU status: MCU -> `system_service/system`

- **Message:** DUSS `0x15/0x02` (`cmd_set 0x15`, `cmd_id 0x02`, `msg_id 0x00150002`).
- **Destination:** `system_service/system` (`host 0x1c01`, pack-id `0x3c`).
- **Handler:** `dji_sys:sys_event_cb_gls_imu_status`.
- **Payload (`5 B`):** `<int16 yaw, int16 pitch, uint8 mode>` (little-endian).
- **Validation:** only modes `1` and `2` are accepted. Other modes are logged as
  `received imu ctrl message with mode %u, should not happen!` and dropped.
- **Queue behavior:** the first accepted event lazily starts
  `sys_imu_ctrl_init`, which creates a queue and a `20000` timeout timer.
  `duss_osal_timer_create` treats timeouts as microseconds, verified in
  `libduml_osal.so` (`sec = t / 1_000_000`, `nsec = (t % 1_000_000) * 1000`);
  the scheduler tick is therefore **20 ms / 50 Hz**. The callback enqueues every
  valid event and `sys_imu_ctrl_sched_task` drains the queue each tick, so the
  50 Hz value is a scheduler cadence, not a confirmed sample rate.
- **Forwarding:** `sys_imu_ctrl_sched_task` emits DUSS `0x04/0x0A`
  (`uav_gimbal_set_control_gimbal_angle`) to `gimbal:0` (`host 0x0400`) with a
  `12 B` payload. The static payload has `yaw=0`, `int16 pitch` at bytes
  `[4:6]`, `0x0014` at `[6:8]`, `0x92` at byte `8` for modes `1/2` (otherwise
  `0x02`), byte `9 = 2`, and `0x0006` at bytes `[10:12]`.
- **Consumers and gating:** the sole AP consumer is this passive gimbal
  forwarder; the handler never replies to the MCU and there is no local UI,
  PC, media or pose consumer. In `dji.json`, the `system_service/system` route
  to `gimbal:0` (`40`) is `status: 0` with `route_control.wl_mode: 3` and local
  fallback `vt_gnd: 7`, i.e. the route depends on the wireless/aircraft link
  and is disabled on the bench. The AP has no request/subscription message for
  `0x15/0x02`; it is unsolicited MCU-originated traffic.
- **No timestamp:** the message carries no timestamp; arrival rate and burst
  cadence require a live capture.
- **Live handler validation (2026-12-18 host date):** a synthetic DUSS
  `0x15/0x02` frame injected in `dji_upgrade` (`msg_id 0x00150002`, target
  `0x1c01`, attr `0`, `5 B` payload yaw `1234`, pitch `-567`, mode `2`)
  reached `dji_sys` and produced `received imu ctrl message firstly, start the
  task!` and `glass imu yaw=1234, pitch=-567, mode=2, send yaw=0, pitch=-567`.
  This confirms handler registration, payload decoding and the scheduler path.

### Head-track condition: app -> `imu:2`

- **Message:** DUSS `0x15/0x08` (`cmd_set 0x15`, `cmd_id 0x08`, `msg_id 0x00150008`).
- **Destination:** `imu:2` (`host 0x1902`), sent by
  `HeadTrackManager::sendHeadTrackConditionToM7` with attribute `0x40`.
- **Payload (`2 B`):** `{condition_type, value}`.
  - `condition_type` `1`: motor-up state.
  - `condition_type` `2`: head-track enable/disable.
  - `condition_type` `3`: UAV head-track support state.
- **Native callers and gating (STATIC, G2 `libapp_util.so`):** G2 has only
  condition types `1`/`2`/`3`; there are no type `4`/`5`/`6` call sites and no
  G3-style `setPanoPreviewSwitch` or `0x15/0x31`/`0x15/0x32` angle path.
  - `type 1` comes only from FC OSD push handling (`handlePushOsdData`, OSD
    bit 3) and FC motor-state callbacks (`fcMotorStateChanged`), not from local
    values.
  - `type 2` on the remote path is sent by `updateHeadTrackStatus` only when
    `fcPushHeadTrackAck` receives an FC ACK of `fl_head_follow_enable_0`
    (`processUavFcCmd` requires the matching parameter hash, result byte
    success and status 0). Local drone types `0x71`/`0x72` use
    `setLocalHeadTrackStatus` directly; other/remote types go through the
    FC-gated `fcSetHeadTrackingEnableWrap`, which can also reject enable when
    `FancyModeManager::getFancyModeSwitch() == 1`.
  - `type 3` follows UAV link/support state (`0` no link, `1` support, `2`
    unsupported). Boot without a UAV link sends `1=0`, `3=0`, matching live
    logs; the UI callback `gs_set_head_tracking_enable` only starts this
    FC-gated flow.
  - The `GlassManager::getMcuStaticStatus` `0x15/0x08` query (payload byte
    `0x04`, attr `0x1040`) is spawned only for glass type 2 (`e3t_zv901`), not
    for G2 `e3t_zv900` (type 1); it is a static-status query, not a pose
    command. Other `imu:2` traffic is calibration/power/reboot only.
- **Live delivery check (2026-12-18 host date, device clock 2026-09-11):**
  exact event frames (`msg_id 0x00150008`, target `0x1902`, attr `0x40`,
  `2 B` payload) were sent from a `dji_upgrade`-domain `duss_shell` client with
  the source host patched to `0x1c00` (and separately from `test` index 0
  `0x1e00`, which has a return route in `system_service`). Conditions
  `1=1`, `3=1` and `2=1` were each acknowledged by `cmdSet 0x15` in
  `dji_glasses` logs while ICC was open; stock `dji_glasses` boot conditions
  `1=0`, `3=0` produced the same ACK at boot (`ret 0`). Additional bench
  variants were delivered and ACKed: source `0x1c00`, attrs `0x00`/`0x40`/
  `0x1040`, `type1` `0`/`1`, `type3` `0`/`1`/`2`, `type2` `0`/`1`/`2`, and
  orders `1,3,2`, `3,1,2`, `2,0 -> 1,1 -> 3,1 -> 2,1` plus back-to-back
  millisecond bursts. A further exhaustive sweep of every `(type1, type3)`
  pair (`type1` `0`/`1`, `type3` `0`/`1`/`2`) both before and after
  `type2=1`, with source hosts `0x1c00`, `0x1c01` and `0x0a01`, was also
  ACKed. None produced a `0x15/0x02` handler log (`glass imu` count stayed 0
  after the synthetic validation), and long waits (~40 s) did not change it.

### Paths absent on G2

- No G3 `0x15/0x51` head-track-angle subscription was found in G2
  `libapp_util.so`.
- No G3 `0x15/0x31`/`0x15/0x32` quaternion stream and no `media_service` route
  `192 -> imu:2` were found.
- `duss_hal_gyro_get_raw_data` in `libduml_hal.so` is a generic dispatcher; no
  inspected G2 AP process imports it.

## Head-track enable flow on G2

Static call chain in `libapp_util.so`:

1. `HeadTrackManager::setHeadTrackStatusWrap(true)` branches by drone type:
   unsupported types `0`/`0x50`/`0xfd` return `-1001`; local types
   `0x71`/`0x72` call `setLocalHeadTrackStatus` directly; other/remote types
   call `FlyCtrlManager::fcSetHeadTrackingEnableWrap(true)` (and reject enable
   if `FancyModeManager::getFancyModeSwitch() == 1`).
2. For the remote branch, `fcSetHeadTrackingEnableWrap(true)` marks the request
   pending and wakes `FlyCtrlManager::fcHeadTrackingEnableTask`, which sends FC
   configuration `fl_head_follow_enable_0`.
3. The FC acknowledgement reaches `fcPushHeadTrackAck` (the only native caller
   of `updateHeadTrackStatus`), which calls
   `HeadTrackManager::updateHeadTrackStatus(value)`.
4. `updateHeadTrackStatus` calls
   `sendHeadTrackConditionToM7(2, value)`, producing DUSS `0x15/0x08` type
   `2=1` or `2=0` to `imu:2`.

`HeadTrackManager::onUavLinkChanged` sends condition types `1` (motor) and `3`
(UAV support). On the bench with no UAV link, boot logs showed condition `1`
with value `0` and condition `3` with value `0`. Because no FC/UAV link exists
on the bench, the remote `type 2` path cannot complete; the exhaustive
injected `0x15/0x08` matrix was still ACKed at the DUSS layer but never
produced native `0x15/0x02`.

## M7 power and reboot lifecycle

Static findings in G2 `libapp_util.so`:

- `SysmodeManager::fgRpmCreateTimer` (`0xefd40`) uses timeout `0x07270e00` =
  `120000000` us = **120 s**.
- `fgRpmCreateTimer` is called from `setSysmodeScene` when leaving scene `1`
  (`gs_Liveview` / SDR) if a timer is not already armed.
- `fgRpmTimerEntry` (`0xefe54`) logs `switch out of SDR mode, to disable M7`,
  checks `fg_rpm_on_count_get`, and when the count is `1` calls
  `SysmodeManager::fcFGRpmRequestReboot` (DUSS to `0x1902`). It then calls
  `fg_rpm_off_sync_suspend` and logs `disable M7 success`.
- `FlyCtrlManager::fcSetFgRpmActiveStateWrap(false)` (`0x17720c`) has two
  branches:
  - `fcFGRpmGetCount() == 1`: calls `fcFGRpmSetRebootDevice`
    (`Set M7 Reboot`, DUSS to `0x1902`).
  - otherwise: calls `fcFGRpmClose`, which invokes `fg_rpm_off_sync_suspend` and
    logs `disable M7 success`.
- No **300 s** `duss_osal_timer_create` call site was found among the 27 sites
  in G2 `libapp_util.so`; the only long timer there is the 120 s `fgRpm` timer
  above.

**LIVE (2026-12-18 host date, device clock 2026-09-11):** the M7 window on the
bench is **300 s**, not 120 s. `dji_glasses` logs `fcFGRpmOpen(): enable M7
success` at boot and `fcFGRpmClose(): disable M7 success` exactly 300 s later:

- 12:18:14.607 -> 12:23:14.685 (300.078 s)
- 12:12:42.209 -> 12:17:42.289 (300.080 s)
- 12:04:37.594 -> 12:09:37.672 (300.078 s; this cycle also logged
  `fcFGRpmSetRebootDevice(): Set M7 Reboot`)

Immediately after the 300 s disable, `/proc/driver/icc` showed the MCU side of
the channel as `CLOSED`; after a clean reboot it showed both directions `OPEN`.
So the external ~300 s observation matches the live M7 disable timer, while the
AP 120 s constant found statically does not by itself explain the 300 s wall
time.

### `fg_pm` runtime-PM reference counting (keepalive root cause)

**STATIC + LIVE (2026-12-20):** the 300 s M7 window is enforced through `fg_pm`
runtime-PM references, not a standalone periodic M7 timer:

- `libfg_pm.so` exposes `/dev/fg_pm` ioctls `0x4601` (`fg_rpm_on_sync`) and
  `0x4606` (`fg_rpm_off_sync_suspend`); unlike ZV300/G3 it has no keepalive
  ioctl. `FlyCtrlManager::fcFGRpmOpen` calls `fg_rpm_on_sync`, and the later
  `fcFGRpmClose`/`fgRpmTimerEntry` calls `fg_rpm_off_sync_suspend` when the 300 s
  timer fires (sending `Set M7 Reboot` when the usage count was 1). When the
  last reference drops, `fg_pm` runtime-suspends (`fg do rpm suspend`), the MCU
  side of ICC closes and GFLY stops.
- The sysfs device is `/sys/bus/platform/devices/f2600000.fg_pm/`; its
  `power/runtime_usage`, `/system/bin/fg_pm -c` and `fg_rpm` timer count agree.
  `power/control=on` (`pm_runtime_forbid`) or `/system/bin/fg_pm -O` holds one
  extra reference; `auto`/`-F` releases it.
- `setprop dji.glasses_service 0` SIGKILLs `dji_glasses` before it can run
  `fcFGRpmClose`, leaking one reference per restart. The bench unit had
  `runtime_usage=5` with `dji_glasses` stopped and GFLY still growing; the old
  restart-loop keepalive is therefore leaky as well as visually disruptive.
- **Live verification:** holding one `power/control=on` reference and draining
  the old leaked refs to usage 2 (held ref + `dji_glasses`) gave 66,001 samples
  over 330 s at 199.9998 Hz device ticks, no tick gap >6 ms, ICC channel 1/2
  OPEN and GFLY047 growing continuously while `runtime_usage` stayed 2 and no
  new `fg do rpm suspend` appeared. An exact `fg_pm -u` (`0x4606`) simulation
  dropped usage 2 -> 1 and stayed active. The concurrent G2 SDR/analog session
  killed `dji_glasses` at ~198 s before the real 300 s timer fired, so a clean
  exclusive timer-crossing run was not completed in that 20 December run;
  `power/control` was restored to `auto`.
- **Real 300 s timer crossing (2026-12-21, fresh G2 boot):** with one extra
  `fg_pm` reference present (from a SIGKILLed prior `dji_glasses`) and a
  manually started `tgd`/`dji_glasses` (`PID 2923`, uptime ~283 s), a 95 s live
  capture spanned the real 300 s timer expiry at uptime 580–584 s:
  `runtime_usage` dropped **2 -> 1**, `runtime_status` stayed `active`, all
  four ICC directions stayed `OPEN`, the same `GFLY048.DAT` file kept growing
  (latest index remained `48`), and the host bridge received **19,001 samples
  / 95.008 s = 199.993 Hz** with no host gap above 47.2 ms (host bursts; p99
  20.5 ms). No `Set M7 Reboot`/suspend occurred. The controlled 330 s held-ref
  run and exact close-ioctl simulation above cover the held-ref side; a
  repeated `power/control=on` crossing in a fully exclusive session is optional
  confirmation rather than a blocker.
- **Restart-loop UI side effects:** each SIGKILL/restart logs VOP plane release
  (`disp_vop_deinit`), `ext_touch`/`ext_key` disconnects and ~1.1–1.5 s later a
  new VOP/input init; expect UI/menu reset and transient blank/flicker (not
  visually assessed on the panels). The single-reference keepalive avoids this
  teardown and can stay held for the whole session.

## USB composition and PC route

**STATIC (`dji.json`) + LIVE root ADB observations:**

- `system_service/system` maps PC hosts `0xa0`–`0xa3` to channel `bulk` using
  `/bulk/pc` with USB interface `4` and protocol v1 (`pc` target, indices
  `0`–`3`). Other services (`glass_service/gls_sdr`, `test/diag`,
  `system_service/all`, `blackbox_service`, `sdrs_agent_service`, etc.) map
  `pc` locally through `glass:1`.
- `system_service/system` routes `imu:2` (`0x1902`, route key `192`) over ICC
  channel 1 (`ap0-mcu0-1.0` / `mcu0-ap0-1.0`, protocol v1). `dji_glasses`
  (`glass_service/gls_sdr`) bridges the same target locally via `glass:1`.
  `blackbox_service/blackbox_local` instead maps `imu:2` over ICC channel 2
  (`ap0-mcu0-2.0` / `mcu0-ap0-2.0`), which is the channel opened by
  `dji_blackbox` rather than `dji_sys`.
- In stock mode the G2 enumerates as `2ca3:0020` with interfaces `0..7`,
  including mass storage and five vendor `ff/43/01` bulk interfaces; the
  external DUML pipe is interface 4 (`OUT 0x04` / `IN 0x85`).
- The marker-root diagnostic composition is `2ca3:0021` and
  `sys.usb.config=uvc,bulk,adb`; on the live bench unit the observed USB
  descriptor/config string was only `uvc,adb` (UVC + ADB, interface 2), with
  **no vendor bulk interface 4**, so the PC bulk route cannot be observed from
  that composition. `dji_sys`'s AC103 USB state machine can also set
  `sys.usb.config` to `uvc,adb`, `uvc`, `rndis,mass_storage,bulk,adb`,
  `rndis,mass_storage,bulk`, `rndis,empty_storage,bulk{,adb}` and
  `rndis,mass_storage,bulk,acm,adb` depending on accessory/charger state.

## Rootless acquisition surfaces (2026-12-20 offline survey)

**STATIC/OFFLINE verdict: no verified rootless G2 IMU/pose path exists today.**
A new rootless-accessible file-export surface exists on stock MI04, but it does
not currently yield plaintext live pose:

- **Generic DUSS file server (`dji_blackbox`):** `main` calls
  `duss_file_server_create("file_trans_server", 4)` unconditionally and
  registers DUSS `0x00/0x2A` op `0x08` (`FILE_TRANS_OP_SEND_REQUEST`) in its
  event client (`host_dji_blackbox` `0x5a04`/`0x5e40`, handler table entry at
  `0x61830`/`0x61838`; `host_libduml_frwk.so` `duss_file_server_create`
  `0xdf274`, `FILE_TRANS_OP_SEND_REQUEST` `0xe1104`). It is statically reachable
  from the PC over stock `2ca3:0020` MI04 (IF4 `ff/43/01`, EP `0x04`/`0x85`).
  Request framing: DUML v1 sender `0x0A` (or `0x2A`) -> `0x5D` blackbox/2,
  `attr 0x40`, `cmd_set 0x00`, `cmd_id 0x2A`, payload
  `[0x08][len][path][optional 09 01 flags]`.
- **Path filter blocks plaintext GFLY:** the recorded bench cmdline is
  `mp_state=production`, `androidboot.secure_debug=0`. Without the extension
  (`flags=0`) only six allowlist paths match (`/blackbox/flight_record/`,
  `/blackbox/flyctrl/`, `/blackbox/info/export_list.json`,
  `/data/public/device_config.json`, `/tmp/device.crt`,
  `/blackbox/info/list.json`); `/blackbox/gls_flyctrl/GFLY*.DAT` is denied
  (`gls_flyctrl` != `flyctrl`; `..` also denied). With `flags=0x04` the broad
  `^/blackbox/` filter passes (except `/blackbox/upgrade*` and `..`), but the
  same bit sets `file_node[0x18]` and triggers `log_get_encrypt_type`; on
  production the sender emits a **LOGH/AES encrypted snapshot** (`.enc`,
  `liblog_util`/`amt_get_derive_log_key`). No public G2 key/standalone decrypt
  exists; G3's donor-harness method is not proven for G2.
- **Transport/protocol is normal DUSS, not G3 raw TRANS:** G2 `dji.json` has no
  `log_export` tool (`tools=[log_alignment]`), `0x00/0xEA` returns `0xFF`, and
  `duss_file_add_trans_mode` is never called, so the server uses normal
  `duss_event_send_v2` sender/ack events rather than G3's raw `0x2112adde`
  stream. A normal-mode receiver/ack client is unimplemented/untested on G2.
- **Snapshot, not live pose:** the server snapshots one file rather than
  tailing/streaming offsets; even plaintext would require polling a growing
  ~16 MB/300 s GFLY file (and still face the M7 300 s window).
- **Other surfaces checked:** `00/89` `duss_event_shell` has no file-transfer/
  shell-exec subcommand; `0x19/0x31` SD export is config-gated off;
  RNDIS/UVC/mass-storage/`/proc/driver/icc` expose no IMU; G2 lacks G3
  `0x15/0x31`/`0x15/0x32`; native `0x15/0x02` is aircraft-gimbal-only.
- **Safe test guidance:** never remove `/data/enable_uvc` on the bench G2
  (build `10.00.81.84`, post-SSID-exploit; removing the marker returns stock
  USB without root ADB and likely loses root permanently). A read-only test
  needs a stock `2ca3:0020` unit (or its brief boot stock window): first
  request plaintext `/blackbox/info/list.json` (`flags=0`), then `flags=4` to
  confirm LOGH, then current GFLY path `flags=0` (expect deny) / `flags=4`
  (expect LOGH header; stop after header). Do not send `0x19/0x31`,
  `0x00/0xEA/EB`, upgrade or ICC channel-0 commands.
- **Clean-room helper:** `odji-vr-shim` commit `839f34c` adds
  `odji_vr_shim.g2_file` (request builder with verified hex examples, stock
  path-filter model, LOGH/plaintext classifier, PC ack helpers) with unit
  tests 25/25; no USB I/O or hardware access.

## External Issue #84 report

GitHub Issue #84 ("Goggles 2 (ZV900) — Native IMU / head tracking research",
`LAP87/OpenDJI`) collects independent MSFS/OpenTrack interoperability work. Its
reporter (`Lrnoxium`, 2026-12-15) describes USB video streaming already working
and read-only probing of passive/active USB bulk transfers across `MI03`–`MI07`,
RNDIS TCP streams on ports `8901`–`8904`, external six-axis IMU correlation,
and the existing Natartos G3 head-tracking implementation, with no inertial
stream identified yet on stock G2 V01.14.

Another experimenter (`Eimead`) reported on 2026-12-15 and clarified on
2026-12-18:

- USB acquisition was on G2 firmware `01.12.00.00` (pre-root) with
  Wireshark/USBPcap on vendor bulk `MI04` (OUT `0x04`, IN `0x85`), with valid
  DUML CRC8/CRC16. The **200 Hz records were reconstructed from a USB-exported
  log**, not confirmed live `0x15/0x02`; the batch-of-16 interpretation remains
  unverified and the exact UI/FC state for that capture is still being
  confirmed.
- Record types in the exported log: `0x4A4D` = 59,913 records (~200 Hz) and
  `0x089C` = 14,979 records (~50 Hz). Clock estimate 3,840,000 ticks/s,
  maximum stabilized sample interval 5.034 ms, zero CRC rejections, and all
  14,978 comparable six-axis pairs match exactly
  (`slow[i] == fast[4*i+3]`).
- The final 200 Hz sample (tick 1,176,252,118) is followed 229 µs later by a
  `0x8000` record of length 54 at tick 1,176,252,998: `INFO:disable sensors
  for reboot`. On two boots `FlyCtrlManager` issued `Set M7 Reboot` exactly
  300 s after M7 activation; older boots with `Uav support local connected`
  events showed GFLY activity beyond that threshold.
- Independently observed `CHL, [00] size: 2, name: gls_flyctrl, host: 0x1902`.
- On rooted G2 V01.14 they now have live orientation acquisition, PC-side pose
  reception and desktop rendering without visible tearing; rootless acquisition
  remains open. They asked whether GFLY continues recording inertial samples on
  our bench while `0x15/0x02` remains absent.
- Earlier report: endurance run `GFLY047` captured 150,549 valid IMU frames over
  12m32.76s without interruption, including 55,016 after an M7 reboot request;
  run `GFLY079` (rooted G2 V01.14) stopped at exactly 300.002 s, coinciding
  with `Set M7 Reboot` and `disable M7 success`; switching to Audience Mode did
  not reactivate the M7. Stable PC-to-G2 video injection at 1080p60 / 24 Mbps
  with RNDIS at `192.168.60.2`, and the ICC devices observed locally
  (`/dev/icc_dev`, `/dev/shared_mem`, `/dev/fg_pm`, `/dev/peri-timestamp`,
  `/sys/devices/.../soc:icc`, `[irq/237-icc int]`) were also reported.
- Open questions from the external thread: expected `0x15/0x02` update rate,
  whether a separate path carries roll/raw gyroscope/full orientation, whether
  handler registration depends on system/radio mode, and how ICC relates to
  the MCU/M7 lifecycle.
- **2026-12-20 external follow-up (Eimead, issue comment `7921702162` thread):**
  preliminary simultaneous PC video + head tracking on G2 in Microsoft Flight
  Simulator: 3,407 orientations, **113.83 Hz** effective tracking, median
  tracking RTT **8.21 ms**, max gap **35.39 ms**; video **23.18 FPS**, median
  decode 37.50 ms, **899/899** accepted renders, 0 errors and no black bands.
  They reported some latency/stuttering in flight and offered sanitized
  captures/details (runtime USB composition/descriptors, video transport,
  display sink, keepalive and timing methodology); we requested those details
  and shared our `fg_pm` keepalive and tick-pacing results. This is an external
  preliminary report, not locally reproduced; its exact video transport/display
  path is still unknown.

The 300 s M7 disable is reproduced locally (above). Our local GFLY result below
answers the GFLY/`0x15/0x02` question: GFLY records inertial samples at
200/50 Hz while no `glass imu` (`0x15/0x02`) handler log appears. The USB-exported
`0x4A4D`/`0x089C` records are GFLY records, not `0x15/0x02`; `0x15/0x02` is an
aircraft-gimbal command with no local/PC consumer, so it is not a missing pose
stream. A comment on 2026-12-18 (`issuecomment-7848703874`) asked about the USB
interface/capture method, enable trigger/FC link and a sample frame; no
follow-up reply was posted yet at the time of writing.

## GFLY (`gls_flyctrl`) orientation source and userspace shim path

**STATIC + LIVE (bench G2, build 10.00.81.84):**

- `dji.json` maps `blackbox_service/blackbox_local` route key `192` to
  `imu:2` over ICC channel 2 (`ap0-mcu0-2.0` / `mcu0-ap0-2.0`), matching the
  `gls_flyctrl` blackbox module (`/blackbox/gls_flyctrl`, prefix `GFLY`). On
  the bench, `/blackbox/gls_flyctrl/GFLYNNN.DAT` (index in `latest`) grows only
  while M7/ICC is active and is owned by root.
- GFLY file framing: a `0x100`-byte file header ending in `DJI_LOG_V3;`,
  followed by `0x55` records using the same length/CRC8/CRC16 framing as DUML
  (`crc8` seed `0x77`, poly `0x8c`; `crc16` seed `0x3692`, poly `0x8408`),
  with occasional 256-byte zero gaps at flush boundaries. After the frame
  length/CRC8, the body starts with `<u16 record_type, u32 tick>` (tick rate
  **3,840,000 ticks/s**); the remaining payload bytes are XORed with
  **`tick & 0xff`**.
- `0x4A4D` (100-byte frame, **~200 Hz**): 88-byte payload of little-endian
  float32 fields. Offsets `0/4/8` = gyroscope (x, y, z), `12/16/20` =
  accelerometer (x, y, z), `36` = temperature (°C), `54/58/62/66` = unit
  quaternion `(w, x, y, z)`, and `70/74/78` = yaw/pitch/roll in degrees
  (consistent with the quaternion). The first record is zero before sensor
  warm-up; non-zero records have unit-norm quaternions. At rest, rotating world
  gravity `(0, 0, -1)` by the inverse quaternion reproduces the accelerometer
  vector within ~0.02 g, consistent with `q` being body-to-world and with the
  standard roll/pitch/yaw formulas.
- `0x089C` (48-byte frame, **~50 Hz**): 36-byte payload with the same
  gyroscope/accelerometer floats at offsets `0..20` and temperature at `24`;
  its first six floats match every fourth `0x4A4D` record exactly (verified
  14,979/14,979 slow records against fast records).
- `0x8000` records are variable-length M7 text logs after XOR decoding, e.g.
  `{root}INFO:reset by power[0]`, `[L-FMU/VERSION]...`,
  `{task_a}INFO:disable sensors for reboot`, and
  `{task_a}INFO:eram sleep sync, timeout tick:313777`. Other types appear at
  lower rates (`0x4F74`/`0x08D0`/`0x057A`/`0x057B` at 150 Hz, etc.).
- Full file `GFLY029.DAT` (16,680,683 B): 344,339 valid records over
  **299.583 s**, including **59,913** `0x4A4D` (~200 Hz), **14,979** `0x089C`
  (~50 Hz), 15,997 `0x8000`, and 14,978 `0x8010`. This reproduces the external
  counts/rates and 3.84 MHz tick clock. During that whole capture the
  `glass imu` log count was **0** and no `0x15/0x02` handler log appeared; the
  M7 window closed after ~300 s and the file stopped.
- **Live shim proof:** after restarting `dji_glasses` (`setprop
  dji.glasses_service 0/1`, ~3 s, ICC OPEN, new `GFLY030.DAT`), a root
  userspace tailer (`tools/headtrack/gfly_live.c`, run as `u:r:su:s0` from
  `/data/local/tmp/odji-ht`) decoded `GFLY030.DAT` while it was being written.
  Over the host ADB pipe it delivered **1,508 orientation records in 7.505 s
  (~200.79 Hz)**; device tick span was 7.535 s, host-vs-device elapsed delta
  stayed within `-0.034..+0.003 s`, and quaternion norms were
  `0.999999..1.000001`; `glass imu` stayed 0. This demonstrates a reversible
  root userspace shim path that needs no firmware or `/system` write: tail the
  `GFLY*.DAT` file, decode `0x4A4D`, and forward pose to a PC over ADB, TCP or
  another transport. `gfly_shim.c` exposes the same decoded stream on a
  localhost TCP port (`adb forward`); a host client received **1,001 records
  in 4.997 s (~200.1 Hz)** with unit-norm quaternions. Restarting
  `dji_glasses` twice while M7 was open kept ICC OPEN and `GFLY031.DAT`
  growing continuously across both restarts; the largest post-warmup
  `0x4A4D` tick gap was 5.033 ms. A longer keepalive test restarted
  `dji_glasses` every ~43 s for 9 cycles (15:51:58–16:00:06): ICC stayed
  OPEN, `GFLY031.DAT` stayed continuous for **579.48 s** with **115,893**
  `0x4A4D` (199.996 Hz), **28,973** `0x089C` (49.999 Hz), quaternion norm
  `0.99999992..1.00000012`, no post-warmup tick gap above 5.033 ms,
  `glass imu` count 0 and no `disable M7` in the log tail. This gives a
  practical keepalive beyond the 300 s window, though restarting
  `dji_glasses` may interrupt UI/service state (not visually assessed). A
  lighter single-reference `fg_pm` keepalive and 330 s capture are documented
  above. Root is required to read `/blackbox/gls_flyctrl/`.
- **Pose timing/drift/axes (2026-12-20 bench):** direct 15 s Q-line capture
  measured 3,001 samples / 15.0000146 s device ticks = **199.9998 Hz**, tick
  deltas 4.978–5.025 ms with no gap >6 ms, quaternion norm
  `0.99999906..1.00000095`, accelerometer norm ~0.99 g and gravity error mean
  0.053° / max 0.164°. Raw stationary drift was **0.841° over 15 s** and
  **2.594° over 330 s** (~0.47°/min yaw on the tilted bench pose). Host arrival
  is bursty (p50 3.18 ms, p99.79 ms, max 46.6 ms without extra ADB load; mean
  5.0 ms) due to the 5 ms EOF poll/file flushes despite clean device ticks.
  Exact sensor-to-host latency needs external motion/clock sync. **Physical
  axis/sign calibration (2026-12-23):** an 85 s live capture (16,966 samples,
  200.03 Hz, unit quaternions) with the headset at ~70° reference yaw measured
  body-frame deltas of **yaw +56.8°** for turning right, **pitch +38.1°** for
  looking up and **roll +27.2°** for right-ear-down tilt. Signs match the
  OpenTrack convention (`+yaw` right, `+pitch` up, `+roll` right ear down) and
  need no `--invert-*`. The same capture showed that world-frame recentering
  mixes a pure look-up into yaw/roll when reference yaw is non-zero (body
  pitch +38.1° became world-delta yaw -7.9°, pitch +15.4°, roll -35.2°), so
  the host bridge default is **body-frame** `conj(q_ref) * q_cur` again
  (`--recenter-frame world` remains selectable for gravity-aligned analysis).
  Optional **tick pacing** (`--tick-paced
  --jitter-ms MS`) schedules output on the 3.84 MHz device-tick timeline with a
  jitter buffer: in 18 s live captures, raw output had interval stdev 5.54 ms /
  p99 18.58 ms / max 25.70 ms (31 gaps >20 ms); `--jitter-ms 60` gave stdev
  0.606 ms / p99 5.14 ms / one 37.9 ms gap; `--jitter-ms 100` gave stdev
  0.332 ms / p99 5.14 ms / max 18.36 ms / zero gaps >20 ms, all at ~200.0 Hz.
  The tradeoff is the added jitter-buffer latency.

## ICC and service-domain observations

**STATIC + LIVE (G2 `icc_chnl.ko`, root ADB):**

- The ICC kernel module exposes three AP0<->MCU0 channel pairs:
  `ap0-mcu0-{0,1,2}` and `mcu0-ap0-{0,1,2}`.
- Channel 1 is opened by `dji_sys`; channel 2 is opened by `dji_blackbox`.
  Opening either from another process returns `-8004` (already opened).
- Channel 0 open/close from `su:s0` succeeds.
- SELinux allows `su` to open `/dev/icc_dev`, but `su:s0` cannot connect to the
  DUSS abstract Unix sockets under `@/duss/mb/`, so a standalone `su` process
  cannot simply attach to the DUSS router.

**LIVE incident (2026-12-17):** a read-only channel-0 probe that called
`duss_hal_icc_reset(handle, 5)` and `duss_hal_icc_receive()` left the probe
process in uninterruptible sleep in the kernel `icc_irq_send` path, and the
unit's USB/ADB link dropped afterwards. The probe binary was removed, and no
such process was observed after the unit reconnected. Do not repeat channel-0
reset/receive ioctls until the MCU channel protocol and peer are understood.

**LIVE service-domain harness (2026-12-18 host date):** stock `dji_glasses` and
`dji_sys` remain protected and `su:s0` still cannot connect to `@/duss/mb/*`.
`dji_upgrade` is in `dji_domain` and can execute files created under `/tmp`
because SELinux type-transitions `tmpfs` files to `dji_upgrade_tmpfs` with
`execute`. The `upgrade_test` init service runs
`/system/bin/start_upgrade_test.sh -e dji.upgrade_test_param`; its unquoted
`upgrade_test $(cat /data/upgrade_test_param)` plus the
`busybox unzip -o <package> -d <base>/` `system()` call in
`upgrade_test functest external_upgrade` gives a controlled shell-injection
vector in `dji_upgrade` when the base path contains shell syntax. This is an
experimental research path, not a firmware write; it starts an upgrade-test /
sysmode session and is not a production shim.

- `/proc/driver/icc` is readable (writing `dump` remains forbidden/risky) and
  reports each virtual-channel direction and peer status. After a clean boot
  both `ap0-mcu0-1` and `mcu0-ap0-1` directions were `OPEN`. Once M7 disabled
  after 300 s, the MCU side became `CLOSED`; sends failed in kmsg with
  `ap0-mcu0-1.0 target is not ready, target status:0` and the DUSS router
  reported `-1012` (`EAGAIN` mapped in `linux_icc_send`).
- A custom `duss_shell` client can be run in `dji_upgrade` using
  `/data/dji/duss_shell.conf` plus `DJI_JSON=/tmp/<copy>.json`: a new
  `test/diag_ht` role at host index 9 (`0x1e09`) avoided the stock `test/diag`
  host `0x1e07` held by the running `upgrade_test` process. DUSS v1 pack-id
  mapping preserves only 3 low index bits, so index 9 aliases to test index 1
  (`0x1e01`) on the wire; use indices 0..7 for unique test hosts.
- `duss_shell msg_send ...` is **not** a raw DUSS MB command sender: a preload
  dump of `duss_event_send_sync_v2` showed `msg_id 0x00000089` and an ASCII
  payload `msg_send target_machine=...`. Use a custom event frame for real
  `0x15/0x08` traffic.
- Exact stock `0x15/0x08` framing was built with `msg_id 0x00150008`,
  destination host `0x1902`, attr `0x40`, length `2`, payload `{type,value}`
  and the event-client / MB-client source host patched to `0x1c00` (spoofing
  `dji_glasses` without binding its socket). Calling the internal
  `duss_event_send_pack` helper directly avoided `duss_event_send`'s
  command-descriptor lookup on the test client. The MCU/`imu:2` ACKed every
  injected condition (`duss_common_ack_handler cmdSet: 0x15` in `dji_glasses`
  logs), including back-to-back `1=1`, `3=1`, `2=1`. This validates the
  `0x15/0x08` payload/routing but did not yet make `imu:2` start emitting
  `0x15/0x02`.

**Battery workaround, persistent `dji_upgrade` agent and capture limits
(2026-12-18 host date):** with the battery at 19%, the upgrade test's
`external_upgrade` request was rejected by `dji_upgrade` (`ret=204` from
`check_battery_remain_power_pre_trans`, which requires at least 20%). Stopping
`dji_glasses` briefly (`setprop dji.glasses_service 0`) makes the battery DUSS
query to `0x1c00` fail/retry and `get_battery_ratio_val` falls back to 100%,
allowing the `upgrade_test external_upgrade` staging command to run;
`dji.glasses_service` was restored to `1` immediately afterwards. A persistent
`dji_upgrade` background job loop (`/data/local/tmp/odji-ht/agent_loop.sh`,
PID 2910) was then used to execute test jobs through
`/data/local/tmp/odji-ht/agent_req` without stopping `dji_glasses` during
active M7 windows. A local capture hook (`capture_cond.so`) that attempted an
inline hook of `duss_event_send_pack` in `dji_upgrade` failed because
`mprotect`/`/proc/self/mem` returns `EACCES` (errno 13) in that domain; raw
capture still needs a proper DUSS client callback or service-domain code
execution. The test harness leaves `/data/dji/duss_shell.conf`,
`/data/local/tmp/odji-ht/`, `/data/x`, `/data/y*` and `/tmp` copies on the G2
for cleanup after the investigation.

## Limitations and open checks

- **Closed/scoped for VR:** native `0x15/0x02` was not captured, and the AP
  trigger surface is now exhausted: every native `0x15/0x08` caller, M7/`imu:2`
  command and gimbal route was accounted for, and the remote head-track enable
  is FC/UAV-ACK-gated while the sole gimbal forwarder depends on the
  wireless/aircraft link route. The exact M7 firmware emission condition cannot
  be read statically because the M7/`gls_flyctrl` image was not extracted; an
  optional aircraft/FC-linked gimbal confirmation is the only remaining check
  and is not required for the GFLY VR path.
- The 50 Hz value is the `dji_sys` scheduler tick; actual MCU emission rate may
  be higher and batched, but native `0x15/0x02` is not a pose stream. The
  external ~200 Hz orientation records are explained by GFLY
  `0x4A4D`/`0x089C` (verified locally) and are independent of the
  `0x15/0x02`/gimbal path; the batch-of-16 interpretation remains unverified.
- **GFLY shim limitations:** reading `/blackbox/gls_flyctrl/` requires root on
  the rooted unit; M7 auto-disables after ~300 s, but holding one `fg_pm`
  reference (`power/control=on`) kept ICC/GFLY continuous for 330 s at
  199.9998 Hz with no tick gap >6 ms (and the older restart loop kept 579 s).
  A clean exclusive real-300 s-timer crossing with `power/control=on` held
  (a real crossing with one extra ref was observed on 21 December), visual UI
  assessment and rootless acquisition remain open. Rootless acquisition is
  still unsolved: the stock MI04 generic `0x00/0x2A` file server is blocked by
  the plaintext allowlist + production LOGH encryption, uses untested normal
  DUSS mode, and exports snapshots rather than a tail (see rootless survey
  above). Quaternion coordinate convention was consistent with body-to-world
  gravity (mean error 0.053°); physical axis/sign calibration was verified on
  2026-12-23 (positive yaw right, pitch up, roll right ear down in body-frame
  recentering; no inversion needed). Stationary drift was ~0.5°/min yaw on the
  tilted bench unit and raw host arrival bursts reached ~47 ms. Per-unit sign
  checks are still advisable on other headsets, and motion-to-photon latency
  against an external reference remains unmeasured.
- The rooted diagnostic USB composition (`uvc,adb`) exposes no vendor bulk
  interface 4, which may explain why a PC-side bulk capture cannot be compared
  on this bench as configured; a stock/PC composition or a route switch needs
  to be tested.
- Whether the MCU would emit `0x15/0x02` under an aircraft/FC-linked session
  is unverified and not relevant to PC VR pose; the 300 s M7 disable closes the
  ICC peer channel on the bench.
- No DUSS/AP-side roll, raw gyroscope or full quaternion message was found in the inspected AP binary paths; the GFLY blackbox log provides gyroscope, accelerometer and a unit orientation quaternion (above).
- Loading an observation module into stock `dji_sys`/`dji_glasses` still requires
  service-domain code execution; the experimental `dji_upgrade`/`/tmp` harness
  verifies `0x15/0x08` framing but does not load into those protected services.
  Inline hooking in `dji_upgrade` is blocked (`EACCES`).

## Tools and tests

- [`tools/headtrack/`](../../tools/headtrack/README.md): offline DUSS codec,
  GFLY decoder and live tailer, probe module, ICC open/close probe and host
  tests.
- `python3 -m unittest discover -s tools/headtrack -p 'test_*.py'` — 12 tests.
- `sh tools/headtrack/mod_headtrack_probe/test_host.sh` — parser/decoder test.
- `tools/headtrack/gfly_shim.c` — root TCP pose-shim prototype validated at ~200 Hz over `adb forward`; the host VR bridge and self-contained G2 helper now live in the public MIT repo [`odji-vr-shim`](https://github.com/LAP87/odji-vr-shim) ([finding](../mods-and-ui/odji-vr-shim.md)).
