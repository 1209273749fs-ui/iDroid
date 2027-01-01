# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline fixtures, no phone needed."""
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cc_alloc import report


class AllocationTest(unittest.TestCase):
    contacts = "".join(f"touch path: ms={i} x\n" for i in range(10, 22))
    events = ("m2v-alloc 1 13000 2500 1024 1\n"
              "m2v-alloc 0 13500 2500 67108864 2\n"
              "m2v-alloc 2 11900 400 2048 0")

    def test_overlap(self):
        result = report(self.events, self.contacts, True)
        self.assertEqual(result["release"], dict(span_us=1000, demand_us=1000,
                                                  maker_us=1000, concurrent_us=1000))
        a, b, *rest = result["wall"]
        self.assertEqual(a, dict(span_us=2000, demand_us=1500, maker_us=1000, concurrent_us=1000))
        self.assertEqual(b, dict(span_us=2000, demand_us=1000, maker_us=1500, concurrent_us=1000))
        self.assertFalse(any(x["maker_us"] or x["demand_us"] for x in rest))
        self.assertEqual(result["by_gesture"]["1:image"]["overlap_us"], 400)

    def test_reject_bad_records(self):
        for bad in ("", self.events.replace("1 ", "0 ", 1), self.events.replace("1 ", "5 ", 1),
                    self.events.replace("1 ", "4095 ", 1), self.events + " extra",
                    self.events.replace("11900", "100")):
            with self.assertRaises(ValueError):
                report(bad, self.contacts, True)

    def test_sizes(self):
        with self.assertRaises(ValueError):
            report(self.events, self.contacts, False)
        both = self.events + "\nm2v-alloc 3 15600 100 134217728 2"
        with self.assertRaises(ValueError):
            report(both, self.contacts, False)
        report(self.events.replace("67108864", "134217728"), self.contacts, False)

    def test_contact_clock(self):
        with self.assertRaises(ValueError):
            report(self.events, self.contacts.replace("ms=15 ", "ms=8 "), True)


if __name__ == "__main__":
    unittest.main()
