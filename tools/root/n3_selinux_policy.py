#!/usr/bin/env python3
"""Switch a Goggles N3 to SELinux permissive through init, without a kernel module.

Alternative to n3_selinux.py for N3 0900. It writes no partition, needs no
dji_services shell or USB network, and opens no TCP port. Owned hardware only.

How it works. The stock policy lets the ADB root shell (su) set ctl.loadrc, and lets
init write selinuxfs and load a policy. The host pulls the goggles' own
precompiled_sepolicy and adds setenforce for su (n3_selinux_policy.c). init loads a
small rc from /data whose action copies that policy to /sys/fs/selinux/load. After
that su can run setenforce. Policy and mode live in RAM, so a reboot restores both.

Commands:
  status    show the SELinux mode as su sees it
  enable    load the extended policy and switch to permissive
  disable   switch back to enforcing and load the stock policy again

Needs root ADB, and a C compiler with libsepol on the host (Debian: gcc, libsepol-dev).
"""
from __future__ import annotations

import argparse
import hashlib
import subprocess
import sys
import tempfile
import time
from pathlib import Path

SOURCE = Path(__file__).with_name("n3_selinux_policy.c")
STOCK_POLICY = "/vendor/etc/selinux/precompiled_sepolicy"
STAGE = "/data/local/tmp/odji_selinux"
TRIGGER = "debug.odji.sepolicy"
DEVICE, BUILDS = "e3t_zv300", ("29024",)
RC = f"on property:{TRIGGER}=1\n    copy {STAGE}/policy /sys/fs/selinux/load\n"


class Adb:
    def __init__(self, serial: str):
        self.base = ["adb", "-s", serial]

    def run(self, *args: str) -> str:
        p = subprocess.run(self.base + list(args), capture_output=True, text=True,
                           timeout=30, stdin=subprocess.DEVNULL)
        if p.returncode:
            raise RuntimeError(f"adb {args[0]} failed: {(p.stderr or p.stdout).strip()}")
        return p.stdout.replace("\r", "").strip()

    def shell(self, cmd: str) -> str:
        return self.run("shell", cmd)

    def mode(self) -> str:
        """Permissive, Enforcing, or '' when su may not read the mode (stock policy)."""
        return self.shell("getenforce 2>/dev/null || true")


def check_target(adb: Adb) -> None:
    device = adb.shell("getprop ro.product.device")
    build = adb.shell("getprop ro.build.version.incremental")
    if device != DEVICE or build not in BUILDS:
        raise RuntimeError(f"unsupported target {device}/{build}: only {DEVICE}/{'/'.join(BUILDS)} is tested")
    if adb.shell("id -u") != "0":
        raise RuntimeError("adb shell is not root")


def extend_policy(stock: Path, out: Path) -> None:
    tool = out.with_name("n3_selinux_policy")
    subprocess.run(["cc", "-O2", "-Wall", "-o", str(tool), str(SOURCE), "-l:libsepol.a"], check=True)
    subprocess.run([str(tool), str(stock), str(out)], check=True)


def load_policy(adb: Adb, policy: Path, tmp: Path) -> None:
    """Have init load a policy file. The staged files are removed again."""
    rc = tmp / "policy.rc"
    rc.write_text(RC)
    try:
        # init skips rc files that group or others may write
        adb.shell(f"mkdir -p {STAGE} && chmod 700 {STAGE}")
        adb.run("push", str(policy), f"{STAGE}/policy")
        adb.run("push", str(rc), f"{STAGE}/policy.rc")
        adb.shell(f"chmod 600 {STAGE}/policy {STAGE}/policy.rc")
        if adb.shell(f"sha256sum {STAGE}/policy").split()[0] != hashlib.sha256(policy.read_bytes()).hexdigest():
            raise RuntimeError("staged policy does not match")
        adb.shell(f"setprop {TRIGGER} 0; setprop ctl.loadrc {STAGE}/policy.rc")
        time.sleep(1)
        adb.shell(f"setprop {TRIGGER} 1")
        time.sleep(3)
    finally:
        adb.shell(f"rm -rf {STAGE}")


def enable(adb: Adb, tmp: Path) -> None:
    if adb.mode() == "":
        adb.run("pull", STOCK_POLICY, str(tmp / "stock"))
        extend_policy(tmp / "stock", tmp / "policy")
        load_policy(adb, tmp / "policy", tmp)
    adb.shell("setenforce 0")
    if adb.mode() != "Permissive":
        raise RuntimeError("still enforcing")


def disable(adb: Adb, tmp: Path) -> None:
    if adb.mode() == "":
        return
    adb.run("pull", STOCK_POLICY, str(tmp / "stock"))
    adb.shell("setenforce 1")
    load_policy(adb, tmp / "stock", tmp)
    if adb.mode() != "":
        raise RuntimeError("enforcing, but the stock policy did not load; reboot to restore it")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", choices=("status", "enable", "disable"))
    ap.add_argument("--serial", default=f"product:{DEVICE}", help="adb -s selector (default: %(default)s)")
    args = ap.parse_args(argv)
    adb = Adb(args.serial)
    try:
        check_target(adb)
        with tempfile.TemporaryDirectory() as tmp:
            if args.command != "status":
                {"enable": enable, "disable": disable}[args.command](adb, Path(tmp))
        print("SELinux:", adb.mode() or "Enforcing (su read denied)")
    except (RuntimeError, OSError, subprocess.SubprocessError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
