#!/system/bin/sh
# keep_awake.sh — hold the typec otg_state so the dji_sys idle path never
# suspends USB/ADB.
#
# Mechanism (dji_sys decomp, both zv300/N3 and zv902/G3 fw 1400):
#   mb topic "gui_user_status", payload 1 byte
#     0 -> ac103_gui_info_callback -> ac103_usb0_into_suspend(1)
#     1 -> suspend(0) + rtc/BT re-enable
#   ac103_usb0_into_suspend -> sys_ac103_usb_control ->
#     system("echo %d > /sys/class/typec_usb_%d/typec_usb/otg_state")
#
# This watcher never publishes to the bus and never needs the idle counter:
# it captures the working otg_state at start (3 = ADB composition live) and
# restores it within POLL seconds whenever dji_sys flips it. USB may blip on
# a real suspend event, but ADB re-attaches immediately.
#
# Install (on device, survives adb shell exit):
#   adb push tools/keep_awake.sh /data/local/tmp/
#   adb shell "nohup sh /data/local/tmp/keep_awake.sh >/data/local/tmp/keep_awake.log 2>&1 &"
# Stop:
#   adb shell "kill $(cat /data/local/tmp/keep_awake.pid)"
#
# Platform variants ac202/ac203/ac205/hg212 register the same gui_user_status
# subscription, so the same node/name is expected across goggle generations.
#
# SECOND mechanism — auto power-OFF (observed live 2026-12-09: beep at night,
# then full shutdown): dji_sys charger/RTC state machine ->
# ac103_enable_shutdown_lock + ac103_shutdown thread. BOTH check
# duss_access_file("/data/sysmode/ac103_disable_shutdown") and return early
# when it exists (string also present in G3 fw 1400 dji_sys). Touching that
# file kills the auto power-off without touching manual power-off (the two
# call sites are the only ones). /data persists across reboots.
NODE=/sys/class/typec_usb_0/typec_usb/otg_state
PIDFILE=/data/local/tmp/keep_awake.pid
MARKERS="/data/sysmode/ac103_disable_shutdown /data/sysmode/disable_shutdown /data/sysmode/disable_suspend"

[ -f "$NODE" ] || { echo "keep_awake: $NODE missing" >&2; exit 1; }
BASE=$(cat "$NODE" 2>/dev/null)
case "$BASE" in ''|*[!0-9]*) echo "keep_awake: bad base state" >&2; exit 1;; esac

mkdir -p /data/sysmode 2>/dev/null
# N3/G3 use ac103_disable_shutdown; ZV900 G2 dji_sys checks disable_suspend
# (its aging_test_configure.sh also touches disable_shutdown).
for MARKER in $MARKERS; do
    if [ -f "$MARKER" ]; then
        echo "keep_awake: marker already present ($MARKER)"
    elif touch "$MARKER" 2>/dev/null; then
        echo "keep_awake: marker armed ($MARKER)"
    else
        echo "keep_awake: WARNING could not arm $MARKER (root?); USB hold only" >&2
    fi
done

echo $$ > "$PIDFILE"
echo "keep_awake: holding otg_state=$BASE (pid $$)"

POLL=2
while true; do
    CUR=$(cat "$NODE" 2>/dev/null)
    if [ "$CUR" != "$BASE" ]; then
        echo "$BASE" > "$NODE" 2>/dev/null
        echo "$(date '+%H:%M:%S') otg_state $CUR -> $BASE"
    fi
    sleep $POLL
done
