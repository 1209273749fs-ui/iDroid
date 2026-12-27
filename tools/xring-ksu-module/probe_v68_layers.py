#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Which layer has SurfaceFlinger's GPU compose the whole panel (run as root while iDroid shows).

A visible layer that blurs what is behind it forces every layer below it to be composed by the
GPU, and a layer with rounded corners is composed so itself. This lists the layers of each
display from back to front, and the visible ones that blur, are rounded or have a shadow. It only
reads. A layer's name is written only where it is the system's, iDroid's or one of those.
"""
import os
import re
import subprocess
import time

OUT = "/sdcard/Download/idroid-layers.txt"
SYSTEM = re.compile(r"StatusBar|NavigationBar|Gesture|ScreenDecor|RoundedCorner|Wallpaper|InputMethod|Dim|Blur|"
                    r"Background|com\.android\.|com\.miui\.|com\.xiaomi\.|miui\.|idroid", re.I)


def dump():
    said = subprocess.run(["/system/bin/dumpsys", "SurfaceFlinger"], timeout=10,
                          env={"PATH": "/system/bin:/system/xbin"},
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    return said.stdout.decode("utf-8", "replace").splitlines()


def shown_name(name):
    return name[:130] if SYSTEM.search(name) else "(another app's layer)"


def order(lines):
    """Each display's layers from back to front, with who is forced to the GPU."""
    out, n = [], 0
    starts = [i for i, l in enumerate(lines) if "Output Layer 0x" in l]
    for k, i in enumerate(starts):
        if k == 0 or any(re.search(r"Composition RenderSurface|isEnabled=|^\s*Display \d+", x)
                         for x in lines[starts[k - 1]:i]):
            head = next((x.strip() for x in reversed(lines[max(0, i - 60):i]) if "isEnabled=" in x), "")
            out.append(f"-- a display: {head[:120]}")
            n = 0
        n += 1
        block = " ".join(lines[i:min(i + 40, starts[k + 1] if k + 1 < len(starts) else i + 40)])
        m = re.search(r"0x[0-9a-f]+\s*\((.*)\)\s*$", lines[i])
        kind = re.search(r"composition=(\w+)", block)
        out.append(f"{n:3} {'FORCED' if 'forceClientComposition=true' in block else 'free  '} "
                   f"{kind.group(1) if kind else '?':12} {shown_name(m.group(1) if m else '?')}")
    return out[:80]


def effects(lines):
    """Layers that blur, are rounded or have a shadow, from SurfaceFlinger's front end."""
    out = []
    heads = [i for i, l in enumerate(lines) if re.match(r"\s*Layer \[\d+", l)]
    for k, i in enumerate(heads):
        block = lines[i:min(i + 14, heads[k + 1] if k + 1 < len(heads) else i + 14)]
        text = " ".join(block)
        if re.search(r"\binvisible\b", text):
            continue
        why = re.findall(r"(?:background)?[bB]lur\w*(?:\.size\(\))?\s*[=:{]\s*\{?[1-9][\w.,{} ]{0,20}"
                         r"|roundedCorner\{[^}]*\}|shadow\w*(?:\.length)?\s*[=:]\s*[1-9][\d.]*"
                         r"|stretchEffect\S{0,40}|edgeExtension\S{0,40}|borderSettings\S{0,40}", text)
        if why:
            out.append(block[0].strip()[:150])
            out += ["      " + w.strip()[:140] for w in dict.fromkeys(why)]
    return out[:90]


def others(lines):
    out = []
    for line in lines:
        if re.search(r"colorTransform|olor[ _]?[mM]atrix|supportsBackgroundBlur|disableBlurs?\b|blurs? (are|is) ", line):
            text = line.strip()[:200]
            if text not in out:
                out.append(text)
    # Any blur at all, where the format above differs on this phone.
    for i, line in enumerate(lines):
        if re.search(r"[bB]lur\w*(\.size\(\))?\s*[=:]\s*[1-9]", line):
            text = f"line {i}: {line.strip()[:200]}"
            if text not in out:
                out.append(text)
    return out[:30]


def main():
    if os.geteuid() != 0:
        print("需要 root：请用给你的整条命令运行。")
        return
    print("准备好：5 秒后开始，请切回 iDroid 桌面左右滑。这里只需约 10 秒，"
          "想测流畅度就继续滑满 30 秒，帧数由 iDroid 自己记在日志里。", flush=True)
    time.sleep(5)
    report = ["iDroid layers probe"]
    for sample in range(2):
        try:
            lines = dump()
        except (OSError, subprocess.TimeoutExpired) as e:
            report.append(f"dumpsys: {e}")
            continue
        report += ["", f"== sample {sample + 1}: from back to front"] + order(lines)
        report += ["-- layers with an effect"] + effects(lines) + ["-- others"] + others(lines)
        time.sleep(4)
    text = "\n".join(report) + "\n"
    print(text)
    try:
        with open(OUT, "w") as f:
            f.write(text)
        print("已保存到 手机存储/Download/idroid-layers.txt")
    except OSError as e:
        print(f"没有存成文件（{e}），请复制上面的文字。")


if __name__ == "__main__":
    main()
