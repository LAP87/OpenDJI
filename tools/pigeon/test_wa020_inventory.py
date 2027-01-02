#!/usr/bin/env python3
"""Unit tests for tools/pigeon/wa020_inventory.py (synthetic data only)."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

_THIS_DIR = Path(__file__).resolve().parent
if str(_THIS_DIR) not in sys.path:
    sys.path.insert(0, str(_THIS_DIR))

import test_pigeon_repack as tpr
import wa020_inventory as inv


class TestWa020Inventory(unittest.TestCase):
    def test_inventory_and_binary_diff(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            dji_json = root / "dji.json"
            dji_json.write_text(
                json.dumps(
                    {
                        "sdrs_agent_service": {
                            "configuration": {
                                "multi_type_compatibility": {
                                    "status": 1,
                                    "switch_ap_mask": 0,
                                    "multi_type_list": {
                                        "multi_type_default": "za530_pro",
                                        "support_type": [
                                            {
                                                "drone_type": 114,
                                                "sdr_id": 48129,
                                                "drone_name": "za530_pro",
                                                "firmware_fold": "pigeon_za530",
                                                "nvram_fold": "nvram_za530",
                                            }
                                        ],
                                    },
                                }
                            }
                        }
                    }
                ),
                encoding="utf-8",
            )

            var_a = root / "pigeon_za530"
            var_b = root / "pigeon_za530_lite"
            var_a.mkdir()
            var_b.mkdir()
            (var_a / "cp_info.txt").write_text("bin infor:test_za530\n", encoding="utf-8")
            (var_a / "rta7_nvram_r2.bin").write_bytes(b"SDRH" + bytes(range(16)))
            (var_b / "rta7_nvram_r2.bin").write_bytes(b"SDRH" + bytes([0, 1, 99]) + bytes(range(3, 16)))

            try:
                tpr._make_synthetic_container(
                    var_a / "cp.img",
                    bytes.fromhex("00112233445566778899aabbccddeeff"),
                    [("RTOS", b"hello-rtos", 0x10020000)],
                )
                has_imh = True
            except RuntimeError:
                has_imh = False

            json_out = root / "out.json"
            md_out = root / "out.md"
            rc = inv.main(
                [
                    "--dji-json",
                    f"g2={dji_json}",
                    "--variant",
                    f"g2:pigeon_za530={var_a}",
                    "--variant",
                    f"g2:pigeon_za530_lite={var_b}",
                    "--diff",
                    f"nvram={var_a / 'rta7_nvram_r2.bin'}:{var_b / 'rta7_nvram_r2.bin'}",
                    "--json-out",
                    str(json_out),
                    "--md-out",
                    str(md_out),
                ]
            )
            self.assertEqual(rc, 0)
            data = json.loads(json_out.read_text(encoding="utf-8"))
            self.assertEqual(len(data["variants"]), 2)
            self.assertEqual(data["variants"][0]["cp_info"], "bin infor:test_za530")
            self.assertEqual(len(data["variants"][0]["dji_json_matches"]), 1)
            if has_imh:
                cp_entry = next(f for f in data["variants"][0]["files"] if f["rel_path"] == "cp.img")
                self.assertTrue(cp_entry["is_imh"])
                self.assertEqual(cp_entry["imh"]["chunks"][0]["id"], "RTOS")
            diff = data["binary_diffs"][0]
            self.assertFalse(diff["identical"])
            self.assertEqual(diff["diff_byte_count"], 1)
            self.assertEqual(diff["diff_ranges"][0]["start"], "0x6")
            self.assertIn("pigeon_za530", md_out.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
