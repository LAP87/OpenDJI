#!/bin/sh
# Build the N3 standalone-mod boot hook (Android NDK, AArch64 API 28).
set -eu
ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
NDK="${ANDROID_NDK:-${ANDROID_NDK_ROOT:-}}"
if [ -z "$NDK" ]; then
    for cand in \
        /home/lenny/Projekt/fpv-sim-lab/tools/android-ndk-r27c \
        /opt/android-ndk-r27c /opt/android-ndk; do
        [ -x "$cand/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang" ] && NDK="$cand" && break
    done
fi
CC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android28-clang"
if [ ! -x "$CC" ]; then
    echo "Android NDK r27c clang not found; set ANDROID_NDK" >&2
    exit 2
fi
OUT="${1:-${OUT:-$ROOT/assets/odji_boot_hook.so}}"
mkdir -p "$(dirname -- "$OUT")"
"$CC" -O2 -Wall -Wextra -Werror -fPIC -fvisibility=hidden -shared \
    -Wl,-soname,odji_boot_hook.so -Wl,-z,noexecstack \
    -o "$OUT" "$ROOT/assets/odji_boot_hook.c"
file "$OUT"
readelf -d "$OUT" | grep -E 'NEEDED|SONAME' || true
