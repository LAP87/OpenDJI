#!/usr/bin/env python3
"""Switch SELinux between enforcing and permissive at runtime on the Goggles N3.

Supported target: ZV300 (e3t_zv300), firmware 01.00.09.00. Owned hardware only.

How it works. The dji_services domain may load kernel modules from files labelled
system_file. ext4 keeps that label on disk, so we build a small ext4 image on the
host whose .ko files carry the label. The image is written into free space on the
inactive vendor slot and mounted read-only through a dm-linear device (this kernel
has no loop driver). Loading a module from it writes /sys/fs/selinux/enforce.
The mode lives in RAM, so a reboot brings back Enforcing.

Commands:
  status    show the SELinux mode and whether dmslice is installed
  enable    switch to permissive
  disable   switch back to enforcing (the image stays on disk)
  restore   zero the vendor slice and remove dmslice

Safety. enable asks once before its first writes. It copies dmslice, a small tool, into
the active /vendor (remounted read-only right after) and writes the image into a
fixed 4 MiB slice of the inactive vendor slot. The slice must be all zero or hold an
image of this tool (ext4 label n3_selinux). restore zeroes it only in that case, checks
the zeros, and deletes dmslice. Any other content is left alone.
/system is never touched.

Needs root adb and the USB network link. Build the artifacts first with
n3_selinux_build.sh. Prerequisites and research are in
findings/root-and-security/selinux-and-injection.md, section 4.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import socket
import time

import vendor_push as vp

EXPECT_DEVICE = "e3t_zv300"
EXPECT_VERSION = "01.00.09.00"

# The vendor slice that holds the image: the last 4 MiB of ext4 block group 0 on the inactive vendor slot.
# The allocator fills the vendor image from the front, so this range is free and zero
# on both vendor slots of fw 0900.
VENDOR_SLICE_OFFSET_MIB = 124
VENDOR_SLICE_BYTES = 4 << 20

DMSLICE = "/vendor/n3_selinux_dmslice"
IMAGE_STAGE = "/data/dji/n3_selinux.img"
IMAGE_MNT = "/dev/n3_selinux_mnt"
DM_NAME = "n3_selinux_slice"
IMAGE_LABEL = "n3_selinux"
SECTOR = 512

# Shell running as dji_services, reached over the USB network link.
SHELL_HOST, SHELL_PORT = "192.168.60.2", 4444


def services_shell_start(serial=None) -> None:
    """Start a dji_services shell on SHELL_PORT, using one blackbox RCE call.

    Later commands go over TCP (only the dmslice push still uses the RCE). Opening the
    DUML channel for each command competes with adb for USB and loses frames, and the
    RCE reply has no output."""
    start = f"(busybox nc -ll -p {SHELL_PORT} -e /system/bin/sh &)"
    last = ""
    for _ in range(3):
        try:
            vp.rce_cmd(start, serial=serial, timeout=10)
        except Exception as exc:  # noqa: BLE001
            last = str(exc)
        for _ in range(10):
            try:
                if "uid=0" in services_shell_run("id", idle=1.5):
                    return
            except OSError as exc:
                last = str(exc)
            time.sleep(0.3)
    raise SystemExit(f"no dji_services shell at {SHELL_HOST}:{SHELL_PORT} ({last}). "
                     "Is the USB network up (host 192.168.60.1/24)?")


def services_shell_run(cmd: str, idle: float = 15.0) -> str:
    """Run one shell command as dji_services and return its output."""
    s = socket.create_connection((SHELL_HOST, SHELL_PORT), timeout=5)
    try:
        s.sendall(cmd.encode() + b"\n")
        # Closing our side tells the shell there is no more input, so it exits
        # after the command and the read below ends.
        s.shutdown(socket.SHUT_WR)
        s.settimeout(idle)
        out = b""
        while True:
            try:
                chunk = s.recv(4096)
            except socket.timeout:
                break
            if not chunk:
                break
            out += chunk
        return out.decode(errors="replace")
    finally:
        s.close()


def services_shell_stop(serial=None) -> None:
    """Stop the dji_services shell so no root listener outlives the run."""
    kill = f"pkill -f 'nc -ll -p {SHELL_PORT}'"
    try:
        services_shell_run(kill, idle=3)
    except OSError:
        vp.rce_cmd(kill, serial=serial, timeout=10)


def check_target(serial=None) -> None:
    """Stop on any other device or firmware. The modules match one kernel build."""
    dev = vp.shell("getprop", "ro.product.device", serial=serial, check=False).stdout.strip()
    ver = vp.shell("getprop", "dji.prop.external_version", serial=serial, check=False).stdout.strip()
    if dev != EXPECT_DEVICE or ver != EXPECT_VERSION:
        raise SystemExit(f"unsupported target: device={dev!r} version={ver!r}, "
                         f"expected {EXPECT_DEVICE!r} {EXPECT_VERSION!r}")


def services_mode() -> str:
    """SELinux mode as dji_services sees it (getenforce)."""
    return (services_shell_run("getenforce").strip().splitlines() or ["unknown"])[-1]


def su_mode(serial=None) -> str:
    """SELinux mode as adb root (su) sees it. su may read it only when permissive."""
    r = vp.shell("cat", "/sys/fs/selinux/enforce", serial=serial, check=False)
    out = (r.stdout + r.stderr).strip()
    if out == "0":
        return "Permissive"
    if out == "1":
        return "Enforcing"
    if "denied" in out.lower():
        return "Enforcing (su read denied)"
    return out or "unknown"


def vendor_slot_inactive(serial=None) -> str:
    """Block device of the vendor slot that is not mounted at /vendor."""
    def target(name):
        # toybox readlink -f fails under /dev, but the links are already absolute.
        return vp.shell("readlink", f"/dev/block/by-name/{name}", serial=serial, check=False).stdout.strip()
    active = ""
    for line in vp.shell("cat", "/proc/mounts", serial=serial, check=False).stdout.splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[1] == "/vendor":
            active = parts[0]
    slots = [p for p in (target("vendor"), target("vendor_2")) if p]
    inactive = [p for p in slots if p != active]
    if active and len(inactive) == 1:
        return inactive[0]
    raise SystemExit(f"cannot find the inactive vendor slot (active={active!r}, slots={slots})")


def partition_bytes(dev: str, serial=None) -> int:
    """Size of a block device in bytes, from sysfs."""
    name = os.path.basename(dev)
    out = vp.shell("cat", f"/sys/class/block/{name}/size", serial=serial, check=False).stdout.strip()
    if not out.isdigit():
        raise SystemExit(f"cannot read size of {dev}")
    return int(out) * SECTOR


def mount_vendor_ro(serial=None) -> None:
    """Remount the active /vendor read-only, its normal state."""
    vp.shell("mount", "-o", "remount,ro", "/vendor", serial=serial, check=False)


def mount_vendor_rw(serial=None) -> None:
    """Remount the active /vendor writable, only to delete dmslice."""
    vp.shell("mount", "-o", "remount,rw", "/vendor", serial=serial, check=False)


def dmslice_is_installed(serial=None) -> bool:
    """Whether dmslice is present in /vendor."""
    return "n3_selinux_dmslice" in vp.shell("ls", DMSLICE, serial=serial, check=False).stdout


def dmslice_install(build: str, serial=None) -> None:
    """Copy dmslice, the dm-linear slice tool, into /vendor, the only place dji_services may run it from."""
    if not dmslice_is_installed(serial):
        vp.push(os.path.join(build, "n3_selinux_dmslice"), DMSLICE, serial=serial)


def image_path(build: str) -> str:
    """Path of the host-built ext4 image, or exit if it was not built yet."""
    p = os.path.join(build, "n3_selinux.img")
    if not os.path.isfile(p):
        raise SystemExit(f"missing {p}, run n3_selinux_build.sh first")
    return p


def file_sha256(path: str) -> str:
    """SHA-256 of a host file."""
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def zeros_sha256(size: int) -> str:
    """SHA-256 of `size` zero bytes, what an empty slice reads as."""
    h = hashlib.sha256()
    block = b"\0" * (1 << 16)
    while size > 0:
        h.update(block[:min(size, len(block))])
        size -= min(size, len(block))
    return h.hexdigest()


def vendor_slice_geometry(size: int, offset_mib: int = VENDOR_SLICE_OFFSET_MIB):
    """Slice position and length in the units dmslice and dd need."""
    return {
        "size": size,
        "start": offset_mib * (1 << 20) // SECTOR,
        "sectors": size // SECTOR,
        "blocks4k": size // 4096,
    }


def vendor_slice_locate(serial=None):
    """The slice on the inactive vendor slot, checked to fit the slot."""
    slot = vendor_slot_inactive(serial)
    vs = vendor_slice_geometry(VENDOR_SLICE_BYTES)
    vs["slot"] = slot
    if VENDOR_SLICE_OFFSET_MIB * (1 << 20) + vs["size"] > partition_bytes(slot, serial=serial):
        raise SystemExit(f"slice at {VENDOR_SLICE_OFFSET_MIB} MiB does not fit in {slot}")
    return vs


def vendor_slice_map(mode: str, vs) -> str:
    """Expose the slice as its own dm-linear block device (ro or rw) and return its path."""
    # Remove first in case an earlier, interrupted run left the device behind.
    out = services_shell_run(f"{DMSLICE} remove {DM_NAME} 2>/dev/null; "
                             f"{DMSLICE} map {DM_NAME} {mode} {vs['slot']} {vs['start']} {vs['sectors']}")
    m = re.search(r"dev\s+\d+:(\d+)", out)
    if not m:
        raise SystemExit(f"dm-linear map failed: {out.strip()}")
    return f"/dev/block/dm-{m.group(1)}"


def vendor_slice_unmap() -> None:
    """Unmount the image if mounted and remove the dm-linear device."""
    services_shell_run(f"umount {IMAGE_MNT} 2>/dev/null; rmdir {IMAGE_MNT} 2>/dev/null; {DMSLICE} remove {DM_NAME}")


def vendor_slice_read(vs):
    """SHA-256 of the slice and the ext4 volume label in it, read on the device."""
    dev = vendor_slice_map("ro", vs)
    # The ext4 superblock starts at byte 1024, its 16-byte volume label at offset 0x78.
    out = services_shell_run(f"dd if={dev} bs=4096 count={vs['blocks4k']} 2>/dev/null | sha256sum; "
                             f"dd if={dev} bs=1 skip=1144 count=16 2>/dev/null")
    vendor_slice_unmap()
    return parse_slice_read(out)


def parse_slice_read(out: str):
    """Split vendor_slice_read output into (sha256, label)."""
    first, _, rest = out.partition("\n")
    sha = first.split()[0] if first.split() else ""
    return sha, rest.split("\0")[0].strip()


def vendor_slice_sha256(vs) -> str:
    """SHA-256 of the slice contents, read on the device."""
    return vendor_slice_read(vs)[0]


def vendor_slice_write(src: str, vs) -> None:
    """Copy src (a device-side file) into the slice."""
    dev = vendor_slice_map("rw", vs)
    services_shell_run(f"dd if={src} of={dev} bs=4096 count={vs['blocks4k']} 2>/dev/null; sync; "
                       f"busybox blockdev --flushbufs {dev}")
    vendor_slice_unmap()


def module_load(vs, ko: str) -> str:
    """Mount the image read-only, load one module and return the new mode.

    The module returns an error from init on purpose, so it never stays loaded.
    insmod then prints "Operation canceled", which is expected."""
    dev = vendor_slice_map("ro", vs)
    services_shell_run(f"mkdir -p {IMAGE_MNT}; mount -t ext4 -o ro,noload,nodev,nosuid {dev} {IMAGE_MNT}; "
                       f"insmod {IMAGE_MNT}/{ko}")
    mode = services_mode()
    vendor_slice_unmap()
    return mode


def cmd_status(a) -> None:
    """Print the SELinux mode in both domains and whether dmslice is installed."""
    print("dji_services:", services_mode())
    print("adb su      :", su_mode(a.serial))
    print("dmslice     :", "installed" if dmslice_is_installed(a.serial) else "absent")


def cmd_enable(a) -> None:
    """Write the image to the slice if needed, then load the permissive module."""
    img = image_path(a.build)
    if os.path.getsize(img) != VENDOR_SLICE_BYTES:
        raise SystemExit(f"{img} is not {VENDOR_SLICE_BYTES} bytes, rebuild it")
    vs = vendor_slice_locate(a.serial)
    if services_mode() == "Permissive":
        print("already Permissive")
        return
    if not dmslice_is_installed(a.serial):
        # First run: both writes below happen. Later runs find both in place.
        print(f"enable copies dmslice to {DMSLICE} (active /vendor) and writes "
              f"{vs['size']} bytes to {vs['slot']} (inactive vendor slot) at {VENDOR_SLICE_OFFSET_MIB} MiB, "
              "if that slice is empty. Both stay on disk until restore.")
        if not a.yes and input("proceed? type yes: ").strip() != "yes":
            raise SystemExit("aborted")
    dmslice_install(a.build, a.serial)
    have, label = vendor_slice_read(vs)
    if have != file_sha256(img):
        # Write over zeros, or over our image from another build. Anything else is not ours.
        if have != zeros_sha256(vs["size"]) and label != IMAGE_LABEL:
            raise SystemExit("vendor slice holds unknown data, refusing to write")
        vp.adb("push", img, IMAGE_STAGE, serial=a.serial, timeout=120)
        vendor_slice_write(IMAGE_STAGE, vs)
        vp.shell("rm", "-f", IMAGE_STAGE, serial=a.serial, check=False)
        if vendor_slice_sha256(vs) != file_sha256(img):
            raise SystemExit("read-back does not match the image, not loading")
    mode = module_load(vs, "n3_selinux_permissive.ko")
    print("SELinux:", mode)
    if mode != "Permissive":
        raise SystemExit("switch to permissive did not take")


def cmd_disable(a) -> None:
    """Load the enforcing module from the image already in the slice."""
    vs = vendor_slice_locate(a.serial)
    if not dmslice_is_installed(a.serial):
        raise SystemExit("dmslice not installed, run enable first")
    if vendor_slice_read(vs)[1] != IMAGE_LABEL:
        raise SystemExit("image not found in the vendor slice, run enable first")
    mode = module_load(vs, "n3_selinux_enforcing.ko")
    print("SELinux:", mode)
    if mode != "Enforcing":
        raise SystemExit("switch to enforcing did not take")


def cmd_restore(a) -> None:
    """Zero the slice if it holds our image, check it, and delete dmslice from /vendor."""
    if not dmslice_is_installed(a.serial):
        print("nothing to restore: dmslice is not installed")
        return
    vs = vendor_slice_locate(a.serial)
    have, label = vendor_slice_read(vs)
    if label == IMAGE_LABEL:
        vendor_slice_write("/dev/zero", vs)
        if vendor_slice_sha256(vs) != zeros_sha256(vs["size"]):
            raise SystemExit("vendor slice did not read back as zeros")
    elif have != zeros_sha256(vs["size"]):
        raise SystemExit("vendor slice holds unknown data, not touching it")
    mount_vendor_rw(a.serial)
    services_shell_run(f"rm -f {DMSLICE}")
    vp.shell("rm", "-f", IMAGE_STAGE, serial=a.serial, check=False)
    if dmslice_is_installed(a.serial):
        raise SystemExit(f"could not delete {DMSLICE}")
    print("restored: vendor slice zeroed and verified, dmslice removed")


def main() -> None:
    ap = argparse.ArgumentParser(description="runtime SELinux mode switch for the Goggles N3")
    ap.add_argument("command", choices=["status", "enable", "disable", "restore"])
    ap.add_argument("--build", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "build"),
                    help="artifact directory")
    ap.add_argument("--serial", help="adb serial")
    ap.add_argument("--yes", action="store_true", help="do not ask before the first write")
    a = ap.parse_args()
    check_target(a.serial)
    try:
        services_shell_start(a.serial)
        {"status": cmd_status, "enable": cmd_enable, "disable": cmd_disable, "restore": cmd_restore}[a.command](a)
    finally:
        # Leave nothing behind, also on errors: no mapping, /vendor read-only, no shell.
        # Each step runs even if an earlier one fails.
        for step in (vendor_slice_unmap, lambda: mount_vendor_ro(a.serial),
                     lambda: services_shell_stop(a.serial)):
            try:
                step()
            except Exception:  # noqa: BLE001
                pass


if __name__ == "__main__":
    main()
