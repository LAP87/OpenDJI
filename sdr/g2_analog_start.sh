#!/usr/bin/env bash
# g2_analog_start.sh — One-command launcher for DJI Goggles 2 (ZV900 / Pigeon)
# internal 5.8 GHz SDR + Route C VIDEO0 analog video pipeline.
#
# Receive-only, zero /system or /vendor writes, zero OTP/efuse writes.
#
# Usage:
#   ./sdr/g2_analog_start.sh --vendor-dir <pigeon_fw_dir> --ogs-path <ogs_dir>
#   ./sdr/g2_analog_start.sh --skip-bringup --freq 5804 --std ntsc
#   ./sdr/g2_analog_start.sh --skip-bringup --phase-i8 --strips 8 --route video0
#   ./sdr/g2_analog_start.sh --freq 5658 --rf-gain -50 --rf-edge -40 --rf-edge-level -70
#   ./sdr/g2_analog_start.sh --pigeon-only --freq 5658   # Pigeon images + sender for a G2 display app (Tinkerglass)
#   ./sdr/g2_analog_start.sh --status
#   ./sdr/g2_analog_start.sh --stop    # Graceful stop + 100% stock restore
#   ./sdr/g2_analog_start.sh --pigeon-only --stop        # stop sender + restore stock Pigeon only

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
ADB_CUSTOM=0
[ -n "${ADB+x}" ] && ADB_CUSTOM=1
ADB="${ADB:-adb}"
SERIAL=""
TRANSPORT=""
RESOLVED_TRANSPORT=""
MODE="start"
SKIP_BRINGUP=0
FREQ_MHZ=5804
STD="ntsc"
HALVES=120
TX_BUDGET=""
HALVES_SET=0
TX_BUDGET_SET=0
PQ_MODE=""
CHROMA_PCT=""
DEEMPH_MODE=""
DESPIKER_MODE=""
ROWS_GATE=""
ROUTE="sdr-view"
USE_7M68=0
RAW_IQ8=0
PHASE_IQ8=0
STRIPS=""
TX_CH_ARG=""
LOCK_ALL_TABLES=0
LOCK_5G8_SEARCH=0
FREEZE_AGC=0
FREEZE_AGC_SET=0
RF_GAIN=""
RF_EDGE=""
RF_EDGE_LEVEL=""
RF_NVRAM_FILE=""
CP_IMG=""
PIGEON_ONLY=0
STAGE_DIR="${ODJI_STAGE_DIR:-/data/local/tmp}"
ODJI_DIR="${ODJI_DIR:-$STAGE_DIR/odji}"
VENDOR_DIR="${PIGEON_VENDOR_DIR:-}"
OGS_PATH="${OGS_PATH:-}"
KEY_HEX="${PIGEON_TBIE_KEY:-}"
OUT_IMGS="${PIGEON_OUT_IMGS:-/tmp/pigeon_analog_imgs}"

need_arg() {
    if [ $# -lt 2 ] || [ -z "$2" ]; then
        echo "Option $1 requires a value" >&2
        exit 2
    fi
}

while [ $# -gt 0 ]; do
    case "$1" in
        --start)        MODE="start"; shift ;;
        --stop|--restore) MODE="stop"; shift ;;
        --status)       MODE="status"; shift ;;
        --skip-bringup) SKIP_BRINGUP=1; shift ;;
        --pigeon-only)  PIGEON_ONLY=1; shift ;;
        --freq)         need_arg "$1" "${2:-}"; FREQ_MHZ="$2"; shift 2 ;;
        --std)          need_arg "$1" "${2:-}"; STD="$2"; shift 2 ;;
        --halves)       need_arg "$1" "${2:-}"; HALVES="$2"; HALVES_SET=1; shift 2 ;;
        --tx-budget)    need_arg "$1" "${2:-}"; TX_BUDGET="$2"; TX_BUDGET_SET=1; shift 2 ;;
        --pq)           need_arg "$1" "${2:-}"; PQ_MODE="$2"; shift 2 ;;
        --chroma)       need_arg "$1" "${2:-}"; CHROMA_PCT="$2"; shift 2 ;;
        --deemph)       need_arg "$1" "${2:-}"; DEEMPH_MODE="$2"; shift 2 ;;
        --despiker)     need_arg "$1" "${2:-}"; DESPIKER_MODE="$2"; shift 2 ;;
        --rows)         need_arg "$1" "${2:-}"; ROWS_GATE="$2"; shift 2 ;;
        --route)        need_arg "$1" "${2:-}"; ROUTE="$2"; shift 2 ;;
        --7m68)         USE_7M68=1; shift ;;
        --raw-iq8)      RAW_IQ8=1; shift ;;
        --phase-i8)     PHASE_IQ8=1; shift ;;
        --strips)       need_arg "$1" "${2:-}"; STRIPS="$2"; shift 2 ;;
        --ch1)          TX_CH_ARG="ch1"; shift ;;
        --serial)       need_arg "$1" "${2:-}"; SERIAL="$2"; shift 2 ;;
        --transport)    need_arg "$1" "${2:-}"; TRANSPORT="$2"; shift 2 ;;
        --lock-all-tables) LOCK_ALL_TABLES=1; shift ;;
        --lock-5g8-search) LOCK_5G8_SEARCH=1; shift ;;
        --freeze-agc)   FREEZE_AGC=1; FREEZE_AGC_SET=1; shift ;;
        --no-freeze-agc) FREEZE_AGC=0; FREEZE_AGC_SET=1; shift ;;
        --rf-gain)      need_arg "$1" "${2:-}"; RF_GAIN="$2"; shift 2 ;;
        --rf-edge)      need_arg "$1" "${2:-}"; RF_EDGE="$2"; shift 2 ;;
        --rf-edge-level) need_arg "$1" "${2:-}"; RF_EDGE_LEVEL="$2"; shift 2 ;;
        --rf-nvram-file) need_arg "$1" "${2:-}"; RF_NVRAM_FILE="$2"; shift 2 ;;
        --cp-img)       need_arg "$1" "${2:-}"; CP_IMG="$2"; shift 2 ;;
        --vendor-dir)   need_arg "$1" "${2:-}"; VENDOR_DIR="$2"; shift 2 ;;
        --ogs-path)     need_arg "$1" "${2:-}"; OGS_PATH="$2"; shift 2 ;;
        --key-hex)      need_arg "$1" "${2:-}"; KEY_HEX="$2"; shift 2 ;;
        --out-imgs)     need_arg "$1" "${2:-}"; OUT_IMGS="$2"; shift 2 ;;
        -h|--help)
            sed -n '2,18p' "$0"
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 1
            ;;
    esac
done

# Phase-I8 defaults: continuous RTA7 capture with an 8-half (12 ms) per-call
# budget and wake-credit pacing so the CP queue stays fed without growing.
# The sender spins on Pigeon AP0 (nanosleep granularity there is ~10 ms, so an
# idle nap creates 10 ms USB bursts); its main/writer threads run at nice
# -10/-15 so stock Pigeon services cannot preempt it.  Explicit
# --halves/--tx-budget still override these defaults (a numeric chunk keeps
# the legacy chunk-rearm sender mode).
if [ "$PIGEON_ONLY" -eq 1 ]; then
    # The Tinkerglass G2 display daemon consumes phase-I8; host bringup only
    # manages images and the Pigeon sender.
    PHASE_IQ8=1
fi
if [ "$PHASE_IQ8" -eq 1 ]; then
    [ "$HALVES_SET" -eq 0 ] && HALVES=cont
    [ "$TX_BUDGET_SET" -eq 0 ] && TX_BUDGET=8
    [ "$FREEZE_AGC_SET" -eq 0 ] && FREEZE_AGC=1
fi

# Select the G2 explicitly. N3/G3 can share the same ADB serial string as the
# phone/G2, so plain `adb -s SERIAL` becomes ambiguous when more than one DJI
# unit is attached. Prefer --transport or a unique e3t_zv900 transport.
if [ -n "$TRANSPORT" ]; then
    ADB="$ADB -t $TRANSPORT"
    RESOLVED_TRANSPORT="$TRANSPORT"
elif [ "$ADB_CUSTOM" -eq 0 ]; then
    mapfile -t _tids < <(adb devices -l 2>/dev/null | sed -n 's/.*transport_id:\([0-9][0-9]*\).*/\1/p')
    _g2_tids=()
    for _tid in "${_tids[@]}"; do
        _line="$(adb devices -l 2>/dev/null | awk -v t="transport_id:${_tid}" '$0 ~ t {print; exit}')"
        if [ -n "$SERIAL" ]; then
            case "$_line" in *"$SERIAL"*) ;; *) continue ;; esac
        fi
        _dev="$(adb -t "$_tid" shell getprop ro.product.device 2>/dev/null | tr -d '\r\n' || true)"
        if [ "$_dev" = "e3t_zv900" ]; then
            _g2_tids+=("$_tid")
        fi
    done
    if [ "${#_g2_tids[@]}" -eq 1 ]; then
        RESOLVED_TRANSPORT="${_g2_tids[0]}"
        ADB="$ADB -t $RESOLVED_TRANSPORT"
    elif [ -n "$SERIAL" ]; then
        ADB="adb -s $SERIAL"
    fi
fi
if [ -n "$SERIAL" ] && [ -z "$TRANSPORT" ] && [ "$ADB_CUSTOM" -eq 1 ]; then
    ADB="$ADB -s $SERIAL"
fi

adb_sh() {
    $ADB shell "$@"
}

# Keep the goggles silent: stop the audio service, mute the board mixer and
# leave the stock boot-sound markers so a UI restart cannot play a chime.
mute_audio() {
    adb_sh "setprop dji.audio_service 0; stop dji_audio 2>/dev/null || true; setprop ctl.stop dji_audio 2>/dev/null || true; for p in \$(pidof dji_audio 2>/dev/null); do kill \$p 2>/dev/null || true; done; tinymix 'Smart PA 0x58' 0 2>/dev/null || true; tinymix 'Smart PA 0x5b' 0 2>/dev/null || true; tinymix 'Mic Volume' 0 0 2>/dev/null || true; tinymix 'Headphone Bypass Volume' 0 0 2>/dev/null || true; tinymix 'Headphone Volume' 0 0 2>/dev/null || true; tinymix 'Digital Playback Volume' 0 0 2>/dev/null || true; tinymix 'Frontend PGA Volume' 0 0 2>/dev/null || true; tinymix 'Headphone Crosstalk Volume' 0 0 2>/dev/null || true; touch /cache/mute_sound /tmp/boot_music_play_done 2>/dev/null || true"
}

find_pigeon_dev() {
    adb_sh 'for d in /sys/bus/usb/devices/*; do
        [ -f "$d/idVendor" ] || continue
        if [ "$(cat "$d/idVendor" 2>/dev/null)" = "2ca3" ] && [ "$(cat "$d/idProduct" 2>/dev/null)" = "5002" ]; then
            printf "/dev/bus/usb/%03d/%03d\n" "$(cat "$d/busnum")" "$(cat "$d/devnum")"
            break
        fi
    done' | tr -d '\r\n'
}

if [ "$MODE" = "status" ]; then
    echo "=== Pigeon USB & ADB (2ca3:5002) ==="
    adb_sh 'for d in /sys/bus/usb/devices/2-1:1.*; do
        [ -f "$d/bInterfaceClass" ] || continue
        echo "$(basename "$d"): $(cat "$d/bInterfaceClass")/$(cat "$d/bInterfaceSubClass")/$(cat "$d/bInterfaceProtocol")"
    done 2>/dev/null || true'
    echo "=== E3T CPU frequency ==="
    adb_sh "cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq 2>/dev/null || echo '(unknown)'"
    echo "=== analog.status ==="
    adb_sh "cat $ODJI_DIR/analog.status 2>/dev/null || echo '(none)'"
    echo "=== g2-video0.log ==="
    adb_sh "tail -n 10 $ODJI_DIR/g2-video0.log 2>/dev/null || echo '(none)'"
    echo "=== pigeon-daemon.log (tail) ==="
    adb_sh "tail -n 10 $ODJI_DIR/pigeon-daemon.log 2>/dev/null || echo '(none)'"
    exit 0
fi

if [ "$MODE" = "stop" ]; then
    DEV="$(find_pigeon_dev || true)"
    if [ -n "$DEV" ]; then
        echo "[1/3] Stopping Pigeon pigeon_iq_tx gracefully..."
        adb_sh "$STAGE_DIR/pigeon_adb $DEV 'touch /tmp/pigeon_stop; i=0; while [ \$i -lt 30 ]; do ps | grep -q \"[p]igeon_iq_tx\" || break; sleep 0.1; i=\$((i+1)); done; for p in /proc/[0-9]*; do c=\$(cat \$p/comm 2>/dev/null); case \"\$c\" in pigeon_iq_tx*) kill -9 \${p#/proc/} 2>/dev/null || true;; esac; done' 2>/dev/null || true"
    fi
    if [ "$PIGEON_ONLY" -eq 0 ]; then
        echo "[2/3] Stopping pigeon_sdr_daemon..."
        adb_sh "echo stop > $ODJI_DIR/analog.cmd 2>/dev/null || true; sleep 0.4; for p in \$(pidof pigeon_sdr_daemon 2>/dev/null); do kill -9 \$p 2>/dev/null || true; done"
        echo "[3/3] Restoring 100% stock Pigeon & stock dji_glasses..."
        adb_sh "p=\$(cat $ODJI_DIR/cpu_prev_freq 2>/dev/null || echo 800000); echo \"\$p\" > /sys/devices/system/cpu/cpufreq/policy0/scaling_setspeed 2>/dev/null || true; rm -f $ODJI_DIR/cpu_prev_freq"
    else
        echo "[2/3] Leaving the E3T display runtime untouched (--pigeon-only)..."
        echo "[3/3] Restoring 100% stock Pigeon..."
    fi
    bringup_serial_args=()
    if [ -n "$RESOLVED_TRANSPORT" ]; then
        bringup_serial_args=(-t "$RESOLVED_TRANSPORT")
    elif [ -n "$TRANSPORT" ]; then
        bringup_serial_args=(-t "$TRANSPORT")
    elif [ -n "$SERIAL" ]; then
        bringup_serial_args=(-s "$SERIAL")
    fi
    python3 "$SCRIPT_DIR/pigeon_bringup.py" --restore "${bringup_serial_args[@]}"
    if [ "$PIGEON_ONLY" -eq 0 ]; then
        adb_sh "stop dji_glasses 2>/dev/null || true; pkill -x dji_glasses 2>/dev/null || true; setprop dji.glasses_service 0; sleep 0.5; setprop dji.glasses_service 1; start dji_glasses 2>/dev/null || true"
        echo "Stock restore complete."
    else
        echo "Stock Pigeon restored (Tinkerglass runtime left untouched)."
    fi
    exit 0
fi

# --- MODE: start ---
if [ "$RAW_IQ8" -eq 1 ] && [ "$PHASE_IQ8" -eq 1 ]; then
    echo "ERROR: --raw-iq8 and --phase-i8 are mutually exclusive" >&2
    exit 2
fi
if [ -n "$RF_NVRAM_FILE" ] && [ -n "$RF_GAIN" ]; then
    echo "ERROR: --rf-gain and --rf-nvram-file are mutually exclusive" >&2
    exit 2
fi
if [ -n "$RF_EDGE" ] || [ -n "$RF_EDGE_LEVEL" ]; then
    if [ -z "$RF_EDGE" ] || [ -z "$RF_EDGE_LEVEL" ]; then
        echo "ERROR: --rf-edge and --rf-edge-level must be given together" >&2
        exit 2
    fi
    if [ -z "$RF_GAIN" ]; then
        echo "ERROR: --rf-edge/--rf-edge-level require --rf-gain" >&2
        exit 2
    fi
fi
if [ "$SKIP_BRINGUP" -eq 1 ] && { [ -n "$RF_GAIN" ] || [ -n "$RF_NVRAM_FILE" ]; }; then
    echo "ERROR: --rf-gain/--rf-nvram-file require volatile Pigeon bringup (remove --skip-bringup)" >&2
    exit 2
fi
# The companion leaves the system UI and audio to the active runtime.
if [ "$PIGEON_ONLY" -eq 0 ]; then mute_audio; fi
if [ "$SKIP_BRINGUP" -eq 0 ]; then
    if [ -z "$VENDOR_DIR" ]; then
        echo "ERROR: --vendor-dir <dir> (holding stock normal.img, cp.img, info.img) is required unless --skip-bringup is set" >&2
        exit 2
    fi
    if [ ! -f "$SCRIPT_DIR/pigeon_rta7_hook.bin" ]; then
        sh "$SCRIPT_DIR/build.sh"
    fi
    key_args=()
    if [ -n "$KEY_HEX" ]; then
        key_args+=(--key-hex "$KEY_HEX")
    elif [ -n "$OGS_PATH" ]; then
        key_args+=(--ogs-path "$OGS_PATH")
    fi
    if [ "$LOCK_ALL_TABLES" -eq 1 ]; then
        key_args+=(--lock-all-tables)
    fi
    if [ "$LOCK_5G8_SEARCH" -eq 1 ]; then
        key_args+=(--lock-5g8-search)
    fi
    echo "[1/5] Building volatile plaintext Pigeon images (freq=${FREQ_MHZ} MHz)..."
    freeze_args=()
    [ "$FREEZE_AGC" -eq 1 ] && freeze_args+=(--freeze-agc)
    cp_img_args=()
    [ -n "$CP_IMG" ] && cp_img_args+=(--cp-img "$CP_IMG")
    python3 "$REPO_ROOT/tools/pigeon/pigeon_patch_analog.py" \
        --vendor-dir "$VENDOR_DIR" \
        --hook-bin "$SCRIPT_DIR/pigeon_rta7_hook.bin" \
        --freq "$FREQ_MHZ" \
        --out-dir "$OUT_IMGS" \
        "${cp_img_args[@]}" \
        "${freeze_args[@]}" \
        "${key_args[@]}"

    echo "[2/5] Booting volatile Pigeon via LK (--keepalive, NO modem-pub_key)..."
    adb_sh "for p in \$(pidof pigeon_sdr_daemon 2>/dev/null); do kill -9 \$p 2>/dev/null || true; done; rm -f $ODJI_DIR/analog.cmd"
    bringup_serial_args=()
    if [ -n "$RESOLVED_TRANSPORT" ]; then
        bringup_serial_args=(-t "$RESOLVED_TRANSPORT")
    elif [ -n "$TRANSPORT" ]; then
        bringup_serial_args=(-t "$TRANSPORT")
    elif [ -n "$SERIAL" ]; then
        bringup_serial_args=(-s "$SERIAL")
    fi
    rf_nvram_args=()
    if [ -n "$RF_GAIN" ]; then
        mkdir -p "$OUT_IMGS"
        rf_stock="$OUT_IMGS/rf_nvram_stock.bin"
        rf_copy="$OUT_IMGS/rf_nvram_${RF_GAIN}${RF_EDGE:+_${RF_EDGE}_${RF_EDGE_LEVEL}}.bin"
        echo "[gain] pulling /cali/sdr/nvram/rf_nvram.bin (read-only) for a per-unit fixed-gain copy..."
        $ADB pull /cali/sdr/nvram/rf_nvram.bin "$rf_stock" >/dev/null
        gain_args=(--level "$RF_GAIN")
        if [ -n "$RF_EDGE" ]; then
            gain_args+=(--edge "$RF_EDGE" --edge-level "$RF_EDGE_LEVEL")
        fi
        python3 "$REPO_ROOT/tools/pigeon/pigeon_rf_nvram_gain.py" "$rf_stock" "$rf_copy" "${gain_args[@]}"
        rf_nvram_args=(--rf-nvram "$rf_copy")
    elif [ -n "$RF_NVRAM_FILE" ]; then
        rf_nvram_args=(--rf-nvram "$RF_NVRAM_FILE")
    fi
    python3 "$SCRIPT_DIR/pigeon_bringup.py" \
        "${bringup_serial_args[@]}" \
        --normal "$OUT_IMGS/normal_adb_plain.img" \
        --cp "$OUT_IMGS/cp_analog_plain.img" \
        --info "$OUT_IMGS/info_plain.img" \
        "${rf_nvram_args[@]}" \
        --keepalive
else
    echo "[1-2/5] Skipping Pigeon bringup (--skip-bringup)..."
fi

# E3T's on-device adb server automatically claims Pigeon interface 6 when the
# Pigeon ADB gadget appears; pigeon_adb needs the raw usbfs claim.  Stop the
# on-device server (the host PC connection uses E3T's adbd, not this server).
adb_sh "/system/bin/adb kill-server 2>/dev/null || true; pkill -9 -f '[a]db -L tcp:5038 fork-server' 2>/dev/null || true"

for f in pigeon_adb pigeon_sdr_daemon pigeon_iq_tx; do
    if [ ! -f "$SCRIPT_DIR/$f" ]; then
        sh "$SCRIPT_DIR/build.sh"
        break
    fi
done

DEV="$(find_pigeon_dev)"
if [ -z "$DEV" ]; then
    echo "ERROR: Pigeon 2ca3:5002 not found on USB" >&2
    exit 1
fi

echo "[3/5] Deploying E3T helpers and UI mods to $STAGE_DIR & $ODJI_DIR..."
adb_sh "mkdir -p $ODJI_DIR/mods"
$ADB push "$SCRIPT_DIR/pigeon_adb" "$STAGE_DIR/pigeon_adb" >/dev/null
adb_sh "chmod 755 $STAGE_DIR/pigeon_adb"
if [ "$PIGEON_ONLY" -eq 0 ]; then
    $ADB push "$SCRIPT_DIR/pigeon_sdr_daemon" "$STAGE_DIR/pigeon_sdr_daemon" >/dev/null
    adb_sh "chmod 755 $STAGE_DIR/pigeon_sdr_daemon"
    for so in libodji_loader.so; do
        [ -f "$REPO_ROOT/mods/build/$so" ] && $ADB push "$REPO_ROOT/mods/build/$so" "$ODJI_DIR/$so" >/dev/null
    done
    $ADB push "$REPO_ROOT/mods/build/mod_display_hook.so" "$ODJI_DIR/mods/mod_display_hook.so" >/dev/null
    if [ "$ROUTE" = "video0" ]; then
        $ADB push "$REPO_ROOT/mods/build/mod_g2_video0.so" "$ODJI_DIR/mods/mod_g2_video0.so" >/dev/null
        adb_sh "rm -f $ODJI_DIR/mods/mod_sdr_view.so $ODJI_DIR/g2-fullscreen && touch $ODJI_DIR/g2-grap0-transparent && chmod 755 $ODJI_DIR/mods/mod_display_hook.so $ODJI_DIR/mods/mod_g2_video0.so"
    else
        $ADB push "$REPO_ROOT/mods/build/mod_sdr_view.so" "$ODJI_DIR/mods/mod_sdr_view.so" >/dev/null
        adb_sh "rm -f $ODJI_DIR/mods/mod_g2_video0.so $ODJI_DIR/g2-grap0-transparent && touch $ODJI_DIR/g2-fullscreen && chmod 755 $ODJI_DIR/mods/mod_display_hook.so $ODJI_DIR/mods/mod_sdr_view.so"
    fi
fi

DAEMON_RATE_FLAG=""
TX_RATE_ARG=""
if [ "$USE_7M68" -eq 1 ]; then
    DAEMON_RATE_FLAG="--7m68"
    TX_RATE_ARG="7m"
fi
RAW_DAEMON_ARG=""
RAW_TX_ARG=""
if [ "$RAW_IQ8" -eq 1 ] && [ "$USE_7M68" -eq 0 ]; then
    RAW_DAEMON_ARG="--raw-iq8"
    RAW_TX_ARG="raw"
fi
PHASE_DAEMON_ARG=""
WAKE_TX_ARG=""
PHASE_STOP_HDVT=""
# Pigeon Linux is single-core (LDTB has one cpu@0) and stock init.rc starts
# console_hb (/system/bin/console_hb.sh): every 5 s it forks ~13 toybox/busybox
# processes and writes two lines to /dev/console.  That burst steals ~70-80 ms
# from pigeon_iq_tx roughly every 5.07 s, letting RTA7 fill 70-84 halves
# (105-126 ms) of backlog and later flushing the host phase ring (ring_ms_max
# ~68 ms).  Stop the init service and any live script process at session start;
# this is volatile runtime state (nothing on /system or flash changes).
# Pigeon is single-core; the stock console_hb 5 s fork/exec heartbeat and the
# DJI background services (dji_sys, dji_monitor, dji_wlm_slave, dji_sec,
# dji_amt, sdrs_log) preempt the spin sender and caused sustained zero-wait /
# lost-half bursts after ~100 s uptime.  Stop them at sender start (volatile
# runtime state only; bringup --restore resets them via init).
PIGEON_QUIET="for s in console_hb dji_sys dji_wlm_slave dji_monitor dji_sec dji_amt sdrs_log; do setprop ctl.stop \$s 2>/dev/null || true; done; busybox pkill -f '[c]onsole_hb.sh' 2>/dev/null || true; sleep 0.3; "
TX_NICE_ARG="nice=-10 wnice=-15"
if [ "$PHASE_IQ8" -eq 1 ]; then
    # Direct FM phase-I8 stream from Pigeon AP0: half the USB bytes of raw
    # IQ8, no host LUT converter, and one persistent local_cmd wake fd.  Wake
    # needs /dev/dmi_msg_local_cmd free, so stop Pigeon's hdvt only at sender
    # launch (the stock UI is not used during an analog session).
    PHASE_DAEMON_ARG="--phase-i8"
    if [ "$HALVES" = "cont" ]; then
        WAKE_TX_ARG="wake wakecredit credits=8"
    else
        WAKE_TX_ARG="wake"
    fi
    PHASE_STOP_HDVT="setprop ctl.stop dji_hdvt_gnd; sleep 0.15; "
fi
DAEMON_PQ_ARGS=""
[ -n "$PQ_MODE" ] && DAEMON_PQ_ARGS="--pq $PQ_MODE"
[ -n "$CHROMA_PCT" ] && DAEMON_PQ_ARGS="$DAEMON_PQ_ARGS --chroma $CHROMA_PCT"
[ -n "$DEEMPH_MODE" ] && DAEMON_PQ_ARGS="$DAEMON_PQ_ARGS --deemph $DEEMPH_MODE"
[ -n "$DESPIKER_MODE" ] && DAEMON_PQ_ARGS="$DAEMON_PQ_ARGS --despiker $DESPIKER_MODE"
DAEMON_STRIP_ARG=""
if [ -n "$STRIPS" ] && { [ "$RAW_IQ8" -eq 1 ] || [ "$PHASE_IQ8" -eq 1 ]; }; then
    DAEMON_STRIP_ARG="--strips $STRIPS"
fi
TX_BUDGET_ARG=""
[ -n "$TX_BUDGET" ] && TX_BUDGET_ARG="budget=$TX_BUDGET"

# The stock userspace governor is pinned at 800 MHz, which caps the
# single-thread phase demodulator near ~10 MB/s.  E3T supports 1.2 GHz at the
# fixed 1.0 V ACPUs rail; save the boot value so --stop can restore it.
if [ "$PIGEON_ONLY" -eq 0 ]; then
    echo "[CPU] Onlining secondary E3T cores and raising cpufreq target to 1.2 GHz for real-time demod..."
    adb_sh "for c in 1 2 3; do echo 1 > /sys/devices/system/cpu/cpu\$c/online 2>/dev/null || true; done; p=\$(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_setspeed 2>/dev/null || true); if [ -n \"\$p\" ] && [ \"\$p\" != 1200000 ] && [ ! -f $ODJI_DIR/cpu_prev_freq ]; then echo \"\$p\" > $ODJI_DIR/cpu_prev_freq; fi; echo 1200000 > /sys/devices/system/cpu/cpufreq/policy0/scaling_setspeed 2>/dev/null || true"
fi

STREAM_DAEMON_ARG="${RAW_DAEMON_ARG}${PHASE_DAEMON_ARG}"
PIGEON_ONLY_TAG=""
[ "$PIGEON_ONLY" -eq 1 ] && PIGEON_ONLY_TAG=" (pigeon-only)"
echo "[4/5] Starting Pigeon pigeon_iq_tx ${HALVES} ${RAW_TX_ARG} ${WAKE_TX_ARG} ${TX_NICE_ARG} ${TX_RATE_ARG} ${TX_CH_ARG} ${TX_BUDGET_ARG}${PIGEON_ONLY_TAG}..."
if [ "$PIGEON_ONLY" -eq 0 ]; then
    echo "      and pigeon_sdr_daemon (-d --${STD} ${DAEMON_RATE_FLAG} ${STREAM_DAEMON_ARG} ${DAEMON_STRIP_ARG} --freq ${FREQ_MHZ} ${DAEMON_PQ_ARGS})..."
    adb_sh "for p in \$(pidof pigeon_sdr_daemon 2>/dev/null); do kill -9 \$p 2>/dev/null || true; done"
    adb_sh "$STAGE_DIR/pigeon_sdr_daemon -d --${STD} ${DAEMON_RATE_FLAG} ${STREAM_DAEMON_ARG} ${DAEMON_STRIP_ARG} --freq ${FREQ_MHZ} ${DAEMON_PQ_ARGS} $DEV"
    if [ -n "$ROWS_GATE" ]; then
        adb_sh "printf 'rows %s\n' '$ROWS_GATE' > $ODJI_DIR/analog.cmd"
    fi
fi

B64="$(base64 < "$SCRIPT_DIR/pigeon_iq_tx" | tr -d '\r\n')"
# Stop every previous stream sender: leaving old instances running gives
# several processes competing for bulk10 and corrupts the phase stream.
adb_sh "$STAGE_DIR/pigeon_adb $DEV 'touch /tmp/pigeon_stop; sleep 0.2; for p in /proc/[0-9]*; do c=\$(cat \$p/comm 2>/dev/null); case \"\$c\" in pigeon_iq_tx*) kill -9 \${p#/proc/} 2>/dev/null || true;; esac; done; sleep 0.2; rm -f /tmp/tx.b64 /tmp/pigeon_iq_tx /tmp/pigeon_stop /tmp/iq_tx.log; ps | grep \"[p]igeon_iq_tx\" || true'"
pos=0; len=${#B64}
while [ "$pos" -lt "$len" ]; do
    chunk="${B64:$pos:1600}"
    adb_sh "$STAGE_DIR/pigeon_adb $DEV 'printf %s $chunk >> /tmp/tx.b64'" >/dev/null
    pos=$((pos + 1600))
done
adb_sh "$STAGE_DIR/pigeon_adb $DEV '${PIGEON_QUIET}${PHASE_STOP_HDVT}busybox base64 -d /tmp/tx.b64 > /tmp/pigeon_iq_tx && chmod +x /tmp/pigeon_iq_tx && busybox nohup /tmp/pigeon_iq_tx $HALVES $RAW_TX_ARG $WAKE_TX_ARG $TX_NICE_ARG $TX_RATE_ARG $TX_CH_ARG $TX_BUDGET_ARG >/tmp/iq_tx.log 2>&1 </dev/null &'"

if [ "$PIGEON_ONLY" -eq 1 ]; then
    echo "[5/5] Pigeon phase-I8 stream ready; leaving the Tinkerglass analog display untouched."
    echo "      Stop/restore later with: $0 --pigeon-only --stop"
    exit 0
fi

start_modded_glasses() {
    # init's stock dji_glasses service can win the race if we launch before
    # init.svc.dji_glasses has reached "stopped"; the manual LD_PRELOAD
    # instance then exits rc=1 with an empty glasses.log and no display.
    adb_sh "setprop dji.glasses_service 0; stop dji_glasses 2>/dev/null || true; i=0; while [ \"\$(getprop init.svc.dji_glasses)\" != stopped ] && [ \$i -lt 25 ]; do sleep 0.2; i=\$((i+1)); done; pkill -x dji_glasses 2>/dev/null || true; sleep 0.5; rm -f $ODJI_DIR/g2-video0.log $ODJI_DIR/sdr-view.log $ODJI_DIR/display-hook.state $ODJI_DIR/glasses.log $ODJI_DIR/frames; setsid runcon u:r:dji_glasses:s0 env LD_PRELOAD=$ODJI_DIR/libodji_loader.so:$ODJI_DIR/mods/mod_display_hook.so ODJI_MODS_DIR=$ODJI_DIR/mods /system/bin/dji_glasses -g -f </dev/null >$ODJI_DIR/glasses.log 2>&1 & sleep 0.3"
}

echo "[5/5] Restarting dji_glasses with volatile Route=${ROUTE}..."
start_modded_glasses
sleep 4
if ! adb_sh "cat $ODJI_DIR/frames 2>/dev/null" | grep -q "health=1"; then
    echo "  dji_glasses produced no frames; retrying with svc stopped..."
    start_modded_glasses
    sleep 4
fi
status_args=()
if [ -n "$RESOLVED_TRANSPORT" ]; then
    status_args=(--transport "$RESOLVED_TRANSPORT")
elif [ -n "$TRANSPORT" ]; then
    status_args=(--transport "$TRANSPORT")
elif [ -n "$SERIAL" ]; then
    status_args=(--serial "$SERIAL")
fi
"$0" --status "${status_args[@]}"
