# SPDX-License-Identifier: GPL-3.0-or-later
"""Summarize the filtered cc.copy only. Download samples are not display frames."""
import json
import re
import sys
from pathlib import Path

FIELDS = "n total pages writers copy wait queue transfer staged copies".split()
LINE = re.compile("copy_us " + " ".join(key + r"=(-1|[0-9]{1,18})" for key in FIELDS))


def summarize(lines):
    rows = []
    seen = set()
    for line in lines:
        match = LINE.fullmatch(line.strip())
        if not match:
            raise ValueError("invalid sample")
        r = dict(zip(FIELDS, map(int, match.groups())))
        if any(v < 0 and k not in ("wait", "queue", "transfer") for k, v in r.items()):
            raise ValueError("unexpected negative value")
        n = r["n"]
        if n in seen or n >= 8192 or n % 8:
            raise ValueError("invalid or repeated sample index")
        seen.add(n)
        if not 0 <= r["total"] - sum(r[k] for k in ("pages", "writers", "copy")) <= 2:
            raise ValueError("inconsistent download times")
        rows.append(r)
    if not rows:
        raise ValueError("empty trace")
    result = {"samples": len(rows), "index_gaps": (max(seen) - min(seen)) // 8 + 1 - len(seen),
              "over_17ms": sum(r["total"] > 17000 for r in rows),
              "single_copy": sum(r["copies"] == 1 for r in rows), "us": {}}
    # Queue time is part of wait. Missing GPU timestamps are not zeros.
    for key in FIELDS[1:-1]:
        values = sorted(r[key] for r in rows if r[key] >= 0)
        count = len(values)
        if count:
            result["us"][key] = {"n": count, "mean": round(sum(values) / count, 1),
                                 "p50": values[(count - 1) // 2],
                                 "p95": values[(95 * count - 1) // 100]}
    return result


if __name__ == "__main__":
    with Path(sys.argv[1]).open(encoding="ascii") as stream:
        print(json.dumps(summarize(stream)))
