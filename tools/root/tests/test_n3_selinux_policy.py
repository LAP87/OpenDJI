"""Host tests for n3_selinux_policy.py (no device).

Set ODJI_N3_SEPOLICY to a precompiled_sepolicy pulled from your own unit to also
run the policy extension on it.
"""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import n3_selinux_policy as tool  # noqa: E402


class FakeAdb:
    """An N3 whose mode is readable only once the extended policy is loaded."""

    def __init__(self, device="e3t_zv300", build="29024", uid="0", loads=True):
        self.props = {"ro.product.device": device, "ro.build.version.incremental": build}
        self.uid, self.loads = uid, loads
        self.extended, self.enforcing = False, True
        self.files, self.staged, self.log = {}, False, []

    def run(self, verb, src, dst):
        self.log.append(f"{verb} {src if verb == 'pull' else dst}")
        if verb == "pull":
            Path(dst).write_bytes(b"stock")
        else:
            self.files[dst] = Path(src).read_bytes()
            self.staged = True
        return ""

    def shell(self, cmd):
        self.log.append(cmd)
        if cmd.startswith("getprop "):
            return self.props[cmd.split()[1]]
        if cmd == "id -u":
            return self.uid
        if cmd.startswith("sha256sum "):
            return tool.hashlib.sha256(self.files[cmd.split()[1]]).hexdigest() + "  policy"
        if cmd == f"setprop {tool.TRIGGER} 1" and self.loads:
            self.extended = self.files[f"{tool.STAGE}/policy"] == b"extended"
        if cmd.startswith("setenforce "):
            if not self.extended:
                raise RuntimeError("setenforce: Permission denied")
            self.enforcing = cmd.endswith("1")
        if cmd == f"rm -rf {tool.STAGE}":
            self.staged = False
        return ""

    def mode(self):
        if not self.extended and self.enforcing:
            return ""
        return "Enforcing" if self.enforcing else "Permissive"


class PolicySwitchTest(unittest.TestCase):
    def setUp(self):
        for p in (mock.patch.object(tool.time, "sleep"),
                  mock.patch.object(tool, "extend_policy", lambda stock, out: out.write_bytes(b"extended"))):
            p.start()
            self.addCleanup(p.stop)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)

    def test_enable_then_disable_restores_stock(self):
        adb = FakeAdb()
        tool.enable(adb, self.tmp)
        self.assertEqual(adb.mode(), "Permissive")
        self.assertFalse(adb.staged)
        tool.disable(adb, self.tmp)
        self.assertEqual(adb.mode(), "")
        self.assertFalse(adb.staged)

    def test_repeated_commands_load_nothing(self):
        adb = FakeAdb()
        tool.disable(adb, self.tmp)
        self.assertEqual(adb.log, [])
        tool.enable(adb, self.tmp)
        adb.log.clear()
        tool.enable(adb, self.tmp)
        self.assertEqual(adb.log, ["setenforce 0"])

    def test_failed_load_is_an_error_and_cleans_up(self):
        adb = FakeAdb(loads=False)
        with self.assertRaises(RuntimeError):
            tool.enable(adb, self.tmp)
        self.assertFalse(adb.staged)

    def test_refuses_other_targets(self):
        tool.check_target(FakeAdb())
        for adb in (FakeAdb(device="e3t_zv902"), FakeAdb(build="32056"), FakeAdb(uid="2000")):
            with self.assertRaises(RuntimeError):
                tool.check_target(adb)


class ExtendPolicyTest(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("ODJI_N3_SEPOLICY"), "ODJI_N3_SEPOLICY not set")
    def test_extension_changes_policy_and_is_idempotent(self):
        stock = Path(os.environ["ODJI_N3_SEPOLICY"])
        with tempfile.TemporaryDirectory() as tmp:
            once, twice = Path(tmp) / "once", Path(tmp) / "twice"
            tool.extend_policy(stock, once)
            tool.extend_policy(once, twice)
            self.assertNotEqual(once.read_bytes(), stock.read_bytes())
            # libsepol writes hash chains in reverse order, so compare the content only
            self.assertEqual(sorted(once.read_bytes()), sorted(twice.read_bytes()))

            junk = Path(tmp) / "junk"
            junk.write_bytes(b"not a policy")
            with self.assertRaises(subprocess.CalledProcessError):
                tool.extend_policy(junk, Path(tmp) / "out")


if __name__ == "__main__":
    unittest.main()
