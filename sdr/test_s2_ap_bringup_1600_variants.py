#!/usr/bin/env python3
"""Offline tests for the new G3 1600 universal/wa030/wa530 SDR profiles."""
from __future__ import annotations

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SDR_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SDR_DIR))

import s2_ap_bringup as bringup  # noqa: E402


EXPECTED = {
    "universal": {
        "profile": "e3t_zv902_1600_universal",
        "ap_size": 390336,
        "omc_check": 0x8AC,
        "omc_slot": 0x8B0,
        "omc_word": "0002a4d5",
        "band4_check": 0x71041DA0,
    },
    "wa030": {
        "profile": "e3t_zv902_1600_wa030",
        "ap_size": 345024,
        "omc_check": 0x8A4,
        "omc_slot": 0x8A8,
        "omc_word": "000260f5",
        "band4_check": 0x71041DD4,
    },
    "wa530": {
        "profile": "e3t_zv902_1600_wa530",
        "ap_size": 388992,
        "omc_check": 0x8AC,
        "omc_slot": 0x8B0,
        "omc_word": "0002a431",
        "band4_check": 0x71041D4C,
    },
}


class TestG3_1600_VariantProfiles(unittest.TestCase):
    def test_new_profiles_are_static_and_scan_layout_supported(self) -> None:
        for variant, exp in EXPECTED.items():
            with self.subTest(variant=variant):
                prof = bringup.PROFILES[exp["profile"]]
                self.assertIn("01.00.1600", prof["label"])
                self.assertIn(variant, prof["label"])
                self.assertEqual(prof["hook_bin"], SDR_DIR / f"s2_ap_hook_g3_{variant}.bin")
                self.assertEqual(prof["slot_symbol"], "omc_init")
                self.assertEqual(prof["omc_check_addr"], exp["omc_check"])
                self.assertEqual(prof["omc_slot"], exp["omc_slot"])
                self.assertEqual(prof["expected_omc"], exp["omc_word"])
                self.assertEqual(prof["l1c_band4_check"], exp["band4_check"])
                self.assertTrue(prof.get("scan_layout_supported", False))
                patches = dict(prof["l1c_band4_patches"])
                self.assertEqual(len(patches), 12)
                for addr in patches:
                    self.assertEqual(addr % 4, 0)
                self.assertEqual(patches[exp["band4_check"]], 0x0ADF08EC)
                self.assertEqual(patches[exp["band4_check"] + 4], 0x00537924)
                # Both start/count table copies carry the same expansion.
                self.assertEqual(patches[exp["band4_check"] - 0x0C], 0)


    def test_hook_packed_scan_layout_and_hold_gain_guards(self) -> None:
        src = (SDR_DIR / "s2_ap_hook.c").read_text()
        proto = (SDR_DIR / "search_hold_proto.h").read_text()
        build = (SDR_DIR / "build.sh").read_text()
        self.assertIn("#define ODJI_G3_PACKED_SCAN_LAYOUT 1", src)
        self.assertIn("#define ODJI_HOLD_GAIN_UNSUPPORTED 0", src)
        self.assertNotIn("ODJI_SCAN_LAYOUT_UNSUPPORTED", src)
        # universal/wa030 share ctx/scan/readback; wa530 is 0x50/0x08 lower.
        for token in ("0x71276e72u", "0x7124a234u", "0x71276e22u", "0x7124a22cu"):
            self.assertIn(token, src)
        # Live-verified stock packed scan record on all three variants.
        for token in ("0xfc010200u", "0x00000403u", "0x0a000100u",
                      "0x00000004u", "0x0403fc02u", "0x00040a00u"):
            self.assertIn(token, src)
        # Live-verified hold/gain/DC layouts for the new 1600 variants.
        for token in ("0x7303ba04u", "0xe02de140u", "0xe115e116u",
                      "0x7303f466u", "0xfb6af7fdu",
                      "0x7303b9c8u", "0x7303f3eeu", "0xfb88f7fdu",
                      "0x7121cb68u", "0x1b4u", "0x71226e76u",
                      "0x01000001u"):
            self.assertIn(token, proto)
        # The new-variant hooks must fit the 8 KiB ITCM copy below AP rodata.
        self.assertIn("-flto", build)
        self.assertIn('if [ "$size" -gt 8192 ]', build)
        self.assertIn("ODJI_M7_DCACHE=1", build)
        # The 8 KiB new-variant targets omit the bench-only capture-align path;
        # other targets keep it.
        self.assertIn("#define ODJI_TARGET_G3_1600_NEW 1", src)
        self.assertIn("#if !ODJI_TARGET_G3_1600_NEW", src)
        self.assertIn("case CMD_IQ_CAPTURE_ALIGN:", src)
        for variant in EXPECTED:
            binary = SDR_DIR / f"s2_ap_hook_g3_{variant}.bin"
            if binary.exists():
                self.assertLessEqual(binary.stat().st_size, 8192, variant)

    @unittest.skipUnless(shutil.which("arm-none-eabi-gcc"), "Cortex-M7 cross compiler not installed")
    def test_new_variant_hooks_fit_8k_default_and_dcache(self) -> None:
        """Compile every new-variant hook in both build modes and enforce <= 8192 B."""
        with tempfile.TemporaryDirectory() as td:
            for variant in EXPECTED:
                for dcache in ("0", "1"):
                    with self.subTest(variant=variant, dcache=dcache):
                        out = Path(td) / f"{variant}-{dcache}.elf"
                        cmd = [
                            "arm-none-eabi-gcc",
                            "-mcpu=cortex-m7", "-mthumb", "-Os",
                            "-ffreestanding", "-fno-builtin", "-nostdlib",
                            "-ffunction-sections", "-fdata-sections",
                            "-Wl,--gc-sections", "-Wall", "-Wextra",
                            f"-DODJI_M7_DCACHE={dcache}",
                            "-flto", f"-DTARGET_G3_1600_{variant.upper()}",
                            "-T", "s2_ap_hook.ld",
                            "s2_ap_hook.c", "fm_fe_m7.c", "fm_sync_detect.c",
                            "-o", str(out),
                        ]
                        res = subprocess.run(
                            cmd, cwd=SDR_DIR, text=True, capture_output=True
                        )
                        self.assertEqual(res.returncode, 0, res.stderr)
                        bin_path = out.with_suffix(".bin")
                        subprocess.run(
                            ["arm-none-eabi-objcopy", "-O", "binary", str(out), str(bin_path)],
                            cwd=SDR_DIR, check=True,
                        )
                        size = bin_path.stat().st_size
                        self.assertLessEqual(
                            size, 8192,
                            f"{variant} dcache={dcache} hook is {size} B (> 8192 B)",
                        )

    def test_g3_base_label_mentions_1400_and_1600(self) -> None:
        label = bringup.PROFILES["e3t_zv902"]["label"]
        self.assertIn("01.00.1400", label)
        self.assertIn("01.00.1600", label)

    def test_g3_base_profile_patches_bsp_version_init_slot_unchanged(self) -> None:
        # Live-proven slot: do_system_init table row `bsp_version_init`
        # (check 0x894 / func slot 0x898 / stock 0x0000a625).  The true
        # `omc_init` row (name 0x89c / slot 0x8a0 = 0x00022d91) is NOT patched;
        # keep the working patch unchanged and label it honestly.
        prof = bringup.PROFILES["e3t_zv902"]
        self.assertEqual(prof["slot_symbol"], "bsp_version_init")
        self.assertEqual(prof["omc_check_addr"], 0x894)
        self.assertEqual(prof["omc_slot"], 0x898)
        self.assertEqual(prof["expected_omc"], "0000a625")
        self.assertNotEqual(prof["expected_omc"], "00022d91")
        for key in ("e3t_zv902_wm1695", "e3t_zv902_1600_universal",
                    "e3t_zv902_1600_wa030", "e3t_zv902_1600_wa530"):
            with self.subTest(profile=key):
                self.assertEqual(bringup.PROFILES[key]["slot_symbol"], "omc_init")

    def test_select_profile_maps_new_variants_and_rejects_others(self) -> None:
        for variant, exp in EXPECTED.items():
            self.assertIs(
                bringup.select_profile("e3t_zv902", variant),
                bringup.PROFILES[exp["profile"]],
            )
            with self.assertRaises(ValueError):
                bringup.select_profile("e3t_zv300", variant)
        for unsupported in ("wa020", "wa140", "wa233", "wa520", "wa521", "za530_lite"):
            with self.subTest(unsupported=unsupported):
                with self.assertRaises(ValueError):
                    bringup.select_profile("e3t_zv902", unsupported)
        with self.assertRaises(ValueError):
            bringup.select_profile("e3t_zv902", "bogus_variant")

    def test_expected_ap_sizes_and_preflight(self) -> None:
        for variant, exp in EXPECTED.items():
            key = f"e3t_zv902:{variant}"
            with self.subTest(variant=variant):
                self.assertEqual(bringup.EXPECTED_AP_SIZES[key], exp["ap_size"])
                ok, msg = bringup.evaluate_modem_preflight(
                    product="e3t_zv902",
                    variant=variant,
                    pigeon_type=variant,
                    ap_size=exp["ap_size"],
                    ap_md5="0" * 32,
                    l1c_size=677312,
                    l1c_md5="0" * 32,
                )
                self.assertTrue(ok, msg)
                ok_bad, msg_bad = bringup.evaluate_modem_preflight(
                    product="e3t_zv902",
                    variant=variant,
                    pigeon_type=variant,
                    ap_size=exp["ap_size"] + 1,
                    ap_md5="0" * 32,
                    l1c_size=677312,
                    l1c_md5="0" * 32,
                )
                self.assertFalse(ok_bad)
                self.assertIn(f"{exp['ap_size']}B", msg_bad)

    def test_build_stages_redirects_seven_files_for_new_variants(self) -> None:
        for variant in EXPECTED:
            with self.subTest(variant=variant):
                stages = bringup.build_stages(variant)
                self.assertEqual(len(stages), 12)
                self.assertEqual(
                    bringup.stage_path(stages, "modem-sparrow-ap"),
                    f"/vendor/modem_firmware/sparrow2/{variant}/ap.img",
                )
                self.assertEqual(
                    bringup.stage_path(stages, "modem-sparrow-l1c"),
                    f"/vendor/modem_firmware/sparrow2/{variant}/l1c.img",
                )
                self.assertEqual(
                    bringup.stage_path(stages, "modem-pub_key"),
                    "/vendor/modem_firmware/sparrow2/bootarea.img",
                )
                self.assertEqual(
                    bringup.stage_path(stages, "modem-sparrow-info"),
                    "/cali/sdr/nvram/share_info.bin",
                )

    def test_stage_dir_auto_default_for_g3_1600_and_n3(self) -> None:
        g3_1600 = "e3t_zv902\ne3t_zv902-userdebug 9 PD1A.180720.031 38460 test-keys\n38460\nEnforcing\n"
        self.assertEqual(
            bringup.choose_stage_dir("e3t_zv902", device_facts=g3_1600),
            "/data/local/odji",
        )
        g3_1400 = "e3t_zv902\n... 32055 ...\n32055\nPermissive\n"
        self.assertEqual(
            bringup.choose_stage_dir("e3t_zv902", device_facts=g3_1400),
            "/data/local/tmp",
        )
        self.assertEqual(
            bringup.choose_stage_dir("e3t_zv300", device_facts="e3t_zv300\n29024\nEnforcing\n"),
            "/data/local/tmp",
        )
        self.assertEqual(
            bringup.choose_stage_dir(
                "e3t_zv902", requested="/data/local/tmp", device_facts=g3_1600
            ),
            "/data/local/tmp",
        )
        self.assertEqual(
            bringup.choose_stage_dir(
                "e3t_zv902", env_value="/data/local/custom", device_facts=g3_1600
            ),
            "/data/local/custom",
        )


if __name__ == "__main__":
    unittest.main()
