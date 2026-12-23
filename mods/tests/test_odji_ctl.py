#!/usr/bin/env python3
"""Offline tests for mods/host/odji_ctl.py.

A fake `adb` is put on PATH/ODJI_ADB: it implements the handful of shell
commands the control plane uses and stores device files under a temp root.
No real device, no network, no writes outside the temp dir.

Run:
  python3 -m unittest discover -s mods/tests -p 'test_odji_ctl.py' -v
  pytest mods/tests/test_odji_ctl.py -q        # if pytest is installed
"""
from __future__ import annotations

import importlib.util
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
CTL = REPO / "mods" / "host" / "odji_ctl.py"
MANIFEST = REPO / "mods" / "manifest.toml"
AGENT = REPO / "mods" / "device" / "odji_agent.sh"

FAKE_ADB = r'''#!/usr/bin/env python3
import base64, json, os, re, shutil, sys
from pathlib import Path

root = Path(os.environ["FAKE_ADB_ROOT"])
specs = json.loads(os.environ.get("FAKE_ADB_SPECS", "[]"))
if not specs:
    devices = [d for d in os.environ.get("FAKE_ADB_DEVICES", "").split(",") if d]
    product = os.environ.get("FAKE_ADB_PRODUCT", "e3t_zv300")
    firmware = os.environ.get("FAKE_ADB_FIRMWARE", "29024")
    for i, d in enumerate(devices):
        specs.append({
            "serial": d, "state": "device", "product": product,
            "firmware": firmware, "transport_id": str(i + 1),
            "usb": "3-%d" % (i + 1),
        })

args = sys.argv[1:]
serial = None
transport = None
if len(args) >= 2 and args[0] == "-s":
    serial, args = args[1], args[2:]
elif len(args) >= 2 and args[0] == "-t":
    transport, args = args[1], args[2:]

def out(s="", rc=0):
    print(s)
    sys.exit(rc)

def dev_path(p):
    return root / p.lstrip("/")

def read(p):
    fp = dev_path(p)
    return fp.read_text() if fp.is_file() else ""

def current():
    if transport is not None:
        hits = [s for s in specs if str(s.get("transport_id")) == str(transport)]
        if len(hits) != 1:
            out("error: device '%s' not found" % transport, 1)
        return hits[0]
    if serial is not None:
        hits = [s for s in specs if s["serial"] == serial]
        if len(hits) > 1:
            out("adb: more than one device with serial %s" % serial, 1)
        if not hits:
            out("error: device '%s' not found" % serial, 1)
        return hits[0]
    if len(specs) == 1:
        return specs[0]
    out("error: more than one device/emulator", 1)

if not args:
    sys.exit(2)

if args[0] == "devices":
    lines = ["List of devices attached"]
    for s in specs:
        prod = s.get("product", "")
        fields = [
            "product:%s" % prod,
            "model:%s" % s.get("model", prod),
            "device:%s" % s.get("device", prod),
        ]
        if s.get("transport_id"):
            fields.append("transport_id:%s" % s["transport_id"])
        if s.get("usb"):
            fields.append("usb:%s" % s["usb"])
        lines.append("%s\t%s\t%s" % (s["serial"], s.get("state", "device"),
                                     " ".join(fields)))
    out("\n".join(lines))

if args[0] == "push":
    cur = current()
    src, dst = args[1], args[2]
    deny = os.environ.get("FAKE_ADB_DENY_PUSH_PREFIX", "")
    if deny and dst.startswith(deny):
        out("adb: error: failed to copy '%s' to '%s': remote Permission denied" % (src, dst), 1)
    dp = dev_path(dst)
    dp.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dp)
    out("1 file pushed")

if args[0] != "shell":
    out("", 0)

cur = current()
cmd = " ".join(args[1:]).strip()

def strip_redir(cmd):
    return cmd.split(" 2>")[0].split(" || ")[0].split(" && ")[0].strip()

if cmd.startswith("mkdir -p "):
    m = re.match(r"mkdir -p (\S+)", cmd)
    if m:
        dev_path(m.group(1)).mkdir(parents=True, exist_ok=True)
    if "base64 -d >" not in cmd:
        out()

if "base64 -d >" in cmd:
    data = base64.b64decode(sys.stdin.read() or "")
    m = re.search(r"mkdir -p (\S+)", cmd)
    if m:
        dev_path(m.group(1)).mkdir(parents=True, exist_ok=True)
    tm = re.search(r"base64 -d > (\S+?);", cmd)
    if not tm:
        tm = re.search(r"base64 -d > (\S+)", cmd)
    mv = re.search(r"mv -f (\S+) (\S+)", cmd)
    if not tm or not mv:
        out("bad base64 fallback command", 1)
    tmp = dev_path(mv.group(1))
    dst = dev_path(mv.group(2))
    tmp.parent.mkdir(parents=True, exist_ok=True)
    tmp.write_bytes(data)
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp.replace(dst)
    out()

if cmd == "id":
    out("uid=0(root) gid=0(root) context=u:r:su:s0")
elif cmd.startswith("getprop "):
    prop = cmd.split(None, 1)[1]
    prod = cur.get("product", "e3t_zv300")
    fw = cur.get("firmware", "29024")
    props = {
        "ro.product.device": prod,
        "ro.product.model": cur.get("model", prod),
        "ro.build.version.incremental": fw,
        "ro.build.fingerprint": "e3t/%s/%s:9/PD1A.180720.031/%s:userdebug/test-keys" % (prod, prod, fw),
        "ro.product.device ": prod,
    }
    out(props.get(prop, ""))
elif cmd.startswith("getprop"):
    prod = cur.get("product", "e3t_zv300")
    fw = cur.get("firmware", "29024")
    out("[ro.product.device]: [%s]\n[ro.build.version.incremental]: [%s]" % (prod, fw))
elif cmd.startswith("cat /proc/sys/kernel/random/boot_id"):
    out("00000000-1111-2222-3333-444444444444")
elif cmd.startswith("test -f "):
    p = strip_redir(cmd)[len("test -f "):].strip()
    out("yes" if dev_path(p).is_file() else "no")
elif cmd.startswith("test -d "):
    p = strip_redir(cmd)[len("test -d "):].strip()
    out("yes" if dev_path(p).is_dir() else "no")
elif cmd.startswith("cat "):
    p = strip_redir(cmd)[len("cat "):].strip()
    out(read(p))
elif cmd.startswith("ls "):
    spec = strip_redir(cmd)[len("ls "):].strip()
    if spec.endswith("/*.so"):
        d = dev_path(spec[:-5])
        names = sorted(x.name for x in d.glob("*.so")) if d.is_dir() else []
        out("\n".join(str(d) + "/" + n for n in names))
    else:
        d = dev_path(spec)
        names = sorted(x.name for x in d.iterdir()) if d.is_dir() else []
        out("\n".join(names))
elif cmd.startswith("touch "):
    p = dev_path(cmd[len("touch "):].strip())
    p.parent.mkdir(parents=True, exist_ok=True)
    p.touch()
    out()
elif cmd.startswith("rm -f "):
    for p in cmd[len("rm -f "):].split():
        fp = dev_path(p)
        if fp.is_file() or fp.is_symlink():
            fp.unlink()
    out()
elif cmd.startswith("pidof "):
    out(os.environ.get("FAKE_ADB_UI_PID", ""))
elif cmd.startswith("tail "):
    m = re.match(r"tail -n (\d+) (\S+)", cmd)
    if m:
        fp = dev_path(m.group(2))
        if fp.is_file():
            out("\n".join(fp.read_text().splitlines()[-int(m.group(1)):]))
    out()
elif cmd.startswith("echo ") and " > " in cmd:
    body, p = cmd[len("echo "):].split(" > ", 1)
    body = body.strip().strip("'\"")
    fp = dev_path(p.strip())
    fp.parent.mkdir(parents=True, exist_ok=True)
    fp.write_text(body + "\n")
    out()
else:
    out()  # setprop, chmod, killall, etc.
'''


class FakeDevice:
    def __init__(self, devices=("SERIAL1",), product="e3t_zv300",
                 firmware="29024", adb_path=None, specs=None,
                 deny_push_prefix=None):
        self.tmp = tempfile.mkdtemp(prefix="odji-test-")
        self.root = Path(self.tmp) / "device"
        self.bin = Path(self.tmp) / "bin"
        self.root.mkdir()
        self.bin.mkdir()
        stub = self.bin / "adb"
        stub.write_text(FAKE_ADB)
        stub.chmod(0o755)
        if specs is None:
            specs = [
                {"serial": s, "state": "device", "product": product,
                 "firmware": firmware, "transport_id": str(i + 1),
                 "usb": f"3-{i + 1}"}
                for i, s in enumerate(devices)
            ]
        self.env = dict(os.environ)
        self.env.update({
            "FAKE_ADB_ROOT": str(self.root),
            "FAKE_ADB_SPECS": json.dumps(specs),
            "FAKE_ADB_DEVICES": ",".join(devices),
            "FAKE_ADB_PRODUCT": product,
            "FAKE_ADB_FIRMWARE": firmware,
            "PATH": str(self.bin) + os.pathsep + os.environ.get("PATH", ""),
            "ODJI_ADB": str(stub),
        })
        if deny_push_prefix:
            self.env["FAKE_ADB_DENY_PUSH_PREFIX"] = deny_push_prefix

    def close(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def file(self, p: str) -> Path:
        return self.root / p.lstrip("/")

    def exists(self, p: str) -> bool:
        return self.file(p).exists()

    def read(self, p: str) -> str:
        return self.file(p).read_text() if self.file(p).is_file() else ""


def run(args, env, timeout=60):
    r = subprocess.run([sys.executable, str(CTL)] + args,
                       capture_output=True, text=True, env=env, timeout=timeout)
    try:
        data = json.loads(r.stdout)
    except json.JSONDecodeError:
        data = None
    return r.returncode, data, r.stdout, r.stderr


def load_module():
    spec = importlib.util.spec_from_file_location("odji_ctl_mod", CTL)
    mod = importlib.util.module_from_spec(spec)
    assert spec.loader is not None
    sys.modules[spec.name] = mod  # dataclasses needs the module registered
    spec.loader.exec_module(mod)
    return mod


class ManifestTests(unittest.TestCase):
    def test_manifest_parses_and_is_consistent(self):
        mod = load_module()
        m = mod.load_manifest(MANIFEST)
        self.assertEqual(m.schema, 1)
        self.assertEqual(len(m.mods), 25)
        # every table key is the id, every dep exists
        for key, entry in m.mods.items():
            self.assertEqual(key, entry.id)
            for dep in entry.deps:
                self.assertIn(dep, m.mods)
        self.assertTrue(m.mods["resource-redirect"].default)
        self.assertEqual(m.mods["resource-redirect"].devices, ["n3", "g3"])
        self.assertIn("resource-redirect", m.defaults("n3"))
        self.assertEqual(m.mods["vendor-test"].installable, False)
        # clip-poll now audited on 1600 too; input-guard is an interposer.
        self.assertTrue(m.mods["clip-poll"].preload)
        self.assertFalse(m.mods["clip-poll"].default)
        self.assertEqual(m.mods["clip-poll"].devices, ["n3", "g3"])
        self.assertEqual(m.mods["input-guard"].type, "preload")
        self.assertIn("g3", m.mods["sounds"].devices)
        self.assertIn("g3", m.mods["background"].devices)
        self.assertIn("g3", m.mods["sdr-view"].devices)
        self.assertEqual(m.mods["menu-inject"].devices, ["n3"])
        # buzzer-mute: N3-only due to packed 8/12-byte thunks on G3 1600.
        self.assertEqual(m.mods["buzzer-mute"].devices, ["n3"])
        # duss-probe: opt-in hook on N3 (dji_sys), G3 1400/1600 (root-su UI)
        # and G2 statically audited (g2 capability remains fail-closed).
        self.assertEqual(m.mods["duss-probe"].devices, ["n3", "g2", "g3"])
        self.assertFalse(m.mods["duss-probe"].default)
        self.assertEqual(m.mods["duss-probe"].target_for("n3"), "dji_sys")
        self.assertEqual(m.mods["duss-probe"].target_for("g3"), "ui")
        self.assertEqual(m.mods["duss-probe"].target_for("g2"), "dji_sys")
        self.assertIn("38460", str(m.devices["g3"].get("firmware_seen", "")))
        self.assertIn("e3t_zv900", m.devices["g2"]["product"])
        self.assertIn("19109", str(m.devices["g2"].get("firmware_seen", "")))
        self.assertIn("enable_uvc", str(m.devices["g2"].get("root", "")))
        self.assertIn("blocked", str(m.devices["g2"].get("target_launch", "")))
        self.assertFalse(m.capabilities["g2"])

    def test_duss_probe_per_model_target_in_index_and_plan(self):
        mod = load_module()
        m = mod.load_manifest(MANIFEST)
        n3_line = next(line for line in mod._index_text(m, "n3").splitlines()
                       if line.startswith("duss-probe\t"))
        g3_line = next(line for line in mod._index_text(m, "g3").splitlines()
                       if line.startswith("duss-probe\t"))
        self.assertIn("\tdji_sys\t", n3_line)
        self.assertIn("\tui\t", g3_line)
        actions = mod.reconcile_plan(m.for_model("n3"), "n3",
                                     ["duss-probe"], None)
        dji = next(a for a in actions
                   if a["path"].endswith("preload.dji_sys.list"))
        self.assertIn("mod_duss-probe.so", dji["detail"])
        actions = mod.reconcile_plan(m.for_model("g3"), "g3",
                                     ["duss-probe"], None)
        paths = [a["path"] for a in actions]
        self.assertNotIn("/data/local/odji/preload.dji_sys.list", paths)
        preload = next(a for a in actions
                       if a["path"] == "/data/local/odji/preload.list")
        self.assertNotIn("mod_duss-probe.so", preload["detail"])

    def test_g3_paths_override(self):
        mod = load_module()
        m = mod.load_manifest(MANIFEST)
        n3 = m.for_model("n3")
        g3 = m.for_model("g3")
        self.assertEqual(n3.state_dir, "/data/local/tmp/odji")
        self.assertEqual(n3.mods_dir, "/vendor")
        self.assertEqual(g3.state_dir, "/data/local/odji")
        self.assertEqual(g3.mods_dir, "/data/local/odji")
        self.assertEqual(g3.loader, "/data/local/odji/libodji_loader.so")
        self.assertEqual(g3.preload_file, "/data/local/odji/preload.list")
        self.assertEqual(g3.intent_file, "/data/local/odji/mods.enabled")
        self.assertEqual(g3.index_file, "/data/local/odji/mods.index")

    def test_g2_paths_override(self):
        mod = load_module()
        m = mod.load_manifest(MANIFEST)
        g2 = m.for_model("g2")
        self.assertEqual(g2.state_dir, "/data/local/tmp/odji")
        self.assertEqual(g2.mods_dir, "/data/local/tmp/odji/mods")
        self.assertEqual(g2.loader, "/data/local/tmp/odji/libodji_loader.so")
        self.assertEqual(g2.preload_file, "/data/local/tmp/odji/preload.list")
        self.assertEqual(g2.intent_file, "/data/local/tmp/odji/mods.enabled")
        self.assertEqual(g2.index_file, "/data/local/tmp/odji/mods.index")
        self.assertIn("duss-probe", [x.id for x in g2.supported("g2")])

    def test_mini_parser_matches_tomllib(self):
        try:
            import tomllib
        except ImportError:  # Python < 3.11
            self.skipTest("tomllib not available")
        mod = load_module()
        text = MANIFEST.read_text(encoding="utf-8")
        self.assertEqual(mod._mini_toml(text), tomllib.loads(text))

    def test_every_mod_path_exists(self):
        mod = load_module()
        m = mod.load_manifest(MANIFEST)
        for entry in m.mods.values():
            self.assertTrue((REPO / entry.path).is_dir(), entry.path)


class DeviceDetectionTests(unittest.TestCase):
    def setUp(self):
        self.devices = []

    def tearDown(self):
        for d in self.devices:
            d.close()

    def make(self, **kw):
        d = FakeDevice(**kw)
        self.devices.append(d)
        return d

    def test_zero_devices(self):
        d = self.make(devices=())
        rc, data, out, err = run(["status", "--json"], d.env)
        self.assertEqual(rc, 3)                      # EXIT_NO_DEVICE
        self.assertFalse(data["ok"])
        self.assertEqual(data["error"]["code"], 3)
        # list still works without a device (manifest-only view)
        rc, data, out, err = run(["list", "--json"], d.env)
        self.assertEqual(rc, 0)
        self.assertTrue(any("no adb device" in w for w in data["warnings"]))
        self.assertIsNone(data["device"])

    def test_one_device(self):
        d = self.make(devices=("SERIAL1",))
        rc, data, out, err = run(["status", "--json"], d.env)
        self.assertEqual(rc, 0, err)
        self.assertEqual(data["device"]["model"], "n3")
        self.assertEqual(data["device"]["serial"], "SERIAL")
        self.assertNotIn("SERIAL1", out)
        self.assertEqual(data["data"]["state_dir"], "/data/local/tmp/odji")

    def test_two_devices_requires_serial(self):
        d = self.make(devices=("SERIAL1", "SERIAL2"))
        rc, data, out, err = run(["status", "--json"], d.env)
        self.assertEqual(rc, 3)
        self.assertIn("--serial", data["error"]["message"])
        rc, data, out, err = run(["status", "--json", "--serial", "SERIAL2"], d.env)
        self.assertEqual(rc, 0, err)
        self.assertEqual(data["device"]["serial"], "SERIAL")
        self.assertNotIn("SERIAL2", out)

    def test_duplicate_serial_transport_and_product_selection(self):
        specs = [
            {"serial": "SAME", "state": "device", "product": "e3t_zv902",
             "firmware": "38460", "transport_id": "27", "usb": "3-2"},
            {"serial": "SAME", "state": "device", "product": "e3t_zv300",
             "firmware": "29024", "transport_id": "34", "usb": "3-1"},
        ]
        d = self.make(devices=(), specs=specs)
        rc, data, out, err = run(["status", "--json", "--allow-g3"], d.env)
        self.assertEqual(rc, 3)
        self.assertIn("--transport", data["error"]["message"])
        self.assertNotIn("SAME", out)
        rc, data, out, err = run(
            ["status", "--json", "--allow-g3", "--transport", "27"], d.env)
        self.assertEqual(rc, 0, err)
        self.assertEqual(data["device"]["model"], "g3")
        self.assertEqual(data["data"]["state_dir"], "/data/local/odji")
        self.assertEqual(data["data"]["mods_dir"], "/data/local/odji")
        self.assertEqual(data["data"]["loader"], "/data/local/odji/libodji_loader.so")
        # product-aware selection resolves to the unique matching transport
        rc, data, out, err = run(
            ["status", "--json", "--allow-g3", "--product", "g3"], d.env)
        self.assertEqual(rc, 0, err)
        self.assertEqual(data["device"]["model"], "g3")
        self.assertNotIn("SAME", out)
        # ambiguous product (both are e3t devices matching "e3t") fails
        rc, data, out, err = run(
            ["status", "--json", "--allow-g3", "--product", "e3t"], d.env)
        self.assertEqual(rc, 3)
        self.assertIn("more specific selector", data["error"]["message"])

    def test_g3_1600_unlock_and_paths(self):
        d = self.make(product="e3t_zv902", firmware="38460")
        rc, data, out, err = run(["status", "--json"], d.env)
        self.assertEqual(rc, 4)
        self.assertIn("capability flag", data["error"]["message"])
        rc, data, out, err = run(["status", "--json", "--allow-g3"], d.env)
        self.assertEqual(rc, 0, err)
        self.assertEqual(data["device"]["model"], "g3")
        self.assertEqual(data["device"]["firmware"], "38460")
        self.assertEqual(data["data"]["state_dir"], "/data/local/odji")

    def test_g2_detected_and_capability_blocked(self):
        d = self.make(product="e3t_zv900", firmware="19109")
        rc, data, out, err = run(["status", "--json"], d.env)
        self.assertEqual(rc, 4)                      # EXIT_UNSUPPORTED
        self.assertIn("Goggles 2", data["error"]["message"])
        self.assertIn("dji_sys", data["error"]["message"])

    def test_unsupported_device(self):
        d = self.make(product="e3t_zv901")
        rc, data, out, err = run(["status", "--json"], d.env)
        self.assertEqual(rc, 4)                      # EXIT_UNSUPPORTED
        self.assertIn("unsupported device", data["error"]["message"])

    def test_g3_is_gated(self):
        d = self.make(product="e3t_zv902", firmware="32055")
        rc, data, out, err = run(["status", "--json"], d.env)
        self.assertEqual(rc, 4)
        self.assertIn("capability flag", data["error"]["message"])
        rc, data, out, err = run(["status", "--json", "--allow-g3"], d.env)
        self.assertEqual(rc, 0, err)
        self.assertEqual(data["device"]["model"], "g3")

    def test_unknown_mod_id(self):
        d = self.make()
        rc, data, out, err = run(["enable", "not-a-mod", "--json"], d.env)
        self.assertEqual(rc, 2)                      # EXIT_USAGE
        self.assertEqual(data["error"]["code"], 2)

    def test_doctor_without_adb_explains(self):
        d = self.make()
        env = dict(d.env)
        env["ODJI_ADB"] = str(Path(d.tmp) / "missing-adb")
        rc, data, out, err = run(["doctor", "--json"], env)
        self.assertEqual(rc, 3)
        check = next(c for c in data["data"]["checks"] if c["name"] == "adb binary")
        self.assertFalse(check["ok"])
        self.assertTrue(check["remedy"])


class StateTests(unittest.TestCase):
    def setUp(self):
        self.dev = FakeDevice()

    def tearDown(self):
        self.dev.close()

    def _apply(self):
        rc, data, out, err = run(["apply", "--apply", "--json"], self.dev.env)
        self.assertEqual(rc, 0, err)
        return data

    def test_dry_run_writes_nothing(self):
        rc, data, out, err = run(["apply", "--json"], self.dev.env)
        self.assertEqual(rc, 0, err)
        self.assertEqual(data["data"]["mode"], "dry-run")
        self.assertFalse(self.dev.exists("/data/local/tmp/odji/enabled"))
        self.assertFalse(self.dev.exists("/data/local/tmp/odji/mods.enabled"))

    def test_apply_writes_intent_and_markers(self):
        data = self._apply()
        self.assertEqual(data["data"]["mode"], "apply")
        intent = self.dev.read("/data/local/tmp/odji/mods.enabled").split()
        self.assertIn("resource-redirect", intent)
        self.assertIn("duml-probe", intent)
        self.assertIn("sdr-status", intent)
        self.assertTrue(self.dev.exists(
            "/data/local/tmp/odji/enabled/mod_resource-redirect.so"))
        self.assertTrue(self.dev.exists(
            "/data/local/tmp/odji/enabled/mod_duml-probe.so"))
        preload = self.dev.read("/data/local/tmp/odji/preload.list")
        self.assertTrue(preload.startswith("/vendor/libodji_loader.so"))
        # Missing build artifacts must not be listed in LD_PRELOAD.
        self.assertNotIn("mod_resource-redirect.so", preload)
        self.assertNotIn("mod_duml-probe.so", preload)
        self.assertNotIn("mod_sdr-status.so", preload)  # hook, not preload

        # Once installed, preload mods are included; hook-only mods still are not.
        vendor = self.dev.file("/vendor")
        vendor.mkdir(parents=True, exist_ok=True)
        for name in ("mod_resource-redirect.so", "mod_duml-probe.so",
                     "mod_sdr-status.so"):
            (vendor / name).write_bytes(b"x")
        rc, data, out, err = run(["apply", "--apply", "--json"], self.dev.env)
        self.assertEqual(rc, 0, err)
        preload = self.dev.read("/data/local/tmp/odji/preload.list")
        self.assertIn("/vendor/mod_resource-redirect.so", preload)
        self.assertIn("/vendor/mod_duml-probe.so", preload)
        self.assertNotIn("mod_sdr-status.so", preload)

    def test_g3_apply_odji_and_shell_base64_fallback(self):
        specs = [{"serial": "SAME", "state": "device", "product": "e3t_zv902",
                  "firmware": "38460", "transport_id": "27", "usb": "3-2"}]
        dev = FakeDevice(devices=(), specs=specs,
                         deny_push_prefix="/data/local/odji")
        self.addCleanup(dev.close)
        rc, data, out, err = run(
            ["apply", "--apply", "--json", "--allow-g3", "--transport", "27"],
            dev.env)
        self.assertEqual(rc, 0, out + err)
        self.assertEqual(data["data"]["model"], "g3")
        intent = dev.read("/data/local/odji/mods.enabled").split()
        self.assertIn("resource-redirect", intent)
        self.assertNotIn("analog-menu", intent)  # opt-in default=false
        self.assertTrue(dev.exists(
            "/data/local/odji/enabled/mod_resource-redirect.so"))
        preload = dev.read("/data/local/odji/preload.list")
        self.assertTrue(preload.startswith("/data/local/odji/libodji_loader.so"))
        # Not installed on this empty fake device: omitted from LD_PRELOAD.
        self.assertNotIn("mod_resource-redirect.so", preload)
        # Install it, re-apply: now it is preloaded and defaults not built are not.
        (dev.file("/data/local/odji") / "mod_resource-redirect.so").write_bytes(b"x")
        rc, data, out, err = run(
            ["apply", "--apply", "--json", "--allow-g3", "--transport", "27"],
            dev.env)
        self.assertEqual(rc, 0, out + err)
        preload = dev.read("/data/local/odji/preload.list")
        self.assertIn("/data/local/odji/mod_resource-redirect.so", preload)
        self.assertNotIn("mod_duml-probe.so", preload)
        # no files under the N3 paths
        self.assertFalse(dev.exists("/data/local/tmp/odji/mods.enabled"))
        self.assertNotIn("SAME", out)

    def test_g3_duss_probe_target_ui_no_dji_sys_list(self):
        specs = [{"serial": "SAME", "state": "device", "product": "e3t_zv902",
                  "firmware": "38460", "transport_id": "27", "usb": "3-2"}]
        dev = FakeDevice(devices=(), specs=specs)
        self.addCleanup(dev.close)
        dev.file("/data/local/odji").mkdir(parents=True, exist_ok=True)
        dev.file("/data/local/odji/mods.enabled").write_text("duss-probe\n")
        (dev.file("/data/local/odji") / "mod_duss-probe.so").write_bytes(b"x")
        rc, data, out, err = run(
            ["apply", "--apply", "--json", "--allow-g3", "--transport", "27"],
            dev.env)
        self.assertEqual(rc, 0, out + err)
        self.assertTrue(dev.exists(
            "/data/local/odji/enabled/mod_duss-probe.so"))
        self.assertFalse(dev.exists("/data/local/odji/preload.dji_sys.list"))
        preload = dev.read("/data/local/odji/preload.list")
        self.assertNotIn("mod_duss-probe.so", preload)
        index = dev.read("/data/local/odji/mods.index")
        line = next(x for x in index.splitlines()
                    if x.startswith("duss-probe\t"))
        self.assertIn("\tui\t", line)

    def test_disable_then_enable(self):
        self._apply()
        rc, data, out, err = run(["disable", "duml-probe", "--apply", "--json"],
                                 self.dev.env)
        self.assertEqual(rc, 0, err)
        self.assertNotIn("duml-probe",
                         self.dev.read("/data/local/tmp/odji/mods.enabled"))
        self.assertFalse(self.dev.exists(
            "/data/local/tmp/odji/enabled/mod_duml-probe.so"))

        rc, data, out, err = run(["enable", "duml-probe", "--apply", "--json"],
                                 self.dev.env)
        self.assertEqual(rc, 0, err)
        self.assertIn("duml-probe",
                      self.dev.read("/data/local/tmp/odji/mods.enabled"))
        self.assertTrue(self.dev.exists(
            "/data/local/tmp/odji/enabled/mod_duml-probe.so"))

    def test_kill_switch_blocks_apply(self):
        disabled = self.dev.file("/data/local/tmp/odji/DISABLED")
        disabled.parent.mkdir(parents=True, exist_ok=True)
        disabled.touch()
        rc, data, out, err = run(["apply", "--apply", "--json"], self.dev.env)
        self.assertEqual(rc, 5)                      # EXIT_PARTIAL
        self.assertIn("kill switch", data["error"]["message"])

    def test_install_dry_run_lists_command(self):
        rc, data, out, err = run(["install", "duml-probe", "--json"], self.dev.env)
        self.assertEqual(rc, 0, err)
        self.assertEqual(data["data"]["mode"], "dry-run")
        self.assertIn("install_mods.py", " ".join(data["data"]["command"]))
        self.assertIn("--only", data["data"]["command"])
        self.assertIn("/data/local/tmp/odji", data["data"]["command"])

    def test_install_g3_refuses_n3_only_mod(self):
        specs = [{"serial": "SAME", "state": "device", "product": "e3t_zv902",
                  "firmware": "38460", "transport_id": "27", "usb": "3-2"}]
        dev = FakeDevice(devices=(), specs=specs)
        self.addCleanup(dev.close)
        rc, data, out, err = run(
            ["install", "menu-inject", "--json", "--allow-g3", "--transport", "27"],
            dev.env)
        self.assertEqual(rc, 4)                       # EXIT_UNSUPPORTED
        self.assertIn("not supported on g3", data["error"]["message"])

    def test_install_g3_dry_run_uses_odji_paths(self):
        specs = [{"serial": "SAME", "state": "device", "product": "e3t_zv902",
                  "firmware": "38460", "transport_id": "27", "usb": "3-2"}]
        dev = FakeDevice(devices=(), specs=specs)
        self.addCleanup(dev.close)
        rc, data, out, err = run(
            ["install", "analog-menu", "--json", "--allow-g3", "--transport", "27"],
            dev.env)
        self.assertEqual(rc, 0, out + err)
        cmd = data["data"]["command"]
        self.assertIn("--dev-root", cmd)
        self.assertIn("/data/local/odji", cmd)
        self.assertIn("--dev-state", cmd)
        self.assertIn("--transport", cmd)
        self.assertIn("27", cmd)
        self.assertIn("/data/local/odji/mod_analog-menu.so", data["data"]["remote"][0])

    def test_uninstall_dry_run_documents_inverse(self):
        rc, data, out, err = run(["uninstall", "capture", "--json"], self.dev.env)
        self.assertEqual(rc, 0, err)
        files = data["data"]["files"]
        self.assertTrue(any("rm -f" in f for f in files))

    def test_json_schema_is_stable(self):
        rc, data, out, err = run(["list", "--json"], self.dev.env)
        self.assertEqual(rc, 0, err)
        self.assertTrue({"ok", "command", "device", "warnings", "data"} <= set(data))
        self.assertEqual(data["command"], "list")
        self.assertIsInstance(data["warnings"], list)
        mod = data["data"]["mods"][0]
        required = {"id", "name", "type", "risk", "devices", "deps", "so",
                    "path", "installable", "needs_ui_restart", "host_helper",
                    "log", "supported", "installed", "enabled"}
        self.assertTrue(required <= set(mod))

        rc, data, out, err = run(["doctor", "--json"], self.dev.env)
        self.assertIn("checks", data["data"])
        for c in data["data"]["checks"]:
            self.assertEqual({"name", "ok", "detail", "remedy"} - set(c), set())


class AgentTests(unittest.TestCase):
    def test_agent_shell_syntax(self):
        r = subprocess.run(["sh", "-n", str(AGENT)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_agent_has_persist_markers_and_commands(self):
        text = AGENT.read_text()
        self.assertIn("# >>> odji-mods persist BEGIN", text)
        self.assertIn("# <<< odji-mods persist END", text)
        self.assertIn("uninstall-persist", text)
        self.assertIn("DISABLED", text)

    def test_agent_reconcile_duss_probe_g3_target_ui_no_dji_sys_list(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            state, mods = root / "state", root / "mods"
            state.mkdir(); mods.mkdir()
            (state / "mods.enabled").write_text("duss-probe\n")
            (state / "mods.index").write_text(
                "# id\tso\tpreload\ttarget\ttype\n"
                "duss-probe\tmod_duss-probe.so\t0\tui\thook\n")
            (mods / "mod_duss-probe.so").write_bytes(b"x")
            env = dict(os.environ, ODJI_STATE_DIR=str(state),
                       ODJI_MODS_DIR=str(mods),
                       ODJI_LOADER=str(mods / "libodji_loader.so"))
            r = subprocess.run(["sh", str(AGENT), "reconcile"], env=env,
                               capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertTrue((state / "enabled" / "mod_duss-probe.so").exists())
            self.assertFalse((state / "preload.dji_sys.list").exists())
            self.assertNotIn("mod_duss-probe.so",
                             (state / "preload.list").read_text())

    def test_agent_reconcile_skips_missing_preload_entries(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            state, mods = root / "state", root / "mods"
            state.mkdir(); mods.mkdir()
            (state / "mods.enabled").write_text("resource-redirect\nclip-poll\n")
            (state / "mods.index").write_text(
                "# id\tso\tpreload\ttarget\ttype\n"
                "resource-redirect\tmod_resource-redirect.so\t1\tui\tpreload\n"
                "clip-poll\tmod_clip-poll.so\t1\tui\tpreload\n")
            (mods / "mod_resource-redirect.so").write_bytes(b"x")
            env = dict(os.environ, ODJI_STATE_DIR=str(state),
                       ODJI_MODS_DIR=str(mods),
                       ODJI_LOADER=str(mods / "libodji_loader.so"))
            r = subprocess.run(["sh", str(AGENT), "reconcile"], env=env,
                               capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            preload = (state / "preload.list").read_text()
            self.assertIn("/mods/mod_resource-redirect.so", preload)
            self.assertNotIn("mod_clip-poll.so", preload)
            self.assertTrue((state / "enabled" / "mod_resource-redirect.so").exists())
            self.assertFalse((state / "enabled" / "mod_clip-poll.so").exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
