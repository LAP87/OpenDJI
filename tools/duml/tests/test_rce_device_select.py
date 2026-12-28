"""Offline tests for the device-selection guard in exp_blackbox_rce.py.

Goggles, O4 air units and SDR receivers share USB 2ca3:0020 and the
factory-default serial, and UsbTransport.find() picks the first match — so
the script must refuse to open a transport when more than one DUML device
matches and no selector was given (review finding o4.md V-1).  Every case
injects a fake ``usb``/``usb.core`` module: no hardware, no pyusb needed.

Run from tools/duml:  python3 -m unittest discover -s tests -v
"""

import importlib.util
import os
import sys
import types
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "exp_blackbox_rce.py")


def _load_script():
    spec = importlib.util.spec_from_file_location("exp_blackbox_rce_select", SCRIPT)
    assert spec is not None and spec.loader is not None
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class _Ep:
    def __init__(self, addr):
        self.bEndpointAddress = addr


class _Iface:
    def __init__(self, number, eps):
        self.bInterfaceNumber = number
        self._eps = [_Ep(e) for e in eps]

    def __iter__(self):
        return iter(self._eps)


class _Dev:
    def __init__(self, product, bus=1, address=7, pid=0x0020, duml=True):
        self.idVendor = 0x2CA3
        self.idProduct = pid
        self.bus = bus
        self.address = address
        self._product = product
        self._duml = duml

    @property
    def product(self):
        if self._product is None:
            raise ValueError("no string descriptor")
        return self._product

    def get_active_configuration(self):
        ifaces = [_Iface(0, [0x01, 0x81])]
        if self._duml:
            ifaces.append(_Iface(4, [0x04, 0x85]))
        return ifaces


def _fake_usb(devs):
    usb = types.ModuleType("usb")
    core = types.ModuleType("usb.core")

    class USBError(Exception):
        pass

    core.USBError = USBError
    core.find = lambda **kw: list(devs)
    usb.core = core
    usb.util = types.ModuleType("usb.util")
    return {"usb": usb, "usb.core": core, "usb.util": usb.util}


class _UsbTestCase(unittest.TestCase):
    def setUp(self):
        self.mod = _load_script()
        self._saved = {k: sys.modules.get(k)
                       for k in ("usb", "usb.core", "usb.util")}
        self._saved_argv = sys.argv

    def tearDown(self):
        for k, v in self._saved.items():
            if v is None:
                sys.modules.pop(k, None)
            else:
                sys.modules[k] = v
        sys.argv = self._saved_argv

    def _install(self, devs):
        for k, v in _fake_usb(devs).items():
            sys.modules[k] = v


class GuardTest(_UsbTestCase):
    def test_refuses_multiple_duml_devices_without_selector(self):
        self._install([_Dev("DJI Goggles N3", address=7),
                       _Dev("O4-A1B2C3", address=9)])
        with self.assertRaises(SystemExit) as cm:
            self.mod.guard_device_selection(None, None, None)
        msg = str(cm.exception)
        self.assertIn("no device selector", msg)
        self.assertIn("--product-prefix", msg)
        self.assertIn("--bus", msg)
        self.assertIn("bus 1 addr 7", msg)
        self.assertIn("bus 1 addr 9", msg)

    def test_single_duml_device_passes(self):
        self._install([_Dev("DJI Goggles N3", address=7),
                       _Dev("DJI Mini 4 Pro", address=9, duml=False)])
        self.mod.guard_device_selection(None, None, None)  # must not raise

    def test_no_devices_passes(self):
        self._install([])
        self.mod.guard_device_selection(None, None, None)

    def test_product_prefix_disambiguates(self):
        self._install([_Dev("DJI Goggles N3", address=7),
                       _Dev("O4-A1B2C3", address=9)])
        self.mod.guard_device_selection("O4", None, None)  # exactly one O4

    def test_bus_addr_disambiguates(self):
        self._install([_Dev("DJI Goggles N3", bus=1, address=7),
                       _Dev("O4-A1B2C3", bus=2, address=9)])
        self.mod.guard_device_selection(None, 2, 9)

    def test_ambiguous_even_with_selector_refuses(self):
        self._install([_Dev("DJI Goggles N3", bus=1, address=7),
                       _Dev("DJI Goggles 3", bus=1, address=9)])
        with self.assertRaises(SystemExit) as cm:
            self.mod.guard_device_selection(None, 1, None)
        self.assertIn("ambiguous", str(cm.exception))

    def test_selector_matching_nothing_passes(self):
        # zero matches is find()'s job to report (TransportError), not a
        # wrong-device risk, so the guard stays silent
        self._install([_Dev("DJI Goggles N3", address=7)])
        self.mod.guard_device_selection("O4", None, None)

    def test_unreadable_product_descriptor_still_counts(self):
        # a device whose product string cannot be read must not silently
        # drop out of the ambiguity count when no prefix filter is used
        self._install([_Dev(None, address=7), _Dev("O4-A1B2C3", address=9)])
        with self.assertRaises(SystemExit):
            self.mod.guard_device_selection(None, None, None)


class _FakeTransport:
    def __enter__(self):
        return self

    def __exit__(self, *exc):
        return False


class MainWiringTest(_UsbTestCase):
    def _patch_find(self, calls):
        orig = self.mod.UsbTransport.find

        def fake_find(cls, **kwargs):
            calls.append(kwargs)
            return _FakeTransport()

        self.mod.UsbTransport.find = classmethod(fake_find)
        self.addCleanup(setattr, self.mod.UsbTransport, "find", orig)

    def test_main_passes_selectors_to_find(self):
        self._install([_Dev("O4-A1B2C3", bus=2, address=9)])
        calls = []
        self._patch_find(calls)
        sys.argv = ["exp_blackbox_rce.py", "--probe",
                    "--product-prefix", "O4", "--bus", "2", "--addr", "9"]
        rc = self.mod.main()
        self.assertEqual(rc, 0)
        self.assertEqual(len(calls), 1)
        self.assertEqual(calls[0].get("product_prefix"), "O4")
        self.assertEqual(calls[0].get("bus"), 2)
        self.assertEqual(calls[0].get("address"), 9)

    def test_main_defaults_pass_no_filters(self):
        self._install([_Dev("DJI Goggles N3", address=7)])
        calls = []
        self._patch_find(calls)
        sys.argv = ["exp_blackbox_rce.py", "--probe"]
        rc = self.mod.main()
        self.assertEqual(rc, 0)
        self.assertEqual(len(calls), 1)
        self.assertIsNone(calls[0].get("product_prefix"))
        self.assertIsNone(calls[0].get("bus"))
        self.assertIsNone(calls[0].get("address"))

    def test_main_refuses_multiple_devices_before_opening_transport(self):
        self._install([_Dev("DJI Goggles N3", address=7),
                       _Dev("O4-A1B2C3", address=9)])
        calls = []
        self._patch_find(calls)
        sys.argv = ["exp_blackbox_rce.py", "--probe"]
        with self.assertRaises(SystemExit):
            self.mod.main()
        self.assertEqual(calls, [])  # find() must never be reached


if __name__ == "__main__":
    unittest.main()
