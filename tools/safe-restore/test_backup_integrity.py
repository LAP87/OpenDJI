"""Host-only recovery checks. All I/O uses disposable files, never a device."""
from contextlib import redirect_stdout
import hashlib
import io
import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


HERE = Path(__file__).resolve().parent
CLI = HERE / "safe_restore.py"


def local_module(name):
    spec = importlib.util.spec_from_file_location(name, HERE / (name + ".py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class BackupIntegrity(unittest.TestCase):
    def setUp(self):
        scope = tempfile.TemporaryDirectory()
        self.addCleanup(scope.cleanup)
        self.root = Path(scope.name)
        self.source = self.root / "source"
        self.source.mkdir()
        self.out = self.root / "copy"
        self.sample = self.source / "sample.img"
        self.sample.write_bytes(b"alpha")

    def cli(self, operation, *args, rc=0):
        self.assertIn(operation, ("backup", "verify"))
        cmd = [sys.executable, "-IB", str(CLI), operation, "--map", str(self.source)]
        cmd.extend(["--out", str(self.out)] if operation == "backup" else [str(self.out)])
        # Also supply a nonexistent transport in case a regression ignores --map.
        cmd.extend([*args, "--adb", str(self.root / "no-device-transport")])
        r = subprocess.run(cmd, cwd=self.root, capture_output=True, timeout=20,
                           text=True, encoding="utf-8", errors="replace")
        self.assertNotIn("Traceback", r.stderr, r.stderr)
        self.assertEqual(r.returncode, rc, r.stdout + r.stderr)
        return r.stdout

    def manifest(self):
        return json.loads((self.out / "manifest.json").read_text())

    def test_partial_selection_is_incomplete(self):
        text = self.cli("backup", "--partitions", "sample", "absent", rc=1)
        self.assertIn("absent", text)
        self.assertNotIn("backup complete", text)
        self.assertEqual(set(self.manifest()["partitions"]), {"sample"})
        self.assertIn("INCOMPLETE", self.cli("verify", rc=1))
        (self.source / "absent.img").write_bytes(b"new")
        self.cli("backup", "--resume", "--partitions", "sample", "absent")
        self.cli("verify", "--live")

    def test_zero_available_does_not_replace_existing_manifest(self):
        self.cli("backup", "--partitions", "sample")
        old = (self.out / "manifest.json").read_bytes()
        text = self.cli("backup", "--partitions", "absent", rc=1)
        self.assertNotIn("backup complete", text)
        self.assertEqual((self.out / "manifest.json").read_bytes(), old)

    def test_completely_missing_selection_has_no_success(self):
        text = self.cli("backup", "--partitions", "absent", rc=1)
        self.assertNotIn("backup complete", text)
        self.assertFalse((self.out / "manifest.json").exists())

    def test_explicit_empty_selection_is_invalid(self):
        self.cli("backup", "--partitions", rc=2)

    def test_empty_manifest_is_not_verified(self):
        self.out.mkdir()
        (self.out / "manifest.json").write_text('{"partitions":{}}')
        self.cli("verify", rc=1)

    def test_lost_source_during_comparison(self):
        self.cli("backup", "--partitions", "sample")
        self.sample.unlink()
        self.assertIn("image ok", self.cli("verify"))
        self.assertIn("device read failed", self.cli("verify", "--live", rc=1))

    def test_local_and_source_divergence_are_distinct(self):
        self.cli("backup", "--partitions", "sample")
        self.sample.write_bytes(b"bravo")
        # Resume is deliberately a local cache check, not a new source comparison.
        text = self.cli("backup", "--resume", "--partitions", "sample")
        self.assertIn("local", text.lower())
        self.assertEqual((self.out / "sample.img").read_bytes(), b"alpha")
        self.assertIn("DIFFERS", self.cli("verify", "--live", rc=1))
        (self.out / "sample.img").write_bytes(b"delta")
        self.assertIn("CORRUPT", self.cli("verify", rc=1))
        self.cli("backup", "--resume", "--partitions", "sample")
        self.cli("verify", "--live")

    def test_single_read_has_no_stability_claim(self):
        text = self.cli("backup", "--no-reread", "--partitions", "sample")
        self.assertIsNone(self.manifest()["partitions"]["sample"]["stable"])
        self.assertNotIn("double-verified", text)
        self.assertIn("not re-read", self.cli("verify"))

    def test_incomplete_run_and_staging_file(self):
        self.cli("backup", "--partitions", "sample")
        man = self.manifest()
        man["last_backup"]["status"] = "in_progress"
        (self.out / "manifest.json").write_text(json.dumps(man))
        (self.out / "sample.img.part").write_bytes(b"al")
        self.assertIn("INCOMPLETE", self.cli("verify", rc=1))
        self.cli("backup", "--resume", "--partitions", "sample")
        self.cli("verify", "--live")

    def test_interrupted_refresh_preserves_previous_image(self):
        mod = local_module("safe_restore")
        self.cli("backup", "--partitions", "sample")
        self.sample.write_bytes(b"new content")

        def stop_after_prefix(_map, _name):
            yield b"new"
            raise KeyboardInterrupt

        command = ["tool", "backup", "--map", str(self.source), "--out", str(self.out),
                   "--partitions", "sample", "--adb", str(self.root / "no-transport")]
        with patch.object(sys, "argv", command), patch.object(mod.Map, "read_stream", stop_after_prefix):
            with redirect_stdout(io.StringIO()), self.assertRaises(KeyboardInterrupt):
                mod.main()
        self.assertEqual((self.out / "sample.img").read_bytes(), b"alpha")
        self.assertEqual((self.out / "sample.img.part").read_bytes(), b"new")
        self.assertEqual(self.manifest()["last_backup"]["status"], "in_progress")
        self.assertIn("INCOMPLETE", self.cli("verify", rc=1))
        self.cli("backup", "--resume", "--partitions", "sample")
        self.assertFalse((self.out / "sample.img.part").exists())
        self.assertEqual((self.out / "sample.img").read_bytes(), b"new content")
        self.cli("verify", "--live")

    def test_partial_refresh_cannot_hide_behind_old_files(self):
        second = self.source / "second.img"
        second.write_bytes(b"old")
        self.cli("backup", "--partitions", "sample", "second")
        second.unlink()
        self.cli("backup", "--partitions", "sample", "second", rc=1)
        self.assertEqual((self.out / "second.img").read_bytes(), b"old")
        self.assertIn("INCOMPLETE", self.cli("verify", rc=1))

    def test_snapshot_read_failure_is_not_a_complete_copy(self):
        mod = local_module("safe_restore")
        (self.source / "cache.img").write_bytes(b"data")
        command = ["tool", "backup", "--map", str(self.source), "--out", str(self.out),
                   "--snapshot-live", "--partitions", "cache", "--adb", str(self.root / "no-transport")]
        with patch.object(sys, "argv", command), patch.object(mod.Map, "read_stream",
                                                               side_effect=OSError("interrupted read")):
            with redirect_stdout(io.StringIO()):
                self.assertEqual(mod.main(), 1)
        self.assertEqual(self.manifest()["last_backup"]["failed"], ["cache"])
        self.assertFalse((self.out / "cache.img.part").exists())

    def test_full_scope_and_missing_image(self):
        mod = local_module("safe_restore")
        for name in mod.ALL_PARTS:
            (self.source / (name + ".img")).write_bytes(name.encode() * 5)
        self.cli("backup", "--all", "--snapshot-live")
        parts = self.manifest()["partitions"]
        self.assertEqual(len(parts), 26)
        self.assertEqual(sum(bool(x["snapshot"]) for x in parts.values()), 5)
        self.cli("verify", "--complete")
        damaged = next(iter(parts))
        (self.out / (damaged + ".img")).unlink()
        text = self.cli("verify", "--complete", rc=1)
        self.assertNotIn("[verify] complete:", text)

    def test_default_and_recovery_scopes(self):
        mod = local_module("safe_restore")
        for name in mod.ALL_PARTS:
            (self.source / (name + ".img")).write_bytes(name.encode())
        self.cli("backup")
        self.assertEqual(len(self.manifest()["partitions"]), 15)
        self.cli("verify", "--complete-recovery", rc=1)
        self.cli("backup", "--full")
        self.assertEqual(len(self.manifest()["partitions"]), 21)
        self.cli("verify", "--complete-recovery")
        self.cli("verify", "--complete", rc=1)

    def test_legacy_manifest_still_verifies(self):
        self.out.mkdir()
        data = self.sample.read_bytes()
        (self.out / "sample.img").write_bytes(data)
        entry = {"sha256": hashlib.sha256(data).hexdigest(), "size": len(data)}
        (self.out / "manifest.json").write_text(json.dumps({"partitions": {"sample": entry}}))
        self.cli("verify", "--live")

    def test_media_probe_preserves_other_files(self):
        mod = local_module("media_roundtrip")
        initial = self.sample.read_bytes()
        result = mod.roundtrip(self.source)
        self.assertTrue(result["partial_write_preserved_previous"])
        self.assertTrue(result["immediate_match"])
        self.assertTrue(result["test_directory_removed"])
        self.assertFalse(result["remounted"])
        self.assertEqual(list(self.source.iterdir()), [self.sample])
        self.assertEqual(self.sample.read_bytes(), initial)


if __name__ == "__main__":
    unittest.main()
