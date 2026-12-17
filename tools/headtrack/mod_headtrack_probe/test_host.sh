#!/bin/sh
set -eu
cd "$(dirname "$0")"
REPO="$(cd ../../.. && pwd)"
OUT="${TMPDIR:-/tmp}/odji_headtrack_probe_test"
gcc -O2 -Wall -Wextra -I"$REPO/mods" -o "$OUT" test_headtrack_probe.c
"$OUT"
