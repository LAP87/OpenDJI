#!/system/bin/sh
# On-device G2 (ZV900) powersave helper. Pushed and invoked by tools/g2_powersave.sh.
# Keeps ADB/UI/radio services alive; darkens the panels (and blanks fb0 when
# writable), stops optional media/perf services, disables idle radios and runs
# a light watcher that re-applies the screen-off state if stock UI re-brightens.
set -u

STATE=/data/local/g2_powersave_state
PATHS_FILE=$STATE/paths
STOP_FILE=$STATE/stopped_services
PID_FILE=$STATE/watcher.pid
FB=/sys/class/graphics/fb0/blank
FB_ORIG=$STATE/fb0.blank.orig
SERVICES="dji_media_server dji_media_player dji_camera3 sys_perf_log"

log() { echo "g2_powersave: $*"; }

collect_paths() {
    : > "$PATHS_FILE"
    for p in /sys/class/backlight/*/brightness /sys/class/leds/lcd-backlight/brightness; do
        [ -e "$p" ] || continue
        echo "$p" >> "$PATHS_FILE"
    done
}

apply_screen_off() {
    i=0
    while IFS= read -r p; do
        [ -n "$p" ] || continue
        f="$STATE/orig.$i"
        if [ ! -f "$f" ]; then
            v=$(cat "$p" 2>/dev/null || echo 1453)
            [ -n "$v" ] || v=1453
            echo "$v" > "$f" 2>/dev/null || true
        fi
        echo 0 > "$p" 2>/dev/null || true
        if [ "$(cat "$p" 2>/dev/null)" = "0" ]; then
            log "screen $p -> 0 (saved $(cat "$f" 2>/dev/null))"
        else
            log "WARN cannot write $p (now $(cat "$p" 2>/dev/null))"
        fi
        i=$((i + 1))
    done < "$PATHS_FILE"
    if [ -e "$FB" ]; then
        if [ ! -f "$FB_ORIG" ]; then
            cat "$FB" > "$FB_ORIG" 2>/dev/null || true
        fi
        if echo 1 > "$FB" 2>/dev/null; then
            log "blank $FB -> 1"
        else
            log "WARN cannot write $FB"
        fi
    fi
    if command -v settings >/dev/null 2>&1; then
        if [ ! -f "$STATE/screen_brightness.orig" ]; then
            settings get system screen_brightness 2>/dev/null > "$STATE/screen_brightness.orig" || true
        fi
        settings put system screen_brightness 0 2>/dev/null || true
        if [ "$(settings get system screen_brightness 2>/dev/null | tr -d '\r')" = "0" ]; then
            log "settings screen_brightness -> 0"
        else
            log "WARN cannot set settings screen_brightness"
        fi
    fi
}

start_watcher() {
    pid=""
    [ -f "$PID_FILE" ] && pid=$(cat "$PID_FILE" 2>/dev/null || true)
    if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
        log "watcher already running pid=$pid"
        return 0
    fi
    if command -v setsid >/dev/null 2>&1; then
        setsid sh "$0" watch >>"$STATE/watch.log" 2>&1 </dev/null &
    elif command -v nohup >/dev/null 2>&1; then
        nohup sh "$0" watch >>"$STATE/watch.log" 2>&1 </dev/null &
    else
        sh "$0" watch >>"$STATE/watch.log" 2>&1 </dev/null &
    fi
    echo $! > "$PID_FILE"
    log "watcher started pid=$(cat "$PID_FILE")"
}

stop_watcher() {
    if [ -f "$PID_FILE" ]; then
        pid=$(cat "$PID_FILE" 2>/dev/null || true)
        if [ -n "$pid" ]; then
            kill "$pid" 2>/dev/null || true
            log "watcher stopped pid=$pid"
        fi
        rm -f "$PID_FILE"
    fi
}

apply_services() {
    : > "$STOP_FILE"
    i=0
    old_ifs=$IFS
    for svc in $SERVICES; do
        state=$(getprop "init.svc.$svc" 2>/dev/null || true)
        if [ "$state" = "running" ]; then
            echo "$svc" >> "$STOP_FILE"
            if [ "$svc" = "dji_media_server" ]; then
                setprop dji.media_server 0 2>/dev/null || true
            fi
            stop "$svc" 2>/dev/null || true
            log "stopped $svc"
        fi
    done
    IFS=$old_ifs

    wifi=$(settings get global wifi_on 2>/dev/null | tr -d '\r' || true)
    if [ "$wifi" = "1" ]; then
        echo 1 > "$STATE/wifi_was_on"
        svc wifi disable 2>/dev/null || true
        log "wifi disabled"
    fi
    bt=$(settings get global bluetooth_on 2>/dev/null | tr -d '\r' || true)
    if [ "$bt" = "1" ]; then
        echo 1 > "$STATE/bt_was_on"
        svc bluetooth disable 2>/dev/null || true
        log "bluetooth disabled"
    fi
}

restore_screen() {
    i=0
    while IFS= read -r p; do
        [ -n "$p" ] || continue
        f="$STATE/orig.$i"
        if [ -f "$f" ] && [ -w "$p" ]; then
            v=$(cat "$f" 2>/dev/null || echo 1453)
            echo "$v" > "$p" 2>/dev/null || true
            if [ "$(cat "$p" 2>/dev/null)" = "$v" ]; then
                log "screen $p -> $v"
            else
                log "WARN restore $p expected $v got $(cat "$p" 2>/dev/null)"
            fi
        fi
        i=$((i + 1))
    done < "$PATHS_FILE" 2>/dev/null || true
    if [ -e "$FB" ]; then
        v=$(cat "$FB_ORIG" 2>/dev/null || echo 0)
        [ -n "$v" ] || v=0
        echo "$v" > "$FB" 2>/dev/null && log "blank $FB -> $v"
    fi
    if command -v settings >/dev/null 2>&1 && [ -f "$STATE/screen_brightness.orig" ]; then
        v=$(cat "$STATE/screen_brightness.orig" 2>/dev/null | tr -d '\r')
        case "$v" in ''|*[!0-9]*) v=1453 ;; esac
        settings put system screen_brightness "$v" 2>/dev/null || true
        log "settings screen_brightness -> $(settings get system screen_brightness 2>/dev/null | tr -d '\r') (saved $v)"
        rm -f "$STATE/screen_brightness.orig"
    fi
}

restore_services() {
    if [ -f "$STOP_FILE" ]; then
        while IFS= read -r svc; do
            [ -n "$svc" ] || continue
            if [ "$svc" = "dji_media_server" ]; then
                setprop dji.media_server 1 2>/dev/null || true
            fi
            start "$svc" 2>/dev/null || true
            log "started $svc"
        done < "$STOP_FILE"
        rm -f "$STOP_FILE"
    fi
    if [ -f "$STATE/wifi_was_on" ]; then
        svc wifi enable 2>/dev/null || true
        rm -f "$STATE/wifi_was_on"
        log "wifi restored"
    fi
    if [ -f "$STATE/bt_was_on" ]; then
        svc bluetooth enable 2>/dev/null || true
        rm -f "$STATE/bt_was_on"
        log "bluetooth restored"
    fi
}

status() {
    log "state=$STATE"
    if [ -f "$PATHS_FILE" ]; then
        while IFS= read -r p; do
            [ -n "$p" ] || continue
            v=$(cat "$p" 2>/dev/null || echo '?')
            w='ro'
            [ -w "$p" ] && w='rw'
            log "screen $p=$v ($w)"
        done < "$PATHS_FILE"
    else
        log "no saved path list yet"
        for p in /sys/class/backlight/*/brightness /sys/class/leds/lcd-backlight/brightness; do
            [ -e "$p" ] || continue
            v=$(cat "$p" 2>/dev/null || echo '?')
            w='ro'; [ -w "$p" ] && w='rw'
            log "screen $p=$v ($w)"
        done
    fi
    if [ -e "$FB" ]; then
        log "blank $FB=$(cat "$FB" 2>/dev/null || echo '?')"
    else
        log "no $FB"
    fi
    if [ -f "$PID_FILE" ]; then
        pid=$(cat "$PID_FILE" 2>/dev/null || true)
        if [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; then
            log "watcher=alive pid=$pid"
        else
            log "watcher=stale pid=$pid"
        fi
    else
        log "watcher=off"
    fi
    for svc in $SERVICES; do
        log "service $svc=$(getprop init.svc.$svc 2>/dev/null || echo unknown)"
    done
    log "battery=$(ls /sys/class/power_supply 2>/dev/null | tr '\n' ' ')"
    for ps in /sys/class/power_supply/*; do
        [ -d "$ps" ] || continue
        name=${ps##*/}
        status=$(cat "$ps/status" 2>/dev/null || echo '?')
        cap=$(cat "$ps/capacity" 2>/dev/null || echo '?')
        log "power $name status=$status capacity=$cap"
    done
}

case "${1:-status}" in
apply)
    mkdir -p "$STATE"
    collect_paths
    apply_screen_off
    apply_services
    start_watcher
    status
    ;;
restore)
    stop_watcher
    restore_screen
    restore_services
    status
    ;;
watch)
    while :; do
        if [ -f "$PATHS_FILE" ]; then
            while IFS= read -r p; do
                [ -n "$p" ] || continue
                [ -e "$p" ] && echo 0 > "$p" 2>/dev/null
            done < "$PATHS_FILE"
        fi
        [ -e "$FB" ] && echo 1 > "$FB" 2>/dev/null
        sleep 1
    done
    ;;
status)
    status
    ;;
*)
    echo "usage: $0 apply|restore|status|watch" >&2
    exit 2
    ;;
esac
