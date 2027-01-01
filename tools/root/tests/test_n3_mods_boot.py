"""Host-only tests for the N3 1300/1500 standalone-mod boot carrier assets."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import n3_mods_boot as nb  # noqa: E402

ASSETS = ROOT / "assets"


class BootAssets(unittest.TestCase):
    def test_identity_accepts_1300_and_1500_slot2_only(self):
        for build in ("38448", "41539"):
            nb.validate_identity({"dev": "e3t_zv300", "build": build,
                                  "slot": "2", "id": "uid=0(root)"})
        for vals in (
            {"dev": "e3t_zv300", "build": "38448", "slot": "1", "id": "uid=0(root)"},
            {"dev": "e3t_zv300", "build": "35808", "slot": "2", "id": "uid=0(root)"},
            {"dev": "e3t_zv902", "build": "41539", "slot": "2", "id": "uid=0(root)"},
            {"dev": "e3t_zv300", "build": "41539", "slot": "2", "id": "uid=2000(shell)"},
        ):
            with self.assertRaises(SystemExit):
                nb.validate_identity(vals)

    def test_payload_and_tag(self):
        self.assertEqual(len(nb.PAYLOAD), 105)
        self.assertEqual(nb.tag_bytes(),
                         b"upgrade_tag:client_saved_cmd_size\nvalue:0x69\n")
        self.assertIn(": upgrade_test", nb.PAYLOAD)
        self.assertNotIn("\n", nb.PAYLOAD)

    def test_rc_asset_is_valid(self):
        text = (ASSETS / "odji_boot.rc").read_text()
        nb.validate_rc(text)
        with self.assertRaises(SystemExit):
            nb.validate_rc(text.replace("odji.mods.boot", "odji.other.boot"))
        with self.assertRaises(SystemExit):
            nb.validate_rc(text + "\n    seclabel u:r:su:s0\n")

    def test_shell_asset_syntax_and_required_tokens(self):
        script = ASSETS / "odji_boot.sh"
        self.assertEqual(subprocess.run(["sh", "-n", str(script)]).returncode, 0)
        text = script.read_text()
        for token in (
            "ctl.loadrc /vendor/odji_boot.rc",
            "setprop odji.mods.boot 1",
            "ODJI_BOOT_TEST_ROOT",
            "boot_off",
            "DISABLED",
            "    arm)",
            "trigger-status",
            "n3_mute_loop.sh",
            "LD_PRELOAD=\"$LOADER\"",
        ):
            self.assertIn(token, text)

    def test_trigger_plant_and_foreign_preservation(self):
        sh = str(ASSETS / "odji_boot.sh")
        with tempfile.TemporaryDirectory(dir="/tmp/opencode") as td:
            root = Path(td)
            (root / "proc/sys/kernel/random").mkdir(parents=True)
            (root / "data/local/odji").mkdir(parents=True)
            (root / "proc/sys/kernel/random/boot_id").write_text("test-boot\n")
            env = dict(os.environ, ODJI_BOOT_TEST_ROOT=str(root),
                       ODJI_BOOT_NO_EXEC="1")
            r = subprocess.run(["sh", sh], env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            block = root / "cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD"
            tag = root / "cache/upgrade_test/upgrade_info"
            self.assertEqual(block.read_bytes(), nb.PAYLOAD.encode())
            self.assertEqual(tag.read_bytes(), nb.tag_bytes())
            self.assertEqual(tag.stat().st_mode & 0o777, 0o600)
            self.assertEqual(block.stat().st_mode & 0o777, 0o600)
            r = subprocess.run(["sh", sh], env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("trigger re-armed payload=105B",
                          (root / "data/local/odji/boot.log").read_text())

        with tempfile.TemporaryDirectory(dir="/tmp/opencode") as td:
            root = Path(td)
            (root / "proc/sys/kernel/random").mkdir(parents=True)
            (root / "data/local/odji").mkdir(parents=True)
            (root / "cache/upgrade_test").mkdir(parents=True)
            (root / "proc/sys/kernel/random/boot_id").write_text("foreign\n")
            (root / "cache/upgrade_test/upgrade_info").write_text(
                "upgrade_tag:client_saved_cmd_size\nvalue:0x10\n")
            (root / "cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD").write_text(
                "foreign command")
            env = dict(os.environ, ODJI_BOOT_TEST_ROOT=str(root),
                       ODJI_BOOT_NO_EXEC="1")
            r = subprocess.run(["sh", sh], env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0)
            self.assertEqual(
                (root / "cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD").read_text(),
                "foreign command")
            self.assertIn("foreign saved command pending",
                          (root / "data/local/odji/boot.log").read_text())

    def test_cli_modes_arm_disarm_status_and_kill_switch(self):
        sh = str(ASSETS / "odji_boot.sh")
        with tempfile.TemporaryDirectory(dir="/tmp/opencode") as td:
            root = Path(td)
            state = root / "data/local/odji"
            state.mkdir(parents=True)
            env = dict(os.environ, ODJI_BOOT_TEST_ROOT=str(root),
                       ODJI_BOOT_NO_EXEC="1")
            r = subprocess.run(["sh", sh, "trigger-status"], env=env,
                               capture_output=True, text=True)
            self.assertEqual(r.stdout.strip(), "trigger=absent")
            r = subprocess.run(["sh", sh, "arm"], env=env,
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            r = subprocess.run(["sh", sh, "trigger-status"], env=env,
                               capture_output=True, text=True)
            self.assertEqual(r.stdout.strip(), "trigger=ours")
            (state / "boot_off").write_text("")
            r = subprocess.run(["sh", sh, "arm"], env=env,
                               capture_output=True, text=True)
            self.assertNotEqual(r.returncode, 0)
            r = subprocess.run(["sh", sh, "disarm"], env=env,
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0)
            self.assertFalse((root / "cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD").exists())
            self.assertEqual((root / "cache/upgrade_test/upgrade_info").read_bytes(), b"")
            r = subprocess.run(["sh", sh, "trigger-status"], env=env,
                               capture_output=True, text=True)
            self.assertEqual(r.stdout.strip(), "trigger=absent")

    def test_other_upgrade_info_tags_are_preserved(self):
        sh = str(ASSETS / "odji_boot.sh")
        with tempfile.TemporaryDirectory(dir="/tmp/opencode") as td:
            root = Path(td)
            c = root / "cache/upgrade_test"
            c.mkdir(parents=True)
            (c / "upgrade_info").write_text(
                "upgrade_tag:some_other_size\nvalue:0x4\n")
            env = dict(os.environ, ODJI_BOOT_TEST_ROOT=str(root),
                       ODJI_BOOT_NO_EXEC="1")
            r = subprocess.run(["sh", sh, "arm"], env=env,
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            tag = (c / "upgrade_info").read_text()
            self.assertIn("upgrade_tag:some_other_size\nvalue:0x4\n", tag)
            self.assertIn("upgrade_tag:client_saved_cmd_size\nvalue:0x69\n", tag)
            self.assertEqual((c / "UP_INFO_BLK_UP_TEST_SAVED_CMD").read_bytes(),
                             nb.PAYLOAD.encode())
            r = subprocess.run(["sh", sh, "disarm"], env=env,
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual((c / "upgrade_info").read_text(),
                             "upgrade_tag:some_other_size\nvalue:0x4\n")

    def test_non_normal_bootmode_rearms_then_leaves_stock(self):
        sh = str(ASSETS / "odji_boot.sh")
        with tempfile.TemporaryDirectory(dir="/tmp/opencode") as td:
            root = Path(td)
            (root / "proc/sys/kernel/random").mkdir(parents=True)
            (root / "data/local/odji").mkdir(parents=True)
            bm = root / "sys/devices/platform/soc/soc:bootmode"
            bm.mkdir(parents=True)
            (bm / "bootmode").write_text("1\n")
            (root / "proc/sys/kernel/random/boot_id").write_text("charger\n")
            env = dict(os.environ, ODJI_BOOT_TEST_ROOT=str(root))
            r = subprocess.run(["sh", sh], env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertTrue((root / "cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD").is_file())
            self.assertIn("not normal; leaving stock UI",
                          (root / "data/local/odji/boot.log").read_text())

    def test_backup_dir_validation(self):
        with tempfile.TemporaryDirectory(dir="/tmp/opencode") as td:
            d = Path(td)
            img = d / "vendor_2.img"
            img.write_bytes(b"vendor-image")
            sha = hashlib.sha256(b"vendor-image").hexdigest()
            (d / "manifest.json").write_text(json.dumps(
                {"partitions": {"vendor_2": {"sha256": sha}}}))
            nb.verify_backup_dir(d)
            (d / "manifest.json").write_text(json.dumps(
                {"partitions": {"vendor_2": {"sha256": "0" * 64}}}))
            with self.assertRaises(SystemExit):
                nb.verify_backup_dir(d)


if __name__ == "__main__":
    unittest.main()
