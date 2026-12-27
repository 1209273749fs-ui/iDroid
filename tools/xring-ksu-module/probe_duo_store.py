#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read only Duo service configuration and two bounded log tails. No raw output."""
import os
import plistlib
import re
import stat
import time
from collections import Counter
from pathlib import Path

HOME = Path("/data/user/0/dev.idroid.panel/files/duo")
JOBS = ("amsaccountsd", "appstored", "itunesstored", "jetpackassetd",
        "akd", "adid", "appleaccountd", "ctkd", "apsd")
NAMES = JOBS + ("AppStore", "accountsd", "mobileactivationd", "installd")
AUTH = re.compile(rb"ikernel: account error in (\w+): AKAuthenticationServerError(?:Domain)? -22410")
EXIT = re.compile(rb"ikernel: jetsam: pid \d+ \([^\n,]+/(\w+), host \d+\) (shed |idle-exit )")
CRASH = re.compile(rb"ikernel: guest .{1,80}? \([^\n]+/(\w+) pid \d+\): signal \d+ ")
NAME = {s.encode(): s for s in NAMES}


def read_file(path, limit, tail=False):
    # Refuse links outside the guest directory and do not wait on FIFOs.
    if not path.resolve().is_relative_to(HOME.resolve()):
        raise OSError()
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as f:
        st = os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode) or (not tail and st.st_size > limit):
            raise OSError()
        start = max(st.st_size - limit, 0)
        f.seek(start)
        data = f.read(limit)
        return (data.partition(b'\n')[2] if start else data), st.st_mtime, bool(start)


def plist(path):
    try:
        doc = plistlib.loads(read_file(path, 48 << 20)[0])
        if isinstance(doc, dict):
            return doc
    except (OSError, ValueError, RuntimeError, plistlib.InvalidFileException):
        pass
    return None


def configs():
    root = HOME / "root"
    cache = root / "System/Library/xpc/launchd.plist"
    disabled = plist(root / "private/var/db/com.apple.xpc.launchd/disabled.plist")
    if disabled is None:
        print("禁用清单不可读或不存在，无法判断额外禁用项")
    else:
        print("明确禁用", " ".join(j for j in JOBS if disabled.get("com.apple." + j)) or "未见")
    for title, path in (("当前", cache), ("备份", cache.with_suffix(".plist.orig"))):
        jobs = (plist(path) or {}).get("LaunchDaemons")
        if not isinstance(jobs, dict) or not jobs:
            print(title, "任务表不可用")
            continue
        index = {j["Label"]: j for j in jobs.values()
                 if isinstance(j, dict) and isinstance(j.get("Label"), str)}
        if not index:
            print(title, "无法识别任务表")
            continue
        missing = [j for j in JOBS if "com.apple." + j not in index]
        print(title, "未找到的任务标签", " ".join(missing) or "无")
        services = index.get("com.apple.amsaccountsd", {}).get("MachServices")
        print(title, "商店账号接口", "有" if isinstance(services, dict)
              and "com.apple.xpc.amsaccountsd" in services else "未见")


def report(data):
    events = Counter()
    for line in data.split(b'\n')[:-1]:
        if len(line) > 2048:
            continue
        for pattern, label in ((AUTH, "认证-22410"), (EXIT, "回收"), (CRASH, "异常信号")):
            m = pattern.fullmatch(line) if pattern is AUTH else pattern.match(line)
            if m and m[1] in NAME:
                if pattern is EXIT and m[2] == b"idle-exit ":
                    label = "空闲退出"
                events[(NAME[m[1]], label)] += 1
                break
    return "，".join(f"{name} {kind}×{n}" for (name, kind), n in events.items()) or "未见匹配记录"


def main():
    print("Duo 商店检查 · 只读 · 日志时间为最后写入时间")
    try:
        configs()
    except Exception:
        print("服务配置无法解析")
    for title, name in (("本次", "ikernel.log"), ("上次", "ikernel.previous.log")):
        try:
            data, stamp, clipped = read_file(HOME / name, 8 << 20, True)
            print(title, time.strftime("%m-%d %H:%M", time.localtime(stamp)),
                  "末尾8MB" if clipped else "", report(data))
        except Exception:
            print(title, "无可读日志")
    print("任务标签和日志仅供排查，不代表服务正在运行或已登录。")


if __name__ == "__main__":
    main()
