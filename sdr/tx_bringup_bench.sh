#!/usr/bin/env bash
# tx_bringup_bench.sh — POC 2.1 harness: drive the locked TXDFE bring-up path.
#
# ⏳ NEVER RUN IN THIS REPOSITORY'S CI OR BY AN AGENT.  This script moves the transmit
# front end on real hardware.  It only runs on the bench, with the goggles' antennas
# replaced by a dummy load or an attenuator chain, and it needs ODJI_TX_ARM=1 set by a
# human.  The runbook is findings/sdr/tx-path.md §5.
#
# What it does, in order (nothing else):
#   1. ODJI_TX_ARM / ODJI_TX_LOAD / ODJI_TX_REF gates (below) — refuses otherwise
#   2. preflight: adb reachable, hook answers, TXDFE+0x1c read *before* any write
#   3. one armed CMD_TX_BRINGUP run through the daemon (--tx-bringup --arm-tx)
#   4. disarm on every exit path (trap)
#   5. step log written next to the log file, verbatim
#
# Usage:
#   ODJI_TX_ARM=1 ODJI_TX_LOAD=dummy ODJI_TX_REF="RotorX 5800 ch E4" \
#     ./sdr/tx_bringup_bench.sh
#
# Optional:
#   ODJI_TX_CHANNEL=0..3      (default 0)
#   ODJI_TX_PWR_STEP=0..255   (default 0; logged metadata, see tx-path.md §3.1)
#   ODJI_TX_DESC="ADDR=VAL ..."  descriptor words, defaults to one word in the channel's
#                                own 0x80-byte window so the hook has something to
#                                describe; replace with the words the bench measured
#   ODJI_TX_DAEMON=/data/local/tmp/odji/s2_sdr_daemon
#   ODJI_TX_LOG=path          (default ./tx-bringup-<utc>.log)
set -euo pipefail

die() { printf 'tx-bench: %s\n' "$*" >&2; exit 2; }

# ---- 1. gates -------------------------------------------------------------------
[ "${ODJI_TX_ARM:-}" = "1" ] || die "refusing: export ODJI_TX_ARM=1 to arm POC 2.1"
case "${ODJI_TX_LOAD:-}" in
    dummy|attenuator) ;;
    *) die "refusing: set ODJI_TX_LOAD=dummy or ODJI_TX_LOAD=attenuator (what is on the antenna port?)" ;;
esac
[ -n "${ODJI_TX_REF:-}" ] || die "refusing: set ODJI_TX_REF to the reference receiver you are watching"

CHANNEL="${ODJI_TX_CHANNEL:-0}"
PWR_STEP="${ODJI_TX_PWR_STEP:-0}"
DAEMON="${ODJI_TX_DAEMON:-/data/local/tmp/odji/s2_sdr_daemon}"
STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
LOG="${ODJI_TX_LOG:-./tx-bringup-$STAMP.log}"

case "$CHANNEL" in 0|1|2|3) ;; *) die "ODJI_TX_CHANNEL must be 0..3" ;; esac
case "$PWR_STEP" in ''|*[!0-9]*) die "ODJI_TX_PWR_STEP must be 0..255" ;; esac
[ "$PWR_STEP" -le 255 ] || die "ODJI_TX_PWR_STEP must be 0..255"

# One descriptor word inside the channel's own window is the minimum the hook accepts;
# it refuses a bare trigger (s2_ap_hook.c, tx_bringup()).
DESC_WINDOW_BASE=$(printf '0x%08x' $(( 0x52081000 + CHANNEL * 0x3000 )))
DESC="${ODJI_TX_DESC:-$DESC_WINDOW_BASE=0}"

adb_cmd() { adb ${ADB_SERIAL:+-s "$ADB_SERIAL"} "$@"; }

# ---- 2. preflight ---------------------------------------------------------------
adb_cmd get-state >/dev/null 2>&1 || die "adb: no device"

{
    printf '# tx_bringup_bench %s\n' "$STAMP"
    printf '# armed=1 load=%s reference=%s channel=%s pwr_step=%s\n' \
        "$ODJI_TX_LOAD" "$ODJI_TX_REF" "$CHANNEL" "$PWR_STEP"
    printf '# gate: ODJI_TX_ARM=1, dummy load / attenuator confirmed, reference receiver named\n'
    printf '# hook: %s\n' "$DAEMON"
    printf '# stop conditions: unexpected heat, any current spike, a second carrier on the\n'
    printf '#   reference receiver, or any status other than 0 - power the goggles off, do not\n'
    printf '#   retry in the same session (findings/sdr/tx-path.md §5)\n'
} | tee "$LOG"

# Query first: it never writes, and it records TXDFE+0x1c as it is before the run.
adb_cmd shell "$DAEMON --tx-bringup --tx-query --tx-channel $CHANNEL" 2>&1 | tee -a "$LOG" \
    || die "preflight query failed (hook not up? findings/sdr/sparrow2-firmware-map.md §5)"

# ---- 3./4. run + guaranteed disarm ----------------------------------------------
disarm() {
    printf '# disarm\n' | tee -a "$LOG"
    adb_cmd shell "$DAEMON --tx-bringup --tx-disarm --arm-tx --tx-channel $CHANNEL" 2>&1 \
        | tee -a "$LOG" || printf '# disarm FAILED - power-cycle the goggles\n' | tee -a "$LOG"
}
trap disarm EXIT INT TERM

# shellcheck disable=SC2086  # DESC is intentionally word-split into repeated --tx-desc
DESC_ARGS=""
for pair in $DESC; do DESC_ARGS="$DESC_ARGS --tx-desc $pair"; done

# shellcheck disable=SC2086
adb_cmd shell "$DAEMON --tx-bringup --arm-tx --tx-channel $CHANNEL \
    --tx-pwr-step $PWR_STEP $DESC_ARGS" 2>&1 | tee -a "$LOG"
rc=${PIPESTATUS[0]}

printf '# run exit=%s (0 ok, 3 not armed, 4 hook refused, 2 argument/transport)\n' "$rc" | tee -a "$LOG"
printf '# step log: %s\n' "$LOG"
exit "$rc"
