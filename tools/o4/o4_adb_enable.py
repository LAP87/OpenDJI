#!/usr/bin/env python3
"""o4_adb_enable.py — guarded session ADB activation for O4 Air Unit / Pro.

Uses the stock ``dji_blackbox`` ``19/31`` log-export command injection at
DUML dst ``0x1D`` (src ``0x0A``) to plant and run a small
``/data/dji/boot-adb.sh`` script. The script sets ``service.adb.root=1`` and
switches the USB composition to ``rndis,mass_storage,bulk,acm,adb``.

Scope from the merged findings:
  * verified on O4 Air Unit ``e3t_za530`` fw 01.00.0400 / build 29696 where
    ``19/31`` was unfiltered and answered src 0x0A (not 0x2A);
  * O4 Air Unit Pro is not yet verified — probe first; stop on e0/d6/d7;
  * runtime-only: the USB composition reverts on power cycle; the only
    persistent artifact is the inert /data/dji/boot-adb.sh.

Dry-run by default. Requires --send --yes to transmit. Only writes
/data/dji/boot-adb.sh; never touches /system, /vendor or block devices.
"""
from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
import time

import o4_common as c


def _probe(client, dst: int, timeout: float) -> bytes | None:
    reply = client.request(
        dst, c.BLACKBOX_SET, c.BLACKBOX_ID,
        c.build_blackbox_payload("foo"), timeout=timeout,
    )
    return None if reply is None else reply.payload


def _run_client_string(client, dst: int, text: str, timeout: float) -> bytes | None:
    reply = client.request(
        dst, c.BLACKBOX_SET, c.BLACKBOX_ID,
        c.build_blackbox_payload(text), timeout=timeout,
    )
    return None if reply is None else reply.payload


def _adb_devices() -> str | None:
    adb = shutil.which("adb")
    if not adb:
        return None
    try:
        r = subprocess.run([adb, "devices", "-l"], capture_output=True,
                           text=True, timeout=10, env=c.adb_env())
        return r.stdout.strip()
    except Exception:  # noqa: BLE001
        return None


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--send", action="store_true", help="actually transmit")
    ap.add_argument("--yes", action="store_true", help="owner confirmation")
    ap.add_argument("--probe-only", action="store_true",
                    help="send only the read-only 19/31 probe")
    ap.add_argument("--product-prefix", default=c.O4_PRODUCT_PREFIX,
                    help="USB iProduct prefix (default 'O4')")
    ap.add_argument("--bus", type=int, default=None)
    ap.add_argument("--addr", type=int, default=None)
    ap.add_argument("--src", type=lambda s: int(s, 0), default=c.BLACKBOX_SRC)
    ap.add_argument("--dst", type=lambda s: int(s, 0), default=c.BLACKBOX_DST_O4)
    ap.add_argument("--timeout", type=float, default=1.5)
    ap.add_argument("--wait", type=float, default=18.0,
                    help="seconds to wait for the ADB composition to return")
    args = ap.parse_args()

    write_text = c.write_boot_adb_client_string()
    if len(write_text.encode()) > 254:
        raise SystemExit("internal error: boot-adb write command exceeds DUML limit")

    if not args.send:
        print("DRY-RUN (add --send --yes to transmit)")
        print(f"  target: product prefix {args.product_prefix!r}, "
              f"src=0x{args.src:02x} dst=0x{args.dst:02x}")
        print(f"  1) probe 19/31 'foo' -> expect e8/00")
        if not args.probe_only:
            print(f"  2) plant /data/dji/boot-adb.sh ({len(write_text)}B):")
            print(f"     {write_text}")
            print(f"  3) verify: {c.verify_boot_adb_client_string()}")
            print(f"  4) run:    {c.run_boot_adb_client_string()}")
        print("  runtime-only; USB composition reverts on power cycle")
        return 0
    if not args.yes:
        print("refusing to transmit without --yes", file=sys.stderr)
        return 2

    try:
        transport = c.open_transport(args.product_prefix, args.bus, args.addr)
    except Exception as exc:  # noqa: BLE001
        print(f"[o4-adb] {exc}", file=sys.stderr)
        return 1

    from duml.client import DumlClient

    try:
        with transport as t:
            product = ""
            try:
                product = t.dev.product or ""
            except Exception:  # noqa: BLE001
                pass
            print(f"[o4-adb] {t.dev.idVendor:04x}:{t.dev.idProduct:04x} "
                  f"bus {t.dev.bus} addr {t.dev.address} product={product!r} "
                  f"src=0x{args.src:02x} dst=0x{args.dst:02x}")
            client = DumlClient(t, source=args.src, seq=0xE000,
                                reply_timeout=args.timeout,
                                read_slice_ms=40)

            probe = _probe(client, args.dst, args.timeout)
            print(f"  probe 19/31: {c.reply_tag(probe or b'')}")
            if not c.handler_alive(probe or b""):
                print("[o4-adb] handler did not prove shell execution; stopping "
                      "(e0 = wrong dst/build, d6 = filtered, d7 = busy)",
                      file=sys.stderr)
                return 2
            if args.probe_only:
                return 0

            reply = _run_client_string(client, args.dst, write_text, args.timeout)
            print(f"  plant script: {c.reply_tag(reply or b'')}")
            if c.reply_byte(reply or b"") not in (0x00, 0xE8):
                print("[o4-adb] script plant did not return 00/e8; stopping",
                      file=sys.stderr)
                return 2

            reply = _run_client_string(
                client, args.dst, c.verify_boot_adb_client_string(), args.timeout)
            print(f"  verify script: {c.reply_tag(reply or b'')}")
            if c.reply_byte(reply or b"") != 0x00:
                print("[o4-adb] script verification failed (file missing/empty); "
                      "stopping", file=sys.stderr)
                return 2

            print("  running script — USB/DUML will drop and re-enumerate")
            try:
                reply = _run_client_string(
                    client, args.dst, c.run_boot_adb_client_string(), args.timeout)
                print(f"  run script: {c.reply_tag(reply or b'')}")
            except Exception as exc:  # noqa: BLE001
                print(f"  run script: USB dropped as expected ({exc})")
    except Exception as exc:  # noqa: BLE001
        print(f"[o4-adb] transport error: {exc}", file=sys.stderr)
        return 1

    deadline = time.monotonic() + max(0.0, args.wait)
    while time.monotonic() < deadline:
        time.sleep(1.0)
    devices = _adb_devices()
    if devices is not None:
        print("[o4-adb] adb devices -l:")
        print(devices or "  (none)")
        if "device" in devices and "unauthorized" not in devices:
            print("[o4-adb] next: adb shell 'id; getprop sys.usb.state'")
    else:
        print("[o4-adb] adb binary not found; check host USB and run "
              "`adb devices -l` after the gadget re-enumerates")
    return 0


if __name__ == "__main__":
    sys.exit(main())
