"""Defensive restore tests. No transport, mounted images or real device nodes."""
from contextlib import redirect_stdout
import hashlib
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import recovery_simulator
import safe_restore as sr


ROOT = "1 0 0:1 / / ro,relatime - rootfs rootfs ro"
VENDOR = "5 1 179:16 / /vendor ro,relatime - ext4 /dev/block/mmcblk0p16 ro"
SYSTEM = "6 1 253:0 / /system rw - ext4 /dev/block/dm-0 rw"


def live_identity():
    return dict(mode="live-adb", model="fixture", device="e3t", hardware="fixture",
                hw_version="1", serial_sha256="a" * 64, fingerprint="fixture/build",
                incremental="29024", emmc_bytes=8 << 30)


class DeviceEvidence(unittest.TestCase):
    def setUp(self):
        self.mapping = sr.Map(["no-transport"], None)
        self.addCleanup(patch.stopall)
        patch.object(sr, "_run", side_effect=AssertionError("transport forbidden")).start()
        self.data = {
            "cat /proc/cmdline": "quiet androidboot.slot_suffix=2",
            "getprop ro.boot.slot_suffix": "2",
            "cat /proc/self/mountinfo": "\n".join((ROOT, VENDOR, SYSTEM)),
            "readlink -f /dev/block/by-name/vendor_2": "/dev/block/mmcblk0p16",
            "readlink -f /dev/block/by-name/system_2": "/dev/block/mmcblk0p14",
            "readlink -f /dev/block/by-name/vendor": "/dev/block/mmcblk0p15",
        }
        for block, number in (("mmcblk0", "179:0"), ("mmcblk0p14", "179:14"),
                              ("mmcblk0p15", "179:15"), ("mmcblk0p16", "179:16"),
                              ("dm-0", "253:0"), ("dm-1", "253:1")):
            self.data[f"cat /sys/class/block/{block}/dev"] = number
            self.data[f"ls -1 /sys/class/block/{block}/holders"] = ""
        self.data["ls -1 /sys/class/block/mmcblk0p14/holders"] = "dm-0"
        self.checked = sr.checked_line
        patch.object(sr, "checked_line", side_effect=lambda adb, cmd: self.data[cmd]).start()

    def test_numeric_slots_only(self):
        self.assertEqual(self.mapping.active_slot(), "2")
        for slot in ("1", "2"):
            for key in ("slot_suffix", "androidboot.slot_suffix"):
                self.assertEqual(sr.parse_slot(f"quiet {key}={slot}", slot), slot)
                self.assertEqual(sr.parse_slot(f"{key}={slot}"), slot)
        for cmd in ("", "noslot_suffix=1", "slot_suffix", "slot_suffix=",
                    "slot_suffix=0", "slot_suffix=_a", "androidboot.slot_suffix=3",
                    "slot_suffix=2 androidboot.slot_suffix=1", "slot_suffix=1 slot_suffix=2"):
            self.assertEqual(sr.parse_slot(cmd), "unknown", cmd)
        self.data["getprop ro.boot.slot_suffix"] = "1"
        self.assertEqual(self.mapping.active_slot(), "unknown")
        self.assertEqual(sr.parse_slot("quiet", "1"), "unknown")

    def test_direct_and_by_name_aliases_and_remount(self):
        self.assertEqual(self.mapping.mount_state("vendor_2"), {"ro"})
        self.assertFalse(self.mapping.mounted_rw("vendor_2"))
        self.assertEqual(self.mapping.mount_state("vendor"), set())
        for path in ("mmcblk0p16", "by-name/vendor_2", "platform/other/by-name/vendor_2"):
            self.data["cat /proc/self/mountinfo"] = ROOT + "\n" + VENDOR.replace(
                "mmcblk0p16", path).replace("ro,", "rw,")
            self.assertTrue(self.mapping.mounted_rw("vendor_2"))

    def test_device_mapper_and_nested_holders(self):
        self.assertTrue(self.mapping.mounted_rw("system_2"))
        self.data["ls -1 /sys/class/block/mmcblk0p14/holders"] = "dm-1"
        self.data["ls -1 /sys/class/block/dm-1/holders"] = "dm-0"
        self.assertEqual(self.mapping.mount_state("system_2"), {"held", "rw"})
        self.data["cat /proc/self/mountinfo"] = ROOT
        self.assertEqual(self.mapping.mount_state("system_2"), {"held"})
        self.data["ls -1 /sys/class/block/dm-0/holders"] = "dm-1"
        with self.assertRaises(ValueError):
            self.mapping.mount_state("system_2")

    def test_invalid_or_missing_kernel_data(self):
        for text in ("", VENDOR, "bad", ROOT + "\ntruncated", ROOT.replace(" ro,", " rw,ro,")):
            with self.assertRaises(ValueError):
                sr.mount_devices(text)
        self.data["cat /sys/class/block/mmcblk0p16/dev"] = ""
        with self.assertRaises(ValueError):
            self.mapping.mount_state("vendor_2")
        self.data["readlink -f /dev/block/by-name/vendor"] = "/dev/block/mmcblk0p16"
        with self.assertRaises(ValueError):
            self.mapping.mount_state("vendor")

    def test_failed_shell_read_is_not_empty_evidence(self):
        with patch.object(sr, "_run", return_value=subprocess.CompletedProcess([], 1, "", "")):
            with self.assertRaises(RuntimeError):
                self.checked([], "read")


class RestoreGuards(unittest.TestCase):
    def setUp(self):
        scope = tempfile.TemporaryDirectory()
        self.addCleanup(scope.cleanup)
        self.dev = Path(scope.name) / "map"
        self.dev.mkdir()
        self.kit = self.dev.parent / "kit"
        self.slot = self.dev / "slot_suffix"
        self.slot.write_text("2")
        for name in sr.ALL_PARTS:
            (self.dev / f"{name}.img").write_bytes(name.encode() * 8)
        self.addCleanup(patch.stopall)
        patch.object(sr, "_run", side_effect=AssertionError("transport forbidden")).start()
        patch.object(sr, "git_commit", return_value=None).start()
        self.run_cli("backup", "--out", str(self.kit), "--all")
        self.manifest = self.kit / "manifest.json"
        self.vendor = self.dev / "vendor.img"
        self.original = self.vendor.read_bytes()
        self.changed = bytes(len(self.original))
        self.vendor.write_bytes(self.changed)

    def run_cli(self, command, *args, rc=0):
        argv = ["test", command, "--map", str(self.dev)]
        if command != "backup":
            argv.append(str(self.kit))
        out = io.StringIO()
        with patch.object(sys, "argv", [*argv, *args]), redirect_stdout(out):
            actual = sr.main()
        self.assertEqual(actual, rc, out.getvalue())
        return out.getvalue()

    def refused(self, *targets, flags=(), rc=1):
        with patch.object(sr.Map, "write") as writer:
            text = self.run_cli("restore", "--write", *flags, "--partitions", *targets, rc=rc)
            writer.assert_not_called()
        self.assertEqual(self.vendor.read_bytes(), self.changed)
        return text

    def test_unknown_and_active_slots_have_no_override(self):
        for slot in ("", "unknown", "1", "_2", "2 1"):
            self.slot.write_text(slot)
            for flag in ("--allow-active-slot", "--force-unsafe"):
                self.assertIn("G5", self.refused("vendor", flags=(flag,)))
        self.slot.unlink()
        self.assertIn("G5", self.refused("vendor"))
        for target in sorted(sr.SLOT_CLASS):
            self.assertIn("G5", self.refused(target))

    def test_boot_regions_are_independent_of_android_slot(self):
        for group in (("boot0",), ("boot1",), ("boot0", "boot1"), ("vendor", "boot1", "boot0")):
            self.assertIn("G6", self.refused(*group, flags=("--allow-bootloader", "--force-unsafe")))
        self.assertIsNone(sr.Map([], self.dev).slot_of("boot0"))

    def test_all_targets_validated_before_first_write(self):
        for name, gate in (("env", "G7"), ("rpmb", "G8"), ("unknown", "G8"),
                           ("../other", "G8"), ("vendor_2", "G5"), ("boot1", "G6")):
            self.assertIn(gate, self.refused("vendor", name))
        self.refused("vendor", "vendor")
        (self.kit / "panic.img").unlink()
        self.assertIn("G2", self.refused("vendor", "panic"))

    def test_no_default_or_empty_write_list(self):
        with patch.object(sr.Map, "write") as writer, patch.object(sys, "stderr", io.StringIO()):
            for flags in ([], ["--partitions"]):
                with self.assertRaises(SystemExit) as exc:
                    self.run_cli("restore", "--write", *flags)
                self.assertEqual(exc.exception.code, 2)
            writer.assert_not_called()

    def test_dry_run_and_legacy_transports_do_not_probe(self):
        with patch.object(sr.Map, "write") as writer:
            self.assertIn("G1", self.run_cli("restore", "--partitions", "vendor", rc=1))
            writer.assert_not_called()
        for flag in ("--auto", "--via-services"):
            self.refused("vendor", flags=(flag,))

    def test_read_only_busy_and_unknown_mounts_block(self):
        for flags in ({"rw"}, {"ro"}, {"held"}, OSError("permission denied")):
            with patch.object(sr.Map, "mount_state", side_effect=[flags]):
                self.assertIn("G9", self.refused("vendor"))

    def test_recheck_immediately_before_write(self):
        with patch.object(sr.Map, "mount_state", side_effect=[set(), {"rw"}]):
            self.assertIn("G9", self.refused("vendor"))
        with patch.object(sr.Map, "active_slot", side_effect=["2", "1"]):
            self.assertIn("G5", self.refused("vendor"))
        with patch.object(sr.Map, "active_slot", side_effect=OSError("cannot read slot")):
            self.assertIn("G5", self.refused("vendor"))

    def test_rehearsal_does_not_replace_changed_bytes(self):
        (self.dev / "panic.img").write_bytes(bytes(40))
        with patch.object(sr.Map, "write") as writer:
            self.run_cli("rehearse", "--yes", rc=1)
            self.run_cli("rehearse", "--yes", "--partitions", "panic", "vendor", rc=2)
            writer.assert_not_called()

    def test_invalid_source_state(self):
        original = self.manifest.read_text()
        for key, value in (("stable", None), ("stable", False), ("mounted_rw", True),
                           ("snapshot", True), ("size", 0), ("size", True), ("sha256", "x")):
            data = json.loads(original)
            data["partitions"]["vendor"][key] = value
            self.manifest.write_text(json.dumps(data))
            self.refused("vendor")
        for status in ("in_progress", "incomplete", "unknown"):
            data = json.loads(original)
            data["last_backup"]["status"] = status
            self.manifest.write_text(json.dumps(data))
            self.refused("vendor")
        data = json.loads(original)
        data["last_backup"]["requested"].remove("vendor")
        self.manifest.write_text(json.dumps(data))
        self.run_cli("verify", rc=1)
        self.refused("vendor")

    def test_contradictory_stability_or_snapshot_claim(self):
        original = self.manifest.read_text()
        for update in ({"stable": False}, {"snapshot": True},
                       {"stable": False, "snapshot": True}):
            data = json.loads(original)
            data["partitions"]["vendor"].update(update)
            self.manifest.write_text(json.dumps(data))
            self.run_cli("verify", "--complete", rc=1)
            self.refused("vendor")

    def test_backup_directory_is_never_an_offline_write_target(self):
        (self.dev / "manifest.json").write_bytes(self.manifest.read_bytes())
        self.assertIn("G4", self.refused("vendor"))

    def test_legacy_record_only_allows_integrity_check(self):
        data = json.loads(self.manifest.read_text())
        data.pop("last_backup")
        data["tool_version"] = "2.0"
        self.manifest.write_text(json.dumps(data))
        self.run_cli("verify", "--complete")
        self.refused("vendor")
        self.run_cli("backup", "--out", str(self.kit), "--all", "--resume", rc=1)

    def test_untrusted_names_and_manifest_shape(self):
        for invalid in ("{", "null", '{"partitions": [], "partitions": {}}', '{"partitions": 1}'):
            self.manifest.write_text(invalid)
            self.run_cli("verify", rc=1)
            self.refused("vendor")
        data = {"size": 1, "sha256": hashlib.sha256(b"a").hexdigest()}
        for name in ("../escape", "vendor;bad", "rpmb", "mmcblk0rpmb"):
            self.manifest.write_text(json.dumps({"partitions": {name: data}}))
            self.run_cli("verify", rc=1)
            self.run_cli("backup", "--out", str(self.kit), "--partitions", name, rc=1)

    def test_no_linked_sources_or_targets(self):
        alias = self.dev / "other"
        self.vendor.rename(alias)
        self.vendor.symlink_to(alias)
        self.refused("vendor")
        self.vendor.unlink()
        self.vendor.hardlink_to(alias)
        self.refused("vendor")
        self.vendor.unlink()
        alias.rename(self.vendor)
        img = self.kit / "vendor.img"
        img.rename(alias)
        img.symlink_to(alias)
        self.refused("vendor")

    def test_input_replaced_after_hashing(self):
        def replace_source():
            image = self.kit / "vendor.img"
            replacement = self.kit / "new"
            replacement.write_bytes(self.changed)
            replacement.replace(image)
            return set()

        with patch.object(sr.Map, "mount_state") as state:
            state.side_effect = lambda _: replace_source() if state.call_count == 2 else set()
            self.assertIn("G2", self.refused("vendor"))

    def test_repeated_selection_cannot_hide_earlier_rejection(self):
        with patch.object(sr.Map, "write") as writer:
            self.run_cli("restore", "--write", "--partitions", "boot0",
                         "--partitions", "vendor", rc=1)
            writer.assert_not_called()

    def test_snapshot_and_single_read_require_fresh_capture(self):
        self.run_cli("backup", "--out", str(self.kit), "--all", "--snapshot-live", "--no-reread")
        self.assertIn("G2", self.refused("cache"))
        self.assertIn("G2", self.refused("vendor"))
        self.run_cli("backup", "--out", str(self.kit), "--all", "--resume")
        refreshed = sr.load_manifest(self.kit)
        self.assertEqual(refreshed["last_backup"]["reused"], [])
        self.assertTrue(all(x["stable"] for x in refreshed["partitions"].values()))

    def test_kit_cannot_switch_modes_or_mix_live_captures(self):
        command = ["test", "restore", str(self.kit), "--write", "--partitions", "vendor",
                   "--adb", str(self.dev / "no-transport")]
        with patch.object(sr.Map, "write") as writer, redirect_stdout(io.StringIO()):
            with patch.object(sys, "argv", command):
                self.assertEqual(sr.main(), 1)
            with patch.object(sys, "argv", command + ["--transport-id", "1"]):
                self.assertEqual(sr.main(), 1)
                data = sr.load_manifest(self.kit)
                data["device"] = live_identity()
                data["last_backup"]["reused"] = ["panic"]
                self.manifest.write_text(json.dumps(data))
                self.assertEqual(sr.main(), 1)
                data["last_backup"]["reused"] = []
                self.manifest.write_text(json.dumps(data))
                (self.kit / "boot1.img").unlink()
                self.assertEqual(sr.main(), 1)
            writer.assert_not_called()

    def test_abbreviated_write_flag_rejected(self):
        with patch.object(sys, "stderr", io.StringIO()), self.assertRaises(SystemExit) as exc:
            self.run_cli("restore", "--w", "--partitions", "vendor")
        self.assertEqual(exc.exception.code, 2)
        self.assertEqual(self.vendor.read_bytes(), self.changed)

    def test_successful_restore_of_inactive_fixture(self):
        self.run_cli("restore", "--write", "--partitions", "vendor")
        self.assertEqual(self.vendor.read_bytes(), self.original)

    def test_identical_dimensions_cannot_substitute_for_device_identity(self):
        current = live_identity()
        self.assertTrue(sr.same_device(current, current))
        for key in current:
            for replacement in (None, "other"):
                self.assertFalse(sr.same_device(current, {**current, key: replacement}), key)
                self.assertFalse(sr.same_device({**current, key: None}, {**current, key: None}), key)

    def test_live_preflight_only_with_mock_evidence(self):
        # No shell, no live target. Exercise the live branch of the policy.
        data = sr.load_manifest(self.kit)
        entry = data["partitions"]["vendor"]
        entry["start_sector"] = 100
        data["device"] = {**live_identity(), "partitions": {"vendor": dict(entry)}}
        mapping = sr.Map(["no-transport"], None)
        args = sr.argparse.Namespace(write=True, allow_env=False)
        image = self.kit / "vendor.img"
        with patch.object(mapping, "exists", return_value=True), \
                patch.object(mapping, "identity", return_value=live_identity()) as identity, \
                patch.object(mapping, "size", return_value=entry["size"]), \
                patch.object(mapping, "start_sector", return_value=100) as start, \
                patch.object(mapping, "active_slot", return_value="2"), \
                patch.object(mapping, "mount_state", return_value=set()):
            def check():
                return sr.gates(args, mapping, "vendor", image, data)
            self.assertEqual(check(), [])
            start.return_value = 101
            self.assertIn("G4", str(check()))
            start.return_value = 100
            identity.return_value = {**live_identity(), "serial_sha256": "b" * 64}
            self.assertIn("G4", str(check()))
            identity.return_value = live_identity()
            del data["device"]["partitions"]["vendor"]
            self.assertIn("G4", str(check()))


class RecoverySimulator(unittest.TestCase):
    def test_disposable_fault_matrix(self):
        results = recovery_simulator.simulate()
        self.assertEqual(list(results.values()).count("stopped_then_recovered"), 6)
        self.assertEqual(results["lost_readback"], "stopped")
        self.assertEqual(results["corrupt_readback"], "stopped")
        self.assertEqual(results["damaged_backup"], "refused")
        if recovery_simulator.tool("mkfs.ext4") and recovery_simulator.tool("e2fsck"):
            self.assertEqual(results["consistent_hash_broken_ext4"], "detected_by_e2fsck")
            self.assertEqual(results["ext4_recovery"], "hash_and_e2fsck_passed")


if __name__ == "__main__":
    unittest.main()
