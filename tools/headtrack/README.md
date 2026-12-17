# Goggles 2 (ZV900) head-tracking offline harness

Static/offline notes and test scaffolding from the G2 head-tracking investigation
(live unit build `10.00.81.84`, `ro.product.device=e3t_zv900`).  Nothing here
needs a device; the ICC probe is the only device-side helper.

## Findings encoded here

All layouts below come from disassembling the pulled ZV900 AP binaries
(`dji_sys`, `libapp_util.so`, `libduml_hal.so`) and the live kernel ICC module:

- MCU -> `system_service/system` (`0x1c01`, pack-id `0x3c`):
  DUSS `0x15/0x02` -> `dji_sys:sys_event_cb_gls_imu_status`.
  Payload: `<int16 yaw, int16 pitch, uint8 mode>`.  Only mode `1`/`2` is
  accepted; other modes are logged and dropped.
- `dji_sys:sys_imu_ctrl_sched_task` forwards accepted samples as DUSS
  `0x04/0x0A` (`uav_gimbal_set_control_gimbal_angle`) to `gimbal:0`
  (`0x0400`), 12-byte payload with `pitch` at bytes `[4:6]`.
- App -> `imu:2` (`0x1902`): DUSS `0x15/0x08`, 2-byte payload
  `{condition_type, value}`; `condition_type=2` is head-track on/off
  (`HeadTrackManager::sendHeadTrackConditionToM7`).
- G3-only paths are absent on G2: no `0x15/0x51` head-track-angle
  subscription in `libapp_util.so`, no `0x15/0x31`/`0x15/0x32` quaternion
  stream, and no `media_service` route `192 -> imu:2`.

## M7 / head-track enable lifecycle (static, `libapp_util.so`)

- `duss_osal_timer_create` timeouts are microseconds (verified in
  `libduml_osal.so`: `sec = t / 1_000_000`,
  `nsec = (t % 1_000_000) * 1000`).  Therefore:
  - `sys_imu_ctrl_init` timer `20000` = **20 ms / 50 Hz** scheduler tick.
  - `SysmodeManager::fgRpmCreateTimer` timeout `120000000` = **120 s**.
- `fgRpmCreateTimer` is called from `setSysmodeScene` when leaving scene 1
  (`gs_Liveview` / SDR) if a timer is not already armed.  `fgRpmTimerEntry`
  logs `switch out of SDR mode, to disable M7`, checks `fg_rpm_on_count_get`;
  when count is 1 it calls `SysmodeManager::fcFGRpmRequestReboot` (DUSS send to
  `0x1902`), then `fg_rpm_off_sync_suspend` and logs
  `disable M7 success`.
- `FlyCtrlManager::fcSetFgRpmActiveStateWrap(false)` uses the same helpers:
  if `fcFGRpmGetCount() == 1` it calls `fcFGRpmSetRebootDevice`
  (`Set M7 Reboot`, DUSS to `0x1902`); otherwise `fcFGRpmClose` calls
  `fg_rpm_off_sync_suspend` and logs `disable M7 success`.
- No 300 s timer was found among the 27 `duss_osal_timer_create` callers in
  G2 `libapp_util.so`; the only long M7 timer there is the 120 s one above.
  A 300 s stream stop reported by another G2 experimenter is therefore likely
  from another component (e.g. M7/Pigeon/USB side), not this AP timer.
- G2 head-track enable path for remote-support drones:
  `setHeadTrackStatusWrap(true)` -> `fcSetHeadTrackingEnableWrap(true)` ->
  `fcHeadTrackingEnableTask` sends FC config `fl_head_follow_enable_0`; FC ack
  -> `fcPushHeadTrackAck` -> `updateHeadTrackStatus` ->
  `sendHeadTrackConditionToM7(2, value)` (`0x15/0x08` to `imu:2`).  On link
  up/down `onUavLinkChanged` sends condition types 1 (motor) and 3 (UAV
  support).  Boot log on the bench with no UAV link shows types 1 and 3 with
  value 0.

## Offline tests (stdlib only)

`g2_headtrack.py` is a dependency-free DUSS event codec and forwarding model
for synthetic fixtures, unit tests and replay parsing:

```sh
python3 -m unittest discover -s tools/headtrack -p 'test_*.py' -v
python3 tools/headtrack/g2_headtrack.py encode-imu --yaw -123 --pitch 456 --mode 2
python3 tools/headtrack/g2_headtrack.py encode-condition --on
python3 tools/headtrack/g2_headtrack.py decode <event-hex>
python3 tools/headtrack/g2_headtrack.py forward <event-hex>
```

## Head-track DUSS probe mod (offline-built)

`mod_headtrack_probe/` is an `odji-mod` that hooks `libduml_frwk.so`'s
`duss_event_handle_one` and `duss_event_send` to record DUSS `0x15/0x02`
(yaw/pitch/mode) and `0x15/0x08` (condition writes). Every `0x15/0x02` sample
is written as a packed 13-byte record (`uint64 monotonic_ns, int16 yaw,
int16 pitch, uint8 mode`) to `/data/local/tmp/odji/headtrack-0x150002.bin`;
summary/hook lines go to `headtrack-probe.log`.

```sh
sh tools/headtrack/mod_headtrack_probe/test_host.sh   # parser/decoder test
sh tools/headtrack/mod_headtrack_probe/build.sh       # aarch64/bionic .so
```

Optional flag files `/data/local/tmp/odji/headtrack-enable` and
`headtrack-enable-force` make it call `HeadTrackManager::updateHeadTrackStatus`
(with optional condition types 3/1) to test enabling head-track on the bench.
See `mod_headtrack_probe/README.md`.

## Device-side ICC probe (optional, rooted unit only)

`icc_probe.c` opens/closes one MCU ICC channel pair via `libduml_hal.so` and
sends/receives no application data.  Build with the Android NDK:

```sh
aarch64-linux-android28-clang -O2 -o icc_probe tools/headtrack/icc_probe.c -ldl
adb push icc_probe /data/local/tmp/ && adb shell chmod 755 /data/local/tmp/icc_probe
adb shell /data/local/tmp/icc_probe 0
```

Observed on the bench G2: channel 1 is exclusively held by `dji_sys`, channel
2 by `dji_blackbox` (`-8004`), while channel 0 was free and opened cleanly.

## ICC channel 0 caveat (2026-12-17)

Opening/closing the free MCU ICC channel pair `ap0-mcu0-0.0`/`mcu0-ap0-0.0`
from `su` is clean (see `icc_probe.c`).  However, a read-only RX probe that
also called `duss_hal_icc_reset(handle, 5)` / `duss_hal_icc_receive()` on
channel 0 left the probe process stuck in uninterruptible sleep in the kernel
`icc_irq_send` path and removed the binary afterwards; the unit's ADB link
subsequently dropped.  Do not repeat channel-0 RX/reset ioctls until the MCU
side channel protocol/peer is understood; use only open/close probes or a
controlled reboot/recovery path.

## Open checks for the next bench session

- Verify the payload scale/rate of `0x15/0x02` when head tracking is active
  (yaw/pitch only; no roll/quaternion seen in this message).
- Check whether the MCU emits head-track data on free ICC channel 0 when
  prompted with `0x15/0x08`, or whether channel 1/`dji_sys` must be hooked.
- Hook/tee `0x15/0x02` inside `dji_sys` (or a service-context helper) to
  forward yaw/pitch to a PC over ADB/TCP without firmware changes.
