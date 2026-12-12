#!/bin/sh
# Host tests for the clip-poll cache (x86-64, no device).
#   1. the decision rules, in-process
#   2. the LD_PRELOAD interposition against a fake libMediaRecorderClient
set -eu
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/odji_clip_poll_test"
gcc -O2 -Wall -Wextra -I../.. -o "$OUT" test_clip_poll.c
"$OUT"
sh test_interpose.sh
