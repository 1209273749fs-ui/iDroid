#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Who keeps the GPU's top clock at its floor while iDroid is in front (run as root).

The GPU of the XRING O3 has two clocks: the shader cores' (gpufreq_core) and that of what feeds
them, the top's (gpufreq_top). For 55 s this notes both, the memory's, and whether iDroid is in
front, so that iDroid's swiping compares with the phone's own Home Screen; before that, what
Android and the vendor say about both clocks: limits, cooling, hint sessions, and which program
holds their files. It only reads: no clock, no limit and no setting changes.
"""
import glob
import os
import re
import subprocess
import time

APP = "dev.idroid.panel"
OUT = "/sdcard/Download/idroid-gpuclock.txt"
DEVFREQ = "/sys/class/devfreq"
SECONDS, STEP = 55, 0.05
CLOCKS = ("gpufreq_core", "gpufreq_top", "ddr_devfreq")
WORDS = re.compile(r"gpufreq|gpu_top|gpu_core|mali|" + re.escape(APP), re.I)


def read(path, size=65536):
    try:
        with open(path, "rb") as f:
            return f.read(size).decode("utf-8", "replace").strip()
    except OSError:
        return ""


def system(name, *args):
    try:
        return subprocess.run(["/system/bin/" + name, *args], env={"PATH": "/system/bin"}, timeout=8,
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout.decode("utf-8", "replace")
    except (OSError, subprocess.SubprocessError):
        return ""


def around(text, words, before=0, after=6):
    """The lines that hold one of `words`, with those next to them."""
    lines = text.splitlines()
    keep = sorted({n for i, line in enumerate(lines) if words.search(line)
                   for n in range(max(0, i - before), min(len(lines), i + after + 1))})
    return [lines[n][:300] for n in keep[:150]]


def app_pid():
    for pid in filter(str.isdigit, os.listdir("/proc")):
        if read(f"/proc/{pid}/cmdline", 200).split("\0")[0] == APP:
            return pid
    return None


def files_of(directory, names):
    return [f"{path}: {read(path, 4000)!r}" for path in sorted(glob.glob(directory + "/*"))
            if os.path.isfile(path) and re.search(names, os.path.basename(path)) and read(path, 4000)]


def holders():
    """The programs that hold a file of either clock's open."""
    out = []
    for fd in glob.glob("/proc/[0-9]*/fd/*"):
        try:
            target = os.readlink(fd)
        except OSError:
            continue
        if "gpufreq" in target:
            out.append(f"{read('/proc/' + fd.split('/')[2] + '/comm')} (pid {fd.split('/')[2]}): {target}")
    return out


def standing():
    out = ["== clocks"]
    for name in CLOCKS[:2]:
        out += files_of(f"{DEVFREQ}/{name}", r"freq|governor|interval|load|status")
        out += files_of(f"{DEVFREQ}/{name}/device", r"freq|dvfs|policy|level|limit|boost|util")
    out += ["== mali"] + files_of("/sys/class/misc/mali0/device", r"dvfs|policy|core_mask|freq|util|gpuinfo")
    out += ["== held by"] + holders()
    out += ["== services"] + [line.strip() for line in system("service", "list").splitlines()
                              if re.search(r"power|perf|boost|joyose|thermal|game", line, re.I)]
    out += ["== hints"] + around(system("dumpsys", "performance_hint"), re.compile(re.escape(APP) + "|HAL|support", re.I))
    out += ["== power HAL"] + system("dumpsys", "android.hardware.power.IPower/default").splitlines()[:120]
    out += ["== game"] + around(system("dumpsys", "game"), re.compile(re.escape(APP)), 1, 4)
    out += ["== vendor files"]
    found = system("grep", "-rlIE", "gpufreq_top|" + re.escape(APP), "/vendor/etc", "/odm/etc", "/product/etc",
                   "/system_ext/etc").split("\n")
    for path in list(filter(None, found))[:12]:
        out += [path] + ["  " + line for line in around(read(path, 400000), WORDS, 2, 3)]
    return out


def cooling():
    out = []
    for path in sorted(glob.glob("/sys/class/thermal/cooling_device*")):
        kind, now, most = (read(f"{path}/{n}") for n in ("type", "cur_state", "max_state"))
        if re.search(r"gpu|mali", kind, re.I) or now not in ("", "0"):
            out.append(f"{kind}={now}/{most}")
    return " ".join(out)


def middle(values):
    return sorted(values)[len(values) // 2] if values else 0


def summary(samples):
    lines = []
    for front, name in ((True, "iDroid 在前台"), (False, "其他画面")):
        rows = [s for s in samples if s[1] == front]
        busy = [s for s in rows if s[2] >= 400]
        if not busy:
            lines.append(f"{name}：没有记到显卡忙的时候")
            continue
        floor = min(s[3] for s in samples)
        lines.append(f"{name}：核心中位 {middle([s[2] for s in busy])} MHz，顶层中位 {middle([s[3] for s in busy])} MHz，"
                     f"顶层停在最低的时间 {100 * sum(s[3] <= floor for s in busy) // len(busy)}%（{len(busy)} 次）")
    return lines


def main():
    if os.geteuid() != 0:
        print("需要 root：请用给你的整条命令运行。")
        return
    pid = app_pid()
    if not pid:
        print("iDroid 没有在运行。请先打开 iDroid，进桌面后再运行。")
        return
    print("正在读取系统信息，约 10 到 30 秒，请先停在这里……", flush=True)
    before = standing()
    print("开始记录，共 55 秒。请马上：\n"
          "  1. 切回 iDroid，在 3、4 屏之间来回滑，约 20 秒\n"
          "  2. 回到小米自己的桌面，左右来回滑，约 20 秒\n"
          "  3. 切回这里，等它显示“已保存”", flush=True)
    samples, notes, start, noted = [], [], time.monotonic(), 0
    while (at := time.monotonic() - start) < SECONDS:
        front = pid in read("/dev/cpuset/top-app/cgroup.procs").split()
        samples.append((at, front, *(int(read(f"{DEVFREQ}/{name}/cur_freq") or 0) // 1000000 for name in CLOCKS)))
        if at >= noted:
            noted += 5
            notes.append(f"{at:.1f} front={int(front)} cooling: {cooling()} limits: " + " ".join(
                f"{name}={read(f'{DEVFREQ}/{name}/min_freq')}-{read(f'{DEVFREQ}/{name}/max_freq')}" for name in CLOCKS))
        time.sleep(STEP)
    result = summary(samples)
    with open(OUT, "w") as f:
        f.write("\n".join(["iDroid gpu clocks 1", *result, *before, "== limits while recording", *notes,
                           "== samples: seconds, iDroid in front, core, top, memory MHz",
                           *(f"{s[0]:.2f} {int(s[1])} {s[2]} {s[3]} {s[4]}" for s in samples)]) + "\n")
    os.chmod(OUT, 0o644)
    print("\n".join(result))
    print("已保存到“下载”文件夹：idroid-gpuclock.txt，把它发给我就行。")


if __name__ == "__main__":
    main()
