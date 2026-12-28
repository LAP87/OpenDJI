#!/usr/bin/env python3
"""Offline tests for deterministic device selection (tools/common/adb_select.py
and the selector wiring in tools/root/adb_enable.py).

N3 and G3 goggles can be attached at the same time and share the adb serial
987654321ABCDEF, so the tools must never pick the first device implicitly
(review finding g3.md C1; selection helpers ported from commit 14c6c36).
No hardware, no network, no real adb needed: the adb cases run against a
stub script in a temp dir and the pyusb cases inject a fake ``usb`` module.

Run from the repository root:
  python3 -m unittest discover -s tools/tests -p 'test_device_select.py' -v
"""
from __future__ import annotations

import importlib.util
import os
import sys
import tempfile
import textwrap
import types
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "tools" / "common"))
import adb_select  # noqa: E402

ADB_ENABLE = REPO / "tools" / "root" / "adb_enable.py"


def make_fake_adb(dirpath: Path, body: str) -> Path:
    p = dirpath / "adb"
    p.write_text("#!/usr/bin/env python3\n" + textwrap.dedent(body))
    p.chmod(0o755)
    return p


class AdbSelectTests(unittest.TestCase):
    def test_parse_and_selection_matrix(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                print("List of devices attached")
                print("SAME\\tdevice product:e3t_zv902 model:e3t_zv902 device:e3t_zv902 transport_id:27 usb:3-2")
                print("SAME\\tdevice product:e3t_zv300 model:e3t_zv300 device:e3t_zv300 transport_id:34 usb:3-1")
            """)
            entries = adb_select.parse_devices_l("List of devices attached\n"
                                                 "SAME device product:e3t_zv902 "
                                                 "transport_id:27 usb:3-2\n")
            self.assertEqual(entries[0].transport_id, "27")
            self.assertEqual(entries[0].usb, "3-2")
            with self.assertRaises(adb_select.SelectionError):
                adb_select.select_adb([str(stub)])
            sel = adb_select.select_adb([str(stub)], transport="27")
            self.assertEqual(sel.prefix, [str(stub), "-t", "27"])
            self.assertEqual(sel.product, "e3t_zv902")
            sel = adb_select.select_adb([str(stub)], product="g3")
            self.assertEqual(sel.prefix, [str(stub), "-t", "27"])
            sel = adb_select.select_adb([str(stub)], usb_port="3-1")
            self.assertEqual(sel.prefix, [str(stub), "-t", "34"])
            with self.assertRaises(adb_select.SelectionError):
                adb_select.select_adb([str(stub)], serial="SAME")
            with self.assertRaises(adb_select.SelectionError):
                adb_select.select_adb([str(stub)], product="e3t")

    def test_single_device_auto_select(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            stub = make_fake_adb(td, """
                print("List of devices attached")
                print("ABC\\tdevice product:e3t_zv902 transport_id:27 usb:3-2")
            """)
            sel = adb_select.select_adb([str(stub)])
            self.assertEqual(sel.serial, "ABC")
            self.assertEqual(sel.prefix, [str(stub), "-s", "ABC"])

    def test_push_base64_fallback(self):
        with tempfile.TemporaryDirectory() as td:
            td = Path(td)
            log = td / "shell.log"
            stub = make_fake_adb(td, f"""
                import sys
                args = sys.argv[1:]
                if args[0] == "push":
                    print("remote Permission denied", file=sys.stderr)
                    sys.exit(1)
                if args[0] == "shell":
                    data = sys.stdin.read()
                    open({str(log)!r}, "w").write(" ".join(args[1:]) + "\\n" + data)
                    sys.exit(0)
                sys.exit(2)
            """)
            src = td / "src.bin"
            src.write_bytes(b"hello\x00world")
            res = adb_select.adb_push_file([str(stub)], src,
                                           "/data/local/odji/x.bin",
                                           mode="0755")
            self.assertTrue(res.ok, res.stderr)
            self.assertEqual(res.method, "shell-base64")
            text = log.read_text()
            self.assertIn("base64 -d", text)
            self.assertIn("mv -f", text)
            self.assertIn("chmod 0755", text)

    def test_usb_selectors(self):
        class Dev:
            def __init__(self, bus, ports, prod, serial):
                self.bus = bus
                self.port_numbers = ports
                self.product = prod
                self.serial_number = serial
                self.address = 5
        devs = [Dev(3, (2,), "DJI Goggles 3", "SAME"),
                Dev(3, (1,), "DJI Goggles N3", "SAME")]
        self.assertEqual(len(adb_select.select_usb_devices(
            devs, usb_port="3-2")), 1)
        self.assertEqual(adb_select.usb_port_path(devs[0]), "3-2")
        self.assertEqual(len(adb_select.select_usb_devices(
            devs, product="g3")), 1)
        self.assertEqual(len(adb_select.select_usb_devices(
            devs, serial_number="SAME")), 2)
        self.assertEqual(adb_select.parse_bus_device("3:5"), (3, 5))


# ---------------------------------------------------------------------------
# adb_enable.py find_device() / _resolve_selectors() with a fake pyusb
# ---------------------------------------------------------------------------
def _load_adb_enable():
    spec = importlib.util.spec_from_file_location("adb_enable_under_test",
                                                  ADB_ENABLE)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class _Ep:
    def __init__(self, addr):
        self.bEndpointAddress = addr


class _Iface:
    def __init__(self, cls, sub, proto, number, eps):
        self.bInterfaceClass = cls
        self.bInterfaceSubClass = sub
        self.bInterfaceProtocol = proto
        self.bInterfaceNumber = number
        self._eps = [_Ep(e) for e in eps]

    def __iter__(self):
        return iter(self._eps)


class _Dev:
    def __init__(self, product, bus=3, address=5, ports=(2,),
                 serial="987654321ABCDEF", duml=True):
        self.idVendor = 0x2CA3
        self.idProduct = 0x0020
        self.bus = bus
        self.address = address
        self.port_numbers = ports
        self.serial_number = serial
        self._product = product
        self._duml = duml

    @property
    def product(self):
        return self._product

    def get_active_configuration(self):
        ifaces = [_Iface(0xFF, 0x42, 0x01, 3, [0x03, 0x83])]
        if self._duml:
            # the DUML pipe: ff/43/01 with bulk 0x04/0x85
            ifaces.append(_Iface(0xFF, 0x43, 0x01, 4, [0x04, 0x85]))
        return ifaces


def _fake_usb(devs):
    usb = types.ModuleType("usb")
    core = types.ModuleType("usb.core")
    core.find = lambda **kw: list(devs)
    usb.core = core
    usb.util = types.ModuleType("usb.util")
    return {"usb": usb, "usb.core": core, "usb.util": usb.util}


class AdbEnableSelectionTests(unittest.TestCase):
    def setUp(self):
        self.mod = _load_adb_enable()
        self._saved = {k: sys.modules.get(k)
                       for k in ("usb", "usb.core", "usb.util")}

    def tearDown(self):
        for k, v in self._saved.items():
            if v is None:
                sys.modules.pop(k, None)
            else:
                sys.modules[k] = v

    def _install(self, devs):
        for k, v in _fake_usb(devs).items():
            sys.modules[k] = v

    def test_refuses_multiple_duml_devices_without_selector(self):
        self._install([_Dev("DJI Goggles N3", ports=(1,), address=5),
                       _Dev("DJI Goggles 3", ports=(2,), address=9)])
        with self.assertRaises(SystemExit) as cm:
            self.mod.find_device()
        msg = str(cm.exception)
        self.assertIn("multiple DJI goggles DUML devices", msg)
        self.assertIn("--usb-port", msg)
        self.assertIn("--product", msg)

    def test_single_duml_device_auto_selects(self):
        self._install([_Dev("DJI Goggles N3", duml=True),
                       _Dev("DJI Mini 4 Pro", duml=False)])
        dev = self.mod.find_device()
        self.assertEqual(dev.product, "DJI Goggles N3")

    def test_product_selector_picks_g3(self):
        self._install([_Dev("DJI Goggles N3", ports=(1,), address=5),
                       _Dev("DJI Goggles 3", ports=(2,), address=9)])
        dev = self.mod.find_device({"product": "g3"})
        self.assertEqual(dev.product, "DJI Goggles 3")
        self.assertEqual(dev.address, 9)

    def test_bus_address_selector(self):
        self._install([_Dev("DJI Goggles N3", bus=3, address=5),
                       _Dev("DJI Goggles 3", bus=3, address=9)])
        dev = self.mod.find_device({"bus": 3, "address": 9})
        self.assertEqual(dev.address, 9)

    def test_usb_port_selector(self):
        self._install([_Dev("DJI Goggles N3", ports=(1,), address=5),
                       _Dev("DJI Goggles 3", ports=(2,), address=9)])
        dev = self.mod.find_device({"usb_port": "3-2"})
        self.assertEqual(dev.product, "DJI Goggles 3")

    def test_selector_matching_nothing_refuses(self):
        self._install([_Dev("DJI Goggles N3")])
        with self.assertRaises(SystemExit) as cm:
            self.mod.find_device({"product": "zv902"})
        self.assertIn("no DJI goggles device matches", str(cm.exception))

    def test_ambiguous_selector_refuses(self):
        self._install([_Dev("DJI Goggles N3", address=5),
                       _Dev("DJI Goggles 3", address=9)])
        with self.assertRaises(SystemExit) as cm:
            self.mod.find_device({"product": "goggles"})
        self.assertIn("ambiguous", str(cm.exception))

    def test_no_duml_device_refuses(self):
        self._install([_Dev("DJI Mini 4 Pro", duml=False)])
        with self.assertRaises(SystemExit) as cm:
            self.mod.find_device()
        self.assertIn("no DJI goggles", str(cm.exception))

    def test_resolve_selectors_parses_bus_device(self):
        args = types.SimpleNamespace(usb_port=None, product=None,
                                     bus_device="3:5", transport=None,
                                     serial=None)
        sel = self.mod._resolve_selectors(args)
        self.assertEqual(sel["bus"], 3)
        self.assertEqual(sel["address"], 5)

    def test_resolve_selectors_rejects_bad_bus_device(self):
        args = types.SimpleNamespace(usb_port=None, product=None,
                                     bus_device="nonsense", transport=None,
                                     serial=None)
        with self.assertRaises(SystemExit):
            self.mod._resolve_selectors(args)

    def test_resolve_selectors_passthrough(self):
        args = types.SimpleNamespace(usb_port="3-2", product="g3",
                                     bus_device=None, transport=None,
                                     serial=None)
        sel = self.mod._resolve_selectors(args)
        self.assertEqual(sel["usb_port"], "3-2")
        self.assertEqual(sel["product"], "g3")
        self.assertIsNone(sel["bus"])
        self.assertIsNone(sel["address"])


if __name__ == "__main__":
    unittest.main()
