#!/usr/bin/env python3
"""Unit tests for the OpenDJI single-source device contract validator."""

from __future__ import annotations

import copy
import json
import unittest
from pathlib import Path

from check_contract import CONTRACT_REL, validate_contract

REPO_ROOT = Path(__file__).resolve().parent.parent


class DeviceContractTests(unittest.TestCase):
    def setUp(self) -> None:
        self.data = json.loads((REPO_ROOT / CONTRACT_REL).read_text(encoding="utf-8"))

    def test_live_repo_matches_contract(self) -> None:
        self.assertEqual(validate_contract(REPO_ROOT), [])

    def test_state_dir_drift_is_detected(self) -> None:
        mutated = copy.deepcopy(self.data)
        mutated["state_dir"] = "/data/local/tmp/wrong"
        errs = validate_contract(REPO_ROOT, mutated)
        self.assertTrue(any("state_dir" in e or "ODJI_DEFAULT_DIR" in e for e in errs))

    def test_canvas_magic_drift_is_detected(self) -> None:
        mutated = copy.deepcopy(self.data)
        mutated["canvas_shm"]["magic_hex"] = "0xdeadbeef"
        errs = validate_contract(REPO_ROOT, mutated)
        self.assertTrue(any("ODJI_CANVAS_MAGIC" in e for e in errs))
        self.assertTrue(any("SDR_CANVAS_MAGIC" in e for e in errs))

    def test_canvas_width_drift_is_detected(self) -> None:
        mutated = copy.deepcopy(self.data)
        mutated["canvas_shm"]["width"] = 320
        errs = validate_contract(REPO_ROOT, mutated)
        self.assertTrue(any("ODJI_CANVAS_W" in e for e in errs))

    def test_kill_switch_drift_is_detected(self) -> None:
        mutated = copy.deepcopy(self.data)
        mutated["kill_switches"]["disable_all"] = "NO_SUCH_KILL_SWITCH"
        errs = validate_contract(REPO_ROOT, mutated)
        self.assertTrue(any("disable_all" in e for e in errs))

    def test_devices_have_required_fields(self) -> None:
        devices = self.data["devices"]
        self.assertTrue({"zv900", "zv902", "zv300"}.issubset(devices.keys()))
        for key, entry in devices.items():
            for field in ("name", "codename", "radio", "usb_vid"):
                self.assertIn(field, entry, f"{key} missing {field}")
                self.assertTrue(entry[field], f"{key}.{field} must be non-empty")


if __name__ == "__main__":
    unittest.main()
