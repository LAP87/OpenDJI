#!/usr/bin/env bash
# Host-only. Run the actual freestanding daemon on file input under QEMU.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c test_fm_cvbs.c -lm -o "$tmp/gen"
build_daemon() {
    local exe=$1
    shift
    clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -mtune=cortex-a55 -O3 \
        -Wall -Wextra -fno-stack-protector -ffreestanding -fno-builtin \
        -nostdlib -static -fuse-ld=lld "$@" -o "$tmp/$exe" \
        s2_sdr_daemon.c fm_cvbs_demod.c analog_routes.c rx_diversity.c usb_bulk.c usb_async.c
}
build_daemon scalar
build_daemon parallel -DODJI_CVBS_NEON -DODJI_CVBS_WORKER

# CLI/config smoke for the opt-in daemon USB async mode (no hardware).
# All checks exit before opening any USB device.
help_out=$(timeout 30 qemu-aarch64 "$tmp/scalar" --help) ||
    { echo "daemon --help FAILED" >&2; exit 1; }
[[ $help_out == *"--usb-async"* &&
   $help_out == *"--usb-async-chunk 1024..65536"* &&
   $help_out == *"--usb-async-depth 1..32"* ]] ||
    { echo "usb-async flags missing from --help" >&2; exit 1; }
for bad_args in "--usb-async-chunk 100 --usb-async --dir $tmp" \
                "--usb-async-depth 33 --usb-async --dir $tmp" \
                "--usb-async-chunk 8192 --dir $tmp" \
                "--usb-async-depth 8 --dir $tmp"; do
    set +e
    timeout 30 qemu-aarch64 "$tmp/scalar" $bad_args >/dev/null 2>&1
    rc=$?
    set -e
    [[ $rc -eq 2 ]] || { echo "invalid usb-async args rc=$rc: $bad_args" >&2; exit 1; }
done

for signal in fixture noisy pal; do
    "$tmp/gen" --ap8-"$signal" > "$tmp/input"
    expected=9
    if [[ $signal == fixture ]]; then expected=59; fi
    reference=
    window_reference=
    for exe in scalar parallel; do
        for mode in --verify-ap8 --verify-ap8-buffered; do
            result=$(timeout 90 qemu-aarch64 "$tmp/$exe" "$mode" < "$tmp/input") ||
                { echo "$signal $exe $mode FAILED $result" >&2; exit 1; }
            echo "$signal $exe $mode $result"
            [[ $result == *"fields=$expected published=$expected last_id=$expected color_locked=1 vsync=$((expected+1)) "* ]]
            [[ $result == *" id_errors=0 hash="* ]]
            [[ $result == *" fields_short=0 fields_empty=1 gaps_unknown=0 gaps_known=0 gaps_reset=0 stage_dropped=0 "* ]]
            signature=${result##* colors=}
            if [[ -z $reference ]]; then reference=$signature; fi
            [[ $signature == "$reference" ]]
        done

        # A discontinuity at every 1.5 MiB command can leave insufficient
        # rows for a valid field. Never count such a loss as an ID error.
        result=$(timeout 90 qemu-aarch64 "$tmp/$exe" --verify-ap8-windows < "$tmp/input") ||
            { echo "$signal $exe windows FAILED $result" >&2; exit 1; }
        echo "$signal $exe windows $result"
        [[ $result =~ fields=([0-9]+)\ published=([0-9]+)\ last_id=([0-9]+) ]]
        fields=${BASH_REMATCH[1]}
        minimum=$expected
        if [[ $signal == fixture ]]; then minimum=56; fi
        (( fields >= minimum && fields <= expected &&
           fields == BASH_REMATCH[2] && fields == BASH_REMATCH[3] ))
        [[ $result == *"color_locked=1 vsync=$((expected+1)) "* && $result == *" id_errors=0 hash="* ]]
        if [[ $signal == fixture ]]; then
            [[ $result == *" fields_short=3 fields_empty=1 gaps_unknown=9 gaps_known=0 gaps_reset=0 stage_dropped=0 "* ]]
        else
            [[ $result == *" fields_short=0 fields_empty=1 gaps_unknown=1 gaps_known=0 gaps_reset=0 stage_dropped=0 "* ]]
        fi
        signature="$fields ${result##* colors=}"
        if [[ -z $window_reference ]]; then window_reference=$signature; fi
        [[ $signature == "$window_reference" ]]

        if [[ $signal == fixture ]]; then
            trace=$(timeout 90 qemu-aarch64 "$tmp/$exe" --trace-ap8-windows < "$tmp/input") ||
                { echo "$signal $exe trace FAILED $trace" >&2; exit 1; }
            [[ $(grep -c '^BOUNDARY' <<<"$trace") -eq 10 ]]
            [[ $(grep -c '^ FIELD' <<<"$trace") -eq 60 ]]
            [[ $(grep -c 'qual=short' <<<"$trace") -eq 3 ]]
            [[ $(grep -c 'qual=empty' <<<"$trace") -eq 1 ]]
            [[ $(grep -c 'qual=ok' <<<"$trace") -eq 56 ]]
            summary=${trace##*$'\n'}
            [[ $summary == *"fields=56 published=56 last_id=56"* ]]
            [[ $summary == *"fields_short=3 fields_empty=1 gaps_unknown=9 gaps_known=0 gaps_reset=0 stage_dropped=0"* ]]
            [[ $summary == *"id_errors=0 hash="* ]]
            [[ $trace == *" FIELD vsync=32 id=30 sample=7944147 lines=82 rows=78 interp=0 held=161 blank=1 staged=82 placed=79 parity=1 color=1 qual=short"* ]]
            [[ $trace == *" FIELD vsync=38 id=35 sample=9481683 lines=45 rows=42 interp=0 held=198 blank=0 staged=45 placed=42 parity=1 color=1 qual=short"* ]]
            [[ $trace == *" FIELD vsync=44 id=40 sample=11019219 lines=9 rows=6 interp=0 held=234 blank=0 staged=9 placed=6 parity=1 color=1 qual=short"* ]]
            [[ $trace == *"BOUNDARY cmd=5 pos=7864320 sample_pos=7864320 lines=181 line_pos=924 parity=1 unplaced=0 staged=0 vsync=31 fields=30"* ]]
            echo "$signal $exe trace boundaries=10 fields=60 short=3 empty=1 ok=56"
        fi
    done
done
