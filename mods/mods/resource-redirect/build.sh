#!/bin/sh
# Build mod_resource_redirect.so for aarch64/bionic.
set -eu
cd "$(dirname "$0")"
OUT="${OUT:-../../build}"
mkdir -p "$OUT"
if command -v aarch64-linux-android28-clang >/dev/null 2>&1; then
    aarch64-linux-android28-clang -O2 -Wall -Wextra -fPIC -fvisibility=hidden \
        -I../.. -shared -o "$OUT/mod_resource_redirect.so" resource_redirect.c
elif docker image inspect opendji-mods-builder >/dev/null 2>&1; then
    MODS_DIR="$(cd ../.. && pwd)"
    OUT_DIR="$(cd "$OUT" && pwd)"
    docker run --rm -v "$MODS_DIR":/src -v "$OUT_DIR":/out opendji-mods-builder \
        sh -c 'aarch64-linux-android28-clang -O2 -Wall -Wextra -fPIC \
               -fvisibility=hidden -I/src -shared \
               -o /out/mod_resource_redirect.so \
               /src/mods/resource-redirect/resource_redirect.c'
else
    echo "no NDK and no opendji-mods-builder image; syntax check only" >&2
    gcc -fsyntax-only -I../.. -Wall -Wextra resource_redirect.c
    exit 0
fi
file "$OUT/mod_resource_redirect.so"
