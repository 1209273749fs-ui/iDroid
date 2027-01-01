# SPDX-License-Identifier: GPL-3.0-or-later
"""Align main-thread schedstat deltas with open gestures. No interpolation."""
from pathlib import Path
import re
import sys


def samples(text):
    rows = []
    for line in text.splitlines():
        if not re.fullmatch(r"[0-9]+(?: [0-9]+){7}(?:(?: [0-9]+){3}(?:(?: [0-9]+){4}(?: [0-9]+){0,7})?)?", line):
            raise ValueError("unexpected sample")
        row = list(map(int, line.split()))
        if len(row) not in (8, 11, 15, 19, 21, 22) or (rows and len(row) != len(rows[0])) or (len(row)>=11 and
                (row[8] >= 10 or not 0 < row[9] <= 1023 or row[10] > 5000000)):
            raise ValueError("invalid placement")
        if len(row) == 22 and row[21] > 5:
            raise ValueError("invalid wait class")
        if rows:
            old = rows[-1]
            if row[0] <= old[0]+old[7] or any(row[k] < old[k] for k in range(1, 7)):
                raise ValueError("clock or counter reset")
        if len(row) >= 15 and (row[14] > 3 or
                (rows and any(row[k] < rows[-1][k] for k in (11, 12, 13)))):
            raise ValueError("invalid task counters")
        rows.append(row)
    if len(rows) < 2:
        raise ValueError("missing samples")
    return rows


def window(rows, start, stop):
    # Only fully enclosed samples. No extrapolation to the touch boundaries.
    inside = [r for r in rows if start <= r[0] and r[0]+r[7] <= stop]
    if len(inside) < 2:
        return None
    a, b = inside[0], inside[-1]
    worst = max([a[0]-start, stop-b[0]] +
                [y[0]-x[0] for x, y in zip(inside, inside[1:])])
    if worst > 50000 or max(r[7] for r in inside) > 5000:
        return None
    result = [round((b[0]-a[0])/1000, 2), round(worst/1000, 2)] + [
        round((b[k]-a[k])/1e6, 2) if k%3 else b[k]-a[k] for k in range(1, 7)]
    if len(a) >= 11:
        # Last CPU can remain unchanged across sleep. Count only samples
        # following at least 1 ms of activity, not CPU residence time.
        active = [y for x, y in zip(inside, inside[1:]) if y[1]-x[1] >= 1000000]
        result.append(dict(samples=len(active), prime=sum(y[8] >= 8 for y in active),
                           masks=sorted({y[9] for y in active}),
                           min_khz=min((y[10] for y in active if y[10]), default=None)))
    if len(a) >= 15:
        result.append(dict(minor=b[11]-a[11], major=b[12]-a[12], io_ticks=b[13]-a[13],
                           states=[sum(r[14] == k for r in inside) for k in range(4)]))
    if len(a) >= 19:
        delta = [b[k]-a[k] for k in range(16, 19)]
        if any(y[k] < x[k] for x, y in zip(inside, inside[1:]) for k in range(16, 19)):
            raise ValueError("vm counter reset")
        result.append(dict(swap_kib=b[15]-a[15], system_in_anon_file=delta))
    if len(a) >= 21:
        if any(y[k] < x[k] for x, y in zip(inside, inside[1:]) for k in (19, 20)):
            raise ValueError("IO counter reset")
        result.append(dict(main_read_bytes=b[19]-a[19], group_read_bytes=b[20]-a[20]))
    if len(a) == 22:
        result.append(dict(wait=[sum(r[21] == k for r in inside) for k in range(6)]))
    return result


def report(trace, path, segments):
    rows = samples(trace)
    contacts = [int(x)*1000 for x in re.findall(r"^touch path: ms=([0-9]+) ", path, re.M)]
    lines = segments.splitlines()
    if len(contacts) != 12 or contacts != sorted(contacts) or len(lines) != 6:
        raise ValueError("missing gesture")
    for i in (0, 2, 4):
        s = dict(field.split("=") for field in lines[i].split())
        if int(s["gesture"]) != i+1 or int(s["start_ms"])*1000 != contacts[2*i]-contacts[0]:
            raise ValueError("segment mismatch")
        t = contacts[2*i]
        # Leave one millisecond for the integer contact clock.
        end = t + 1000*int(s["queued_min_ms"])
        yield i+1, end-t, window(rows, t+1000, end), window(rows, t+1000, t+301000)


if __name__ == "__main__":
    print("gesture pre_us inner_ms max_step_ms home_run_ms ready_ms slices back_run_ms ready_ms slices; first300")
    for result in report(*(Path(f).read_text() for f in sys.argv[1:])):
        print(*result)
