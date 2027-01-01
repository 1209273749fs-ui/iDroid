# SPDX-License-Identifier: GPL-3.0-or-later
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from cc_memory import cycles, retention_memory_gate, windows


class GateTest(unittest.TestCase):
    def test_pair_edges(self):
        points = [p+str(i) for i in range(6) for p in ("check", "before", "after")]
        rows = [dict(interval=a+"-"+b, ms=i, stall_us=i, pgscan_direct=1, ios_pswpout=1,
                     system_pswpout=3, workingset_refault_file=4, low_mib=i%2)
                for i,(a,b) in enumerate(zip(points, points[1:]))]
        groups = list(cycles(rows))
        self.assertEqual([g["ms"] for g in groups], [10, 34, 58])
        self.assertEqual([g["low_zero_samples"] for g in groups], [2,2,2])
        for bad in (rows[:-1], rows[::-1], rows+rows[:1]):
            with self.assertRaises(ValueError):
                list(cycles(bad))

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

    def test_independent_counters(self):
        base = "avg10=0.1 low=0 MemAvailable:2200000 MemFree:310000"
        a = "mem 1 check0 " + base + " apps_pswpout=9 syscg_pswpout=4 uid_pswpout=3 gpu_raw=800"
        b = "mem 2 after0 " + base + " apps_pswpout=17 syscg_pswpout=6 uid_pswpout=8 gpu_raw=700 zram_used=2097152"
        row, = windows([a, b])
        self.assertEqual([row[k] for k in ("apps_pswpout", "syscg_pswpout", "uid_pswpout",
                                          "gpu_raw", "zram_used_mib")], [8, 2, 5, 700, 2])
        with self.assertRaises(ValueError):
            list(windows([a, b.replace("syscg_pswpout=6", "syscg_pswpout=1")]))

    def test_interval_endpoint(self):
        values = "avg10=11.0 low=0 MemAvailable:2000000 MemFree:300000 SwapTotal:100"
        a = "mem 1 check0 " + values + " SwapFree:51"
        b = "mem 2 before0 " + values + " SwapFree:49"
        row, = windows([a, b])
        self.assertEqual(row["SwapFree_kib"], 49)
        self.assertEqual(row["retention_memory_gate"], "swap_blocked")


if __name__ == "__main__":
    unittest.main()
