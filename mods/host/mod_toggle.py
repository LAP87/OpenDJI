#!/usr/bin/env python3
"""mod_toggle.py — manage the loader's device-side enabled/ markers.

The loader is fail-closed: it loads only mods that have <state>/enabled/<so>,
and no mod at all when that directory is absent or unreadable. This tool lists
the mods in a mods directory, enables/disables one, or switches all on/off. It
never touches /system.

Examples:
  python3 mods/host/mod_toggle.py --list
  python3 mods/host/mod_toggle.py --disable mod_buzzer_mute.so
  python3 mods/host/mod_toggle.py --enable mod_buzzer_mute.so
  python3 mods/host/mod_toggle.py --all-on
  python3 mods/host/mod_toggle.py --all-off
  python3 mods/host/mod_toggle.py --self-test

MIT, original code.
"""
from __future__ import annotations

import argparse
import subprocess
import sys

DEV_STATE = "/data/local/tmp/odji"
DEFAULT_MODS = "/data/local/tmp/odji/mods"


def adb(*args: str, serial=None, timeout=30):
    cmd = ["adb"] + (["-s", serial] if serial else []) + list(args)
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    return r.returncode, (r.stdout + r.stderr)


def shell(cmd: str, serial=None, timeout=30):
    rc, out = adb("shell", cmd, serial=serial, timeout=timeout)
    return out.strip()


def enabled_dir(state=DEV_STATE) -> str:
    return f"{state}/enabled"


def list_so(mods_dir=DEFAULT_MODS, serial=None):
    out = shell(f"ls {mods_dir}/*.so 2>/dev/null", serial=serial)
    return [line.rsplit("/", 1)[-1] for line in out.splitlines() if line.strip()]


def marker_state(state, mods_dir, serial=None):
    """Return (has_enabled_dir, {so: bool})."""
    has_dir = shell(f"test -d {enabled_dir(state)} && echo yes || echo no",
                    serial=serial) == "yes"
    mods = list_so(mods_dir, serial=serial)
    if not has_dir:
        # Fail-closed loader (marker.h): no enabled/ dir => no mod loads.
        return False, {m: False for m in mods}
    state_map = {}
    for m in mods:
        on = shell(f"test -e {enabled_dir(state)}/{m} && echo yes || echo no",
                   serial=serial) == "yes"
        state_map[m] = on
    return True, state_map


def set_one(state, mods_dir, name, on, serial=None):
    """Enable/disable one mod, keeping the others as they are.

    Fail-closed semantics: without enabled/ every mod is already off, so
    enabling creates the dir + this marker only, and disabling just removes
    the marker (a no-op when the dir does not exist). mods_dir is unused now
    that no implicit "all enabled" state needs materializing; kept for API
    compatibility.
    """
    if on:
        shell(f"mkdir -p {enabled_dir(state)}; touch {enabled_dir(state)}/{name}",
              serial=serial)
    else:
        shell(f"rm -f {enabled_dir(state)}/{name}", serial=serial)


def all_on(state, mods_dir=DEFAULT_MODS, serial=None):
    """Enable every mod found in mods_dir by materializing all markers.

    Removing the dir would DISABLE everything under the fail-closed loader,
    so all-on must touch one marker per mod instead.
    """
    shell(f"mkdir -p {enabled_dir(state)}", serial=serial)
    for m in list_so(mods_dir, serial=serial):
        shell(f"touch {enabled_dir(state)}/{m}", serial=serial)


def all_off(state, serial=None):
    shell(f"rm -rf {enabled_dir(state)}; mkdir -p {enabled_dir(state)}",
          serial=serial)


def _self_test():
    calls = []

    def fake_shell(cmd, serial=None, timeout=30):
        calls.append(cmd)
        if cmd.startswith("ls "):
            return "/tmp/mods/a.so\n/tmp/mods/b.so"
        if "test -d" in cmd:
            return "no"          # first: no enabled dir
        if "test -e" in cmd:
            return "no"
        return ""

    global shell
    real = shell
    shell = fake_shell
    try:
        assert list_so() == ["a.so", "b.so"], list_so()
        has, m = marker_state("/tmp/st", "/tmp/mods")
        assert has is False and m == {"a.so": False, "b.so": False}, (has, m)
        calls.clear()
        set_one("/tmp/st", "/tmp/mods", "a.so", False)
        assert any("rm -f /tmp/st/enabled/a.so" in c for c in calls), calls
        assert not any("touch" in c for c in calls), calls
        calls.clear()
        set_one("/tmp/st", "/tmp/mods", "b.so", True)
        assert any("mkdir -p /tmp/st/enabled" in c for c in calls), calls
        assert any("touch /tmp/st/enabled/b.so" in c for c in calls), calls
        assert not any("a.so" in c for c in calls), calls
        calls.clear()
        all_on("/tmp/st", "/tmp/mods")
        assert any("mkdir -p /tmp/st/enabled" in c for c in calls), calls
        assert any("touch /tmp/st/enabled/a.so" in c for c in calls), calls
        assert any("touch /tmp/st/enabled/b.so" in c for c in calls), calls
        assert not any("rm -rf" in c for c in calls), calls
        calls.clear()
        all_off("/tmp/st")
        assert any("rm -rf /tmp/st/enabled" in c for c in calls), calls
        assert any("mkdir -p /tmp/st/enabled" in c for c in calls), calls
    finally:
        shell = real
    print("mod_toggle self-test: OK (list/state/set/all, fail-closed)")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--serial", default=None)
    ap.add_argument("--state", default=DEV_STATE)
    ap.add_argument("--mods-dir", default=DEFAULT_MODS)
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--enable", metavar="SO")
    ap.add_argument("--disable", metavar="SO")
    ap.add_argument("--all-on", action="store_true")
    ap.add_argument("--all-off", action="store_true")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()

    if a.self_test:
        return _self_test()

    if a.all_on:
        all_on(a.state, a.mods_dir, a.serial)
        print("all mods enabled (markers materialized)")
        return 0
    if a.all_off:
        all_off(a.state, a.serial)
        print("all mods disabled (empty enabled/)")
        return 0
    if a.enable:
        set_one(a.state, a.mods_dir, a.enable, True, a.serial)
        print(f"enabled {a.enable}")
        return 0
    if a.disable:
        set_one(a.state, a.mods_dir, a.disable, False, a.serial)
        print(f"disabled {a.disable}")
        return 0

    has, m = marker_state(a.state, a.mods_dir, a.serial)
    if not has:
        print(f"{a.mods_dir}: enabled/ absent -> no mods load (fail-closed)")
    for name, on in sorted(m.items()):
        print(f"{'on ' if on else 'off'} {name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
