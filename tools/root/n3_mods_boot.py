#!/usr/bin/env python3
"""Prepare/verify the N3 1300/1500 standalone-mod boot carrier.

Uses the stock /cache/upgrade_test saved-command trigger (upgrade_test
load_cmd) to load /vendor/odji_boot.rc through ctl.loadrc. Its oneshot service
starts /system/bin/dji_glasses (dji_services_exec -> u:r:dji_services:s0)
with /vendor/odji_boot_hook.so preloaded; the hook execs /vendor/odji_boot.sh
in dji_services, which re-arms the trigger, starts the PWM mute loop, waits
for the stock UI and relaunches it with /vendor/libodji_loader.so preloaded.
No /system, boot, env or stock library is modified; /vendor stays ro.

Commands:
  status  [--transport-id ID] [--backup-dir DIR]
  install [--hook PATH] [--backup-dir DIR] --yes
  arm     [--transport-id ID] --yes
  disarm  [--transport-id ID] --yes
  uninstall [--transport-id ID] --yes

Safety: --yes is required for every mutating command. install requires a
fresh verified safe-restore backup directory containing vendor_2. N3 is
identified by product:e3t_zv300 and build 38448 (1300) or 41539 (1500) on
slot 2; never pass the shared serial to adb -s.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[1]
ASSETS = ROOT / "assets"
VENDOR_FILES = {
    "odji_boot_hook.so": ASSETS / "odji_boot_hook.so",
    "odji_boot.rc": ASSETS / "odji_boot.rc",
    "odji_boot.sh": ASSETS / "odji_boot.sh",
}
DEVICE_PATHS = {
    name: f"/vendor/{name}" for name in VENDOR_FILES
}
STATE_DIR = "/data/local/odji"
BOOT_OFF = f"{STATE_DIR}/boot_off"
DISABLED = f"{STATE_DIR}/DISABLED"
CACHE_DIR = "/cache/upgrade_test"
TAG_PATH = f"{CACHE_DIR}/upgrade_info"
BLOCK_PATH = f"{CACHE_DIR}/UP_INFO_BLK_UP_TEST_SAVED_CMD"
TAG_KEY = "client_saved_cmd_size"
PROP = "odji.mods.boot"
PAYLOAD = (f"/system/bin/setprop ctl.loadrc /vendor/odji_boot.rc; "
           f"/system/bin/setprop {PROP} 1; : upgrade_test")
SUPPORTED_BUILDS = ("38448", "41539")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def tag_bytes(payload: str = PAYLOAD) -> bytes:
    return f"upgrade_tag:{TAG_KEY}\nvalue:0x{len(payload):x}\n".encode("ascii")


def validate_rc(text: str) -> None:
    required = (
        f"on property:{PROP}=1",
        "start odji_mods_boot",
        "service odji_mods_boot /system/bin/dji_glasses",
        "disabled",
        "oneshot",
        "setenv LD_PRELOAD /vendor/odji_boot_hook.so",
        "setenv ODJI_BOOT 1",
    )
    for item in required:
        if item not in text:
            raise SystemExit(f"odji_boot.rc missing: {item}")
    active = "\n".join(line.split("#", 1)[0] for line in text.splitlines())
    if "seclabel" in active:
        raise SystemExit("odji_boot.rc must not override the dji_services_exec transition")
    for bad in ("default.prop", "ro.boot.init_rc", "/system/bin/sh"):
        if bad in active:
            raise SystemExit(f"odji_boot.rc must not reference {bad}")


def validate_hook(path: Path) -> None:
    if not path.is_file():
        raise SystemExit(f"missing boot hook: {path} (run tools/root/build_odji_boot_hook.sh)")
    data = path.read_bytes()
    if len(data) < 64 or data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
        raise SystemExit("odji_boot_hook.so is not ELF64 little-endian")
    e_type = int.from_bytes(data[16:18], "little")
    e_machine = int.from_bytes(data[18:20], "little")
    if e_type != 3 or e_machine != 183:
        raise SystemExit("odji_boot_hook.so must be AArch64 ET_DYN")
    readelf = shutil.which("readelf")
    if readelf:
        dyn = subprocess.run([readelf, "-d", str(path)], capture_output=True,
                             text=True, check=True).stdout
        if "libc.so.6" in dyn or "GLIBC_" in dyn:
            raise SystemExit("odji_boot_hook.so is glibc-linked, not bionic")
        if "libc.so" not in dyn or "odji_boot_hook.so" not in dyn:
            raise SystemExit("odji_boot_hook.so needs SONAME odji_boot_hook.so and libc.so")
        if "TEXTREL" in dyn:
            raise SystemExit("odji_boot_hook.so has TEXTREL")


def verify_backup_dir(path: Path) -> None:
    man_path = path / "manifest.json"
    if not man_path.is_file():
        raise SystemExit(f"backup manifest missing: {man_path}")
    try:
        man = json.loads(man_path.read_text())
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot parse {man_path}: {exc}") from exc
    ent = man.get("partitions", {}).get("vendor_2")
    if not ent:
        raise SystemExit(f"{man_path} lacks vendor_2; take a fresh backup including vendor_2")
    img = path / "vendor_2.img"
    if not img.is_file():
        raise SystemExit(f"backup image missing: {img}")
    got = sha256_file(img)
    if got != ent.get("sha256"):
        raise SystemExit(f"vendor_2.img sha256 mismatch ({got[:12]} != {str(ent.get('sha256'))[:12]})")


def find_n3_transport() -> str:
    out = subprocess.run(["adb", "devices", "-l"], capture_output=True,
                         text=True, timeout=10).stdout
    for line in out.splitlines():
        if "product:e3t_zv300" in line and "N3SDADB" not in line and "\tdevice" in line:
            m = re.search(r"transport_id:(\d+)", line)
            if m:
                return m.group(1)
    raise SystemExit("N3 product:e3t_zv300 not found in adb devices -l")


def validate_identity(vals: dict[str, str]) -> None:
    """Fail closed unless vals identify an owned N3 1300/1500 slot-2 root ADB."""
    if (vals.get("dev") != "e3t_zv300"
            or vals.get("build") not in SUPPORTED_BUILDS
            or vals.get("slot") != "2"):
        raise SystemExit(
            "refusing: expected N3 e3t_zv300 build "
            f"{'/'.join(SUPPORTED_BUILDS)} slot 2, got {vals}")
    if "uid=0" not in vals.get("id", ""):
        raise SystemExit(f"refusing: root adb required, got {vals.get('id')}")


class Device:
    def __init__(self, transport_id: str | None = None):
        self.tid = transport_id or find_n3_transport()
        self.adb = ["adb", "-t", self.tid]

    def shell(self, cmd: str, timeout: int = 30) -> str:
        p = subprocess.run(self.adb + ["shell", cmd], capture_output=True,
                           text=True, timeout=timeout)
        if p.returncode != 0:
            raise SystemExit(f"adb shell failed ({p.returncode}): {p.stdout}{p.stderr}")
        return p.stdout + p.stderr

    def root_shell(self, cmd: str, timeout: int = 30) -> str:
        return self.shell(cmd, timeout=timeout)

    def identity(self) -> dict[str, str]:
        out = self.root_shell(
            "echo dev=$(getprop ro.product.device); "
            "echo build=$(getprop ro.build.version.incremental); "
            "echo fw=$(getprop ro.dji.build.version); "
            "echo ext=$(getprop dji.prop.external_version); "
            "echo slot=$(cat /proc/cmdline | tr ' ' '\\n' | sed -n 's/^androidboot.slot_suffix=//p'); "
            "echo ctx=$(cat /proc/self/attr/current); echo id=$(id)"
        )
        vals = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
        validate_identity(vals)
        return vals

    def _services_env(self):
        sys.path.insert(0, str(ROOT))
        import vendor_push as vp  # noqa: PLC0415
        import sys_perf_transport as spt  # noqa: PLC0415
        vp.adb_cmd = lambda serial=None: list(self.adb)
        return vp, spt

    def services(self, cmd: str, idle: float = 20.0) -> str:
        vp, spt = self._services_env()
        host, port, fwd = spt.start_sys_perf_shell(serial="ignored")
        try:
            rc, out = spt.run_shell_checked(host, port, cmd, idle=idle)
            if rc != 0:
                raise SystemExit(f"dji_services command failed rc={rc}: {out}")
            return out
        finally:
            try:
                spt.stop_remote_listener(host, port)
            except Exception:  # noqa: BLE001
                pass
            spt.cleanup_sys_perf_shell(fwd, serial="ignored")

    def push_vendor(self, local: Path, remote: str) -> None:
        vp, _ = self._services_env()
        vp.push(str(local), remote, serial=None, transport="sys_perf",
                stage_dir="/data/dji")


def print_status(dev: Device) -> int:
    ident = dev.identity()
    print(f"target={ident['dev']} build={ident['build']} fw={ident['fw']} slot={ident['slot']} ctx={ident.get('ctx')}")
    print(dev.root_shell(
        "echo ---vendor; "
        "for f in /vendor/odji_boot_hook.so /vendor/odji_boot.rc /vendor/odji_boot.sh; do "
        "  if [ -f \"$f\" ]; then sha256sum \"$f\"; else echo missing \"$f\"; fi; done; "
        "echo ---mount; mount | grep ' /vendor '; "
        "echo ---state; ls -la /data/local/odji/boot_off /data/local/odji/DISABLED 2>&1; "
        "echo ---bootlog; tail -20 /data/local/odji/boot.log 2>&1"
    ), end="")
    # /cache is only readable from dji_services on stock 1300.
    try:
        out = dev.services(
            "if [ -f /vendor/odji_boot.sh ]; then "
            "echo trigger=$(/system/bin/sh /vendor/odji_boot.sh trigger-status 2>&1); "
            "else echo trigger=script-missing; fi; "
            "echo ---cache; ls -la /cache/upgrade_test 2>&1; "
            "echo ---tag; cat /cache/upgrade_test/upgrade_info 2>&1; "
            "echo ---block; cat /cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD 2>&1",
            idle=15,
        )
        print(out, end="")
    except SystemExit as exc:
        print(f"WARN: cache status unavailable: {exc}")
    return 0


def cmd_install(args) -> int:
    if not args.yes:
        print("DRY RUN: install requires --yes (fresh backup with vendor_2, N3 1300/1500 slot 2 only)")
        return 1
    validate_rc(VENDOR_FILES["odji_boot.rc"].read_text())
    hook = Path(args.hook) if args.hook else VENDOR_FILES["odji_boot_hook.so"]
    validate_hook(hook)
    verify_backup_dir(Path(args.backup_dir))
    dev = Device(args.transport_id)
    ident = dev.identity()
    print(f"target {ident['dev']} build {ident['build']} slot {ident['slot']} transport {dev.tid}")
    for name, remote in DEVICE_PATHS.items():
        local = hook if name == "odji_boot_hook.so" else VENDOR_FILES[name]
        dev.push_vendor(local, remote)
    # If the state dir has no enabled/ filter, the loader treats every *.so
    # in /vendor as a mod (including Tinkerglass libraries). Create the filter
    # once, enabling only the existing mod_*.so files, and never overwrite an
    # existing marker set (the user's mod on/off intent).
    dev.root_shell("mkdir -p /data/local/odji")
    markers = dev.services(
        "if [ ! -d /data/local/odji/enabled ]; then "
        "mkdir -p /data/local/odji/enabled; "
        "for f in /vendor/mod_*.so; do [ -e \"$f\" ] || continue; "
        "touch \"/data/local/odji/enabled/$(basename \"$f\")\" ; done; fi; "
        "echo marker_dir=$(ls /data/local/odji/enabled 2>/dev/null | wc -l); "
        "ls /data/local/odji/enabled 2>/dev/null",
        idle=20,
    )
    print(markers.strip())
    out = dev.services("/system/bin/sh /vendor/odji_boot.sh arm", idle=20)
    print(out.strip())
    print("installed; next cold boot should run the standalone-mod boot carrier")
    return 0


def cmd_mutate(args, action: str) -> int:
    if not args.yes:
        print(f"DRY RUN: {action} requires --yes")
        return 1
    dev = Device(args.transport_id)
    ident = dev.identity()
    print(f"target {ident['dev']} build {ident['build']} slot {ident['slot']} transport {dev.tid}")
    if action == "arm":
        print(dev.services("/system/bin/sh /vendor/odji_boot.sh arm").strip())
    elif action == "disarm":
        print(dev.services("/system/bin/sh /vendor/odji_boot.sh disarm").strip())
    elif action == "uninstall":
        print(dev.services("/system/bin/sh /vendor/odji_boot.sh disarm").strip())
        rw = False
        try:
            dev.root_shell("mount -o remount,rw /vendor")
            rw = True
            out = dev.services(
                "rm -f /vendor/odji_boot.rc /vendor/odji_boot.sh /vendor/odji_boot_hook.so; "
                "echo remaining=$(ls /vendor/odji_boot* 2>/dev/null | wc -l)"
            )
            print(out.strip())
        finally:
            if rw:
                print(dev.root_shell("mount -o remount,ro /vendor; mount | grep ' /vendor '").strip())
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("status", "install", "arm", "disarm", "uninstall"):
        p = sub.add_parser(name)
        p.add_argument("--transport-id", default=None)
        p.add_argument("--yes", action="store_true")
        if name == "install":
            p.add_argument("--backup-dir", required=True)
            p.add_argument("--hook", default=None)
    args = ap.parse_args()
    if args.cmd == "status":
        return print_status(Device(args.transport_id))
    if args.cmd == "install":
        return cmd_install(args)
    return cmd_mutate(args, args.cmd)


if __name__ == "__main__":
    sys.exit(main())
