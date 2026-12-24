#!/usr/bin/env python3
"""o4_identify.py — read-only identity and DUML surface probe for O4 air units.

Targets an O4 Air Unit / O4 Air Unit Pro by USB ``iProduct`` prefix (default
``O4``) so a connected goggles unit with the same 2ca3:0020 VID:PID and the
shared default serial is never selected by accident.

Read-only: enumerates USB, sends ``00/01`` get-version to the known air-side
host ids (optionally sweeps 0x00..0x7f), optionally pulls the identity XML
via ``00/4F`` chunks, and listens for the 1 Hz beacon. Sends no writes.

Usage:
  python3 tools/o4/o4_identify.py
  python3 tools/o4/o4_identify.py --sweep --timeout 0.2
  python3 tools/o4/o4_identify.py --xml --xml-out /tmp/o4-identity.xml
  python3 tools/o4/o4_identify.py --bus 1 --address 3
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sys
import time

import o4_common as c


def _print_usb() -> None:
    try:
        devices = c.enumerate_dji_usb()
    except RuntimeError as exc:
        print(f"[usb] {exc}", file=sys.stderr)
        return
    if not devices:
        print(f"[usb] no {c.VID_DJI:04x} devices on the bus", file=sys.stderr)
        return
    for d in devices:
        print(
            f"[usb] {d['vid']:04x}:{d['pid']:04x} bus {d['bus']} addr "
            f"{d['address']} product={d['product']!r} serial={d['serial']!r}"
        )
        for itf in d["interfaces"]:
            cls = "/".join(f"{x:02x}" for x in itf["class"])
            print(f"      if{itf['number']} class={cls} eps={','.join(itf['endpoints'])}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--product-prefix", default=c.O4_PRODUCT_PREFIX,
                    help="USB iProduct prefix (default 'O4')")
    ap.add_argument("--bus", type=int, default=None)
    ap.add_argument("--addr", type=int, default=None)
    ap.add_argument("--source", type=lambda s: int(s, 0), default=0x0A,
                    help="DUML source id (default 0x0A = pc)")
    ap.add_argument("--timeout", type=float, default=0.5,
                    help="per-request reply timeout in seconds")
    ap.add_argument("--sweep", action="store_true",
                    help="probe all host ids 0x00..0x7f")
    ap.add_argument("--xml", action="store_true",
                    help="pull identity XML via 00/4F from 0x1f/0x48 (read-only)")
    ap.add_argument("--xml-out", default=None,
                    help="write the identity XML to this path")
    ap.add_argument("--listen", type=float, default=0.0,
                    help="listen for device pushes for this many seconds")
    ap.add_argument("--json", action="store_true", help="machine-readable output")
    args = ap.parse_args()

    if not args.json:
        _print_usb()

    try:
        transport = c.open_transport(args.product_prefix, args.bus, args.addr)
    except Exception as exc:  # noqa: BLE001
        print(f"[identify] {exc}", file=sys.stderr)
        return 1

    from duml.client import DumlClient

    result: dict = {
        "vid": transport.dev.idVendor,
        "pid": transport.dev.idProduct,
        "bus": transport.dev.bus,
        "address": transport.dev.address,
        "product": "",
        "hosts": [],
    }
    try:
        result["product"] = transport.dev.product or ""
    except Exception:  # noqa: BLE001
        pass

    try:
        with transport as t:
            client = DumlClient(t, source=args.source, seq=0xE000,
                                reply_timeout=args.timeout, read_slice_ms=40)
            targets = (range(0x00, 0x80) if args.sweep
                       else sorted(c.O4_KNOWN_TARGETS))
            if not args.json:
                print(f"[identify] product={result['product']!r} "
                      f"bus={result['bus']} addr={result['address']} "
                      f"source=0x{args.source:02x}")
            for target in targets:
                if args.sweep:
                    label = c.O4_KNOWN_TARGETS.get(target, "")
                else:
                    label = c.O4_KNOWN_TARGETS[target]
                try:
                    reply, raw = client.get_version(target, timeout=args.timeout)
                except Exception as exc:  # noqa: BLE001
                    if not args.json:
                        print(f"  0x{target:02x} {label:<12} ERROR {exc}")
                    result["hosts"].append({
                        "target": f"0x{target:02x}", "label": label,
                        "error": str(exc),
                    })
                    continue
                ok = reply.ok
                text = str(reply)
                entry = {
                    "target": f"0x{target:02x}",
                    "label": label,
                    "status": f"{reply.status:02x}",
                    "name": reply.name,
                    "raw": raw.hex(),
                    "ok": ok,
                }
                result["hosts"].append(entry)
                if not args.json and (ok or raw):
                    print(f"  0x{target:02x} {label:<12} {text!r}"
                          + ("" if ok else f" raw={raw.hex()}"))

            if args.xml:
                xml_found = None
                for target in (0x1F, 0x48):
                    try:
                        xml = client.identity_xml(target, chunks=24,
                                                  chunk_delay=0.05)
                    except Exception as exc:  # noqa: BLE001
                        if not args.json:
                            print(f"[xml] 0x{target:02x} error: {exc}")
                        continue
                    if xml:
                        xml_found = (target, xml)
                        break
                if xml_found:
                    target, xml = xml_found
                    digest = hashlib.sha256(xml.encode()).hexdigest()
                    result["xml"] = {
                        "target": f"0x{target:02x}",
                        "bytes": len(xml.encode()),
                        "sha256": digest,
                    }
                    if not args.json:
                        print(f"[xml] 0x{target:02x} {len(xml.encode())} B "
                              f"sha256={digest}")
                    if args.xml_out:
                        with open(args.xml_out, "w", encoding="utf-8") as f:
                            f.write(xml)
                        if not args.json:
                            print(f"[xml] wrote {args.xml_out}")
                elif not args.json:
                    print("[xml] no identity XML returned from 0x1f/0x48")

            if args.listen > 0:
                pushes = client.drain(args.listen)
                result["pushes"] = [
                    {
                        "sender": f"{f.sender:02x}",
                        "receiver": f"{f.receiver:02x}",
                        "cmd_type": f"{f.cmd_type:02x}",
                        "set": f"{f.cmd_set:02x}",
                        "id": f"{f.cmd_id:02x}",
                        "bytes": len(f.payload),
                        "head": f.payload[:32].hex(),
                    }
                    for f in pushes
                ]
                if not args.json:
                    for f in pushes:
                        if f.cmd_type == 0x00:
                            text = f.payload.split(b"\x00", 1)[0].decode(
                                "ascii", "replace")
                            print(f"[push] {f.sender:02x}->{f.receiver:02x} "
                                  f"{f.cmd_set:02x}/{f.cmd_id:02x} "
                                  f"{f.payload[:64]!r} ({text!r})")
                        else:
                            print(f"[frame] {f.sender:02x}->{f.receiver:02x} "
                                  f"type={f.cmd_type:02x} "
                                  f"{f.cmd_set:02x}/{f.cmd_id:02x} "
                                  f"{len(f.payload)}B")
    except Exception as exc:  # noqa: BLE001
        print(f"[identify] transport error: {exc}", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
