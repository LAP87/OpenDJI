# Goggles 2 full-frame cadence test

This test on the receive-only G2 bench separates two CPU costs. The daemon
resamples decoded fields to a 640×360 canvas. The VIDEO0 worker converts that
canvas to 1920×1080 NV12 with a 2048-byte stride. The daemon's bit-exact
vertical filter is on by default (`ODJI_G2_FAST_BLIT=1`; set `0` for the
scalar baseline) because keeping active-display cadence at 60 fps needs it.
The VIDEO0 wide scaler stays behind the `g2-video0-wide` flag. The repair
thresholds, queue bound, panel timing and strip path stay unchanged. The test
targets NTSC on `e3t_zv900`, build 19109, with a working volatile receiver at
5658 MHz.

## Prepare on Linux

Run the following from the repository root. Put the Android NDK r27c
LLVM bin directory on PATH for the mod build. The SDR build uses the usual
Clang, LLD and Arm embedded toolchain. Build both daemons ahead of the session.

```bash
python3 tools/pigeon/g2_placement_chart.py g2-placement.png
python3 -B -m unittest discover -s tools/pigeon -p 'test_*.py'
make -C mods test-host
make -C mods CC=aarch64-linux-android28-clang \
  build/libodji_loader.so build/mod_display_hook.so build/mod_g2_video0.so
sh sdr/test_g2_blit.sh
ODJI_G2_FAST_BLIT=1 bash sdr/build.sh   # default; also the production build
cp sdr/pigeon_sdr_daemon sdr/pigeon_sdr_daemon.fast
ODJI_G2_FAST_BLIT=0 bash sdr/build.sh
cp sdr/pigeon_sdr_daemon sdr/pigeon_sdr_daemon.base
```

The blit comparison needs QEMU AArch64. To exercise the wide NV12 code on
a workstation, build the test for AArch64 too. The aligned TLS variable is
for the static Bionic test executable.

```bash
tmp=$(mktemp -d)
echo '_Thread_local _Alignas(64) int tls_anchor;' > "$tmp/tls.c"
aarch64-linux-android28-clang -O2 -Wall -Wextra -Werror -static -fno-emulated-tls \
  mods/mods/g2-video0/test_g2_video0.c "$tmp/tls.c" -o "$tmp/video0"
qemu-aarch64-static "$tmp/video0"
```

## Frame the target and run the comparison

Print the chart in landscape or display it full screen. Fill the camera view
with the pattern, focus on the center cross and hold both camera and target
still. Avoid reflections and moving overlays. A synthetic source must actually
feed the pattern into the video input. Merely opening the PNG on the host
cannot change the received scene. A low `disp_valid_min` means the setup
cannot establish row placement. Check framing, brightness and focus before
interpreting the result.

Start from the [prepared analog bench](g2-analog.md) with the same gain
profile throughout. Use only a verified G2 transport. Keep audio muted,
leave calibration read-only and preserve the stock panel settings. No
flash, system, vendor or RF transmit changes are part of this test.
Run each block in the same Bash session. Set `TID` from `adb devices -l`.

```bash
test "$(adb -t "${TID:?set TID}" shell getprop ro.product.device | tr -d '\r\n')" = e3t_zv900 || exit 1
flag=/data/local/tmp/odji/g2-video0-wide
adb -t "$TID" shell rm -f "$flag"
bash sdr/g2_analog_start.sh --transport "$TID" --skip-bringup --freq 5658 \
  --phase-i8 --pq sharp --deemph off --despiker off --strips 0 --route video0 \
  --halves 600 --tx-budget 8
suite=(python3 sdr/g2_live_suite.py --transport "$TID" --freq 5658 --pq sharp --goodhold off)
"${suite[@]}" --gaprepair off gate --restart-daemon --sec 20 --json off.json
```

The repair-off run is diagnostic. Compare `gap_dev_2ms`, `gap_dev_1p5ms`,
`gap_room_*` and `line_avg` with the repair-on captures. A strict failure
returns 1 and preserves the JSON. Run the comparisons individually even
when a candidate falls short. Keep the mod loaded while the suite restarts
the daemon. The file flag is sampled every 200 ms.

```bash
measure_g2() {
  "${suite[@]}" --gaprepair on gate --strict --restart-daemon --sec "${2:-20}" --json "$1.json"
}
measure_g2 base
adb -t "$TID" shell touch "$flag"
measure_g2 wide
cp sdr/pigeon_sdr_daemon.fast sdr/pigeon_sdr_daemon
measure_g2 both
adb -t "$TID" shell rm -f "$flag"
measure_g2 fast
cp sdr/pigeon_sdr_daemon.base sdr/pigeon_sdr_daemon
measure_g2 repeat
adb -t "$TID" shell cat /data/local/tmp/odji/g2-video0.log > video0.log
python3 sdr/g2_live_suite.py check-gate both.json
```

| Capture | Daemon `fast_blit` | VIDEO0 `wide` |
|---|---|---|
| base, repeat | 0 | 0 |
| wide | 0 | 1 |
| both | 1 | 1 |
| fast | 1 | 0 |

Check these flags in the JSON before comparing. Match the panel period
(`vper`) and compare `ring_ms_max`, `gap_ambiguous`, `skip`, `snap_us` and
`scale_window_us`. The latter two are window mean/maximum pairs in the
raw VIDEO0 log. Save that log before relaunching the mod. Repeat a promising
configuration for 180 seconds with the same settings, then repeat without
the monitor to measure observer load. To return to baseline remove the
wide flag and select the base daemon as above. End the bench session with
`bash sdr/g2_analog_start.sh --transport "$TID" --restore` per the bench guide.

## What a strict pass covers

- The monitor needs 32 priming frames, at least 6 of 15 detailed blocks
  throughout the judged frames, and zero anomalies, displacements, corrupt
  frames, resets, field ID rewinds or gaps of 100 ms or more.
- Both the observed canvas rate and the count over the requested duration
  must reach 59.5 fields/s. Publisher throughput uses the device's monotonic
  status timestamps. The ending sample must advance after the monitor exits.
  A daemon epoch change or missing measurements fail the check.
- Repair must be enabled with zero suspension and no lack of phase room.
  `gap_unavailable` counts fields ending with repair disabled, suspended or
  without room. It and `gap_len_held`, `gap_stat[8]` (unverified) and
  `gap_stat[9]` (fuse) must stay unchanged.
- VIDEO0 must log successful full-frame pushes at ≥59.5/s in the same epoch.
  The check uses the interval between the first and last eligible log lines,
  requires advancing pop callbacks, a stable scaler setting and no failed
  pushes or half-black skips in the intervening log windows. Each complete
  window must account for its pushes in the scaler sample count (at most
  300). The source field counter must advance by the pushes plus recorded
  skips. Preserve all log lines. Missing windows can hide errors because
  the mod resets these counts at every log. Samples must cover at least
  half the run and come within 5.5 seconds of each status endpoint. At 300
  pushes per line, use at least 20 seconds for comparisons.

The placement monitor learns its reference during priming. Compare the
first frame to the source too. A fixed offset present from startup can
pass the relative check. The gate evaluates averages and sampled queue
activity. It cannot certify
every panel latch, one-row accuracy, moving-scene quality or optical latency.
For glass-to-glass latency use synchronized optical measurements at top,
center and bottom, at least 30 transitions each, preferably 1000 fps.
Report p50, p95, p99, maximum and counts at or above 25 ms. The software
`age_us` ends at queue submission.
