#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read only: what the memory of iDroid's processes is, by kind of mapping, in MB.

For the GPU host and for every iOS process together: Rss, Pss (a page shared by n processes counts
1/n in each, so these may be added up), Anonymous (a process's own copies) and Swap. Prints kinds
of mapping and program names only, never a path below /data. Takes a minute at the most.
"""
import os
import re
import sys
import time
from collections import defaultdict

FIELDS = {b"Rss:": 0, b"Pss:": 1, b"Anonymous:": 2, b"SwapPss:": 3}
HEAD = re.compile(rb"^[0-9a-f]+-[0-9a-f]+ ")
SAFE = re.compile(r"[^\w .:\-\[\]]")
LIMIT_S = 60


def kind(path):
    if not path:
        return "anonymous"
    if path.startswith("[anon:"):
        return SAFE.sub("?", path)[:48]
    if path.startswith("["):
        return "stack and vdso"
    if path.startswith("/memfd:"):
        return "memfd " + SAFE.sub("?", path[7:].split(" ")[0])[:32]
    if path.startswith("/dev/"):
        return "device " + SAFE.sub("?", path[5:].split(" ")[0])[:24]
    if path.startswith("/dmabuf") or path.startswith("anon_inode:"):
        return SAFE.sub("?", path.strip("/").split(" ")[0])[:24]
    if "dyld_shared_cache" in path:
        return "iOS shared cache"
    if path.startswith(("/system", "/apex", "/vendor", "/product", "/odm")):
        return "Android libraries"
    if "/.ikernel-shm/" in path:
        return "iOS shared memory objects"
    if "/reims-vgpu" in path or "pipelines-" in path:
        return "GPU cache files"
    if path.endswith((".so", ".apk")) or "/base.apk" in path:
        return "iDroid's programs"
    if "/Library/Caches/" in path or "/tmp/" in path:
        return "iOS files: caches"
    if "/System/" in path or "/usr/" in path or "/Applications/" in path:
        return "iOS files: system"
    return "iOS files: other" if path.startswith("/data") else "other"


def smaps(pid, into):
    """Adds the process's mappings to `into`, and returns its own total."""
    total, at = [0] * 4, None
    with open(f"/proc/{pid}/smaps", "rb") as f:
        for line in f:
            if HEAD.match(line):
                part = line.rstrip(b"\n").split(None, 5)
                at = into[kind(part[5].decode("utf-8", "replace") if len(part) > 5 else "")]
                continue
            word = line.split(None, 2)
            i = FIELDS.get(word[0])
            if i is not None and at is not None:
                at[i] += int(word[1])
                total[i] += int(word[1])
    return total


def table(title, rows, count):
    print(f"\n{title}\n{'Rss':>7} {'Pss':>7} {'own':>7} {'swap':>7}")
    shown = sorted(rows, key=lambda r: -(r[1][1] + r[1][3]))
    for name, v in shown[:count]:
        print("".join(f"{x // 1024:>7} " for x in v) + name)
    print("".join(f"{sum(r[1][i] for r in shown) // 1024:>7} " for i in range(4)) + "TOTAL")


def main():
    end = time.monotonic() + LIMIT_S
    host, guest = [], []
    for name in os.listdir("/proc"):
        if not name.isdigit():
            continue
        try:
            exe = os.readlink(f"/proc/{name}/exe")
        except OSError:
            continue
        if "libgpuhost.so" in exe:
            host.append(name)
        elif "libikernel.so" in exe:
            guest.append(name)
    if not host or not guest:
        sys.exit("iDroid is not running, or this was not run as root")
    with open("/proc/meminfo") as f:
        for line in f:
            if line.startswith(("MemAvailable", "SwapTotal", "SwapFree")):
                print(line.strip())
    kinds = defaultdict(lambda: [0] * 4)
    for pid in host:
        smaps(pid, kinds)
    table("GPU host, MB", kinds.items(), 16)
    kinds, programs, done = defaultdict(lambda: [0] * 4), [], 0
    for pid in sorted(guest, key=int):
        if time.monotonic() > end:
            break
        try:
            with open(f"/proc/{pid}/comm") as f:
                name = SAFE.sub("?", f.read().strip())[:16]
            programs.append((name, smaps(pid, kinds)))
            done += 1
        except OSError:
            continue  # it ended meanwhile
    table(f"iOS, {done} of {len(guest)} processes together, MB", kinds.items(), 20)
    table("iOS, by program, MB", programs, 20)


if __name__ == "__main__":
    main()
