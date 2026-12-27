#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""What makes some of Home's pages slower to swipe to than others (run as root, twice).

The first run asks iDroid's GPU host, through its own debugging file gpu-host.args, to log each
frame's stages (--trace-frames) and one in 8 command buffers' passes (M2V_TRACE_PASSES). The host
reads that file as it starts, so iDroid is restarted by hand. The second run puts the file back as
it was, then for 75 s notes the clocks and the CPU time of the threads that carry the frame, on
the same clock as the log's, and saves both. Nothing else is changed: no clock, no limit.
"""
import glob
import gzip
import os
import re
import subprocess
import time

HOME = "/data/user/0/dev.idroid.panel/files/duo"
ARGS, KEPT, NEW = (HOME + "/gpu-host.args" + s for s in ("", ".pages-before", ".pages-none"))
LOG, KERNEL = HOME + "/gpu-host.log", HOME + "/ikernel.log"
OUT = "/sdcard/Download/idroid-pages.gz"
FLAGS = ["--trace-frames", "--env", "M2V_TRACE_PASSES=8"]
SECONDS, STEP = 75, 0.2
LINES = re.compile(r"^(gpu-host: frame: |m2v-passes |reims-vgpu: passes|gpu-host: the (display|frame hint): )")
KERNEL_LINES = re.compile(r"swap (rhythm|timing)")


def read(path):
    try:
        with open(path, "rb") as f:
            return f.read().decode("utf-8", "replace")
    except OSError:
        return ""


def system(name, *args):
    """What one of Android's own tools says, without Termux's libraries in its way."""
    try:
        return subprocess.run(["/system/bin/" + name, *args], env={"PATH": "/system/bin"}, timeout=10,
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout.decode("utf-8", "replace")
    except (OSError, subprocess.SubprocessError):
        return ""


def write_as_app(path, text):
    """A file of the app's: its owner and its label, which the app must have to read it."""
    with open(path, "w") as f:
        f.write(text)
    home = os.stat(HOME)
    os.chown(path, home.st_uid, home.st_gid)
    os.chmod(path, 0o600)
    # Termux's Python has no os.setxattr. A file made here has a label the app can read anyway.
    label = system("ls", "-Zd", HOME).split()
    if label and label[0].count(":") >= 3:
        system("chcon", label[0], path)


def switch_on():
    """Adds the options, also where an earlier run stopped halfway; what was there is kept first."""
    if not os.path.exists(KEPT) and not os.path.exists(NEW):
        if os.path.exists(ARGS):
            write_as_app(KEPT, read(ARGS))
        else:
            write_as_app(NEW, "")
    before = read(KEPT)
    write_as_app(ARGS, before + ("\n" if before and not before.endswith("\n") else "") + "\n".join(FLAGS) + "\n")
    return read(ARGS).endswith("\n".join(FLAGS) + "\n")


def switch_off():
    if os.path.exists(KEPT):
        write_as_app(ARGS, read(KEPT))
        os.remove(KEPT)
    elif os.path.exists(NEW):
        if os.path.exists(ARGS):
            os.remove(ARGS)
        os.remove(NEW)


def host_logs_frames():
    """Whether the GPU host that runs now was started with the options."""
    for pid in filter(str.isdigit, os.listdir("/proc")):
        words = read(f"/proc/{pid}/cmdline").split("\0")
        if "libgpuhost" in words[0] and FLAGS[0] in words:
            return True
    return False


def carriers():
    """The threads that carry a frame: all of the compositor's and the GPU host's, Home's main one."""
    out = {}
    for pid in filter(str.isdigit, os.listdir("/proc")):
        words = read(f"/proc/{pid}/comm").strip() + " " + read(f"/proc/{pid}/cmdline").replace("\0", " ")[:200]
        name = next((w for w in ("backboardd", "SpringBoard", "libgpuhost", "surfaceflinger") if w in words), None)
        if not name or int(pid) == os.getpid():
            continue
        tids = [pid] if name in ("SpringBoard", "surfaceflinger") else os.listdir(f"/proc/{pid}/task")
        for tid in tids:
            out[tid] = (f"/proc/{pid}/task/{tid}/schedstat", name + ":" + read(f"/proc/{pid}/task/{tid}/comm").strip())
    return out


def clock_paths():
    out = {}
    for path in sorted(glob.glob("/sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq")):
        out[path.split("/")[-2]] = path
    for path in sorted(glob.glob("/sys/class/devfreq/*/cur_freq")):
        name = path.split("/")[-2]
        if re.search(r"gpu|mali|ddr", name, re.I):
            out[name] = path
    return out


def sample(threads, clocks):
    now = time.monotonic_ns()
    speed = " ".join(f"{n}={read(p).strip()}" for n, p in clocks.items())
    ran = []
    for tid, (path, _) in threads.items():
        got = read(path).split()
        if len(got) >= 2:
            ran.append(f"{tid}={got[0]},{got[1]}")
    return f"sample {now} {speed} | {' '.join(ran)}"


def bursts(lines):
    """How many stretches of motion the log holds, more than 1.5 s apart, for the user to compare."""
    last, out = 0, []
    for line in lines:
        m = re.search(r"op=swap .*swap_ns=(\d+)", line)
        if not m or not int(m[1]):
            continue
        t = int(m[1])
        if not out or t - last > 1500000000:
            out.append([t, t, 0])
        out[-1][1] = t
        out[-1][2] += 1
        last = t
    return [b for b in out if b[2] >= 60]


def record():
    switch_off()
    at = os.path.getsize(LOG)
    threads, clocks = carriers(), clock_paths()
    notes = [f"thread {tid} {name}" for tid, (_, name) in threads.items()]
    for path in glob.glob("/sys/class/devfreq/*gpu*/m*_freq") + glob.glob("/sys/class/devfreq/*gpu*/governor") + \
            glob.glob("/sys/class/devfreq/*gpu*/available_frequencies"):
        notes.append(f"limit {path} {read(path).strip()}")
    print("开始记录，共 75 秒。请马上切回 iDroid 桌面：\n"
          "  第一段：在 2、3 屏之间来回滑约 12 秒，然后停手 4 秒\n"
          "  第二段：在 1、2 屏之间来回滑约 12 秒，然后停手 4 秒\n"
          "  第三段：在 3、4 屏之间来回滑约 12 秒，然后停手，再切回这里", flush=True)
    start = time.monotonic()
    while time.monotonic() - start < SECONDS:
        notes.append(sample(threads, clocks))
        time.sleep(STEP)
    with open(LOG, "rb") as f:
        f.seek(at)
        lines = [x for x in f.read().decode("utf-8", "replace").splitlines() if LINES.match(x)]
    kernel = [x for x in read(KERNEL).splitlines() if KERNEL_LINES.search(x)][-60:]
    with gzip.open(OUT, "wt") as f:
        f.write("\n".join(["iDroid pages probe"] + notes + ["== kernel"] + kernel + ["== host"] + lines) + "\n")
    found = bursts(lines)
    print(f"\n记到 {len(found)} 段滑动：")
    for n, (a, b, frames) in enumerate(found, 1):
        print(f"  第 {n} 段：{(b - a) / 1e9:.0f} 秒，{frames} 帧")
    print(f"取样 {sum(x.startswith('m2v-passes') for x in lines)} 条")
    print("已保存到 手机存储/Download/idroid-pages.gz，把它发给我就行。\n"
          "记录开关已经关掉，把 iDroid 完全关掉再打开一次就恢复正常。")


def main():
    if os.geteuid() != 0:
        print("需要 root：请用给你的整条命令运行。")
    elif not os.path.isdir(HOME):
        print("没有找到 iDroid 的 Duo 文件夹，请截图发给我。")
    elif host_logs_frames():
        record()
    elif read(ARGS).endswith("\n".join(FLAGS) + "\n"):
        print("记录开关是开着的，但 iDroid 还没有真正重启。请这样做：\n"
              "  1. 打开小米的 设置 → 应用设置 → 应用管理 → iDroid → 结束运行（强行停止）\n"
              "  2. 重新打开 iDroid，进桌面后等 2 分钟，先随便滑两下\n"
              "  3. 回到这里，把同一条命令再运行一次")
    elif not switch_on():
        print("记录开关没有写进去，请截图发给我。")
    else:
        print("记录开关已打开（已核对）。请这样做：\n"
              "  1. 把 iDroid 完全关掉，再打开，进桌面后等 2 分钟，先随便滑两下\n"
              "  2. 回到这里，把同一条命令再运行一次")


if __name__ == "__main__":
    main()
