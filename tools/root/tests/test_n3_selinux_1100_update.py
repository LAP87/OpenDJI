"""Host-only tests for the corrected N3 01.00.1100 update/switch scripts.

The scripts are never run against a device here. A temporary mock root supplies
fake busybox/unrd/mmc_utils, mirror/by-name symlinks, staging files and a mock
mount/update-binary so every refusal, cleanup and post-step path can be checked
offline. n3_1100_update.sh was live-validated on slot 2/1300 -> slot 1/1100 on
2026-12-26 (see Phase 6 §12).
"""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

ROOT_DIR = Path(__file__).resolve().parents[1]
UPDATE_SCRIPT = ROOT_DIR / "n3_1100_update.sh"
SWITCH_SCRIPT = ROOT_DIR / "n3_1100_switch_slot1.sh"

OTA_SHA = "c40895cfe999b4a621c7891a46b322f4226d8eb83e546899131076480ef4640d"
OTA_SIZE = 223250405
IMAGE_SHA = "3b15dbcacde4aa655430254473813ea0a14b7ddcb16f0e776f823960952ccfd0"
IMAGE_SIZE = 8388608


def _write_exec(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    path.chmod(path.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)


class MockDevice:
    """Build a self-contained fake N3 tree and run the shell script against it."""

    def __init__(self, tmp: Path, slot: int = 2, extcsd: str | None = None):
        self.tmp = tmp
        self.root = tmp / "root"
        self.log = tmp / "calls.log"
        self.unrd_state = tmp / "unrd.json"
        self.extcsd = tmp / "extcsd.txt"
        self.fixtures = tmp / "fixtures.json"
        self.fakebin = tmp / "bin"
        self.fakebin.mkdir()
        self.log.write_text("")
        self.fixtures.write_text(json.dumps({
            "sizes": {
                "data/odji_1100_ota.zip": OTA_SIZE,
                "data/dji/odji_ota.img": IMAGE_SIZE,
                "data/dji/panic_orig.img": 16777216,
            },
            "sha": {
                "data/odji_1100_ota.zip": OTA_SHA,
                "data/dji/odji_ota.img": IMAGE_SHA,
            },
        }))

        root = self.root
        for rel in (
            "dev/block/by-name", "dev/block/mirror", "data/dji",
            "data/local/tmp", "proc", "sys/block/mmcblk0boot0",
            "sys/block/mmcblk0boot1", "system/xbin", "system/bin",
            "blackbox/system/sys_perf/0",
        ):
            (root / rel).mkdir(parents=True, exist_ok=True)
        for p in range(1, 25):
            (root / "dev/block" / f"mmcblk0p{p}").write_bytes(b"")
        by_name = root / "dev/block/by-name"
        mirror = root / "dev/block/mirror"
        parts = {
            "system": (13, 14), "vendor": (15, 16), "normal": (11, 12),
            "tos": (9, 10), "scp": (7, 8),
        }
        for name, (p1, p2) in parts.items():
            os.symlink(f"../mmcblk0p{p1}", by_name / name)
            os.symlink(f"../mmcblk0p{p2}", by_name / f"{name}_2")
            if slot == 2:
                os.symlink(f"../by-name/{name}", mirror / f"{name}_2")
                os.symlink(f"../by-name/{name}_2", mirror / name)
            else:
                os.symlink(f"../by-name/{name}_2", mirror / f"{name}_2")
                os.symlink(f"../by-name/{name}", mirror / name)
        os.symlink("../mmcblk0p3", by_name / "panic")
        os.symlink("../mmcblk0p2", by_name / "env")

        (root / "proc/cmdline").write_text(
            f"console=ttyMSM0 androidboot.slot_suffix={slot} androidboot.selinux=enforcing\n"
        )
        for b in ("0", "1"):
            (root / f"sys/block/mmcblk0boot{b}/force_ro").write_text("1\n")
        (root / "dev/block/by-name/panic").write_bytes(b"panic-original")
        (root / "data/dji/panic_orig.img").write_bytes(b"panic-original")
        (root / "data/odji_1100_ota.zip").write_bytes(b"ota-fixture")
        (root / "data/dji/odji_ota.img").write_bytes(b"image-fixture")

        if extcsd is None:
            extcsd = "0x50" if slot == 2 else "0x48"
        self.extcsd.write_text(extcsd)

        state = {
            "boot_partition1.slot": "1",
            "boot_partition2.slot": "2",
            "boot.mode": "none",
            "force_ota": "no",
            "crash_counter": "0",
            "wipe_counter": "0",
            "slot_1.status_active": "0",
            "slot_1.status_bootable": "1",
            "slot_1.status_successful": "1",
            "slot_2.status_active": "1",
            "slot_2.status_bootable": "1",
            "slot_2.status_successful": "1",
        }
        if slot == 1:
            state["slot_1.status_active"] = "1"
            state["slot_2.status_active"] = "0"
        self.unrd_state.write_text(json.dumps(state))

        self._write_tools()
        self._write_mount_tools()

    def _write_tools(self) -> None:
        calls = repr(str(self.log))
        fixtures = repr(str(self.fixtures))
        unrd_path = repr(str(self.unrd_state))
        extcsd_path = repr(str(self.extcsd))

        busybox = f"""#!/usr/bin/env python3
import hashlib, json, os, sys
CALLS = {calls}
FIXTURES = {fixtures}
def log(line):
    with open(CALLS, "a") as f:
        f.write(line + "\\n")
def load_fixtures():
    try:
        return json.load(open(FIXTURES))
    except Exception:
        return {{}}
def match(d, path):
    for k, v in d.items():
        if path.endswith(k):
            return v
    return None
if len(sys.argv) < 2:
    sys.exit(1)
applet = sys.argv[1]
args = sys.argv[2:]
if applet == "sync":
    log("busybox sync")
    sys.exit(0)
if applet == "dd":
    opts = {{}}
    for a in args:
        if "=" in a:
            k, v = a.split("=", 1)
            opts[k] = v
    opts.pop("2>&1", None)
    src = opts.get("if")
    dst = opts.get("of")
    bs = int(opts.get("bs", "1"))
    count = int(opts.get("count", "1"))
    log("busybox dd " + " ".join(args))
    data = open(src, "rb").read()
    if os.environ.get("FAKE_DD_CORRUPT_RESTORE") == "1" and "panic_orig.img" in src:
        data = b"corrupt"
    elif os.environ.get("FAKE_DD_FAIL_IMAGE") == "1" and "odji_ota.img" in src:
        sys.exit(1)
    data = data[:bs * count]
    with open(dst, "wb") as f:
        f.write(data)
    sys.exit(0)
if applet == "stat":
    path = args[-1]
    log("busybox stat " + " ".join(args))
    ov = match(load_fixtures().get("sizes", {{}}), path)
    if ov is None:
        try:
            ov = os.path.getsize(path)
        except OSError:
            sys.exit(1)
    print(ov)
    sys.exit(0)
if applet == "sha256sum":
    path = args[-1]
    log("busybox sha256sum " + path)
    if not os.path.exists(path):
        sys.exit(1)
    ov = match(load_fixtures().get("sha", {{}}), path)
    if ov is None:
        ov = hashlib.sha256(open(path, "rb").read()).hexdigest()
    print(ov + "  " + path)
    sys.exit(0)
if applet == "awk":
    log("busybox awk " + " ".join(args))
    key = None
    if "-v" in args:
        i = args.index("-v")
        key = args[i + 1].split("=", 1)[1]
    for line in sys.stdin.read().splitlines():
        fields = line.split()
        if not fields:
            continue
        if key is not None:
            if fields[0] == key:
                print(fields[1] if len(fields) > 1 else "")
                break
        else:
            print(fields[0])
    sys.exit(0)
if applet == "readlink":
    path = args[-1]
    log("busybox readlink -f " + path)
    print(os.path.realpath(path))
    sys.exit(0)
if applet == "reboot":
    log("busybox reboot " + " ".join(args))
    sys.exit(0)
log("busybox unknown " + " ".join(sys.argv[2:]))
sys.exit(1)
"""
        _write_exec(self.root / "system/xbin/busybox", busybox)

        unrd = f"""#!/usr/bin/env python3
import json, os, sys
CALLS = {calls}
STATE = {unrd_path}
def log(line):
    with open(CALLS, "a") as f:
        f.write(line + "\\n")
def load():
    return json.load(open(STATE))
def save(s):
    json.dump(s, open(STATE, "w"))
s = load()
args = sys.argv[1:]
if not args:
    for k, v in s.items():
        print(k + "\\t        " + str(v))
    sys.exit(0)
if args[0] == "-s" and len(args) >= 3:
    k, v = args[1], args[2]
    log("unrd -s " + k + " " + v)
    if os.environ.get("FAKE_UNRD_FAIL_KEY") == k:
        sys.exit(1)
    s[k] = v
    save(s)
    sys.exit(0)
if args[0] == "-d" and len(args) >= 2:
    log("unrd -d " + args[1])
    s.pop(args[1], None)
    save(s)
    sys.exit(0)
log("unrd unknown " + " ".join(args))
sys.exit(2)
"""
        _write_exec(self.root / "system/bin/unrd", unrd)

        mmc = f"""#!/usr/bin/env python3
import os, sys
CALLS = {calls}
EXT = {extcsd_path}
def log(line):
    with open(CALLS, "a") as f:
        f.write(line + "\\n")
args = sys.argv[1:]
log("mmc_utils " + " ".join(args))
if len(args) >= 2 and args[0] == "extcsd" and args[1] == "read":
    print("Boot configuration bytes [PARTITION_CONFIG: " + open(EXT).read().strip() + "]")
    sys.exit(0)
if len(args) >= 2 and args[0] == "bootpart" and args[1] == "enable":
    part = args[2]
    if os.environ.get("FAKE_MMC_FAIL") == "1":
        sys.exit(1)
    if os.environ.get("FAKE_MMC_FAIL_ON") == part:
        sys.exit(1)
    open(EXT, "w").write("0x48" if part == "1" else "0x50")
    sys.exit(0)
sys.exit(2)
"""
        _write_exec(self.root / "system/xbin/mmc_utils", mmc)

    def _write_mount_tools(self) -> None:
        calls = repr(str(self.log))
        mount = f"""#!/usr/bin/env python3
import os, stat, sys
CALLS = {calls}
def log(line):
    with open(CALLS, "a") as f:
        f.write(line + "\\n")
log("mount " + " ".join(sys.argv[1:]))
if os.environ.get("FAKE_MOUNT_FAIL") == "1":
    sys.exit(1)
mnt = sys.argv[-1]
os.makedirs(mnt, exist_ok=True)
ub = os.path.join(mnt, "update-binary")
with open(ub, "w") as f:
    f.write("#!/bin/sh\\n")
    f.write("echo update-binary \\"$@\\" >> " + {calls!r} + "\\n")
    f.write("exit ${{FAKE_UPDATER_RC:-0}}\\n")
os.chmod(ub, 0o755)
"""
        umount = f"""#!/usr/bin/env python3
import os, sys
CALLS = {calls}
def log(line):
    with open(CALLS, "a") as f:
        f.write(line + "\\n")
log("umount " + " ".join(sys.argv[1:]))
if os.environ.get("FAKE_UMOUNT_FAIL") == "1":
    sys.exit(1)
mnt = sys.argv[-1]
try:
    for name in os.listdir(mnt):
        os.unlink(os.path.join(mnt, name))
except FileNotFoundError:
    pass
sys.exit(0)
"""
        _write_exec(self.fakebin / "mount", mount)
        _write_exec(self.fakebin / "umount", umount)

    def env(self, **extra: str) -> dict:
        env = dict(os.environ)
        env.update({
            "ODJI_DEV_ROOT": str(self.root),
            "ODJI_BUSYBOX": str(self.root / "system/xbin/busybox"),
            "ODJI_UNRD": str(self.root / "system/bin/unrd"),
            "ODJI_MMC_UTILS": str(self.root / "system/xbin/mmc_utils"),
            "PATH": str(self.fakebin) + ":" + env.get("PATH", ""),
        })
        env.update(extra)
        return env

    def run(self, script: Path = UPDATE_SCRIPT, *args: str, **extra: str):
        cmd = ["/bin/sh", str(script), *args]
        result = subprocess.run(cmd, env=self.env(**extra),
                                capture_output=True, text=True)
        return result

    def calls(self) -> list[str]:
        return [line for line in self.log.read_text().splitlines() if line]

    def state(self) -> dict:
        return json.loads(self.unrd_state.read_text())

    def set_state(self, **changes: str) -> None:
        s = self.state()
        for key, value in changes.items():
            key = key.replace("__", ".")
            if value is None:
                s.pop(key, None)
            else:
                s[key] = value
        self.unrd_state.write_text(json.dumps(s))

    def ext(self) -> str:
        return self.extcsd.read_text().strip()

    def force_ro(self) -> tuple[str, str]:
        return (
            (self.root / "sys/block/mmcblk0boot0/force_ro").read_text().strip(),
            (self.root / "sys/block/mmcblk0boot1/force_ro").read_text().strip(),
        )

    def done_text(self) -> str:
        return (self.root / "data/local/tmp/odji_manual_update1100_done").read_text().strip()

    def script_log(self) -> str:
        return (self.root / "data/local/tmp/odji_manual_update1100.log").read_text()


class UpdateScriptTests(unittest.TestCase):
    def setUp(self):
        self.tmpdir = tempfile.TemporaryDirectory(prefix="odji-1100-test-")
        self.addCleanup(self.tmpdir.cleanup)
        self.tmp = Path(self.tmpdir.name)

    def test_requires_yes_and_makes_no_writes(self):
        dev = MockDevice(self.tmp, slot=2)
        before = self.dev_panic(dev), dev.state(), dev.force_ro()
        result = dev.run()
        self.assertEqual(result.returncode, 2)
        self.assertIn("refusing", result.stderr)
        self.assertEqual((self.dev_panic(dev), dev.state(), dev.force_ro()), before)
        self.assertFalse((dev.root / "data/local/tmp/odji_manual_update1100_done").exists())

    @staticmethod
    def dev_panic(dev: MockDevice) -> bytes:
        return (dev.root / "dev/block/by-name/panic").read_bytes()

    def test_slot2_to_slot1_success_and_cleanup(self):
        dev = MockDevice(self.tmp, slot=2)
        result = dev.run(UPDATE_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 0, dev.script_log())
        self.assertEqual(dev.done_text(), "0")
        state = dev.state()
        self.assertEqual(state["slot_1.status_active"], "1")
        self.assertEqual(state["slot_1.status_bootable"], "1")
        self.assertEqual(state["slot_1.status_successful"], "0")
        self.assertEqual(state["slot_2.status_active"], "0")
        self.assertEqual(state["slot_2.status_bootable"], "1")
        self.assertEqual(state["slot_2.status_successful"], "1")
        self.assertEqual(state["boot.mode"], "none")
        self.assertEqual(state["force_ota"], "no")
        self.assertEqual(state["crash_counter"], "0")
        self.assertEqual(state["wipe_counter"], "0")
        self.assertEqual(dev.ext(), "0x48")
        self.assertEqual(dev.force_ro(), ("1", "1"))
        self.assertEqual(self.dev_panic(dev), b"panic-original")
        self.assertFalse((dev.root / "dev/odji_mnt").exists())
        calls = dev.calls()
        self.assertTrue(any("mirror alias" not in c and "busybox readlink -f" in c for c in calls))
        # target pre-mark happens before mounting/running update-binary
        pre = [i for i, c in enumerate(calls)
               if c == "unrd -s slot_1.status_bootable 0"]
        self.assertTrue(pre)
        upd = next(i for i, c in enumerate(calls) if c.startswith("update-binary "))
        self.assertLess(pre[0], upd)
        self.assertIn("update-binary 3 3 " + str(dev.root / "data/odji_1100_ota.zip"), calls)
        self.assertIn("mmc_utils bootpart enable 1 1 " + str(dev.root / "dev/block/mmcblk0"), calls)

    def test_slot1_to_slot2_success(self):
        dev = MockDevice(self.tmp, slot=1)
        result = dev.run(UPDATE_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 0, dev.script_log())
        state = dev.state()
        self.assertEqual(state["slot_2.status_active"], "1")
        self.assertEqual(state["slot_2.status_bootable"], "1")
        self.assertEqual(state["slot_2.status_successful"], "0")
        self.assertEqual(state["slot_1.status_active"], "0")
        self.assertEqual(state["slot_1.status_bootable"], "1")
        self.assertEqual(state["slot_1.status_successful"], "1")
        self.assertEqual(dev.ext(), "0x50")
        self.assertIn("mmc_utils bootpart enable 2 1 " + str(dev.root / "dev/block/mmcblk0"),
                      dev.calls())

    def test_unknown_slot_refused_before_writes(self):
        dev = MockDevice(self.tmp, slot=2)
        (dev.root / "proc/cmdline").write_text("console=ttyMSM0\n")
        result = dev.run(UPDATE_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 12, dev.script_log())
        self.assertEqual(dev.done_text(), "12")
        self.assertEqual(dev.state()["slot_1.status_bootable"], "1")
        self.assertNotIn("unrd -s", "\n".join(dev.calls()))
        self.assertEqual(dev.force_ro(), ("1", "1"))
        self.assertIn("unknown androidboot.slot_suffix", dev.script_log())

    def test_mismatched_mirror_alias_refused(self):
        dev = MockDevice(self.tmp, slot=2)
        link = dev.root / "dev/block/mirror/normal_2"
        link.unlink()
        os.symlink("../mmcblk0p14", link)  # wrong slot (active) instead of p11
        result = dev.run(UPDATE_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 12, dev.script_log())
        self.assertIn("mirror alias mismatch for normal", dev.script_log())
        self.assertNotIn("unrd -s", "\n".join(dev.calls()))
        self.assertEqual(self.dev_panic(dev), b"panic-original")

    def test_ota_and_image_hash_or_size_mismatch_refused(self):
        for key, value, expected in (
            ("sha", "0" * 64, "OTA ZIP sha256 mismatch"),
            ("sha", "1" * 64, "update-binary image sha256 mismatch"),
        ):
            with self.subTest(key=key, value=value):
                tmp = Path(tempfile.mkdtemp(prefix="odji-1100-badhash-", dir=self.tmp))
                dev = MockDevice(tmp, slot=2)
                fx = json.loads(dev.fixtures.read_text())
                if expected.startswith("OTA"):
                    fx["sha"]["data/odji_1100_ota.zip"] = value
                else:
                    fx["sha"]["data/dji/odji_ota.img"] = value
                dev.fixtures.write_text(json.dumps(fx))
                result = dev.run(UPDATE_SCRIPT, "--yes")
                self.assertEqual(result.returncode, 10, dev.script_log())
                self.assertIn(expected, dev.script_log())
                self.assertNotIn("unrd -s", "\n".join(dev.calls()))
                self.assertEqual(dev.force_ro(), ("1", "1"))

    def test_bad_panic_size_or_stale_backup_refused(self):
        dev = MockDevice(self.tmp, slot=2)
        fx = json.loads(dev.fixtures.read_text())
        fx["sizes"]["data/dji/panic_orig.img"] = 123
        dev.fixtures.write_text(json.dumps(fx))
        result = dev.run(UPDATE_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 10, dev.script_log())
        self.assertIn("bad panic backup size", dev.script_log())
        self.assertNotIn("unrd -s", "\n".join(dev.calls()))

        dev2 = MockDevice(Path(tempfile.mkdtemp(prefix="odji-1100-stale-", dir=self.tmp)), slot=2)
        (dev2.root / "data/dji/panic_orig.img").write_bytes(b"stale")
        result = dev2.run(UPDATE_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 10, dev2.script_log())
        self.assertIn("panic backup SHA does not match current panic", dev2.script_log())

    def test_bind_mode_or_extcsd_preflight_refused(self):
        cases = (
            ("bind", {"boot_partition2__slot": "1"}, 16, "boot_partition bind"),
            ("mode", {"boot__mode": "recovery"}, 16, "preflight env mismatch: boot.mode"),
            ("fallback", {"slot_2__status_successful": "0"}, 16, "slot_2.status_successful"),
            ("ext", {"__noop": "1"}, 13, "EXT_CSD PARTITION_CONFIG"),
        )
        for name, changes, expected_rc, expected_log in cases:
            with self.subTest(name=name):
                tmp = Path(tempfile.mkdtemp(prefix=f"odji-1100-{name}-", dir=self.tmp))
                dev = MockDevice(tmp, slot=2)
                if name == "ext":
                    dev.extcsd.write_text("0x48")
                else:
                    dev.set_state(**changes)
                result = dev.run(UPDATE_SCRIPT, "--yes")
                self.assertEqual(result.returncode, expected_rc, dev.script_log())
                self.assertIn(expected_log, dev.script_log())
                self.assertNotIn("unrd -s", "\n".join(dev.calls()))
                self.assertEqual(self.dev_panic(dev), b"panic-original")

    def test_mount_failure_restores_panic_and_leaves_force_ro(self):
        dev = MockDevice(self.tmp, slot=2)
        result = dev.run(UPDATE_SCRIPT, "--yes", FAKE_MOUNT_FAIL="1")
        self.assertEqual(result.returncode, 11, dev.script_log())
        self.assertIn("mount failed", dev.script_log())
        self.assertEqual(self.dev_panic(dev), b"panic-original")
        self.assertEqual(dev.force_ro(), ("1", "1"))
        state = dev.state()
        self.assertEqual(state["slot_2.status_active"], "1")
        self.assertEqual(state["slot_1.status_active"], "0")
        self.assertEqual(state["slot_1.status_bootable"], "0")
        self.assertEqual(state["slot_1.status_successful"], "0")
        self.assertFalse(any(c.startswith("update-binary ") for c in dev.calls()))
        self.assertFalse((dev.root / "dev/odji_mnt").exists())

    def test_updater_failure_restores_panic_and_force_ro(self):
        dev = MockDevice(self.tmp, slot=2)
        result = dev.run(UPDATE_SCRIPT, "--yes", FAKE_UPDATER_RC="7")
        self.assertEqual(result.returncode, 7, dev.script_log())
        self.assertIn("UPDATE_BINARY_RC=7", dev.script_log())
        self.assertEqual(self.dev_panic(dev), b"panic-original")
        self.assertEqual(dev.force_ro(), ("1", "1"))
        state = dev.state()
        self.assertEqual(state["slot_2.status_active"], "1")
        self.assertEqual(state["slot_1.status_active"], "0")
        self.assertEqual(state["slot_1.status_bootable"], "0")
        self.assertEqual(state["slot_1.status_successful"], "0")
        self.assertEqual(dev.ext(), "0x50")
        self.assertFalse(any(c.startswith("mmc_utils bootpart") for c in dev.calls()))
        self.assertEqual(dev.done_text(), "7")

    def test_panic_restore_mismatch_aborts_before_activation(self):
        dev = MockDevice(self.tmp, slot=2)
        result = dev.run(UPDATE_SCRIPT, "--yes", FAKE_DD_CORRUPT_RESTORE="1")
        self.assertEqual(result.returncode, 14, dev.script_log())
        self.assertIn("PANIC_SHA_MISMATCH", dev.script_log())
        self.assertEqual(dev.force_ro(), ("1", "1"))
        state = dev.state()
        self.assertEqual(state["slot_2.status_active"], "1")
        self.assertEqual(state["slot_1.status_active"], "0")
        self.assertEqual(state["slot_1.status_bootable"], "0")
        self.assertEqual(state["slot_1.status_successful"], "0")
        self.assertFalse(any(c.startswith("mmc_utils bootpart") for c in dev.calls()))

    def test_mmc_utils_failure_is_not_success(self):
        dev = MockDevice(self.tmp, slot=2)
        result = dev.run(UPDATE_SCRIPT, "--yes", FAKE_MMC_FAIL="1")
        self.assertEqual(result.returncode, 19, dev.script_log())
        self.assertEqual(dev.done_text(), "19")
        self.assertEqual(self.dev_panic(dev), b"panic-original")
        self.assertEqual(dev.force_ro(), ("1", "1"))
        self.assertEqual(dev.ext(), "0x50")
        state = dev.state()
        self.assertEqual(state["slot_2.status_active"], "1")
        self.assertEqual(state["slot_1.status_active"], "0")
        self.assertEqual(state["slot_1.status_bootable"], "0")
        self.assertIn("env/bootpart rollback to slot 2", dev.script_log())
        self.assertIn("mmc_utils bootpart enable failed", dev.script_log())

    def test_extcsd_readback_mismatch_not_success(self):
        dev = MockDevice(self.tmp, slot=2)
        # mmc_utils returns 0 but leaves 0x50 (no switch): patch ext after enable
        mmc = dev.root / "system/xbin/mmc_utils"
        text = mmc.read_text().replace(
            'open(EXT, "w").write("0x48" if part == "1" else "0x50")',
            'open(EXT, "w").write("0x50")'
        )
        mmc.write_text(text)
        result = dev.run(UPDATE_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 13, dev.script_log())
        self.assertIn("EXT_CSD PARTITION_CONFIG expected 0x48", dev.script_log())
        self.assertEqual(dev.done_text(), "13")
        state = dev.state()
        self.assertEqual(state["slot_2.status_active"], "1")
        self.assertEqual(state["slot_1.status_active"], "0")
        self.assertIn("env/bootpart rollback to slot 2", dev.script_log())


class SwitchScriptTests(unittest.TestCase):
    def setUp(self):
        self.tmpdir = tempfile.TemporaryDirectory(prefix="odji-1100-switch-")
        self.addCleanup(self.tmpdir.cleanup)
        self.tmp = Path(self.tmpdir.name)

    def test_requires_yes(self):
        dev = MockDevice(self.tmp, slot=2)
        result = dev.run(SWITCH_SCRIPT)
        self.assertEqual(result.returncode, 2)
        self.assertFalse((dev.root / "data/dji/odji_switch_slot1.log").exists())

    def test_switch_slot2_to_slot1_success(self):
        dev = MockDevice(self.tmp, slot=2)
        result = dev.run(SWITCH_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 0,
                         (dev.root / "data/dji/odji_switch_slot1.log").read_text())
        state = dev.state()
        self.assertEqual(state["slot_1.status_active"], "1")
        self.assertEqual(state["slot_1.status_bootable"], "1")
        self.assertEqual(state["slot_1.status_successful"], "1")
        self.assertEqual(state["slot_2.status_active"], "0")
        self.assertEqual(state["slot_2.status_bootable"], "1")
        self.assertEqual(state["slot_2.status_successful"], "1")
        self.assertEqual(state["boot.mode"], "none")
        self.assertEqual(state["force_ota"], "no")
        self.assertEqual(state["crash_counter"], "0")
        self.assertEqual(state["wipe_counter"], "0")
        self.assertNotIn("slot_switched", state)
        self.assertEqual(dev.ext(), "0x48")
        self.assertIn("busybox sync", dev.calls())
        self.assertIn("busybox reboot -f", dev.calls())

    def test_refuses_when_slot1_not_good_or_bind_or_extcsd_wrong(self):
        cases = (
            ("slot1_success", {"slot_1__status_successful": "0"}, 21),
            ("bind", {"boot_partition1__slot": "2"}, 21),
            ("ext", {"__noop": "1"}, 22),
            ("bootmode", {"boot__mode": "recovery"}, 21),
        )
        for name, changes, expected in cases:
            with self.subTest(name=name):
                tmp = Path(tempfile.mkdtemp(prefix=f"odji-switch-{name}-", dir=self.tmp))
                dev = MockDevice(tmp, slot=2)
                if name == "ext":
                    dev.extcsd.write_text("0x48")
                else:
                    dev.set_state(**changes)
                result = dev.run(SWITCH_SCRIPT, "--yes")
                self.assertEqual(result.returncode, expected)
                self.assertNotIn("busybox reboot", "\n".join(dev.calls()))
                self.assertNotIn("unrd -s", "\n".join(dev.calls()))

    def test_refuses_from_slot1(self):
        dev = MockDevice(self.tmp, slot=1)
        result = dev.run(SWITCH_SCRIPT, "--yes")
        self.assertEqual(result.returncode, 20)
        self.assertNotIn("busybox reboot", "\n".join(dev.calls()))

    def test_failure_rolls_back_env_and_does_not_reboot(self):
        dev = MockDevice(self.tmp, slot=2)
        result = dev.run(SWITCH_SCRIPT, "--yes", FAKE_MMC_FAIL_ON="1")
        self.assertEqual(result.returncode, 24)
        state = dev.state()
        self.assertEqual(state["slot_2.status_active"], "1")
        self.assertEqual(state["slot_1.status_active"], "0")
        self.assertEqual(dev.ext(), "0x50")
        self.assertNotIn("busybox reboot", "\n".join(dev.calls()))
        log = (dev.root / "data/dji/odji_switch_slot1.log").read_text()
        self.assertIn("switch failed; attempting env rollback", log)


class StaticChecks(unittest.TestCase):
    def test_shell_syntax_and_expected_constants(self):
        for script in (UPDATE_SCRIPT, SWITCH_SCRIPT):
            with self.subTest(script=script.name):
                self.assertTrue(script.is_file())
                self.assertTrue(os.access(script, os.X_OK))
                if shutil.which("sh"):
                    r = subprocess.run(["sh", "-n", str(script)],
                                       capture_output=True, text=True)
                    self.assertEqual(r.returncode, 0, r.stderr)
        update = UPDATE_SCRIPT.read_text()
        self.assertIn(f"OTA_SHA256={OTA_SHA}", update)
        self.assertIn(f"OTA_SIZE={OTA_SIZE}", update)
        self.assertIn(f"IMAGE_SHA256={IMAGE_SHA}", update)
        self.assertIn(f"IMAGE_SIZE={IMAGE_SIZE}", update)
        self.assertIn("PANIC_SIZE=16777216", update)
        self.assertIn("mirror alias mismatch", update)
        self.assertIn("PANIC_SHA_MISMATCH", update)
        self.assertIn("FORCE_RO_RESTORE_FAILED", update)
        self.assertIn("status_successful", update)
        self.assertNotIn("192.168.", update)


if __name__ == "__main__":
    unittest.main()
