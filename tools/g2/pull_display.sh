#!/bin/sh
# g2_pull_display.sh — pull the Goggles 2 (ZV900) display / liveview file set
# from a live AP ADB session, with guards against the volatile Pigeon session.
#
# Why this exists: the public ZV900 packages carry the AP module (2805) as
# `PRAK`/`UFIE`, and none of the six public UFIE keys decrypt it (see
# findings/firmware/zv900-firmware-matrix.md). The exact-build display files can
# therefore only be read from the unit itself.
#
# The pull is read-only, but it is still device access. The guard refuses to run
# while the Pigeon die is being driven manually (`dji.sdrs_agent_service=0`, or
# BootROM `2ca3:0040` / LK `18d1:d00d` present), because that means another
# session owns the radio die and may be timing-sensitive.
#
# Usage:
#   tools/g2/pull_display.sh --dry-run          # show the plan and the guard state
#   tools/g2/pull_display.sh                    # pull into ./g2-display-<date>
#   tools/g2/pull_display.sh --out /path/dir
#   tools/g2/pull_display.sh --force            # override the guard (explicit)
#
# Env: ADB="adb -s <serial>" to select a transport.
set -eu

ADB="${ADB:-adb}"
OUT=""
DRY=0
FORCE=0

usage() {
    sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'
    exit "${1:-0}"
}

while [ $# -gt 0 ]; do
    case "$1" in
        --out) OUT="${2:-}"; [ -n "$OUT" ] || { echo "--out needs a directory" >&2; exit 2; }; shift 2 ;;
        --dry-run) DRY=1; shift ;;
        --force) FORCE=1; shift ;;
        -h|--help) usage 0 ;;
        *) echo "unknown argument: $1" >&2; usage 2 ;;
    esac
done

# The G2 display/liveview set. Missing files are reported, not fatal.
FILES="
/system/bin/dji_glasses
/system/lib64/libew_gls.so
/system/lib64/libdji_display.so
/system/lib64/libwlm.so
/system/lib64/libwlm_liveview.so
/system/lib64/libduml_hal.so
/system/lib64/libduml_fb.so
/system/lib64/libduml_media.so
/system/lib64/libewplatform_unity.so
/system/lib64/libOmxMdcSource.so
/system/lib64/libOmxMdcSenderSink.so
/system/lib64/libmdcclient.so
/system/lib64/libmdcserver.so
/system/lib64/libmdcbuffer.so
/system/lib64/libOmxMdc.so
/system/lib64/libOmxCore.so
/system/lib64/libOmxGraph.so
/system/lib64/libWorkModeLiveview.so
/system/lib64/libOmxWlVdecSource.so
/system/lib64/libOmxLcdcWBSource.so
/system/etc/zv90x_app_liveview_pipe.json
/system/etc/zv90x_latency_first_lvpipe.json
/system/etc/zv90x_latency_first_gdc_lvpipe.json
/system/etc/zv90x_lcdcwb_pipe.json
/system/etc/app_liveview_pipe.json
/system/etc/gui/zv90x_gui_disp.json
/system/etc/recorder_cfg.json
/system/etc/init/dji_glasses.rc
"

sh_shell() {
    # shellcheck disable=SC2086
    $ADB shell "$1" 2>/dev/null | tr -d '\r'
}

abort() {
    echo "REFUSING: $1" >&2
    echo "  (re-run with --force only if you are certain no other session owns the unit)" >&2
    exit 3
}

product="$(sh_shell 'getprop ro.product.device')"
[ "$product" = "e3t_zv900" ] || abort "expected e3t_zv900, got '${product:-<none>}'"

agent="$(sh_shell 'getprop dji.sdrs_agent_service')"
pigeon_state="$(sh_shell 'for d in /sys/bus/usb/devices/*; do
    [ -f "$d/idVendor" ] || continue
    v=$(cat "$d/idVendor"); p=$(cat "$d/idProduct")
    [ "$v" = "2ca3" ] && case "$p" in 0040|d00d|5002) echo "$p";; esac
done | sort -u | tr "\n" " "')"

echo "target : $product"
echo "agent  : dji.sdrs_agent_service=${agent:-<unset>}  (1 = stock, 0 = manual Pigeon session)"
echo "pigeon : ${pigeon_state:-<no 2ca3 device>}  (0040 BootROM / d00d LK / 5002 Linux)"

if [ "$FORCE" -ne 1 ]; then
    [ "$agent" = "1" ] || abort "dji.sdrs_agent_service='${agent:-<unset>}': the Pigeon die is under manual control"
    case " $pigeon_state " in
        *" 0040 "*|*" d00d "*) abort "Pigeon is in BootROM/LK; a bring-up session is in progress" ;;
    esac
else
    echo "WARNING: --force set; skipping the Pigeon-session guard" >&2
fi

if [ -z "$OUT" ]; then
    OUT="g2-display-$(date +%Y%m%d-%H%M%S)"
fi

if [ "$DRY" -eq 1 ]; then
    echo
    echo "dry-run: would pull into $OUT:"
    for f in $FILES; do
        sz="$(sh_shell "wc -c < '$f' 2>/dev/null")"
        if [ -n "$sz" ]; then echo "  $sz  $f"; else echo "  MISSING  $f"; fi
    done
    exit 0
fi

mkdir -p "$OUT"
man="$OUT/manifest.tsv"
: > "$man"
printf 'path\tsize\tsha256\n' >> "$man"

fail=0
for f in $FILES; do
    sz="$(sh_shell "wc -c < '$f' 2>/dev/null")"
    if [ -z "$sz" ]; then
        echo "skip (missing): $f"
        continue
    fi
    rel="${f#/}"
    dst="$OUT/$rel"
    mkdir -p "$(dirname "$dst")"
    echo "pull $f ($sz B)"
    # shellcheck disable=SC2086
    if ! $ADB pull "$f" "$dst" >/dev/null 2>&1; then
        echo "  FAILED: $f" >&2
        fail=1
        continue
    fi
    got="$(wc -c < "$dst")"
    if [ "$got" != "$sz" ]; then
        echo "  size mismatch: device=$sz local=$got" >&2
        fail=1
    fi
    sha="$(sha256sum "$dst" | cut -d' ' -f1)"
    printf '%s\t%s\t%s\n' "$f" "$got" "$sha" >> "$man"
done

echo
echo "manifest: $man"
[ "$fail" -eq 0 ] || { echo "one or more pulls failed" >&2; exit 1; }
