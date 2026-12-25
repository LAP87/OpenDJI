#!/usr/bin/env python3
"""vendor_push.py — two-domain push to /vendor on the goggles (N3/G3, fw 0900+).

WHY this exists: `adb push` as root-adb (su) is a trap on N3. `su` can
`mount -o remount,rw /vendor` (labeledfs remount) but is subject to a
`neverallow` on writing `vendor_file` (plat_pub_versioned.cil:4993) — the push
fails (often silently) and nothing is installed. The only domain that can
create/overwrite flat `/vendor/*.so` files is `dji_services` (perma-root-hook
or dji_services-root-shell). So a push is a **two-domain procedure**:

  1. su        : mount -o remount,rw /vendor   (only su has filesystem remount)
  2. dji_services: write flat file to /vendor root via the 19/31 blackbox
                     RCE (N3 0900) or the sys_perf hook shell (N3 1000+ /
                     G3), temp -> sync -> rename -> chmod 755; the staged
                     file is pushed through root-shell base64 when adb push
                     cannot write system_data_file
  3. su        : md5sum verify against host, then mount -o remount,ro /vendor

Never write via su. Never `mkdir` in /vendor (dir create is denied from both
su and dji_services). Only flat files in /vendor root (or an already-existing
directory). Never /system, never direct block devices, never /vendor/etc.

Usage:
  python3 tools/root/vendor_push.py --probe            # read-only: verify preconditions
  python3 tools/root/vendor_push.py --probe --transport sys_perf
  python3 tools/root/vendor_push.py --push LOCAL /vendor/NAME.so --yes --i-own-this-device
  python3 tools/root/vendor_push.py --push LOCAL /vendor/NAME.so --yes --i-own-this-device --serial SERIAL
  python3 tools/root/vendor_push.py --push LOCAL /vendor/NAME.so --yes --i-own-this-device --transport sys_perf

Read-only --probe checks: adb root, /vendor mount source (raw mmcblk0p16, ro),
dji_services transport reachable (19/31 RCE on 0900, or stock sys_perf hook
dirs on 1000+/G3), no kill switches. --transport auto tries 19/31 first and
falls back to sys_perf; DCS tar traversal is a root-entry path only, not a
vendor-file transport (no repo helper).

Safety: dry-run by default. Requires --yes --i-own-this-device to execute.
Never leaves /vendor rw over reboot. Written by OpenDJI (MIT).
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import os
import shlex
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, "tools", "duml"))

# Blackbox RCE: DUML target 0x5d, cmd_set 0x19, id 0x31 -> system("busybox df | grep %s")
# as uid 0 in dji_services. We reuse it to run arbitrary read-only + file commands
# guarded against /system/reboot/dd/flash.
BLACKBOX_TARGET = 0x5D
BLACKBOX_SET = 0x19
BLACKBOX_ID = 0x31

WARN = """\
*** WARNING ***
vendor_push writes files into /vendor on the goggles. /vendor is boot-critical
(its fstab mounts /data, /blackbox, /cache). A corrupt /vendor can bootloop with
no proven self-service restore. Follow the procedure exactly:
  flat file only  |  temp -> sync -> rename -> chmod 755 -> md5 -> sync -> ro
  never rw over reboot  |  never mkdir  |  never replace stock files
Use only on hardware you own. You accept all risk.
"""


def adb_cmd(serial):
    return ["adb"] + (["-s", serial] if serial else [])


def adb(*args, serial=None, check=True, timeout=30):
    cmd = adb_cmd(serial) + list(args)
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    if check and r.returncode != 0:
        raise SystemExit(f"adb failed ({' '.join(cmd)}):\n{r.stdout}{r.stderr}")
    return r


def shell(*args, serial=None, check=True, timeout=60):
    return adb("shell", *args, serial=serial, check=check, timeout=timeout)


RCE_MAX_CLIENT_BYTES = 254


def _rce_payload(command):
    """Encode the blackbox 19/31 payload, enforcing the 254-byte client limit."""
    full = f"foo;{command}"
    body = full.encode()
    if len(body) > RCE_MAX_CLIENT_BYTES:
        raise ValueError(
            f"RCE command too long ({len(body)} bytes; max {RCE_MAX_CLIENT_BYTES}): "
            f"{full[:60]}...")
    return bytes([0x01, 0x02, 0x00, len(body)]) + body + b"\x00"


def rce_cmd(command, serial=None, timeout=60):
    """Run a command on the device inside dji_services via the blackbox RCE.

    Payload shape: 01 02 00 <len> <string> 00  ->  system("busybox df | grep <string>")
    We pass our command after `foo;` so injection is delimited; the client
    enforces a `foo;` prefix. Returns (rc, stdout, stderr).
    """
    try:
        payload = _rce_payload(command)
    except ValueError as exc:
        return 2, "", str(exc)
    sys.path.insert(0, os.path.join(REPO, "tools", "duml"))
    from duml.client import DumlClient   # noqa: E402
    from duml.transport import UsbTransport  # noqa: E402
    try:
        t = UsbTransport.find()
    except Exception as exc:  # noqa: BLE001
        print(f"USB transport (RCE): {exc}", file=sys.stderr)
        return 4, "", str(exc)
    try:
        # blackbox 19/31 only answers sender 0x0a (see tools/duml/exp_blackbox_rce.py);
        # 0x2a times out.
        c = DumlClient(t, source=0x0A, reply_timeout=timeout)
        r = c.request(BLACKBOX_TARGET, BLACKBOX_SET, BLACKBOX_ID, payload)
        if r is None:
            return 5, "", "no reply (timeout)"
        return 0, r.payload.decode("latin-1", "replace"), ""
    finally:
        try:
            t.close()
        except Exception:
            pass


DEFAULT_STAGE_DIR = "/data/dji"
SYS_PERF_DIRS = ("/blackbox/system/sys_perf/0", "/blackbox/system/sys_perf/1",
                 "/blackbox/system/sys_perf/2", "/blackbox/system/sys_perf/3")


def _rce_available(serial=None):
    """True only when 19/31 answers the harmless id command with payload 00."""
    try:
        rc, out, err = rce_cmd("id", serial=serial, timeout=10)
    except Exception as exc:  # noqa: BLE001
        return False, f"19/31 probe failed: {exc}"
    if rc == 0 and out == "\x00":
        return True, "19/31 RCE alive in dji_services"
    detail = err or f"payload {out!r} (rc={rc})"
    if out == "\xe0":
        detail += " — handler closed/moved (fw 1000+ whitelist)"
    return False, f"19/31 RCE unavailable: {detail}"


def _sys_perf_ready(serial=None):
    """True when root adb can see all four sys_perf hook directories."""
    try:
        r = shell(
            "for d in " + " ".join(shlex.quote(d) for d in SYS_PERF_DIRS)
            + "; do test -d \"$d\" || exit 1; done; echo perf-dirs-ok",
            serial=serial, check=False)
    except Exception as exc:  # noqa: BLE001
        return False, f"sys_perf probe failed: {exc}"
    if r.returncode == 0 and "perf-dirs-ok" in r.stdout:
        return True, "sys_perf hook dirs present (root adb can arm hooks)"
    detail = (r.stderr or r.stdout or f"rc={r.returncode}").strip()
    return False, f"sys_perf hook dirs unavailable: {detail}"


def select_transport(transport="auto", serial=None):
    """Choose and verify a dji_services command transport before writes."""
    if transport not in ("auto", "rce", "sys_perf"):
        raise SystemExit(f"unknown transport {transport!r}; use auto|rce|sys_perf")
    if transport == "rce":
        rce_ok, rce_detail = _rce_available(serial)
        if not rce_ok:
            raise SystemExit(rce_detail)
        return "rce"
    if transport == "sys_perf":
        perf_ok, perf_detail = _sys_perf_ready(serial)
        if not perf_ok:
            raise SystemExit(perf_detail)
        return "sys_perf"
    rce_ok, rce_detail = _rce_available(serial)
    if rce_ok:
        return "rce"
    perf_ok, perf_detail = _sys_perf_ready(serial)
    if perf_ok:
        return "sys_perf"
    raise SystemExit(
        "no dji_services transport available: " + rce_detail + "; " + perf_detail)


def _run_services_script(script, transport, serial=None, timeout=60):
    """Run one shell line as dji_services; returns (rc, stdout, stderr)."""
    if transport == "rce":
        return rce_cmd(script, serial=serial, timeout=timeout)
    if transport != "sys_perf":
        raise SystemExit(f"unknown transport {transport!r}")
    import sys_perf_transport as spt  # lazy: sys_perf_transport imports this module
    host, port, fwd = spt.start_sys_perf_shell(serial=serial)
    try:
        rc, out = spt.run_shell_checked(host, port, script,
                                        idle=max(10.0, float(timeout)))
        return rc, out, ""
    except OSError as exc:
        return 4, "", str(exc)
    finally:
        try:
            spt.stop_remote_listener(host, port)
        except Exception:  # noqa: BLE001
            pass
        try:
            spt.cleanup_sys_perf_shell(fwd, serial=serial)
        except Exception:  # noqa: BLE001
            pass


def adb_push_file(local_path, remote_path, serial=None, timeout=120):
    """Push via adb, falling back to base64 over root `adb shell`.

    adbd cannot write system_data_file (/data/dji, /data/local/odji) on
    N3 1300/G3; the root adb shell can.
    """
    r = adb("push", str(local_path), remote_path, serial=serial, check=False,
            timeout=timeout)
    if r.returncode == 0:
        return "push"
    with open(local_path, "rb") as fh:
        encoded = base64.b64encode(fh.read()).decode("ascii")
    remote_dir = os.path.dirname(remote_path) or "/"
    cmd = adb_cmd(serial) + [
        "shell",
        f"mkdir -p {shlex.quote(remote_dir)} && base64 -d > {shlex.quote(remote_path)}",
    ]
    try:
        p = subprocess.run(cmd, input=encoded, capture_output=True, text=True,
                           timeout=timeout)
    except (OSError, subprocess.TimeoutExpired) as exc:
        raise SystemExit(f"stage push failed ({type(exc).__name__}: {exc})") from exc
    if p.returncode != 0:
        raise SystemExit(
            f"stage push failed (adb push denied, base64 fallback rc={p.returncode}):\n"
            f"{p.stdout}{p.stderr}")
    return "base64"


def _mount_options(line):
    """Parse mount(8) or /proc/mounts options into a set (fail-closed empty)."""
    line = (line or "").strip()
    if not line:
        return set()
    if "(" in line and line.endswith(")"):
        opts = line[line.rfind("(") + 1:-1]
    else:
        parts = line.split()
        opts = parts[3] if len(parts) >= 4 else ""
    return {o.strip() for o in opts.split(",") if o.strip()}


def _vendor_mount_line(serial=None):
    r = shell("mount", serial=serial, check=False)
    return next((l for l in r.stdout.splitlines() if " /vendor " in l), "")


def probe(serial=None, transport="auto"):
    """Read-only preconditions. Returns True if a push would be safe to attempt."""
    ok = True

    print("== vendor_push probe (read-only) ==")

    # 1. adb root?
    r = shell("id", serial=serial, check=False)
    if "uid=0" not in r.stdout:
        print("FAIL: adb shell is not root (need root adb: G3=toolya, N3 fw0900=E420Z chain, N3 1000+ DCS/sys_perf)")
        ok = False
    else:
        print("OK: adb root (uid=0)")

    # 2. /vendor mount: raw mmcblk0p16, ro, no dm-verity
    r = shell("mount", serial=serial, check=False)
    vendor_lines = [l for l in r.stdout.splitlines() if " /vendor " in l]
    if not vendor_lines:
        print("FAIL: /vendor not mounted")
        ok = False
    else:
        line = vendor_lines[0]
        print(f"OK: /vendor mount: {line}")
        opts = _mount_options(line)
        if "rw" in opts:
            print("WARN: /vendor is currently rw — should be ro; remount ro before push")
            ok = False

    # 3. dji_services transport: 19/31 RCE (0900) or sys_perf hook dirs (1000+/G3)
    build = shell("getprop ro.build.version.incremental", serial=serial,
                  check=False).stdout.strip()
    rce_ok, rce_detail = _rce_available(serial)
    perf_ok, perf_detail = _sys_perf_ready(serial)
    print(f"INFO: build={build or '?'} transport={transport}")
    print(("OK: " if rce_ok else "INFO: ") + rce_detail)
    print(("OK: " if perf_ok else "INFO: ") + perf_detail)
    if transport == "rce":
        if not rce_ok:
            print("FAIL: requested transport rce is unavailable")
            ok = False
        else:
            print("OK: selected transport rce")
    elif transport == "sys_perf":
        if not perf_ok:
            print("FAIL: requested transport sys_perf is unavailable")
            ok = False
        else:
            print("OK: selected transport sys_perf")
    elif rce_ok:
        print("OK: selected transport rce (auto; 19/31 open)")
    elif perf_ok:
        print("OK: selected transport sys_perf (auto; 19/31 closed/unreachable)")
    else:
        print("FAIL: no dji_services transport available (19/31 closed and "
              "sys_perf hook dirs unavailable) — cannot write /vendor")
        ok = False

    # 4. Kill switches present? perma_off disables the boot hook (future boots
    # lose root adb); mute_ui_off only disables the mute UI — informational.
    r = shell("ls /data/dji/perma_off /data/dji/mute_ui_off 2>/dev/null || true",
              serial=serial, check=False)
    if "perma_off" in r.stdout:
        print("WARN: /data/dji/perma_off present — boot hook disabled (root adb not persistent)")
        ok = False
    if "mute_ui_off" in r.stdout:
        print("INFO: /data/dji/mute_ui_off present — mute UI disabled (stock UI), does not block vendor push")
    if not r.stdout.strip():
        print("OK: no kill switches (/data/dji/perma_off, /data/dji/mute_ui_off absent)")

    # 5. dji_services domain reachable (su cannot write vendor_file)
    r = shell("ls -Z /system/bin/dji_glasses 2>/dev/null || true", serial=serial, check=False)
    print(f"INFO: dji_glasses context: {r.stdout.strip()}")

    if ok:
        print("\nRESULT: preconditions met — push is safe to attempt (--yes --i-own-this-device)")
    else:
        print("\nRESULT: preconditions NOT met — do NOT push yet")
    return ok


def host_md5(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def device_md5(remote_path, serial=None):
    r = shell("md5sum", remote_path, serial=serial, check=False)
    if r.returncode != 0 or not r.stdout.strip():
        return None
    return r.stdout.split()[0]


def push(local_path, remote_path, serial=None, transport="auto",
         stage_dir=DEFAULT_STAGE_DIR):
    """Execute the two-domain push: su remount rw -> dji_services writes ->
    su verifies md5 -> su remount ro."""
    if not os.path.isfile(local_path):
        raise SystemExit(f"local file not found: {local_path}")
    local_md5 = host_md5(local_path)
    local_size = os.path.getsize(local_path)

    remote_path = remote_path.rstrip("/")
    if not remote_path.startswith("/vendor/"):
        raise SystemExit(f"remote path must be under /vendor/: {remote_path}")
    basename = os.path.basename(remote_path)
    if not basename:
        raise SystemExit("remote path must name a file (flat file in /vendor root)")

    chosen = select_transport(transport, serial=serial)
    stage = os.path.join(stage_dir.rstrip("/") or "/", ".vendor_push_stage")
    tmp = f"/vendor/.{basename}.vendor_push_tmp"

    stage_pushed = False
    rw_active = False
    try:
        print(f"1/5 staging {local_path} ({local_size} bytes) -> {stage}")
        method = adb_push_file(local_path, stage, serial=serial, timeout=120)
        stage_pushed = True
        if method != "push":
            print(f"   staged via root-shell {method} (SELinux-safe fallback)")

        # 2. su: remount /vendor rw
        print("2/5 su: mount -o remount,rw /vendor")
        r = shell("mount", "-o", "remount,rw", "/vendor", serial=serial,
                  check=False)
        if r.returncode == 0:
            rw_active = True
        if r.returncode != 0:
            raise SystemExit(f"remount rw failed:\n{r.stdout}{r.stderr}")
        vendor_line = _vendor_mount_line(serial=serial)
        if "rw" not in _mount_options(vendor_line):
            raise SystemExit(
                f"/vendor did not remount rw (line: {vendor_line!r})")

        # 3. dji_services: copy stage -> /vendor/<name>.tmp, sync, mv -> final, chmod, sync
        print(f"3/5 dji_services ({chosen}): write flat file to /vendor root "
              "(temp->sync->rename->chmod->sync; md5 verified below)")
        # Keep the payload within the RCE 254-byte limit when chosen == rce;
        # md5 verification and stage cleanup happen over adb right below.
        script = (
            f"cp {stage} {tmp}&&"
            f"sync&&"
            f"mv {tmp} {remote_path}&&"
            f"chmod 755 {remote_path}&&"
            f"sync"
        )
        if chosen == "rce" and len(script.encode()) + 4 > RCE_MAX_CLIENT_BYTES:
            raise SystemExit(
                f"vendor push command too long for 19/31 RCE ({len(script)} B); "
                "use --transport sys_perf or shorter names")
        rc, out, err = _run_services_script(script, chosen, serial=serial,
                                             timeout=60)
        if rc != 0:
            raise SystemExit(
                f"dji_services write failed via {chosen} ({err}):\n{out}")
        # NOTE: the RCE reply carries only the grep status byte, NOT the
        # command's stdout — verify the result via adb (su can read
        # vendor_file) instead.
        device_md5_out = device_md5(remote_path, serial=serial)

        print(f"   device md5: {device_md5_out}  host md5: {local_md5}")
        if device_md5_out != local_md5:
            raise SystemExit(
                f"md5 mismatch! host={local_md5} device={device_md5_out} — "
                "aborting, /vendor left ro")

        # 4. su: verify + remount ro
        print("4/5 su: verify md5")
        r = shell("md5sum", remote_path, serial=serial, check=False)
        print(f"   verify: {r.stdout.strip()}")
    finally:
        if stage_pushed:
            shell("rm", "-f", stage, serial=serial, check=False)
        if rw_active:
            r = shell("mount", "-o", "remount,ro", "/vendor", serial=serial,
                      check=False)
            if r.returncode != 0:
                print("WARN: remount ro failed — /vendor may still be rw!")
            else:
                line = _vendor_mount_line(serial=serial)
                if "ro" not in _mount_options(line):
                    print(f"WARN: /vendor not verified ro: {line!r}")
                else:
                    print(f"OK: {line}")

    print("5/5 done: flat file installed in /vendor root, md5-verified, /vendor ro")
    return local_md5


def main():
    ap = argparse.ArgumentParser(description="Two-domain push to /vendor on the goggles.")
    ap.add_argument("--probe", action="store_true", help="read-only preconditions check")
    ap.add_argument("--push", nargs=2, metavar=("LOCAL", "REMOTE"),
                    help="push LOCAL file to REMOTE (/vendor/NAME.so)")
    ap.add_argument("--yes", action="store_true", help="actually execute the push")
    ap.add_argument("--i-own-this-device", action="store_true",
                    help="I own this device and accept all risk of modifying it")
    ap.add_argument("--serial", default=None, help="adb -s SERIAL")
    ap.add_argument("--transport", choices=["auto", "rce", "sys_perf"],
                    default="auto",
                    help="dji_services transport: auto tries 19/31 RCE (N3 0900) "
                         "then stock sys_perf hook shell (N3 1000+/G3)")
    ap.add_argument("--stage-dir", default=DEFAULT_STAGE_DIR,
                    help="device staging dir readable by su and dji_services "
                         f"(default {DEFAULT_STAGE_DIR})")
    args = ap.parse_args()

    if args.probe:
        return 0 if probe(args.serial, transport=args.transport) else 1

    if args.push:
        local, remote = args.push
        if not (args.yes and args.i_own_this_device):
            print(WARN)
            print("DRY RUN ONLY. Would push:")
            print(f"  {local}  ->  {remote}  (transport={args.transport}, "
                  f"stage-dir={args.stage_dir})")
            print("Re-run with --yes --i-own-this-device to execute.")
            return 0
        print(WARN)
        push(local, remote, serial=args.serial, transport=args.transport,
             stage_dir=args.stage_dir)
        return 0

    ap.print_help()
    return 1


if __name__ == "__main__":
    sys.exit(main())
