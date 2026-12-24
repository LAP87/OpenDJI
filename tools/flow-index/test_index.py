"""Offline checks for source drift, field directions, and embedded data."""
from pathlib import Path
import json
import re
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build
from catalog import FILES


class FlowIndexTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.src = build.source_files(build.ROOT)
        cls.data = build.build()
        cls.rows = {x["id"]: x for x in cls.data["records"]}

    def test_graph_integrity(self):
        self.assertEqual(len(self.rows), len(self.data["records"]))
        for key, row in self.rows.items():
            self.assertRegex(key, r"^[a-z0-9_-]+$")
            self.assertTrue(row["sources"], key)
            self.assertTrue(row["related"], key)
            self.assertFalse(set(row["related"]) - self.rows.keys(), key)
            for ref in row["sources"]:
                path = build.ROOT / ref["file"]
                self.assertIn(ref["file"], FILES.values())
                self.assertGreater(ref["line"], 0)
                text = path.read_text(encoding="utf-8").splitlines()[ref["line"] - 1]
                self.assertEqual(text.strip()[:235], ref["excerpt"])

    def test_field_direction(self):
        out, inp, status, read = build.extract_contracts(self.src)
        self.assertEqual(set(out), set(inp))
        self.assertEqual(len(out), 32)
        self.assertEqual(set(read) - set(status), {"recording"})
        self.assertIn("frames", read)
        self.assertTrue(self.rows["status-recording"]["field"]["read"])
        self.assertFalse(self.rows["status-recording"]["field"]["write"])
        self.assertEqual(self.rows["status-frames"]["field"]["fixtures"], ["N3", "G3"])
        self.assertEqual(self.rows["status-frames"]["level"], "Kod")

    def test_review_gate(self):
        *_, written, _read = build.extract_contracts(self.src)
        with self.assertRaisesRegex(ValueError, "recording"):
            build.validate_gaps(self.src, dict(written, recording=12))
        for key in ["record-toggle", "open-gallery", "dvr_quality"]:
            changed = dict(self.src, sdr=self.src["sdr"] + [key])
            with self.assertRaisesRegex(ValueError, key):
                build.validate_gaps(changed, written)

    def test_changed_sources(self):
        original = self.src["menu"]
        cases = {"missing": [], "ambiguous": original + original}
        for name, lines in cases.items():
            with self.subTest(name=name), self.assertRaises(ValueError):
                build.locate(dict(self.src, menu=lines), "menu", '"record-toggle"')
        with tempfile.TemporaryDirectory() as tmp:
            for path in FILES.values():
                dest = Path(tmp) / path
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes((build.ROOT / path).read_bytes())
            am = Path(tmp) / FILES["menu"]
            am.write_bytes(b"\n" + am.read_bytes())
            changed = build.build(Path(tmp))
            self.assertNotEqual(changed["snapshot"], self.data["snapshot"])
            before = self.rows["record"]["sources"][0]["line"]
            after = next(r for r in changed["records"] if r["id"] == "record")
            self.assertEqual(after["sources"][0]["line"], before + 1)

    def test_queries(self):
        examples = {"record_toggle": "record", "Open gallery": "playback",
                    "am_picture_action": "presets", "picture-1.conf": "presets",
                    "BILDPROFIL": "presets", "INTERNAL": "card", "sdcard0": "card",
                    "recording": "status-recording", "dvr_quality": "conf-dvr_quality",
                    "Goggles 3": "g3", "återställningsbevis": "recovery"}
        for q, key in examples.items():
            with self.subTest(q=q):
                self.assertEqual(build.search(self.data, q)[0]["id"], key)
        self.assertEqual(build.search(self.data, "xyzzynothinghere"), [])

    def test_configuration_scope(self):
        modules = [r for r in self.rows.values() if r["area"] == "Mediemoduler"]
        self.assertEqual(len(modules), 21)
        self.assertEqual(sum(r["model"] == "N3" for r in modules), 11)
        self.assertEqual(sum(r["model"] == "G2" for r in modules), 10)
        self.assertTrue(all(r["level"] == "Konfiguration" for r in modules))
        self.assertEqual(self.rows["mount"]["level"], "Enhetsprov")
        self.assertEqual(self.rows["presets"]["level"], "Värdtest")
        self.assertIn("EXTERNAL0", self.rows["emmc"]["title"])

    def test_goggles_2_scope_and_search(self):
        rows = [r for r in self.rows.values() if r["model"] == "G2"]
        self.assertEqual(len(rows), 20)
        self.assertEqual(self.rows["analog-preview"]["level"], "Värdtest")
        self.assertTrue(self.rows["g2-analog"]["gap"])
        self.assertEqual(build.search(self.data, "Goggles 2")[0]["id"], "g2")
        self.assertEqual(build.search(self.data, "G2 sdcard0")[0]["id"], "g2-card")
        self.assertEqual(build.search(self.data, "19109 media_recorder")[0]["id"],
                         "g2-module-media_recorder")
        self.assertEqual(self.rows["g2-mount"]["level"], "Enhetsprov")
        self.assertEqual(self.rows["g2-record"]["level"], "Konfiguration")
        self.assertTrue(self.rows["g2-record"]["gap"])
        self.assertEqual(self.rows["g2-product"]["level"], "Dokument")
        self.assertNotIn("g2-module-mdc_server", self.rows)
        self.assertIn("module-mdc_server", self.rows)
        self.assertIn("supportable = ja", self.rows["g2-module-sysmode"]["steps"])
        self.assertIn("loadable = nej", self.rows["g2-module-media_editor"]["steps"])

    def test_goggles_2_observation(self):
        data = json.loads("\n".join(self.src["g2data"]))
        self.assertEqual(data["product"], "e3t_zv900")
        self.assertEqual(data["incremental"], "19109")
        self.assertIsNone(data["consumer_firmware"])
        self.assertTrue(data["sha256_verified_on_device"])
        self.assertEqual(len(data["sha256"]), 5)
        for digest in data["sha256"].values():
            self.assertRegex(digest, r"^[0-9a-f]{64}$")
        self.assertEqual(data["mount_size_kib"]["/mnt/media_rw/emulated"], 294656)
        self.assertIsNone(data["mount_size_kib"]["/mnt/media_rw/sdcard0"])
        self.assertIs(data["remote_playback"], False)
        self.assertIn("recorder_cfg.json/MediaRecorderList", data["missing"])
        self.assertEqual([v["root"] for v in data["volumes"] if v["master"]],
                         ["/mnt/media_rw/sdcard0"])
        self.assertEqual([f for f, changes in data["changed_fields_vs_baseline"].items()
                          if not changes], ["media_file2_setting.json"])
        for name, state in data["modules"].items():
            flag, enabled = next(iter(state.items()))
            entry = self.rows["g2-module-" + name]
            self.assertEqual(entry["steps"][-1], flag + (" = ja" if enabled else " = nej"))
            self.assertTrue(all(s["file"] == FILES["g2data"] for s in entry["sources"]))

    def test_repeatable_offline_output(self):
        outputs = build.outputs(self.data)
        self.assertEqual(outputs, build.outputs(build.build()))
        html = outputs["flow-index.html"]
        raw = re.search(r'<script type="application/json" id="data">(.*?)</script>', html)
        self.assertEqual(json.loads(raw[1]), json.loads(outputs["flow-index.json"]))
        self.assertNotIn("<script src=", html)
        # Source excerpts must never be able to close the data block.
        marked = build.outputs({"example": "</script>"})["flow-index.html"]
        self.assertIn(r"\u003c/script>", marked)


if __name__ == "__main__":
    unittest.main()
