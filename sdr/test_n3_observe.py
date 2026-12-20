import unittest

from n3_field_trace import analyze
from n3_observe import CONFIG, RADIO, VIEW, parse, summarize

HEADER = "epoch,field,canvas_us,returned_us,rc"


def sample(t, n):
    radio = dict.fromkeys(RADIO + CONFIG, 0)
    radio.update(frames=n, st_published=50, st_shed=2, signal_db=-50, stream=1, link=1, tune_error=0)
    view = dict.fromkeys(VIEW, 0)
    view.update(returns_total=n, el_ms=1000, presented=50, plane_active=1)
    def lines(data):
        return "".join(f"{k}={v}\n" for k, v in data.items())
    return f"@ {t}\n{lines(radio)}+viewer\n{lines(view)}"


class ObserveTests(unittest.TestCase):
    def setUp(self):
        self.log = "build=test\nversion=test\n" + "".join(
            sample(i/2, n) for i, n in enumerate((0, 50, 50, 100))) + "END\n"

    def test_repeated_snapshot(self):
        result = summarize(parse(self.log)[1])
        self.assertEqual((result["viewer_fps"], result["presented"], result["st_shed"]), (50, 100, 4))

    def test_invalid_run(self):
        for log in (self.log[:-5], self.log.replace("@ 1.5", "@ 5.0"),
                    self.log.replace("st_published=50", "st_published=5"), self.log.replace("link=1", "link=0"),
                    self.log.replace("frames=100", "frames=0"),
                    self.log.replace("standard=0", "standard=2", 1)):
            with self.assertRaises(ValueError):
                summarize(parse(log)[1])

    def test_wrap_failure_repeat_and_epoch(self):
        r = analyze([HEADER, "1,4294967295,4294967293,4294967294,0",
                     "1,1,4294967295,5,-1", "1,1,5,8,0", "2,10,9,18000,0"])
        self.assertEqual((r["epochs"], r["distinct_ids"], r["skipped_ids"],
                          r["repeated_ids"], r["failed"], r["max_gap_us"],
                          r["older_than_ntsc_period"]), (2, 3, 1, 1, 1, 7, 1))

    def test_reject_backwards_ids(self):
        with self.assertRaises(ValueError):
            analyze([HEADER, "1,8,5,6,0", "1,7,9,10,0"])


if __name__ == "__main__":
    unittest.main()
