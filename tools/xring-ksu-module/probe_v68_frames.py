#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only: 25 seconds of what holds iDroid's frames up while the user scrolls. Per thread its
CPU time and the time it waited for a CPU, the memory's stalls and swapping, the clocks, and how
SurfaceFlinger composes iDroid's layers. Changes nothing; prints and saves one report."""
import glob
import os
import re
import subprocess
import time

SECONDS = 25
OUT = "/sdcard/Download/idroid-frames.txt"
WANTED = ("libgpuhost", "backboardd", "SpringBoard", "Preferences", "surfaceflinger",
          "dev.idroid.panel", "kswapd", "composer3", "WidgetRenderer", "ikernel")


def read(path):
    try:
        with open(path, "rb") as f:
            return f.read().decode("utf-8", "replace")
    except OSError:
        return ""


def processes():
    found = {}
    for pid in filter(str.isdigit, os.listdir("/proc")):
        comm = read(f"/proc/{pid}/comm").strip()
        words = comm + " " + read(f"/proc/{pid}/cmdline").replace("\0", " ")[:300]
        name = next((w for w in WANTED if w in words), None)
        if name and int(pid) != os.getpid():
            found[pid] = comm or name
    return found


def threads(procs):
    seen = {}
    for pid, name in procs.items():
        for path in glob.glob(f"/proc/{pid}/task/*/schedstat"):
            parts = read(path).split()
            if len(parts) < 2:
                continue
            tid = path.split("/")[4]
            seen[(pid, tid)] = (name, read(f"/proc/{pid}/task/{tid}/comm").strip(), int(parts[0]), int(parts[1]))
    return seen


def vmstat():
    keys = ("pswpin", "pswpout", "pgmajfault", "allocstall_normal", "allocstall_movable", "workingset_refault_anon")
    rows = dict(line.split()[:2] for line in read("/proc/vmstat").splitlines() if len(line.split()) >= 2)
    return {k: int(rows[k]) for k in keys if k in rows}


def pressure():
    out = {}
    for what in ("cpu", "memory", "io"):
        for line in read(f"/proc/pressure/{what}").splitlines():
            m = re.match(r"(some|full) .*total=(\d+)", line)
            if m:
                out[f"{what} {m[1]}"] = int(m[2])
    return out


def clocks():
    now = {}
    for path in sorted(glob.glob("/sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq")):
        text = read(path).strip()
        if text.isdigit():
            now[path.split("/")[-2]] = int(text) // 1000
    for path in glob.glob("/sys/class/devfreq/*/cur_freq"):
        name = path.split("/")[-2]
        text = read(path).strip()
        if text.isdigit() and re.search(r"gpu|mali|ddr|dmc|bus", name, re.I):
            now[name] = int(text) // 1000000
    return now


SYSTEM = re.compile(r"StatusBar|NavigationBar|Gesture|ScreenDecor|RoundedCorner|Wallpaper|InputMethod|Dim|Blur|"
                    r"Display|Background|com\.android\.|com\.miui\.|com\.xiaomi\.|miui\.|idroid", re.I)


def layer_name(line):
    """A layer's name, where it is iDroid's or the system's; another app's stays out of the report."""
    m = re.search(r"0x[0-9a-f]+\s*\((.*)\)\s*$", line)
    name = m.group(1) if m else ""
    return name[:110] if SYSTEM.search(name) else "(another app's layer)"


def forced(lines):
    """Who has the GPU compose the panel: each layer that is forced to or blurs, and iDroid's in full."""
    out = ["-- layers that are forced, blur or have corners"]
    ours = []
    starts = [i for i, l in enumerate(lines) if re.search(r"(Output Layer|LayerFE) 0x", l)]
    for n, i in enumerate(starts):
        block = lines[i:min(starts[n + 1] if n + 1 < len(starts) else i + 45, i + 45)]
        text = " ".join(block[1:])
        name, kind = layer_name(block[0]), "out" if "Output Layer" in block[0] else "app"
        why = []
        if "forceClientComposition=true" in text:
            why.append("forced")
        blur = re.search(r"backgroundBlurRadius=([1-9]\d*)", text)
        if blur:
            why.append("blur " + blur.group(1))
        if re.search(r"blurRegions?=\[?[^\]\s]", text):
            why.append("blur regions")
        if why and len(out) < 40:
            out.append(f"{kind} {name}: {', '.join(why)}")
        if "idroid" in name.lower() and len(ours) < 90:
            ours += ["", kind + " " + name] + ["    " + x.strip()[:240] for x in block[1:] if x.strip()][:30]
    out += ["-- iDroid's layers in full"] + ours + ["-- other places that may say why"]
    word = re.compile(r"cornerRadius|roundedCorner|shadowRadius|colorTransform|disableHWC|DisableHWC|"
                      r"clientCompositionForced|forceClient|h/w composer|GPU.?composition", re.I)
    more = 0
    for i, line in enumerate(lines):
        near = " ".join(lines[max(0, i - 6):i + 1])
        if word.search(line) and ("idroid" in near.lower() or re.search(r"disableHWC|h/w composer", line, re.I)):
            out.append(line.strip()[:240])
            more += 1
            if more >= 30:
                break
    return out


def overlays_off():
    """SurfaceFlinger's own answer whether the developer option turned hardware overlays off (it only reads)."""
    try:
        said = subprocess.run(["/system/bin/service", "call", "SurfaceFlinger", "1010"], timeout=5,
                              env={"PATH": "/system/bin"}, stdout=subprocess.PIPE,
                              stderr=subprocess.DEVNULL).stdout.decode("utf-8", "replace")
    except (OSError, subprocess.TimeoutExpired) as e:
        return [f"overlay switch: {e}"]
    return ["overlay switch (the fifth number is 1 where overlays are off): " + " ".join(said.split())[:200]]


def composition():
    """The composer's lines for iDroid's layers alone, and how many layers go each way."""
    env = {"PATH": "/system/bin:/system/xbin"}
    try:
        text = subprocess.run(["/system/bin/dumpsys", "SurfaceFlinger"], env=env, timeout=10,
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL).stdout.decode("utf-8", "replace")
    except (OSError, subprocess.TimeoutExpired) as e:
        return [f"dumpsys: {e}"]
    lines = text.splitlines()
    out = []
    for word in ("CLIENT", "DEVICE", "SOLID_COLOR"):
        out.append(f"{word}: {sum(1 for l in lines if re.search(rf'{chr(92)}b{word}{chr(92)}b', l))} lines")
    # Why each layer goes its way: SurfaceFlinger's own state of it.
    for i, line in enumerate(lines):
        if "Output Layer" in line and "idroid" in line.lower():
            out.append(line.strip()[:160])
            out += ["    " + x.strip()[:260] for x in lines[i + 1:i + 14]
                    if re.search(r"omposition|sourceCrop|displayFrame|dataspace|hwc", x)]
    for i, line in enumerate(lines):
        if "dev.idroid.panel" not in line and "iDroid" not in line:
            continue
        near = " / ".join(x.strip() for x in lines[i:i + 3])
        if re.search(r"\b(CLIENT|DEVICE)\b", near):
            out.append(near[:330])
        if len(out) >= 40:
            break
    for line in lines:
        if re.search(r"(usesClientComposition|usesDeviceComposition|flipClientTarget|refresh.?rate:)", line):
            out.append(line.strip()[:200])
        if len(out) >= 52:
            break
    return out + overlays_off() + forced(lines)


def main():
    if os.geteuid() != 0:
        print("需要 root：请用给你的整条命令运行。")
        return
    print(f"准备好：5 秒后开始，请切回 iDroid 一直滑动，共 {SECONDS} 秒。", flush=True)
    time.sleep(5)
    procs = processes()
    before, vm0, psi0, start = threads(procs), vmstat(), pressure(), time.time()
    rates, layers = [], []
    while time.time() - start < SECONDS:
        rates.append(clocks())
        if len(rates) == 10:
            layers = composition()
        time.sleep(1)
    spent = time.time() - start
    after, vm1, psi1 = threads(procs), vmstat(), pressure()
    report = [f"iDroid frames probe, {spent:.1f} s, {len(procs)} processes", "", "== CPU% / waiting for a CPU% : process, thread"]
    rows = []
    for key, (name, thread, ran, waited) in after.items():
        old = before.get(key)
        if old:
            rows.append(((ran - old[2]) / spent / 1e7, (waited - old[3]) / spent / 1e7, name, thread))
    for ran, waited, name, thread in sorted(rows, key=lambda r: -(r[0] + r[1]))[:32]:
        report.append(f"{ran:5.1f} {waited:5.1f}  {name} : {thread}")
    report += ["", "== stalled, % of the time"]
    report += [f"{k}: {(psi1[k] - psi0.get(k, 0)) / spent / 1e4:.2f}" for k in psi1]
    report += ["", "== memory, a second"]
    report += [f"{k}: {(vm1[k] - vm0.get(k, 0)) / spent:.0f}" for k in vm1]
    report += ["", "== clocks, MHz: lowest / middle / highest"]
    for name in sorted({n for r in rates for n in r}):
        got = sorted(r[name] for r in rates if name in r)
        report.append(f"{name}: {got[0]} / {got[len(got) // 2]} / {got[-1]}")
    report += ["", "== composition"] + layers
    text = "\n".join(report) + "\n"
    print(text)
    try:
        with open(OUT, "w") as f:
            f.write(text)
        print("已保存到 手机存储/Download/idroid-frames.txt")
    except OSError as e:
        print(f"没有存成文件（{e}），请复制上面的文字。")


if __name__ == "__main__":
    main()
