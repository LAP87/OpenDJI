"""Host tests for the offline N3 telemetry parser (no device access)."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
FIELD = ROOT / "tools" / "field"
if str(FIELD) not in sys.path:
    sys.path.insert(0, str(FIELD))

import n3_telemetry as t  # noqa: E402


LIVE_OMC = {
    "start": "2\n", "time_interval": "50\n",
    "temp0": "62000\n", "temp1": "60667\n", "temp2": "60667\n",
    "temp3": "60667\n", "temp4": "59666\n",
    "voltage0": "504\n", "voltage1": "393\n", "voltage2": "806\n",
    "voltage3": "488\n", "voltage4": "485\n", "voltage5": "1740\n",
    "voltage6": "1297\n", "voltage7": "1288\n", "voltage8": "1038\n",
    "voltage9": "216\n", "voltage10": "193\n", "voltage11": "212\n",
}


class OmcTests(unittest.TestCase):
    def test_live_like_snapshot_units_and_mapping(self):
        p = t.parse_omc_snapshot(LIVE_OMC)
        self.assertTrue(p["monitor_running"])
        self.assertTrue(p["temperature_valid"])
        self.assertEqual(p["temperature_median_mc"], 60667)
        self.assertEqual(p["temperature_median_c"], 60.667)
        self.assertEqual(p["voltages_mv"][1], 393)
        self.assertEqual(p["decoded"]["battery_pack"]["pack_voltage_mv"], 8492.73)
        self.assertTrue(p["decoded"]["battery_pack"]["in_expected_range"])
        self.assertEqual(p["decoded"]["analog_key_voltage5"]["band"], "release")
        self.assertEqual(p["decoded"]["diopter"]["left_voltage7_mv"], 1288)
        self.assertEqual(p["decoded"]["diopter"]["right_voltage8_mv"], 1038)
        self.assertIn("voltage0", p["unmapped_rails"])
        self.assertNotIn("voltage1", p["unmapped_rails"])

    def test_stopped_monitor_is_not_valid_sample(self):
        p = t.parse_omc_snapshot({"start": "0", "time_interval": "50",
                                  "temp0": "62000", "voltage1": "393"})
        self.assertFalse(p["monitor_running"])
        self.assertFalse(p["temperature_valid"])
        self.assertIsNone(p["temperature_median_c"])
        self.assertEqual(p["status_reason"], "monitor_stopped")
        # Raw retained sysfs values stay visible but are not marked valid.
        self.assertEqual(p["voltages_mv"][1], 393)
        self.assertFalse(p["voltage_valid_flags"][1])
        self.assertEqual(p["decoded"], {})

    def test_missing_and_malformed_preserved(self):
        values = dict(LIVE_OMC)
        del values["temp4"]
        values["temp0"] = "N/A\n"
        values["voltage1"] = "bad\n"
        p = t.parse_omc_snapshot(values)
        self.assertIn("temp4", p["missing"])
        self.assertIn("temp0", p["invalid"])
        self.assertIn("voltage1", p["invalid"])
        self.assertIsNone(p["temperatures_mc"][0])
        self.assertIsNone(p["temperatures_mc"][4])
        self.assertFalse(p["temperature_valid_flags"][0])
        self.assertTrue(p["temperature_valid"])
        self.assertEqual(p["temperature_median_mc"], 60667)
        self.assertIsNone(p["voltages_mv"][1])
        self.assertFalse(p["voltage_valid_flags"][1])
        self.assertNotIn("battery_pack", p["decoded"])
        # Never a fabricated 42 C fallback.
        p2 = t.parse_omc_snapshot({"start": "2"})
        self.assertFalse(p2["temperature_valid"])
        self.assertIsNone(p2["temperature_median_c"])

    def test_analog_key_band_boundaries(self):
        cases = {
            0: "none", 350: "none", 351: "key0", 719: "key0", 720: "none",
            721: "key3", 999: "key3", 1000: "none", 1001: "key2",
            1349: "key2", 1350: "none", 1351: "key1", 1649: "key1",
            1650: "none", 1700: "none", 1701: "release", 1740: "release",
            1799: "release", 1800: "none",
        }
        for raw, band in cases.items():
            self.assertEqual(t._band_voltage5(raw), band, f"raw={raw}")

    def test_sample_age_and_freshness(self):
        p = t.parse_omc_snapshot(LIVE_OMC, read_mono_ns=1_000_000_000,
                                 now_mono_ns=1_500_000_000, max_age_ms=250)
        self.assertEqual(p["sample_age_ms"], 500.0)
        self.assertFalse(p["fresh"])
        p2 = t.parse_omc_snapshot(LIVE_OMC, read_mono_ns=1_000_000_000,
                                  now_mono_ns=1_100_000_000, max_age_ms=250)
        self.assertEqual(p2["sample_age_ms"], 100.0)
        self.assertTrue(p2["fresh"])
        p3 = t.parse_omc_snapshot(LIVE_OMC)
        self.assertIsNone(p3["sample_age_ms"])
        self.assertIsNone(p3["fresh"])


class BatteryPayloadTests(unittest.TestCase):
    def _raw(self):
        b = bytearray(0x2b)
        b[0] = 73
        b[1:3] = (8450).to_bytes(2, "little")
        b[5:7] = (4000).to_bytes(2, "little")
        b[8:10] = (12).to_bytes(2, "little")
        b[0x0e:0x10] = (-1234).to_bytes(2, "little", signed=True)
        b[0x20:0x22] = (285).to_bytes(2, "little", signed=True)
        b[0x27] = 1
        b[0x28:0x2a] = (3).to_bytes(2, "little")
        b[0x2a] = 0x41
        return bytes(b)

    def _combined(self):
        b = bytearray(0x22)
        b[1:5] = (8450).to_bytes(4, "little")
        b[5:9] = (-1234).to_bytes(4, "little", signed=True)
        b[0x11:0x13] = (285).to_bytes(2, "little", signed=True)
        b[0x14] = 73
        flags = (5 << 48) | (2 << 51) | (1 << 53) | (1 << 56) | 7
        b[0x15:0x1d] = flags.to_bytes(8, "little")
        b[0x20] = 2
        b[0x21] = 1
        return bytes(b)

    def test_raw_payload(self):
        p = t.parse_raw_battery(self._raw())
        self.assertTrue(p["valid"])
        self.assertEqual(p["real_soc_pct"], 73)
        self.assertEqual(p["voltage_mv"], 8450)
        self.assertEqual(p["full_capacity_raw"], 4000)
        self.assertEqual(p["battery_cycle_time_raw"], 12)
        self.assertEqual(p["current_ma"], -1234)
        self.assertEqual(p["temperature_decic"], 285)
        self.assertEqual(p["temperature_c"], 28.5)
        self.assertTrue(p["bat_in_pos"])
        self.assertEqual(p["authen_state"], 3)
        self.assertEqual(p["bat_on_charge"], 1)
        self.assertEqual(p["protection"], 0)
        self.assertEqual(p["pg_state"], 1)
        short = t.parse_raw_battery(self._raw()[:10])
        self.assertFalse(short["valid"])
        self.assertEqual(short["error"], "short_payload_expected_0x2b")

    def test_combined_payload_both_layouts(self):
        c = self._combined()
        p = t.parse_combined_battery(c)
        self.assertTrue(p["valid"])
        self.assertEqual(p["voltage_mv"], 8450)
        self.assertEqual(p["current_ma"], -1234)
        self.assertEqual(p["temperature_decic"], 285)
        self.assertEqual(p["soc_pct"], 73)
        self.assertEqual(p["soc_warning"], 5)
        self.assertEqual(p["tmp_warning_raw"], 2)
        self.assertEqual(p["present_state"], 1)
        self.assertEqual(p["has_soc_low"], 1)
        self.assertEqual(p["closed_reason_bits"], 7)
        self.assertEqual(p["charge_state"], 2)
        self.assertEqual(p["auth_type"], 1)
        self.assertIsNone(p["status"])
        p23 = t.parse_combined_battery(b"\x00" + c)
        self.assertTrue(p23["valid"])
        self.assertEqual(p23["status"], 0)
        self.assertEqual(p23["voltage_mv"], 8450)
        bad = t.parse_combined_battery(b"\x05" + c)
        self.assertFalse(bad["valid"])
        self.assertEqual(bad["status"], 5)
        self.assertEqual(bad["error"], "nonzero_status")
        short = t.parse_combined_battery(c[:10])
        self.assertFalse(short["valid"])
        self.assertEqual(short["error"], "short_payload_expected_0x22")


if __name__ == "__main__":
    unittest.main()
