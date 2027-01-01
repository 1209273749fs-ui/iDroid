# SPDX-License-Identifier: GPL-3.0-or-later
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cc_memory import retention_memory_gate, windows


class GateTest(unittest.TestCase):
    def test_boundaries(self):
        row = dict(MemAvailable=1536*1024, MemFree=256*1024)
        self.assertEqual(retention_memory_gate(row), "unknown")
        row.update(SwapTotal=101, SwapFree=50)
        self.assertEqual(retention_memory_gate(row), "prerequisites_only")
        for value in (0, -1, 49, 102):
            self.assertEqual(retention_memory_gate(dict(row, SwapFree=value)), "swap_blocked")
        self.assertEqual(retention_memory_gate(dict(row, MemFree=262143)), "free_low")
        self.assertEqual(retention_memory_gate(dict(row, MemAvailable=1572863)), "available_low")

    def test_foreground_age_bound(self):
        row = dict(MemTotal=15729460, MemAvailable=2097152, MemFree=300000)
        self.assertEqual(retention_memory_gate(row), "no_short_age")
        self.assertEqual(retention_memory_gate(dict(row, MemAvailable=2097151)), "unknown")
        self.assertEqual(retention_memory_gate(dict(row, MemTotal=24000000)), "unknown")

    def test_interval_endpoint(self):
        values = "avg10=11.0 low=0 MemAvailable:2000000 MemFree:300000 SwapTotal:100"
        a = "mem 1 check0 " + values + " SwapFree:51"
        b = "mem 2 before0 " + values + " SwapFree:49"
        row, = windows([a, b])
        self.assertEqual(row["SwapFree_kib"], 49)
        self.assertEqual(row["retention_memory_gate"], "swap_blocked")


if __name__ == "__main__":
    unittest.main()
