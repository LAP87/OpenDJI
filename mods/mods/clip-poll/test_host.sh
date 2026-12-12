#!/bin/sh
# Host test for the clip-poll cache rules (x86-64, no device).
set -eu
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/odji_clip_poll_test"
gcc -O2 -Wall -Wextra -I../.. -o "$OUT" test_clip_poll.c
"$OUT"
