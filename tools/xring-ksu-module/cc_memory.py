# SPDX-License-Identifier: GPL-3.0-or-later
"""Report only timing and reclaim counters from an automated gesture guard."""
import json
import re
import sys
from pathlib import Path


def retention_memory_gate(row):
    """Only the raw memory prerequisites of duo_lru_age, never a retention verdict."""
    available, free = int(row["MemAvailable"]), int(row["MemFree"])
    # On this large foreground Duo, >=2 GiB rules out trim_early. If
    # available is also >=12%, swap_pressure_policy has no sub-90s
    # foreground app age. Cache adjustments only increase availability.
    ram = int(row.get("MemTotal", 0))
    if ram >= 10 * 1024 * 1024 and available >= 2048 * 1024 and available*100 >= ram*12:
        return "no_short_age"
    if available < 1536 * 1024:
        return "available_low"
    if free < 256 * 1024:
        return "free_low"
    if "SwapTotal" not in row or "SwapFree" not in row:
        return "unknown"
    total, remaining = int(row["SwapTotal"]), int(row["SwapFree"])
    if total <= 0 or remaining <= 0 or remaining > total or remaining < total // 2:
        return "swap_blocked"
    return "prerequisites_only"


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
            result["retention_memory_gate"] = retention_memory_gate(row)
            for key in ("MemTotal", "SwapTotal", "SwapFree", "PageTables", "CmaFree", "SUnreclaim"):
                if key in row:
                    result[key + "_kib"] = int(row[key])
            if "ios_procs" in row:
                result["ios_procs"] = int(row["ios_procs"])
            if "gpu_raw" in row:
                result["gpu_raw"] = int(row["gpu_raw"])
            if "zram_used" in row:
                result["zram_used_mib"] = int(row["zram_used"]) // 1048576
            # Independent, non-atomic reads. Do not add parent and child groups
            # or clamp differences into falsely precise per-app attribution.
            for key in ("apps_pswpin", "apps_pswpout", "apps_pgscan_direct", "apps_pgscan_kswapd",
                        "syscg_pswpin", "syscg_pswpout", "syscg_pgscan_direct", "syscg_pgscan_kswapd",
                        "system_pgscan_direct", "system_pgscan_kswapd", "system_compact_stall",
                        "system_allocstall_normal", "system_allocstall_movable",
                        "uid_pgmajfault", "uid_pgscan_direct", "uid_pswpin", "uid_pswpout",
                        "total", "pgmajfault", "pgscan_direct", "workingset_refault_file",
                        "system_pswpin", "system_pswpout", "ios_pswpin", "ios_pswpout"):
                if key in old and key in row:
                    delta = int(row[key]) - int(old[key])
                    if delta < 0:
                        raise ValueError("counter reset")
                    result["stall_us" if key == "total" else key] = delta
            yield result
        previous = time, point, row


def cycles(rows):
    """Compare three complete open/close input pairs. Exclude all post-close settling samples."""
    expected = [f"{point}{i}" for i in range(6) for point in ("check", "before", "after")]
    if [r["interval"] for r in rows] != [a+"-"+b for a,b in zip(expected, expected[1:])]:
        raise ValueError("incomplete or reordered gesture trace")
    for i in (0, 6, 12):
        # before(open) through after(close); exclude next check for all pairs.
        pair = rows[i+1:i+5]
        result = {k: sum(r[k] for r in pair) for k in
                  ("ms", "stall_us", "pgscan_direct", "ios_pswpout", "system_pswpout",
                   "workingset_refault_file")}
        result["min_low_mib"] = min(r["low_mib"] for r in pair)
        result["low_zero_samples"] = sum(r["low_mib"] == 0 for r in pair)
        yield result


if __name__ == "__main__":
    with Path(sys.argv[1]).open(encoding="ascii") as stream:
        rows = list(windows(stream))
    if not rows:
        raise SystemExit("Insufficient samples")
    print(json.dumps(list(cycles(rows)) if sys.argv[2:] == ["cycles"] else rows))
