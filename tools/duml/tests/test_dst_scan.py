"""Frame-plan tests for exp_blackbox_rce.py: routes, payloads and dst sweep.

``build_commands`` is the pure half of the client, so the plan for a run can be
checked without a USB device. The payload recipe is the one proven on the
goggles (``01 02 00 <len> <string> 00``); only the route differs between units.
"""

import importlib.util
import os
import sys
import unittest
from argparse import Namespace


HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "exp_blackbox_rce.py")


def _load_script():
    spec = importlib.util.spec_from_file_location("exp_blackbox_rce_plan", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


MOD = _load_script()


def _args(**over):
    base = dict(dst=0x5D, dst_scan=False, dst_from=0x00, dst_to=0x3F,
                cancel=False, stop=False, scan=False, probe=False,
                marker=False, shell=False, cmd=None, raw=None)
    base.update(over)
    return Namespace(**base)


class ProbePlanTest(unittest.TestCase):
    def test_probe_keeps_the_goggles_route_by_default(self):
        cmds = MOD.build_commands(_args(probe=True))
        self.assertEqual(len(cmds), 1)
        dst, cs, cid, payload, label = cmds[0]
        self.assertEqual((dst, cs, cid), (0x5D, 0x19, 0x31))
        self.assertEqual(payload, b"\x01\x02\x00\x03foo\x00")
        self.assertEqual(label, "probe 19/31 'foo'")

    def test_dst_override_retargets_every_route(self):
        cmds = MOD.build_commands(_args(probe=True, marker=True, dst=0x1D))
        self.assertEqual([c[0] for c in cmds], [0x1D, 0x1D])
        self.assertEqual([(c[1], c[2]) for c in cmds], [(0x19, 0x31)] * 2)

    def test_cancel_and_stop_use_the_control_byte_payloads(self):
        cmds = MOD.build_commands(_args(cancel=True, stop=True))
        self.assertEqual([c[3][0] for c in cmds], [0x08, 0x02])
        self.assertEqual(cmds[0][3], b"\x08\x02\x00\x03foo\x00")
        self.assertEqual(cmds[1][3], b"\x02\x02\x00\x03foo\x00")

    def test_command_payload_carries_the_dedup_prefix(self):
        cmds = MOD.build_commands(_args(cmd="foo;id"))
        payload = cmds[0][3]
        self.assertEqual(payload[:4], b"\x01\x02\x00\x06")
        self.assertEqual(payload[4:], b"foo;id\x00")


class DstScanPlanTest(unittest.TestCase):
    def test_default_sweep_covers_0x00_to_0x3f(self):
        cmds = MOD.build_commands(_args(dst_scan=True))
        self.assertEqual(len(cmds), 64)
        self.assertEqual([c[0] for c in cmds], list(range(0x00, 0x40)))
        self.assertEqual({(c[1], c[2]) for c in cmds}, {(0x19, 0x31)})
        self.assertEqual({c[3] for c in cmds}, {b"\x01\x02\x00\x03foo\x00"})
        self.assertEqual(cmds[-1][4], "dst-scan 3f")

    def test_explicit_window_is_inclusive(self):
        cmds = MOD.build_commands(_args(dst_scan=True, dst_from=0x18,
                                        dst_to=0x20))
        self.assertEqual([c[0] for c in cmds], list(range(0x18, 0x21)))
        self.assertEqual(len(cmds), 9)

    def test_empty_window_plans_nothing(self):
        cmds = MOD.build_commands(_args(dst_scan=True, dst_from=0x30,
                                        dst_to=0x20))
        self.assertEqual(cmds, [])

    def test_sweep_combines_with_scan_without_duplicating_payloads(self):
        cmds = MOD.build_commands(_args(dst_scan=True, dst_from=0x1C,
                                        dst_to=0x1E, probe=True))
        self.assertEqual(len(cmds), 4)
        self.assertEqual(cmds[-1][4], "probe 19/31 'foo'")


class CliGuardTest(unittest.TestCase):
    def _run_main(self, argv):
        old = sys.argv
        sys.argv = ["exp_blackbox_rce.py"] + argv
        try:
            return MOD.main()
        finally:
            sys.argv = old

    def test_dst_scan_refused_without_send_and_yes(self):
        with self.assertRaises(SystemExit) as ctx:
            self._run_main(["--dst-scan"])
        self.assertEqual(ctx.exception.code, 2)

    def test_no_mode_is_refused(self):
        with self.assertRaises(SystemExit) as ctx:
            self._run_main([])
        self.assertEqual(ctx.exception.code, 2)


if __name__ == "__main__":
    unittest.main()
