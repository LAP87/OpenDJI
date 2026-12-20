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
        s2_sdr_daemon.c fm_cvbs_demod.c analog_routes.c rx_diversity.c
}
build_daemon scalar
build_daemon parallel -DODJI_CVBS_NEON -DODJI_CVBS_WORKER

for signal in fixture noisy pal; do
    "$tmp/gen" --ap8-"$signal" > "$tmp/input"
    mono=
    for exe in scalar parallel; do
        result=$(timeout 90 qemu-aarch64 "$tmp/$exe" --verify-ap8-luma < "$tmp/input")
        echo "mono $signal $exe $result"
        [[ $result == *" color_locked=0 "* && $result == *" colors=0 id_errors=0 hash="* ]]
        sig="${result%% render_us=*} ${result##* hash=}"
        if [[ -z $mono ]]; then mono=$sig; fi
        [[ $sig == "$mono" ]]
    done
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
        signature="$fields ${result##* colors=}"
        if [[ -z $window_reference ]]; then window_reference=$signature; fi
        [[ $signature == "$window_reference" ]]
    done
    if [[ $signal == fixture ]]; then
        build_daemon profiled -DODJI_CVBS_PROFILE -DODJI_CVBS_NEON -DODJI_CVBS_WORKER
        result=$(timeout 90 qemu-aarch64 "$tmp/profiled" --verify-ap8 < "$tmp/input")
        echo "profiled $result"
        [[ $result == *" blit_us="* ]]
        sig=${result##* colors=}
        [[ ${sig%% lines=*} == "$reference" ]]
        for key in batches batch_us wait_us publish_us; do
            [[ $result =~ " $key="[1-9][0-9]* ]]
        done
    fi
done

# Exercise wraparound, partially filled jobs and the parking path. Include
# a clean run because noise can push nearly every row to the scalar fallback.
for config in 24 28 34 38; do
    flags=(-DODJI_CVBS_SLOTS=${config:0:1} -DODJI_CVBS_ROWS=${config:1:1})
    if [[ $config == 28 ]]; then flags+=(-DODJI_CVBS_SPINS=0); fi
    build_daemon "queue$config" -DODJI_CVBS_PROFILE -DODJI_CVBS_NEON -DODJI_CVBS_WORKER "${flags[@]}"
done
for signal in fixture noisy pal; do
    "$tmp/gen" --ap8-"$signal" > "$tmp/input"
    if [[ $signal == fixture ]]; then
        head -c 2562560 "$tmp/input" > "$tmp/stress"
    else
        python3 - "$tmp/input" "$tmp/stress" <<'PY'
import sys
from pathlib import Path
src = Path(sys.argv[1]).read_bytes()
data = bytearray(src)
# Deterministic horizontal jitter in the second and third fields.
field = len(data) // 10
for i in range(field, field * 3, 980):
    shift = (i // 980) % 7 - 3
    data[i:i+980] = src[i+shift:i+shift+980]
# Drop two whole fields, then leave five fields for recovery.
data[3*field:5*field] = bytes(2*field)
Path(sys.argv[2]).write_bytes(data)
PY
    fi
    reference=
    for exe in scalar queue24 queue28 queue34 queue38; do
        result=$(timeout 90 qemu-aarch64 "$tmp/$exe" --verify-ap8 < "$tmp/stress")
        echo "stress $signal $exe $result"
        [[ $result =~ fields=([0-9]+)\ published=([0-9]+)\ last_id=([0-9]+)\ color_locked=1 ]]
        fields=${BASH_REMATCH[1]}
        (( fields == BASH_REMATCH[2] && fields == BASH_REMATCH[3] ))
        [[ $result =~ colors=[1-9][0-9]*\ id_errors=0\ hash=[0-9]+ ]]
        sig="$fields ${BASH_REMATCH[0]}"
        if [[ -z $reference ]]; then reference=$sig; fi
        [[ $sig == "$reference" ]]
        if [[ $signal == fixture ]]; then
            (( fields == 9 ))
            if [[ $exe != scalar ]]; then
                [[ $result =~ jobs=([0-9]+)\ batches=([0-9]+) ]]
                jobs=${BASH_REMATCH[1]}
                batches=${BASH_REMATCH[2]}
                (( jobs > 0 && batches > 500 ))
                if [[ $exe == *8 ]]; then (( jobs < batches )); else (( jobs == batches )); fi
            fi
        else
            (( fields >= 4 && fields < 9 ))
        fi
    done
done

clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -O2 -Wall -Wextra -Werror \
    -ffreestanding -fno-stack-protector -fno-builtin -nostdlib -static -fuse-ld=lld \
    test_n3_pixels.c -o "$tmp/pixels"
timeout 20 qemu-aarch64 "$tmp/pixels"
echo "AArch64 canvas and 2x pixels PASS"

for variant in scalar neon; do
    flags=()
    if [[ $variant == neon ]]; then flags+=(-DODJI_CVBS_NEON); fi
    clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -mtune=cortex-a55 -O3 \
        -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-builtin \
        -nostdlib -static -fuse-ld=lld "${flags[@]}" -DODJI_FM_CVBS_TEST test_n3_stream.c fm_cvbs_demod.c -o "$tmp/stream"
    timeout 90 qemu-aarch64 "$tmp/stream" > "$tmp/$variant.state"
    [[ $(wc -c < "$tmp/$variant.state") == 96 ]]
done
cmp "$tmp/scalar.state" "$tmp/neon.state"
echo "IQ8 and phase stream state PASS"

# Check the vertical filters on intact weak signals before injecting losses.
for signal in noisy weak weak-pal; do
    "$tmp/gen" --ap8-"$signal" > "$tmp/input"
    reference=
    for exe in scalar queue24 queue28 queue34 queue38; do
        result=$(timeout 90 qemu-aarch64 "$tmp/$exe" --verify-ap8 < "$tmp/input")
        echo "history $signal $exe $result"
        [[ $result == *"fields=9 published=9 last_id=9 color_locked=1 vsync=10 "* ]]
        [[ $result =~ colors=[89]\ id_errors=0\ hash=[0-9]+ ]]
        sig=${BASH_REMATCH[0]}
        if [[ -z $reference ]]; then reference=$sig; fi
        [[ $sig == "$reference" ]]
        if [[ $exe != scalar ]]; then
            [[ $result =~ simd_rows=([0-9]+)\ history_rows=([0-9]+)\ sync_fast=([0-9]+) ]]
            (( BASH_REMATCH[1] >= BASH_REMATCH[2] && BASH_REMATCH[2] > 1500 &&
               BASH_REMATCH[3] > 1000000 ))
        fi
    done
done

python3 tools/gen_fusion_angles.py > "$tmp/angles.inc"
cmp fusion_angles.inc "$tmp/angles.inc"
gcc -O3 -Wall -Wextra -Werror test_n3_angles.c -lm -o "$tmp/angles"
"$tmp/angles"
clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -O3 -DODJI_CVBS_NEON \
    -Wall -Wextra -Werror -ffreestanding -fno-stack-protector -fno-builtin \
    -nostdlib -static -fuse-ld=lld test_n3_arm.c -o "$tmp/arm"
timeout 60 qemu-aarch64 "$tmp/arm"
echo "ARM mask, IQ8x4 and filter PASS"
build_daemon filtered -DODJI_CVBS_PROTECTED
build_daemon pipeline -DODJI_CVBS_NEON -DODJI_CVBS_WORKER -DODJI_CVBS_PROTECTED -DODJI_FUSION_REPLAY
for signal in motion motion-pal; do
    "$tmp/gen" --ap8-"$signal" > "$tmp/input"
    reference=
    for exe in filtered pipeline; do
        result=$(timeout 90 qemu-aarch64 "$tmp/$exe" --verify-ap8 < "$tmp/input")
        echo "$signal $exe $result"
        [[ $result == *"fields=9 published=9 last_id=9 "* && $result == *" id_errors=0 hash="* ]]
        sig="${result%% render_us=*} ${result##* colors=}"
        if [[ -z $reference ]]; then reference=$sig; fi
        [[ $sig == "$reference" ]]
    done
done
"$tmp/gen" --n3-motion > "$tmp/motion.csv"
N3_MOTION_CSV="$tmp/motion.csv" python3 -B test_n3_pipeline.py
