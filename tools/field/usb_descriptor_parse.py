#!/usr/bin/env python3
"""Parse USB configuration descriptors and SuperSpeed endpoint companions.

Pure stdlib helper for the live N3 `2ca3:1020` sysfs descriptors
(`/sys/bus/usb/devices/2-1/descriptors`). Reports interface classes,
endpoint addresses, wMaxPacketSize and each SuperSpeed companion's
bMaxBurst/bmAttributes/MaxStreams so Bulk Streams support can be checked
from actual runtime descriptors instead of firmware fields.

Usage:
    python3 tools/field/usb_descriptor_parse.py --file descriptors.bin --pretty
    python3 tools/field/usb_descriptor_parse.py --hex-file descriptors.hex --pretty
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

USB_DT_DEVICE = 0x01
USB_DT_CONFIG = 0x02
USB_DT_INTERFACE = 0x04
USB_DT_ENDPOINT = 0x05
USB_DT_SS_EP_COMPANION = 0x30


def _le16(data: bytes, offset: int) -> int:
    return data[offset] | (data[offset + 1] << 8)


def _hex_byte(value: int) -> str:
    return f"0x{value:02x}"


def parse_descriptors(data: bytes) -> dict[str, Any]:
    """Parse a raw USB descriptor blob into device/config/interface/endpoint dicts."""
    device: dict[str, Any] | None = None
    configs: list[dict[str, Any]] = []
    current_config: dict[str, Any] | None = None
    current_interface: dict[str, Any] | None = None
    current_endpoint: dict[str, Any] | None = None

    pos = 0
    total = len(data)
    while pos < total:
        if pos + 2 > total:
            raise ValueError(f"truncated descriptor header at offset {pos}")
        length = data[pos]
        dtype = data[pos + 1]
        if length < 2:
            raise ValueError(f"invalid descriptor length {length} at offset {pos}")
        if pos + length > total:
            raise ValueError(
                f"descriptor type 0x{dtype:02x} length {length} exceeds data at offset {pos}"
            )
        raw = data[pos:pos + length]
        pos += length

        if dtype == USB_DT_DEVICE:
            if length < 18:
                raise ValueError("device descriptor shorter than 18 bytes")
            device = {
                "bcdUSB": f"{_le16(raw, 2):04x}",
                "bDeviceClass": _hex_byte(raw[4]),
                "bDeviceSubClass": _hex_byte(raw[5]),
                "bDeviceProtocol": _hex_byte(raw[6]),
                "bMaxPacketSize0": raw[7],
                "idVendor": f"{_le16(raw, 8):04x}",
                "idProduct": f"{_le16(raw, 10):04x}",
                "bcdDevice": f"{_le16(raw, 12):04x}",
                "iManufacturer": raw[14],
                "iProduct": raw[15],
                "iSerialNumber": raw[16],
                "bNumConfigurations": raw[17],
            }
            continue

        if dtype == USB_DT_CONFIG:
            if length < 9:
                raise ValueError("config descriptor shorter than 9 bytes")
            current_config = {
                "wTotalLength": _le16(raw, 2),
                "bNumInterfaces": raw[4],
                "bConfigurationValue": raw[5],
                "iConfiguration": raw[6],
                "bmAttributes": _hex_byte(raw[7]),
                "bMaxPower": raw[8],
                "interfaces": [],
            }
            configs.append(current_config)
            current_interface = None
            current_endpoint = None
            continue

        if dtype == USB_DT_INTERFACE:
            if length < 9:
                raise ValueError("interface descriptor shorter than 9 bytes")
            if current_config is None:
                raise ValueError("interface descriptor before configuration descriptor")
            current_interface = {
                "bInterfaceNumber": raw[2],
                "bAlternateSetting": raw[3],
                "bNumEndpoints": raw[4],
                "bInterfaceClass": _hex_byte(raw[5]),
                "bInterfaceSubClass": _hex_byte(raw[6]),
                "bInterfaceProtocol": _hex_byte(raw[7]),
                "iInterface": raw[8],
                "endpoints": [],
            }
            current_config["interfaces"].append(current_interface)
            current_endpoint = None
            continue

        if dtype == USB_DT_ENDPOINT:
            if length < 7:
                raise ValueError("endpoint descriptor shorter than 7 bytes")
            if current_interface is None:
                raise ValueError("endpoint descriptor before interface descriptor")
            address = raw[2]
            attrs = raw[3]
            max_packet_raw = _le16(raw, 4)
            current_endpoint = {
                "bEndpointAddress": _hex_byte(address),
                "direction": "in" if (address & 0x80) else "out",
                "endpoint_number": address & 0x0F,
                "bmAttributes": _hex_byte(attrs),
                "transfer_type": attrs & 0x03,
                "wMaxPacketSize": max_packet_raw & 0x07FF,
                "wMaxPacketSize_raw": _hex_byte(max_packet_raw) if max_packet_raw < 256 else f"0x{max_packet_raw:04x}",
                "bInterval": raw[6],
                "superspeed_companion": None,
            }
            current_interface["endpoints"].append(current_endpoint)
            continue

        if dtype == USB_DT_SS_EP_COMPANION:
            if length < 6:
                raise ValueError("SuperSpeed endpoint companion shorter than 6 bytes")
            if current_endpoint is None:
                raise ValueError("SuperSpeed companion before endpoint descriptor")
            burst_attrs = raw[3]
            max_streams_power = burst_attrs & 0x1F
            max_streams = (1 << max_streams_power) if max_streams_power else 0
            current_endpoint["superspeed_companion"] = {
                "bMaxBurst": raw[2],
                "bmAttributes": _hex_byte(burst_attrs),
                "max_streams_exponent": max_streams_power,
                "max_streams": max_streams,
                "wBytesPerInterval": _le16(raw, 4),
            }
            continue

        # Unknown/other descriptor types (strings, BOS, class-specific) are skipped.

    interfaces = [iface for config in configs for iface in config["interfaces"]]
    endpoints = [ep for iface in interfaces for ep in iface["endpoints"]]
    companions = [ep["superspeed_companion"] for ep in endpoints if ep["superspeed_companion"]]
    max_packet_sizes = sorted({ep["wMaxPacketSize"] for ep in endpoints})
    summary = {
        "interfaces": len(interfaces),
        "endpoints": len(endpoints),
        "superspeed_companions": len(companions),
        "streams_capable_endpoints": sum(1 for c in companions if c["max_streams"] > 0),
        "max_packet_sizes": max_packet_sizes,
        "bulk_endpoints": sum(1 for ep in endpoints if ep["transfer_type"] == 2),
    }
    return {"device": device, "configs": configs, "summary": summary}


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--file", help="raw descriptor binary file")
    group.add_argument("--hex-file", help="hex text file (whitespace ignored)")
    parser.add_argument("--pretty", action="store_true")
    args = parser.parse_args(argv)
    if args.file:
        data = Path(args.file).read_bytes()
    else:
        text = Path(args.hex_file).read_text(encoding="ascii")
        data = bytes.fromhex("".join(text.split()))
    parsed = parse_descriptors(data)
    print(json.dumps(parsed, indent=2 if args.pretty else None, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
