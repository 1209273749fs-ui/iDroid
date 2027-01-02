import contextlib
import io
from pathlib import Path
import runpy
import unittest


report = runpy.run_path(str(Path(__file__).parent / "tianmen" / "fence_report.py"))["report"]


class FenceReport(unittest.TestCase):
    trace = [
        "tmvk 3 1 1000 2000 3000 4000 5000 0 1 6000 1",
        "export_ns 5000", "signals 0 7000 4500 7500 8000 8500", "slots 0 0 1 0",
        "tmvk 3 0 9000 10000 11000 12000 13000 0 0 13100 0",
        "export_ns 13000", "signals 1 14000 14500 15000 16000 17000", "slots 1 0 2 1",
    ]

    def read(self, lines):
        with contextlib.redirect_stdout(io.StringIO()) as output:
            report(lines)
        return output.getvalue()

    def test_selective(self):
        result = self.read(self.trace)
        self.assertIn("first handoff_to_submit median_us 1", result)
        self.assertIn("first export_to_output median_us 3", result)
        self.assertIn("first external_before_internal 1", result)
        self.assertIn("reuse external_before_internal 0", result)
        self.assertIn("reuse 1 signalled 0 waited 0", result)

    def test_draw_boundary(self):
        draws = ["tmdraw 3 1500 1", "tmdraw 3 9500 0"]
        trace = draws[:1] + self.trace[:4] + ["tmprev 3 3000 4000"] + draws[1:] + self.trace[4:]
        self.assertIn("completed_before_release 1", self.read(trace))
        self.assertIn("gpu_samples 1 unobserved 1", self.read(trace))
        for record in ["tmprev 3 0 0", "tmprev 2 3 4", "tmprev 3 4 3"]:
            with self.assertRaises(ValueError):
                self.read(trace[:5] + [record] + trace[6:])
        for bad in ([], ["tmdraw 2 9500 0"], ["tmdraw 3 11000 1"]):
            with self.assertRaises(ValueError):
                self.read(self.trace + draws[:1] + bad)

    def test_first_render(self):
        parts = ["parts 0 20 900 2 3 4 5", "parts 1 0 60 1 2 3 4"]
        result = self.read(self.trace + parts)
        self.assertIn("first_join_us 20 first_render_submit_us 900", result)
        self.assertIn("later_render_submit_median_us 60", result)
        for invalid in [parts[:1], parts[::-1], parts[:1] + ["parts 1 0 -1 1 2 3 4"]]:
            with self.assertRaises(ValueError):
                self.read(self.trace + invalid)

    def test_clock_alignment(self):
        clocks = ["tmclock 100 200 102", "tmclock 100000000 100000100 100000002"]
        sample = ["tmfreq 0.01 0.02 230000000 0 4414000"]
        self.assertIn("median_hz 230000000", self.read(self.trace + clocks + sample))
        for bad in [clocks[:1], clocks[:1] + ["tmclock 100000000 102000000 100000002"],
                    clocks + ["tmcall 20 -1 2 1 1"]]:
            with self.assertRaises(ValueError):
                self.read(self.trace + bad + sample)

    def test_submit(self):
        trace = ["tmdraw 3 1500 1"] + self.trace[:4] + [
            "tmkernel 3 1200 1400", "tmprev 3 3000 4000", "tmdraw 3 9500 0",
            "tmcall 1300 5000 1 1 0",
        ] + self.trace[4:]
        self.assertIn("runtime_submits 1 max_call_us 5", self.read(trace))
        for bad in ["tmkernel 2 1200 1400", "tmkernel 3 1400 1200"]:
            with self.assertRaises(ValueError):
                self.read(trace[:5] + [bad] + trace[6:])

    def test_release_retries(self):
        self.assertIn("release_retries_completed 1", self.read(["tmretry 1 1"] + self.trace))
        for line in ["tmretry 1 0", "tmretry 9 1", "tmretry 1 2"]:
            with self.assertRaisesRegex(ValueError, "release rejected"):
                self.read([line] + self.trace)

    def test_recovery_rollover(self):
        recovery = runpy.run_path(str(Path(__file__).parent / "tianmen" / "fence_report.py"))["recovery"]
        lines = ["CLIENT=0", "HOST=0", "64 ack", "tmcache 22 6 6 16"] + ["tmretry 1 0"]*18
        for i in range(64):
            lines.extend([f"slots {i} 0 1 0", f"signals {i} 1 2 3 4 5"])
        with contextlib.redirect_stdout(io.StringIO()):
            recovery(lines, 4)
            waits = ["tmwait 1 1 200 300 2"] * 18
            recovery(lines + waits, 4)
        for bad in ["tmwait 1 0 200 300 2", "tmwait 1 1 200 300 -4", "tmwait 1 1 200 300 0"]:
            with self.assertRaises(ValueError):
                recovery(lines + waits[:-1] + [bad], 4)
        for bad in [lines[:-1], lines + ["tmretry 0 0"], lines + ["mismatch"], lines[1:],
                    lines[:3] + ["tmcache 22 6 5 16"] + lines[4:]]:
            with self.assertRaises(ValueError):
                recovery(bad, 4)

    def test_legacy(self):
        self.assertIn("frames 2", self.read([x for x in self.trace if not x.startswith("tmvk")]))

    def test_invalid(self):
        for index, replacement in [
            (0, ""), (0, self.trace[0][:-2]), (0, self.trace[0] + " 0"),
            (0, self.trace[0].replace("6000", "8000")),
            (0, self.trace[0].replace(" 1 6000", " -1 6000")),
            (4, self.trace[4].replace("3 0", "3 1")),
            (4, self.trace[4].replace("3 0", "4 1")),
            (7, "slots 1 1 1 1"),
        ]:
            lines = self.trace.copy()
            lines[index] = replacement
            with self.subTest(record=replacement), self.assertRaises(ValueError):
                self.read(lines)
