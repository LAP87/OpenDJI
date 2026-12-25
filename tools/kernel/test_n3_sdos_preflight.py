"""Host tests for tools/kernel/n3_sdos_preflight.py (no device, no writes)."""

from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import stat
import sys
import tempfile
import unittest
from unittest import mock

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import n3_sdos_preflight as pf  # noqa: E402


def _sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _write_hash_manifest(root: Path, name: str, files: dict[str, bytes]) -> None:
    lines = [f"{_sha(data)}  {rel}" for rel, data in sorted(files.items())]
    (root / name).write_text("\n".join(lines) + "\n")


def make_payload(root: Path) -> dict[str, bytes]:
    root.mkdir(parents=True, exist_ok=True)
    files = {
        "Image": b"synthetic-image",
        "retail-ram.dtb": b"synthetic-dtb",
        "rootfs.cpio.gz": b"synthetic-initramfs",
        "bootargs": b"console=tty0 androidboot.selinux=permissive "
                    b"androidboot.init_rc=/sdsvc.x\n",
        "root_uuid": b"b56472c3-6916-4d3f-9ad2-ddffd241993b\n",
    }
    for rel, data in files.items():
        (root / rel).write_bytes(data)
    _write_hash_manifest(root, "payload.sha256", files)
    manifest = {
        "attempt": "test",
        "kernel": {
            "build": {"build": "29024"},
            "image_sha256": _sha(files["Image"]),
        },
        "scope": "N3 build 29024 SD OS boot payload",
    }
    (root / "manifest.json").write_text(json.dumps(manifest))
    report = {
        "build": "29024",
        "image_sha256": _sha(files["Image"]),
        "patches": {
            "emmc_tuning_save_guard": {
                "symbol": "sdhci_dji_ops",
                "field_offset": "0xc8",
                "before": "08bc8210c0ffffff",
                "after": "0000000000000000",
                "target_symbol": "dji_save_tuning",
            }
        },
    }
    (root / "payload-report.json").write_text(json.dumps(report))
    checksum_files = dict(files)
    for extra in ("payload.sha256", "manifest.json", "payload-report.json"):
        checksum_files[extra] = (root / extra).read_bytes()
    _write_hash_manifest(root, "checksums.sha256", checksum_files)
    return files


class PayloadGateTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-preflight-test-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    def test_payload_passes_and_tamper_fails(self):
        payload = self.root / "payload"
        files = make_payload(payload)
        results = pf.check_payload(payload)
        fails = [r for r in results if r[0] == "FAIL"]
        self.assertEqual(fails, [])
        self.assertTrue(any(s == "PASS" and g == "payload_tuning_witness"
                            for s, g, _d in results))
        self.assertTrue(any(s == "PASS" and g == "payload_manifest"
                            for s, g, _d in results))
        (payload / "Image").write_bytes(files["Image"] + b"x")
        results = pf.check_payload(payload)
        fails = [g for s, g, _d in results if s == "FAIL"]
        self.assertIn("payload_hashes:payload.sha256", fails)
        self.assertIn("payload_report_image", fails)

    def test_wrong_witness_fails(self):
        payload = self.root / "payload"
        make_payload(payload)
        report = json.loads((payload / "payload-report.json").read_text())
        report["patches"]["emmc_tuning_save_guard"]["after"] = "08bc8210c0ffffff"
        (payload / "payload-report.json").write_text(json.dumps(report))
        files = {}
        for path in payload.iterdir():
            if path.name != "checksums.sha256":
                files[path.name] = path.read_bytes()
        _write_hash_manifest(payload, "checksums.sha256", files)
        results = pf.check_payload(payload)
        self.assertIn("payload_tuning_witness",
                      [g for s, g, _d in results if s == "FAIL"])

    def test_card_root_requires_disabled_marker(self):
        card = self.root / "card"
        n3boot = card / ".n3-boot"
        n3boot.mkdir(parents=True)
        files = {
            "Image": b"image",
            "bootargs": b"androidboot.init_rc=/sdsvc.x\n",
        }
        for rel, data in files.items():
            (n3boot / rel).write_bytes(data)
        _write_hash_manifest(n3boot, "payload.sha256", files)
        results = pf.check_card_root(card)
        self.assertIn("card_autoboot_disabled",
                      [g for s, g, _d in results if s == "FAIL"])
        (n3boot / "DISABLED").write_text("disabled\n")
        results = pf.check_card_root(card)
        self.assertEqual([r for r in results if r[0] == "FAIL"], [])
        (n3boot / "Image").write_bytes(b"tampered")
        results = pf.check_card_root(card)
        self.assertIn("card_payload_hashes",
                      [g for s, g, _d in results if s == "FAIL"])


class BackupMetadataTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-preflight-test-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)

    def _make_backup(self, crash_counter: str = "0") -> Path:
        backup = self.root / "backup"
        (backup / "metadata").mkdir(parents=True, exist_ok=True)
        (backup / "RESTORE.md").write_text("# restore\n")
        values = dict(pf.EXPECTED_BACKUP_UNRD)
        values["crash_counter"] = crash_counter
        (backup / "metadata" / "unrd_keys.txt").write_text(
            "".join(f"{key} = {value}\n" for key, value in values.items())
        )
        return backup

    def test_backup_metadata_baseline(self):
        backup = self._make_backup()
        results = pf.check_backup_metadata(backup)
        self.assertEqual([r for r in results if r[0] == "FAIL"], [])
        backup = self._make_backup(crash_counter="1")
        results = pf.check_backup_metadata(backup)
        self.assertIn("backup_unrd_keys",
                      [g for s, g, _d in results if s == "FAIL"])


class LiveGateTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-preflight-live-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)
        self.bin = self.root / "bin"
        self.bin.mkdir()
        fake_adb = self.bin / "adb"
        fake_adb.write_text(
            "#!/usr/bin/env python3\n"
            "import os, sys\n"
            "args = sys.argv[1:]\n"
            "if len(args) != 2 or args[0] != 'shell':\n"
            "    sys.exit(2)\n"
            "cmd = args[1]\n"
            "if cmd.startswith('echo \"device='):\n"
            "    slot = os.environ.get('FAKE_SLOT', '2')\n"
            "    print('device=e3t_zv300')\n"
            "    print('build=29024')\n"
            "    print('selinux=enforcing')\n"
            "    print(f'slot={slot}')\n"
            "    print('init_rc=')\n"
            "    print('kexec_loaded=0')\n"
            "    print('kexec_crash_loaded=1')\n"
            "    print('kexec_load_disabled=0')\n"
            "    print('boot0_force_ro=1')\n"
            "    print('boot1_force_ro=1')\n"
            "    print('vendor_mount=/dev/block/mmcblk0p16 /vendor ext4 ro,seclabel 0 0')\n"
            "    print('vendor_entries=14')\n"
            "elif cmd.startswith('unrd -g '):\n"
            "    key = cmd.split()[-1]\n"
            "    values = {\n"
            "        'boot.mode': 'none',\n"
            "        'boot_partition1.slot': '1',\n"
            "        'boot_partition2.slot': '2',\n"
            "        'slot_1.status_active': '0',\n"
            "        'slot_1.status_bootable': '1',\n"
            "        'slot_1.status_successful': '1',\n"
            "        'slot_2.status_active': '1',\n"
            "        'slot_2.status_bootable': '1',\n"
            "        'slot_2.status_successful': '1',\n"
            "        'crash_counter': os.environ.get('FAKE_CRASH', '0'),\n"
            "        'wipe_counter': '0',\n"
            "        'bootrom_change_num': '0',\n"
            "        'lk_log_num': '0',\n"
            "        'slot_switched': 'unrd_get_length failed',\n"
            "    }\n"
            "    print(values.get(key, 'unrd_get_length failed'))\n"
            "elif 'for p in /sys/class/block/mmcblk1p*' in cmd:\n"
            "    for part, label in [('mmcblk1p1','N3BOOT'),\n"
            "                        ('mmcblk1p2','N3ROOT'),\n"
            "                        ('mmcblk1p3','N3VIDEO'),\n"
            "                        ('mmcblk1p4','N3VENDOR')]:\n"
            "        print(f'{part} PARTNAME={label}')\n"
            "elif 'mmcblk1' in cmd and 'grep' in cmd:\n"
            "    print('\\xf7' if False else '', end='')\n"
            "    sys.exit(1)\n"
            "else:\n"
            "    sys.exit(1)\n"
        )
        fake_adb.chmod(fake_adb.stat().st_mode | stat.S_IXUSR)
        self.env = {"PATH": str(self.bin) + os.pathsep + os.environ.get("PATH", "")}

    def test_live_gate_passes_with_fake_adb(self):
        with mock.patch.dict(os.environ, self.env):
            results = pf.check_live()
        self.assertEqual([r for r in results if r[0] == "FAIL"], [])
        self.assertTrue(any(g.startswith("live_unrd_") for _s, g, _d in results))

    def test_live_gate_fails_on_crash_counter(self):
        env = dict(self.env)
        env["FAKE_CRASH"] = "1"
        with mock.patch.dict(os.environ, env):
            results = pf.check_live()
        self.assertIn("live_unrd_crash_counter",
                      [g for s, g, _d in results if s == "FAIL"])

    def test_live_gate_fails_on_wrong_slot(self):
        env = dict(self.env)
        env["FAKE_SLOT"] = "1"
        with mock.patch.dict(os.environ, env):
            results = pf.check_live()
        self.assertIn("live_slot", [g for s, g, _d in results if s == "FAIL"])


if __name__ == "__main__":
    unittest.main()


class PayloadCardDriftTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="opendji-drift-test-")
        self.root = Path(self.tmp.name)
        self.addCleanup(self.tmp.cleanup)
        self.payload = self.root / "payload"
        files = make_payload(self.payload)
        self.card = self.root / "card"
        self.n3boot = self.card / ".n3-boot"
        self.n3boot.mkdir(parents=True)
        for rel in ("Image", "bootargs"):
            (self.n3boot / rel).write_bytes(files[rel])
        (self.n3boot / "DISABLED").write_text("disabled\n")
        # card manifest mirrors the staged payload entries present on card
        _write_hash_manifest(self.n3boot, "payload.sha256", {
            "Image": files["Image"], "bootargs": files["bootargs"]})

    def test_matching_image_passes_but_missing_entries_report_drift(self):
        results = pf.check_payload_card_match(self.payload, self.card)
        status = {g: s for s, g, _d in results}
        self.assertEqual(status["card_payload_match_image"], "PASS")
        # staged payload.sha256 has extra entries the card .n3-boot does not.
        self.assertEqual(status["card_payload_match_manifest"], "FAIL")

    def test_same_manifest_passes_and_drifted_image_fails(self):
        shutil_files = {"Image": (self.payload / "Image").read_bytes(),
                        "bootargs": (self.payload / "bootargs").read_bytes()}
        _write_hash_manifest(self.payload, "payload.sha256", shutil_files)
        results = pf.check_payload_card_match(self.payload, self.card)
        self.assertEqual([r for r in results if r[0] == "FAIL"], [])
        (self.n3boot / "Image").write_bytes(b"drifted-card-image")
        results = pf.check_payload_card_match(self.payload, self.card)
        fails = {g for s, g, _d in results if s == "FAIL"}
        self.assertIn("card_payload_match_image", fails)
        self.assertNotIn("card_payload_match_manifest", fails)
        _write_hash_manifest(self.n3boot, "payload.sha256", {
            "Image": b"drifted-card-image",
            "bootargs": (self.n3boot / "bootargs").read_bytes()})
        results = pf.check_payload_card_match(self.payload, self.card)
        fails = {g for s, g, _d in results if s == "FAIL"}
        self.assertIn("card_payload_match_manifest", fails)

    def test_missing_image_reports_fail(self):
        (self.n3boot / "Image").unlink()
        results = pf.check_payload_card_match(self.payload, self.card)
        self.assertIn("card_payload_match_image",
                      [g for s, g, _d in results if s == "FAIL"])
