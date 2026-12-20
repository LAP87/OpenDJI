#!/usr/bin/env python3
"""vendor_push.py — two-domain push to /vendor on the goggles (N3 fw 0900).

WHY this exists: `adb push` as root-adb (su) is a trap on N3. `su` can
`mount -o remount,rw /vendor` (labeledfs remount) but is subject to a
`neverallow` on writing `vendor_file` (plat_pub_versioned.cil:4993) — the push
fails (often silently) and nothing is installed. The only domain that can
create/overwrite flat `/vendor/*.so` files is `dji_services` (perma-root-hook
or dji_services-root-shell). So a push is a **two-domain procedure**:

  1. su        : mount -o remount,rw /vendor   (only su has filesystem remount)
  2. dji_services: write flat file to /vendor root via blackbox-RCE or the
                     perma-root hook (temp -> sync -> rename -> chmod 755)
  3. su        : md5sum verify against host, then mount -o remount,ro /vendor

Never write via su. Never `mkdir` in /vendor (dir create is denied from both
su and dji_services). Only flat files in /vendor root (or an already-existing
directory). Never /system, never direct block devices, never /vendor/etc.

G3 1400 / G3 1600 are explicitly refused. Correct G3 1600 SELinux picture:
`su` has no write rule on `vendor_file` (non-coredomain rule; `su` is also in
`vendor_file_open_violators`), while generic `allow dji_domain` rules DO let
`dji_services` write/create/rename flat `vendor_file` files and also give it
block_device r/w (`base_typeattr_87`) and system/shell data-file rw
(`base_typeattr_89`, no execute on data files). The blocker is transport, not
policy: the `dji_blackbox` 19/31 handler is closed by
`bb_misc_path_char_whitelist_check` on G3 1400/1600 and no other supported
`dji_services` exec sink exists. Also `adbd` has only dir search on
`system_data_file` (no write/create), so `adb push` to `/data/local/odji` or
`/data/dji` is denied; root `su` can stream base64 via `adb shell` there.
Use the supported non-/vendor path instead: `mods/host/install_mods.py` stages
loader/mods/state under `/data/local/odji` (`system_data_file`) via the root
shell for G3 1600.

Usage:
  python3 tools/root/vendor_push.py --probe
  python3 tools/root/vendor_push.py --push LOCAL /vendor/NAME.so --yes --i-own-this-device
  python3 tools/root/vendor_push.py --probe --transport 34
  python3 tools/root/vendor_push.py --probe --serial SERIAL --usb-port 3-1

Read-only --probe checks: adb root, /vendor mount source (raw mmcblk0p16, ro),
dji_services domain reachable (blackbox-RCE handler alive), no kill switches.

Safety: dry-run by default. Requires --yes --i-own-this-device to execute.
Never leaves /vendor rw over reboot. Written by OpenDJI (MIT).
"""
from __future__ import annotations

import argparse
import hashlib
import os
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, "tools", "duml"))
sys.path.insert(0, os.path.join(REPO, "tools", "common"))
import adb_select  # noqa: E402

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


def adb(*args, prefix=None, serial=None, check=True, timeout=30):
    base = list(prefix) if prefix else (["adb"] + (["-s", serial] if serial else []))
    cmd = base + list(args)
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    if check and r.returncode != 0:
        raise SystemExit(f"adb failed ({' '.join(cmd)}):\n{r.stdout}{r.stderr}")
    return r


def shell(prefix, *args, check=True, timeout=60):
    return adb("shell", *args, prefix=prefix, check=check, timeout=timeout)


def _device_props(prefix) -> tuple[str, str, str]:
    product = shell(prefix, "getprop ro.product.device", check=False).stdout.strip().lower()
    incr = shell(prefix, "getprop ro.build.version.incremental", check=False).stdout.strip()
    fp = shell(prefix, "getprop ro.build.fingerprint", check=False).stdout.strip()
    return product, incr, fp


def _is_g3(product: str, fp: str) -> bool:
    return "zv902" in product.lower() or "zv902" in fp.lower()


def rce_cmd(command, serial=None, timeout=60, prefix=None, usb_filters=None):
    """Run a command on the device inside dji_services via the blackbox RCE.

    Payload shape: 01 02 00 <len> <string> 00  ->  system("busybox df | grep <string>")
    We pass our command after `foo;` so injection is delimited; the client
    enforces a `foo;` prefix. Returns (rc, stdout, stderr).
    """
    from duml.client import DumlClient   # noqa: E402
    from duml.transport import UsbTransport  # noqa: E402

    full = f"foo;{command}"
    payload = bytes([0x01, 0x02, 0x00, len(full) & 0xFF]) + full.encode() + b"\x00"
    filters = dict(usb_filters or {})
    try:
        t = UsbTransport.find(require_unique=True, **filters)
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


def _usb_filters_from(selection, args) -> dict:
    filters = {}
    if args.bus_device:
        try:
            filters["bus"], filters["address"] = adb_select.parse_bus_device(args.bus_device)
        except ValueError as exc:
            raise SystemExit(f"bad --bus-device: {exc}")
    if args.usb_port:
        filters["usb_port"] = args.usb_port
    if args.product:
        filters["product"] = args.product
    explicit = any(getattr(args, k, None) for k in
                   ("transport", "serial", "usb_port", "product", "bus_device"))
    if selection is not None and explicit:
        if selection.entry.usb and not filters.get("usb_port"):
            filters["usb_port"] = selection.entry.usb
        if args.serial and not filters.get("usb_port") and not filters.get("product"):
            filters["serial_number"] = selection.entry.serial
    elif args.serial and not filters:
        filters["serial_number"] = args.serial
    return filters


def probe(prefix, usb_filters=None, args=None):
    """Read-only preconditions. Returns True if a push would be safe to attempt."""
    ok = True
    usb_filters = usb_filters or {}

    print("== vendor_push probe (read-only) ==")

    # 0. model/build and explicit G3 refusal
    product, incr, fp = _device_props(prefix)
    print(f"device:  product={product or '?'} build={incr or '?'}")
    if _is_g3(product, fp):
        print("FAIL: G3 (e3t_zv902) is not supported by vendor_push: su has no "
              "vendor_file write rule; dji_services policy allows flat "
              "vendor_file write via generic dji_domain (and block_device r/w), "
              "but the dji_blackbox 19/31 RCE is closed by the whitelist on G3 "
              "1400/1600 and no other dji_services command transport exists. "
              "Also adbd has only dir search on system_data_file, so adb push "
              "to /data/local/odji is denied.")
        print("      Supported G3 1600 path: python3 mods/host/install_mods.py "
              "--dev-root /data/local/odji --dev-state /data/local/odji "
              "--yes --i-own-this-device (su base64 shell streaming).")
        return False

    # 1. adb root?
    r = shell(prefix, "id", check=False)
    if "uid=0" not in r.stdout:
        print("FAIL: adb shell is not root (need root adb: G3=toolya, N3 fw0900=E420Z chain)")
        ok = False
    else:
        print("OK: adb root (uid=0)")

    # 2. /vendor mount: raw mmcblk0p16, ro, no dm-verity
    r = shell(prefix, "mount", check=False)
    vendor_lines = [l for l in r.stdout.splitlines() if " /vendor " in l]
    if not vendor_lines:
        print("FAIL: /vendor not mounted")
        ok = False
    else:
        line = vendor_lines[0]
        print(f"OK: /vendor mount: {line}")
        if "rw" in line.split("(")[0]:
            print("WARN: /vendor is currently rw — should be ro; remount ro before push")
            ok = False

    # 3. Blackbox RCE handler alive (dji_services reachable)
    rc, out, err = rce_cmd("id", timeout=10, prefix=prefix, usb_filters=usb_filters)
    if rc != 0:
        print(f"FAIL: blackbox RCE not reachable ({err}) — cannot write /vendor as dji_services")
        ok = False
    else:
        print(f"OK: blackbox RCE alive in dji_services -> '{out.strip()}'")

    # 4. Kill switches present? perma_off disables the boot hook (future boots
    # lose root adb); mute_ui_off only disables the mute UI — informational.
    r = shell(prefix, "ls /data/dji/perma_off /data/dji/mute_ui_off 2>/dev/null || true",
              check=False)
    if "perma_off" in r.stdout:
        print("WARN: /data/dji/perma_off present — boot hook disabled (root adb not persistent)")
        ok = False
    if "mute_ui_off" in r.stdout:
        print("INFO: /data/dji/mute_ui_off present — mute UI disabled (stock UI), does not block vendor push")
    if not r.stdout.strip():
        print("OK: no kill switches (/data/dji/perma_off, /data/dji/mute_ui_off absent)")

    # 5. dji_services domain reachable (su cannot write vendor_file)
    r = shell(prefix, "ls -Z /system/bin/dji_glasses 2>/dev/null || true", check=False)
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


def device_md5(prefix, remote_path):
    r = shell(prefix, "md5sum", remote_path, check=False)
    if r.returncode != 0 or not r.stdout.strip():
        return None
    return r.stdout.split()[0]


def push(local_path, remote_path, prefix, usb_filters=None):
    """Execute the two-domain push: su remount rw -> dji_services writes ->
    su verifies md5 -> su remount ro."""
    if not os.path.isfile(local_path):
        raise SystemExit(f"local file not found: {local_path}")
    product, incr, fp = _device_props(prefix)
    if _is_g3(product, fp):
        raise SystemExit(
            "refusing vendor_push on G3 (e3t_zv902): su cannot write "
            "vendor_file under SELinux; dji_services policy allows flat "
            "vendor_file write via generic dji_domain (and block_device r/w), "
            "but dji_blackbox 19/31 is closed on G3 1400/1600 and no other "
            "dji_services command transport exists. Use the supported "
            "/data/local/odji staging path via su base64 streaming: python3 "
            "mods/host/install_mods.py --dev-root /data/local/odji "
            "--dev-state /data/local/odji --yes --i-own-this-device"
        )
    local_md5 = host_md5(local_path)
    local_size = os.path.getsize(local_path)

    remote_path = remote_path.rstrip("/")
    if not remote_path.startswith("/vendor/"):
        raise SystemExit(f"remote path must be under /vendor/: {remote_path}")
    basename = os.path.basename(remote_path)
    if not basename:
        raise SystemExit("remote path must name a file (flat file in /vendor root)")

    # Stage in /data/dji (system_data_file): dji_services can read/write there
    # (the boot hook writes /data/dji/perma.log from dji_services). On G3 1600
    # adbd has only dir search on system_data_file, so adb push staging is
    # denied (the helper falls back to root su base64; G3 is refused above).
    stage = "/data/dji/.vendor_push_stage"
    print(f"1/5 staging {local_path} ({local_size} bytes) -> {stage}")
    pr = adb_select.adb_push_file(prefix, local_path, stage, mode="0644",
                                  timeout=120)
    if not pr.ok:
        raise SystemExit(f"stage push failed:\n{pr.stdout}{pr.stderr}")

    # 2. su: remount /vendor rw
    print("2/5 su: mount -o remount,rw /vendor")
    r = shell(prefix, "mount", "-o", "remount,rw", "/vendor", check=False)
    if r.returncode != 0:
        raise SystemExit(f"remount rw failed:\n{r.stdout}{r.stderr}")
    r = shell(prefix, "mount", check=False)
    vendor_line = next((l for l in r.stdout.splitlines() if " /vendor " in l), "")
    if "(rw" not in vendor_line:  # mount options are inside the parens: (rw,seclabel,...)
        raise SystemExit(f"/vendor did not remount rw (line: {vendor_line!r})")

    # 3. dji_services: copy stage -> /vendor/<name>.tmp, sync, mv -> final, chmod, sync
    print("3/5 dji_services: write flat file to /vendor root (temp->sync->rename->chmod->md5->sync->ro)")
    tmp = f"/vendor/.{basename}.vendor_push_tmp"
    # Blackbox RCE runs `busybox df | grep <string>` — we need cp/sync/mv/chmod/md5.
    # busybox applets available: cp, mv, sync, chmod, md5sum, rm. Build one shell line.
    script = (
        f"cp {stage} {tmp} && "
        f"sync && "
        f"mv {tmp} {remote_path} && "
        f"chmod 755 {remote_path} && "
        f"sync && "
        f"md5sum {remote_path} && "
        f"rm -f {stage}"
    )
    rc, out, err = rce_cmd(script, timeout=60, prefix=prefix,
                           usb_filters=usb_filters)
    if rc != 0:
        # best-effort cleanup: remount ro even on failure
        shell(prefix, "mount", "-o", "remount,ro", "/vendor", check=False)
        raise SystemExit(f"dji_services write failed ({err}):\n{out}")
    # NOTE: the RCE reply carries only the grep status byte, NOT the command's
    # stdout — verify the result via adb (su can read vendor_file) instead.
    shell(prefix, "rm", "-f", stage, check=False)
    device_md5_out = device_md5(prefix, remote_path)

    print(f"   device md5: {device_md5_out}  host md5: {local_md5}")
    if device_md5_out != local_md5:
        shell(prefix, "mount", "-o", "remount,ro", "/vendor", check=False)
        raise SystemExit(f"md5 mismatch! host={local_md5} device={device_md5_out} — aborting, /vendor left ro")

    # 4. su: verify + remount ro
    print("4/5 su: verify md5 + mount -o remount,ro /vendor")
    r = shell(prefix, "md5sum", remote_path, check=False)
    print(f"   verify: {r.stdout.strip()}")
    r = shell(prefix, "mount", "-o", "remount,ro", "/vendor", check=False)
    if r.returncode != 0:
        print("WARN: remount ro failed — /vendor may still be rw!")
    else:
        r = shell(prefix, "mount", check=False)
        if " /vendor " in r.stdout:
            print(f"OK: {r.stdout.strip()}")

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
    ap.add_argument("--serial", default=None, help="adb -s SERIAL (unique only)")
    ap.add_argument("--transport", default=None,
                    help="adb -t TRANSPORT_ID (required when serials collide)")
    ap.add_argument("--usb-port", default=None, help="USB bus-port, e.g. 3-1")
    ap.add_argument("--bus-device", default=None, help="USB BUS:ADDR")
    ap.add_argument("--product", default=None, help="product filter (n3/zv300, g3/zv902)")
    args = ap.parse_args()

    def resolve():
        try:
            sel = adb_select.select_adb(
                ["adb"], serial=args.serial, transport=args.transport,
                usb_port=args.usb_port, product=args.product)
        except adb_select.SelectionError as exc:
            raise SystemExit(f"device selection: {exc}")
        return sel, _usb_filters_from(sel, args)

    if args.probe:
        sel, usb_filters = resolve()
        print(f"selected: {sel.describe()}")
        return 0 if probe(sel.prefix, usb_filters, args) else 1

    if args.push:
        local, remote = args.push
        if not (args.yes and args.i_own_this_device):
            print(WARN)
            print("DRY RUN ONLY. Would push:")
            print(f"  {local}  ->  {remote}")
            print("Re-run with --yes --i-own-this-device to execute.")
            return 0
        print(WARN)
        sel, usb_filters = resolve()
        print(f"selected: {sel.describe()}")
        push(local, remote, sel.prefix, usb_filters)
        return 0

    ap.print_help()
    return 1


if __name__ == "__main__":
    sys.exit(main())
