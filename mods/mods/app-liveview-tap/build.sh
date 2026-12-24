#!/bin/sh
# Build mod_app_liveview_tap.so for aarch64/bionic (OpenDJI odji mod loader).
set -eu
cd "$(dirname "$0")"
OUT="${OUT:-../../build}"
mkdir -p "$OUT"
if command -v aarch64-linux-android28-clang >/dev/null 2>&1; then
    aarch64-linux-android28-clang -O2 -Wall -Wextra -Wno-cpp -fPIC \
        -fvisibility=hidden -I../.. -I../pc-display/include -I. \
        -shared -o "$OUT/mod_app_liveview_tap.so" \
        applv_tap.c applv_omx.c applv_core.c
elif docker image inspect opendji-mods-builder >/dev/null 2>&1; then
    MODS_DIR="$(cd ../.. && pwd)"
    OUT_DIR="$(cd "$OUT" && pwd)"
    docker run --rm -v "$MODS_DIR":/src -v "$OUT_DIR":/out opendji-mods-builder \
        sh -c 'aarch64-linux-android28-clang -O2 -Wall -Wextra -Wno-cpp \
               -fPIC -fvisibility=hidden -I/src \
               -I/src/mods/pc-display/include -I/src/mods/app-liveview-tap \
               -shared -o /out/mod_app_liveview_tap.so \
               /src/mods/app-liveview-tap/applv_tap.c \
               /src/mods/app-liveview-tap/applv_omx.c \
               /src/mods/app-liveview-tap/applv_core.c'
else
    echo "no NDK and no opendji-mods-builder image; host syntax check only" >&2
    gcc -fsyntax-only -Wall -Wextra -Wno-cpp -I../.. \
        -I../pc-display/include -I. \
        applv_tap.c applv_omx.c applv_core.c
    exit 0
fi
file "$OUT/mod_app_liveview_tap.so"
