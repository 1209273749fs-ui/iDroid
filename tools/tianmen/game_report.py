#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Summary of a game_record.sh folder (rows.csv, lat.txt): heat, power, memory, frame gaps.

usage: game_report.py FOLDER [MINUTES_PER_LINE]
"""
import csv
import sys
from pathlib import Path


def seconds(clock):
    h, m, s = map(int, clock.split(':'))
    return h * 3600 + m * 60 + s


def number(text):
    try:
        return float(text)
    except ValueError:
        return None


def read_rows(path):
    rows, day, last = [], 0, None
    with open(path, encoding='utf8') as f:
        for r in csv.DictReader(f):
            if None in r.values() or None in r:
                continue  # cut short where the recorder was stopped
            t = seconds(r['time'])
            if last is not None and t < last - 43200:
                day += 86400
            last = t
            r['t'] = t + day
            rows.append(r)
    return rows


def read_frames(path):
    """Clock second of each sample -> (gaps in ms of the frames new in it, seconds they span)."""
    out, seen, clock, times = [], 0.0, None, []

    def close():
        nonlocal seen
        if clock is None:
            return
        fresh = sorted(t for t in set(times) if t > seen)
        out.append((clock, [b - a for a, b in zip(fresh, fresh[1:])]))
        if fresh:
            seen = fresh[-1]

    for line in open(path, encoding='utf8', errors='replace'):
        if line.startswith('#'):
            close()
            clock, times = seconds(line.split()[1]), []
            continue
        f = line.split()
        # desired, presented, ready; the largest number stands for a frame not shown yet
        if len(f) == 3 and all(x.isdigit() for x in f) and 0 < int(f[1]) < 1 << 62:
            times.append(int(f[1]) / 1e6)
    close()
    return out


def quantile(sorted_values, p):
    return sorted_values[int(p * (len(sorted_values) - 1))] if sorted_values else None


def frame_stats(gaps):
    """A pause of 200 ms or more is a still picture or a stop: counted apart, not in the rate."""
    moving = sorted(g for g in gaps if g < 200)
    if not moving:
        return None
    return {'n': len(moving), 'fps': 1000 * len(moving) / sum(moving), 'p50': quantile(moving, .5),
            'p90': quantile(moving, .9), 'p99': quantile(moving, .99),
            'over34': 100 * sum(g > 34 for g in moving) / len(moving), 'pauses': len(gaps) - len(moving)}


def column(rows, name, scale=1.0):
    return [v * scale for v in (number(r[name]) for r in rows) if v is not None]


def mean(values):
    return sum(values) / len(values) if values else float('nan')


def watts(rows):
    return [abs(a) * v / 1e12 for a, v in ((number(r['uA']), number(r['uV'])) for r in rows)
            if a is not None and v is not None]


def charging(row):
    return '1' in row['plug'].split()


def report(folder, minutes=5):
    folder = Path(folder)
    rows = read_rows(folder / 'rows.csv')
    if not rows:
        return ['no rows']
    frames, day, last = [], 0, None
    for clock, gaps in read_frames(folder / 'lat.txt'):
        if last is not None and clock < last - 43200:
            day += 86400
        last = clock
        frames.append((clock + day, gaps))
    out = ['from      plug front  %batt  W     batt  disp  gpuC  gpuMHz cpu8MHz cool  avail  tianmen+swap  '
           'fps   p50   p90   p99  >34ms  pauses']
    first, step = rows[0]['t'], minutes * 60
    for k in range(int((rows[-1]['t'] - first) // step) + 1):
        lo, hi = first + k * step, first + (k + 1) * step
        part = [r for r in rows if lo <= r['t'] < hi]
        if not part:
            continue
        gaps = [g for t, got in frames if lo <= t < hi for g in got]
        s = frame_stats(gaps)
        plugs = {charging(r) for r in part}
        out.append('%s  %-4s %3d%%  %3s-%-3s %5.2f %5.1f %5.1f %5.1f %6.0f %7.0f %4.0f %6.2fG %6.2f+%.2fG  ' % (
            part[0]['time'], 'both' if len(plugs) > 1 else 'yes' if plugs == {True} else 'no',
            100 * mean(column(part, 'fgd')), part[0]['level'], part[-1]['level'],
            mean(watts([r for r in part if not charging(r)])),
            max(column(part, 'batt', .1), default=float('nan')), max(column(part, 'display', .001), default=float('nan')),
            max(column(part, 'gpuT', .001), default=float('nan')), mean(column(part, 'gpuHz', 1e-6)),
            mean(column(part, 'cpu8', 1e-3)), max((number(c) or 0 for r in part for c in r['cool'].split()), default=0),
            min(column(part, 'availKB', 1 / 1048576), default=float('nan')),
            mean(column(part, 'cg', 2 ** -30)), mean(column(part, 'cgswap', 2 ** -30)))
            + ('%5.1f %5.1f %5.1f %5.1f %5.1f%% %4d' % (s['fps'], s['p50'], s['p90'], s['p99'], s['over34'], s['pauses'])
               if s else 'no frames'))
    for name, label in (('ui', 'window process'), ('host', 'gpu-host')):
        ids = list(dict.fromkeys(r[name] for r in rows))
        fds = column(rows, name + 'fd')
        out.append('%s: %s, handles %s' % (label, 'same process throughout' if len(ids) == 1 else 'CHANGED ' + ' -> '.join(
            i or 'none' for i in ids), '%d first, %d most, %d last' % (fds[0], max(fds), fds[-1]) if fds else '?'))
    holes = [(a['time'], b['t'] - a['t']) for a, b in zip(rows, rows[1:]) if b['t'] - a['t'] > 25]
    out.append('recorder gaps over 25 s: ' + (', '.join('%s %d s' % h for h in holes) or 'none'))
    return out


if __name__ == '__main__':
    print('\n'.join(report(sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 5)))
