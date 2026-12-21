#!/bin/sh
# LD_PRELOAD integration test for resource_redirect.c (x86-64 host, no device).
set -eu
cd "$(dirname "$0")"
CC=${CC:-cc}
OUT="${TMPDIR:-/tmp}/odji_resource_redirect.$$"
mkdir -p "$OUT/state/resources/prefix" "$OUT/resources/prefix"
trap 'rm -rf "$OUT"' EXIT INT TERM

printf 'STOCK-ORIGINAL\n' > "$OUT/stock-home.jpg"
printf 'REPLACED\n' > "$OUT/state/resources/replacement.jpg"
mkdir -p "$OUT/prefix"
printf 'STOCK-PREFIX-ORIG\n' > "$OUT/prefix/a.bin"
printf 'PREFIX-REPLACED\n' > "$OUT/resources/prefix/a.bin"
printf 'STOCK-MISSING\n' > "$OUT/missing.jpg"
printf 'STOCK-WRITE-ORIG\n' > "$OUT/write.jpg"
printf 'ORIGINAL-WRITE-REPL\n' > "$OUT/state/resources/write-repl.jpg"

cat > "$OUT/state/resources/redirect.conf" <<EOF
# resource-redirect host test rules
$OUT/stock-home.jpg=$OUT/state/resources/replacement.jpg
$OUT/prefix/=$OUT/resources/prefix/
$OUT/missing.jpg=$OUT/resources/does-not-exist.jpg
$OUT/write.jpg=$OUT/state/resources/write-repl.jpg
EOF

$CC -O1 -Wall -Wextra -fPIC -shared -I../.. \
    -o "$OUT/mod_resource_redirect.so" resource_redirect.c
$CC -O1 -Wall -Wextra -o "$OUT/driver" test_resource_redirect.c

ODJI_STATE_DIR="$OUT/state" \
ODJI_REDIRECT_CONF="$OUT/state/resources/redirect.conf" \
RR_TEST_ROOT="$OUT" \
LD_PRELOAD="$OUT/mod_resource_redirect.so" \
    "$OUT/driver"

grep -q 'rules loaded: 4' "$OUT/state/resource-redirect.log"
grep -q "redirect: $OUT/stock-home.jpg ->" "$OUT/state/resource-redirect.log"
grep -q "miss (target unreadable): $OUT/missing.jpg ->" "$OUT/state/resource-redirect.log"
echo "resource-redirect interpose: ok"
