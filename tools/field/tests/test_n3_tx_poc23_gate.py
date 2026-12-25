"""Host-only tests for the POC 2.3 pwr.bin table-0 offline gate."""
from __future__ import annotations

import ast
import hashlib
import io
import json
import struct
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools" / "field"))
sys.path.insert(0, str(ROOT / "sdr"))
import n3_tx_poc23_gate as gate  # noqa: E402
import pwr_tables  # noqa: E402


class SchemaAndAttestationTests(unittest.TestCase):
    def test_complete_plan_and_backup_pass(self):
        results = gate.evaluate(gate._valid_plan(), gate._valid_backup())
        self.assertEqual([r.name for r in results], [
            "plan schema/attestations", "table 0 request plan",
            "baseline/readback/restore proof", "hook write guard and build",
            "backup manifest",
        ])
        self.assertTrue(all(r.ok for r in results),
                        [r for r in results if not r.ok])

    def test_missing_keys_and_wrong_flags_fail(self):
        for key in sorted(gate.REQUIRED_KEYS):
            plan = gate._valid_plan()
            del plan[key]
            with self.subTest(missing=key):
                self.assertTrue(gate.validate_plan_schema(plan))
        for key in ("dry_run", *gate.REQUIRED_TRUE, *gate.REQUIRED_FALSE):
            plan = gate._valid_plan()
            plan[key] = not plan[key]
            with self.subTest(key=key):
                self.assertTrue(gate.validate_plan_schema(plan))
                self.assertFalse(all(
                    r.ok for r in gate.evaluate(plan, gate._valid_backup())))

    def test_non_23_claims_and_unknown_keys_fail(self):
        for value in ("2.1", "2.2", "2.4", 2.3, "", None):
            plan = gate._valid_plan()
            plan["tx_poc"] = value
            with self.subTest(tx_poc=value):
                self.assertTrue(gate.validate_plan_schema(plan))
        plan = gate._valid_plan()
        plan["unexpected"] = 1
        self.assertIn("unknown plan keys", " ".join(gate.validate_plan_schema(plan)))
        for key in ("tx_trigger", "execute_tx", "dma_trigger", "flash_write"):
            plan = gate._valid_plan()
            plan[key] = True
            with self.subTest(key=key):
                self.assertTrue(gate.validate_plan_schema(plan))

    def test_target_device_profile_attestation(self):
        for target in ("n3-0900", "n3-1000", "n3-1100", "g3-1400", "g3-1600", ""):
            plan = gate._valid_plan()
            plan["target"] = target
            with self.subTest(target=target):
                self.assertTrue(gate.validate_plan_schema(plan))
        for device, profile in (
            ("e3t_zv902", "e3t_zv300_1300"),
            ("e3t_zv300", "e3t_zv300_1000"),
            ("e3t_zv300", "e3t_zv902_wm1695"),
            ("", "e3t_zv300_1300"),
            ("e3t_zv300", ""),
        ):
            plan = gate._valid_plan()
            plan["device"] = device
            plan["profile"] = profile
            with self.subTest(device=device, profile=profile):
                self.assertTrue(gate.validate_plan_schema(plan))
        self.assertEqual(gate.TARGETS["n3-1300"]["device"], "e3t_zv300")
        self.assertEqual(gate.TARGETS["n3-1300"]["profile"], "e3t_zv300_1300")

    def test_invalid_values_and_forbidden_variant_tokens_fail(self):
        for key, value in (
            ("attenuator_db", 0), ("attenuator_db", -1),
            ("attenuator_db", True), ("attenuator_db", "30"),
            ("reference_receiver", ""), ("restore_plan", " "),
            ("notes", 5), ("table_index", 1), ("table_index", -1),
            ("table_index", True), ("table_index", "0"),
            ("table_base", 0x73002000), ("table_base", True),
            ("table_length", 4096), ("table_length", True),
            ("baseline_table_md5", "0" * 31),
            ("baseline_file_md5", "G" * 32),
            ("target_table_md5", ""),
        ):
            plan = gate._valid_plan()
            plan[key] = value
            with self.subTest(key=key, value=value):
                self.assertTrue(gate.validate_plan_schema(plan))
        for token in ("_tx.bin", "ODJI_TX_ENABLE=1", "s2_ap_hook_tx.bin",
                      "CMD_TX", "CMD_BENCH_TX", "tx_trigger",
                      "0x52081000", "0x50013000"):
            for field in ("notes", "reference_receiver", "restore_plan"):
                plan = gate._valid_plan()
                plan[field] = f"please run {token}"
                with self.subTest(token=token, field=field):
                    self.assertTrue(gate.validate_plan_schema(plan))


class RequestPlanTests(unittest.TestCase):
    def test_exact_32_request_plan_and_string_form_pass(self):
        plan = gate._valid_plan()
        self.assertEqual(gate.validate_request_plan(plan), [])
        self.assertEqual(len(plan["requests"]), 32)
        for req in plan["requests"]:
            self.assertEqual(req["cmd"], "w32batch")
            self.assertEqual(len(req["pairs"]), 64)
        flat = [addr for req in plan["requests"] for addr, _ in req["pairs"]]
        self.assertEqual(flat, [gate.TABLE_BASE + i * 4 for i in range(2048)])
        # The text format emitted by sdr/pwr_tables.py plan is also accepted.
        baseline, target = gate._valid_payloads()
        requests = []
        for req in gate.requests_from_payload(target):
            pairs = " ".join(f"{a:08x}={v:08x}" for a, v in req["pairs"])
            requests.append(f"w32batch 64 {pairs}")
        plan2 = dict(plan)
        plan2["requests"] = requests
        self.assertEqual(gate.validate_request_plan(plan2), [])
        self.assertTrue(all(r.ok for r in gate.evaluate(
            plan2, gate._valid_backup())))

    def test_request_count_pair_count_and_command_rejected(self):
        for count in (0, 1, 31, 33):
            plan = gate._valid_plan()
            if count < len(plan["requests"]):
                plan["requests"] = plan["requests"][:count]
            else:
                plan["requests"].append(plan["requests"][-1])
            with self.subTest(count=count):
                self.assertTrue(gate.validate_request_plan(plan))
        plan = gate._valid_plan()
        plan["requests"][0]["pairs"].pop()
        self.assertTrue(gate.validate_request_plan(plan))
        plan = gate._valid_plan()
        plan["requests"][0]["pairs"].append([0x73001ffc, 0])
        self.assertTrue(gate.validate_request_plan(plan))
        for cmd in ("CMD_TX", "CMD_BENCH_TX", "CMD_W32", "tx", "", None):
            plan = gate._valid_plan()
            plan["requests"][0]["cmd"] = cmd
            with self.subTest(cmd=cmd):
                self.assertTrue(gate.validate_request_plan(plan))
        plan = gate._valid_plan()
        plan["requests"][0]["extra"] = 1
        self.assertTrue(gate.validate_request_plan(plan))
        plan = gate._valid_plan()
        plan["requests"] = "w32batch"
        self.assertTrue(gate.validate_request_plan(plan))

    def test_request_string_malformed_rejected(self):
        base = gate._valid_plan()
        req0 = base["requests"][0]
        pairs = " ".join(f"{a:08x}={v:08x}" for a, v in req0["pairs"])
        bad_strings = [
            f"w32batch 63 {pairs}",
            f"w32batch 64 {pairs} 73000000=0",
            f"CMD_TX 64 {pairs}",
            f"w32batch 64 {pairs.replace('=', ':', 1)}",
            f"w32batch 64 {pairs} extra=zz",
            f"w32batch 64 {pairs}\n",
            "w32batch 64",
            "",
        ]
        for text in bad_strings:
            plan = gate._valid_plan()
            plan["requests"][0] = text
            with self.subTest(text=text[:30]):
                self.assertTrue(gate.validate_request_plan(plan))

    def test_order_duplicates_and_wrong_addresses_rejected(self):
        plan = gate._valid_plan()
        plan["requests"][0], plan["requests"][1] = (
            plan["requests"][1], plan["requests"][0])
        self.assertTrue(gate.validate_request_plan(plan))

        plan = gate._valid_plan()
        plan["requests"][0]["pairs"][1] = list(plan["requests"][0]["pairs"][0])
        self.assertTrue(gate.validate_request_plan(plan))

        plan = gate._valid_plan()
        plan["requests"][0]["pairs"][0][0] += 4
        self.assertTrue(gate.validate_request_plan(plan))

        plan = gate._valid_plan()
        plan["requests"][-1]["pairs"][-1][0] = gate.TABLE_LIMIT
        self.assertTrue(gate.validate_request_plan(plan))

    def test_blocks_1_to_14_and_other_write_ranges_rejected(self):
        self.assertIsNone(gate.validate_write_address(gate.TABLE_BASE))
        self.assertIsNone(gate.validate_write_address(gate.TABLE_LIMIT - 4))
        self.assertIn("aligned", gate.validate_write_address(gate.TABLE_LIMIT - 1))
        for block in range(1, 15):
            addr = gate.TABLE_BASE + block * gate.BLOCK_STRIDE
            with self.subTest(block=block):
                issue = gate.validate_write_address(addr)
                self.assertIsNotNone(issue)
                self.assertIn(f"block {block}", issue)
                plan = gate._valid_plan()
                plan["requests"][block - 1]["pairs"][0][0] = addr
                self.assertTrue(gate.validate_request_plan(plan))
        for addr, expected in (
            (0x72FFFFFC, "outside mapped SHARERAM/normal RAM"),
            (gate.TABLE_BASE - 4, "outside mapped SHARERAM/normal RAM"),
            (0x73008000, "block 4"),
            (0x73020000, "mapped SHARERAM"),
            (0x73100000, "mapped SHARERAM"),
            (0x733FFFFC, "mapped SHARERAM"),
            (0x73400000, "outside mapped SHARERAM/normal RAM"),
            (0x00000000, "outside mapped SHARERAM/normal RAM"),
            (0x20000000, "outside mapped SHARERAM/normal RAM"),
            (0x61180000, "outside mapped SHARERAM/normal RAM"),
            (0x50013150, "CP/TX core release"),
            (0x52080000, "TXDFE"),
            (0x52081000, "TXDFE"),
            (0x73000002, "aligned"),
            (0x100000000, "uint32"),
            (True, "integer"),
            ("0x73000000", "integer"),
        ):
            with self.subTest(addr=addr):
                issue = gate.validate_write_address(addr)
                self.assertIsNotNone(issue)
                self.assertIn(expected, issue)

        bad = gate._valid_plan()
        bad["requests"][0]["pairs"][0][0] = 0x52081000
        self.assertFalse(all(r.ok for r in gate.evaluate(
            bad, gate._valid_backup())))

    def test_request_values_and_payload_md5_checked(self):
        for value in (-1, 0x100000000, True, "1", None):
            plan = gate._valid_plan()
            plan["requests"][0]["pairs"][0][1] = value
            with self.subTest(value=value):
                self.assertTrue(gate.validate_request_plan(plan))
        plan = gate._valid_plan()
        plan["requests"][0]["pairs"][0][1] ^= 1
        self.assertTrue(gate.validate_request_plan(plan))
        self.assertFalse(all(r.ok for r in gate.evaluate(
            plan, gate._valid_backup())))
        # A coherent new payload with matching hashes still passes the offline schema.
        target = bytearray(gate._valid_payloads()[1])
        target[0] ^= 1
        payload = bytes(target)
        new_md5 = hashlib.md5(payload).hexdigest()
        plan = gate._valid_plan()
        plan["requests"] = gate.requests_from_payload(payload)
        plan["target_table_md5"] = new_md5
        plan["readback_after_md5"] = new_md5
        self.assertEqual(gate.validate_plan_schema(plan), [])


class ProofTests(unittest.TestCase):
    def test_baseline_readback_restore_proof_mismatches_rejected(self):
        for key, value in (
            ("baseline_table_md5", "0" * 32),
            ("baseline_file_md5", "1" * 32),
            ("target_table_md5", "2" * 32),
            ("readback_before_md5", "3" * 32),
            ("readback_after_md5", "4" * 32),
            ("readback_address", 0x73002000),
            ("readback_length", 4096),
            ("restore_status", 1),
            ("restore_status", -1),
            ("restore_status", True),
            ("restore_verified", False),
            ("restore_table_md5", "5" * 32),
            ("restore_file_md5", "6" * 32),
        ):
            plan = gate._valid_plan()
            plan[key] = value
            with self.subTest(key=key, value=value):
                self.assertTrue(gate.validate_plan_schema(plan))
                self.assertFalse(all(r.ok for r in gate.evaluate(
                    plan, gate._valid_backup())))
        for key in ("restore_plan",):
            plan = gate._valid_plan()
            plan[key] = ""
            self.assertTrue(gate.validate_plan_schema(plan))
        plan = gate._valid_plan()
        plan["restore_status"] = 0.0
        self.assertTrue(gate.validate_plan_schema(plan))

    def test_optional_pwr_file_md5_and_table0_checked(self):
        baseline, target = gate._valid_payloads()
        tables = [baseline] + [
            struct.pack(f"<{gate.TABLE_LENGTH}b", *([-100] * gate.TABLE_LENGTH))
            for _ in range(pwr_tables.REC_COUNT - 1)
        ]
        blob = pwr_tables.build_container(tables)
        plan = gate._valid_plan()
        plan["baseline_file_md5"] = hashlib.md5(blob).hexdigest()
        plan["restore_file_md5"] = plan["baseline_file_md5"]
        plan["baseline_table_md5"] = hashlib.md5(baseline).hexdigest()
        plan["readback_before_md5"] = plan["baseline_table_md5"]
        plan["restore_table_md5"] = plan["baseline_table_md5"]
        with tempfile.TemporaryDirectory() as td:
            pwr = Path(td) / "pwr.bin"
            pwr.write_bytes(blob)
            results = gate.evaluate(plan, gate._valid_backup(), pwr_file=pwr)
            self.assertTrue(all(r.ok for r in results),
                            [r for r in results if not r.ok])
            # Corrupt file md5 and wrong table-0 md5 fail closed.
            corrupt = bytearray(blob)
            corrupt[-1] ^= 1
            pwr.write_bytes(bytes(corrupt))
            self.assertTrue(gate.validate_baseline_restore_proof(
                plan, pwr_file=pwr))
            pwr.write_bytes(blob)
            bad = dict(plan)
            bad["baseline_table_md5"] = "0" * 32
            self.assertTrue(gate.validate_baseline_restore_proof(
                bad, pwr_file=pwr))
            # Wrong SDRH load base fails.
            wrong_base = bytearray(blob)
            struct.pack_into("<I", wrong_base, 0x18, 0x73002000)
            pwr.write_bytes(bytes(wrong_base))
            bad = dict(plan)
            bad["baseline_file_md5"] = hashlib.md5(bytes(wrong_base)).hexdigest()
            bad["restore_file_md5"] = bad["baseline_file_md5"]
            self.assertTrue(gate.validate_baseline_restore_proof(
                bad, pwr_file=pwr))

    def test_pwr_tables_plan_output_interoperates_with_gate(self):
        baseline, target = gate._valid_payloads()
        tables = [baseline] + [
            struct.pack(f"<{gate.TABLE_LENGTH}b", *([-100] * gate.TABLE_LENGTH))
            for _ in range(pwr_tables.REC_COUNT - 1)
        ]
        blob = pwr_tables.build_container(tables)
        with tempfile.TemporaryDirectory() as td:
            pwr = Path(td) / "pwr.bin"
            pwr.write_bytes(blob)
            target_path = Path(td) / "target.bin"
            target_path.write_bytes(target)
            out = io.StringIO()
            with redirect_stdout(out):
                self.assertEqual(
                    pwr_tables.cmd_plan(str(pwr), 0, str(target_path), False), 0)
        lines = [line.strip() for line in out.getvalue().splitlines()
                 if line.strip().startswith("w32batch ")]
        self.assertEqual(len(lines), 32)
        plan = gate._valid_plan()
        plan["requests"] = lines
        self.assertEqual(gate.validate_request_plan(plan), [])


class HookSourceTests(unittest.TestCase):
    def _fake_root(self, td: str) -> Path:
        root = Path(td)
        (root / "sdr").mkdir()
        (root / "sdr/s2_write_guard.h").write_text(
            "#define ODJI_CP_TX_RELEASE_FIRST 0x50013150u\n"
            "#define ODJI_CP_TX_RELEASE_END 0x50013160u\n"
            "static inline int odji_is_write_forbidden(uint32_t addr) {\n"
            "    return addr >= ODJI_CP_TX_RELEASE_FIRST && addr < ODJI_CP_TX_RELEASE_END;\n"
            "}\n", encoding="utf-8")
        (root / "sdr/s2_ap_hook.c").write_text(
            '#include "s2_write_guard.h"\n'
            "if (odji_is_write_forbidden(addr)) {}\n"
            "if (odji_is_write_forbidden(a)) {}\n", encoding="utf-8")
        (root / "sdr/build.sh").write_text(
            "s2_ap_hook.c s2_ap_hook_n3_1000.bin -DTARGET_N3_1000 "
            "test_tx_guard.c\n", encoding="utf-8")
        return root

    def test_real_repo_hook_sources_pass(self):
        self.assertEqual(gate.check_hook_sources("n3-1300"), [])
        self.assertTrue(gate.check_hook_sources("n3-1000"))

    def test_hook_guard_tampering_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = self._fake_root(td)
            self.assertEqual(gate.check_hook_sources("n3-1300", root=root), [])
            guard = root / "sdr/s2_write_guard.h"
            guard.write_text(
                "#define ODJI_CP_TX_RELEASE_FIRST 0x50013150u\n"
                "#define ODJI_CP_TX_RELEASE_END 0x50013160u\n"
                "static inline int odji_is_write_forbidden(uint32_t addr) {\n"
                "    return addr >= 0x52080000u;\n"
                "}\n", encoding="utf-8")
            self.assertIn("blocks TXDFE", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))
            guard.write_text(
                "#define ODJI_CP_TX_RELEASE_FIRST 0x50013150u\n"
                "#define ODJI_CP_TX_RELEASE_END 0x50013160u\n"
                "#if defined(TARGET_G3_1400)\n"
                "static inline int odji_is_write_forbidden(uint32_t addr) {\n"
                "    return addr >= ODJI_CP_TX_RELEASE_FIRST && addr < ODJI_CP_TX_RELEASE_END;\n"
                "}\n", encoding="utf-8")
            self.assertIn("target/MMIO token", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))

    def test_hook_tx_triggers_and_variant_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = self._fake_root(td)
            hook = root / "sdr/s2_ap_hook.c"
            base_hook = hook.read_text(encoding="utf-8")
            for token in ("CMD_TX", "0x52081000u",
                          "0x50013000", "ODJI_TX_ENABLE", "_tx.bin",
                          "tx_trigger"):
                hook.write_text(base_hook + f"/* {token} */\n", encoding="utf-8")
                with self.subTest(token=token):
                    self.assertTrue(gate.check_hook_sources(
                        "n3-1300", root=root), token)
            hook.write_text(base_hook, encoding="utf-8")
            hook.write_text(base_hook + "if (CMD_TX) {}\n", encoding="utf-8")
            self.assertIn("TX trigger", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))
            hook.write_text(
                '#include "s2_write_guard.h"\n'
                "int x = odji_is_write_forbidden(1);\n", encoding="utf-8")
            self.assertIn("call the guard", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))
            hook.write_text(
                '#include "s2_write_guard.h"\nstatic int is_write_forbidden(int a){return 0;}\n'
                "odji_is_write_forbidden(a); odji_is_write_forbidden(b);\n",
                encoding="utf-8")
            self.assertIn("private copy", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))

    def test_build_variant_and_coverage_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = self._fake_root(td)
            build = root / "sdr/build.sh"
            base = build.read_text(encoding="utf-8")
            for token in ("ODJI_TX_ENABLE=1", "s2_ap_hook_tx.bin", "_tx.bin"):
                build.write_text(base + f"\n{token}\n", encoding="utf-8")
                with self.subTest(token=token):
                    self.assertTrue(gate.check_hook_sources(
                        "n3-1300", root=root))
            build.write_text("s2_ap_hook.c test_tx_guard.c\n", encoding="utf-8")
            self.assertIn("does not build", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))
            self.assertIn("does not pass", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))
            build.write_text(
                "s2_ap_hook.c s2_ap_hook_n3_1000.bin -DTARGET_N3_1000\n",
                encoding="utf-8")
            self.assertIn("test_tx_guard.c", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))
            (root / "sdr/s2_ap_hook_tx.bin").write_bytes(b"\0")
            self.assertIn("TX-only hook artifact", " ".join(
                gate.check_hook_sources("n3-1300", root=root)))


class BackupManifestTests(unittest.TestCase):
    def test_valid_manifest_and_backup_dir_images_pass(self):
        self.assertEqual(
            gate.validate_backup_manifest_data(
                gate._valid_backup(), "n3-1300"), [])
        with tempfile.TemporaryDirectory() as td:
            bdir = Path(td)
            data = gate._valid_backup()
            for name in gate.BACKUP_PARTS:
                payload = f"poc23-{name}".encode()
                (bdir / f"{name}.img").write_bytes(payload)
                data["partitions"][name] = {
                    "sha256": hashlib.sha256(payload).hexdigest(),
                    "size": len(payload),
                }
            self.assertEqual(gate.validate_backup_manifest_data(
                data, "n3-1300", backup_dir=bdir), [])
            results = gate.evaluate(
                gate._valid_plan(), data, backup_dir=bdir)
            self.assertTrue(all(r.ok for r in results))

    def test_manifest_rejects_bad_fields_sha_freshness_and_images(self):
        data = gate._valid_backup()
        data["device"]["device"] = "e3t_zv902"
        self.assertTrue(gate.validate_backup_manifest_data(data, "n3-1300"))
        for key in ("created_by", "device_class", "created"):
            data = gate._valid_backup()
            data[key] = ""
            with self.subTest(key=key):
                self.assertTrue(gate.validate_backup_manifest_data(data, "n3-1300"))
        for part in gate.BACKUP_PARTS:
            data = gate._valid_backup()
            del data["partitions"][part]
            with self.subTest(part=part):
                self.assertTrue(gate.validate_backup_manifest_data(data, "n3-1300"))
        for bad in ("", "0" * 63, "G" * 64):
            data = gate._valid_backup()
            data["partitions"]["gpt"]["sha256"] = bad
            self.assertTrue(gate.validate_backup_manifest_data(data, "n3-1300"))
        for created in ("2020-01-01T00:00:00+0000",
                        "2999-01-01T00:00:00+0000",
                        "2026-12-24T00:00:00", "bad"):
            data = gate._valid_backup()
            data["created"] = created
            with self.subTest(created=created):
                self.assertTrue(gate.validate_backup_manifest_data(data, "n3-1300"))
        data = gate._valid_backup()
        data["device"]["incremental"] = "32056"
        self.assertTrue(gate.validate_backup_manifest_data(data, "n3-1300"))
        data = gate._valid_backup()
        data["partitions"]["env"]["size"] = True
        self.assertTrue(gate.validate_backup_manifest_data(data, "n3-1300"))
        self.assertTrue(gate.validate_backup_manifest_data([], "n3-1300"))
        self.assertTrue(gate.validate_backup_manifest_data(
            gate._valid_backup(), "n3-1000"))
        with tempfile.TemporaryDirectory() as td:
            bdir = Path(td)
            data = gate._valid_backup()
            for name in gate.BACKUP_PARTS:
                payload = name.encode()
                (bdir / f"{name}.img").write_bytes(payload)
                data["partitions"][name] = {
                    "sha256": hashlib.sha256(payload).hexdigest(),
                    "size": len(payload),
                }
            (bdir / "boot1.img").write_bytes(b"wrong")
            self.assertTrue(gate.validate_backup_manifest_data(
                data, "n3-1300", backup_dir=bdir))
            (bdir / "boot1.img").unlink()
            self.assertTrue(gate.validate_backup_manifest_data(
                data, "n3-1300", backup_dir=bdir))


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
                json.dumps(gate._valid_backup()), encoding="utf-8")
            plan_path = tmp / "plan.json"
            plan_path.write_text(json.dumps(gate._valid_plan()), encoding="utf-8")
            self.assertEqual(
                gate.main(["--plan", str(plan_path), "--backup", str(backup)]), 0)
            blocked = gate._valid_plan()
            blocked["execute"] = True
            plan_path.write_text(json.dumps(blocked), encoding="utf-8")
            self.assertEqual(
                gate.main(["--plan", str(plan_path), "--backup", str(backup)]), 1)
            blocked = gate._valid_plan()
            blocked["requests"][1]["pairs"][0][0] = 0x73002000
            plan_path.write_text(json.dumps(blocked), encoding="utf-8")
            self.assertEqual(
                gate.main(["--plan", str(plan_path), "--backup", str(backup)]), 1)

    def test_cli_pwr_file_validation(self):
        baseline, _target = gate._valid_payloads()
        tables = [baseline] + [
            struct.pack(f"<{gate.TABLE_LENGTH}b", *([-100] * gate.TABLE_LENGTH))
            for _ in range(pwr_tables.REC_COUNT - 1)
        ]
        blob = pwr_tables.build_container(tables)
        plan = gate._valid_plan()
        plan["baseline_file_md5"] = hashlib.md5(blob).hexdigest()
        plan["restore_file_md5"] = plan["baseline_file_md5"]
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td)
            backup = tmp / "backup"
            backup.mkdir()
            (backup / "manifest.json").write_text(
                json.dumps(gate._valid_backup()), encoding="utf-8")
            plan_path = tmp / "plan.json"
            plan_path.write_text(json.dumps(plan), encoding="utf-8")
            pwr = tmp / "pwr.bin"
            pwr.write_bytes(blob)
            self.assertEqual(gate.main([
                "--plan", str(plan_path), "--backup", str(backup),
                "--pwr-file", str(pwr)]), 0)
            pwr.write_bytes(blob[:-1])
            self.assertEqual(gate.main([
                "--plan", str(plan_path), "--backup", str(backup),
                "--pwr-file", str(pwr)]), 1)

    def test_gate_is_host_only_policy(self):
        source = (ROOT / "tools/field/n3_tx_poc23_gate.py").read_text(encoding="utf-8")
        tree = ast.parse(source)
        imports = set()
        for node in ast.walk(tree):
            if isinstance(node, ast.Import):
                imports.update(alias.name.split(".")[0] for alias in node.names)
            elif isinstance(node, ast.ImportFrom) and node.module:
                imports.add(node.module.split(".")[0])
        allowed = {"__future__", "argparse", "dataclasses", "datetime",
                   "hashlib", "json", "pathlib", "struct", "sys"}
        self.assertTrue(imports <= allowed, sorted(imports - allowed))
        for token in ("subprocess", "socket", "ctypes", "write_mmio",
                      "s2_usb3_ctl", "USBDEVFS", "ioctl(", "adb shell"):
            self.assertNotIn(token, source)
        self.assertIn("no TX trigger exists in this tool", source)
        self.assertIn("does not authorize radiation or execution", source)


class StaticHookContractTests(unittest.TestCase):
    def setUp(self):
        self.hook = (ROOT / "sdr/s2_ap_hook.c").read_text(encoding="utf-8")
        self.guard = (ROOT / "sdr/s2_write_guard.h").read_text(encoding="utf-8")
        self.build = (ROOT / "sdr/build.sh").read_text(encoding="utf-8")

    def test_write_guard_calls_and_batch_bounds(self):
        h = self.hook
        self.assertIn('"s2_write_guard.h"', h)
        self.assertEqual(h.count("odji_is_write_forbidden("), 2)
        self.assertIn("if (odji_is_write_forbidden(addr))", h)
        self.assertIn("send_rsp(opened, CMD_W32, 0xe0000001u, &err, 4u);", h)
        self.assertIn("if (pairs > 64u) pairs = 64u;", h)
        self.assertIn("if (odji_is_write_forbidden(a)) continue;", h)
        self.assertLess(h.index("if (odji_is_write_forbidden(addr))"),
                        h.index("REG32(addr) = req->a1;"))
        self.assertLess(h.index("if (odji_is_write_forbidden(a)) continue;"),
                        h.index("REG32(a) = kv[i * 2u + 1u];"))
        self.assertIn("return addr >= ODJI_CP_TX_RELEASE_FIRST && addr < ODJI_CP_TX_RELEASE_END;",
                      self.guard)

    def test_cmd_bench_tx_static_bounds_finding_remains_documented(self):
        # CMD_BENCH_TX is a bulk-IN throughput benchmark, not RF TX, but its
        # handler currently accepts unbounded total/src (F4 comment is stale).
        self.assertIn("case CMD_BENCH_TX:", self.hook)
        self.assertIn("uint32_t total = req->a0 ? req->a0 : 0x00400000u;", self.hook)
        self.assertIn("uint32_t src   = req->a1 ? req->a1 : IQ_DUMP_DST;", self.hook)
        self.assertIn("#define IQ_DUMP_MAX         0x001e8000u  /* CMD_READ_MEM clamp */",
                      self.hook)
        self.assertIn("if (len > IQ_DUMP_MAX) len = IQ_DUMP_MAX;", self.hook)
        tx_path = (ROOT / "findings/sdr/tx-path.md").read_text(encoding="utf-8")
        self.assertIn("CMD_BENCH_TX", tx_path)
        self.assertIn("unbounded", tx_path)
        self.assertIn("0x1e000", tx_path)

    def test_no_tx_trigger_or_variant_in_default_tree(self):
        for text, label in ((self.hook, "hook"), (self.guard, "guard"),
                            (self.build, "build")):
            for token in ("ODJI_TX_ENABLE", "_tx.bin", "s2_ap_hook_tx"):
                self.assertNotIn(token, text, f"{label} contains {token}")
        self.assertNotIn("CMD_TX", self.hook)
        self.assertNotIn("0x52081000", self.hook)
        self.assertNotIn("0x50013000", self.hook)
        self.assertNotIn("0x52081000", self.guard)
        self.assertNotIn("0x50013000", self.guard)

    def test_pwr_tables_requests_match_gate_constant(self):
        self.assertEqual(pwr_tables.PAIRS_PER_TABLE, gate.REQUESTS_PER_TABLE)
        self.assertEqual(pwr_tables.HOOK_BATCH_PAIRS, gate.HOOK_BATCH_PAIRS)
        self.assertEqual(pwr_tables.TABLE_LEN, gate.TABLE_LENGTH)
        self.assertEqual(pwr_tables.LOAD_BASE, gate.TABLE_BASE)


if __name__ == "__main__":
    unittest.main()
