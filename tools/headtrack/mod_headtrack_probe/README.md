# mod_headtrack_probe

Standalone `odji-mod` (LD_PRELOAD/mod-loader ABI) for the G2 head-track DUSS
messages. Built offline; no device needed.

## Build and host test

```sh
./test_host.sh          # gcc parser/decoder test
./build.sh              # aarch64/bionic mod_headtrack_probe.so (NDK)
```

Set `ANDROID_NDK_CLANG=/path/to/aarch64-linux-android28-clang` or
`ANDROID_NDK=/path/to/ndk` if the NDK is not in `ANDROID_HOME`, `ANDROID_NDK_HOME`
or `ANDROID_NDK_ROOT` and the compiler is not on `PATH`.

Protocol details and static findings are in
[`findings/protocol/g2-headtracking.md`](../../../findings/protocol/g2-headtracking.md).

## What it hooks

`libduml_frwk.so` exports `duss_event_handle_one` (RX dispatch) and
`duss_event_send` (TX). The mod installs forwarding inline hooks with
`hookkit.h` and logs:

- `0x15/0x02` (`sys_event_cb_gls_imu_status`): `<int16 yaw, int16 pitch,
  uint8 mode>`. Every sample is appended to
  `/data/local/tmp/odji/headtrack-0x150002.bin` as a packed 13-byte record:
  `<uint64 monotonic_ns, int16 yaw, int16 pitch, uint8 mode>`.
  First 16 and every 100th sample go to
  `/data/local/tmp/odji/headtrack-probe.log`.
- `0x15/0x08` (head-track condition): first 16/every 100th logged as
  `type=<condition_type> value=<value>`.

## Loading

Load into the process that owns the relevant DUSS host:

- `dji_sys` (`host 0x1c01`): receives `0x15/0x02` from the MCU via ICC
  channel 1.
- `dji_glasses` (`host 0x1c00`): sends `0x15/0x08` condition writes.

Use the existing loader (`libodji_loader.so`) and `ODJI_MODS_DIR` with the
module `.so` placed in a directory the loader can map. On the G2 bench the
service-domain placement/label rules still apply: a `su:s0` relaunch of
`dji_sys` is not a substitute for the stock service domain.

## Optional arm flags

Without flag files the mod is passive (read-only observation). If these files
exist under `/data/local/tmp/odji/`:

- `headtrack-enable`: after hooks attach, resolve
  `HeadTrackManager::getInstance` and `updateHeadTrackStatus` in
  `/system/lib64/libapp_util.so` and call `updateHeadTrackStatus(true)`
  (sends `0x15/0x08` type 2=1 to `imu:2`).
- `headtrack-enable-force`: additionally send condition types 3=1 and 1=1
  before type 2=1 (emulates UAV-link/motor-up support on the bench).

These optional calls are experimental; remove the flag files and kill the
probe to stop them.

## Live verification notes

- On the bench G2, exact `0x15/0x08` frames (`msg_id 0x00150008`, attr `0x40`,
  destination `imu:2`, payload `{type,value}`) delivered from the
  `dji_upgrade` domain with the source host patched to `0x1c00` were ACKed by
  the MCU (`cmdSet 0x15` in `dji_glasses` logs) while ICC was open. The raw
  fallback here uses the module's hooked `duss_event_send` trampoline and logs
  its return; a client without a command descriptor for `0x15/0x08` can reject
  it with `-1007` (the bench harness bypassed that check with an internal pack
  helper).
- `duss_shell msg_send` is a text wrapper (`msg_id 0x89`), not a raw DUSS MB
  sender; do not use it as a `0x15/0x08` frame source.
- No native `0x15/0x02` stream was observed after injecting the condition
  sequence while M7 was enabled.
