# Goggles 2 (ZV900) head-tracking tools

Offline codec, probe module and ICC open/close probe for the G2 head-tracking
DUSS investigation. Technical findings, message layouts and limitations are in
[`findings/protocol/g2-headtracking.md`](../../findings/protocol/g2-headtracking.md).

Nothing here needs a device for the codec or host tests; the ICC probe and the
probe module are device-side helpers.

## Offline codec and tests (stdlib only)

`g2_headtrack.py` is a dependency-free DUSS event codec and forwarding model
for synthetic fixtures, unit tests and replay parsing:

```sh
python3 -m unittest discover -s tools/headtrack -p 'test_*.py' -v
python3 tools/headtrack/g2_headtrack.py encode-imu --yaw -123 --pitch 456 --mode 2
python3 tools/headtrack/g2_headtrack.py encode-condition --on
python3 tools/headtrack/g2_headtrack.py decode <event-hex>
python3 tools/headtrack/g2_headtrack.py forward <event-hex>
```

Supported messages:

- `0x15/0x02` (`encode-imu`, `forward`): `<int16 yaw, int16 pitch, uint8 mode>`.
- `0x15/0x08` (`encode-condition`): `{condition_type, value}`.
- `0x04/0x0A` (`forward`): 12-byte gimbal-control payload generated from
  `0x15/0x02`.

## GFLY (`gls_flyctrl`) IMU decoder and live tailer

`gfly.py` decodes the G2 M7 blackbox files under
`/blackbox/gls_flyctrl/GFLY*.DAT`. The file format, `0x4A4D`/`0x089C` fields
and quaternion layout are documented in
[`findings/protocol/g2-headtracking.md`](../../findings/protocol/g2-headtracking.md#gfly-gls_flyctrl-orientation-source-and-userspace-shim-path).

```sh
python3 -m unittest discover -s tools/headtrack -p 'test_*.py' -v
python3 tools/headtrack/gfly.py summary GFLY029.DAT
python3 tools/headtrack/gfly.py last GFLY029.DAT -n 5
python3 tools/headtrack/gfly.py text GFLY029.DAT -n 20
```

`gfly_live.c` is a small device-side tailer that validates frames, decodes
`0x4A4D` records and prints the orientation quaternion/Euler angles while the
file grows. Build with the Android NDK and run as root (the file is root-only):

```sh
aarch64-linux-android28-clang -O2 -o gfly_live tools/headtrack/gfly_live.c -lm
adb push gfly_live /data/local/tmp/odji-ht/ && adb shell chmod 755 /data/local/tmp/odji-ht/gfly_live
adb shell /data/local/tmp/odji-ht/gfly_live /blackbox/gls_flyctrl/GFLY030.DAT 10
```

This was used to prove the root userspace shim path: 1,508 live `0x4A4D`
records were streamed to the host over root ADB in 7.505 s (~200.79 Hz) with
unit quaternions while the `0x15/0x02` `glass imu` log remained absent.

`gfly_shim.c` is a root userspace TCP shim prototype. It follows
`/blackbox/gls_flyctrl/latest`, tails the current `GFLY*.DAT` file, decodes
`0x4A4D` records and serves newline-delimited `Q ...` pose lines on
`127.0.0.1:<port>` (use `adb forward tcp:<port> tcp:<port>` on the host):

```sh
aarch64-linux-android28-clang -O2 -o gfly_shim tools/headtrack/gfly_shim.c -lm
adb push gfly_shim /data/local/tmp/odji-ht/ && adb shell chmod 755 /data/local/tmp/odji-ht/gfly_shim
adb shell '/data/local/tmp/odji-ht/gfly_shim 39531 30' &
adb forward tcp:39531 tcp:39531
# host reads lines such as: Q <tick> <seconds> g <gx> <gy> <gz> a <ax> <ay> <az> q <w> <x> <y> <z> e <roll> <pitch> <yaw> t <temp>
```

A live run through `adb forward` delivered 1,001 records in 4.997 s
(~200.1 Hz) with unit-norm quaternions. Root is required to read the log.
The host-side client prints decoded samples:

```sh
python3 tools/headtrack/gfly_client.py --port 39531 --seconds 5 --rate 5
```

To keep M7/ICC and the GFLY file alive beyond the ~300 s auto-disable on the
bench, `dji_glasses` was restarted every ~40 s (9 cycles, 15:51:58–16:00:06):
the same `GFLY031.DAT` stayed continuous for 579.48 s with 115,893 `0x4A4D`
records (199.996 Hz), no tick gap above 5.033 ms and unit quaternions. This
service restart is a research keepalive; UI/display impact was not visually
assessed.

## Head-track DUSS probe module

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
See [`mod_headtrack_probe/README.md`](mod_headtrack_probe/README.md).

## Device-side ICC probe (rooted unit only)

`icc_probe.c` opens/closes one MCU ICC channel pair via `libduml_hal.so` and
sends/receives no application data. Build with the Android NDK:

```sh
aarch64-linux-android28-clang -O2 -o icc_probe tools/headtrack/icc_probe.c -ldl
adb push icc_probe /data/local/tmp/ && adb shell chmod 755 /data/local/tmp/icc_probe
adb shell /data/local/tmp/icc_probe 0
```

On the bench G2, channel 1 is exclusively held by `dji_sys`, channel 2 by
`dji_blackbox` (`-8004`), while channel 0 was free and opened cleanly.

**Do not run channel-0 reset/receive ioctls.** See the ICC caveat in
[`findings/protocol/g2-headtracking.md`](../../findings/protocol/g2-headtracking.md#icc-and-service-domain-observations).
Use only open/close probes or a controlled recovery path.
