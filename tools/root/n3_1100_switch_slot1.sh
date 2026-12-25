#!/system/bin/sh
# n3_1100_switch_slot1.sh - guarded correction for the 1100-prep slot1/1000 switch.
#
# NOT live-validated on an 1100 unit. This helper only switches from slot 2 to
# slot 1 after verifying both slots are intact and bootable. It is intended for
# the slot2/1300 -> slot1/1000 fallback-before-flash path (Path B) or a rollback
# while slot 1 still holds 1000. It is NOT a generic rollback after slot 1 was
# overwritten with 1100.
#
# Usage on device (root / dji_services, after fresh backups):
#   sh /data/dji/switch_slot1_reboot.sh --yes
# Host tests set ODJI_DEV_ROOT to a mocked tree and ODJI_BUSYBOX/ODJI_UNRD/
# ODJI_MMC_UTILS to mocked tools. No device or update code is executed here.

set -u

if [ "${1:-}" != "--yes" ]; then
	echo "refusing: pass --yes only after verifying slot 1 is a known-good fallback" >&2
	exit 2
fi

DEV=${ODJI_DEV_ROOT:-}
BUSYBOX=${ODJI_BUSYBOX:-$DEV/system/xbin/busybox}
UNRD=${ODJI_UNRD:-$DEV/system/bin/unrd}
MMC_UTILS=${ODJI_MMC_UTILS:-$DEV/system/xbin/mmc_utils}
LOG=${DEV}/data/dji/odji_switch_slot1.log
MMC_DEV=${DEV}/dev/block/mmcblk0

mkdir -p "${DEV}/data/dji" 2>/dev/null || true
exec >"$LOG" 2>&1
echo "=== START $(date)"
id 2>&1 || true
cat /proc/self/attr/current 2>&1 || true
echo
rm -f "${DEV}"/blackbox/system/sys_perf/*/ktop.log.*switchslot1.sh* 2>/dev/null || true
rm -f "${DEV}"/blackbox/system/sys_perf/*/ktop.log.*n3_1100_switch_slot1.sh* 2>/dev/null || true

rc=0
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
	echo "=== END $(date) rc=$rc"
	chmod 666 "$LOG" 2>/dev/null || true
	exit "$rc"
}

get_unrd() {
	"$UNRD" 2>/dev/null | tr -d '\000' | awk -v k="$1" '$1==k {print $2; exit}'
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
	return 0
}
read_extcsd_cfg() {
	"$MMC_UTILS" extcsd read "$MMC_DEV" 2>/dev/null | grep -i 'PARTITION_CONFIG' | head -1 | \
		sed -n 's/.*\(0[xX][0-9a-fA-F][0-9a-fA-F]\).*/\1/p' | head -1 | tr 'A-F' 'a-f'
}

finalize() {
	trap - EXIT
	set +e
	echo "=== env final"
	show_unrd_filtered
	echo "=== EXT_CSD final PARTITION_CONFIG=$(read_extcsd_cfg)"
	echo "=== END $(date) rc=$rc"
	chmod 666 "$LOG" 2>/dev/null || true
	exit "$rc"
}
trap finalize EXIT

[ -x "$BUSYBOX" ] || abort 20 "missing busybox: $BUSYBOX"
[ -x "$UNRD" ] || abort 20 "missing unrd: $UNRD"
[ -x "$MMC_UTILS" ] || abort 20 "missing mmc_utils: $MMC_UTILS"

cur=$(cat "${DEV}/proc/cmdline" 2>/dev/null | tr ' ' '\n' | sed -n 's/^androidboot.slot_suffix=//p' | head -1)
if [ "$cur" != "2" ]; then
	abort 20 "this helper only switches slot 2 -> slot 1 (current slot='$cur')"
fi
b1=$(get_unrd boot_partition1.slot)
b2=$(get_unrd boot_partition2.slot)
if [ "$b1" != "1" ] || [ "$b2" != "2" ]; then
	abort 21 "unexpected boot_partition bind: boot_partition1.slot=$b1 boot_partition2.slot=$b2"
fi
for key_val in \
	"boot.mode none" \
	"force_ota no" \
	"crash_counter 0" \
	"wipe_counter 0" \
	"slot_1.status_active 0" \
	"slot_1.status_bootable 1" \
	"slot_1.status_successful 1" \
	"slot_2.status_active 1" \
	"slot_2.status_bootable 1" \
	"slot_2.status_successful 1"; do
	key=${key_val%% *}
	want=${key_val#* }
	got=$(get_unrd "$key")
	if [ "$got" != "$want" ]; then
		abort 21 "preflight env mismatch: $key expected=$want got=$got"
	fi
done
if [ -n "$(get_unrd slot_switched)" ]; then
	abort 21 "slot_switched is present; refusing until slot state is inspected"
fi
if [ "$(read_extcsd_cfg)" != "0x50" ]; then
	abort 22 "EXT_CSD PARTITION_CONFIG expected 0x50 on slot 2, got '$(read_extcsd_cfg)'"
fi
echo "=== before env"
show_unrd_filtered

if ! set_env_checked boot.mode none || \
	! set_env_checked force_ota no || \
	! set_env_checked crash_counter 0 || \
	! set_env_checked wipe_counter 0 || \
	! set_env_checked slot_1.status_bootable 1 || \
	! set_env_checked slot_1.status_successful 1 || \
	! set_env_checked slot_1.status_active 1 || \
	! set_env_checked slot_2.status_active 0; then
	abort 23 "failed to update slot env"
fi
"$UNRD" -d slot_switched >/dev/null 2>&1 || true

"$MMC_UTILS" bootpart enable 1 1 "$MMC_DEV"
mrc=$?
echo "=== mmc_utils_rc=$mrc"
ext_cfg=$(read_extcsd_cfg)
echo "=== EXT_CSD PARTITION_CONFIG=$ext_cfg"
if [ "$mrc" != "0" ] || [ "$ext_cfg" != "0x48" ]; then
	echo "=== switch failed; attempting env rollback to slot 2"
	"$UNRD" -s slot_1.status_active 0 >/dev/null 2>&1 || true
	"$UNRD" -s slot_2.status_active 1 >/dev/null 2>&1 || true
	"$MMC_UTILS" bootpart enable 2 1 "$MMC_DEV" >/dev/null 2>&1 || true
	echo "rollback_extcsd=$(read_extcsd_cfg)"
	abort 24 "bootpart enable/EXT_CSD verification failed (mmc_rc=$mrc extcsd=$ext_cfg)"
fi
echo "=== after env"
show_unrd_filtered
"$BUSYBOX" sync
echo "=== rebooting to slot 1 $(date)"
"$BUSYBOX" reboot -f
rc=$?
exit "$rc"
