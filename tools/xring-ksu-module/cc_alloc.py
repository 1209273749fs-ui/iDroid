# SPDX-License-Identifier: GPL-3.0-or-later
"""Intersect successful allocation intervals with a short control-center trace."""
import json
import re
import sys
from pathlib import Path


def covered(spans):
    """Wall time covered by at least one call, including parallel calls once."""
    stop = total = 0
    for a, b in sorted(spans):
        total += max(0, b - max(stop, a))
        stop = max(stop, b)
    return total


def report(events, contacts, split):
    stamps = [int(t)*1000 for t in re.findall(r"^touch path: ms=([0-9]+) ", contacts, re.M)]
    if len(stamps) != 12 or stamps != sorted(stamps) or stamps[0] >= stamps[-1]:
        raise ValueError("invalid contact clock")
    edges = stamps[::2] + stamps[-1:]
    if stamps[1] >= stamps[2]:
        raise ValueError("no release interval")
    indices = set()
    rows = {}
    standard = set()
    windows = [[[], []] for _ in edges[1:]]
    for line in events.splitlines():
        if not re.fullmatch(r"m2v-alloc(?: [0-9]+){4} [012]", line):
            raise ValueError("invalid record")
        idx, end, duration, size, src = map(int, line.split()[1:])
        if idx in indices or idx >= 4095 or not size or duration > end:
            raise ValueError("duplicate, saturated or invalid record")
        indices.add(idx)
        if src == 2:
            standard.add(size)
        for i, (left, right) in enumerate(zip(edges, edges[1:]), 1):
            overlap = min(end, right) - max(end-duration, left)
            if overlap <= 0:
                continue
            windows[i-1][int(src == 2)].append((max(left, end-duration), min(end, right)))
            key = f"{i}:{('image', 'whole', 'ahead')[src]}"
            row = rows.setdefault(key, dict(count=0, overlap_us=0, max_us=0, sizes={}))
            row["count"] += 1
            row["overlap_us"] += overlap
            row["max_us"] = max(row["max_us"], duration)
            sizes = row["sizes"]
            sizes[size] = sizes.get(size, 0) + 1
    if not indices or indices != set(range(len(indices))):
        raise ValueError("missing events")
    expected = (64 if split else 128)*1048576
    if expected not in standard or not standard <= {16*1048576, expected}:
        raise ValueError("large speculative size unverified")
    wall = []
    for i, (image, ahead) in enumerate(windows):
        demand, maker = covered(image), covered(ahead)
        wall.append(dict(span_us=edges[i+1]-edges[i], demand_us=demand, maker_us=maker,
                         concurrent_us=demand + maker - covered(image + ahead)))
    # Release to the next down, not a direct measure of blocked time.
    left, right = stamps[1:3]
    demand, maker = [[(max(a, left), b) for a, b in calls if b > left]
                     for calls in windows[0]]
    d, m = covered(demand), covered(maker)
    tail = dict(span_us=right-left, demand_us=d, maker_us=m,
                concurrent_us=d+m-covered(demand+maker))
    return dict(records=len(indices), by_gesture=rows, wall=wall, release=tail)


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[3] not in ("events", "small", "pause", "reserve", "split"):
        raise SystemExit("cc_alloc.py innercc.alloc innercc.path events|small|pause|split|reserve")
    data = report(Path(sys.argv[1]).read_text(), Path(sys.argv[2]).read_text(),
                  sys.argv[3] == "split")
    if sys.argv[3] == "pause" and any(row["maker_us"] for row in data["wall"]):
        raise SystemExit("maker still active during gestures")
    if sys.argv[3] == "small":
        sizes = {size for k,v in data["by_gesture"].items() if k.endswith(":ahead")
                 for size in v["sizes"]}
        if sizes != {16*1048576}:
            raise SystemExit("small-only unconfirmed")
    print(json.dumps(data))
