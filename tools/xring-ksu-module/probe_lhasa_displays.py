#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only display comparison. Keep only state, dimensions and display flags."""
import re
import subprocess
import time


def query(*args):
    try:
        result = subprocess.run(["/system/bin/" + args[0], *args[1:]], timeout=3,
                                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                encoding="utf-8", errors="replace")
        return result.stdout if result.returncode == 0 else ""
    except (OSError, subprocess.TimeoutExpired):
        return ""


def states(text):
    # DeviceState.toString varies across Android releases and vendor builds.
    found = []
    for part in re.split(r"(?i)\b(?:DeviceState|Configuration)\s*\{", text):
        ident = re.search(r"(?i)\b(?:m?identifier|id)\s*[:=]\s*(-?\d+)", part)
        name = re.search(r"""(?i)\bm?name\s*[:=]\s*['"]?([A-Za-z0-9_ -]{1,60})""", part)
        if ident and name and name.start() - ident.start() in range(1, 96):
            pair = ident[1] + ":" + name[1].strip()
            if pair not in found:
                found.append(pair)
    return ", ".join(found[:24]) or "?"


def panels(text):
    found = set()
    for line in text.splitlines():
        if "DisplayDeviceInfo{" in line:
            kind = "设备"
        elif "DisplayInfo{" in line and "mBaseDisplayInfo" in line:
            kind = "逻辑屏"
        else:
            continue
        size = re.search(r"\b(?:real )?(\d{3,5})\s*x\s*(\d{3,5})\b", line)
        power = re.search(r"\bstate[ =]+([A-Z_]+)", line)
        if not size or not power:
            continue
        ident = re.search(r"\bdisplayId[ =]+(\d+)", line)
        flags = [flag for flag in ("PRESENTATION", "PRIVATE", "OWN_CONTENT_ONLY")
                 if "FLAG_" + flag in line]
        found.add(f"{kind}#{ident[1] if ident else '-'} {size[1]}x{size[2]} {power[1]} " +
                  ",".join(flags))
    return " | ".join(sorted(found)) or "?"


def snapshot():
    status = query("dumpsys", "device_state")
    parts = []
    for line in status.splitlines():
        key = line.split(":", 1)[0].split("=", 1)[0].lower()
        if "state" not in key or len(key) > 52:
            continue
        for marker in ("committed", "current", "base", "override"):
            if marker in key:
                value = states(line)
                if value != "?":
                    parts.append(marker + "=" + value)
                break
    return (" ".join(dict.fromkeys(parts)) or "?") + "\n" + panels(query("dumpsys", "display"))


def main():
    print("支持的状态", states(query("cmd", "device_state", "print-states")), flush=True)
    print("保持展开，切到小米相机，开启双屏预览约 12 秒，再关闭。", flush=True)
    start = time.monotonic()
    last = None
    for tick in range(15):
        time.sleep(max(0, start + 3 * tick - time.monotonic()))
        elapsed = round(time.monotonic() - start)
        if elapsed > 45:
            break
        current = snapshot()
        if current != last:
            print(f"[{elapsed}s] {current}", flush=True)
            last = current
    print("采样结束。问号表示系统没有返回可识别的信息。")


if __name__ == "__main__":
    main()
