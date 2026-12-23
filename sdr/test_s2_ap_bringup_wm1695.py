#!/usr/bin/env python3
"""Offline unit tests for Goggles 3 wm1695 profile, Band 4 expansion, and variant helpers."""
from __future__ import annotations

import os
import sys
import unittest
from pathlib import Path
from unittest import mock

SDR_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SDR_DIR))

import s2_ap_bringup as bringup  # noqa: E402


class TestWm1695Bringup(unittest.TestCase):
    def test_wm1695_profile_metadata_and_alignment(self) -> None:
        prof = bringup.PROFILES["e3t_zv902_wm1695"]
        self.assertEqual(prof["label"], "Goggles 3 (e3t_zv902, fw 01.00.1600, wm1695)")
        self.assertEqual(prof["hook_bin"], SDR_DIR / "s2_ap_hook_g3_wm1695.bin")
        self.assertEqual(prof["slot_symbol"], "omc_init")
        self.assertEqual(prof["omc_check_addr"], 0x88C)
        self.assertEqual(prof["omc_slot"], 0x890)
        self.assertEqual(prof["expected_omc"], "00027a21")
        self.assertEqual(prof["l1c_band4_check"], 0x71047158)

        patches = dict(prof["l1c_band4_patches"])
        self.assertEqual(len(patches), 8)
        for addr in patches:
            self.assertEqual(addr % 4, 0)

        # Uncalibrated entries 3 and 5 zeroed
        self.assertEqual(patches[0x7104714C], 0)
        self.assertEqual(patches[0x71047164], 0)

        # Calibrated Band 4 entry[4]: NF [0x08ec, 0x0adf], base_khz = 5470500
        nf_range = patches[0x71047158]
        nf_lo = nf_range & 0xFFFF
        nf_hi = (nf_range >> 16) & 0xFFFF
        base_khz = patches[0x7104715C]
        self.assertEqual(nf_lo, 0x08EC)
        self.assertEqual(nf_hi, 0x0ADF)
        self.assertEqual(nf_hi - nf_lo + 1, 500)
        self.assertEqual(base_khz, 5470500)
        # Stock channel 0x09eb (2539) must remain at exact 5725.5 MHz
        self.assertEqual(base_khz + (0x09EB - nf_lo) * 1000, 5725500)

        # Even-halfword aligned start/count tables (0x7104AA8C base)
        starts_lo = patches[0x7104AA90]
        starts_hi = patches[0x7104AA94]
        counts_lo = patches[0x7104AAA0]
        counts_hi = patches[0x7104AAA4]
        self.assertEqual(starts_lo & 0xFFFF, 0x0888)  # preserve band[2].start
        self.assertEqual(starts_lo >> 16, 0)          # band[3].start = 0
        self.assertEqual(starts_hi & 0xFFFF, 0x08EC)  # band[4].start = 2284
        self.assertEqual(starts_hi >> 16, 0)          # band[5].start = 0
        self.assertEqual(counts_lo & 0xFFFF, 0x0064)  # preserve band[2].count
        self.assertEqual(counts_lo >> 16, 0)          # band[3].count = 0
        self.assertEqual(counts_hi & 0xFFFF, 500)     # band[4].count = 500
        self.assertEqual(counts_hi >> 16, 0)          # band[5].count = 0

    def test_select_profile(self) -> None:
        self.assertIs(bringup.select_profile("e3t_zv300"), bringup.PROFILES["e3t_zv300"])
        self.assertIs(bringup.select_profile("e3t_zv902"), bringup.PROFILES["e3t_zv902"])
        self.assertIs(
            bringup.select_profile("e3t_zv902", "za530_pro"),
            bringup.PROFILES["e3t_zv902"],
        )
        self.assertIs(
            bringup.select_profile("e3t_zv902", "wm1695"),
            bringup.PROFILES["e3t_zv902_wm1695"],
        )
        with self.assertRaises(ValueError):
            bringup.select_profile("e3t_zv300", "wm1695")
        with self.assertRaises(ValueError):
            bringup.select_profile("unknown_board")
        with self.assertRaises(ValueError):
            bringup.select_profile("e3t_zv902", "../wm1695")

    def test_build_stages_wm1695(self) -> None:
        default_stages = bringup.build_stages()
        self.assertEqual(default_stages, bringup.STAGES)
        self.assertEqual(
            bringup.stage_path(default_stages, "modem-sparrow-dsp"),
            "/vendor/modem_firmware/sparrow2/dsp.img",
        )

        wm_stages = bringup.build_stages("wm1695")
        self.assertEqual(len(wm_stages), 12)
        self.assertEqual(
            bringup.stage_path(wm_stages, "modem-pub_key"),
            "/vendor/modem_firmware/sparrow2/bootarea.img",
        )
        self.assertEqual(
            bringup.stage_path(wm_stages, "modem-sparrow-info"),
            "/cali/sdr/nvram/share_info.bin",
        )
        self.assertEqual(
            bringup.stage_path(wm_stages, "modem-sparrow-dsp"),
            "/vendor/modem_firmware/sparrow2/wm1695/dsp.img",
        )
        self.assertEqual(
            bringup.stage_path(wm_stages, "modem-sparrow-l1c"),
            "/vendor/modem_firmware/sparrow2/wm1695/l1c.img",
        )
        self.assertEqual(
            bringup.stage_path(wm_stages, "modem-sparrow-ap"),
            "/vendor/modem_firmware/sparrow2/wm1695/ap.img",
        )

    def test_validate_variant_name_rejects_unsafe(self) -> None:
        for bad in ("", "..", "../wm1695", "wm1695/sub", "wm1695;id", "wm1695 test"):
            with self.assertRaises(ValueError):
                bringup.validate_variant_name(bad)
        self.assertEqual(bringup.validate_variant_name("wm1695"), "wm1695")
        self.assertEqual(bringup.validate_variant_name("za530_pro"), "za530_pro")

    def test_parse_args_cli_and_env(self) -> None:
        with mock.patch.dict(os.environ, {}, clear=True):
            self.assertIsNone(bringup.parse_args([]).variant)
            self.assertEqual(bringup.parse_args(["--variant", "wm1695"]).variant, "wm1695")
        with mock.patch.dict(os.environ, {"ODJI_MODEM_VARIANT": "wm1695"}, clear=True):
            self.assertEqual(bringup.parse_args([]).variant, "wm1695")

    def test_wm1695_hold_gain_dc_layout_and_target_tests(self) -> None:
        src = (SDR_DIR / "s2_ap_hook.c").read_text()
        proto = (SDR_DIR / "search_hold_proto.h").read_text()
        test_c = (SDR_DIR / "test_search_hold.c").read_text()
        build = (SDR_DIR / "build.sh").read_text()
        # Statically derived wm1695 L1C2/HARQRAM/DTCM constants.
        for token in ("0x731a1522u", "0xf1bau", "0xe068u",
                      "0x731a15bau", "0xe040u", "0xe01cu",
                      "0x731a7624u", "0xd10d2805u", "0xbf00e00eu",
                      "0x71282d18u", "0x124u", "0x2d2d2d2du",
                      "0x733c3b28u"):
            self.assertIn(token, proto)
        self.assertRegex(proto, r"#define ODJI_G3_HOLD_BRANCH16\s+1")
        self.assertRegex(proto, r"#define ODJI_G3_GAIN_EXTRA_WORD\s+1")
        self.assertIn("odji_hold_layout_valid", src)
        self.assertIn("odji_hold_is_active_full", src)
        self.assertIn("ODJI_G3_GAIN_EXTRA_OFF", src)
        # wm1695 has two distinct branch encodings; never write the same value
        # to both sites (case 2 0xf1ba->0xe068, case 3 0xe040->0xe01c).
        self.assertIn("static void hold_write_branch_values(uint32_t branch_val, uint32_t branch2_val)", src)
        self.assertRegex(src, r"hold_write_branch_values\(ODJI_G3_HOLD_BRANCH_PATCH,\s*ODJI_G3_HOLD_BRANCH2_PATCH\)")
        self.assertRegex(src, r"hold_write_branch_values\(ODJI_G3_HOLD_BRANCH_STOCK,\s*ODJI_G3_HOLD_BRANCH2_STOCK\)")
        self.assertNotIn("hold_write_branch_values(ODJI_G3_HOLD_BRANCH_PATCH);", src)
        self.assertNotIn("hold_write_branch_values(ODJI_G3_HOLD_BRANCH_STOCK);", src)
        # N3 0900 still rejected by the host guard test and target loop covers wm1695.
        self.assertIn("ODJI_G3_WM1695_LAYOUT", test_c)
        self.assertIn("TARGET_G3_WM1695", build)
        self.assertIn("N3 0900 rejected", test_c)
        binary = SDR_DIR / "s2_ap_hook_g3_wm1695.bin"
        if binary.exists():
            # wm1695's AP plaintext ends at 0x4baf4 (before the hook at 0x51000),
            # so the wa030 8 KiB rodata limit does not apply; its LTO hooks are
            # 7601 B default / 8564 B with ODJI_M7_DCACHE=1 (0x3000 copy).
            self.assertLessEqual(binary.stat().st_size, 12288)


if __name__ == "__main__":
    unittest.main()
