#!/usr/bin/env python3
"""Switch SELinux between enforcing and permissive at runtime on Goggles N3/G3.

Live-supported targets: N3 0900 (RCE transport), N3 1000 and N3 1300 (sys_perf
transport), and G3 1400/1600 (sys_perf transport). N3 1100 (sys_perf, ab35808)
is prepared and pending live validation. The G3 1600/1400 stock Enforcing
carrier audits (Phase 6 §7/§10) and runtime-permissive toggles / LSM-wall
comparisons (Phase 6 §9/§10) were live-validated 2026-12-23/24; G3 1500 has no
public artifact/profile (only the ODJI-sd-builder metadata profile, no firmware
included). Target identity uses the immutable
``ro.product.device`` + ``ro.build.version.incremental`` pair; runtime
``dji.prop.external_version`` can be stale or absent and only warns on a
mismatch. Owned hardware only.

How it works. The dji_services domain may load kernel modules from files labelled
system_file. ext4 keeps that label on disk, so we build a small ext4 image on the
host whose .ko files carry the label. The image is written into free space on the
inactive vendor slot and mounted read-only through a dm-linear device (this kernel
has no loop driver). Loading a module from it writes /sys/fs/selinux/enforce.
The mode lives in RAM, so a reboot brings back Enforcing.

On N3 1000 the old 19/31 blackbox RCE is character-whitelisted, so the dji_services
shell is started through the stock sys_perf_monitor log-compression hook instead
(see sys_perf_transport.py).

Commands:
  status    show the SELinux mode and whether dmslice is installed
  enable    switch to permissive
  disable   switch back to enforcing (the image stays on disk)
  restore   zero the vendor slice and remove dmslice

Safety. enable asks once before its first writes. It copies dmslice, a small tool, into
the active /vendor (remounted read-only right after) and writes the image into a
fixed 4 MiB slice of the inactive vendor slot. The slice must be all zero or hold an
image of this tool (ext4 label n3_selinux). restore zeroes it only in that case, checks
the zeros, and deletes dmslice. When dmslice is already absent, restore temporarily
installs the host-built dmslice from --build to inspect the inactive vendor slot, zeroes
its own image if present, removes the temporary helper again, cleans the staged image
and reports that dmslice was not installed. Foreign slice contents are left alone and
fail.
disable checks the slice SHA-256 against the host-built n3_selinux.img in addition to
the ext4 label. /system is never touched.

Root shell exposure. Commands run through a dji_services shell started as
`busybox nc -ll -p 4444 -e /system/bin/sh`. The N3 fw 0900 busybox (v1.26.2) nc does
not support `-s <bind-address>`; its help is:
  Usage: nc [-iN] [-wN] [-l] [-p PORT] [-f FILE|IPADDR PORT] [-e PROG]
The listener therefore cannot be bound to the USB address (SHELL_HOST) or to loopback
and is an unauthenticated uid 0 shell on all interfaces at TCP 4444 while the tool
runs — on a G3 with Wi-Fi enabled that includes the WLAN. Since the on-device tools
cannot restrict the bind, every command refuses to start the listener unless
`--allow-lan` is passed; with the flag a warning is printed and the listener starts as
before. The host still reaches it through the host-loopback adb forward on the sys_perf
transport, but that forward does not restrict the device-side bind. On N3
1000 the sys_perf hook transport reaches it through a host-loopback adb forward and
removes its exact /blackbox hook filenames after arming/waiting and on failure. Cleanup
kills the listener and the handling shell, but an abrupt host crash or interrupted run
can leave it running until reboot. Treat TCP 4444 as an open root listener and stop it
explicitly. Remote command stderr is merged into stdout inside the shell with
`exec 2>&1`. mount_vendor_ro checks the remount result and warns on stderr if /vendor
fails to remount or still reports rw.

Needs root adb (and the USB network link for the N3 0900 RCE path). Build the
artifacts first with n3_selinux_build.sh --target <profile>. Prerequisites and research
are in findings/root-and-security/selinux-and-injection.md, section 4, and
findings/root-and-security/phase6-offline-targets.md.
"""
from __future__ import annotations

import argparse
import hashlib
import os
import re
import socket
import sys
import time

import sys_perf_transport as spt
import target_profiles as tp
import vendor_push as vp

EXPECT_DEVICE = "e3t_zv300"
EXPECT_VERSION = "01.00.09.00"

# Selected by check_target(); direct function callers/tests keep the 0900 RCE
# defaults. ACTIVE_PROFILE records the verified target for transport selection.
ACTIVE_PROFILE = None
_ACTIVE_SHELL_HOST = None
_ACTIVE_SHELL_PORT = None
_ADB_FORWARD = None
DMSLICE_STAGE = "/data/dji/.n3_selinux_dmslice_stage"
SHELL_RC_MARKER = "__ODJI_RC="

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


def services_shell_start(serial=None, transport: str = "rce", allow_lan: bool = False) -> None:
    """Start a dji_services shell on SHELL_PORT and wait until it answers.

    ``transport="rce"`` uses one blackbox 19/31 RCE call (N3 0900). On N3 1000
    and later that handler is closed, so ``transport="sys_perf"`` arms the stock
    sys_perf_monitor hook and reaches the listener through a host-loopback adb
    forward. Later commands go over TCP in both cases.

    The device's busybox nc (v1.26.2) has no -s bind-address option, so this root
    listener is exposed on all interfaces; see the module docstring. Because it
    cannot be bound to loopback with the on-device tools, starting it requires
    explicit opt-in: without ``allow_lan=True`` this raises SystemExit before
    anything is sent to the device (``--allow-lan`` on the CLI). With opt-in the
    exposure warning is printed and the listener starts as before."""
    global _ACTIVE_SHELL_HOST, _ACTIVE_SHELL_PORT, _ADB_FORWARD
    _ACTIVE_SHELL_HOST = _ACTIVE_SHELL_PORT = _ADB_FORWARD = None
    if transport not in ("rce", "sys_perf"):
        raise SystemExit(f"unknown dji_services transport: {transport!r}")
    spt.require_lan_consent(allow_lan)
    if transport == "sys_perf":
        host, port, fwd = spt.start_sys_perf_shell(serial=serial, allow_lan=allow_lan)
        _ACTIVE_SHELL_HOST, _ACTIVE_SHELL_PORT, _ADB_FORWARD = host, port, fwd
        return
    print(spt.LISTENER_EXPOSURE_WARNING, file=sys.stderr)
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
    """Run one shell command as dji_services and return stdout and stderr."""
    host = _ACTIVE_SHELL_HOST or SHELL_HOST
    port = _ACTIVE_SHELL_PORT or SHELL_PORT
    s = socket.create_connection((host, port), timeout=5)
    try:
        # nc -e connects only the shell's stdin/stdout to the socket. Merge stderr
        # into stdout first so remote errors come back in the returned text.
        # Do not half-close after sending: busybox nc can close the connection
        # before the shell replies. A marker ends the read instead.
        s.sendall(spt._shell_command(cmd))
        s.settimeout(idle)
        marker = spt.SHELL_DONE_MARKER.encode()
        out = b""
        while marker not in out and len(out) < (1 << 20):
            try:
                chunk = s.recv(4096)
            except socket.timeout:
                break
            if not chunk:
                break
            out += chunk
        text = out.decode(errors="replace")
        done = f"{spt.SHELL_DONE_MARKER}\n"
        if done in text:
            text = text[:text.index(done)]
        return text
    finally:
        s.close()


def services_shell_checked(cmd: str, idle: float = 15.0):
    """Run cmd in the dji_services shell and return (exit_code, output).

    The marker is printed by the same shell after the command so a failure is
    visible even though the nc -e protocol itself has no exit status.
    """
    out = services_shell_run(f"({cmd}); echo {SHELL_RC_MARKER}$?", idle=idle)
    idx = out.rfind(SHELL_RC_MARKER)
    if idx < 0:
        return 1, out
    rest = out[idx + len(SHELL_RC_MARKER):]
    digits = ""
    for ch in rest:
        if ch.isdigit():
            digits += ch
        else:
            break
    if not digits:
        return 1, out
    return int(digits), out[:idx]


def services_shell_stop(serial=None, transport: str = "rce") -> None:
    """Stop the dji_services shell so no root listener outlives the run."""
    global _ACTIVE_SHELL_HOST, _ACTIVE_SHELL_PORT, _ADB_FORWARD
    # -9 so the listener cannot ignore the signal; exit ends the handling shell.
    kill = f"pkill -9 -f 'nc -ll -p {SHELL_PORT}'; exit"
    rce_fallback = transport != "sys_perf"
    try:
        out = services_shell_run(kill, idle=3)
    except OSError as exc:
        if rce_fallback:
            vp.rce_cmd(kill, serial=serial, timeout=10)
        else:
            print(f"WARNING: could not stop TCP shell over the active endpoint: {exc}; "
                  "the listener may remain until reboot", file=sys.stderr)
        out = ""
    if out:
        low = out.lower()
        if "not found" in low or "denied" in low:
            if rce_fallback:
                # pkill missing or blocked over TCP: also try the blackbox RCE path.
                vp.rce_cmd(kill, serial=serial, timeout=10)
            else:
                print("WARNING: pkill failed over TCP; the sys_perf shell listener "
                      "may remain until reboot", file=sys.stderr)
    if transport == "sys_perf" or _ADB_FORWARD is not None:
        spt.cleanup_sys_perf_shell(_ADB_FORWARD, serial=serial)
    _ACTIVE_SHELL_HOST = _ACTIVE_SHELL_PORT = _ADB_FORWARD = None


def check_target(serial=None, target=None):
    """Select and verify the exact target profile; stop on any mismatch."""
    global ACTIVE_PROFILE
    ACTIVE_PROFILE = None
    try:
        dev = vp.shell("getprop", "ro.product.device", serial=serial,
                       check=False).stdout.strip()
        ver = vp.shell("getprop", "dji.prop.external_version", serial=serial,
                       check=False).stdout.strip()
        build = vp.shell("getprop", "ro.build.version.incremental", serial=serial,
                         check=False).stdout.strip()
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot read target properties: {exc}") from exc
    if target:
        try:
            profile = tp.by_name(target)
        except ValueError as exc:
            raise SystemExit(str(exc)) from exc
        if (dev, build) != (profile.device, profile.build):
            raise SystemExit(
                f"unsupported target for {profile.name}: device={dev!r} "
                f"version={ver!r} build={build!r}, expected {profile.device!r} "
                f"{profile.firmware!r} {profile.build!r}"
            )
    else:
        try:
            profile = tp.select(dev, ver, build)
        except LookupError as exc:
            raise SystemExit(str(exc)) from exc
    if not profile.live_selinux_tool:
        raise SystemExit(
            f"target {profile.name} is not enabled for live SELinux commands"
        )
    if ver != profile.firmware:
        print(
            f"warning: runtime dji.prop.external_version={ver!r} differs from "
            f"{profile.name} profile {profile.firmware!r}; "
            "verified by device/build identity",
            file=sys.stderr,
        )
    ACTIVE_PROFILE = profile
    return profile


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


def _shell_output(result):
    """Return (returncode, stdout, stderr) from a vp.shell result, failing closed."""
    if result is None:
        return 1, "", ""
    rc = getattr(result, "returncode", 0)
    if not isinstance(rc, int):
        rc = 1
    out = getattr(result, "stdout", "")
    err = getattr(result, "stderr", "")
    return rc, out if isinstance(out, str) else "", err if isinstance(err, str) else ""


_MOUNT_ON_RE = re.compile(r"^(\S+) on (\S+) type (\S+) \((.*)\)$")


def _parse_mount_lines(text: str):
    """Parse /proc/mounts or `mount` output into (source, target, fstype, options)."""
    entries = []
    for raw in text.splitlines():
        line = raw.strip()
        if not line:
            continue
        m = _MOUNT_ON_RE.match(line)
        if m:
            entries.append((m.group(1), m.group(2), m.group(3), m.group(4)))
            continue
        parts = line.split()
        if len(parts) < 2:
            raise SystemExit(f"cannot parse mount info line: {raw!r}")
        fstype = parts[2] if len(parts) >= 3 else ""
        options = parts[3] if len(parts) >= 4 else ""
        entries.append((parts[0], parts[1], fstype, options))
    return entries


def _read_proc_mounts(serial=None):
    """Read and parse /proc/mounts; fail closed on denial, error or empty output."""
    try:
        r = vp.shell("cat", "/proc/mounts", serial=serial, check=False)
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot read /proc/mounts: {exc}") from exc
    rc, out, err = _shell_output(r)
    if rc != 0 or err.strip():
        detail = err.strip() or out.strip() or f"exit code {rc}"
        raise SystemExit(f"cannot read /proc/mounts: {detail}")
    entries = _parse_mount_lines(out)
    if not entries:
        raise SystemExit("cannot read /proc/mounts: empty mount table")
    return entries


def _read_mount_info(serial=None):
    """Read mount info from /proc/mounts, falling back to `mount` output."""
    try:
        return _read_proc_mounts(serial)
    except SystemExit as proc_exc:
        proc_err = str(proc_exc)
    try:
        r = vp.shell("mount", serial=serial, check=False)
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"{proc_err}; cannot run mount: {exc}") from exc
    rc, out, err = _shell_output(r)
    if rc != 0 or err.strip():
        detail = err.strip() or out.strip() or f"exit code {rc}"
        raise SystemExit(f"{proc_err}; cannot run mount: {detail}")
    entries = _parse_mount_lines(out)
    if not entries:
        raise SystemExit(f"{proc_err}; mount returned no mounts")
    return entries


def _slot_target(name: str, serial=None) -> str:
    """Resolve one /dev/block/by-name slot link to an absolute target path."""
    link = f"/dev/block/by-name/{name}"
    try:
        r = vp.shell("readlink", link, serial=serial, check=False)
    except Exception as exc:  # noqa: BLE001
        raise SystemExit(f"cannot resolve {link}: {exc}") from exc
    rc, out, err = _shell_output(r)
    out = out.strip()
    err = err.strip()
    if rc != 0 or err or not out:
        detail = err or out or f"exit code {rc}"
        raise SystemExit(f"cannot resolve {link}: {detail}")
    if "\n" in out or not out.startswith("/") or any(c.isspace() for c in out):
        raise SystemExit(f"cannot resolve {link}: invalid target {out!r}")
    return out


def vendor_slot_inactive(serial=None) -> str:
    """Block device of the vendor slot that is not mounted at /vendor.

    Fail closed: both slot links must resolve to distinct absolute targets,
    /proc/mounts must be readable, there must be exactly one /vendor mount,
    and its source must exactly match one of those two targets. Ambiguous,
    duplicate, missing, bind-alias or non-canonical sources are rejected.
    """
    entries = _read_proc_mounts(serial)
    vendor = _slot_target("vendor", serial)
    vendor_2 = _slot_target("vendor_2", serial)
    if vendor == vendor_2:
        raise SystemExit(f"vendor and vendor_2 resolve to the same device: {vendor!r}")
    mounts = [e for e in entries if e[1] == "/vendor"]
    if not mounts:
        raise SystemExit("no /vendor mount in /proc/mounts")
    if len(mounts) > 1:
        sources = ", ".join(repr(m[0]) for m in mounts)
        raise SystemExit(f"ambiguous /vendor mounts in /proc/mounts: {sources}")
    active = mounts[0][0]
    if active == vendor:
        return vendor_2
    if active == vendor_2:
        return vendor
    raise SystemExit(f"/vendor mount source {active!r} does not exactly match "
                     f"vendor={vendor!r} or vendor_2={vendor_2!r}")


def partition_bytes(dev: str, serial=None) -> int:
    """Size of a block device in bytes, from sysfs."""
    name = os.path.basename(dev)
    out = vp.shell("cat", f"/sys/class/block/{name}/size", serial=serial, check=False).stdout.strip()
    if not out.isdigit():
        raise SystemExit(f"cannot read size of {dev}")
    return int(out) * SECTOR


def mount_vendor_ro(serial=None) -> None:
    """Remount the active /vendor read-only, its normal state.

    Check the remount exit status and verify the resulting mount options when
    readable. Warn on stderr instead of silently claiming success if the
    remount fails or /vendor remains writable.
    """
    try:
        r = vp.shell("mount", "-o", "remount,ro", "/vendor", serial=serial, check=False)
        rc, out, err = _shell_output(r)
        if rc != 0 or err.strip():
            detail = err.strip() or out.strip() or f"exit code {rc}"
            print(f"WARNING: remounting /vendor read-only failed: {detail}", file=sys.stderr)
    except Exception as exc:  # noqa: BLE001
        print(f"WARNING: remounting /vendor read-only failed: {exc}", file=sys.stderr)
    try:
        entries = _read_mount_info(serial)
    except (Exception, SystemExit) as exc:
        print(f"WARNING: cannot verify /vendor is read-only: {exc}", file=sys.stderr)
        return
    mounts = [e for e in entries if e[1] == "/vendor"]
    if len(mounts) != 1:
        print(f"WARNING: cannot verify /vendor is read-only: expected one /vendor mount, "
              f"found {len(mounts)}", file=sys.stderr)
        return
    options = [o.strip() for o in mounts[0][3].split(",") if o.strip()]
    if "ro" in options and "rw" not in options:
        return
    if "rw" in options:
        print(f"WARNING: /vendor is still mounted read-write: {mounts[0][3]!r}", file=sys.stderr)
    else:
        print(f"WARNING: cannot verify /vendor is read-only: options {mounts[0][3]!r}",
              file=sys.stderr)


def mount_vendor_rw(serial=None) -> None:
    """Remount the active /vendor writable, only to delete dmslice."""
    vp.shell("mount", "-o", "remount,rw", "/vendor", serial=serial, check=False)


def dmslice_is_installed(serial=None) -> bool:
    """Whether dmslice exists as an executable regular file in /vendor."""
    try:
        r = vp.shell("test", "-f", DMSLICE, "-a", "-x", DMSLICE,
                     serial=serial, check=False)
    except Exception:  # noqa: BLE001
        return False
    rc, out, err = _shell_output(r)
    return rc == 0 and not out.strip() and not err.strip()


def _active_profile():
    return ACTIVE_PROFILE or tp.PROFILES["n3-0900"]


def dmslice_install_sys_perf(local: str, serial=None) -> None:
    """Install dmslice through the TCP dji_services shell (N3 1000+).

    Mirrors vendor_push.push: su remounts /vendor rw, dji_services copies the
    staged helper with temp -> sync -> rename -> chmod -> sync, su verifies the
    host MD5, and /vendor is remounted read-only in every exit path.
    """
    if not os.path.isfile(local):
        raise SystemExit(f"missing {local}, run n3_selinux_build.sh first")
    host_md5 = vp.host_md5(local)
    vp.adb("push", local, DMSLICE_STAGE, serial=serial, timeout=120)
    tmp = "/vendor/.n3_selinux_dmslice.tmp"
    verified = False
    try:
        r = vp.shell("mount", "-o", "remount,rw", "/vendor",
                     serial=serial, check=False)
        rc, out, err = _shell_output(r)
        if rc != 0 or err.strip():
            detail = err.strip() or out.strip() or f"exit code {rc}"
            raise SystemExit(f"remount rw failed: {detail}")
        entries = _read_mount_info(serial)
        mounts = [e for e in entries if e[1] == "/vendor"]
        if len(mounts) != 1:
            raise SystemExit(f"expected one /vendor mount, found {len(mounts)}")
        options = [o.strip() for o in mounts[0][3].split(",") if o.strip()]
        if "rw" not in options or "ro" in options:
            raise SystemExit(f"/vendor did not remount rw: {mounts[0][3]!r}")
        cmd = (
            f"cp {DMSLICE_STAGE} {tmp}&&sync&&mv {tmp} {DMSLICE}&&"
            f"chmod 755 {DMSLICE}&&sync"
        )
        rc, out = services_shell_checked(cmd, idle=30)
        if rc != 0:
            raise SystemExit(f"dji_services write failed ({rc}): {out.strip()}")
        device_md5 = vp.device_md5(DMSLICE, serial=serial)
        if device_md5 != host_md5:
            raise SystemExit(
                f"md5 mismatch! host={host_md5} device={device_md5} — aborting, "
                "/vendor left read-only"
            )
        verified = True
    finally:
        # Remove both temporary/staged files and an unverified installed
        # helper (e.g. mv succeeded but chmod/MD5 failed) while /vendor is rw.
        remove_paths = f"{tmp}" if verified else f"{tmp} {DMSLICE}"
        try:
            services_shell_run(f"rm -f {remove_paths}")
        except Exception as exc:  # noqa: BLE001
            print(f"WARNING: cannot clean {remove_paths}: {exc}", file=sys.stderr)
        try:
            vp.shell("rm", "-f", DMSLICE_STAGE, serial=serial, check=False)
        except Exception as exc:  # noqa: BLE001
            print(f"WARNING: cannot clean {DMSLICE_STAGE}: {exc}", file=sys.stderr)
        # Attempt the read-only remount in every exit path (including a rc-0
        # remount whose mount-table verification failed).
        mount_vendor_ro(serial)


def dmslice_install(build: str, serial=None) -> None:
    """Copy dmslice, the dm-linear slice tool, into /vendor, the only place dji_services may run it from."""
    if not dmslice_is_installed(serial):
        local = os.path.join(build, "n3_selinux_dmslice")
        if _active_profile().transport == "sys_perf":
            dmslice_install_sys_perf(local, serial)
        else:
            vp.push(local, DMSLICE, serial=serial)


def image_path(build: str) -> str:
    """Path of the host-built ext4 image, or exit if it was not built yet."""
    p = os.path.join(build, "n3_selinux.img")
    if not os.path.isfile(p):
        raise SystemExit(f"missing {p}, run n3_selinux_build.sh first")
    return p


def module_vermagic(path: str) -> str:
    """Read the vermagic string from a built module's .modinfo."""
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError as exc:
        raise SystemExit(f"cannot read {path}: {exc}") from exc
    for item in data.split(b"\0"):
        if item.startswith(b"vermagic="):
            return item[len(b"vermagic="):].decode("ascii", errors="replace")
    raise SystemExit(f"missing vermagic in {path}")


def verify_build_vermagic(build: str) -> None:
    """Ensure both built modules match the verified target kernel vermagic."""
    profile = _active_profile()
    for name in ("n3_selinux_permissive.ko", "n3_selinux_enforcing.ko"):
        path = os.path.join(build, name)
        if not os.path.isfile(path):
            raise SystemExit(f"missing {path}, run n3_selinux_build.sh first")
        got = module_vermagic(path)
        if got != profile.vermagic:
            raise SystemExit(
                f"{path} vermagic {got!r} does not match target {profile.name} "
                f"({profile.vermagic!r}); rebuild with --target {profile.name}"
            )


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
    verify_build_vermagic(a.build)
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
    """Load the enforcing module from the host-verified image in the slice."""
    vs = vendor_slice_locate(a.serial)
    if not dmslice_is_installed(a.serial):
        raise SystemExit("dmslice not installed, run enable first")
    img = image_path(a.build)
    verify_build_vermagic(a.build)
    try:
        expected_sha = file_sha256(img)
    except OSError as exc:
        raise SystemExit(f"cannot read {img}: {exc}") from exc
    have, label = vendor_slice_read(vs)
    if label != IMAGE_LABEL:
        raise SystemExit("image not found in the vendor slice, run enable first")
    if have != expected_sha:
        raise SystemExit(f"vendor slice image does not match host-built {img}, "
                         "run enable to rewrite it")
    mode = module_load(vs, "n3_selinux_enforcing.ko")
    print("SELinux:", mode)
    if mode != "Enforcing":
        raise SystemExit("switch to enforcing did not take")


def cmd_restore(a) -> None:
    """Zero the slice if it holds our image, check it, and delete dmslice from /vendor.

    Always inspect the inactive vendor slot, even when dmslice is absent, so our
    persistent image and staged copy are cleaned up after a partial run. Mapping the
    slice needs dmslice, so when it is absent restore temporarily installs the
    host-built helper from --build and removes it again before returning. Foreign
    slice data is never written and fails closed.
    """
    had_dmslice = dmslice_is_installed(a.serial)
    if not had_dmslice:
        helper = os.path.join(a.build, "n3_selinux_dmslice")
        if not os.path.isfile(helper):
            try:
                vp.shell("rm", "-f", IMAGE_STAGE, serial=a.serial, check=False)
            except Exception:  # noqa: BLE001
                pass
            raise SystemExit(
                f"dmslice is not installed and {helper} is missing; "
                "pass --build with built artifacts so restore can inspect the vendor slice")
    active_error = None
    try:
        if not had_dmslice:
            dmslice_install(a.build, a.serial)
        vs = vendor_slice_locate(a.serial)
        have, label = vendor_slice_read(vs)
        if label == IMAGE_LABEL:
            vendor_slice_write("/dev/zero", vs)
            if vendor_slice_sha256(vs) != zeros_sha256(vs["size"]):
                raise SystemExit("vendor slice did not read back as zeros")
        elif have != zeros_sha256(vs["size"]):
            raise SystemExit("vendor slice holds unknown data, not touching it")
    except BaseException as exc:
        active_error = exc
        raise
    finally:
        # Remove dmslice whether it was pre-existing or installed temporarily, and
        # always clean any staged host image. /vendor is remounted read-only by main.
        # Best effort: run every cleanup step, then report a cleanup failure only
        # if the restore itself succeeded (never mask the original slice error).
        cleanup_errors = []
        try:
            mount_vendor_rw(a.serial)
        except BaseException as exc:  # noqa: BLE001
            cleanup_errors.append(exc)
        try:
            services_shell_run(f"rm -f {DMSLICE}")
        except BaseException as exc:  # noqa: BLE001
            cleanup_errors.append(exc)
        try:
            vp.shell("rm", "-f", IMAGE_STAGE, serial=a.serial, check=False)
        except BaseException as exc:  # noqa: BLE001
            cleanup_errors.append(exc)
        try:
            still_present = dmslice_is_installed(a.serial)
        except BaseException as exc:  # noqa: BLE001
            still_present = False
            cleanup_errors.append(exc)
        if still_present:
            cleanup_errors.append(SystemExit(f"could not delete {DMSLICE}"))
        if cleanup_errors:
            detail = "; ".join(str(e) for e in cleanup_errors)
            if active_error is None:
                raise SystemExit(f"restore cleanup failed: {detail}")
            print(f"WARNING: restore cleanup failed: {detail}", file=sys.stderr)
    if had_dmslice:
        print("restored: vendor slice zeroed and verified, dmslice removed")
    else:
        print("restored: vendor slice zeroed and verified, dmslice is not installed")


def main() -> None:
    ap = argparse.ArgumentParser(description="runtime SELinux mode switch for Goggles N3/G3")
    ap.add_argument("command", choices=["status", "enable", "disable", "restore"])
    ap.add_argument("--build", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "build"),
                    help="artifact directory")
    ap.add_argument("--serial", help="adb serial")
    ap.add_argument("--target", choices=list(tp.PROFILES),
                    help="explicit target profile; default: detect from device props")
    ap.add_argument("--yes", action="store_true", help="do not ask before the first write")
    ap.add_argument("--allow-lan", action="store_true",
                    help="accept the dji_services root shell listener binding ALL "
                         "interfaces at TCP 4444 (default: refuse — stock busybox nc "
                         "cannot bind loopback, so the listener is an unauthenticated "
                         "uid-0 shell reachable from every interface, including the "
                         "G3 WLAN when Wi-Fi is enabled)")
    a = ap.parse_args()
    profile = check_target(a.serial, a.target)
    if a.command in ("enable", "disable"):
        image_path(a.build)
        verify_build_vermagic(a.build)
    # Refuse the all-interfaces root listener before any listener or cleanup
    # step touches the device; --allow-lan accepts the exposure explicitly.
    spt.require_lan_consent(a.allow_lan)
    try:
        services_shell_start(a.serial, transport=profile.transport, allow_lan=a.allow_lan)
        {"status": cmd_status, "enable": cmd_enable, "disable": cmd_disable, "restore": cmd_restore}[a.command](a)
    finally:
        # Leave nothing behind, also on errors: no mapping, /vendor read-only, no shell.
        # Each step runs even if an earlier one fails.
        for step in (vendor_slice_unmap, lambda: mount_vendor_ro(a.serial),
                     lambda: services_shell_stop(a.serial, transport=profile.transport)):
            try:
                step()
            except Exception:  # noqa: BLE001
                pass


if __name__ == "__main__":
    main()
