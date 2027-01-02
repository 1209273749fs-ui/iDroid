import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class FieldMask(unittest.TestCase):
    def test_intervals(self):
        with tempfile.TemporaryDirectory() as folder:
            csv = Path(folder)/"input.csv"
            marks = Path(folder)/"marks"
            marks.write_text("0,10000,lag\n0,140000,display\n0,300000,lag\n")
            header = (ROOT/"tools/tianmen/field_once.sh").read_text(encoding="utf8").split("echo 'epoch,")[1].split("'")[0]
            def report(epochs, lo, hi):
                csv.write_text("epoch,"+header+"\n"+"".join(
                    f"{i},{i}"+",0"*28+"\n" for i in epochs))
                return json.loads(subprocess.check_output([
                    sys.executable, ROOT/"tools/tianmen/report.py",csv,
                    "--marks",marks,"--exclude",str(lo),str(hi)]))
            result = report(range(0,301,10),100,140)
            self.assertEqual(result["gaps_over_25s"],0)
            self.assertEqual(result["clean_coverage_s"],210)
            self.assertEqual([m["status"] for m in result["markers"]],
                             ["insufficient","excluded","ok"])
            self.assertEqual(report([0,10,90,100],25,50)["gaps_over_25s"],1)
            self.assertEqual(report([0,10,20],0,20)["markers"][0]["status"],"excluded")
