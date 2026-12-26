#!/system/bin/sh
# n3_1100_update.sh - corrected manual N3 01.00.1100 updater script.
#
# Live-validated on 2026-12-26 (slot 2/1300 -> inactive slot 1/1100, Path A):
# rc=0, target slot1 active/bootable, EXT_CSD 0x48, panic restored. The live
# run used the "$BUSYBOX" awk change below because the dji_services shell lacks
# a standalone awk. Re-run only after explicit approval,
# fresh verified backups (env, boot0/boot1, panic, vendor/vendor_2) and the
# Stage 0-2 preflight in findings/root-and-security/phase6-offline-targets.md.
#
# This is the host-tested correction for the archived n3-1100-prep/
# manualupdate1100.sh. It keeps the same panic-mounted update-binary path used
# live for 1300, but adds:
#   - --yes gate; strict slot_suffix=1|2 and boot_partition{1,2}.slot identity checks;
#   - canonical readlink check for all five mirror/*_2 targets
#     (system, vendor, normal, tos, scp) against the inactive by-name slot;
#   - booted-slot / EXT_CSD PARTITION_CONFIG preflight (0x48 on slot 1, 0x50 on slot 2);
#   - env preflight: boot.mode=none, force_ota=no, counters 0, slot_switched absent,
#     current slot active/bootable/successful=1, target slot active=0;
#   - SHA-256 + size verification of the 1100 OTA ZIP and 8 MiB update-binary image,
#     16 MiB panic backup (and equality with the current panic partition);
#   - target slot pre-marked bootable/successful=0 before any write;
#   - EXIT trap that always unmounts, restores panic byte-identically and verifies
#     SHA-256, restores both boot force_ro=1 and verifies readback;
#   - post-update env readback, mmc_utils rc check and EXT_CSD readback;
#   - done marker written with the real exit status on every path.
#
# Usage on device (root / dji_services, after backups and preflight):
#   sh /data/dji/manualupdate1100.sh --yes
# Host tests set ODJI_DEV_ROOT to a mocked tree and ODJI_BUSYBOX/ODJI_UNRD/
# ODJI_MMC_UTILS to mocked tools; no device or update code is executed here.

set -u

if [ "${1:-}" != "--yes" ]; then
	echo "refusing: pass --yes only after backups and Stage 0-2 preflight" >&2
	exit 2
fi

DEV=${ODJI_DEV_ROOT:-}
BUSYBOX=${ODJI_BUSYBOX:-$DEV/system/xbin/busybox}
UNRD=${ODJI_UNRD:-$DEV/system/bin/unrd}
MMC_UTILS=${ODJI_MMC_UTILS:-$DEV/system/xbin/mmc_utils}

LOG=${DEV}/data/local/tmp/odji_manual_update1100.log
STATUS_LOG=${DEV}/data/local/tmp/odji_manual_status1100.log
DONE=${DEV}/data/local/tmp/odji_manual_update1100_done
PANIC=${DEV}/dev/block/by-name/panic
BAK=${DEV}/data/dji/panic_orig.img
OTA=${DEV}/data/odji_1100_ota.zip
IMAGE=${DEV}/data/dji/odji_ota.img
MNT=${DEV}/dev/odji_mnt
MMC_DEV=${DEV}/dev/block/mmcblk0
BOOT0_RO=${DEV}/sys/block/mmcblk0boot0/force_ro
BOOT1_RO=${DEV}/sys/block/mmcblk0boot1/force_ro

OTA_SIZE=223250405
OTA_SHA256=c40895cfe999b4a621c7891a46b322f4226d8eb83e546899131076480ef4640d
IMAGE_SIZE=8388608
IMAGE_SHA256=3b15dbcacde4aa655430254473813ea0a14b7ddcb16f0e776f823960952ccfd0
PANIC_SIZE=16777216

mkdir -p "${DEV}/data/local/tmp" 2>/dev/null || true
exec >"$LOG" 2>&1
echo "=== START $(date)"
id 2>&1 || true
cat /proc/self/attr/current 2>&1 || true
echo
rm -f "${DEV}"/blackbox/system/sys_perf/*/ktop.log.*manualupdate1100.sh* 2>/dev/null || true
rm -f "${DEV}"/blackbox/system/sys_perf/*/ktop.log.*n3_1100_update.sh* 2>/dev/null || true

rc=0
mounted=0
panic_touched=0
force_ro_touched=0
want_sha=""

note_rc() {
	if [ "$rc" = "0" ]; then
		rc=$1
	fi
}

abort() {
	code=$1
	shift
	note_rc "$code"
	echo "=== ABORT rc=$rc: $*"
	exit "$rc"
}

get_unrd() {
	"$UNRD" 2>/dev/null | tr -d '\000' | "$BUSYBOX" awk -v k="$1" '$1==k {print $2; exit}'
}

show_unrd_filtered() {
	"$UNRD" 2>/dev/null | tr -d '\000' | grep -E '^boot\.mode|^slot_[12]\.status|^force_ota|^crash_counter|^boot_partition' || true
}

set_env_checked() {
	key=$1
	want=$2
	if ! "$UNRD" -s "$key" "$want" >/dev/null 2>&1; then
		echo "unrd -s failed: $key $want"
		return 1
	fi
	got=$(get_unrd "$key")
	if [ "$got" != "$want" ]; then
		echo "env readback mismatch: $key expected=$want got=$got"
		return 1
	fi
	echo "env set: $key=$got"
	return 0
}

read_extcsd_cfg() {
	"$MMC_UTILS" extcsd read "$MMC_DEV" 2>/dev/null | grep -i 'PARTITION_CONFIG' | head -1 | \
		sed -n 's/.*\(0[xX][0-9a-fA-F][0-9a-fA-F]\).*/\1/p' | head -1 | tr 'A-F' 'a-f'
}

rollback_to_current_slot() {
	echo "=== post-step failure; attempting env/bootpart rollback to slot $cur"
	"$UNRD" -s "slot_${target}.status_bootable" 0 >/dev/null 2>&1 || true
	"$UNRD" -s "slot_${target}.status_successful" 0 >/dev/null 2>&1 || true
	"$UNRD" -s "slot_${target}.status_active" 0 >/dev/null 2>&1 || true
	"$UNRD" -s "slot_${cur}.status_active" 1 >/dev/null 2>&1 || true
	"$MMC_UTILS" bootpart enable "$cur" 1 "$MMC_DEV" >/dev/null 2>&1 || true
	echo "rollback_extcsd=$(read_extcsd_cfg)"
}

restore_panic() {
	panic_touched=0
	echo "=== restoring panic $(date)"
	"$BUSYBOX" dd if="$BAK" of="$PANIC" bs=4096 count=4096 2>&1 | tail -2
	"$BUSYBOX" sync
	got=$("$BUSYBOX" sha256sum "$PANIC" 2>/dev/null | "$BUSYBOX" awk '{print $1}')
	echo "panic_sha256_after=$got"
	if [ -n "$want_sha" ] && [ "$got" != "$want_sha" ]; then
		echo "PANIC_SHA_MISMATCH expected=$want_sha got=$got"
		note_rc 14
	fi
}

restore_force_ro() {
	force_ro_touched=0
	ok=1
	echo 1 >"$BOOT0_RO" 2>/dev/null || ok=0
	echo 1 >"$BOOT1_RO" 2>/dev/null || ok=0
	a=$(cat "$BOOT0_RO" 2>/dev/null)
	b=$(cat "$BOOT1_RO" 2>/dev/null)
	echo "force_ro_after=$a/$b"
	if [ "$ok" != "1" ] || [ "$a" != "1" ] || [ "$b" != "1" ]; then
		echo "FORCE_RO_RESTORE_FAILED boot0=$a boot1=$b"
		note_rc 15
	fi
}

cleanup_carrier() {
	if [ "$mounted" = "1" ]; then
		if ! umount "$MNT" 2>&1; then
			note_rc 11
		fi
		mounted=0
	fi
	rmdir "$MNT" 2>/dev/null || true
	if [ "$panic_touched" = "1" ]; then
		restore_panic
	fi
	if [ "$force_ro_touched" = "1" ]; then
		restore_force_ro
	fi
}

finalize() {
	trap - EXIT
	set +e
	cleanup_carrier
	echo "=== env final"
	if [ -x "$UNRD" ]; then
		show_unrd_filtered
	fi
	echo "=== END $(date) rc=$rc"
	chmod 666 "$LOG" "$STATUS_LOG" 2>/dev/null || true
	echo "$rc" >"$DONE" 2>/dev/null || true
	chmod 666 "$DONE" 2>/dev/null || true
	exit "$rc"
}
trap finalize EXIT

[ -x "$BUSYBOX" ] || abort 16 "missing busybox: $BUSYBOX"
[ -x "$UNRD" ] || abort 16 "missing unrd: $UNRD"
[ -x "$MMC_UTILS" ] || abort 16 "missing mmc_utils: $MMC_UTILS"

cur=$(cat "${DEV}/proc/cmdline" 2>/dev/null | tr ' ' '\n' | sed -n 's/^androidboot.slot_suffix=//p' | head -1)
case "$cur" in
	1) target=2; want_cfg=0x50; cur_cfg_want=0x48 ;;
	2) target=1; want_cfg=0x48; cur_cfg_want=0x50 ;;
	*) abort 12 "unknown androidboot.slot_suffix='$cur' (expected 1 or 2)" ;;
esac
echo "=== current_slot=$cur target_slot=$target cur_cfg=$cur_cfg_want want_cfg=$want_cfg"

if [ "$cur" = "1" ]; then
	target_suffix="_2"
else
	target_suffix=""
fi
for part in system vendor normal tos scp; do
	want_path="${DEV}/dev/block/by-name/${part}${target_suffix}"
	mir_path="${DEV}/dev/block/mirror/${part}_2"
	want_real=$("$BUSYBOX" readlink -f "$want_path" 2>/dev/null)
	mir=$("$BUSYBOX" readlink -f "$mir_path" 2>/dev/null)
	echo "=== alias ${part}_2=$mir want=$want_real"
	if [ -z "$want_real" ] || [ "$mir" != "$want_real" ]; then
		abort 12 "mirror alias mismatch for $part (mirror=${part}_2 want=${part}${target_suffix})"
	fi
done

b1=$(get_unrd boot_partition1.slot)
b2=$(get_unrd boot_partition2.slot)
if [ "$b1" != "1" ] || [ "$b2" != "2" ]; then
	abort 16 "unexpected boot_partition bind: boot_partition1.slot=$b1 boot_partition2.slot=$b2"
fi
for key_val in \
	"boot.mode none" \
	"force_ota no" \
	"crash_counter 0" \
	"wipe_counter 0" \
	"slot_${cur}.status_active 1" \
	"slot_${cur}.status_bootable 1" \
	"slot_${cur}.status_successful 1" \
	"slot_${target}.status_active 0"; do
	key=${key_val%% *}
	want=${key_val#* }
	got=$(get_unrd "$key")
	if [ "$got" != "$want" ]; then
		abort 16 "preflight env mismatch: $key expected=$want got=$got"
	fi
done
if [ -n "$(get_unrd slot_switched)" ]; then
	abort 16 "slot_switched is present; refusing until the slot state is inspected"
fi

cur_cfg=$(read_extcsd_cfg)
if [ "$cur_cfg" != "$cur_cfg_want" ]; then
	abort 13 "EXT_CSD PARTITION_CONFIG expected $cur_cfg_want for slot $cur, got '$cur_cfg'"
fi
echo "=== EXT_CSD current PARTITION_CONFIG=$cur_cfg"

verify_file() {
	path=$1
	want_size=$2
	want_sha=$3
	label=$4
	if [ ! -f "$path" ]; then
		echo "missing $label: $path"
		return 1
	fi
	sz=$("$BUSYBOX" stat -c %s "$path" 2>/dev/null)
	if [ "$sz" != "$want_size" ]; then
		echo "$label size mismatch: expected=$want_size got=$sz"
		return 1
	fi
	got=$("$BUSYBOX" sha256sum "$path" 2>/dev/null | "$BUSYBOX" awk '{print $1}')
	if [ "$got" != "$want_sha" ]; then
		echo "$label sha256 mismatch: expected=$want_sha got=$got"
		return 1
	fi
	echo "$label ok: size=$sz sha256=$got"
	return 0
}

verify_file "$OTA" "$OTA_SIZE" "$OTA_SHA256" "OTA ZIP" || abort 10 "staging OTA verification failed"
verify_file "$IMAGE" "$IMAGE_SIZE" "$IMAGE_SHA256" "update-binary image" || abort 10 "staging image verification failed"

if [ ! -f "$BAK" ]; then
	abort 10 "missing panic backup: $BAK"
fi
bsz=$("$BUSYBOX" stat -c %s "$BAK" 2>/dev/null)
if [ "$bsz" != "$PANIC_SIZE" ]; then
	abort 10 "bad panic backup size=$bsz"
fi
want_sha=$("$BUSYBOX" sha256sum "$BAK" 2>/dev/null | "$BUSYBOX" awk '{print $1}')
if [ -z "$want_sha" ]; then
	abort 10 "could not hash panic backup"
fi
if [ ! -e "$PANIC" ]; then
	abort 10 "missing panic partition node: $PANIC"
fi
orig_sha=$("$BUSYBOX" sha256sum "$PANIC" 2>/dev/null | "$BUSYBOX" awk '{print $1}')
echo "panic_backup_sha256=$want_sha size=$bsz"
echo "panic_before_sha256=$orig_sha"
if [ "$orig_sha" != "$want_sha" ]; then
	abort 10 "panic backup SHA does not match current panic (stale backup?); refusing"
fi

echo "=== mirror listing"
ls -la "${DEV}/dev/block/mirror" 2>&1 || true
echo "=== before env"
show_unrd_filtered

set_env_checked "slot_${target}.status_bootable" 0 || abort 17 "could not pre-mark target bootable=0"
set_env_checked "slot_${target}.status_successful" 0 || abort 17 "could not pre-mark target successful=0"

rm -rf "$MNT"
mkdir -p "$MNT" || abort 11 "could not create mountpoint $MNT"
panic_touched=1
echo "=== writing update-binary image to panic $(date)"
"$BUSYBOX" dd if="$IMAGE" of="$PANIC" bs=4096 count=2048 2>&1 | tail -2
"$BUSYBOX" sync
if ! mount -t ext4 -o ro,noload,nodev,nosuid "$PANIC" "$MNT"; then
	abort 11 "mount failed"
fi
mounted=1
if [ ! -x "$MNT/update-binary" ]; then
	abort 11 "update-binary missing or not executable on mounted image"
fi
ls -lZ "$MNT/update-binary" 2>&1 || ls -l "$MNT/update-binary" 2>&1 || true

echo "=== force_ro before $(cat "$BOOT0_RO" 2>/dev/null)/$(cat "$BOOT1_RO" 2>/dev/null)"
force_ro_touched=1
echo 0 >"$BOOT0_RO" 2>/dev/null || true
echo 0 >"$BOOT1_RO" 2>/dev/null || true
ro0=$(cat "$BOOT0_RO" 2>/dev/null)
ro1=$(cat "$BOOT1_RO" 2>/dev/null)
if [ "$ro0" != "0" ] || [ "$ro1" != "0" ]; then
	abort 18 "failed to clear force_ro (boot0=$ro0 boot1=$ro1)"
fi

echo "=== running update-binary $(date)"
"$MNT/update-binary" 3 3 "$OTA" 3>"$STATUS_LOG"
upd_rc=$?
echo "=== UPDATE_BINARY_RC=$upd_rc $(date)"
echo "=== status log"
cat "$STATUS_LOG" 2>&1 || true
echo "=== env after updater"
show_unrd_filtered
echo "=== force_ro after updater $(cat "$BOOT0_RO" 2>/dev/null)/$(cat "$BOOT1_RO" 2>/dev/null)"

if [ "$upd_rc" != "0" ]; then
	note_rc "$upd_rc"
fi
cleanup_carrier
echo "=== force_ro after cleanup $(cat "$BOOT0_RO" 2>/dev/null)/$(cat "$BOOT1_RO" 2>/dev/null)"
if [ "$upd_rc" != "0" ]; then
	abort "$upd_rc" "update-binary failed"
fi
if [ "$rc" != "0" ]; then
	abort "$rc" "carrier cleanup failed after updater success"
fi

post_fail() {
	code=$1
	shift
	rollback_to_current_slot
	abort "$code" "$*"
}

set_env_checked boot.mode none || post_fail 17 "post-update boot.mode"
set_env_checked force_ota no || post_fail 17 "post-update force_ota"
set_env_checked crash_counter 0 || post_fail 17 "post-update crash_counter"
set_env_checked wipe_counter 0 || post_fail 17 "post-update wipe_counter"
set_env_checked "slot_${target}.status_active" 1 || post_fail 17 "post-update target active"
set_env_checked "slot_${target}.status_bootable" 1 || post_fail 17 "post-update target bootable"
set_env_checked "slot_${cur}.status_active" 0 || post_fail 17 "post-update old slot active"

cur_active=$(get_unrd "slot_${cur}.status_active")
cur_bootable=$(get_unrd "slot_${cur}.status_bootable")
cur_successful=$(get_unrd "slot_${cur}.status_successful")
target_successful=$(get_unrd "slot_${target}.status_successful")
echo "=== post env check old=$cur_active/$cur_bootable/$cur_successful target_successful=$target_successful"
if [ "$cur_active" != "0" ] || [ "$cur_bootable" != "1" ] || [ "$cur_successful" != "1" ]; then
	post_fail 17 "fallback slot state changed unexpectedly"
fi
if [ "$target_successful" != "0" ]; then
	post_fail 17 "target status_successful expected 0 until first boot, got $target_successful"
fi

"$MMC_UTILS" bootpart enable "$target" 1 "$MMC_DEV"
mrc=$?
echo "=== mmc_utils_rc=$mrc"
if [ "$mrc" != "0" ]; then
	post_fail 19 "mmc_utils bootpart enable failed rc=$mrc"
fi
ext_cfg=$(read_extcsd_cfg)
echo "=== EXT_CSD final PARTITION_CONFIG=$ext_cfg"
if [ "$ext_cfg" != "$want_cfg" ]; then
	post_fail 13 "EXT_CSD PARTITION_CONFIG expected $want_cfg, got '$ext_cfg'"
fi
echo "=== ready to reboot: slot $cur -> $target; target is bootable=1 successful=0 until boot_control -m"
exit "$rc"
