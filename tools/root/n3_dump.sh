#!/usr/bin/env bash
# n3_dump.sh — dump internal eMMC partitions of DJI Goggles N3 (e3t_zv300) to
# one raw image per partition.
#
# Read-only on the device. Dry-run by default; --yes is required to write files.
# Uses chunked `adb exec-out dd` transfers with a per-chunk timeout and retries,
# because a single large adb exec-out stream can stall on the N3 ADB PTY.
#
# Usage:
#   tools/root/n3_dump.sh --list
#   tools/root/n3_dump.sh --name system_2 --out ./n3-dump --yes
#   tools/root/n3_dump.sh --out ./n3-dump --yes          # all 26 targets
#
# Options:
#   --list            list all partitions (live sizes when adb is connected) and exit
#   --name NAME       dump one partition (GPT by-name name, or boot0/boot1)
#   --out DIR         output directory (default: ./n3-dump)
#   --serial SERIAL   adb device serial (adb -s SERIAL)
#   --chunk-mib N     transfer chunk size in MiB (default: 64)
#   --timeout SEC     per-chunk timeout in seconds (default: 120)
#   --retries N       attempts per chunk (default: 3)
#   --yes             actually perform the capture and write files
#   -h, --help        show this help
#
# Outputs in DIR: <name>.img for each captured partition, partition_index.txt,
# and SHA256SUMS. Full capture and --list enumerate live /dev/block/by-name
# entries, so partitions not in the built-in table are still listed, dumped and
# indexed with fallback metadata. Existing images whose size matches the live
# partition are skipped, so an interrupted run can be resumed. Partitions are
# read with root ADB; on N3 fw 0900 raw block reads need SELinux Permissive (see
# findings/root-and-security/selinux-and-injection.md) or an equivalent
# dji_services transport.
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)

GPT_NAMES=(
  gpt env panic factory cali meta_raw scp scp_2 tos tos_2
  normal normal_2 system system_2 vendor vendor_2
  factory_raw cali_raw1 cali_raw2 cache blackbox userdata upgrade media
)
BOOT_NAMES=(mmcblk0boot0 mmcblk0boot1)
ALL_NAMES=("${GPT_NAMES[@]}" "${BOOT_NAMES[@]}")

LIST_ONLY=0
NAME=""
OUT="./n3-dump"
SERIAL=""
CHUNK_MIB=64
CHUNK_TIMEOUT=120
RETRIES=3
YES=0

die() { echo "error: $*" >&2; exit 2; }

usage() {
  sed -n '2,/^set -/p' "$0" | sed 's/^# \{0,1\}//; /^set -/d'
  exit "${1:-0}"
}

while [ $# -gt 0 ]; do
  case "$1" in
    --list) LIST_ONLY=1; shift;;
    --name)
      [ $# -ge 2 ] || die "--name needs a partition name"
      NAME=$2; shift 2;;
    --out)
      [ $# -ge 2 ] || die "--out needs a directory"
      OUT=$2; shift 2;;
    --serial)
      [ $# -ge 2 ] || die "--serial needs an adb serial"
      SERIAL=$2; shift 2;;
    --chunk-mib)
      [ $# -ge 2 ] || die "--chunk-mib needs a number"
      CHUNK_MIB=$2; shift 2;;
    --timeout)
      [ $# -ge 2 ] || die "--timeout needs seconds"
      CHUNK_TIMEOUT=$2; shift 2;;
    --retries)
      [ $# -ge 2 ] || die "--retries needs a number"
      RETRIES=$2; shift 2;;
    --yes) YES=1; shift;;
    -h|--help) usage 0;;
    *) die "unknown argument: $1 (see --help)";;
  esac
done

case "$CHUNK_MIB" in ''|*[!0-9]*) die "--chunk-mib must be a positive integer";; esac
case "$CHUNK_TIMEOUT" in ''|*[!0-9]*) die "--timeout must be a positive integer";; esac
case "$RETRIES" in ''|*[!0-9]*) die "--retries must be a positive integer";; esac
[ "$CHUNK_MIB" -ge 1 ] || die "--chunk-mib must be >= 1"
[ "$CHUNK_TIMEOUT" -ge 1 ] || die "--timeout must be >= 1"
[ "$RETRIES" -ge 1 ] || die "--retries must be >= 1"

case "$NAME" in
  boot0) NAME=mmcblk0boot0;;
  boot1) NAME=mmcblk0boot1;;
esac

ADB=(adb)
[ -n "$SERIAL" ] && ADB+=(-s "$SERIAL")

TABLE_FILE=""
cleanup() {
  [ -n "${TABLE_FILE:-}" ] && rm -f "$TABLE_FILE"
  [ -n "${OUT:-}" ] && rm -f "$OUT"/*.img.part 2>/dev/null || true
}
trap cleanup EXIT

file_size() {
  if stat -c %s "$1" >/dev/null 2>&1; then stat -c %s "$1"; else stat -f %z "$1"; fi
}

sha256_path() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1"
  else
    shasum -a 256 "$1"
  fi
}

human_size() {
  awk -v b="$1" 'BEGIN {
    if (b >= 1073741824) printf "%.2f GiB", b / 1073741824;
    else if (b >= 1048576) printf "%.2f MiB", b / 1048576;
    else printf "%.0f B", b;
  }'
}

part_kind() {
  case "$1" in
    gpt) echo "raw (GPT)";;
    env) echo "raw (UNR0 KV)";;
    panic) echo "raw (kpanic dump)";;
    factory) echo "ext4 (/factory_data)";;
    cali) echo "ext4 (/cali)";;
    meta_raw) echo "raw";;
    scp|scp_2|tos|tos_2|normal|normal_2) echo "raw (PRAK/TBIE)";;
    system|system_2|vendor|vendor_2) echo "raw ext4 image";;
    factory_raw|cali_raw1|cali_raw2) echo "raw (UNR0)";;
    cache) echo "ext4 (/cache)";;
    blackbox) echo "ext4 (/blackbox)";;
    userdata) echo "ext4 (/data)";;
    upgrade) echo "ext4 (/blackbox/upgrade)";;
    media) echo "exFAT";;
    mmcblk0boot0|mmcblk0boot1) echo "raw (LK/TOS)";;
    *) echo "unknown";;
  esac
}

ACTIVE_SLOT=""   # 1, 2, or empty when unknown
DEVICE_FW=""

# The running slot is the one /vendor is mounted from (/system is behind dm-0).
detect_slot() {
  local active
  active=$("${ADB[@]}" shell 'd=$(grep " /vendor " /proc/mounts | head -n 1); d=${d%% *}; for n in vendor vendor_2; do [ -n "$d" ] && [ "$(readlink -f /dev/block/by-name/$n)" = "$(readlink -f "$d")" ] && echo $n; done' 2>/dev/null </dev/null | tr -d '\r') || true
  case "$active" in
    vendor) ACTIVE_SLOT=1;;
    vendor_2) ACTIVE_SLOT=2;;
    *) ACTIVE_SLOT="";;
  esac
  DEVICE_FW=$("${ADB[@]}" shell 'getprop dji.prop.external_version' 2>/dev/null </dev/null | tr -d '\r\n') || true
}

slot_line() {
  if [ -n "$ACTIVE_SLOT" ]; then
    echo "Active A/B slot: $ACTIVE_SLOT (the one /vendor is mounted from), firmware ${DEVICE_FW:-unknown}"
  else
    echo "Active A/B slot: unknown (could not be read from the goggles)"
  fi
}

# What a partition's row says about its slot; nothing when the active slot is unknown.
slot_note() {
  local slot
  [ -n "$ACTIVE_SLOT" ] || return 0
  case "$1" in
    scp|tos|normal|system|vendor) slot=1;;
    scp_2|tos_2|normal_2|system_2|vendor_2) slot=2;;
    *) return 0;;
  esac
  if [ "$slot" = "$ACTIVE_SLOT" ]; then echo " (active, fw ${DEVICE_FW:-unknown})"; else echo " (inactive)"; fi
}

part_desc() {
  case "$1" in
    gpt) echo "GPT table / partition metadata backup area";;
    env) echo "Dual-copy UNR0 KV store: A/B slot state, boot mode, crash counters, OTA range SHA-1s";;
    panic) echo "Kernel-panic / kexec crash dump sink";;
    factory) echo "Factory provisioning/config data (mostly empty)";;
    cali) echo "Sensor/IMU/optical calibration, diopter/ALPS, SDR NVRAM (/cali/sdr/nvram)";;
    meta_raw) echo "Opaque factory/metadata mirror; no known consumer - preserve as-is";;
    scp) echo "A/B slot 1: System Control Processor firmware";;
    scp_2) echo "A/B slot 2: System Control Processor firmware";;
    tos) echo "A/B slot 1: Trusty OS / TEE secure-world image";;
    tos_2) echo "A/B slot 2: Trusty OS / TEE secure-world image";;
    normal) echo "A/B slot 1: boot/kernel image, encrypted DJI IM*H/TBIE container";;
    normal_2) echo "A/B slot 2: boot/kernel image, encrypted DJI IM*H/TBIE container";;
    system) echo "A/B slot 1: Android /system ext4 image";;
    system_2) echo "A/B slot 2: Android /system ext4 image";;
    vendor) echo "A/B slot 1: /vendor ext4 image";;
    vendor_2) echo "A/B slot 2: /vendor ext4 image";;
    factory_raw) echo "Raw/UNR0 factory calibration or provisioning data";;
    cali_raw1) echo "Raw calibration mirror (UNR0); rewritten at runtime";;
    cali_raw2) echo "Raw calibration mirror / backup copy";;
    cache) echo "OTA staging, bootarea.img, recovery command/log, upgrade temp";;
    blackbox) echo "Large log/telemetry store: system logs, crash/kpanic traces, DJI blackbox data";;
    userdata) echo "Android/DJI app data, /data/dji, configs, caches, /data/local/tmp";;
    upgrade) echo "OTA/upgrade staging and logs";;
    media) echo "Built-in eMMC media for background DVR clips (InternalStorage)";;
    mmcblk0boot0) echo "Hardware boot partition A: LK bootloader/TOS copy, outside GPT";;
    mmcblk0boot1) echo "Hardware boot partition B: LK bootloader/TOS copy, outside GPT";;
    *) echo "Discovered by-name partition; classify offline";;
  esac
}

gpt_index() {
  local i=1 n
  for n in "${GPT_NAMES[@]}"; do
    if [ "$n" = "$1" ]; then echo "p$i"; return 0; fi
    i=$((i + 1))
  done
  return 1
}

name_is_safe() {
  case "$1" in
    ''|.|..) return 1;;
    *[!A-Za-z0-9._-]*) return 1;;
  esac
  return 0
}

adb_device_ready() {
  command -v adb >/dev/null 2>&1 || return 1
  [ "$("${ADB[@]}" get-state 2>/dev/null | tr -d '\r')" = "device" ]
}

collect_device_table() {
  local remote
  remote="for p in /dev/block/by-name/*; do [ -e \"\$p\" ] || continue; n=\${p##*/}; t=\$(readlink \"\$p\" 2>/dev/null); b=\${t##*/}; s=\$(cat /sys/class/block/\$b/size 2>/dev/null); printf '%s|%s|%s\\n' \"\$n\" \"\$p\" \"\$s\"; done; for b in ${BOOT_NAMES[*]}; do s=\$(cat /sys/class/block/\$b/size 2>/dev/null); printf '%s|%s|%s\\n' \"\$b\" \"/dev/block/\$b\" \"\$s\"; done"
  "${ADB[@]}" shell "$remote" | tr -d '\r' | grep -v '^$'
}

lookup_field() { # name field(1|2|3) [table_file]
  local tf=${3:-$TABLE_FILE}
  awk -F'|' -v n="$1" -v f="$2" '$1 == n { print $f; exit }' "$tf"
}

list_partitions() {
  local have_dev=0 n sectors bytes sz pnum
  if adb_device_ready; then
    have_dev=1
    TABLE_FILE=$(mktemp "${TMPDIR:-/tmp}/n3_dump.XXXXXX")
    collect_device_table > "$TABLE_FILE" || true
    detect_slot
  fi
  printf '%-5s %-14s %-12s %-24s %s\n' "#" "NAME" "SIZE" "RAW/FILESYSTEM" "DESCRIPTION"
  printf '%-5s %-14s %-12s %-24s %s\n' "---" "------------" "----------" "----------------------" "----------------------------------------"
  if [ "$have_dev" = 1 ]; then
    while IFS='|' read -r n _ sectors; do
      [ -n "$n" ] || continue
      if [ -n "$sectors" ]; then bytes=$((sectors * 512)); sz=$(human_size "$bytes"); else sz="?"; fi
      if pnum=$(gpt_index "$n"); then :; else pnum="-"; fi
      printf '%-5s %-14s %-12s %-24s %s\n' "$pnum" "$n" "$sz" "$(part_kind "$n")" "$(part_desc "$n")$(slot_note "$n")"
    done < "$TABLE_FILE"
    echo
    slot_line
  else
    for n in "${GPT_NAMES[@]}"; do
      if pnum=$(gpt_index "$n"); then :; else pnum="-"; fi
      printf '%-5s %-14s %-12s %-24s %s\n' "$pnum" "$n" "?" "$(part_kind "$n")" "$(part_desc "$n")$(slot_note "$n")"
    done
    for n in "${BOOT_NAMES[@]}"; do
      printf '%-5s %-14s %-12s %-24s %s\n' "-" "$n" "?" "$(part_kind "$n")" "$(part_desc "$n")$(slot_note "$n")"
    done
    echo
    echo "note: adb device not connected; sizes unavailable (known names/descriptions are static)"
  fi
}

if [ "$LIST_ONLY" = 1 ]; then
  list_partitions
  exit 0
fi

if [ -n "$NAME" ]; then
  name_is_safe "$NAME" || die "invalid partition name: $NAME"
  TARGETS=("$NAME")
else
  TARGETS=("${ALL_NAMES[@]}")
fi

if [ "$YES" != 1 ]; then
  echo "DRY RUN — nothing will be written."
  echo "Output directory: $OUT"
  if [ -n "$NAME" ]; then
    echo "Targets: 1 partition(s)"
  else
    echo "Targets: all live /dev/block/by-name partitions + boot0/boot1 (${#TARGETS[@]} known on fw 0900)"
  fi
  echo "Method: chunked adb exec-out dd (${CHUNK_MIB} MiB chunks, ${CHUNK_TIMEOUT}s timeout, ${RETRIES} retries)"
  for n in "${TARGETS[@]}"; do
    echo "  $n -> $OUT/$n.img"
  done
  if [ -z "$NAME" ]; then
    echo "  (newly discovered by-name partitions are included at --yes time)"
  fi
  echo
  echo "Add --yes to execute. Only reads block devices; existing complete images are skipped."
  exit 0
fi

command -v adb >/dev/null 2>&1 || die "adb not found"
adb_device_ready || die "no adb device connected (or wait-for-device not ready)"
id_out=$("${ADB[@]}" shell id 2>/dev/null | tr -d '\r')
case "$id_out" in
  *uid=0*) : ;;
  *) die "adb shell is not uid=0; root ADB is required (got: ${id_out:-no output})" ;;
esac

selinux_mode=$("${ADB[@]}" shell 'getenforce 2>/dev/null' 2>/dev/null | tr -d '\r\n')
if [ "$selinux_mode" != "Permissive" ]; then
  echo "warning: getenforce returned '${selinux_mode:-unknown}' (not Permissive)." >&2
  echo "         On N3 fw 0900 raw block reads by su need Permissive; otherwise chunk reads will fail." >&2
fi

detect_slot
slot_line
[ -n "$ACTIVE_SLOT" ] || echo "warning: the index will not say which slot is active" >&2

mkdir -p "$OUT"

TABLE_FILE=$(mktemp "${TMPDIR:-/tmp}/n3_dump.XXXXXX")
collect_device_table > "$TABLE_FILE" || die "failed to query partition table from device"

if [ -n "$NAME" ]; then
  TARGETS=("$NAME")
else
  TARGETS=()
  while IFS='|' read -r n _; do
    [ -n "$n" ] && TARGETS+=("$n")
  done < "$TABLE_FILE"
  [ "${#TARGETS[@]}" -gt 0 ] || die "no partitions found under /dev/block/by-name"
fi
for n in "${TARGETS[@]}"; do
  name_is_safe "$n" || die "unsafe partition name from device: $n"
done

# Resolve device paths, expected sizes, and output paths up front.
DEVICES=()
SECTORS=()
EXPECTED=()
OUTFILES=()
NEED_BYTES=0
for n in "${TARGETS[@]}"; do
  dev=$(lookup_field "$n" 2)
  sectors=$(lookup_field "$n" 3)
  [ -n "$dev" ] && [ -n "$sectors" ] || die "partition not found or unreadable on device: $n"
  expected=$((sectors * 512))
  outfile="$OUT/$n.img"
  if [ -f "$outfile" ] && [ "$(file_size "$outfile")" = "$expected" ]; then
    :
  else
    NEED_BYTES=$((NEED_BYTES + expected))
  fi
  DEVICES+=("$dev")
  SECTORS+=("$sectors")
  EXPECTED+=("$expected")
  OUTFILES+=("$outfile")
done

avail_kb=$(df -Pk "$OUT" | awk 'NR==2 { print $4 }')
[ -n "$avail_kb" ] || die "cannot determine free space in $OUT"
avail_bytes=$((avail_kb * 1024))
needed_with_slack=$((NEED_BYTES + CHUNK_MIB * 1048576))
if [ "$needed_with_slack" -gt "$avail_bytes" ]; then
  die "not enough free space in $OUT: need ~$((needed_with_slack / 1048576)) MiB, available $((avail_bytes / 1048576)) MiB"
fi

TIMEOUT_BIN=""
if command -v timeout >/dev/null 2>&1; then TIMEOUT_BIN="timeout"
elif command -v gtimeout >/dev/null 2>&1; then TIMEOUT_BIN="gtimeout"
fi
PERL_BIN=""
if [ -z "$TIMEOUT_BIN" ] && command -v perl >/dev/null 2>&1; then PERL_BIN="perl"; fi
if [ -z "$TIMEOUT_BIN" ] && [ -z "$PERL_BIN" ]; then
  echo "warning: neither timeout/gtimeout nor perl found; chunks run without a timeout" >&2
fi

run_chunk() { # timeout, device-side dd command, destination partial file
  local t=$1 cmd=$2 dest=$3
  if [ -n "$TIMEOUT_BIN" ]; then
    "$TIMEOUT_BIN" "$t" "${ADB[@]}" exec-out "$cmd" > "$dest"
  elif [ -n "$PERL_BIN" ]; then
    "$PERL_BIN" -e 'alarm shift; exec @ARGV' "$t" "${ADB[@]}" exec-out "$cmd" > "$dest"
  else
    "${ADB[@]}" exec-out "$cmd" > "$dest"
  fi
}

capture_one() { # name, device, expected_bytes, outfile
  local name=$1 dev=$2 expected=$3 out=$4
  local offset=0 remain count want bs skip ok attempt got cur tmp

  if [ -f "$out" ] && [ "$(file_size "$out")" = "$expected" ]; then
    echo "[$(date +%T)] already complete: $name ($expected bytes)"
    return 0
  fi

  rm -f "$out" "$out.part"
  echo "[$(date +%T)] capturing $name ($expected bytes)"
  : > "$out"
  while [ "$offset" -lt "$expected" ]; do
    remain=$((expected - offset))
    if [ "$remain" -ge 1048576 ]; then
      count=$((remain / 1048576))
      [ "$count" -gt "$CHUNK_MIB" ] && count=$CHUNK_MIB
      bs=1048576
      skip=$((offset / 1048576))
      want=$((count * bs))
    else
      # Partition sizes are sector-aligned; handle the final sub-MiB tail with 512 B sectors.
      bs=512
      skip=$((offset / 512))
      count=$((remain / 512))
      want=$((count * bs))
      if [ "$want" -ne "$remain" ]; then
        rm -f "$out" "$out.part"
        echo "error: $name size is not 512-byte aligned (remain=$remain)" >&2
        return 1
      fi
    fi
    ok=0
    attempt=1
    while [ "$attempt" -le "$RETRIES" ]; do
      tmp="$out.part"
      rm -f "$tmp"
      if run_chunk "$CHUNK_TIMEOUT" "dd if=$dev bs=$bs skip=$skip count=$count 2>/dev/null" "$tmp"; then
        got=$(file_size "$tmp")
        if [ "$got" = "$want" ]; then
          ok=1
          break
        fi
        echo "[$(date +%T)] short chunk $name offset=$offset attempt=$attempt got=$got want=$want" >&2
      else
        echo "[$(date +%T)] chunk timeout/error $name offset=$offset attempt=$attempt (bs=$bs skip=$skip count=$count)" >&2
      fi
      attempt=$((attempt + 1))
      [ "$attempt" -le "$RETRIES" ] && sleep 1
    done
    if [ "$ok" != 1 ]; then
      rm -f "$out" "$out.part"
      echo "error: failed to capture $name at offset $offset after $RETRIES attempts" >&2
      return 1
    fi
    cat "$tmp" >> "$out"
    rm -f "$tmp"
    offset=$((offset + want))
    printf '[%s]   %s %d/%d bytes\n' "$(date +%T)" "$name" "$offset" "$expected"
  done
  cur=$(file_size "$out")
  if [ "$cur" != "$expected" ]; then
    echo "error: $name size mismatch: got $cur expected $expected" >&2
    return 1
  fi
  echo "[$(date +%T)] ok $name ($cur bytes)"
}

for ((i = 0; i < ${#TARGETS[@]}; i++)); do
  capture_one "${TARGETS[$i]}" "${DEVICES[$i]}" "${EXPECTED[$i]}" "${OUTFILES[$i]}"
done

# Rebuild index and checksum manifest over whatever images are present in OUT.
index_row() {
  local n=$1 outfile="$OUT/$1.img" bytes sz pnum
  [ -f "$outfile" ] || return 0
  bytes=$(file_size "$outfile"); sz=$(human_size "$bytes")
  if pnum=$(gpt_index "$n"); then :; else pnum="-"; fi
  printf '%-5s %-14s %-12s %-24s %s\n' "$pnum" "$n" "$sz" "$(part_kind "$n")" "$(part_desc "$n")$(slot_note "$n")"
}

write_index() {
  local idx="$OUT/partition_index.txt" devname n f tmp
  devname=$("${ADB[@]}" shell 'getprop ro.product.device' 2>/dev/null | tr -d '\r\n')
  tmp="$idx.tmp"
  {
    echo "DJI Goggles N3 partition dump index"
    echo "device=${devname:-unknown} firmware=${DEVICE_FW:-unknown} captured=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "Each row corresponds to <name>.img in this directory; SHA256SUMS lists checksums."
    slot_line
    echo
    printf '%-5s %-14s %-12s %-24s %s\n' "#" "NAME" "SIZE" "RAW/FILESYSTEM" "DESCRIPTION"
    printf '%-5s %-14s %-12s %-24s %s\n' "---" "------------" "----------" "----------------------" "----------------------------------------"
    for n in "${GPT_NAMES[@]}"; do
      index_row "$n"
    done
    for f in "$OUT"/*.img; do
      [ -f "$f" ] || continue
      n=${f##*/}; n=${n%.img}
      if gpt_index "$n" >/dev/null 2>&1; then continue; fi
      case "$n" in mmcblk0boot0|mmcblk0boot1) continue;; esac
      index_row "$n"
    done
    for n in "${BOOT_NAMES[@]}"; do
      index_row "$n"
    done
    echo
    echo "Capture notes:"
    echo "- read-only: adb exec-out dd in bounded chunks with per-chunk timeout/retries"
    echo "- each image is verified against the live sysfs partition size"
    echo "- live rw partitions are point-in-time snapshots"
    echo "- raw system/system_2 images contain ext4 plus any appended dm-verity metadata; mount ro with -o loop,noload"
  } > "$tmp"
  mv "$tmp" "$idx"
}

write_checksums() {
  local sums="$OUT/SHA256SUMS" tmp="$OUT/SHA256SUMS.tmp" f n
  : > "$tmp"
  for f in "$OUT"/*.img; do
    [ -f "$f" ] || continue
    n=${f##*/}
    (cd "$OUT" && sha256_path "$n") >> "$tmp"
  done
  mv "$tmp" "$sums"
}

write_index
write_checksums

echo "[$(date +%T)] done: ${#TARGETS[@]} target(s) in $OUT"
echo "  index: $OUT/partition_index.txt"
echo "  sums:  $OUT/SHA256SUMS"
