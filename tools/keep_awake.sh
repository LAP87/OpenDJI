#!/system/bin/sh
# keep_awake.sh — hold the typec otg_state so the dji_sys idle path never
# suspends USB/ADB.
#
# Mechanism (dji_sys decomp, verified on zv300/N3 fw 0900, zv902/G3 fw 1400
# and zv902/G3 fw 1600/build 38460):
#   mb topic "gui_user_status", payload 1 byte
#     0 -> ac103_gui_info_callback -> ac103_usb0_into_suspend(1)
#     1 -> suspend(0) + rtc/BT re-enable
#   ac103_usb0_into_suspend -> sys_ac103_usb_control ->
#     system("echo %d > /sys/class/typec_usb_%d/typec_usb/otg_state")
#   G3 1600 strings/functions confirmed in dji_sys (Ghidra + strings):
#   ac103_gui_info_callback @0x19cc40, ac103_usb0_into_suspend @0x19dab0,
#   sys_ac103_usb_control (echo format string), gui_user_status, otg_state.
#   G3 1600 also carries wa140/wa141/wa233 otg_state_check threads using the
#   same typec_usb_%d/otg_state sysfs node (index 0).
#
# This watcher never publishes to the bus and never needs the idle counter:
# it captures the working otg_state at start (3 = ADB composition live) and
# restores it within POLL seconds whenever dji_sys flips it. USB may blip on
# a real suspend event, but ADB re-attaches immediately.
#
# Install (on device, survives adb shell exit):
#   N3 fw 0900: adb push tools/keep_awake.sh /data/local/tmp/
#     adb shell "nohup sh /data/local/tmp/keep_awake.sh >/data/local/tmp/keep_awake.log 2>&1 &"
#   G3 1400/1600: /data/local/tmp is shell_data_file, which the injected
#   su:s0 domain cannot read; stage under /data/local/odji (system_data_file):
#     adb -t <g3-transport> shell 'mkdir -p /data/local/odji'
#     base64 tools/keep_awake.sh | adb -t <g3-transport> shell \
#       'base64 -d > /data/local/odji/keep_awake.sh'
#     adb -t <g3-transport> shell \
#       "nohup sh /data/local/odji/keep_awake.sh >/data/local/odji/keep_awake.log 2>&1 &"
#   (PIDFILE is below /data/local/tmp/keep_awake.pid — adjust for G3 if the
#   su domain cannot write it; use /data/local/odji/keep_awake.pid there.)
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
# when it exists (confirmed in G3 fw 1400 and G3 fw 1600/build 38460 dji_sys;
# ac103_enable_shutdown_lock @0x198ddc, ac103_shutdown @0x19934c). Touching
# that file kills the auto power-off without touching manual power-off (the
# two call sites are the only ones). /data persists across reboots.
#
# NOTE for G3 1600: PIDFILE is still /data/local/tmp/keep_awake.pid in this
# script. On G3 stage the script under /data/local/odji and set
# ODJI_KEEP_AWAKE_PIDFILE (or edit PIDFILE) if su cannot access /data/local/tmp.
NODE=/sys/class/typec_usb_0/typec_usb/otg_state
PIDFILE=/data/local/tmp/keep_awake.pid
# Optional G3 override: ODJI_KEEP_AWAKE_PIDFILE=/data/local/odji/keep_awake.pid
PIDFILE="${ODJI_KEEP_AWAKE_PIDFILE:-$PIDFILE}"
MARKER=/data/sysmode/ac103_disable_shutdown

[ -f "$NODE" ] || { echo "keep_awake: $NODE missing" >&2; exit 1; }
BASE=$(cat "$NODE" 2>/dev/null)
case "$BASE" in ''|*[!0-9]*) echo "keep_awake: bad base state" >&2; exit 1;; esac

mkdir -p /data/sysmode 2>/dev/null
if [ -f "$MARKER" ]; then
    echo "keep_awake: shutdown already disabled ($MARKER exists)"
elif touch "$MARKER" 2>/dev/null; then
    echo "keep_awake: auto power-off disabled ($MARKER armed)"
else
    echo "keep_awake: WARNING could not arm $MARKER (root?); USB hold only" >&2
fi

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
