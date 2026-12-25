#!/usr/bin/env bash
# odji_analog_start.sh — One-command launcher for N3 internal Sparrow2 SDR + ODJI Analog UI
#
# Brings up the volatile Sparrow2 AP hook (5470.5-5969.5 MHz Band 4 expansion,
# TX/RX), deploys s2_sdr_daemon + ODJI UI mods (menu-inject, display-hook,
# analog-menu, sdr-view) to /data/local/tmp/odji/ (zero /vendor writes), and
# starts the live SDR <-> UI bridge daemon.
#
# Usage:
#   ./sdr/odji_analog_start.sh                  # Full bringup + deploy + start daemon
#   ./sdr/odji_analog_start.sh --skip-bringup   # Deploy + start daemon (Sparrow2 already live)
#   ./sdr/odji_analog_start.sh --status         # Show live Sparrow2 + daemon + UI status
#   ./sdr/odji_analog_start.sh --stop           # Stop daemon and restore stock DIGITAL 2ca3:1020
#
# Optional env:
#   ADB="adb -t <id>"   Select specific ADB transport
#   SKIP_SCAN=1         Do not run initial 47-channel scan on start
#   ODJI_ROUTE=host16   host16 | host8 | ap8 | raw
#   ODJI_ANT=auto       auto | ant2 | ant3 | rx0 | rx1 | mimo/div/combine |
#                       mimo01..13 | div01..13 | combine01..13 | 0xNN
#   ODJI_TARGET=n3      n3 | g3 (auto-detected from ro.product.device if unset)
#   ODJI_STAGE_DIR=...  On-device staging dir for helpers (default /data/local/tmp;
#                       e.g. /data/local/odji on N3 1300 / G3 enforcing builds)
#   ODJI_DIR=...        On-device ODJI IPC/mods dir (default $ODJI_STAGE_DIR/odji)
#   ODJI_MODEM_VARIANT  Override Sparrow2 modem variant passed to s2_ap_bringup.py
#   ODJI_PRODUCT=...    Override E3T product passed to s2_ap_bringup.py
#   ODJI_USB_ASYNC=1    Opt-in depth-N bulk-IN async for the daemon (default 0)
#   ODJI_USB_ASYNC_CHUNK  Async chunk bytes (1024..65536, default 8192)
#   ODJI_USB_ASYNC_DEPTH  Async URBs in flight (1..32, default 8)
#
# Additional flags: --stage-dir <dir> --dir <dir> --variant <name> --product <name>

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
ADB="${ADB:-adb}"
MODE="start"
SKIP_BRINGUP=0
STAGE_DIR="${ODJI_STAGE_DIR:-/data/local/tmp}"
ODJI_DIR="${ODJI_DIR:-}"
MODEM_VARIANT="${ODJI_MODEM_VARIANT:-}"
PRODUCT="${ODJI_PRODUCT:-}"

need_arg() {
    if [ $# -lt 2 ] || [ -z "$2" ]; then
        echo "Option $1 requires a value" >&2
        exit 2
    fi
}

while [ $# -gt 0 ]; do
    case "$1" in
        --skip-bringup) SKIP_BRINGUP=1; shift ;;
        --status)       MODE="status"; shift ;;
        --stop)         MODE="stop"; shift ;;
        --stage-dir)    need_arg "$1" "${2:-}"; STAGE_DIR="$2"; shift 2 ;;
        --dir)          need_arg "$1" "${2:-}"; ODJI_DIR="$2"; shift 2 ;;
        --variant)      need_arg "$1" "${2:-}"; MODEM_VARIANT="$2"; shift 2 ;;
        --product)      need_arg "$1" "${2:-}"; PRODUCT="$2"; shift 2 ;;
        -h|--help)
            sed -n '2,24p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 1
            ;;
    esac
done

validate_device_dir() {
    local d="$1" label="$2"
    case "$d" in
        *..*)
            echo "Invalid $label (must not contain '..'): $d" >&2
            exit 2
            ;;
    esac
    if ! printf '%s' "$d" | grep -Eq '^/[A-Za-z0-9_./-]+$'; then
        echo "Invalid $label (expected clean absolute path): $d" >&2
        exit 2
    fi
}

validate_uint_range() {
    local v="$1" lo="$2" hi="$3" name="$4" t
    case "$v" in
        ''|*[!0-9]*)
            echo "Invalid $name (expected integer $lo..$hi): $v" >&2
            exit 2
            ;;
    esac
    # Strip leading zeros before the length guard so "0002048" is treated the
    # same as the daemon's decimal parser and cannot overflow bash arithmetic.
    t="$v"
    while [ "${#t}" -gt 1 ] && [ "${t#0}" != "$t" ]; do t="${t#0}"; done
    if [ "${#t}" -gt 5 ]; then
        echo "Invalid $name (expected integer $lo..$hi): $v" >&2
        exit 2
    fi
    local n=$((10#$t))
    if [ "$n" -lt "$lo" ] || [ "$n" -gt "$hi" ]; then
        echo "Invalid $name (expected integer $lo..$hi): $v" >&2
        exit 2
    fi
}

STAGE_DIR="${STAGE_DIR%/}"
[ -z "$STAGE_DIR" ] && STAGE_DIR="/"
validate_device_dir "$STAGE_DIR" "stage-dir"

if [ -z "$ODJI_DIR" ]; then
    if [ "$STAGE_DIR" = "/" ]; then
        ODJI_DIR="/odji"
    else
        ODJI_DIR="$STAGE_DIR/odji"
    fi
else
    ODJI_DIR="${ODJI_DIR%/}"
    [ -z "$ODJI_DIR" ] && ODJI_DIR="/"
fi
validate_device_dir "$ODJI_DIR" "odji-dir"

adb_sh() {
    $ADB shell "$@"
}

# Push via adb push, falling back to u:r:su:s0 base64 -d streaming when
# adbd lacks SELinux write permission on the destination (e.g. /data/local/odji).
adb_push_file() {
    local local_path="$1" remote_path="$2" remote_dir
    if $ADB push "$local_path" "$remote_path" >/dev/null 2>&1; then
        return 0
    fi
    remote_dir="$(dirname "$remote_path")"
    base64 "$local_path" | $ADB shell "mkdir -p '$remote_dir' && base64 -d > '$remote_path'"
}

if [ "$MODE" = "status" ]; then
    echo "=== Sparrow2 USB3 & AP Hook ==="
    adb_sh 'for d in /sys/bus/usb/devices/*/idVendor; do
        dir="$(dirname "$d")"
        v="$(cat "$d" 2>/dev/null || true)"
        p="$(cat "$dir/idProduct" 2>/dev/null || true)"
        s="$(cat "$dir/speed" 2>/dev/null || true)"
        case "$v:$p" in
            2ca3:*|18d1:d00d) echo "$(basename "$dir"): $v:$p speed=${s}M" ;;
        esac
    done'
    echo "=== s2_sdr_daemon ==="
    adb_sh "ps -A 2>/dev/null | grep '[s]2_sdr_daemon' || echo 'daemon not running'"
    echo "=== $ODJI_DIR/analog.status ==="
    adb_sh "cat $ODJI_DIR/analog.status 2>/dev/null || echo '(missing)'"
    echo "=== Deployed ODJI mods ==="
    adb_sh "ls -la $ODJI_DIR/mods 2>/dev/null || echo '(missing)'"
    exit 0
fi

if [ "$MODE" = "stop" ]; then
    echo "[1/3] Stopping s2_sdr_daemon and removing UI flags..."
    adb_sh "pkill -x s2_sdr_daemon 2>/dev/null || killall s2_sdr_daemon 2>/dev/null || true; rm -f $ODJI_DIR/analog-on $ODJI_DIR/sdr-canvas.bin"
    echo "[2/3] Resetting Sparrow2 to stock firmware (2ca3:1020)..."
    adb_sh '
        setprop dji.sdrs_agent_service 0
        echo 0 > /sys/class/gpio/gpio0/value 2>/dev/null || true
        sleep 0.3
        echo 1 > /sys/class/gpio/gpio0/value 2>/dev/null || true
        sleep 1
        setprop dji.sdrs_agent_service 1
        for i in 1 2 3 4 5 6 7 8; do
            for d in /sys/bus/usb/devices/*/idVendor; do
                dir="$(dirname "$d")"
                v="$(cat "$d" 2>/dev/null || true)"
                p="$(cat "$dir/idProduct" 2>/dev/null || true)"
                if [ "$v:$p" = "2ca3:1020" ]; then
                    echo "USB: $(basename "$dir") $v:$p speed=$(cat "$dir/speed" 2>/dev/null)M"
                    exit 0
                fi
            done
            sleep 1
        done
        echo "USB: still waiting for 2ca3:1020"
    '
    echo "[3/3] Done. N3 restored to stock Sparrow2 (zero persistent changes)."
    exit 0
fi

# --- MODE: start ---
# Validate daemon async env before builds, bring-up or adb deployment: invalid
# values must not trigger side effects.
USB_ASYNC_ARGS=()
case "${ODJI_USB_ASYNC:-0}" in
    0|"")
        if [ -n "${ODJI_USB_ASYNC_CHUNK:-}" ] || [ -n "${ODJI_USB_ASYNC_DEPTH:-}" ]; then
            echo "ODJI_USB_ASYNC_CHUNK/ODJI_USB_ASYNC_DEPTH require ODJI_USB_ASYNC=1" >&2
            exit 2
        fi
        ;;
    1)
        USB_ASYNC_ARGS+=(--usb-async)
        if [ -n "${ODJI_USB_ASYNC_CHUNK:-}" ]; then
            validate_uint_range "$ODJI_USB_ASYNC_CHUNK" 1024 65536 "ODJI_USB_ASYNC_CHUNK"
            USB_ASYNC_ARGS+=(--usb-async-chunk "$ODJI_USB_ASYNC_CHUNK")
        fi
        if [ -n "${ODJI_USB_ASYNC_DEPTH:-}" ]; then
            validate_uint_range "$ODJI_USB_ASYNC_DEPTH" 1 32 "ODJI_USB_ASYNC_DEPTH"
            USB_ASYNC_ARGS+=(--usb-async-depth "$ODJI_USB_ASYNC_DEPTH")
        fi
        ;;
    *)
        echo "Invalid ODJI_USB_ASYNC (expected 0 or 1): $ODJI_USB_ASYNC" >&2
        exit 2
        ;;
esac

echo "[1/5] Checking local builds..."
if [ ! -f "$SCRIPT_DIR/s2_ap_hook.bin" ] || [ ! -f "$SCRIPT_DIR/s2_ap_hook_g3.bin" ] || [ ! -f "$SCRIPT_DIR/s2_sdr_daemon" ]; then
    sh "$SCRIPT_DIR/build.sh"
fi
if [ ! -f "$REPO_ROOT/mods/build/mod_sdr_view.so" ]; then
    (cd "$REPO_ROOT/mods/mods/sdr-view" && ./build.sh)
fi

if [ "$SKIP_BRINGUP" -eq 0 ]; then
    echo "[2/5] Bringing up volatile Sparrow2 AP hook + Band 4 (5470.5-5969.5 MHz)..."
    bringup_env=(env "ODJI_STAGE_DIR=$STAGE_DIR")
    [ -n "$MODEM_VARIANT" ] && bringup_env+=("ODJI_MODEM_VARIANT=$MODEM_VARIANT")
    [ -n "$PRODUCT" ] && bringup_env+=("ODJI_PRODUCT=$PRODUCT")
    "${bringup_env[@]}" python3 "$SCRIPT_DIR/s2_ap_bringup.py"
else
    echo "[2/5] Skipping Sparrow2 bringup (--skip-bringup); verifying hook..."
    adb_sh "$STAGE_DIR/s2_usb3_ctl ping"
fi

echo "[3/5] Deploying s2_usb3_ctl + s2_sdr_daemon..."
adb_push_file "$SCRIPT_DIR/s2_usb3_ctl" "$STAGE_DIR/s2_usb3_ctl"
adb_push_file "$SCRIPT_DIR/s2_sdr_daemon" "$STAGE_DIR/s2_sdr_daemon"
adb_sh "chmod +x $STAGE_DIR/s2_usb3_ctl $STAGE_DIR/s2_sdr_daemon && mkdir -p $ODJI_DIR/mods $ODJI_DIR/themes"

echo "[4/5] Deploying ODJI UI mods to $ODJI_DIR/ (zero /vendor writes)..."
for f in libodji_loader.so; do
    if [ -f "$REPO_ROOT/mods/build/$f" ]; then
        adb_push_file "$REPO_ROOT/mods/build/$f" "$ODJI_DIR/$f"
    fi
done
for mod in mod_display_hook.so mod_menu_inject.so mod_analog_menu.so mod_sdr_view.so \
           mod_sounds.so mod_background.so mod_input_guard.so mod_clip_poll.so; do
    if [ -f "$REPO_ROOT/mods/build/$mod" ]; then
        adb_push_file "$REPO_ROOT/mods/build/$mod" "$ODJI_DIR/mods/$mod"
    else
        echo "  note: $mod not built yet (skipping)"
    fi
done
if [ -d "$REPO_ROOT/mods/mods/analog-menu/themes" ]; then
    for t in "$REPO_ROOT/mods/mods/analog-menu/themes/"*.theme; do
        [ -f "$t" ] && adb_push_file "$t" "$ODJI_DIR/themes/$(basename "$t")"
    done
fi
# Enable native "ODJI" sidebar entry in mod_menu_inject.so
adb_sh "touch $ODJI_DIR/menu-inject-on"

echo "[5/5] Starting s2_sdr_daemon..."
TARGET="${ODJI_TARGET:-}"
if [ -z "$TARGET" ]; then
    if adb_sh 'getprop ro.product.device 2>/dev/null' | grep -qi 'zv902'; then
        TARGET=g3
    else
        TARGET=n3
    fi
fi
ROUTE="${ODJI_ROUTE:-host16}"
ANT="${ODJI_ANT:-auto}"
echo "       target=$TARGET route=$ROUTE antenna=$ANT dir=$ODJI_DIR usb_async=${ODJI_USB_ASYNC:-0}"
adb_sh 'pkill -x s2_sdr_daemon 2>/dev/null || killall s2_sdr_daemon 2>/dev/null || true; sleep 0.2'
adb_sh "nohup $STAGE_DIR/s2_sdr_daemon --daemon --route $ROUTE --ant $ANT --target $TARGET --dir $ODJI_DIR ${USB_ASYNC_ARGS[*]:-} >$ODJI_DIR/sdr-daemon.log 2>&1 </dev/null &"
adb_sh "sleep 1; cat $ODJI_DIR/sdr-daemon.log"

if [ "${SKIP_SCAN:-0}" -eq 0 ]; then
    echo "Triggering initial 47-channel 5.8 GHz hardware scan..."
    adb_sh "echo 'search common' >> $ODJI_DIR/analog.cmd"
    sleep 8
    adb_sh "grep -E '^(scan_mask|temp_c|die|air_)' $ODJI_DIR/analog.status || true"
fi

UI_PRELOAD="$ODJI_DIR/libodji_loader.so"
for mod in mod_display_hook.so mod_sounds.so mod_background.so mod_input_guard.so mod_clip_poll.so; do
    [ -f "$REPO_ROOT/mods/build/$mod" ] && \
        UI_PRELOAD="$UI_PRELOAD:$ODJI_DIR/mods/$mod"
done

cat <<EOF

=== ODJI Internal Sparrow2 SDR Ready ===
Active IPC files on goggles ($ODJI_DIR/):
  menu.cmd        Write "analog" (from ODJI sidebar) or "close"
  analog.cmd      Append "set-mode analog band R ch 1 freq 5658", "set-mode digital",
                  "search common", "search all", "capture"
  analog.status   Live telemetry + 88-bit hardware scan_mask
  scan-results.txt Full channel RMS/dBm table
  sdr-canvas.bin  Live 640x360 ARGB FFT + waterfall + FM discriminator canvas

To load the UI mods inside dji_glasses (requires dji_services context, see
findings/mods-and-ui/display-compositor-and-ui.md; on N3 1300 / G3 pass
--stage-dir /data/local/odji --dir /data/local/odji because su/adbd cannot
reach /data/local/tmp, and keep ODJI_STATE_DIR aligned with the mod state):
  ODJI_STATE_DIR=$ODJI_DIR ODJI_MODS_DIR=$ODJI_DIR/mods \\
  LD_PRELOAD=$UI_PRELOAD \\
    setsid /system/bin/dji_glasses -g -f >$ODJI_DIR/ui.log 2>&1 &

Controls once UI is loaded:
  - Click "ODJI" in stock left sidebar (or hold BACK >1.2 s) -> opens Analog menu
  - Inside Analog menu: switch DIGITAL <-> ANALOG (<100 ms), BAND/CH, SEARCH, CAPTURE
  - Close menu while in ANALOG mode -> mod_sdr_view.so renders live RF spectrum/waterfall
  - Restore stock firmware anytime: ./sdr/odji_analog_start.sh --stop
EOF
