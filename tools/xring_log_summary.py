#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare exported iDroid ZIPs offline. Only current-session logs are used."""
import argparse
import re
from statistics import median
from zipfile import ZipFile

FRAME = re.compile(r"the frame hint: (\d+) frames in ([\d.]+) s took ([\d.]+) ms .*?at the median")
COUNTER = re.compile(r"\brt-(presents|shared-flushed-bytes|attachment-read-copy-bytes|pipeline-cache-misses) (\d+)")


def frames(rows):
    if not rows:
        return "无帧采样"
    active = [fps for fps, _ in rows if fps >= 10]
    result = f"窗口 {len(rows)}，交换到显示耗时中位数 {median(ms for _, ms in rows):.2f} ms"
    if active:
        result += (f"，活跃 {len(active)}，低于 30 帧 {sum(f < 30 for f in active)}，"
                   f"中位 {median(active):.2f}，最高 {max(active):.2f} fps")
    return result


def summarize(archive):
    with ZipFile(archive) as z:
        def log(name):
            if name not in z.namelist():
                return ""
            return z.read(name).decode("utf-8", errors="replace")

        revision = re.search(r"APK source revision: ([a-f0-9]+)", log("device.txt"))
        print("源码", revision[1][:8] if revision else "未知")
        kernel = log("ikernel.log")
        if kernel:
            for app in ("Measure", "Journal"):
                print(app, "当前断点记录", sum("guest breakpoint" in line and
                      f"/{app}.app/{app} " in line for line in kernel.splitlines()))
        rows, interval, prev = [], [], None
        for line in log("gpu-host.log").splitlines():
            match = FRAME.search(line)
            if match:
                count, seconds, ms = map(float, match.groups())
                if seconds > 0:
                    rows.append((count / seconds, ms))
                    interval.append(rows[-1])
            if "degradation counts:" not in line:
                continue
            cur = {k: int(v) for k, v in COUNTER.findall(line)}
            print(line.split()[0], frames(interval))
            interval.clear()
            # Some snapshots omit counters that have not been hit yet.
            if cur:
                cur.setdefault("pipeline-cache-misses", 0)
            if prev and cur.keys() == prev.keys() and len(cur) == 4:
                d = {k: cur[k] - prev[k] for k in cur}
                if min(d.values()) >= 0:
                    print(f"  较上一条增加 {d['presents']} 帧，"
                          f"共享刷写 {d['shared-flushed-bytes']/1e9:.2f} GB，"
                          f"影子拷贝 {d['attachment-read-copy-bytes']/1e9:.2f} GB，"
                          f"管线缓存未命中 {d['pipeline-cache-misses']} 次")
            prev = cur
        print("全程", frames(rows))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archives", nargs="+")
    for path in parser.parse_args().archives:
        summarize(path)
