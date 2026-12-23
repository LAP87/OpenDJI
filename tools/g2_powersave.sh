#!/usr/bin/env bash
# g2_powersave.sh — G2 (ZV900/e3t_zv900) battery-saving mode for live bench work.
# Refuses to run on N3/G3 or any device whose ro.product.device is not e3t_zv900.
#
# Usage:
#   tools/g2_powersave.sh --on       darken/blank the display, stop optional
#                                    media/perf services, disable idle Wi-Fi/BT,
#                                    and keep a watcher re-applying screen off
#   tools/g2_powersave.sh --off      restore screen/services/radios
#   tools/g2_powersave.sh --status   show current G2 powersave state
#   tools/g2_powersave.sh --probe    read-only: list display controls/services
set -euo pipefail

MODE="status"
while [ $# -gt 0 ]; do
    case "$1" in
        --on) MODE="apply"; shift ;;
        --off) MODE="restore"; shift ;;
        --status) MODE="status"; shift ;;
        --probe) MODE="status"; shift ;;
        -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
done

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
DEV_HELPER="$SCRIPT_DIR/g2_powersave_device.sh"
[ -f "$DEV_HELPER" ] || { echo "missing $DEV_HELPER" >&2; exit 2; }

# Select the G2 host transport explicitly; never fall back to adb -s serial
# because N3 shares the same ADB serial string.
TID=""
if [ -n "${G2_TRANSPORT_ID:-}" ]; then
    TID="$G2_TRANSPORT_ID"
else
    mapfile -t DEV_LINES < <(adb devices -l 2>/dev/null | grep 'transport_id:' || true)
    G2_TIDS=()
    for line in "${DEV_LINES[@]}"; do
        case "$line" in *product:e3t_zv300*) continue ;; esac
        tid="$(printf '%s\n' "$line" | sed -n 's/.*transport_id:\([0-9][0-9]*\).*/\1/p')"
        [ -n "$tid" ] || continue
        dev="$(adb -t "$tid" shell getprop ro.product.device 2>/dev/null | tr -d '\r\n')"
        if [ "$dev" = "e3t_zv900" ]; then
            G2_TIDS+=("$tid")
        fi
    done
    if [ "${#G2_TIDS[@]}" -ne 1 ]; then
        echo "REFUSE: expected exactly one G2 (ro.product.device=e3t_zv900) ADB transport, found ${#G2_TIDS[@]}" >&2
        echo "Attached devices:" >&2
        adb devices -l >&2 || true
        exit 2
    fi
    TID="${G2_TIDS[0]}"
fi
[ -n "$TID" ] || { echo "REFUSE: no G2 transport_id" >&2; exit 2; }

ADB=(adb -t "$TID")
DEV="$("${ADB[@]}" shell getprop ro.product.device 2>/dev/null | tr -d '\r\n')"
if [ "$DEV" != "e3t_zv900" ]; then
    echo "REFUSE: transport $TID reports ro.product.device='$DEV', expected e3t_zv900" >&2
    exit 2
fi

"${ADB[@]}" push "$DEV_HELPER" /data/local/g2_powersave_dev.sh >/dev/null
"${ADB[@]}" shell chmod 755 /data/local/g2_powersave_dev.sh >/dev/null

echo "G2 transport_id=$TID mode=$MODE"
"${ADB[@]}" shell sh /data/local/g2_powersave_dev.sh "$MODE"
