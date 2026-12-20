#!/usr/bin/env bash
# gain_sweep.sh — find + lock the RX chain gain bytes for the analog FM signal.
#
# The L1C firmware's own AGC rewrites the per-antenna gain bytes (findings:
# g_link_ctx +0x11..+0x18 / +0x2f..+0x30, written by 0x2c57e/0x2c5fc), and it
# tunes them for the stock O4 signal class. A weak analog VTX then lands low
# in the ADC range. This script:
#   1. differential-reads the candidate region twice to find the LIVE bytes,
#   2. sweeps the strongest-changing byte (read-modify-write per word),
#   3. measures per-step RMS via antsurvey on the given frequency,
#   4. writes back the best value and reports.
#
# KNOWN LIMITS (2026-12-08):
#   - The first sweep run parsed r32 output wrongly (grabbed the address,
#     not the value) — that run's rms correlation is INVALID. Fixed parser.
#   - The candidate region at 0x712861b8+ holds an incrementing u16 table
#     (5,6,7,8...), i.e. L1C AGC STATE, not plain gain bytes. Byte semantics
#     are unverified; rms spikes during the sweep are likely AGC re-acquire
#     transients. Real gain control needs the L1C decomp (write sites
#     0x2c57e/0x2c5fc in artifacts/sparrow2-plaintext).
#   - s2_usb3_ctl requires the daemon STOPPED (it owns the USB interface).
#   - The addresses below are the G3 1400 / 1600 za530_pro g_link_ctx layout
#     (base 0x712861a4 candidate, scan slots 0x71286ab0, sweep word 0x712861b4).
#     They do NOT apply to wm1695 or the new 1600 variants universal/wa030/wa530
#     (different L1C maps; wm1695 g_link_ctx base is 0x71254358, scan slots
#     0x71254c54..c60).  Pass ODJI_MODEM_VARIANT=za530_pro (or leave unset) only
#     for the 1400/za530_pro layout; other variants are refused below.
#
# Usage: bash gain_sweep.sh [freq_mhz] [nf_hex]
#   freq_mhz  default 5866 (B8)
#   nf_hex    default computed from freq via the Band-4 map
set -u
FREQ="${1:-5866}"
ADB="adb"
case "${ODJI_MODEM_VARIANT:-}" in
    ""|za530_pro) ;;
    *)
        echo "gain_sweep.sh: hardcoded g_link_ctx addresses (0x712861a4/0x71286ab0/0x712861b4) are G3 1400/za530_pro only; variant '${ODJI_MODEM_VARIANT}' (wm1695 or new 1600) has a different L1C map." >&2
        exit 2
        ;;
esac
# Default matches the historical G3 1400 stage; on G3 1600 pass
# ODJI_DIR=/data/local/odji (or ODJI_USB3_CTL=/data/local/odji/s2_usb3_ctl).
CTL="${ODJI_USB3_CTL:-${ODJI_DIR:-/data/local/tmp}/s2_usb3_ctl}"
BASE=0x712861a4            # G3 1400/za530_pro g_link_ctx candidate base (scan slots 0x71286ab0 - 0x90c)
LOG=/tmp/gain_sweep.log

nf() { python3 -c "print(hex(0x08ec + ($FREQ - 5470) * 2))"; }
NF=$(nf)

# r32 prints "0xADDR: VALUE" where VALUE has no 0x prefix — take the last field
r32() { $ADB shell "$CTL r32 $1 2>/dev/null" | tr -d '\r' | awk '/0x/{print $NF}' | tail -1; }
w32() { $ADB shell "$CTL w32 $1 $2 2>/dev/null" >/dev/null; }
rms() { $ADB shell "$CTL antsurvey $2 g3 2>/dev/null" | tr -d '\r' | grep '0x00000008' | head -1; }

echo "=== gain_sweep freq=$FREQ nf=$NF $(date '+%T') ===" | tee -a "$LOG"
$ADB shell "killall s2_sdr_daemon 2>/dev/null; sleep 1; $CTL tune $FREQ >/dev/null 2>&1"

# 1. differential read: which words change over 2 s (= the live AGC path)
declare -A S0 S1
for w in 0x712861b4 0x712861b8 0x712861bc 0x712861d4 0x712861d8; do
    S0[$w]=$(r32 $w); S1[$w]=$(r32 $w)
done
sleep 2
for w in 0x712861b4 0x712861b8 0x712861bc 0x712861d4 0x712861d8; do
    S1[$w]=$(r32 $w)
    [ "${S0[$w]}" != "${S1[$w]}" ] && echo "LIVE (changed): $w ${S0[$w]} -> ${S1[$w]}" | tee -a "$LOG"
done

# 2. sweep byte lane 3 (the +0x17 byte of word 0x712861b4, i.e. +0x17 = the top
#    gain candidate) — read-merge-write so neighbours stay intact.
SWEEP_WORD=0x712861b4
BEST_VAL=""; BEST_RMS=0
ORIG=${S1[$SWEEP_WORD]}
if [ -z "$ORIG" ]; then
    echo "r32 dead (stalled endpoint) — run a fresh bringup before this script" | tee -a "$LOG"
    exit 1
fi
echo "sweep $SWEEP_WORD (orig=$ORIG)" | tee -a "$LOG"
for g in 00 08 10 18 20 28 30 38 40 48 50 58 60 68 70 78; do
    # patch byte lane 3 (bits 24..31), keep the rest
    NEW=$(python3 -c "v=int('$ORIG',16); print('0x%08x' % ((v & 0x00ffffff) | (0x$g << 24)))")
    w32 $SWEEP_WORD $NEW
    R=$(rms x $NF)
    echo "  gain=0x$g word=$NEW -> $R" | tee -a "$LOG"
    V=$(echo "$R" | grep -oE 'rms0=[0-9]+' | cut -d= -f2)
    [ -n "$V" ] && [ "$V" -gt "$BEST_RMS" ] && { BEST_RMS=$V; BEST_VAL=$g; }
done

# 3. restore best + detect the L1C AGC fighting back (does our gain survive?)
if [ -n "$BEST_VAL" ]; then
    NEW=$(python3 -c "v=int('$ORIG',16); print('0x%08x' % ((v & 0x00ffffff) | (0x$BEST_VAL << 24)))")
    w32 $SWEEP_WORD $NEW
    echo "BEST: gain byte 0x$BEST_VAL (rms0=$BEST_RMS) written back" | tee -a "$LOG"
    sleep 2
    for i in 1 2 3; do
        NOW=$(r32 $SWEEP_WORD)
        TOP=$(python3 -c "print('0x%02x' % ((int('$NOW',16) >> 24) & 0xff))" 2>/dev/null)
        [ "$TOP" != "0x$BEST_VAL" ] && echo "AGC FIGHT: gain byte now $TOP (wanted 0x$BEST_VAL)" | tee -a "$LOG"
        sleep 3
    done
else
    w32 $SWEEP_WORD $ORIG
    echo "no rms response — region may be wrong; original restored" | tee -a "$LOG"
fi
