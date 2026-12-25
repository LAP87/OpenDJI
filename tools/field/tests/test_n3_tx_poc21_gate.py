"""Host-only tests for the POC 2.1 TX offline gate."""
from __future__ import annotations

import ast
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools" / "field"))
import n3_tx_poc21_gate as gate  # noqa: E402


class SchemaAndAttestationTests(unittest.TestCase):
    def test_complete_plan_and_backup_pass(self):
        results = gate.evaluate(gate._valid_plan(), gate._valid_backup())
        self.assertEqual([r.name for r in results],
                         ["plan schema/attestations", "hook write guard",
                          "backup manifest"])
        self.assertTrue(all(r.ok for r in results),
                        [r for r in results if not r.ok])

    def test_missing_keys_and_wrong_execution_intent_fail(self):
        for key in sorted(gate.REQUIRED_KEYS):
            plan = gate._valid_plan()
            del plan[key]
            with self.subTest(missing=key):
                self.assertTrue(gate.validate_plan_schema(plan))
        for key in ("dry_run", "hardware_access", "radiation", "execute",
                    "operator_owns_hardware", "user_approved", "dummy_load",
                    "start_at_lowest_power", "cp_tx_release_untouched",
                    "descriptor_dma_validated"):
            plan = gate._valid_plan()
            plan[key] = not plan[key]
            with self.subTest(key=key):
                self.assertTrue(gate.validate_plan_schema(plan))
        plan = gate._valid_plan()
        plan["execute"] = True
        self.assertFalse(all(r.ok for r in gate.evaluate(plan, gate._valid_backup())))

    def test_unknown_keys_and_invalid_values_fail(self):
        plan = gate._valid_plan()
        plan["unexpected"] = 1
        self.assertIn("unknown plan keys", " ".join(gate.validate_plan_schema(plan)))
        for key, value in (("tx_poc", "2.2"), ("target", "n3-1100"),
                           ("attenuator_db", 0), ("attenuator_db", -1),
                           ("attenuator_db", True), ("attenuator_db", "30"),
                           ("reference_receiver", ""), ("restore_plan", " "),
                           ("notes", 5)):
            plan = gate._valid_plan()
            plan[key] = value
            with self.subTest(key=key, value=value):
                self.assertTrue(gate.validate_plan_schema(plan))

    def test_targets_map_to_hook_builds_and_real_repo_guard_passes(self):
        self.assertEqual(set(gate.TARGETS), {"n3-0900", "n3-1000", "n3-1300", "g3-1400", "g3-1600"})
        for target, (_dev, binary, macro) in gate.TARGETS.items():
            with self.subTest(target=target):
                self.assertEqual(gate.check_hook_sources(target), [])
                self.assertTrue(binary.endswith(".bin"))
                if target != "n3-0900":
                    self.assertTrue(macro.startswith("-DTARGET_"))

    def test_hook_source_check_rejects_tampering(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / "sdr").mkdir()
            (root / "sdr/s2_write_guard.h").write_text(
                "#define ODJI_CP_TX_RELEASE_FIRST 0x50013150u\n"
                "#define ODJI_CP_TX_RELEASE_END 0x50013160u\n"
                "static inline int odji_is_write_forbidden(uint32_t addr) {\n"
                "    return addr >= 0x52080000u;\n}\n", encoding="utf-8")
            (root / "sdr/s2_ap_hook.c").write_text(
                '#include "s2_write_guard.h"\n'
                "if (odji_is_write_forbidden(addr)) {}\n"
                "if (odji_is_write_forbidden(a)) {}\n", encoding="utf-8")
            (root / "sdr/build.sh").write_text(
                "s2_ap_hook.c s2_ap_hook.bin s2_ap_hook_n3_1000.bin "
                "s2_ap_hook_g3.bin s2_ap_hook_g3_wm1695.bin -DTARGET_N3_1000 "
                "-DTARGET_G3_1400 -DTARGET_G3_WM1695 test_tx_guard.c\n",
                encoding="utf-8")
            issues = gate.check_hook_sources("n3-0900", root=root)
            self.assertIn("blocks TXDFE", " ".join(issues))
            (root / "sdr/s2_ap_hook.c").write_text(
                '#include "s2_write_guard.h"\nif (CMD_TX) {}\n', encoding="utf-8")
            self.assertIn("TX command/DMA trigger",
                          " ".join(gate.check_hook_sources("n3-0900", root=root)))


class BackupManifestTests(unittest.TestCase):
    def test_valid_manifest_passes_all_targets(self):
        for target in gate.TARGETS:
            with self.subTest(target=target):
                self.assertEqual(
                    gate.validate_backup_manifest_data(gate._valid_backup(target), target),
                    [])

    def test_manifest_rejects_wrong_device_and_missing_parts(self):
        data = gate._valid_backup("n3-0900")
        data["device"]["device"] = "e3t_zv902"
        self.assertTrue(gate.validate_backup_manifest_data(data, "n3-0900"))
        for key in ("created_by", "device_class", "created"):
            data = gate._valid_backup("g3-1400")
            data[key] = ""
            self.assertTrue(gate.validate_backup_manifest_data(data, "g3-1400"))
        for part in gate.BACKUP_PARTS:
            data = gate._valid_backup("g3-1600")
            del data["partitions"][part]
            with self.subTest(part=part):
                self.assertTrue(gate.validate_backup_manifest_data(data, "g3-1600"))
        data = gate._valid_backup("g3-1600")
        data["partitions"]["env"]["sha256"] = ""
        self.assertTrue(gate.validate_backup_manifest_data(data, "g3-1600"))
        self.assertTrue(gate.validate_backup_manifest_data([], "g3-1600"))


class CliAndPolicyTests(unittest.TestCase):
    def test_selftest_template_and_default_fail_closed(self):
        self.assertEqual(gate.main(["--selftest"]), 0)
        self.assertEqual(gate.main(["--template"]), 0)
        self.assertEqual(gate.main([]), 2)
        self.assertEqual(gate.main(["--plan", "/nonexistent/plan.json",
                                    "--backup", "/nonexistent"]), 1)

    def test_cli_valid_and_blocked_plan_with_backup_dir(self):
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            backup = tmp / "backup"
            backup.mkdir()
            (backup / "manifest.json").write_text(
                json.dumps(gate._valid_backup("n3-0900")), encoding="utf-8")
            plan_path = tmp / "plan.json"
            plan_path.write_text(json.dumps(gate._valid_plan()), encoding="utf-8")
            self.assertEqual(
                gate.main(["--plan", str(plan_path), "--backup", str(backup)]), 0)
            blocked = gate._valid_plan()
            blocked["radiation"] = True
            plan_path.write_text(json.dumps(blocked), encoding="utf-8")
            self.assertEqual(
                gate.main(["--plan", str(plan_path), "--backup", str(backup)]), 1)

    def test_gate_is_host_only_policy(self):
        source = (ROOT / "tools/field/n3_tx_poc21_gate.py").read_text(encoding="utf-8")
        tree = ast.parse(source)
        imports = set()
        for node in ast.walk(tree):
            if isinstance(node, ast.Import):
                imports.update(alias.name.split(".")[0] for alias in node.names)
            elif isinstance(node, ast.ImportFrom) and node.module:
                imports.add(node.module.split(".")[0])
        allowed = {"__future__", "argparse", "dataclasses", "json", "pathlib", "sys"}
        self.assertTrue(imports <= allowed, sorted(imports - allowed))
        # No live TX write helper or device control surface is present.
        for token in ("write_mmio", "s2_usb3_ctl", "USBDEVFS", "ioctl("):
            self.assertNotIn(token, source)
        self.assertIn("no TX trigger exists in this tool", source)


if __name__ == "__main__":
    unittest.main()
