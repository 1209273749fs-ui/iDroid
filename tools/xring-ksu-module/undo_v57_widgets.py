#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Undo v57's change to Home on the Duo (tools/fwprep/cache.go, 0x1C4F53D34), or redo it.

An older APK does not undo it: fwprep patches the cache in place and leaves what it does not
know. The stamp stays at duo-13, so fwprep does not patch it again either.
Run with iDroid closed: su -mm -c 'python3 undo_v57_widgets.py [redo] [DIR]'.
"""
import glob
import os
import struct
import sys

DIR = ("/data/user/0/dev.idroid.panel/files/duo/root/private/preboot/Cryptexes/OS/"
       "System/Library/Caches/com.apple.dyld")
ADDR = 0x1C4F53D34
OLD = struct.pack("<9I", 0xB00E4728, 0xF9410908, 0xA90023E0, 0xB0184468, 0x9138A101, 0x910003E0,
                  0x94C6A20D, 0xAA1303E0, 0x94C54A7B)
NEW = struct.pack("<9I", 0x94C54A83, 0xAA1303E0, 0x94C2D3A1, 0xAA0003F4, 0x94C5577F, 0x34000080,
                  0xAA1403E0, 0x52800022, 0x94C5D2BB)


def place(directory):
    for path in sorted(glob.glob(os.path.join(directory, "dyld_shared_cache_arm64e_x1*"))):
        with open(path, "rb") as f:
            head = f.read(0x200)
            if head[:7] != b"dyld_v1" or len(head) < 0x200:
                continue
            at, count = struct.unpack_from("<II", head, 0x10)
            f.seek(at)
            table = f.read(32 * count)
        for i in range(len(table) // 32):
            addr, size, offset = struct.unpack_from("<QQQ", table, 32 * i)
            if addr <= ADDR < addr + size:
                return path, offset + ADDR - addr
    return None, 0


def running():
    for path in glob.glob("/proc/[0-9]*/cmdline"):
        try:
            with open(path, "rb") as f:
                if b"dev.idroid.panel" in f.read(4096).split(b"\0")[0]:
                    return True
        except OSError:
            pass
    return False


def main():
    args = sys.argv[1:]
    redo = "redo" in args
    dirs = [a for a in args if a != "redo"]
    if not dirs and running():
        print("请先完全关闭 iDroid（在最近任务里划掉，或在系统设置里强行停止），再运行一次。什么都没有改。")
        return 1
    path, at = place(dirs[0] if dirs else DIR)
    if not path:
        print("没有找到 iPhone Duo 的系统文件，什么都没有改。")
        return 1
    was, now = (OLD, NEW) if redo else (NEW, OLD)
    with open(path, "r+b") as f:
        f.seek(at)
        got = f.read(len(was))
        if got == now:
            print("已经是这个状态，不用再改。")
            return 0
        if got != was:
            print("内容和预期的不同，为安全起见什么都没有改：" + got.hex())
            return 1
        f.seek(at)
        f.write(now)
        f.flush()
        os.fsync(f.fileno())
    print("完成：" + ("已重新打开小组件修复。" if redo else "已撤掉小组件修复。") + "现在可以打开 iDroid。")
    return 0


if __name__ == "__main__":
    sys.exit(main())
