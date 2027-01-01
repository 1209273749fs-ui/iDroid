# SPDX-License-Identifier: GPL-3.0-or-later
"""Report only timing and reclaim counters from an automated gesture guard."""
import json
import re
import sys
from pathlib import Path


def windows(lines):
    previous = None
    for line in lines:
        if not line.startswith("mem "):
            continue
        _, stamp, point, *values = line.split()
        if not re.fullmatch(r"(check|before|after)[0-9]+", point):
            raise ValueError("unknown sampling point")
        time = round(float(stamp) * 1000)
        row = dict(item.replace(":", "=").split("=", 1) for item in values)
        if previous:
            start, label, old = previous
            if time < start:
                raise ValueError("clock reset")
            result = dict(interval=label + "-" + point, ms=time-start,
                          free_kib=int(row["MemFree"]), available_kib=int(row["MemAvailable"]),
                          low_mib=int(row["low"]) // 1048576, full10=float(row["avg10"]))
            for key in ("current", "anon", "file", "uid_current", "uid_anon", "uid_file"):
                if key in row:
                    result[key + "_mib"] = int(row[key]) // 1048576
            if "ios_procs" in row:
                result["ios_procs"] = int(row["ios_procs"])
            for key in ("uid_pgmajfault", "uid_pgscan_direct", "uid_pswpin", "uid_pswpout",
                        "total", "pgmajfault", "pgscan_direct", "workingset_refault_file",
                        "system_pswpin", "system_pswpout", "ios_pswpin", "ios_pswpout"):
                if key in old and key in row:
                    delta = int(row[key]) - int(old[key])
                    if delta < 0:
                        raise ValueError("counter reset")
                    result["stall_us" if key == "total" else key] = delta
            yield result
        previous = time, point, row


if __name__ == "__main__":
    with Path(sys.argv[1]).open(encoding="ascii") as stream:
        rows = list(windows(stream))
    if not rows:
        raise SystemExit("Insufficient samples")
    print(json.dumps(rows))
