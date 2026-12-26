#!/system/bin/sh
# odji_boot.sh - N3 1300 standalone-mod boot launcher (u:r:dji_services:s0).
#
# Started by /vendor/odji_boot.rc through /vendor/odji_boot_hook.so after the
# stock /cache/upgrade_test saved-command trigger loaded that rc. Re-arms the
# same stock trigger for the next boot, starts the PWM mute loop, waits for the
# stock UI, stops it, and execs dji_glasses with /vendor/libodji_loader.so.
#
# Kill switches:
#   /data/local/odji/boot_off   stop re-arming; stock UI runs
#   /data/local/odji/DISABLED   loader kill switch; stock UI runs
#
# Overrides for host tests: ODJI_BOOT_TEST_ROOT and ODJI_BOOT_NO_EXEC.
set -u

R="${ODJI_BOOT_TEST_ROOT:-}"
STATE="${R}/data/local/odji"
LOG="${ODJI_BOOT_TEST_LOG:-$STATE/boot.log}"
CACHE="${R}/cache/upgrade_test"
TAG="$CACHE/upgrade_info"
BLOCK="$CACHE/UP_INFO_BLK_UP_TEST_SAVED_CMD"
PAYLOAD='/system/bin/setprop ctl.loadrc /vendor/odji_boot.rc; /system/bin/setprop odji.mods.boot 1; : upgrade_test'
TAG_KEY='client_saved_cmd_size'
BOOT_OFF="$STATE/boot_off"
DISABLED="$STATE/DISABLED"
LOADER="${ODJI_LOADER:-/vendor/libodji_loader.so}"
MODS="${ODJI_MODS_DIR:-/vendor}"
UI_BIN="${ODJI_UI_BIN:-/system/bin/dji_glasses}"
UI_ARGS="${ODJI_UI_ARGS:--g -f}"

mkdir -p "$STATE" 2>/dev/null || true
say() {
    printf '%s %s\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ 2>/dev/null || echo now)" "$*" >>"$LOG" 2>/dev/null || true
}
size() {
    n=$(wc -c < "$1" 2>/dev/null || echo 0)
    echo "${n:-0}"
}

# ---- /cache/upgrade_test saved-command trigger (stock upgrade_test load_cmd) ----
trigger_foreign() {
    if [ -f "$BLOCK" ] && [ -r "$BLOCK" ] && [ "$(cat "$BLOCK" 2>/dev/null || true)" = "$PAYLOAD" ]; then
        return 1
    fi
    # Without a non-empty saved-command block there is no pending command.
    # Other tag lines in upgrade_info are preserved by the merge below.
    if [ ! -e "$BLOCK" ] || [ "$(size "$BLOCK")" = 0 ]; then
        return 1
    fi
    return 0
}

tag_merge() {
    # $1 = output temp path; append our tag pair; drop only our old tag/value pair.
    out=$1
    : > "$out" || return 1
    if [ -f "$TAG" ]; then
        skip=0
        while IFS= read -r line || [ -n "$line" ]; do
            if [ "$skip" = 1 ]; then
                skip=0
                continue
            fi
            case "$line" in
                "upgrade_tag:$TAG_KEY") skip=1 ;;
                *) printf '%s\n' "$line" >> "$out" || return 1 ;;
            esac
        done < "$TAG"
    fi
    printf 'upgrade_tag:%s\nvalue:0x%x\n' "$TAG_KEY" "${#PAYLOAD}" >> "$out"
}

trigger_value() {
    [ -r "$TAG" ] || return 1
    want="upgrade_tag:$TAG_KEY"
    nxt=0
    while IFS= read -r tl || [ -n "$tl" ]; do
        if [ "$nxt" = 1 ]; then
            nxt=0
            case "$tl" in
                value:*) printf '%s\n' "${tl#value:}"; return 0 ;;
            esac
        fi
        [ "$tl" = "$want" ] && nxt=1
    done < "$TAG"
    return 1
}

hexval() {
    hv_in=$1
    case "$hv_in" in 0x*|0X*) hv_in=${hv_in#0x}; hv_in=${hv_in#0X} ;; esac
    [ -n "$hv_in" ] || return 1
    hv_acc=0
    while [ -n "$hv_in" ]; do
        hv_ch=${hv_in%"${hv_in#?}"}; hv_in=${hv_in#?}
        case "$hv_ch" in
            [0-9]) hv_d=$hv_ch ;;
            a|A) hv_d=10 ;; b|B) hv_d=11 ;; c|C) hv_d=12 ;; d|D) hv_d=13 ;;
            e|E) hv_d=14 ;; f|F) hv_d=15 ;;
            *) return 1 ;;
        esac
        hv_acc=$((hv_acc * 16 + hv_d))
    done
    echo "$hv_acc"
}

trigger_present() {
    [ -f "$BLOCK" ] && [ -r "$BLOCK" ] && [ -r "$TAG" ] || return 1
    [ "$(size "$BLOCK")" = "${#PAYLOAD}" ] || return 1
    [ "$(cat "$BLOCK" 2>/dev/null || true)" = "$PAYLOAD" ] || return 1
    tv=$(trigger_value) || return 1
    hv=$(hexval "$tv") || return 1
    [ "$hv" = "${#PAYLOAD}" ]
}

trigger_remove() {
    if trigger_foreign; then
        say "a foreign saved command is pending in $CACHE; left alone"
        return 0
    fi
    if [ -f "$TAG" ]; then
        tmpt="$TAG.tmp.$$"
        : > "$tmpt" 2>/dev/null || return 1
        skip=0
        while IFS= read -r line || [ -n "$line" ]; do
            if [ "$skip" = 1 ]; then
                skip=0
                continue
            fi
            case "$line" in
                "upgrade_tag:$TAG_KEY") skip=1 ;;
                *) printf '%s\n' "$line" >> "$tmpt" || return 1 ;;
            esac
        done < "$TAG"
        chmod 600 "$tmpt" 2>/dev/null || true
        mv -f "$tmpt" "$TAG" 2>/dev/null || { rm -f "$tmpt"; return 1; }
    fi
    rm -f "$BLOCK" 2>/dev/null || true
    sync 2>/dev/null || true
}

trigger_plant() {
    TRIGGER_ERR=""
    case "$PAYLOAD" in *'
'*) TRIGGER_ERR="payload has a newline"; return 1 ;; esac
    ( umask 077; mkdir -p "$CACHE" ) 2>/dev/null || { TRIGGER_ERR="cannot create $CACHE"; return 1; }
    if trigger_foreign; then
        TRIGGER_ERR="foreign saved command pending in $CACHE; not overwriting"
        return 1
    fi
    tmpb="$BLOCK.tmp.$$"; tmpt="$TAG.tmp.$$"
    ( umask 077; printf '%s' "$PAYLOAD" > "$tmpb" ) 2>/dev/null || { rm -f "$tmpb"; TRIGGER_ERR="cannot write $BLOCK"; return 1; }
    sync 2>/dev/null || true
    mv -f "$tmpb" "$BLOCK" 2>/dev/null || { rm -f "$tmpb"; TRIGGER_ERR="cannot install $BLOCK"; return 1; }
    tag_merge "$tmpt" 2>/dev/null || { rm -f "$tmpt"; TRIGGER_ERR="cannot write $TAG"; return 1; }
    chmod 600 "$tmpt" 2>/dev/null || true
    sync 2>/dev/null || true
    mv -f "$tmpt" "$TAG" 2>/dev/null || { rm -f "$tmpt"; TRIGGER_ERR="cannot install $TAG"; return 1; }
    sync 2>/dev/null || true
    if ! trigger_present; then
        TRIGGER_ERR="trigger readback mismatch"
        trigger_remove
        return 1
    fi
    return 0
}

# ---- CLI modes (for the host installer through a dji_services shell) ------
case "${1:-boot}" in
    arm)
        if [ -f "$BOOT_OFF" ]; then
            echo "arm refused: $BOOT_OFF present"
            exit 1
        fi
        if trigger_plant; then
            echo "armed payload=${#PAYLOAD}B"
            exit 0
        fi
        echo "arm failed: $TRIGGER_ERR" >&2
        exit 1
        ;;
    disarm)
        trigger_remove
        echo "disarmed"
        exit 0
        ;;
    trigger-status)
        if trigger_present; then
            echo "trigger=ours"
        elif trigger_foreign; then
            echo "trigger=foreign"
        else
            echo "trigger=absent"
        fi
        exit 0
        ;;
    boot) ;;
    *)
        echo "usage: odji_boot.sh [boot|arm|disarm|trigger-status]" >&2
        exit 2
        ;;
esac

# ---- boot carrier ---------------------------------------------------------
boot_id=$(cat "${R}/proc/sys/kernel/random/boot_id" 2>/dev/null || echo unknown)
ctx=$(cat /proc/self/attr/current 2>/dev/null || echo unknown)
say "odji_boot start boot_id=$boot_id ctx=$ctx"

if [ -f "$BOOT_OFF" ]; then
    say "boot_off present; stock UI, trigger not re-armed"
    exit 0
fi
if [ -f "$DISABLED" ]; then
    say "DISABLED present; stock UI, trigger not re-armed"
    exit 0
fi

if trigger_plant; then
    say "trigger re-armed payload=${#PAYLOAD}B"
else
    say "trigger re-arm failed: $TRIGGER_ERR"
fi

# Non-normal boot (charger): trigger is armed for the next normal boot, leave UI stock.
BOOTMODE_FILE="${R}/sys/devices/platform/soc/soc:bootmode/bootmode"
if [ -r "$BOOTMODE_FILE" ]; then
    bm=$(tr -d '\r\n' < "$BOOTMODE_FILE" 2>/dev/null || true)
    if [ -n "$bm" ] && [ "$bm" != "0" ]; then
        say "bootmode=$bm not normal; leaving stock UI"
        exit 0
    fi
fi

if [ -n "${ODJI_BOOT_NO_EXEC:-}" ]; then
    say "ODJI_BOOT_NO_EXEC set; stopping before UI/mute"
    exit 0
fi

# Keep the N3 muted from the start of the trigger (dji_services can write sysfs).
if [ -e /sys/class/pwm/pwmchip0/unexport ]; then
    [ -e /sys/class/pwm/pwmchip0/pwm1 ] && echo 1 > /sys/class/pwm/pwmchip0/unexport 2>/dev/null || true
    if [ -f /data/local/n3_mute_loop.sh ]; then
        chmod 755 /data/local/n3_mute_loop.sh 2>/dev/null || true
        setsid /system/bin/sh -c 'echo $$ > /data/local/n3_mute_loop.pid; exec /system/bin/sh /data/local/n3_mute_loop.sh' >/dev/null 2>&1 </dev/null &
        sleep 0.2
        say "mute loop started pid=$(cat /data/local/n3_mute_loop.pid 2>/dev/null || echo '?')"
    fi
fi

# Wait for the stock UI to come up (up to 60 s), then replace it from dji_services.
wait_i=0; stock_pid=""
while [ "$wait_i" -lt 60 ]; do
    stock_pid=$(pidof dji_glasses 2>/dev/null || true)
    [ -n "$stock_pid" ] && break
    sleep 1
    wait_i=$((wait_i + 1))
done
say "stock UI wait: pid=${stock_pid:-none} waited=${wait_i}s"

setprop dji.glasses_service 0 2>/dev/null || true
killall -9 dji_glasses 2>/dev/null || true
sleep 1

if [ -f "$LOADER" ]; then
    say "exec modded UI LD_PRELOAD=$LOADER state=$STATE mods=$MODS"
    exec env LD_PRELOAD="$LOADER" ODJI_STATE_DIR="$STATE" ODJI_MODS_DIR="$MODS" "$UI_BIN" $UI_ARGS
fi
say "loader missing ($LOADER); requesting stock UI"
setprop dji.glasses_service 1 2>/dev/null || true
exit 0
