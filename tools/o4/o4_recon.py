#!/usr/bin/env python3
"""o4_recon.py — read-only root-ADB recon capture for O4 Air Unit / Pro.

Runs only read commands over adb after a session root ADB is available. Writes
a host-side capture directory with selected properties, kernel/USB/SELinux
snapshots, partition sizes, modem firmware hashes, and copies of the small
config files that matter for a first O4/O4 Pro test:

  /system/etc/dji.json
  /data/upgrade/device_info.json

No device writes, no partition reads in this tool. For a double-verified
partition backup use tools/safe-restore/safe_restore.py with the explicit O4
partition list in findings/o4/o4-drone-test-plan.md.

Usage:
  python3 tools/o4/o4_recon.py --out ~/o4-recon/air-unit
  python3 tools/o4/o4_recon.py --serial <adb-serial> --out ...
"""
from __future__ import annotations

import argparse
import hashlib
import json
import subprocess
import sys
import time
from pathlib import Path

import o4_common as c

TEXT_COMMANDS: dict[str, str] = {
    "id": "id",
    "props_all": "getprop",
    "uname": "uname -a",
    "version": "cat /proc/version",
    "cmdline": "cat /proc/cmdline",
    "partitions": "cat /proc/partitions",
    "by_name": "ls -l /dev/block/by-name",
    "partition_sizes": (
        "for n in /dev/block/by-name/*; do "
        "printf '%s ' \"$n\"; blockdev --getsize64 \"$n\" 2>/dev/null; done"
    ),
    "mounts": "cat /proc/mounts",
    "selinux": "getenforce 2>&1; cat /sys/fs/selinux/enforce 2>&1; "
               "cat /sys/module/module/parameters/sig_enforce 2>&1",
    "modem_files": "ls -lR /vendor/modem_firmware/sparrow2 2>&1",
    "modem_sha256": "sha256sum /vendor/modem_firmware/sparrow2/*/* "
                    "/vendor/modem_firmware/sparrow2/* 2>/dev/null",
    "config_paths": "ls -l /system/etc/dji.json "
                    "/data/upgrade/device_info.json /data/dji 2>&1",
    "blackbox_listing": "ls -l /blackbox/system 2>&1 | head -80",
}

PULL_FILES: list[str] = [
    "/system/etc/dji.json",
    "/data/upgrade/device_info.json",
]

PROP_KEYS: list[str] = [
    "ro.product.device",
    "ro.product.model",
    "ro.product.name",
    "ro.build.version.incremental",
    "ro.build.fingerprint",
    "ro.dji.build.version",
    "ro.boot.slot_suffix",
    "ro.boot.veritymode",
    "ro.debuggable",
    "ro.secure",
    "persist.sys.usb.config",
    "sys.usb.config",
    "sys.usb.state",
    "init.svc.adbd",
    "init.svc.dji_sdrs_agent",
]


def _adb(adb: list[str]) -> list[str]:
    return adb


def _run(adb: list[str], args: list[str], *, text: bool = True,
         timeout: int = 120) -> subprocess.CompletedProcess:
    return subprocess.run(
        _adb(adb) + args,
        capture_output=True,
        text=text,
        timeout=timeout,
        env=c.adb_env(),
    )


def _shell(adb: list[str], command: str, timeout: int = 120) -> str:
    r = _run(adb, ["shell", command], text=True, timeout=timeout)
    return (r.stdout or "") + (r.stderr or "")


def _pull(adb: list[str], remote: str, dest: Path) -> dict:
    r = _run(adb, ["exec-out", f"cat {remote}"], text=False, timeout=180)
    if r.returncode != 0 or not r.stdout:
        return {
            "path": remote,
            "ok": False,
            "rc": r.returncode,
            "error": (r.stderr or b"").decode("utf-8", "replace")[:200],
        }
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(r.stdout)
    return {
        "path": remote,
        "ok": True,
        "bytes": len(r.stdout),
        "sha256": hashlib.sha256(r.stdout).hexdigest(),
        "local": str(dest),
    }


def _parse_props(text: str) -> dict[str, str]:
    out: dict[str, str] = {}
    for line in text.splitlines():
        if line.startswith("[") and "]: [" in line and line.endswith("]"):
            key, val = line[1:-1].split("]: [", 1)
            out[key] = val
    return out


def _sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--serial", default=None, help="adb -s serial")
    ap.add_argument("--force", action="store_true",
                    help="allow a product device not starting e3t_za530")
    args = ap.parse_args()

    adb = ["adb"] + (["-s", args.serial] if args.serial else [])

    who = _shell(adb, "id", timeout=15).strip()
    if "uid=0" not in who:
        print(f"refusing: root adb required (got {who!r}); enable session ADB "
              "with tools/o4/o4_adb_enable.py first", file=sys.stderr)
        return 2

    props_text = _shell(adb, "getprop", timeout=30)
    props = _parse_props(props_text)
    device = props.get("ro.product.device", "")
    if not device.startswith("e3t_za530") and not args.force:
        print(f"refusing: ro.product.device={device!r} is not e3t_za530* "
              "(pass --force to capture anyway)", file=sys.stderr)
        return 2

    out: Path = args.out
    out.mkdir(parents=True, exist_ok=True)
    files_dir = out / "files"
    manifest: dict = {
        "created_by": "tools/o4/o4_recon.py",
        "created": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "device": {k: props.get(k, "") for k in PROP_KEYS},
        "text": {},
        "pulled": [],
    }

    for name, cmd in TEXT_COMMANDS.items():
        text = _shell(adb, cmd, timeout=180)
        dest = out / f"{name}.txt"
        dest.write_text(text, encoding="utf-8", errors="replace")
        manifest["text"][name] = {
            "bytes": len(text.encode()),
            "sha256": _sha256(dest),
            "local": str(dest),
        }
        print(f"[recon] {name}: {len(text.splitlines())} lines")

    for remote in PULL_FILES:
        dest = files_dir / Path(remote).name
        info = _pull(adb, remote, dest)
        manifest["pulled"].append(info)
        print(f"[recon] {remote}: "
              + (f"{info['bytes']} B sha256={info['sha256'][:16]}"
                 if info["ok"] else f"FAILED {info}"))

    (out / "manifest.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )
    print(f"[recon] wrote {out / 'manifest.json'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
