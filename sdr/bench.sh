#!/usr/bin/env bash
# Host stage benchmark for fm_cvbs_demod.  Relative numbers only (x86);
# use s2_sdr_daemon built with ODJI_PROFILE=1 for the on-device split.
set -euo pipefail
cd "$(dirname "$0")"
gcc -O3 -Wall -Wextra -I. bench_demod.c -lm -o /tmp/odji_bench_demod
/tmp/odji_bench_demod
rm -f /tmp/odji_bench_demod
