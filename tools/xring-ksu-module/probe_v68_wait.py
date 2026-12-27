#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""What iOS's compositor and Home compute, and what they wait for, during a swipe (run as root).

A swipe to the App Library leaves the GPU idle for a third of the time, though frames come late:
the compositor takes longer than a refresh from its first command buffer to its swap, and sleeps
for a part of it. Android's own profiler, simpleperf, notes for 10 s each on two pairs of pages
where these programs run and where they go to sleep. Only iDroid's processes are looked at, and
nothing is changed: no clock, no limit, no setting.
"""
import glob
import lzma
import os
import shutil
import subprocess
import time

APP = "dev.idroid.panel"
TOOL = "/system/bin/simpleperf"
WORK = "/data/local/tmp/idroid-wait"
OUT = "/sdcard/Download/idroid-wait.xz"
WANTED = ("backboardd", "SpringBoard", "libgpuhost")
STRETCHES = (("3-4", "3、4 屏"), ("2-3", "2、3 屏"))
SECONDS, LEAD, REST = 10, 8, 6
MOST = 25 << 20  # what can be sent
WAYS = (["--trace-offcpu", "--call-graph", "fp"], ["--trace-offcpu"], ["--call-graph", "fp"])


def read(path, size=1 << 20):
    try:
        with open(path, "rb") as f:
            return f.read(size).decode("utf-8", "replace")
    except OSError:
        return ""


def processes():
    """iDroid's own three processes that carry a frame, by the app's user."""
    app = next((p for p in filter(str.isdigit, os.listdir("/proc"))
                if read(f"/proc/{p}/cmdline", 200).split("\0")[0] == APP), None)
    if not app:
        return {}
    user = os.stat(f"/proc/{app}").st_uid
    out = {}
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            if os.stat(f"/proc/{pid}").st_uid != user:
                continue
        except OSError:
            continue
        name = read(f"/proc/{pid}/comm").strip().removesuffix(".so")
        if name in WANTED and name not in out.values():
            out[pid] = name
    return out


def record(pids, way, seconds, path):
    """Whether simpleperf made a recording, and the end of what it said."""
    try:
        done = subprocess.run([TOOL, "record", "-p", ",".join(pids), "-f", "1000", *way, "--duration", str(seconds),
                               "-o", path], env={"PATH": "/system/bin"}, cwd=WORK, timeout=seconds + 60,
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    except (OSError, subprocess.SubprocessError) as error:
        return False, str(error)
    said = done.stdout.decode("utf-8", "replace")[-1500:]
    return done.returncode == 0 and os.path.exists(path) and os.path.getsize(path) > 4096, said


def threads(pids):
    lines = []
    for pid, name in pids.items():
        for task in glob.glob(f"/proc/{pid}/task/*"):
            lines.append(f"thread {pid} {task.rsplit('/', 1)[1]} {name}:{read(task + '/comm').strip()} "
                         f"{read(task + '/schedstat').strip()}")
    return lines


def maps(pids):
    """Where the programs' code lies, to name an address afterwards."""
    return [f"map {pid} {line}" for pid in pids for line in read(f"/proc/{pid}/maps", 32 << 20).splitlines()
            if len(line.split()) > 1 and "x" in line.split()[1]]


def pack(notes, files):
    """The notes, then each recording as "file NAME SIZE" and its bytes, in one xz."""
    with lzma.open(OUT, "wb", preset=1) as out:
        out.write(("\n".join(notes) + "\n").encode())
        for name, path in files:
            out.write(f"file {name} {os.path.getsize(path)}\n".encode())
            with open(path, "rb") as f:
                shutil.copyfileobj(f, out, 1 << 20)
            out.write(b"\n")
    os.chmod(OUT, 0o644)
    return os.path.getsize(OUT)


def main():
    if os.geteuid() != 0:
        print("需要 root：请用给你的整条命令运行。")
        return
    pids = processes()
    if sorted(pids.values()) != sorted(WANTED):
        print("iDroid 没有完全运行。请先打开 iDroid，进桌面等 2 分钟后再运行。")
        return
    if not os.path.exists(TOOL):
        print("这台手机没有自带的分析工具，没有做任何事。请截图发给我。")
        return
    shutil.rmtree(WORK, ignore_errors=True)
    os.mkdir(WORK, 0o700)
    try:
        print("正在试运行，请停在这里……", flush=True)
        said = ""
        for way in WAYS:
            works, said = record(pids, way, 1, WORK + "/try")
            if works:
                break
        else:
            print("分析工具不能运行，没有改动任何东西。请截图发给我：\n" + said)
            return
        print("试运行成功。请马上切回 iDroid：\n"
              f"  1. 先在 {STRETCHES[0][1]}之间来回滑，约 20 秒，不要停\n"
              f"  2. 再在 {STRETCHES[1][1]}之间来回滑，约 20 秒，不要停\n"
              "  3. 切回这里，等它显示“已保存”", flush=True)
        notes, files = ["iDroid wait 1", "way " + " ".join(way)], []
        time.sleep(LEAD)
        for n, (name, _) in enumerate(STRETCHES):
            if n:
                time.sleep(REST)
            notes += [f"stretch {name} starts {time.monotonic_ns()}", *threads(pids)]
            works, said = record(pids, way, SECONDS, f"{WORK}/{name}")
            notes += [f"stretch {name} ends {time.monotonic_ns()} {works}", *threads(pids),
                      *("said " + line for line in said.splitlines())]
            if works:
                files.append((name, f"{WORK}/{name}"))
        notes += maps(pids)
        print("正在压缩，约半分钟……", flush=True)
        size = pack(notes, files)
        while size > MOST and files:
            files.pop()
            size = pack(notes + ["the last recording was left out: too large"], files)
        print(f"已保存到“下载”文件夹：idroid-wait.xz（{size / (1 << 20):.1f} MB，{len(files)} 段），把它发给我就行。")
    finally:
        shutil.rmtree(WORK, ignore_errors=True)


if __name__ == "__main__":
    main()
