#!/bin/sh
# Host tests for app-liveview-tap (x86-64, no device or vendor libs).
set -eu
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/odji_applv_tap_test"
gcc -O2 -Wall -Wextra -Wno-cpp -I../pc-display/include -I. -DODJI_APPLV_TEST \
    -o "$OUT" test_applv_tap.c applv_core.c applv_omx.c
"$OUT"
# Also catch compile errors in the device mod file on the host toolchain.
gcc -fsyntax-only -Wall -Wextra -Wno-cpp -I../.. -I../pc-display/include -I. \
    applv_tap.c
echo "test_host: OK"
