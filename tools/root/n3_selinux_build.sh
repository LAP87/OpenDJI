#!/usr/bin/env bash
# Build what n3_selinux.py needs, into ./build or --out DIR:
#   n3_selinux_dmslice         static ARM64 tool that maps the vendor slice holding the image
#   n3_selinux_permissive.ko   module that writes "0" to /sys/fs/selinux/enforce
#   n3_selinux_enforcing.ko    module that writes "1"
#   n3_selinux.img             4 MiB ext4 image labelled n3_selinux, holding both modules
#
# The modules must carry the device kernel's vermagic. Copy it from any module
# on your own goggles:
#   adb pull /system/lib/modules/<any>.ko /tmp/m.ko
#   ./n3_selinux_build.sh --stock-ko /tmp/m.ko
# or pass the string with --vermagic.
#
# Inside the image both modules are labelled u:object_r:system_file:s0. ext4
# stores this label on disk and the device kernel trusts it, and system_file is
# a label dji_services may load modules from.
#
# Tools, overridable from the environment: CC (clang that targets
# aarch64-linux-gnu), CC_DEVICE (NDK clang for a static Android binary),
# MKE2FS, DEBUGFS, READELF.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
OUT="$HERE/build"
VERMAGIC=""
STOCK_KO=""
LABEL="u:object_r:system_file:s0"

usage() { sed -n '2,/^set -/p' "$0" | sed 's/^# \{0,1\}//; /^set -/d'; exit "${1:-0}"; }

while [ $# -gt 0 ]; do
	case "$1" in
		--out) OUT="$2"; shift 2;;
		--vermagic) VERMAGIC="$2"; shift 2;;
		--stock-ko) STOCK_KO="$2"; shift 2;;
		-h|--help) usage 0;;
		*) echo "unknown argument: $1" >&2; usage 2;;
	esac
done

CC=${CC:-clang}
CC_DEVICE=${CC_DEVICE:-aarch64-linux-android28-clang}
MKE2FS=${MKE2FS:-mke2fs}
DEBUGFS=${DEBUGFS:-debugfs}
READELF=${READELF:-llvm-readelf}

if [ -z "$VERMAGIC" ] && [ -n "$STOCK_KO" ]; then
	VERMAGIC=$("$READELF" -p .modinfo "$STOCK_KO" | sed -n 's/.*vermagic=//p' | head -1)
fi
[ -n "$VERMAGIC" ] || { echo "need --vermagic or --stock-ko (see --help)" >&2; exit 2; }

mkdir -p "$OUT"

echo "[1/3] n3_selinux_dmslice"
"$CC_DEVICE" -O2 -static -s -o "$OUT/n3_selinux_dmslice" "$HERE/n3_selinux_dmslice.c"

echo "[2/3] modules (vermagic: $VERMAGIC)"
# Freestanding object files: no kernel headers, no libc, x18 left to the kernel,
# and no outline-atomic helper calls.
modflags="-c -O2 -ffreestanding -fno-builtin -fno-pic -mno-outline-atomics -mgeneral-regs-only -ffixed-x18 \
	-fno-stack-protector -fno-common -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-addrsig"
"$CC" --target=aarch64-linux-gnu $modflags -DENFORCE_VAL='"0"' -DVERMAGIC="\"$VERMAGIC\"" \
	-o "$OUT/n3_selinux_permissive.ko" "$HERE/n3_selinux_mod.c"
"$CC" --target=aarch64-linux-gnu $modflags -DENFORCE_VAL='"1"' -DVERMAGIC="\"$VERMAGIC\"" \
	-o "$OUT/n3_selinux_enforcing.ko" "$HERE/n3_selinux_mod.c"

echo "[3/3] labelled ext4 image"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp "$OUT/n3_selinux_permissive.ko" "$OUT/n3_selinux_enforcing.ko" "$work/"
# Drop features the 5.4 device kernel may not know, and the journal a read-only mount does not use.
# e2fsprogs older than 1.47 does not know orphan_file, so retry without it.
mkimg() {
	"$MKE2FS" -q -F -t ext4 -b 4096 -O "$1" -I 256 -E root_owner=0:0 -L n3_selinux -d "$work" "$OUT/n3_selinux.img" 4M
}
mkimg ^has_journal,^metadata_csum,^64bit,^orphan_file 2>/dev/null || mkimg ^has_journal,^metadata_csum,^64bit
printf '%s\0' "$LABEL" > "$work/ctx"
for f in / /n3_selinux_permissive.ko /n3_selinux_enforcing.ko; do
	"$DEBUGFS" -w -R "ea_set -f $work/ctx $f security.selinux" "$OUT/n3_selinux.img" >/dev/null 2>&1
	"$DEBUGFS" -w -R "sif $f uid 0" "$OUT/n3_selinux.img" >/dev/null 2>&1
done
"$DEBUGFS" -R "ea_list /n3_selinux_permissive.ko" "$OUT/n3_selinux.img" 2>/dev/null | grep -q security.selinux \
	|| { echo "label not set on image" >&2; exit 1; }

echo "done: $OUT"
