#!/bin/sh
# LD_PRELOAD integration test for clip_poll.c (x86-64, no device).
#
# Builds a fake libMediaRecorderClient (libfake.so), the mod as a preload, and
# a driver that calls the symbol through the PLT exactly as libapp_util.so
# does. Then runs it with ODJI_STATE_DIR pointing at a temp dir whose
# analog.conf says mode=1.
set -eu
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/odji_clip_poll_interpose.$$"
mkdir -p "$OUT"
trap 'rm -rf "$OUT"' EXIT INT TERM

cc -O1 -Wall -Wextra -fPIC -shared -o "$OUT/libfake.so" test_interpose_fake.c
cc -O1 -Wall -Wextra -fPIC -shared -I../.. -o "$OUT/mod_clip_poll.so" clip_poll.c
cc -O1 -Wall -Wextra -I../.. -o "$OUT/driver" test_interpose.c \
    -L"$OUT" -lfake -Wl,-rpath,"$OUT"

mkdir -p "$OUT/state"
printf 'mode=1\nband=R\nchannel=5\n' > "$OUT/state/analog.conf"

ODJI_STATE_DIR="$OUT/state" LD_PRELOAD="$OUT/mod_clip_poll.so" "$OUT/driver"
