#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"Summarize card timestamps within a second of each cc_stage mark. No raw trace output."
import argparse
from pathlib import Path
import re


def spans(lines):
    for line in lines:
        m = re.search(r"card at (\d+(?:\.\d+)?) dev \d+ n \d+: (.*)", line)
        if not m:
            continue
        wall = float(m[1])
        for rec in m[2].split():
            fields = rec.split(",")
            if len(fields) >= 2 and all(x.isdecimal() for x in fields[:2]):
                a, b = map(int, fields[:2])
                if a > b:
                    yield wall - a / 1e9, wall - b / 1e9


def window(records, start):
    end = start
    total = longest = 0.0
    for a, b in sorted(records):
        a, b = max(a, start), min(b, start + 1)
        if a >= b:
            continue
        longest = max(longest, b - a)
        total += max(0, b - max(end, a))
        end = max(end, b)
    return total, longest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dirs", nargs="+", type=Path)
    args = parser.parse_args()
    print("mark coverage_percent longest_ms")
    for root in args.dirs:
        with (root / "trip.log").open(encoding="utf-8", errors="replace") as stream:
            records = list(spans(stream))
        if not records:
            raise SystemExit("No card intervals")
        for line in (root / "marks.txt").read_text(encoding="utf-8").splitlines():
            name, start, _ = line.split()
            if re.fullmatch(r"[a-z]+-(?:cc|turn)[0-9]+", name):
                total, longest = window(records, float(start))
                print(name, round(total * 100, 1), round(longest * 1000, 2))


if __name__ == "__main__":
    main()
