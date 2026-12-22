"""Host tests for USB SuperSpeed descriptor parsing using the live N3 fixture."""
from __future__ import annotations

import hashlib
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
if str(ROOT / "field") not in sys.path:
    sys.path.insert(0, str(ROOT / "field"))

import usb_descriptor_parse as parser  # noqa: E402

FIXTURE = ROOT / "field" / "tests" / "fixtures" / "n3_2ca3_1020_descriptors.hex"


class LiveFixtureTests(unittest.TestCase):
    def setUp(self):
        text = FIXTURE.read_text(encoding="ascii")
        self.raw = bytes.fromhex("".join(text.split()))
        self.parsed = parser.parse_descriptors(self.raw)

    def test_fixture_identity(self):
        self.assertEqual(len(self.raw), 412)
        self.assertEqual(
            hashlib.sha256(self.raw).hexdigest(),
            "4c1087d8c520d3caffda118d4b00fe1619519feef7b500fce5602cf84b9a4e85",
        )

    def test_device_and_config(self):
        device = self.parsed["device"]
        self.assertEqual(device["idVendor"], "2ca3")
        self.assertEqual(device["idProduct"], "1020")
        self.assertEqual(device["bcdUSB"], "0310")
        self.assertEqual(device["bNumConfigurations"], 1)
        self.assertEqual(len(self.parsed["configs"]), 1)
        cfg = self.parsed["configs"][0]
        self.assertEqual(cfg["wTotalLength"], 394)
        self.assertEqual(cfg["bNumInterfaces"], 11)
        self.assertEqual(cfg["bConfigurationValue"], 1)
        self.assertEqual(len(cfg["interfaces"]), 11)

    def test_all_interfaces_and_endpoints(self):
        interfaces = [iface for cfg in self.parsed["configs"] for iface in cfg["interfaces"]]
        for iface in interfaces:
            self.assertEqual(iface["bInterfaceClass"], "0xff")
            self.assertEqual(iface["bInterfaceSubClass"], "0x43")
            self.assertEqual(iface["bInterfaceProtocol"], "0x01")
            self.assertEqual(iface["bNumEndpoints"], 2)
            self.assertEqual(len(iface["endpoints"]), 2)
            for ep in iface["endpoints"]:
                self.assertEqual(ep["transfer_type"], 2)  # bulk
                self.assertEqual(ep["bmAttributes"], "0x02")
                self.assertEqual(ep["wMaxPacketSize"], 1024)
                self.assertEqual(ep["bInterval"], 0)

    def test_interface_10_endpoint_pair(self):
        cfg = self.parsed["configs"][0]
        iface10 = cfg["interfaces"][10]
        self.assertEqual(iface10["bInterfaceNumber"], 10)
        self.assertEqual(
            [ep["bEndpointAddress"] for ep in iface10["endpoints"]],
            ["0x0b", "0x8b"],
        )
        self.assertEqual([ep["direction"] for ep in iface10["endpoints"]], ["out", "in"])

    def test_companions_advertise_no_streams(self):
        endpoints = [
            ep for cfg in self.parsed["configs"] for iface in cfg["interfaces"]
            for ep in iface["endpoints"]
        ]
        self.assertEqual(len(endpoints), 22)
        companions = [ep["superspeed_companion"] for ep in endpoints]
        self.assertEqual(len(companions), 22)
        for comp in companions:
            self.assertIsNotNone(comp)
            self.assertEqual(comp["bMaxBurst"], 0)
            self.assertEqual(comp["bmAttributes"], "0x00")
            self.assertEqual(comp["max_streams_exponent"], 0)
            self.assertEqual(comp["max_streams"], 0)
            self.assertEqual(comp["wBytesPerInterval"], 0)
        summary = self.parsed["summary"]
        self.assertEqual(summary["streams_capable_endpoints"], 0)
        self.assertEqual(summary["superspeed_companions"], 22)
        self.assertEqual(summary["bulk_endpoints"], 22)
        self.assertEqual(summary["max_packet_sizes"], [1024])

    def test_parser_rejects_truncated_descriptor(self):
        with self.assertRaises(ValueError):
            parser.parse_descriptors(b"\x12\x01\x00")
        with self.assertRaises(ValueError):
            parser.parse_descriptors(b"\x00\x01")


class SyntheticTests(unittest.TestCase):
    def test_stream_capable_companion_is_decoded(self):
        # device + config + interface + endpoint + companion with MaxStreams exponent 4 (16)
        blob = bytes([
            0x12, 0x01, 0x10, 0x03, 0xEF, 0x02, 0x01, 0x09, 0x03, 0x2C, 0x20, 0x10,
            0x04, 0x04, 0x01, 0x02, 0x03, 0x01,
            0x09, 0x02, 0x19, 0x00, 0x01, 0x01, 0x00, 0x80, 0x01,
            0x09, 0x04, 0x00, 0x00, 0x01, 0xFF, 0x43, 0x01, 0x00,
            0x07, 0x05, 0x81, 0x02, 0x00, 0x04, 0x00,
            0x06, 0x30, 0x0F, 0x04, 0x00, 0x00,
        ])
        parsed = parser.parse_descriptors(blob)
        ep = parsed["configs"][0]["interfaces"][0]["endpoints"][0]
        self.assertEqual(ep["wMaxPacketSize"], 1024)
        self.assertEqual(ep["superspeed_companion"]["max_streams"], 16)
        self.assertEqual(parsed["summary"]["streams_capable_endpoints"], 1)


if __name__ == "__main__":
    unittest.main()
