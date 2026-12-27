"""Host tests for tools/root/sys_perf_transport.py (offline, no adb/device)."""
from __future__ import annotations

import contextlib
import io
import os
import socket
import sys
import types
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import sys_perf_transport as spt  # noqa: E402


def result(stdout="", stderr="", returncode=0):
    return types.SimpleNamespace(stdout=stdout, stderr=stderr, returncode=returncode)


class FakeSocket:
    def __init__(self, steps=()):
        self.steps = list(steps)
        self.sent = []
        self.shutdowns = []
        self.timeouts = []
        self.closed = False

    def sendall(self, data):
        self.sent.append(data)

    def shutdown(self, how):
        self.shutdowns.append(how)

    def settimeout(self, timeout):
        self.timeouts.append(timeout)

    def recv(self, _bufsize):
        if not self.steps:
            return b""
        step = self.steps.pop(0)
        if isinstance(step, BaseException):
            raise step
        return step

    def close(self):
        self.closed = True


class HookEncoding(unittest.TestCase):
    def test_listener_hook_name_fits_monitor_command_buffer(self):
        name = spt.hook_name(1, spt.LISTENER_COMMAND)
        self.assertTrue(name.startswith("ktop.log.1;x=${PATH:0:1};"))
        self.assertTrue(name.endswith(" #.9999"))
        self.assertNotIn("/", name)
        self.assertNotIn(".tar.gz", name)
        self.assertEqual(spt.HOOK_NAME_MAX, 85)
        self.assertLessEqual(len(name.encode()), spt.HOOK_NAME_MAX)
        self.assertIn("busybox nc -ll -p 4444 -e ${x}system${x}bin${x}sh &", name)
        # Exact formatted tar command length must stay within the 255-byte buffer.
        directory = f"{spt.HOOK_BASE}/0"
        command_len = len(
            f"busybox tar -zvcf {directory}/{name}.tar.gz -C {directory} {name}"
        )
        self.assertLessEqual(command_len, spt.MONITOR_COMMAND_BYTES)

    def test_hook_name_sorts_after_existing_logs_in_monitor_index(self):
        # sys_perf_monitor tokenizes with the characters of "ktop.log." and
        # sorts by atoi of the final token.
        delims = set("ktop.log.")
        for index in spt.HOOK_INDICES:
            with self.subTest(index=index):
                name = spt.hook_name(index, spt.LISTENER_COMMAND)
                tokens = []
                current = ""
                for ch in name:
                    if ch in delims:
                        if current:
                            tokens.append(current)
                            current = ""
                    else:
                        current += ch
                if current:
                    tokens.append(current)
                self.assertEqual(tokens[-1], "9999")
                self.assertEqual(int(tokens[-1]), 9999)

    def test_all_indices_and_paths(self):
        paths = spt.hook_paths(spt.LISTENER_COMMAND)
        self.assertEqual(len(paths), 16)
        self.assertEqual(len(set(paths)), 16)
        for d in spt.HOOK_DIRS:
            dir_paths = [p for p in paths if p.startswith(f"{spt.HOOK_BASE}/{d}/")]
            self.assertEqual(len(dir_paths), 4)
            for p in dir_paths:
                base = p.rsplit("/", 1)[1]
                self.assertTrue(base.startswith("ktop.log."))
                self.assertTrue(base.endswith(" #.9999"))
                self.assertNotIn("/", base)

    def test_reject_bad_index_and_too_long_command(self):
        with self.assertRaises(ValueError):
            spt.hook_name(0, "id")
        with self.assertRaises(ValueError):
            spt.hook_name(5, "id")
        with self.assertRaises(ValueError):
            spt.hook_name(1, "x" * 300)
        # The formatted monitor command, not the ext4 name limit, is decisive.
        current = len(spt.hook_name(1, spt.LISTENER_COMMAND).encode())
        room = spt.HOOK_NAME_MAX - current
        self.assertGreaterEqual(room, 0)
        spt.hook_name(1, spt.LISTENER_COMMAND + "x" * room)
        with self.assertRaises(ValueError):
            spt.hook_name(1, spt.LISTENER_COMMAND + "x" * (room + 1))

    def test_reject_control_characters_and_empty(self):
        for command in ("", "a\nb", "a\rb", "a\tb", "a\0b"):
            with self.subTest(command=command):
                with self.assertRaises(ValueError):
                    spt.encode_command(command)

    def test_reject_archive_suffix(self):
        with self.assertRaises(ValueError):
            spt.hook_name(1, "echo .tar.gz")

    def test_arm_and_cleanup_scripts_check_dirs_and_only_our_paths(self):
        arm = spt.arm_command(spt.LISTENER_COMMAND)
        for d in spt.HOOK_DIRS:
            self.assertIn(f"test -d {spt.HOOK_BASE}/{d}", arm)
        self.assertEqual(arm.count("touch "), 16)
        self.assertNotIn("/system/bin", arm)
        self.assertNotIn("/vendor", arm)
        cleanup = spt.cleanup_command(spt.LISTENER_COMMAND)
        self.assertEqual(cleanup.count("rm -f "), 16)
        self.assertTrue(cleanup.rstrip().endswith("exit $rc"))
        self.assertNotIn("/system/bin", cleanup)
        self.assertNotIn("/vendor", cleanup)


class ShellHelpers(unittest.TestCase):
    def test_check_root_accepts_uid_zero(self):
        with mock.patch.object(spt.vp, "shell", return_value=result("uid=0(root)\n")) as sh:
            spt.check_root("SER")
        sh.assert_called_once_with("id", serial="SER", check=False)

    def test_check_root_rejects_non_root_and_errors(self):
        for r in (result("uid=2000(shell)\n"),
                  result(returncode=1, stderr="adb: no devices\n"),
                  None):
            with self.subTest(result=r):
                with mock.patch.object(spt.vp, "shell", return_value=r):
                    with self.assertRaises(SystemExit):
                        spt.check_root()

    def test_arm_hooks_verifies_exit_and_stderr(self):
        script = spt.arm_command(spt.LISTENER_COMMAND)
        with mock.patch.object(spt.vp, "shell", return_value=result()) as sh:
            paths = spt.arm_hooks("SER")
        sh.assert_called_once_with(script, serial="SER", check=False)
        self.assertEqual(len(paths), 16)
        for r in (result(returncode=9, stderr="missing dir\n"),
                  result(returncode=0, stderr="touch: denied\n")):
            with self.subTest(result=r):
                with mock.patch.object(spt.vp, "shell", return_value=r):
                    with self.assertRaises(SystemExit):
                        spt.arm_hooks()

    def test_cleanup_hooks_reports_failure(self):
        with mock.patch.object(spt.vp, "shell", return_value=result()) as sh:
            spt.cleanup_hooks("SER")
        sh.assert_called_once_with(spt.cleanup_command(spt.LISTENER_COMMAND),
                                   serial="SER", check=False)
        with mock.patch.object(spt.vp, "shell",
                               return_value=result(returncode=1, stderr="denied\n")):
            with self.assertRaises(SystemExit):
                spt.cleanup_hooks()

    def test_adb_forward_start_parses_port(self):
        with mock.patch.object(spt.vp, "adb", return_value=result("41234\n")) as adb:
            port = spt.adb_forward_start("SER")
        self.assertEqual(port, 41234)
        adb.assert_called_once_with("forward", "tcp:0", "tcp:4444",
                                    serial="SER", check=False)
        # benign adb daemon warnings on stderr must not leak the created forward
        with mock.patch.object(
                spt.vp, "adb",
                return_value=result("41235\n", stderr="* daemon started\n")):
            self.assertEqual(spt.adb_forward_start("SER"), 41235)

    def test_adb_forward_start_rejects_bad_output(self):
        for r in (result(returncode=1, stderr="cannot bind\n"),
                  result("41234\n41235\n"),
                  result("not-a-port\n"),
                  result("0\n")):
            with self.subTest(result=r):
                with mock.patch.object(spt.vp, "adb", return_value=r):
                    with self.assertRaises(SystemExit):
                        spt.adb_forward_start()

    def test_adb_forward_remove_specific_only(self):
        with mock.patch.object(spt.vp, "adb", return_value=result()) as adb:
            self.assertTrue(spt.adb_forward_remove(41234, serial="SER"))
        adb.assert_called_once_with("forward", "--remove", "tcp:41234",
                                    serial="SER", check=False)
        with mock.patch.object(spt.vp, "adb",
                               return_value=result(returncode=1, stderr="nope\n")):
            self.assertFalse(spt.adb_forward_remove(41234))


class Probe(unittest.TestCase):
    def test_probe_success_sends_exec_redirect_and_id(self):
        sock = FakeSocket(steps=[b"uid=0(root)\n", b"__ODJI_DONE__\n"])
        with mock.patch.object(spt.socket, "create_connection",
                               return_value=sock) as cc:
            self.assertTrue(spt.probe_services_shell("127.0.0.1", 41234, idle=1.5))
        cc.assert_called_once_with(("127.0.0.1", 41234), timeout=2.0)
        self.assertEqual(
            sock.sent, [b"exec 2>&1\nid\nprintf '__ODJI_DONE__\\n'\n"])
        # Do not half-close: busybox nc can drop the reply before the shell runs.
        self.assertEqual(sock.shutdowns, [])
        self.assertEqual(sock.timeouts, [1.5])
        self.assertTrue(sock.closed)

    def test_probe_connection_failure_or_wrong_uid_is_false(self):
        with mock.patch.object(spt.socket, "create_connection",
                               side_effect=ConnectionRefusedError("closed")):
            self.assertFalse(spt.probe_services_shell("127.0.0.1", 41234))
        sock = FakeSocket(steps=[b"uid=2000(shell)\n"])
        with mock.patch.object(spt.socket, "create_connection", return_value=sock):
            self.assertFalse(spt.probe_services_shell("127.0.0.1", 41234))

    def test_probe_timeout_returns_false_and_closes(self):
        sock = FakeSocket(steps=[socket.timeout("idle")])
        with mock.patch.object(spt.socket, "create_connection", return_value=sock):
            self.assertFalse(spt.probe_services_shell("127.0.0.1", 41234))
        self.assertTrue(sock.closed)


class StartShell(unittest.TestCase):
    def test_success_cleans_hooks_after_listener_is_ready(self):
        events = []

        def arm(serial=None, command=spt.LISTENER_COMMAND):
            events.append("arm")
            return spt.hook_paths(command)

        def cleanup(serial=None, command=spt.LISTENER_COMMAND):
            events.append("cleanup")

        probes = iter([False, True])
        with mock.patch.object(spt, "check_root") as root, \
                mock.patch.object(spt, "adb_forward_start", return_value=41234) as fwd, \
                mock.patch.object(spt, "arm_hooks", side_effect=arm), \
                mock.patch.object(spt, "probe_services_shell",
                                  side_effect=lambda *a, **k: next(probes)) as probe, \
                mock.patch.object(spt, "cleanup_hooks", side_effect=cleanup) as clean, \
                mock.patch.object(spt, "adb_forward_remove") as fwd_rm, \
                mock.patch.object(spt.time, "monotonic", return_value=0.0), \
                mock.patch.object(spt.time, "sleep") as sleep, \
                contextlib.redirect_stderr(io.StringIO()) as err:
            got = spt.start_sys_perf_shell("SER", timeout=10, poll_interval=1,
                                           allow_lan=True)
        self.assertEqual(got, ("127.0.0.1", 41234, 41234))
        self.assertEqual(events, ["arm", "cleanup"])
        root.assert_called_once_with("SER")
        fwd.assert_called_once_with("SER", device_port=4444)
        self.assertEqual(probe.call_count, 2)
        sleep.assert_called_once_with(1)
        clean.assert_called_once_with("SER", command=spt.LISTENER_COMMAND)
        fwd_rm.assert_not_called()
        # Opting in prints the all-interfaces exposure warning.
        self.assertIn("WARNING", err.getvalue())
        self.assertIn("ALL interfaces", err.getvalue())

    def test_timeout_cleans_hooks_and_forward_and_stops_listener(self):
        with mock.patch.object(spt, "check_root"), \
                mock.patch.object(spt, "adb_forward_start", return_value=41234), \
                mock.patch.object(spt, "arm_hooks"), \
                mock.patch.object(spt, "probe_services_shell", return_value=False), \
                mock.patch.object(spt, "stop_remote_listener",
                                  return_value=True) as stop_listener, \
                mock.patch.object(spt, "cleanup_hooks") as clean, \
                mock.patch.object(spt, "adb_forward_remove") as fwd_rm, \
                mock.patch.object(spt.time, "monotonic", side_effect=[0.0, 10.0]), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            with self.assertRaises(SystemExit) as cm:
                spt.start_sys_perf_shell("SER", timeout=10, poll_interval=1, allow_lan=True)
        self.assertIn("timed out", str(cm.exception))
        self.assertIn("attempted to stop", str(cm.exception))
        self.assertIn("TCP 4444", str(cm.exception))
        self.assertIn("WARNING", err.getvalue())
        stop_listener.assert_called_once_with("127.0.0.1", 41234)
        clean.assert_called_once_with("SER", command=spt.LISTENER_COMMAND)
        fwd_rm.assert_called_once_with(41234, serial="SER")

    def test_timeout_warns_if_listener_stop_cannot_connect(self):
        with mock.patch.object(spt, "check_root"), \
                mock.patch.object(spt, "adb_forward_start", return_value=41234), \
                mock.patch.object(spt, "arm_hooks"), \
                mock.patch.object(spt, "probe_services_shell", return_value=False), \
                mock.patch.object(spt, "stop_remote_listener",
                                  return_value=False) as stop_listener, \
                mock.patch.object(spt, "cleanup_hooks"), \
                mock.patch.object(spt, "adb_forward_remove"), \
                mock.patch.object(spt.time, "monotonic", side_effect=[0.0, 10.0]), \
                contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                spt.start_sys_perf_shell("SER", timeout=10, poll_interval=1, allow_lan=True)
        stop_listener.assert_called_once_with("127.0.0.1", 41234)
        self.assertIn("may still be running on TCP 4444", str(cm.exception))

    def test_arm_failure_removes_forward_and_attempts_hook_cleanup(self):
        with mock.patch.object(spt, "check_root"), \
                mock.patch.object(spt, "adb_forward_start", return_value=41234), \
                mock.patch.object(spt, "arm_hooks",
                                  side_effect=SystemExit("arm failed")), \
                mock.patch.object(spt, "cleanup_hooks") as clean, \
                mock.patch.object(spt, "adb_forward_remove") as fwd_rm, \
                contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                spt.start_sys_perf_shell("SER", allow_lan=True)
        self.assertIn("arm failed", str(cm.exception))
        clean.assert_called_once_with("SER", command=spt.LISTENER_COMMAND)
        fwd_rm.assert_called_once_with(41234, serial="SER")

    def test_forward_failure_does_not_arm(self):
        with mock.patch.object(spt, "check_root"), \
                mock.patch.object(spt, "adb_forward_start",
                                  side_effect=SystemExit("forward failed")), \
                mock.patch.object(spt, "arm_hooks") as arm, \
                mock.patch.object(spt, "cleanup_hooks") as clean, \
                contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit):
                spt.start_sys_perf_shell("SER", allow_lan=True)
        arm.assert_not_called()
        clean.assert_not_called()

    def test_direct_mode_uses_host_and_port_without_forward(self):
        with mock.patch.object(spt, "check_root"), \
                mock.patch.object(spt, "adb_forward_start") as fwd, \
                mock.patch.object(spt, "arm_hooks"), \
                mock.patch.object(spt, "probe_services_shell", return_value=True) as probe, \
                mock.patch.object(spt, "cleanup_hooks"), \
                mock.patch.object(spt, "adb_forward_remove") as fwd_rm, \
                contextlib.redirect_stderr(io.StringIO()):
            got = spt.start_sys_perf_shell("SER", use_forward=False,
                                           host="192.168.60.2", port=4444,
                                           allow_lan=True)
        self.assertEqual(got, ("192.168.60.2", 4444, None))
        fwd.assert_not_called()
        probe.assert_called_once_with("192.168.60.2", 4444)
        fwd_rm.assert_not_called()

    def test_cleanup_failure_after_ready_stops_listener_and_removes_forward(self):
        with mock.patch.object(spt, "check_root"), \
                mock.patch.object(spt, "adb_forward_start", return_value=41234), \
                mock.patch.object(spt, "arm_hooks"), \
                mock.patch.object(spt, "probe_services_shell", return_value=True), \
                mock.patch.object(spt, "cleanup_hooks",
                                  side_effect=SystemExit("cleanup failed")) as clean, \
                mock.patch.object(spt, "stop_remote_listener",
                                  return_value=True) as stop_listener, \
                mock.patch.object(spt, "adb_forward_remove") as fwd_rm, \
                contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                spt.start_sys_perf_shell("SER", allow_lan=True)
        self.assertIn("hooks may remain", str(cm.exception))
        self.assertIn("attempted to stop", str(cm.exception))
        self.assertGreaterEqual(clean.call_count, 1)
        stop_listener.assert_called_once_with("127.0.0.1", 41234)
        fwd_rm.assert_called_once_with(41234, serial="SER")

    def test_cleanup_failure_warns_if_listener_stop_cannot_confirm(self):
        with mock.patch.object(spt, "check_root"), \
                mock.patch.object(spt, "adb_forward_start", return_value=41234), \
                mock.patch.object(spt, "arm_hooks"), \
                mock.patch.object(spt, "probe_services_shell", return_value=True), \
                mock.patch.object(spt, "cleanup_hooks",
                                  side_effect=SystemExit("cleanup failed")), \
                mock.patch.object(spt, "stop_remote_listener", return_value=False), \
                mock.patch.object(spt, "adb_forward_remove"), \
                contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                spt.start_sys_perf_shell("SER", allow_lan=True)
        self.assertIn("may still be running", str(cm.exception))

    def test_custom_port_requires_matching_listener_command(self):
        with self.assertRaises(ValueError):
            spt.start_sys_perf_shell("SER", port=5555)
        with self.assertRaises(ValueError):
            spt.start_sys_perf_shell("SER", port=0)

    def test_stop_remote_listener_sends_pkill_and_reports_failure(self):
        sock = FakeSocket(steps=[b""])
        with mock.patch.object(spt.socket, "create_connection", return_value=sock):
            self.assertTrue(spt.stop_remote_listener("127.0.0.1", 41234))
        self.assertIn(b"pkill -9 -f 'nc -ll -p 4444'", sock.sent[0])
        self.assertEqual(sock.shutdowns, [])
        sock = FakeSocket(steps=[b"sh: pkill: not found\n"])
        with mock.patch.object(spt.socket, "create_connection", return_value=sock):
            self.assertFalse(spt.stop_remote_listener("127.0.0.1", 41234))
        with mock.patch.object(spt.socket, "create_connection",
                               side_effect=ConnectionRefusedError("closed")):
            self.assertFalse(spt.stop_remote_listener("127.0.0.1", 41234))

    def test_cleanup_sys_perf_shell_warns_if_remove_fails(self):
        with mock.patch.object(spt, "adb_forward_remove", return_value=False), \
                contextlib.redirect_stderr(io.StringIO()) as err:
            spt.cleanup_sys_perf_shell(41234, serial="SER")
        self.assertIn("could not remove adb forward", err.getvalue())


class LanConsent(unittest.TestCase):
    """The all-interfaces root listener requires explicit opt-in (review D1)."""

    def test_require_lan_consent_helper(self):
        spt.require_lan_consent(True)  # opt-in: no raise
        spt.require_lan_consent(False, command="id > /blackbox/system/x")  # custom cmd
        with self.assertRaises(SystemExit) as cm:
            spt.require_lan_consent(False)
        msg = str(cm.exception)
        self.assertIn("--allow-lan", msg)
        self.assertIn("ALL interfaces", msg)
        self.assertIn("loopback", msg)

    def test_default_listener_refused_before_any_device_io(self):
        with mock.patch.object(spt, "check_root") as root, \
                mock.patch.object(spt, "adb_forward_start") as fwd, \
                mock.patch.object(spt, "arm_hooks") as arm, \
                contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                spt.start_sys_perf_shell("SER")
        self.assertIn("--allow-lan", str(cm.exception))
        root.assert_not_called()
        fwd.assert_not_called()
        arm.assert_not_called()

    def test_custom_command_is_not_gated(self):
        # A caller-supplied command is explicit intent; the gate only covers the
        # default all-interfaces listener. check_root raising proves we got past
        # the gate.
        with mock.patch.object(spt, "check_root",
                               side_effect=SystemExit("reached check_root")), \
                contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SystemExit) as cm:
                spt.start_sys_perf_shell("SER", command="id > /blackbox/system/x")
        self.assertIn("reached check_root", str(cm.exception))

    def test_port_validation_still_precedes_the_gate(self):
        with self.assertRaises(ValueError):
            spt.start_sys_perf_shell("SER", port=5555)
        with self.assertRaises(ValueError):
            spt.start_sys_perf_shell("SER", port=0)


if __name__ == "__main__":
    unittest.main()
