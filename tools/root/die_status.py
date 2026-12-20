#!/usr/bin/env python3
"""die_status.py — read-only status reader for the Sparrow2 die (target 0x0e).

Decodes the die's read-only replies into human-readable state, using the
field semantics recovered from the factory script /system/bin/modem_info.sh
(artifacts/zv300-0900/root/bin/modem_info.sh) and live captures 2026-12-06:

  00/01  version reply: [status][len][name NUL-padded][extra...] — extra
         fields carry cp/ap version bytes; awk field 14 of the mb_ctrl text
         reply = mp_state (00=engineering, 80=factory, c0=product)
  09/45  channel/NF: b3-4 = NF (LE u16), b5 = band, b6 = bw
  09/a4  link flag (u16)
  09/55 0002  cp state (b3): 00 Idle 01 Pair 02 Connected 03 Loss 04 CP_ERR
         05 DSP_ERR 06 AMT 07 SEARCH 08 RANDOM_ACCESS 09 CP_HALT 0a L1C_ERR
  09/2c  TM protocol: payload 54 4d 19 <field> 00 00 00 00; field 0x05 =
         ASCII identity ("Sparrow"), field 0x06 = u32 flag (reply opcode 0x69)

Usage:
  python3 tools/root/die_status.py --selftest          # offline, recorded bytes
  python3 tools/root/die_status.py --send --yes        # live against N3/G3
  python3 tools/root/die_status.py --send --yes --transport 27
  python3 tools/root/die_status.py --send --yes --usb-port 3-2
  python3 tools/root/die_status.py --send --yes --product g3

Device selection is mandatory when several goggles devices are attached.

G3 1600 ADB composition note (live-observed): with ADB enabled, G3 exposes
only USB interfaces 0,1,2 (acm,adb) and hides the vendor MI4 DUML interface
(ff/43/01, endpoints 0x04/0x85). `--send` therefore cannot find/claim the DUML
transport in that composition (expected — not a tool failure). `--selftest`
works offline; use the stock composition / power-cycle if raw DUML is needed.
"""
from __future__ import annotations

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + "/duml")
sys.path.insert(0, os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "common"))

import adb_select  # noqa: E402
from duml.client import DumlClient      # noqa: E402
from duml.transport import UsbTransport  # noqa: E402

DIE = 0x0E
SRC = 0x2A

CP_STATES = {0x00: "Idle", 0x01: "Pair", 0x02: "Connected", 0x03: "Loss",
             0x04: "CP_ERR", 0x05: "DSP_ERR", 0x06: "AMT", 0x07: "Search",
             0x08: "RandomAccess", 0x09: "CP_HALT", 0x0A: "L1C_ERR"}
MP_STATES = {0x00: "engineering", 0x80: "factory", 0xC0: "product"}

# recorded live replies (2026-12-06, N3 fw 0900 / G3 fw 1400)
SELFTEST = {
    (0x00, 0x01): bytes.fromhex(
        "00007a763330305f676c7320726320566572240000580810005fff0300c0"),
    (0x09, 0x45): bytes.fromhex("0100022a030000000000"),
    (0x09, 0xA4): bytes.fromhex("0001"),
    (0x09, 0x55): bytes.fromhex("000107"),
    (0x09, 0x2C): bytes.fromhex(
        "544d1a05140000000000c9a853706172726f77000000000000000000"),
}


def decode_version(p: bytes) -> dict:
    out = {"raw": p.hex()}
    if len(p) >= 2:
        out["status"] = p[0]
        # die reply: [status][00] then NUL-padded printable name, then extra
        # (0xbc host uses [status][len][name]; the die uses a raw string)
        run = bytearray()
        for b in p[1:]:
            if 0x20 <= b < 0x7F:
                run.append(b)
            elif run:
                break
        out["name"] = run.decode("ascii", "replace")
        tail = p[1 + len(run) + 1:] if run else p[1:]
        out["extra"] = tail.hex()
        # mp_state per modem_info.sh. ADV24-B caveats: (1) tail[-1] maps to
        # awk field 14 only for the 30-byte reply form (two 16-byte dump
        # rows); the mapping is length-dependent — for a different reply
        # length recompute via field 14 (offset = 16 + 13 in the last dump
        # row's numbering). (2) 00/80 tail values have no live observation
        # (only 0xC0 recorded 2026-12-06); the whole mapping derives from
        # modem_info.sh strings, not from device behavior.
        if tail and tail[-1] in (0x80, 0xC0, 0x00):
            out["mp_state_guess"] = MP_STATES.get(tail[-1], hex(tail[-1]))
    return out


def decode_0945(p: bytes) -> dict:
    # observed live: 01 00 02 <chan> <band> 00…  (chan 0x2a = channel 42);
    # the LO/NF pair (f5 09 …) lives in the 09/21 reply (bytes 3-4), which
    # needs an active link
    if len(p) >= 5:
        return {"channel": p[3], "band": p[4], "raw": p.hex()}
    return {"raw": p.hex()}


def decode_09a4(p: bytes) -> dict:
    # observed: 00 00 = no link, 00 01 = link — flag is the last byte
    v = p[-1] if p else None
    return {"link": v, "raw": p.hex()}


def decode_0955_0002(p: bytes) -> dict:
    st = p[2] if len(p) > 2 else None
    return {"cp_state": st, "cp_state_str": CP_STATES.get(st, "?" if st is not None else None),
            "raw": p.hex()}


def decode_092c(p: bytes) -> dict:
    out = {"raw": p.hex()}
    if len(p) >= 12 and p[:2] == b"TM":
        out["reply_opcode"] = f"0x{p[2]:02x}"
        out["field"] = p[3]
        ln = int.from_bytes(p[4:8], "little")
        out["len"] = ln
        body = p[8:8 + ln]
        if out.get("reply_opcode") == "0x1a":
            run = bytearray()
            for b in body:
                if 0x20 <= b < 0x7F:
                    run.append(b)
                elif run:
                    break
            out["ascii"] = run.decode("ascii", "replace")
        elif out.get("reply_opcode") == "0x69" and len(body) >= 4:
            out["u32"] = int.from_bytes(body[:4], "little")
    return out


DECODERS = {
    (0x00, 0x01): decode_version,
    (0x09, 0x45): decode_0945,
    (0x09, 0xA4): decode_09a4,
    (0x09, 0x55): decode_0955_0002,
    (0x09, 0x2C): decode_092c,
}

QUERIES = [
    (0x00, 0x01, b"", "version"),
    (0x09, 0x45, b"", "channel/NF"),
    (0x09, 0xA4, b"", "link flag"),
    (0x09, 0x55, bytes.fromhex("0002"), "cp state"),
    (0x09, 0x2C, bytes.fromhex("544d1905" "00000000"), "TM identity f05"),
    (0x09, 0x2C, bytes.fromhex("544d1906" "00000000"), "TM field f06"),
]


def run(c, label_only=False):
    for cs, cid, payload, label in QUERIES:
        r = c.request(DIE, cs, cid, payload)
        if r is None:
            print(f"{label:16s} 09/.. -> timeout")
            continue
        dec = DECODERS.get((cs, cid), lambda p: {"raw": p.hex()})(r.payload)
        print(f"{label:16s} set=0x{cs:02x} id=0x{cid:02x} -> {dec}")


def selftest():
    ok = True
    v = decode_version(SELFTEST[(0x00, 0x01)])
    assert v["name"] == "zv300_gls rc Ver$", v
    c = decode_0955_0002(SELFTEST[(0x09, 0x55)])
    assert c["cp_state"] == 7 and c["cp_state_str"] == "Search", c
    t = decode_092c(SELFTEST[(0x09, 0x2C)])
    assert t["ascii"] == "Sparrow" and t["field"] == 5, t
    t6 = decode_092c(bytes.fromhex("544d69060400000001000000"))
    assert t6["u32"] == 1 and t6["reply_opcode"] == "0x69", t6
    ch = decode_0945(SELFTEST[(0x09, 0x45)])
    assert ch["channel"] == 0x2A and ch["band"] == 0x03, ch
    ln = decode_09a4(SELFTEST[(0x09, 0xA4)])
    assert ln["link"] == 1, ln
    v2 = decode_version(bytes.fromhex("00007a763930325f676c732072632056650017073c5725123c5fff0300c0"))
    assert v2["name"].startswith("zv902_gls"), v2  # G3 die variant
    print("selftest: OK (version name, cp state 7=Search, TM f05=Sparrow, NF, link)")
    return 0


def _usb_selectors(args) -> dict:
    sel = {"usb_port": args.usb_port, "product": args.product,
           "bus": None, "address": None, "serial_number": None}
    if args.bus_device:
        try:
            sel["bus"], sel["address"] = adb_select.parse_bus_device(args.bus_device)
        except ValueError as exc:
            sys.exit(f"bad --bus-device: {exc}")
    if args.transport or args.serial:
        entry = adb_select.lookup_adb_entry(
            transport=args.transport, serial=args.serial,
            usb_port=args.usb_port, product=args.product)
        if entry is None:
            if args.transport:
                sys.exit(f"could not resolve adb transport {args.transport} to "
                         "a USB device; pass --usb-port/--bus-device instead")
            sel["serial_number"] = args.serial
        else:
            if entry.usb and not sel["usb_port"]:
                sel["usb_port"] = entry.usb
            if not sel["usb_port"] and not sel["serial_number"]:
                sel["serial_number"] = entry.serial
            if args.product is None and not sel["usb_port"]:
                sel["product"] = entry.product or entry.device or None
    return sel


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__.splitlines()[0],
        epilog="G3 1600 with ADB enabled exposes only USB interfaces 0,1,2 "
               "(acm,adb): no MI4 DUML (ff/43/01) is present, so --send cannot "
               "reach the die in that composition (expected). Use --selftest "
               "offline, or the stock composition for raw DUML.")
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--send", action="store_true")
    ap.add_argument("--yes", action="store_true")
    ap.add_argument("--timeout", type=float, default=3.0)
    ap.add_argument("--transport", default=None, help="adb transport_id")
    ap.add_argument("--serial", default=None, help="adb/USB serial (unique only)")
    ap.add_argument("--usb-port", default=None, help="USB bus-port, e.g. 3-2")
    ap.add_argument("--bus-device", default=None, help="USB BUS:ADDR")
    ap.add_argument("--product", default=None, help="product filter (g3/zv902, n3/zv300)")
    args = ap.parse_args()
    if args.selftest:
        return selftest()
    if not (args.send and args.yes):
        print("== die_status dry run ==")
        for cs, cid, payload, label in QUERIES:
            print(f"  0x{SRC:04x} -> 0x{DIE:04x} set=0x{cs:02x} id=0x{cid:02x} "
                  f"payload={payload.hex() or '-'}  ({label})")
        if args.transport or args.serial or args.usb_port or args.product or args.bus_device:
            print(f"selection: transport={args.transport} "
                  f"serial={'SERIAL' if args.serial else None} "
                  f"usb_port={args.usb_port} bus_device={args.bus_device} "
                  f"product={args.product}")
        print("\nRe-run with --send --yes against the attached goggles.")
        return 0
    sel = _usb_selectors(args)
    try:
        t = UsbTransport.find(require_unique=True, **sel)
    except Exception as exc:
        sys.exit(f"die_status: {exc}")
    try:
        c = DumlClient(t, source=SRC, reply_timeout=args.timeout)
        run(c)
    finally:
        t.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
