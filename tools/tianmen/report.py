#!/usr/bin/env python3
"""Summarize only the local numeric rows produced by field_once.sh."""
import argparse
import csv
import json
from pathlib import Path
from math import isfinite
from statistics import median

def read(path):
    with path.open('r', encoding='ascii', newline='') as f:
        for row in csv.DictReader(f):
            try:
                fields = {k: float(v) for k, v in row.items()}
                if len(fields) == 30 and all(map(isfinite, fields.values())):
                    yield fields
            except (TypeError, ValueError):
                continue  # interrupted last write

def describe(values):
    if not values:
        return None
    vals = sorted(values)
    return dict(n=len(vals), minimum=vals[0], median=median(vals),
                p95=vals[(95 * len(vals) - 1)//100], maximum=vals[-1])

def summarize(rows):
    usable = [r for r in rows if r['partial'] == 0]
    active = [r for r in usable if r['frames'] > 0 and r['adj'] == 0 and r['panel_pid'] > 0]
    active_power = [round(r['current_uA'] * r['voltage_uV'] / 1e12, 3) for r in active
                    if not r['charging'] and r['current_uA'] > 0 and r['voltage_uV'] > 0]
    # A sample is not an individual frame. Never infer exact jank counts from maxima.
    return dict(
        samples=len(rows), incomplete_intervals=len(rows)-len(usable),
        gaps_over_25s=sum(b['uptime']-a['uptime'] > 25 for a,b in zip(rows,rows[1:])),
        distinct_panel_pids=len({r['panel_pid'] for r in rows if r['panel_pid'] > 0}),
        visible_active_samples=len(active),
        temperature_C=describe([r['temp_dC']/10 for r in rows]),
        available_MiB=describe([round(r['available_kb']/1024) for r in rows]),
        ios_MiB=describe([round(r['ios_bytes']/1048576) for r in active if r['ios_bytes'] >= 0]),
        full_psi=describe([r['psi_full'] for r in rows]),
        interval_max_ms=describe([r['worst_ms'] for r in active if r['hint_windows']]),
        device_discharge_W=describe(active_power),
        events={k:int(sum(r[k] for r in usable)) for k in
                ('frames','drops','waits','hint_windows','windows_over33','apsd_start','transport','gl_fault')})

def exclude_trials(rows, spans):
    # Each counter delta may include the interval since the previous sample.
    # Pad both ends for coarse device timestamps and the 10 s sampling period.
    kept = []
    previous = None
    for row in rows:
        end = row['epoch']
        start = previous if previous is not None else end - 10
        if not any(min(start,end) <= hi+15 and max(start,end) >= lo-15
                   for lo,hi in spans):
            kept.append(row)
        previous = end
    return kept

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('csv',type=Path,nargs='+')
    parser.add_argument('--marks',type=Path)
    parser.add_argument('--exclude', nargs=2, type=int, action='append', default=[],
                        metavar=('START','END'), help='repeatable experiment epoch seconds, padded by 15 s')
    args = parser.parse_args()
    if any(a>b for a,b in args.exclude):
        parser.error('reversed experiment interval')
    rows = sorted((r for path in args.csv for r in read(path)),key=lambda r:r['uptime'])
    original = rows
    if args.exclude:
        rows = exclude_trials(original,args.exclude)
    if not original:
        raise SystemExit("no complete samples")
    result = summarize(rows)
    kept = {id(r) for r in rows}
    pairs = list(zip(original,original[1:]))
    result['gaps_over_25s'] = sum(b['uptime']-a['uptime']>25 for a,b in pairs)
    result['clean_coverage_s'] = sum(
        b['uptime']-a['uptime'] for a,b in pairs
        if id(a) in kept and id(b) in kept and not b['partial']
        and 0 < b['uptime']-a['uptime'] <= 25)
    if args.exclude:
        result['excluded_samples'] = len(original)-len(rows)
    if args.marks:
        removed = [r for r in original if id(r) not in kept]
        events = []
        for line in args.marks.read_text('ascii').splitlines():
            parts = line.split(',')
            if len(parts) != 3 or parts[2] not in ('lag','display') or not parts[1].isdigit():
                continue
            t = int(parts[1])/1000
            if not original[0]['uptime'] <= t <= original[-1]['uptime']+15:
                continue
            window = [r for r in rows if t-90 <= r['uptime'] <= t]
            if any(t-90 <= r['uptime'] <= t+15 for r in removed):
                events.append(dict(kind=parts[2], status='excluded'))
            elif (not window or window[0]['uptime']>t-75 or window[-1]['uptime']<t-15
                  or any(r['partial'] for r in window)
                  or any(b['uptime']-a['uptime']>25 for a,b in zip(window,window[1:]))):
                events.append(dict(kind=parts[2], status='insufficient'))
            else:
                events.append(dict(kind=parts[2], status='ok', preceding_90s=summarize(window)))
        result['markers'] = events
    print(json.dumps(result,indent=2,allow_nan=False))

if __name__ == '__main__':
    main()
