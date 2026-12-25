"""Offline static checks for N3 persistence, slot/OTA and boot-script invariants.

No device access: parses the tracked boot/rescue/root scripts and runs their
pure helpers so drift in hook names, kill-switch handling, state paths or
transport assumptions fails on the host before any bench session.
"""
from __future__ import annotations

import base64
import os
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

REPO = Path(__file__).resolve().parents[3]
ROOT_TOOLS = REPO / "tools" / "root"
RESCUE_DIR = REPO / "tools" / "rescue"
DUML_DIR = REPO / "tools" / "duml"
for path in (str(ROOT_TOOLS), str(RESCUE_DIR), str(DUML_DIR)):
    if path not in sys.path:
        sys.path.insert(0, path)

import n3_rescue as nr  # noqa: E402
import perma_root_fast as prf  # noqa: E402
import target_profiles as tp  # noqa: E402

BOOT_ADB = RESCUE_DIR / "assets" / "boot-adb.sh"
USB_ADB = RESCUE_DIR / "assets" / "usb_adb.sh"


class BootScripts(unittest.TestCase):
    def test_assets_have_valid_shell_syntax(self):
        for script in (BOOT_ADB, USB_ADB):
            with self.subTest(script=script.name):
                r = subprocess.run(["sh", "-n", str(script)],
                                   capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, r.stderr)

    def test_boot_adb_hooks_match_rescue_and_perma_root_fast(self):
        text = BOOT_ADB.read_text()
        # Exact hook filename template in rearm().
        self.assertIn(
            'touch "$HOOKBASE/$d/ktop.log.999990${i};x=\\${PATH:0:1};'
            'sh \\${x}data\\${x}dji\\${x}boot-adb.sh"', text)
        self.assertIn('while [ "$d" -le 3 ]', text)
        self.assertIn('while [ "$i" -le 4 ]', text)
        self.assertIn('rm -f "$HOOKBASE/$d"/ktop.log.*.tar.gz', text)
        rescue_paths = set(nr.hook_paths())
        self.assertEqual(len(rescue_paths), 16)
        fast_paths = {
            f"{prf.HOOK_BASE}/{d}/{prf.HOOK_NAME.format(i=i)}"
            for d in range(4) for i in range(1, 5)
        }
        self.assertEqual(rescue_paths, fast_paths)
        for path in rescue_paths:
            self.assertTrue(path.endswith("boot-adb.sh"))
            self.assertIn(";x=${PATH:0:1};sh ${x}data${x}dji${x}", path)

    def test_boot_adb_rearms_before_guards_and_honors_kill_switch(self):
        text = BOOT_ADB.read_text()
        kill = text.index("if [ -f /data/dji/perma_off ]")
        rearm_call = text.index("\nrearm\n")
        late = text.index('if [ "$up" -ge "$LATE" ]')
        self.assertLess(kill, rearm_call)
        self.assertLess(rearm_call, late)
        # kill switch must exit before rearm executes
        kill_block = text[kill:rearm_call]
        self.assertIn("exit 0", kill_block)

    def test_boot_adb_state_dir_fallback_and_perma_markers(self):
        text = BOOT_ADB.read_text()
        for marker in ("/data/dji/perma.log", "/data/dji/perma_ok",
                       "/data/dji/perma_bootid", "/data/dji/perma_off",
                       "/proc/sys/kernel/random/boot_id"):
            self.assertIn(marker, text)
        self.assertIn('STATE_DIR=${ODJI_STATE_DIR:-/data/local/tmp/odji}', text)
        self.assertIn("state_dir_ok /data/local/odji", text)
        self.assertIn('ODJI_STATE_DIR="$STATE_DIR" setsid sh /data/dji/mute-ui.sh',
                      text)
        self.assertNotIn(">> /data/local/tmp/odji/mute-ui.log", text)
        usb = USB_ADB.read_text()
        self.assertIn("setprop service.adb.root 1", usb)
        self.assertIn('setprop sys.usb.config "$USBADB"', usb)

    def test_host_mute_and_ui_scripts_honor_state_dir(self):
        for name in ("mute-ui.sh", "odji-ui.sh"):
            text = (REPO / "mods" / "host" / name).read_text()
            self.assertIn("${ODJI_STATE_DIR:-/data/local/tmp/odji}", text)
            self.assertIn("/data/local/odji", text)
            r = subprocess.run(["sh", "-n", str(REPO / "mods" / "host" / name)],
                               capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)


class PermaRootTool(unittest.TestCase):
    def test_scripts_exist_under_rescue_assets(self):
        self.assertTrue((REPO / prf.SCRIPTS["/data/dji/boot-adb.sh"]).is_file())
        self.assertTrue((REPO / prf.SCRIPTS["/data/dji/usb_adb.sh"]).is_file())
        self.assertNotIn("artifacts/permaroot", " ".join(prf.SCRIPTS.values()))

    def test_kill_switch_removal_requires_explicit_flag(self):
        text = (DUML_DIR / "perma_root_fast.py").read_text()
        self.assertIn("--clear-kill-switch", text)
        self.assertIn('if args.clear_kill_switch:', text)
        self.assertIn('cmds.append("rm -f /data/dji/perma_off")', text)
        # The old unconditional removal must be gone.
        self.assertNotIn('cmds = ["mkdir -p /data/dji", "rm -f /data/dji/perma_off"]',
                         text)

    def test_transport_profiles_do_not_use_19_31_after_0900(self):
        self.assertEqual(tp.PROFILES["n3-0900"].transport, "rce")
        for name in ("n3-1000", "n3-1100", "n3-1300"):
            self.assertEqual(tp.PROFILES[name].transport, "sys_perf", name)


class AutoRootGuard(unittest.TestCase):
    def test_script_syntax_and_closed_handler_backoff(self):
        script = ROOT_TOOLS / "n3_auto_root.sh"
        r = subprocess.run(["bash", "-n", str(script)],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        text = script.read_text()
        self.assertIn("fw 0900", text)
        self.assertIn("19/31 handler unavailable", text)
        probe = text.index("--probe --send --yes")
        cmd = text.index("--cmd")
        guard = text.index("19/31 handler unavailable")
        self.assertLess(probe, guard)
        self.assertLess(guard, cmd)


class RescuePushFallback(unittest.TestCase):
    def test_rearm_push_falls_back_to_base64(self):
        with tempfile.TemporaryDirectory() as td:
            local = Path(td) / "boot-adb.sh"
            payload = b"#!/system/bin/sh\necho test\n"
            local.write_bytes(payload)
            calls = []
            def fake_adb(*args, timeout=30, input_text=None):
                calls.append((args, input_text))
                if args[0] == "push":
                    return 1, "", "adb: push denied"
                return 0, "", ""
            with mock.patch.object(nr, "adb", side_effect=fake_adb):
                ok, method = nr.adb_push_file(local, "/data/dji/boot-adb.sh")
        self.assertTrue(ok)
        self.assertEqual(method, "base64")
        self.assertEqual(calls[1][0][0], "shell")
        self.assertIn("mkdir -p /data/dji", calls[1][0][1])
        self.assertEqual(base64.b64decode(calls[1][1]), payload)


class SdosPreflightDrift(unittest.TestCase):
    def test_preflight_has_payload_card_cross_check(self):
        sys.path.insert(0, str(REPO / "tools" / "kernel"))
        import n3_sdos_preflight as pf
        self.assertTrue(hasattr(pf, "check_payload_card_match"))
        source = (REPO / "tools" / "kernel" / "n3_sdos_preflight.py").read_text()
        self.assertIn("if args.payload and args.card_root:", source)


if __name__ == "__main__":
    unittest.main()
