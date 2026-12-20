#!/bin/sh
# Build mod_headtrack_probe.so for aarch64/bionic with the Android NDK.
set -eu
cd "$(dirname "$0")"
REPO="$(cd ../../.. && pwd)"
OUT="${OUT:-$PWD/out}"
mkdir -p "$OUT"
CLANG="${ANDROID_NDK_CLANG:-aarch64-linux-android28-clang}"
if ! command -v "$CLANG" >/dev/null 2>&1; then
    for root in "${ANDROID_NDK:-}" "${ANDROID_NDK_HOME:-}" "${ANDROID_NDK_ROOT:-}" \
                "${ANDROID_HOME:-}/ndk"*; do
        [ -n "$root" ] && [ -d "$root" ] || continue
        for candidate in \
            "$root"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android28-clang \
            "$root"/*/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android28-clang \
            "$root"/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android*-clang; do
            if [ -x "$candidate" ]; then
                CLANG="$candidate"
                break 2
            fi
        done
    done
fi
if ! command -v "$CLANG" >/dev/null 2>&1 && [ ! -x "$CLANG" ]; then
    echo "error: aarch64-linux-android28-clang not found; set ANDROID_NDK or ANDROID_NDK_CLANG" >&2
    exit 1
fi
"$CLANG" -O2 -Wall -Wextra -fPIC -fvisibility=hidden \
    -I"$REPO/mods" -shared -o "$OUT/mod_headtrack_probe.so" headtrack_probe.c
file "$OUT/mod_headtrack_probe.so"
