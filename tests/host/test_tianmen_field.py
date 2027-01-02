# SPDX-License-Identifier: GPL-3.0-or-later
import csv
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools/tianmen"
REPORT = TOOLS / "report.py"
WATCH = (TOOLS / "field_once.sh").read_text(encoding="utf8")
HEADER = WATCH.split("echo 'epoch,", 1)[1].split("'", 1)[0]
COLUMNS = ["epoch"] + HEADER.split(",")


class FieldTest(unittest.TestCase):
    def test_isolation(self):
        android = "{http://schemas.android.com/apk/res/android}"
        doc = ElementTree.parse(ROOT / "tianmen/AndroidManifest.xml")
        self.assertEqual([], doc.findall("uses-permission"))
        self.assertEqual([a.get(android + "name") for a in doc.findall("application/activity")
                          if a.get(android + "exported") == "true"], [".Gate"])
        self.assertEqual(doc.find("application").get(android+"allowBackup"), "false")
        self.assertNotIn("screencap", WATCH)
        self.assertNotIn("logcat", WATCH)
        self.assertIn("--receiver-registered-only -p dev.tianmen.duo.lab", WATCH)

    def test_report(self):
        self.assertEqual(len(COLUMNS), 30)
        with tempfile.TemporaryDirectory() as directory:
            data = Path(directory)/"field.csv"
            with data.open("w", newline="") as f:
                w = csv.DictWriter(f, COLUMNS, restval=0)
                w.writeheader()
                for t in (10, 20, 30, 90, 100, 110):
                    w.writerow(dict(uptime=t, epoch=10000+t, panel_pid=42, frames=50,
                                    current_uA=500000, voltage_uV=4000000, charging=int(t==20),
                                    hint_windows=4, worst_ms=t, partial=int(t==30), temp_dC=240))
                f.write("1,2,3")
            marks = Path(directory)/"marks.csv"
            marks.write_text("10090,90000,lag\n10090,90000,other\n10090,200000,lag\n", encoding="ascii")
            report = json.loads(subprocess.check_output(
                [sys.executable, str(REPORT), str(data), "--marks", str(marks)]))
            self.assertEqual(report["samples"], 6)
            self.assertEqual(report["incomplete_intervals"], 1)
            self.assertEqual(report["events"]["frames"], 250)
            self.assertEqual(report["gaps_over_25s"], 1)
            self.assertEqual(report["device_discharge_W"]["n"], 4)
            self.assertEqual(report["device_discharge_W"]["median"], 2)
            self.assertEqual(len(report["markers"]), 1)
            self.assertEqual(report["markers"][0]["preceding_90s"]["events"]["frames"], 150)

    def test_no_frames(self):
        r = runpy.run_path(str(REPORT))["summarize"]([])
        self.assertIsNone(r["device_discharge_W"])
        self.assertIsNone(r["interval_max_ms"])


if __name__ == "__main__":
    unittest.main()
