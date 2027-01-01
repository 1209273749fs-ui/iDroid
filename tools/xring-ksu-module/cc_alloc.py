# SPDX-License-Identifier: GPL-3.0-or-later
"""Intersect successful allocation intervals with a short control-center trace."""
import json
import re
import sys
from pathlib import Path


def report(events, contacts, split):
    stamps = [int(t)*1000 for t in re.findall(r"^touch path: ms=([0-9]+) ", contacts, re.M)]
    if len(stamps) != 12 or stamps != sorted(stamps) or stamps[0] >= stamps[-1]:
        raise ValueError("invalid contact clock")
    edges = stamps[::2] + stamps[-1:]
    indices = set()
    rows = {}
    standard = set()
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
            key = f"{i}:{('image', 'whole', 'ahead')[src]}"
            row = rows.setdefault(key, dict(count=0, overlap_us=0, max_us=0, sizes={}))
            row["count"] += 1
            row["overlap_us"] += overlap
            row["max_us"] = max(row["max_us"], duration)
            sizes = row["sizes"]
            sizes[size] = sizes.get(size, 0) + 1
    if not indices or indices != set(range(len(indices))):
        raise ValueError("missing events")
    if not standard or max(standard) != (64 if split else 128)*1048576:
        raise ValueError("large speculative size unverified")
    return dict(records=len(indices), by_gesture=rows)


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[3] not in ("events", "split"):
        raise SystemExit("cc_alloc.py innercc.alloc innercc.path events|split")
    print(json.dumps(report(Path(sys.argv[1]).read_text(), Path(sys.argv[2]).read_text(),
                            sys.argv[3] == "split")))
