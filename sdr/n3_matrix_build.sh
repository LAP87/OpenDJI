#!/usr/bin/env bash
# Host only. Create a fresh portable replay directory and verify it locally.
set -euo pipefail
out=$(realpath -m "${1:?supply a new output directory}")
mkdir -m 700 "$out"
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
gcc -O3 -Wall -Wextra -DODJI_FM_CVBS_TEST fm_cvbs_demod.c rx_diversity.c \
    test_fm_cvbs.c -lm -o "$tmp/gen"
"$tmp/gen" --ap8-fixture > "$out/clean.s8"
"$tmp/gen" --ap8-noisy-long > "$out/noisy.s8"
cp n3_matrix_run.sh "$out/"
for variant in scalar neon q24 q28 q34 q38; do
    flags=()
    if [[ $variant != scalar ]]; then flags+=(-DODJI_CVBS_NEON); fi
    if [[ $variant == q* ]]; then
        flags+=(-DODJI_CVBS_WORKER -DODJI_CVBS_SLOTS=${variant:1:1} -DODJI_CVBS_ROWS=${variant:2:1})
    fi
    clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -mtune=cortex-a55 -O3 \
        -Wall -Wextra -Werror -fno-stack-protector -ffreestanding -fno-builtin \
        -nostdlib -static -fuse-ld=lld "${flags[@]}" -o "$out/$variant" \
        s2_sdr_daemon.c fm_cvbs_demod.c analog_routes.c rx_diversity.c
done
cd "$out"
sha256sum clean.s8 noisy.s8 scalar neon q24 q28 q34 q38 n3_matrix_run.sh > SHA256SUMS
sh n3_matrix_run.sh offline
