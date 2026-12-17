#!/bin/sh
# Build mod_headtrack_probe.so for aarch64/bionic with the Android NDK.
set -eu
cd "$(dirname "$0")"
REPO="$(cd ../../.. && pwd)"
OUT="${OUT:-$PWD/out}"
mkdir -p "$OUT"
CLANG="${ANDROID_NDK_CLANG:-aarch64-linux-android28-clang}"
if ! command -v "$CLANG" >/dev/null 2>&1; then
    NDK_CANDIDATE="${ANDROID_NDK:-/home/lenny/Projekt/raven-work/android-ndk-r27c}"
    CLANG="$NDK_CANDIDATE/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang"
fi
"$CLANG" -O2 -Wall -Wextra -fPIC -fvisibility=hidden \
    -I"$REPO/mods" -shared -o "$OUT/mod_headtrack_probe.so" headtrack_probe.c
file "$OUT/mod_headtrack_probe.so"
