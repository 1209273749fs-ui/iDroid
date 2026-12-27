#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Whether the GPU's top clock is what makes iDroid's App Library slow (run as root).

The vendor's service raises the floor of gpufreq_top to 748.8 MHz while the phone's own Home Screen
is swiped, and leaves it at 238.74 while iDroid is. This gives iDroid that same floor for two of
four 12 s stretches of one swipe, and compares frames, the GPU's time a frame and the battery's
power. It is an experiment, not a setting: the floor is only raised while iDroid is in front, it is
put back at the end, on any error or signal, and by a separate process if this one is killed.
"""
import os
import re
import signal
import subprocess
import time

APP = "dev.idroid.panel"
LOG = "/data/user/0/dev.idroid.panel/files/duo/gpu-host.log"
OUT = "/sdcard/Download/idroid-topclock.txt"
TOP, CORE = "/sys/class/devfreq/gpufreq_top", "/sys/class/devfreq/gpufreq_core"
BATTERY = "/sys/class/power_supply/battery"
RAISED = 748800000
LEAD, STRETCH, PLAN, STEP = 8, 12, (False, True, False, True), 0.05
SETTLE = 1.5  # the log's lines tell of the second before them
FRAMES = re.compile(r"the frame hint: (\d+) frames(?: drawn)? in ([\d.]+) s")
WORK = re.compile(r"gpu work: (\d+) frames, ([\d.]+) ms")


def read(path, size=65536):
    try:
        with open(path, "rb") as f:
            return f.read(size).decode("utf-8", "replace").strip()
    except OSError:
        return ""


def number(path):
    text = read(path)
    return int(text) if re.fullmatch(r"-?\d+", text) else 0


def set_floor(value):
    try:
        with open(TOP + "/min_freq", "w") as f:
            f.write(str(value))
        return True
    except OSError:
        return False


def app_pid():
    for pid in filter(str.isdigit, os.listdir("/proc")):
        if read(f"/proc/{pid}/cmdline", 200).split("\0")[0] == APP:
            return pid
    return None


def guard(floor, seconds):
    """Puts the floor back even where this program is killed outright."""
    path = TOP + "/min_freq"
    return subprocess.Popen(["/system/bin/sh", "-c",
                             f'sleep {seconds}; [ "$(cat {path})" = {RAISED} ] && echo {floor} > {path}'],
                            env={"PATH": "/system/bin"}, start_new_session=True, stdin=subprocess.DEVNULL,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def stretch_at(at):
    n = int((at - LEAD) // STRETCH)
    return n if at >= LEAD and n < len(PLAN) else None


def record(pid, floor):
    rows, lines, refused, put = [], [], 0, 0
    log = open(LOG, "rb")
    log.seek(0, os.SEEK_END)
    left, raised, start = b"", False, time.monotonic()
    try:
        while (at := time.monotonic() - start) < LEAD + STRETCH * len(PLAN):
            n = stretch_at(at)
            front = pid in read("/dev/cpuset/top-app/cgroup.procs").split()
            if n is not None and PLAN[n] and front:
                if number(TOP + "/min_freq") < RAISED:
                    put += 1
                    refused += not set_floor(RAISED)
                raised = True
            elif raised:
                set_floor(floor)
                raised = False
            power = abs(number(BATTERY + "/current_now") * number(BATTERY + "/voltage_now"))
            rows.append((at, n, front, number(CORE + "/cur_freq") // 10**6, number(TOP + "/cur_freq") // 10**6, power))
            left += log.read()
            *whole, left = left.split(b"\n")
            for line in whole:
                text = line.decode("utf-8", "replace")
                if FRAMES.search(text) or WORK.search(text):
                    lines.append((at, n, text[:200]))
            time.sleep(STEP)
    finally:
        if raised:
            set_floor(floor)
        log.close()
    return rows, lines, put, refused


def middle(values):
    return sorted(values)[len(values) // 2] if values else 0


def summary(rows, lines):
    out = []
    for kind, name in ((False, "平时"), (True, "抬高")):
        for n in [i for i, k in enumerate(PLAN) if k == kind]:
            begin = LEAD + n * STRETCH + SETTLE
            mine = [r for r in rows if r[1] == n and r[2] and r[0] >= begin]
            shown = [(int(m[1]), float(m[2])) for at, k, text in lines if k == n and at >= begin
                     for m in [FRAMES.search(text)] if m]
            work = [(int(m[1]), float(m[2])) for at, k, text in lines if k == n and at >= begin
                    for m in [WORK.search(text)] if m]
            count, seconds = sum(f for f, _ in shown), sum(s for _, s in shown)
            drawn = sum(f for f, _ in work)
            unit = [r[5] for r in mine]
            out.append(f"第 {n + 1} 段（{name}）：每秒 {count / seconds if seconds else 0:.0f} 帧，"
                       f"显卡每帧 {sum(f * ms for f, ms in work) / drawn if drawn else 0:.1f} 毫秒，"
                       f"核心 {middle([r[3] for r in mine])}，顶层 {middle([r[4] for r in mine])}，"
                       f"耗电读数 {middle(unit)}，在前台 {len(mine)} 次")
    return sorted(out)


def main():
    if os.geteuid() != 0:
        print("需要 root：请用给你的整条命令运行。")
        return
    pid = app_pid()
    steps = [int(f) for f in read(TOP + "/available_frequencies").split() if f.isdigit()]
    if not pid or not os.path.exists(LOG):
        print("iDroid 没有在运行。请先打开 iDroid，进桌面后再运行。")
        return
    if RAISED not in steps or number(TOP + "/max_freq") < RAISED:
        print("这台手机的显卡频率表和预期不同，没有做任何改动，请截图发给我。")
        return
    floor = min(steps)
    total = LEAD + STRETCH * len(PLAN)
    signal.signal(signal.SIGHUP, lambda *_: (_ for _ in ()).throw(SystemExit(1)))
    signal.signal(signal.SIGTERM, lambda *_: (_ for _ in ()).throw(SystemExit(1)))
    keeper = guard(floor, total + 15)
    print(f"开始，共 {total} 秒。请马上切回 iDroid，在 3、4 屏之间一直来回滑，不要停。\n"
          "留意中途有没有哪几秒明显变顺。约 1 分钟后切回这里。", flush=True)
    rows, lines, put, refused = record(pid, floor)
    result = summary(rows, lines)
    now = number(TOP + "/min_freq")
    with open(OUT, "w") as f:
        f.write("\n".join(["iDroid top clock 1", *result, f"raised {put} times, refused {refused}, floor at the end {now}",
                           "== log: seconds, stretch, line", *(f"{a:.2f} {n} {t}" for a, n, t in lines),
                           "== samples: seconds, stretch, in front, core, top, power reading",
                           *(f"{a:.2f} {n} {int(fr)} {c} {t} {p}" for a, n, fr, c, t, p in rows)]) + "\n")
    os.chmod(OUT, 0o644)
    if now != RAISED:
        keeper.kill()
        print("频率下限已恢复，由系统照常管理。")
    print("\n".join(result))
    print("已保存到“下载”文件夹：idroid-topclock.txt，把它发给我就行。")


if __name__ == "__main__":
    main()
