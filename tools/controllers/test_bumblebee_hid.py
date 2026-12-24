#!/usr/bin/env python3
"""Host tests for the Bumblebee EdgeTX evdev parser / canonical mapper (Gate 0)."""
from __future__ import annotations

import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import bumblebee_hid as bh  # noqa: E402


SAMPLE = """\
[   14815.103270] EV_ABS       ABS_X                000003fb
[   14815.103270] EV_SYN       SYN_REPORT           00000000
[   14848.524245] EV_MSC       MSC_SCAN             00090001
[   14848.524245] EV_KEY       BTN_NORTH            DOWN
[   14848.708241] EV_KEY       BTN_NORTH            UP
[   14848.708241] EV_SYN       SYN_REPORT           00000000
[   14883.176260] EV_ABS       ABS_RZ               00000400
[   14883.508250] EV_ABS       ABS_RZ               00000800
"""


class TestParse(unittest.TestCase):
    def test_parse_abs_key_down_up(self):
        ev = bh.parse_getevent(SAMPLE)
        self.assertEqual(len(ev), 5)
        self.assertEqual(ev[0], bh.Event(14815.103270, "ABS", "ABS_X", 0x3FB))
        self.assertEqual(ev[1].kind, "KEY")
        self.assertEqual(ev[1].code, "BTN_NORTH")
        self.assertEqual(ev[1].value, 1)
        self.assertEqual(ev[2].value, 0)
        self.assertEqual(ev[4].value, 0x800)

    def test_parse_numeric_key(self):
        text = "[ 1.0] EV_KEY 0130 00000001\n"
        ev = bh.parse_getevent(text)
        self.assertEqual(ev[0].code, "BTN_GAMEPAD")
        self.assertEqual(ev[0].value, 1)

    def test_threshold_helpers(self):
        self.assertEqual(bh.normalize_centered(1024), 0.0)
        self.assertAlmostEqual(bh.normalize_centered(2048), 1.0)
        self.assertAlmostEqual(bh.normalize_centered(0), -1.0)
        self.assertEqual(bh.normalize_centered(1024 + 10), 0.0)  # deadband
        self.assertEqual(bh.normalize_throttle(0), 0.0)
        self.assertEqual(bh.normalize_throttle(2048), 1.0)
        self.assertEqual(bh.mode_from_raw(0), "NORMAL")
        self.assertEqual(bh.mode_from_raw(1024), "SPORT")
        self.assertEqual(bh.mode_from_raw(2048), "MANUAL")


class TestMapper(unittest.TestCase):
    def test_sticks_and_center(self):
        m = bh.BumblebeeMapper()
        self.assertEqual(m.raw, {})
        st = m.state(0.0)
        self.assertEqual((st.roll, st.pitch, st.throttle, st.yaw), (0.0, 0.0, 0.0, 0.0))
        m.feed(bh.Event(1.0, "ABS", "ABS_X", 2048))
        m.feed(bh.Event(1.0, "ABS", "ABS_Y", 0))
        m.feed(bh.Event(1.0, "ABS", "ABS_Z", 1024))
        m.feed(bh.Event(1.0, "ABS", "ABS_RX", 0))
        st = m.state(1.0)
        self.assertAlmostEqual(st.roll, 1.0)
        self.assertAlmostEqual(st.pitch, -1.0)
        self.assertAlmostEqual(st.throttle, 0.5)
        self.assertAlmostEqual(st.yaw, -1.0)

    def test_deadband_and_inversion(self):
        m = bh.BumblebeeMapper(deadband=0.05, invert_pitch=True, invert_throttle=True)
        m.feed(bh.Event(1.0, "ABS", "ABS_X", 1040))  # 16/1024 = 0.0156 < 5%
        m.feed(bh.Event(1.0, "ABS", "ABS_Y", 2048))
        m.feed(bh.Event(1.0, "ABS", "ABS_Z", 0))
        st = m.state(1.0)
        self.assertEqual(st.roll, 0.0)
        self.assertAlmostEqual(st.pitch, -1.0)
        self.assertAlmostEqual(st.throttle, 1.0)

    def test_mode_debounce(self):
        d = bh.ModeDebouncer(debounce_ms=80)
        self.assertEqual(d.update(0, 0), "NORMAL")
        self.assertEqual(d.update(2048, 10), "NORMAL")
        self.assertEqual(d.update(2048, 80), "NORMAL")  # 70ms < 80
        self.assertEqual(d.update(2048, 90), "MANUAL")  # 80ms elapsed
        # bounce back before debounce should not switch stable
        self.assertEqual(d.update(0, 100), "MANUAL")
        self.assertEqual(d.update(2048, 120), "MANUAL")
        self.assertEqual(d.update(0, 150), "MANUAL")
        self.assertEqual(d.update(0, 231), "NORMAL")

    def test_three_pos_mode_sequence(self):
        m = bh.BumblebeeMapper(mode_debounce_ms=0)
        states = []
        for i, raw in enumerate((0, 1024, 2048, 1024, 0)):
            st = m.feed(bh.Event(float(i), "ABS", "ABS_RZ", raw))
            states.append(st.mode)
        self.assertEqual(states, ["NORMAL", "SPORT", "MANUAL", "SPORT", "NORMAL"])

    def test_buttons_and_channel_map(self):
        m = bh.BumblebeeMapper()
        self.assertIsNone(m.feed(bh.Event(1.0, "KEY", "BTN_NORTH", 1)))
        self.assertEqual(m.buttons, {"BTN_NORTH"})
        self.assertIsNone(m.feed(bh.Event(1.1, "KEY", "BTN_NORTH", 0)))
        self.assertEqual(m.buttons, set())
        self.assertEqual(bh.BUTTON_CHANNEL["BTN_GAMEPAD"], 9)
        self.assertEqual(bh.BUTTON_CHANNEL["BTN_NORTH"], 12)
        self.assertEqual(bh.BUTTON_CHANNEL["BTN_TRIGGER_HAPPY8"], 32)
        for i, name in enumerate(bh.BUTTON_NAMES):
            self.assertEqual(bh.BUTTON_CHANNEL[name], 9 + i)

    def test_arm_switch_ch5(self):
        m = bh.BumblebeeMapper(arm_threshold=1024)
        self.assertFalse(m.state(0.0).arm_switch)
        st = m.feed(bh.Event(1.0, "ABS", "ABS_RY", 2048))
        self.assertTrue(st.arm_switch)
        st = m.feed(bh.Event(2.0, "ABS", "ABS_RY", 0))
        self.assertFalse(st.arm_switch)

    def test_replay_changes_and_summary(self):
        ev = bh.parse_getevent(SAMPLE)
        changes = bh.replay(ev, only_changes=True)
        self.assertTrue(changes)
        self.assertEqual(changes[-1][1].buttons, set())
        s = bh.summarize(ev)
        self.assertEqual(s["events"], 5)
        self.assertEqual(s["axes"]["ABS_X"]["min"], 0x3FB)
        self.assertEqual(s["keys"]["BTN_NORTH"]["downs"], 1)
        self.assertEqual(s["keys"]["BTN_NORTH"]["channel"], 12)


if __name__ == "__main__":
    unittest.main()
