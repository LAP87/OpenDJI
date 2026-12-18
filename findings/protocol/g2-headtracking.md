# Goggles 2 (ZV900) head-tracking DUSS messages and M7 lifecycle

[Protocols and USB index](README.md) · [Discovery log](../FINDINGS_LOG.md) ·
[Tools](../../tools/headtrack/README.md)

## Scope and status

| Field | Value |
|---|---|
| Device | DJI Goggles 2 (ZV900), `ro.product.device=e3t_zv900` |
| Firmware | `ro.dji.build.version=10.00.81.84`, incremental `19109` (Android 9 userdebug/test-keys) |
| Date | 2026-12-15 to 2026-12-18 |
| Method | **STATIC** disassembly of AP binaries (`dji_sys`, `libapp_util.so`, `libduml_hal.so`, `libduml_osal.so`) and kernel module (`icc_chnl.ko`); **LIVE** read-only root ADB and `/blackbox/system/system.log`; **HOST** parser and codec tests |
| Evidence status | **STATIC** message/layout and lifecycle analysis; **HOST** tests pass; **LIVE** capture of `0x15/0x02` or `0x15/0x08` has not yet been obtained |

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
- **No timestamp:** the message carries no timestamp; arrival rate and burst
  cadence require a live capture.

### Head-track condition: app -> `imu:2`

- **Message:** DUSS `0x15/0x08` (`cmd_set 0x15`, `cmd_id 0x08`, `msg_id 0x00150008`).
- **Destination:** `imu:2` (`host 0x1902`), sent by
  `HeadTrackManager::sendHeadTrackConditionToM7` with attribute `0x40`.
- **Payload (`2 B`):** `{condition_type, value}`.
  - `condition_type` `1`: motor-up state.
  - `condition_type` `2`: head-track enable/disable.
  - `condition_type` `3`: UAV head-track support state.

### Paths absent on G2

- No G3 `0x15/0x51` head-track-angle subscription was found in G2
  `libapp_util.so`.
- No G3 `0x15/0x31`/`0x15/0x32` quaternion stream and no `media_service` route
  `192 -> imu:2` were found.
- `duss_hal_gyro_get_raw_data` in `libduml_hal.so` is a generic dispatcher; no
  inspected G2 AP process imports it.

## Head-track enable flow on G2

Static call chain in `libapp_util.so`:

1. `HeadTrackManager::setHeadTrackStatusWrap(true)` selects the remote-support
   branch for the G2 product type and calls
   `FlyCtrlManager::fcSetHeadTrackingEnableWrap(true)`.
2. That marks the request pending and wakes
   `FlyCtrlManager::fcHeadTrackingEnableTask`, which sends FC configuration
   `fl_head_follow_enable_0`.
3. The FC acknowledgement reaches `fcPushHeadTrackAck`, which calls
   `HeadTrackManager::updateHeadTrackStatus(value)`.
4. `updateHeadTrackStatus` calls
   `sendHeadTrackConditionToM7(2, value)`, producing DUSS `0x15/0x08` type
   `2=1` or `2=0` to `imu:2`.

`HeadTrackManager::onUavLinkChanged` sends condition types `1` (motor) and `3`
(UAV support). On the bench with no UAV link, boot logs showed condition `1`
with value `0` and condition `3` with value `0`.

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
- No **300 s** timer was found among the 27 `duss_osal_timer_create` call sites
  in G2 `libapp_util.so`; the only long M7 timer there is the 120 s timer above.

### External report (not locally reproduced)

An external G2 head-tracking experiment reported a USB IMU orientation stream
that stopped at about 300 s together with `Set M7 Reboot` and
`disable M7 success` log lines. This was **EXTERNAL** and is not reproduced on
the bench unit in this tree. The AP timer analysis above makes the AP `fgRpm`
timer a 120 s mechanism, so the reported 300 s stop likely involves another
component (for example the M7/Pigeon/USB path) or a different test condition.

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

## Limitations and open checks

- **LIVE capture pending:** no `0x15/0x02` or `0x15/0x08` traffic has been
  captured on the unit yet. The payload scale, sample rate, mode behavior and
  burst cadence are unverified.
- The 50 Hz value is the `dji_sys` scheduler tick; actual MCU emission rate may
  be higher and batched.
- Whether the MCU emits `0x15/0x02` without a UAV/FC link or after a direct
  `HeadTrackManager::updateHeadTrackStatus(true)` call is unverified.
- No AP-side roll, raw gyroscope or full quaternion stream was found.
- Loading an observation module into stock `dji_sys`/`dji_glasses` requires the
  service domain; a `su:s0` relaunch is not equivalent.

## Tools and tests

- [`tools/headtrack/`](../../tools/headtrack/README.md): offline DUSS codec,
  probe module, ICC open/close probe and host tests.
- `python3 -m unittest discover -s tools/headtrack -p 'test_*.py'` — 10 tests.
- `sh tools/headtrack/mod_headtrack_probe/test_host.sh` — parser/decoder test.
