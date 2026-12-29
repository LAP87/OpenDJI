#!/bin/sh
# Compare the G2 candidate to the default AArch64 NEON blit under QEMU.
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/g2-blit.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT

qemu=$(command -v qemu-aarch64-static || command -v qemu-aarch64) || {
    echo "Install qemu-aarch64-static or qemu-aarch64" >&2
    exit 1
}
objcopy=$(command -v llvm-objcopy || command -v aarch64-linux-gnu-objcopy) || {
    echo "Install llvm-objcopy or aarch64-linux-gnu-objcopy" >&2
    exit 1
}
set -- --target=aarch64-linux-gnu -mcpu=cortex-a53 -mtune=cortex-a55 \
    -O3 -ffast-math -Wall -Wextra -ffreestanding -fno-builtin -fno-stack-protector \
    -DODJI_CVBS_NEON -DODJI_CVBS_WORKER -ffunction-sections -fdata-sections
clang "$@" -Dfm_cvbs_blit_fb_640x360_rows=reference_rows -c fm_cvbs_demod.c -o "$tmp/ref.o"
# Localise other exports so both builds of the shared demodulator can coexist.
"$objcopy" -G reference_rows "$tmp/ref.o"
clang "$@" -DODJI_G2_FAST_BLIT=1 -nostdlib -static -fuse-ld=lld -Wl,--gc-sections \
    fm_cvbs_demod.c test_g2_blit.c "$tmp/ref.o" -o "$tmp/test"
"$qemu" "$tmp/test" || {
    case $? in
        1) echo "Full-frame blit differs" >&2 ;;
        2) echo "Strip blit differs" >&2 ;;
        3) echo "Source-height sweep differs" >&2 ;;
        *) echo "QEMU failed" >&2 ;;
    esac
    exit 1
}
echo "G2 AArch64 NEON blit matches the default byte for byte"
