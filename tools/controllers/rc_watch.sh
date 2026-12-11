#!/bin/sh
# rc_watch.sh — bevakar Goggles 3:s disk-loggar efter RC-/Motion-händelser.
#
# Bakgrund (findings/protocol/g3-mb-route-map.md): DJI-tjänsterna körs
# LSM-dolda från adb-kontexten, men skriver levande loggar till
# /blackbox/system/ som är läsbara. gfsk_agent pollar peer-RC varje sekund
# ("gfsk_link_mgr_query_peer_rc_info") och "pigeon"-tillståndet rapporteras
# till wlm varje sekund — när en RC-N3/Motion 3 slås på/paras syns det här.
#
# Kör på enheten:  sh /data/local/tmp/rc_watch.sh [sekunder]
# Kör från värden: adb shell 'sh /data/local/tmp/rc_watch.sh 600'
SECS=${1:-600}
LOG=/blackbox/system/system.log
UPG=/blackbox/system/upgrade.log

tail -n 0 -f "$LOG" 2>/dev/null | toybox grep --line-buffered -iE \
  'pigeon|peer_rc|pair|controller.*(connect|bind|link)|gfsk.*(state|link)|rc_link|remote.?controller' \
  > /data/local/tmp/rc_events.log &
WATCH=$!

tail -n 0 -f "$UPG" 2>/dev/null | toybox grep --line-buffered -iE \
  'register to|upgrade.*start|ota|file_trans' >> /data/local/tmp/rc_events.log &

sleep "$SECS"
kill $WATCH 2>/dev/null
echo "== fångat i /data/local/tmp/rc_events.log:"
toybox cat /data/local/tmp/rc_events.log 2>/dev/null | toybox head -40
