#!/usr/bin/env bash
# odji-mobile.sh — OpenDJI client for a portable Linux host (Orange Pi 5).
#
# The whole OpenDJI runtime already lives ON the goggles (s2_sdr_daemon,
# s2_usb3_ctl, mods): the host is only a keyboard/screen. Any Linux box with
# adb therefore gets the same control as the PC — including bringup, mod
# booting and root — with nothing compiled for the host itself.
#
# Setup on the Pi (Armbian/Debian, RK3588S):
#   sudo apt install adb git python3
#   # udev: allow non-root USB access to the goggles' 2ca3 devices
#   sudo tee /etc/udev/rules.d/51-opendji.rules <<'EOF'
#   SUBSYSTEM=="usb", ATTRS{idVendor}=="2ca3", MODE="0666"
#   EOF
#   sudo udevadm control --reload && sudo udevadm trigger
#   git clone https://github.com/LAP87/OpenDJI.git && cd OpenDJI
#
# The same flow also runs under Termux on an Android phone (pkg install
# android-tools git bash python3; skip the udev step, Termux grants USB to
# the adb client itself).
#
# Usage:
#   tools/odji-mobile.sh init        # preflight: device, product, uid
#   tools/odji-mobile.sh start       # full bringup + daemon + UI mods
#   tools/odji-mobile.sh resume      # daemon only (Sparrow2 already up)
#   tools/odji-mobile.sh status      # link/signal/hsync + daemon + otg_state
#   tools/odji-mobile.sh keepawake   # deploy + start the idle/shotdown watcher
#   tools/odji-mobile.sh log         # tail the daemon log
#   tools/odji-mobile.sh stop        # stop daemon, restore stock composition
#
# Environment (same as the PC scripts):
#   ODJI_TARGET=n3|g3   ODJI_ANT=auto|ant2|ant3   ODJI_ROUTE=host16|host8|ap8|raw
#   ADB="adb" (override, e.g. "adb -s <serial>" or "adb connect <ip>:5555")
set -u
ADB="${ADB:-adb}"
cd "$(dirname "$0")/.." || exit 1

preflight() {
    $ADB start-server >/dev/null 2>&1
    if ! $ADB get-state >/dev/null 2>&1; then
        echo "no device — check the OTG cable and accept any USB prompt"; exit 1
    fi
    $ADB shell 'echo product=$(getprop ro.product.device) sdk=$(getprop ro.build.version.sdk)'
    $ADB shell 'su 0 id 2>/dev/null || id' 2>/dev/null | tr -d '\r'
}

case "${1:-help}" in
init)
    preflight
    echo "preflight ok — try: $0 start"
    ;;
start)
    preflight
    ODJI_TARGET="${ODJI_TARGET:-}" ODJI_ANT="${ODJI_ANT:-ant3}" \
        bash sdr/odji_analog_start.sh
    ;;
resume)
    preflight
    ODJI_TARGET="${ODJI_TARGET:-}" ODJI_ANT="${ODJI_ANT:-ant3}" \
        bash sdr/odji_analog_start.sh --skip-bringup
    ;;
status)
    preflight
    bash sdr/odji_analog_start.sh --status 2>/dev/null | tail -20
    $ADB shell 'cat /sys/class/typec_usb_0/typec_usb/otg_state 2>/dev/null \
        && ls /data/sysmode/ac103_disable_shutdown 2>/dev/null' 2>/dev/null | tr -d '\r'
    ;;
keepawake)
    preflight
    $ADB push tools/keep_awake.sh /data/local/tmp/ >/dev/null
    $ADB shell 'nohup sh /data/local/tmp/keep_awake.sh \
        >/data/local/tmp/keep_awake.log 2>&1 &'
    sleep 1
    $ADB shell 'cat /data/local/tmp/keep_awake.pid' 2>/dev/null | tr -d '\r' \
        && echo "watcher running"
    ;;
log)
    $ADB shell 'tail -30 /data/local/tmp/odji/analog.log 2>/dev/null' | tr -d '\r'
    ;;
stop)
    preflight
    bash sdr/odji_analog_start.sh --stop
    ;;
*)
    sed -n '2,30p' "$0"
    ;;
esac
