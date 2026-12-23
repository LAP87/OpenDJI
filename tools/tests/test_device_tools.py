#!/usr/bin/env python3
"""Offline tests for deterministic device selection, safe-restore G3 boundary
and vendor_push G3 refusal. No hardware, no network, no real adb needed.

Run:
  python3 -m unittest discover -s tools/tests -p 'test_device_tools.py' -v
"""
from __future__ import annotations

import importlib.util
import json
import os
import stat
import subprocess
import sys
import tempfile
import textwrap
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "common"))
import adb_select  # noqa: E402

SAFE_RESTORE = REPO / "tools" / "safe-restore" / "safe_restore.py"
VENDOR_PUSH = REPO / "tools" / "root" / "vendor_push.py"


def make_fake_adb(dirpath: Path, body: str) -> Path:
    p = dirpath / "adb"
    p.write_text("#!/usr/bin/env python3\n" + textwrap.dedent(body))
    p.chmod(0o755)
    return p


class AdbSelectTests(unittest.TestCase):
    def test_parse_and_selection_matrix(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                print("List of devices attached")
                print("SAME\\tdevice product:e3t_zv902 model:e3t_zv902 device:e3t_zv902 transport_id:27 usb:3-2")
                print("SAME\\tdevice product:e3t_zv300 model:e3t_zv300 device:e3t_zv300 transport_id:34 usb:3-1")
            """)
            entries = adb_select.parse_devices_l("List of devices attached\n"
                                                 "SAME device product:e3t_zv902 "
                                                 "transport_id:27 usb:3-2\n")
            self.assertEqual(entries[0].transport_id, "27")
            self.assertEqual(entries[0].usb, "3-2")
            with self.assertRaises(adb_select.SelectionError):
                adb_select.select_adb([str(stub)])
            sel = adb_select.select_adb([str(stub)], transport="27")
            self.assertEqual(sel.prefix, [str(stub), "-t", "27"])
            self.assertEqual(sel.product, "e3t_zv902")
            sel = adb_select.select_adb([str(stub)], product="g3")
            self.assertEqual(sel.prefix, [str(stub), "-t", "27"])
            sel = adb_select.select_adb([str(stub)], usb_port="3-1")
            self.assertEqual(sel.prefix, [str(stub), "-t", "34"])
            with self.assertRaises(adb_select.SelectionError):
                adb_select.select_adb([str(stub)], serial="SAME")
            with self.assertRaises(adb_select.SelectionError):
                adb_select.select_adb([str(stub)], product="e3t")

    def test_explicit_distinct_serial_selection(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                print("List of devices attached")
                print("G3SDADB\\tdevice product:e3t_zv902 model:e3t_zv902 device:e3t_zv902 transport_id:27 usb:3-2")
                print("987654321ABCDEF\\tdevice product:e3t_zv300 model:e3t_zv300 device:e3t_zv300 transport_id:34 usb:3-1")
            """)
            sel = adb_select.select_adb([str(stub)], serial="G3SDADB")
            self.assertEqual(sel.serial, "G3SDADB")
            self.assertEqual(sel.product, "e3t_zv902")
            self.assertEqual(sel.prefix, [str(stub), "-s", "G3SDADB"])
            with self.assertRaises(adb_select.SelectionError):
                adb_select.select_adb([str(stub)], serial="NOPE")

    def test_single_device_auto_select(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                print("List of devices attached")
                print("ABC\\tdevice product:e3t_zv902 transport_id:27 usb:3-2")
            """)
            sel = adb_select.select_adb([str(stub)])
            self.assertEqual(sel.serial, "ABC")
            self.assertEqual(sel.prefix, [str(stub), "-s", "ABC"])

    def test_push_base64_fallback(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            log = td / "shell.log"
            stub = make_fake_adb(td, f"""
                import sys
                args = sys.argv[1:]
                if args[0] == "push":
                    print("remote Permission denied", file=sys.stderr)
                    sys.exit(1)
                if args[0] == "shell":
                    data = sys.stdin.read()
                    open({str(log)!r}, "w").write(" ".join(args[1:]) + "\\n" + data)
                    sys.exit(0)
                sys.exit(2)
            """)
            src = td / "src.bin"
            src.write_bytes(b"hello\x00world")
            res = adb_select.adb_push_file([str(stub)], src,
                                           "/data/local/odji/x.bin",
                                           mode="0755")
            self.assertTrue(res.ok, res.stderr)
            self.assertEqual(res.method, "shell-base64")
            text = log.read_text()
            self.assertIn("base64 -d", text)
            self.assertIn("mv -f", text)
            self.assertIn("chmod 0755", text)

    def test_usb_selectors(self):
        class Dev:
            def __init__(self, bus, ports, prod, serial):
                self.bus = bus
                self.port_numbers = ports
                self.product = prod
                self.serial_number = serial
                self.address = 5
        devs = [Dev(3, (2,), "DJI Goggles 3", "SAME"),
                Dev(3, (1,), "DJI Goggles N3", "SAME")]
        self.assertEqual(len(adb_select.select_usb_devices(
            devs, usb_port="3-2")), 1)
        self.assertEqual(adb_select.usb_port_path(devs[0]), "3-2")
        self.assertEqual(len(adb_select.select_usb_devices(
            devs, product="g3")), 1)
        self.assertEqual(len(adb_select.select_usb_devices(
            devs, serial_number="SAME")), 2)
        self.assertEqual(adb_select.parse_bus_device("3:5"), (3, 5))


class SafeRestoreG3Tests(unittest.TestCase):
    def _backup_dir(self, td: Path) -> Path:
        bdir = td / "backup"
        bdir.mkdir()
        (bdir / "vendor.img").write_bytes(b"\xaa" * 4096)
        (bdir / "manifest.json").write_text(json.dumps({
            "created_by": "test", "tool_version": "2.0",
            "device_class": "e3t",
            "partitions": {
                "vendor": {"size": 4096, "sha256": "0" * 64,
                           "stable": True, "node": "/dev/block/by-name/vendor"}
            },
        }))
        return bdir

    def test_auto_on_g3_1600_refuses_clearly(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                import sys
                args = sys.argv[1:]
                if len(args) >= 2 and args[0] in ("-s", "-t"):
                    args = args[2:]
                if args and args[0] == "devices":
                    print("List of devices attached")
                    print("SAME\\tdevice product:e3t_zv902 transport_id:27 usb:3-2")
                    sys.exit(0)
                cmd = " ".join(args[1:]) if args and args[0] == "shell" else ""
                if cmd.startswith("getprop ro.product.device"):
                    print("e3t_zv902")
                elif cmd.startswith("getprop ro.product.model"):
                    print("e3t_zv902")
                elif cmd.startswith("getprop ro.build.version.incremental"):
                    print("38460")
                elif cmd.startswith("getprop ro.build.fingerprint"):
                    print("e3t/e3t_zv902/e3t_zv902:9/PD1A.180720.031/38460:userdebug/test-keys")
                elif "dd if=/dev/zero of=" in cmd:
                    print("dd: can't open '/dev/block/by-name/vendor': Permission denied")
                    print("rc=1")
                sys.exit(0)
            """)
            bdir = self._backup_dir(td)
            r = subprocess.run(
                [sys.executable, str(SAFE_RESTORE), "restore", str(bdir),
                 "--partitions", "vendor", "--write", "--auto",
                 "--adb", str(stub)],
                capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
            self.assertIn("REFUSED", r.stdout)
            self.assertIn("G3", r.stdout)
            self.assertIn("19/31", r.stdout)
            self.assertNotIn("writing", r.stdout)
            # backup untouched
            self.assertEqual((bdir / "vendor.img").read_bytes(), b"\xaa" * 4096)


class InstallModsTests(unittest.TestCase):
    def test_plan_only_and_g3_paths(self):
        spec = importlib.util.spec_from_file_location(
            "install_mods_mod", REPO / "mods" / "host" / "install_mods.py")
        im = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        sys.modules[spec.name] = im
        # install_mods imports elf_validate from its own dir
        sys.path.insert(0, str(REPO / "mods" / "host"))
        spec.loader.exec_module(im)
        with tempfile.TemporaryDirectory() as td:
            build = Path(td)
            for name in ("libodji_loader.so", "mod_analog_menu.so",
                         "mod_display_hook.so", "mod_duml_probe.so",
                         "mod_duss_probe.so", "mod_menu_inject.so",
                         "mod_g2_video0.so", "mod_pc_display.so",
                         "mod_wms_probe.so"):
                (build / name).write_bytes(b"x")
            im.set_roots(im.G3_ROOT, im.G3_STATE)
            items, preloads = im.plan(str(build), only=["display-hook"],
                                      model="g3")
            notes = {note for _, _, note in items}
            self.assertIn("loader", notes)
            self.assertIn("display-hook", notes)
            self.assertNotIn("analog-menu", notes)
            dsts = [dst for _, dst, _ in items]
            self.assertIn("/data/local/odji/libodji_loader.so", dsts)
            self.assertIn("/data/local/odji/mod_display-hook.so", dsts)
            self.assertIn("/data/local/odji/libodji_loader.so", preloads)
            self.assertIn("/data/local/odji/mod_display-hook.so", preloads)

            # Full G3 plan must include duss-probe (opt-in hook) and exclude
            # N3/G2-only mods and unlisted dirs.
            items, preloads = im.plan(str(build), model="g3")
            notes = {note for _, _, note in items}
            self.assertIn("analog-menu", notes)
            self.assertIn("display-hook", notes)
            self.assertIn("duml-probe", notes)
            self.assertIn("duss-probe", notes)
            self.assertIn("/data/local/odji/mod_duss-probe.so",
                          [dst for _, dst, _ in items])
            for banned in ("menu-inject", "pc-display", "wms-probe",
                           "g2-video0", "hdvt-channel",
                           "vendor-test", "mount-test", "memfd-probe"):
                self.assertNotIn(banned, notes, banned)
            self.assertNotIn("/data/local/odji/mod_menu-inject.so", preloads)
            self.assertIn("/data/local/odji/mod_duml-probe.so", preloads)
            self.assertIn("/data/local/odji/mod_display-hook.so", preloads)
            # duss-probe is a dlopen/inline hook, not an LD_PRELOAD entry.
            self.assertNotIn("/data/local/odji/mod_duss-probe.so", preloads)
            items, preloads = im.plan(str(build), only=["duss-probe"],
                                      model="g3")
            self.assertIn("duss-probe", {note for _, _, note in items})
            self.assertNotIn("/data/local/odji/mod_duss-probe.so", preloads)
            # --only for an unsupported mod fails clearly.
            with self.assertRaises(SystemExit) as cm:
                im.plan(str(build), only=["menu-inject"], model="g3")
            self.assertIn("not supported on g3", str(cm.exception))
            with self.assertRaises(SystemExit) as cm:
                im.plan(str(build), only=["g2-video0"], model="g3")
            self.assertIn("not in mods/manifest.toml", str(cm.exception))

    def test_g2_plan_filters_and_paths(self):
        spec = importlib.util.spec_from_file_location(
            "install_mods_g2_mod", REPO / "mods" / "host" / "install_mods.py")
        im = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        sys.modules[spec.name] = im
        if str(REPO / "mods" / "host") not in sys.path:
            sys.path.insert(0, str(REPO / "mods" / "host"))
        spec.loader.exec_module(im)
        with tempfile.TemporaryDirectory() as td:
            build = Path(td)
            for name in ("libodji_loader.so", "mod_duss_probe.so",
                         "mod_display_hook.so", "mod_analog_menu.so",
                         "mod_resource_redirect.so", "mod_g2_video0.so"):
                (build / name).write_bytes(b"x")
            im.set_roots(im.G2_MODS, im.G2_STATE, loader=im.G2_LOADER)
            items, preloads = im.plan(str(build), model="g2")
            notes = {note for _, _, note in items}
            self.assertIn("loader", notes)
            self.assertIn("duss-probe", notes)
            for banned in ("display-hook", "analog-menu", "resource-redirect",
                           "menu-inject", "g2-video0", "duml-probe",
                           "wms-probe", "hdvt-channel"):
                self.assertNotIn(banned, notes, banned)
            dsts = [dst for _, dst, _ in items]
            self.assertIn("/data/local/tmp/odji/libodji_loader.so", dsts)
            self.assertIn("/data/local/tmp/odji/mods/mod_duss-probe.so", dsts)
            self.assertIn("/data/local/tmp/odji/mod_duss-probe.json", dsts)
            self.assertEqual(preloads, ["/data/local/tmp/odji/libodji_loader.so"])
            # duss-probe is statically listed for G2 and enabled for G3.
            items, _ = im.plan(str(build), only=["duss-probe"], model="g2")
            self.assertIn("duss-probe", {n for _, _, n in items})
            items, _ = im.plan(str(build), only=["duss-probe"], model="g3")
            self.assertIn("duss-probe", {n for _, _, n in items})
            with self.assertRaises(SystemExit) as cm:
                im.plan(str(build), only=["display-hook"], model="g2")
            self.assertIn("not supported on g2", str(cm.exception))
            with self.assertRaises(SystemExit) as cm:
                im.plan(str(build), only=["g2-video0"], model="g2")
            self.assertIn("not in mods/manifest.toml", str(cm.exception))
        self.assertEqual(im._resolve_model({"is_g2": True}, None), "g2")
        self.assertEqual(im._resolve_model(
            None, type("S", (), {"product": "e3t_zv900"})()), "g2")

    def test_cli_dry_run_autodetects_g2_and_fails_closed_live(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                import sys
                args = sys.argv[1:]
                if len(args) >= 2 and args[0] in ("-s", "-t"):
                    args = args[2:]
                if args and args[0] == "devices":
                    print("List of devices attached")
                    print("SAME\\tdevice product:e3t_zv900 transport_id:41 usb:3-3")
                    sys.exit(0)
                cmd = " ".join(args[1:]) if args and args[0] == "shell" else ""
                if cmd.startswith("getprop ro.product.device"):
                    print("e3t_zv900")
                elif cmd.startswith("getprop ro.build.version.incremental"):
                    print("19109")
                elif cmd.startswith("getprop ro.build.fingerprint"):
                    print("e3t/e3t_zv900/e3t_zv900:9/PD1A.180720.031/19109:userdebug/test-keys")
                sys.exit(0)
            """)
            build = td / "build"
            build.mkdir()
            env = dict(os.environ)
            env["PATH"] = str(td) + os.pathsep + env.get("PATH", "")
            r = subprocess.run(
                [sys.executable, str(REPO / "mods" / "host" / "install_mods.py"),
                 "--build-dir", str(build), "--only", "duss-probe",
                 "--product", "g2"],
                capture_output=True, text=True, timeout=30, env=env)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("G2", r.stdout)
            self.assertIn("model=g2", r.stdout)
            self.assertIn("/data/local/tmp/odji/mod_duss-probe.json", r.stdout)
            self.assertIn("DRY RUN ONLY", r.stdout)
            # Live execution is fail-closed for G2 (no verified dji_sys path).
            r = subprocess.run(
                [sys.executable, str(REPO / "mods" / "host" / "install_mods.py"),
                 "--build-dir", str(build), "--only", "duss-probe",
                 "--product", "g2", "--yes", "--i-own-this-device"],
                capture_output=True, text=True, timeout=30, env=env)
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("refusing G2 live install/launch", r.stdout + r.stderr)

    def test_cli_dry_run_autodetects_g3_1600(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                import sys
                args = sys.argv[1:]
                if len(args) >= 2 and args[0] in ("-s", "-t"):
                    args = args[2:]
                if args and args[0] == "devices":
                    print("List of devices attached")
                    print("SAME\\tdevice product:e3t_zv902 transport_id:27 usb:3-2")
                    print("SAME\\tdevice product:e3t_zv300 transport_id:34 usb:3-1")
                    sys.exit(0)
                cmd = " ".join(args[1:]) if args and args[0] == "shell" else ""
                if cmd.startswith("getprop ro.product.device"):
                    print("e3t_zv902")
                elif cmd.startswith("getprop ro.build.version.incremental"):
                    print("38460")
                elif cmd.startswith("getprop ro.build.fingerprint"):
                    print("e3t/e3t_zv902/e3t_zv902:9/PD1A.180720.031/38460:userdebug/test-keys")
                sys.exit(0)
            """)
            build = td / "build"
            build.mkdir()
            env = dict(os.environ)
            env["PATH"] = str(td) + os.pathsep + env.get("PATH", "")
            r = subprocess.run(
                [sys.executable, str(REPO / "mods" / "host" / "install_mods.py"),
                 "--build-dir", str(build), "--only", "analog-menu",
                 "--transport", "27"],
                capture_output=True, text=True, timeout=30, env=env)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("G3 1600", r.stdout)
            self.assertIn("/data/local/odji/mod_analog-menu.json", r.stdout)
            self.assertIn("DRY RUN ONLY", r.stdout)

            # Full G3 dry-run plan without --only excludes N3/G2-only mods.
            r = subprocess.run(
                [sys.executable, str(REPO / "mods" / "host" / "install_mods.py"),
                 "--build-dir", str(build), "--transport", "27"],
                capture_output=True, text=True, timeout=30, env=env)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            for want in ("mod_analog-menu.json", "mod_display-hook.json",
                         "mod_sounds.json", "mod_clip-poll.json",
                         "mod_duss-probe.json"):
                self.assertIn(want, r.stdout)
            for banned in ("mod_menu-inject", "mod_pc-display",
                           "mod_wms-probe", "mod_wms-bitrate",
                           "mod_hdvt-channel", "mod_g2_video0", "g2-video0",
                           "mod_vendor-test", "mod_mount-test"):
                self.assertNotIn(banned, r.stdout)
            preload_line = next(line for line in r.stdout.splitlines()
                                if line.strip().startswith("LD_PRELOAD="))
            self.assertNotIn("duss-probe", preload_line)
            # --only N3-only mod on G3 is refused before any push.
            r = subprocess.run(
                [sys.executable, str(REPO / "mods" / "host" / "install_mods.py"),
                 "--build-dir", str(build), "--only", "menu-inject",
                 "--transport", "27"],
                capture_output=True, text=True, timeout=30, env=env)
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("not supported on g3", r.stdout + r.stderr)


class SafeRestoreMountTests(unittest.TestCase):
    def _load_module(self):
        spec = importlib.util.spec_from_file_location(
            "safe_restore_mod", SAFE_RESTORE)
        mod = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(mod)
        return mod

    def test_mount_table_fallbacks_when_proc_mounts_denied(self):
        mod = self._load_module()
        self.assertEqual(mod.parse_mountinfo(
            "36 1 179:0 / /mnt rw,relatime - ext4 /dev/block/m1 rw\n"),
            {"/dev/block/m1"})
        self.assertEqual(mod.parse_proc_mounts(
            "/dev/block/m1 /mnt ext4 rw,seclabel 0 0\n"), {"/dev/block/m1"})
        self.assertEqual(mod.parse_mount_command(
            "/dev/block/m1 on /mnt type ext4 (rw,seclabel)\n"),
            {"/dev/block/m1"})

        # /proc/mounts denied (su on G3 1600); mountinfo works
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                import sys
                args = sys.argv[1:]
                cmd = " ".join(args[1:]) if args and args[0] == "shell" else ""
                if "mountinfo" in cmd:
                    print("36 1 179:0 / /vendor rw,relatime - ext4 /dev/block/by-name/vendor rw")
                elif "/proc/mounts" in cmd:
                    pass  # denied: empty stdout
                elif cmd.startswith("mount"):
                    print("/dev/block/by-name/vendor on /vendor type ext4 (rw,seclabel)")
            """)
            m = mod.Map([str(stub)], None)
            self.assertTrue(m.mounted_rw("vendor"))
            self.assertFalse(m.mounted_rw("system"))

        # platform by-name source path should match by partition basename
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                import sys
                args = sys.argv[1:]
                cmd = " ".join(args[1:]) if args and args[0] == "shell" else ""
                if "mountinfo" in cmd:
                    print("36 1 179:0 / /vendor rw,relatime - ext4 /dev/block/platform/soc/f723d000.dwmmc0/by-name/vendor rw")
            """)
            m = mod.Map([str(stub)], None)
            self.assertTrue(m.mounted_rw("vendor"))

        # mountinfo and /proc/mounts denied -> `mount` fallback works
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                import sys
                args = sys.argv[1:]
                cmd = " ".join(args[1:]) if args and args[0] == "shell" else ""
                if cmd.startswith("mount"):
                    print("/dev/block/by-name/vendor on /vendor type ext4 (rw,seclabel)")
            """)
            m = mod.Map([str(stub)], None)
            self.assertTrue(m.mounted_rw("vendor"))


class VendorPushG3Tests(unittest.TestCase):
    def test_probe_refuses_g3_before_rce(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                import sys
                args = sys.argv[1:]
                if len(args) >= 2 and args[0] in ("-s", "-t"):
                    args = args[2:]
                if args and args[0] == "devices":
                    print("List of devices attached")
                    print("SAME\\tdevice product:e3t_zv902 transport_id:27 usb:3-2")
                    print("SAME\\tdevice product:e3t_zv300 transport_id:34 usb:3-1")
                    sys.exit(0)
                cmd = " ".join(args[1:]) if args and args[0] == "shell" else ""
                if cmd.startswith("getprop ro.product.device"):
                    print("e3t_zv902")
                elif cmd.startswith("getprop ro.build.version.incremental"):
                    print("38460")
                elif cmd.startswith("getprop ro.build.fingerprint"):
                    print("e3t/e3t_zv902/e3t_zv902:9/PD1A.180720.031/38460:userdebug/test-keys")
                sys.exit(0)
            """)
            # vendor_push hardcodes ["adb"]; put fake adb first in PATH
            env = dict(os.environ)
            env["PATH"] = str(td) + os.pathsep + env.get("PATH", "")
            r = subprocess.run(
                [sys.executable, str(VENDOR_PUSH), "--probe", "--transport", "27"],
                capture_output=True, text=True, timeout=30, env=env)
            self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
            self.assertIn("G3", r.stdout)
            self.assertIn("19/31", r.stdout)
            self.assertIn("install_mods.py", r.stdout)
            self.assertNotIn("blackbox RCE alive", r.stdout)


if __name__ == "__main__":
    unittest.main(verbosity=2)
