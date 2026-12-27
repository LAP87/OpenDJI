"""Host tests for tools/rescue/n3_rescue.py (offline, no device access)."""
from __future__ import annotations

import builtins
import contextlib
import io
import shlex
import sys
import types
import unittest
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import n3_rescue as nr  # noqa: E402


def shell_result(stdout="", stderr="", returncode=0):
    return types.SimpleNamespace(stdout=stdout, stderr=stderr, returncode=returncode)


class RunDecode(unittest.TestCase):
    def test_binary_output_does_not_raise_unicode_error(self):
        script = "import sys; sys.stdout.buffer.write(b'ok\\xff\\x00end')"
        rc, out, err = nr.run([sys.executable, "-c", script])
        self.assertEqual(rc, 0)
        self.assertIn("ok", out)
        self.assertIn("end", out)
        self.assertEqual(err, "")


class DetectUsbScan(unittest.TestCase):
    def test_lsusb_fallback_unpacks_three_tuple(self):
        def fake_import(name, *args, **kwargs):
            if name.startswith("usb"):
                raise ImportError("no pyusb")
            return real_import(name, *args, **kwargs)

        real_import = builtins.__import__
        line = "Bus 003 Device 007: ID 2ca3:0020 DJI Goggles"
        with mock.patch.object(builtins, "__import__", side_effect=fake_import), \
                mock.patch.object(nr, "run", return_value=(0, line + "\n", "")):
            found, ifaces = nr.usb_scan()
        self.assertEqual(found, [line])
        self.assertEqual(ifaces, {})


class Rearm(unittest.TestCase):
    def test_hook_filenames_are_quoted_without_backslash_escape(self):
        calls = []
        hashes = {name: nr.sha256_file(nr.ASSETS / name)
                  for name in ("boot-adb.sh", "usb_adb.sh")}

        def fake_shell(cmd, timeout=30):
            calls.append(cmd)
            if cmd == "id":
                return 0, "uid=0(root)\n"
            if cmd.startswith("sha256sum /data/dji/"):
                name = cmd.rsplit("/", 1)[1]
                return 0, f"{hashes[name]}  /data/dji/{name}\n"
            if cmd.startswith("n=0; "):
                return 0, "16\n"
            return 0, ""

        pushed = []
        with mock.patch.object(nr, "adb_shell", side_effect=fake_shell), \
                mock.patch.object(nr, "adb",
                                  side_effect=lambda *a, timeout=30: pushed.append(a) or (0, "", "")):
            rc = nr.cmd_rearm(types.SimpleNamespace(yes=True))
        self.assertEqual(rc, 0)
        touches = [c for c in calls if c.startswith("touch ")]
        self.assertEqual(len(touches), 16)
        self.assertEqual(len(pushed), 2)
        for line in touches:
            self.assertNotIn("\\;", line)
            self.assertIn(";x=${PATH:0:1};sh ${x}data${x}dji${x}boot-adb.sh'", line)
        expected = {f"touch {shlex.quote(p)} 2>/dev/null" for p in nr.hook_paths()}
        self.assertEqual(set(touches), expected)
        self.assertEqual(len(nr.hook_paths()), 16)
        self.assertEqual(len({p.rsplit("/", 1)[1] for p in nr.hook_paths()}), 4)


class SlotShow(unittest.TestCase):
    def test_startup_counter_uses_int32_get(self):
        cmds = []

        def fake_shell(cmd, timeout=30):
            cmds.append(cmd)
            if cmd == "which unrd":
                return 0, "/system/bin/unrd\n"
            if cmd == "unrd -i startup_counter":
                return 0, "429\n"
            if cmd.startswith("unrd -g "):
                key = cmd.split(" ", 2)[2]
                if key == "slot_switched":
                    return 0, "unrd_get_length failed\n"
                if key == "boot.mode":
                    return 0, "none\n"
                return 0, "0\n"
            if cmd.startswith("cat /proc/cmdline"):
                return 0, "androidboot.slot_suffix=2\n"
            if cmd.startswith("mmc_utils extcsd"):
                return 0, "PARTITION_CONFIG: 0x48\n Boot Partition 1 enabled\n"
            return 0, ""

        buf = io.StringIO()
        with mock.patch.object(nr, "adb_shell", side_effect=fake_shell), \
                contextlib.redirect_stdout(buf):
            rc = nr.cmd_slot_show(types.SimpleNamespace())
        self.assertEqual(rc, 0)
        self.assertNotIn("unrd -g startup_counter", cmds)
        self.assertIn("unrd -i startup_counter", cmds)
        out = buf.getvalue()
        self.assertIn("startup_counter", out)
        self.assertIn("429", out)
        self.assertIn("slot_switched", out)
        self.assertIn("(absent)", out)
        self.assertIn("PARTITION_CONFIG: 0x48", out)


class SlotSwitch(unittest.TestCase):
    def _expected_readback(self, slot):
        other = "2" if slot == "1" else "1"
        values = {
            "boot.mode": "none",
            "crash_counter": "0",
            "wipe_counter": "0",
            "bootrom_change_num": "0",
            "startup_counter": "429",
            "slot_switched": "unrd_get_length failed",
            f"slot_{slot}.status_active": "1",
            f"slot_{other}.status_active": "0",
            f"slot_{slot}.status_bootable": "1",
            f"slot_{other}.status_bootable": "1",
            f"slot_{slot}.status_successful": "1",
            f"slot_{other}.status_successful": "1",
        }
        return values

    def test_commands_set_active_slot_and_keep_both_bootable(self):
        cmds = nr.slot_switch_commands("2")
        self.assertIn("unrd -s slot_2.status_active 1", cmds)
        self.assertIn("unrd -s slot_1.status_active 0", cmds)
        self.assertIn("unrd -s slot_1.status_bootable 1", cmds)
        self.assertIn("unrd -s slot_2.status_bootable 1", cmds)
        self.assertIn("unrd -s slot_1.status_successful 1", cmds)
        self.assertIn("unrd -s slot_2.status_successful 1", cmds)
        self.assertIn("mmc_utils bootpart enable 2 1 /dev/block/mmcblk0", cmds)
        self.assertIn("unrd -d slot_switched", cmds)
        dump = [c for c in cmds if "extcsd read" in c]
        self.assertEqual(len(dump), 1)
        self.assertIn(nr.SLOT_EXT_CSD, dump[0])
        self.assertTrue(dump[0].endswith("(exit $rc)"))

    def test_rce_transport_writes_and_verifies_slot(self):
        slot = "1"
        values = self._expected_readback(slot)
        direct_writes = []
        rce_calls = []
        state = {"marker": "0"}

        class FakeVp:
            def rce_cmd(self, cmd, timeout=60):
                rce_calls.append(cmd)
                if "unrd -d slot_switched" in cmd:
                    state["marker"] = "1"
                else:
                    state["marker"] = "0"
                return 0, "\x00", ""

        def fake_shell(cmd, timeout=30):
            if cmd == "id":
                return 0, "uid=0(root)\n"
            if cmd.startswith("unrd -s ") or cmd.startswith("unrd -d "):
                direct_writes.append(cmd)
                return 0, ""
            if cmd == "rm -f " + nr.SLOT_RC_MARKER:
                return 0, ""
            if cmd == f"cat {nr.SLOT_RC_MARKER} 2>/dev/null":
                return 0, state["marker"] + "\n"
            if cmd.startswith("unrd -g ") or cmd.startswith("unrd -i "):
                key = cmd.split(" ", 2)[2]
                return 0, values.get(key, "") + "\n"
            if cmd == f"cat {nr.SLOT_EXT_CSD} 2>/dev/null":
                return 0, "PARTITION_CONFIG: 0x48\n Boot Partition 1 enabled\n"
            if cmd == f"rm -f {nr.SLOT_EXT_CSD}":
                return 0, ""
            return 0, ""

        buf = io.StringIO()
        with mock.patch.object(nr, "_root_tool", return_value=FakeVp()), \
                mock.patch.object(nr, "adb_shell", side_effect=fake_shell), \
                contextlib.redirect_stdout(buf):
            rc = nr.cmd_slot_switch(types.SimpleNamespace(slot=slot, yes=True))
        self.assertEqual(rc, 0)
        self.assertEqual(direct_writes, [])
        joined = "\n".join(rce_calls)
        self.assertIn("unrd -s boot.mode none", joined)
        self.assertIn("unrd -s slot_1.status_active 1", joined)
        self.assertIn("mmc_utils bootpart enable 1 1 /dev/block/mmcblk0", joined)
        self.assertIn(nr.SLOT_EXT_CSD, joined)
        out = buf.getvalue()
        self.assertIn("transport: rce", out)
        self.assertIn("PARTITION_CONFIG = 0x48", out)
        self.assertIn("boot partition bits=1", out)
        self.assertIn("state written and verified", out)

    def test_sys_perf_fallback_when_rce_unavailable(self):
        slot = "2"
        values = self._expected_readback(slot)
        shell_cmds = []
        state = {}

        class FakeVp:
            def rce_cmd(self, cmd, timeout=60):
                return 0, "\xe0", ""

        class FakeSel:
            def services_shell_start(self, transport="rce", allow_lan=False):
                state["start"] = transport
                state["start_allow_lan"] = allow_lan

            def services_shell_checked(self, cmd, idle=30):
                shell_cmds.append(cmd)
                return 0, ""

            def services_shell_stop(self, transport="rce"):
                state["stop"] = transport

        def fake_root_tool(name):
            return FakeVp() if name == "vendor_push" else FakeSel()

        def fake_shell(cmd, timeout=30):
            if cmd == "id":
                return 0, "uid=0(root)\n"
            if cmd.startswith("unrd -s ") or cmd.startswith("unrd -d "):
                raise AssertionError(f"direct su write: {cmd}")
            if cmd.startswith("unrd -g ") or cmd.startswith("unrd -i "):
                key = cmd.split(" ", 2)[2]
                return 0, values.get(key, "") + "\n"
            if cmd == f"cat {nr.SLOT_EXT_CSD} 2>/dev/null":
                return 0, "PARTITION_CONFIG: 0x50\n Boot Partition 2 enabled\n"
            if cmd == f"rm -f {nr.SLOT_EXT_CSD}":
                return 0, ""
            return 0, ""

        buf = io.StringIO()
        with mock.patch.object(nr, "_root_tool", side_effect=fake_root_tool), \
                mock.patch.object(nr, "adb_shell", side_effect=fake_shell), \
                contextlib.redirect_stdout(buf):
            rc = nr.cmd_slot_switch(types.SimpleNamespace(slot=slot, yes=True))
        self.assertEqual(rc, 0)
        self.assertEqual(state, {"start": "sys_perf", "stop": "sys_perf",
                                 "start_allow_lan": False})
        self.assertEqual(shell_cmds, nr.slot_switch_commands(slot))
        out = buf.getvalue()
        self.assertIn("transport: sys_perf", out)
        self.assertIn("PARTITION_CONFIG = 0x50", out)
        self.assertIn("boot partition bits=2", out)

    def test_run_services_commands_passes_allow_lan_to_sys_perf_start(self):
        calls = []

        class FakeVp:
            def rce_cmd(self, cmd, timeout=60):
                return 0, "\xe0", ""  # RCE probe fails -> sys_perf fallback

        class FakeSel:
            def services_shell_start(self, transport="rce", allow_lan=False):
                calls.append(("start", transport, allow_lan))

            def services_shell_checked(self, cmd, idle=30):
                return 0, ""

            def services_shell_stop(self, transport="rce"):
                calls.append(("stop", transport))

        def fake_root_tool(name):
            return FakeVp() if name == "vendor_push" else FakeSel()

        with mock.patch.object(nr, "_root_tool", side_effect=fake_root_tool):
            transport = nr.run_services_commands(["id"], allow_lan=True)
        self.assertEqual(transport, "sys_perf")
        self.assertEqual(calls, [("start", "sys_perf", True), ("stop", "sys_perf")])

    def test_extcsd_mismatch_fails_readback(self):
        slot = "1"
        values = self._expected_readback(slot)

        class FakeVp:
            def rce_cmd(self, cmd, timeout=60):
                return 0, "\x00", ""

        def fake_shell(cmd, timeout=30):
            if cmd == "id":
                return 0, "uid=0(root)\n"
            if cmd == f"cat {nr.SLOT_RC_MARKER} 2>/dev/null":
                return 0, "0\n"
            if cmd.startswith("unrd -g ") or cmd.startswith("unrd -i "):
                key = cmd.split(" ", 2)[2]
                return 0, values.get(key, "") + "\n"
            if cmd == f"cat {nr.SLOT_EXT_CSD} 2>/dev/null":
                return 0, "PARTITION_CONFIG: 0x50\n Boot Partition 2 enabled\n"
            return 0, ""

        buf = io.StringIO()
        with mock.patch.object(nr, "_root_tool", return_value=FakeVp()), \
                mock.patch.object(nr, "adb_shell", side_effect=fake_shell), \
                contextlib.redirect_stdout(buf):
            rc = nr.cmd_slot_switch(types.SimpleNamespace(slot=slot, yes=True))
        self.assertEqual(rc, 2)
        self.assertIn("FAILED readback", buf.getvalue())
        self.assertIn("expected 1", buf.getvalue())

    def test_dry_run_does_not_write(self):
        buf = io.StringIO()
        with mock.patch.object(nr, "adb_shell") as sh, \
                contextlib.redirect_stdout(buf):
            rc = nr.cmd_slot_switch(types.SimpleNamespace(slot="2", yes=False))
        self.assertEqual(rc, 1)
        sh.assert_not_called()
        out = buf.getvalue()
        self.assertIn("DRY-RUN", out)
        self.assertIn("dji_services", out)
        self.assertIn("slot_2.status_active 1", out)


if __name__ == "__main__":
    unittest.main()
