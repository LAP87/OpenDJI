# Goggles 2 (ZV900) head-tracking DUSS messages and M7 lifecycle

[Protocols and USB index](README.md) · [Discovery log](../FINDINGS_LOG.md) ·
[Tools](../../tools/headtrack/README.md)

## Scope and status

| Field | Value |
|---|---|
| Device | DJI Goggles 2 (ZV900), `ro.product.device=e3t_zv900` |
| Firmware | `ro.dji.build.version=10.00.81.84`, incremental `19109` (Android 9 userdebug/test-keys) |
| Date | 2026-12-15 to 2026-12-18 |
| Method | **STATIC** disassembly of AP binaries (`dji_sys`, `libapp_util.so`, `libduml_hal.so`, `libduml_osal.so`) and kernel module (`icc_chnl.ko`); **LIVE** root ADB on the bench G2, `/blackbox/system/system.log`, `/proc/driver/icc`, and controlled DUSS framing through an experimental `dji_upgrade`-domain harness; **HOST** parser and codec tests |
| Evidence status | **STATIC** message/layout and lifecycle analysis; **HOST** tests pass; **LIVE** exact `0x15/0x08` frames delivered to `imu:2` and ACKed; **LIVE** M7 300 s disable and ICC state transitions observed; **LIVE** `0x15/0x02` stream capture still pending |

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
  millisecond bursts. None produced a `0x15/0x02` handler log (`glass imu`
  count stayed 0 after the synthetic validation).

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

### External report (partially matched locally)

An external G2 head-tracking experiment reported a USB IMU orientation stream
that stopped at about 300 s together with `Set M7 Reboot` and
`disable M7 success` log lines. The 300 s M7 disable is now reproduced locally
(above); the USB orientation stream itself is not reproduced on this bench
tree.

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

## Limitations and open checks

- **LIVE capture pending:** exact `0x15/0x08` condition frames were injected and
  delivered/ACKed, but no native `0x15/0x02` sample has been observed, including
  after the full condition value/attribute/source/order matrix above while M7
  was enabled and ICC open. The synthetic `0x15/0x02` test confirms the
  `system_service` receive handler works, so the missing piece is on the M7
  trigger side. The payload scale, sample rate, mode behavior and burst cadence
  remain unverified.
- The 50 Hz value is the `dji_sys` scheduler tick; actual MCU emission rate may
  be higher and batched.
- Whether the MCU needs an additional FC/aircraft-link/UI state or a different
  trigger before emitting `0x15/0x02` is unverified; the 300 s M7 disable closes
  the ICC peer channel on the bench.
- No AP-side roll, raw gyroscope or full quaternion stream was found.
- Loading an observation module into stock `dji_sys`/`dji_glasses` still requires
  service-domain code execution; the experimental `dji_upgrade`/`/tmp` harness
  verifies `0x15/0x08` framing but does not load into those protected services.

## Tools and tests

- [`tools/headtrack/`](../../tools/headtrack/README.md): offline DUSS codec,
  probe module, ICC open/close probe and host tests.
- `python3 -m unittest discover -s tools/headtrack -p 'test_*.py'` — 10 tests.
- `sh tools/headtrack/mod_headtrack_probe/test_host.sh` — parser/decoder test.
