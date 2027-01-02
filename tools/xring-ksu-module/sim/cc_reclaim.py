# SPDX-License-Identifier: GPL-3.0-or-later
"""Summarize cc_reclaim samples around one gesture without printing device text."""
import json
import sys


def summarize(lines):
    rows = []
    marks = {}
    for raw in lines:
        line = raw.strip()
        if line in ("gesture", "lifted", "complete"):
            if line in marks:
                raise ValueError("duplicate marker")
            marks[line] = len(rows) - 1
        elif line and line[0].isdigit():
            row = list(map(int, line.split()))
            if len(row) != 9 or min(row[:8]) < 0 or row[1] < row[0]:
                raise ValueError("bad sample")
            if rows and (row[0] <= rows[-1][1] or any(
                    row[k] < rows[-1][k] for k in range(2, 6))):
                raise ValueError("clock or counter reset")
            rows.append(row)
    if len(rows) != 80 or list(marks) != ["gesture", "lifted", "complete"]:
        raise ValueError("incomplete capture")
    start, lift, last = marks.values()
    if not (0 <= start < lift and lift+10 <= last == 79):
        raise ValueError("incomplete window")
    a, b = rows[start], rows[lift+10]
    return dict(duration_us=b[0]-a[0], direct_pages=b[2]-a[2], major=b[3]-a[3],
                refault_file=b[4]-a[4], system_full_us=b[5]-a[5],
                free_kib=a[6], available_kib=a[7], min_free_kib=min(r[6] for r in rows))


if __name__ == "__main__":
    print(json.dumps(summarize(sys.stdin)))
