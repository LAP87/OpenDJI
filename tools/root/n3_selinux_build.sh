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
# or pass the string with --vermagic. For an archived target, use --target:
#   n3-0900 (N3 29024), n3-1000 (N3 32056), n3-1100 (N3 35808), n3-1300 (N3 38448), g3-1400 (G3 32055), g3-1600 (G3 38460).
# --modules-only skips the dmslice binary and ext4 image for offline module ABI checks.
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
TARGET=""
MODULES_ONLY=0
LABEL="u:object_r:system_file:s0"

usage() { sed -n '2,/^set -/p' "$0" | sed 's/^# \{0,1\}//; /^set -/d'; exit "${1:-0}"; }

while [ $# -gt 0 ]; do
	case "$1" in
		--out) OUT="$2"; shift 2;;
		--vermagic) VERMAGIC="$2"; shift 2;;
		--stock-ko) STOCK_KO="$2"; shift 2;;
		--target) TARGET="$2"; shift 2;;
		--modules-only) MODULES_ONLY=1; shift;;
		-h|--help) usage 0;;
		*) echo "unknown argument: $1" >&2; usage 2;;
	esac
done

CC=${CC:-clang}
CC_DEVICE=${CC_DEVICE:-aarch64-linux-android28-clang}
MKE2FS=${MKE2FS:-mke2fs}
DEBUGFS=${DEBUGFS:-debugfs}
READELF_WAS_SET=0
if [ "${READELF+x}" = "x" ]; then READELF_WAS_SET=1; fi
READELF=${READELF:-llvm-readelf}
READELF_OK=0
if command -v "$READELF" >/dev/null 2>&1; then READELF_OK=1; fi
if [ "$READELF_OK" -eq 0 ]; then
	if [ "$READELF_WAS_SET" -eq 1 ] || [ -n "$STOCK_KO" ]; then
		echo "READELF tool not found: $READELF" >&2
		exit 2
	fi
fi

# Keep aligned with tools/root/target_profiles.py (vermagics from the archived kheaders.ko).
case "$TARGET" in
	"") ;;
	n3-0900) TARGET_VERMAGIC="5.4.123-rt59-g9f5c230d0af7-ab29024 SMP preempt_rt mod_unload aarch64";;
	n3-1000) TARGET_VERMAGIC="5.4.123-rt59-g9f5c230d0af7-ab32056 SMP preempt_rt mod_unload aarch64";;
	n3-1100) TARGET_VERMAGIC="5.4.123-rt59-g9f5c230d0af7-ab35808 SMP preempt_rt mod_unload aarch64";;
	n3-1300) TARGET_VERMAGIC="5.4.123-rt59-g4d0cc6697013-ab38448 SMP preempt_rt mod_unload aarch64";;
	g3-1400) TARGET_VERMAGIC="5.4.123-rt59-g9f5c230d0af7-ab32055 SMP preempt_rt mod_unload aarch64";;
	g3-1600) TARGET_VERMAGIC="5.4.123-rt59-g4d0cc6697013-ab38460 SMP preempt_rt mod_unload aarch64";;
	*) echo "unknown target: $TARGET (use n3-0900, n3-1000, n3-1100, n3-1300, g3-1400 or g3-1600)" >&2; exit 2;;
esac
if [ -n "$TARGET" ]; then
	if [ -n "$VERMAGIC" ] && [ "$VERMAGIC" != "$TARGET_VERMAGIC" ]; then
		echo "--vermagic does not match --target $TARGET" >&2
		exit 2
	fi
	if [ -n "$STOCK_KO" ]; then
		STOCK_VERMAGIC=$("$READELF" -p .modinfo "$STOCK_KO" | sed -n 's/.*vermagic=//p' | head -1)
		if [ "$STOCK_VERMAGIC" != "$TARGET_VERMAGIC" ]; then
			echo "--stock-ko vermagic does not match --target $TARGET" >&2
			exit 2
		fi
	fi
	VERMAGIC="$TARGET_VERMAGIC"
fi

if [ -z "$VERMAGIC" ] && [ -n "$STOCK_KO" ]; then
	VERMAGIC=$("$READELF" -p .modinfo "$STOCK_KO" | sed -n 's/.*vermagic=//p' | head -1)
fi
[ -n "$VERMAGIC" ] || { echo "need --target, --vermagic or --stock-ko (see --help)" >&2; exit 2; }

mkdir -p "$OUT"

if [ "$MODULES_ONLY" -eq 0 ]; then
	echo "[1/3] n3_selinux_dmslice"
	"$CC_DEVICE" -O2 -static -s -o "$OUT/n3_selinux_dmslice" "$HERE/n3_selinux_dmslice.c"
fi

echo "[2/3] modules (vermagic: $VERMAGIC)"
# Freestanding object files: no kernel headers, no libc, x18 left to the kernel,
# and no outline-atomic helper calls.
modflags="-c -O2 -ffreestanding -fno-builtin -fno-pic -mno-outline-atomics -mgeneral-regs-only -ffixed-x18 \
	-fno-stack-protector -fno-common -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-addrsig"
"$CC" --target=aarch64-linux-gnu $modflags -DENFORCE_VAL='"0"' -DVERMAGIC="\"$VERMAGIC\"" \
	-o "$OUT/n3_selinux_permissive.ko" "$HERE/n3_selinux_mod.c"
"$CC" --target=aarch64-linux-gnu $modflags -DENFORCE_VAL='"1"' -DVERMAGIC="\"$VERMAGIC\"" \
	-o "$OUT/n3_selinux_enforcing.ko" "$HERE/n3_selinux_mod.c"

# Verify the emitted vermagic when a readelf tool is available (or required
# for --stock-ko above).
if [ "$READELF_OK" -eq 1 ]; then
	for ko in n3_selinux_permissive.ko n3_selinux_enforcing.ko; do
		got=$("$READELF" -p .modinfo "$OUT/$ko" | sed -n 's/.*vermagic=//p' | head -1)
		[ "$got" = "$VERMAGIC" ] || {
			echo "built $ko vermagic mismatch: $got" >&2
			exit 1
		}
	done
fi

if [ "$MODULES_ONLY" -eq 1 ]; then
	echo "done: $OUT (modules only; skipped dmslice and ext4 image)"
	exit 0
fi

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
