#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Names the libraries that addresses of a recording lie in, on the phone, from the prepared shared
cache's own list of its images. Reads the headers only and prints names and offsets, no content.

  python3 name_addresses.py CACHE_DIR [NAME...] > names.txt

A NAME is .48+63efc00 (a file offset in dyld_shared_cache_arm64e_x1.48) or +18053d000 (an address);
without one, the hot spots of the v98 recording. Header fields: Apple's dyld_cache_format.h, by
offset (mappingOffset 0x10, mappingCount 0x14, imagesTextOffset 0x88, imagesTextCount 0x90).
"""
import struct
import sys

MAIN = "dyld_shared_cache_arm64e_x1"
HOT = {
    "Photos": ".48+63efc00 .48+63f0400 .01+77e4400 .48+63f2000 .48+6405400 .01+7c00800 .44+580f400 "
              ".44+5937800 .48+640ec00 .01+77d7400 .01+37b6c00 +18053d000 +18c1d5000",
    "SpringBoard": "+18c1d4800 +180405000 +180405800 .73+5b4d400 .73+5b50000 .73+5b54c00 .36+7c00800",
    "AppStore": ".01+371ac00 +181c5f800 +18040e000",
    "backboardd": "+1842a2400 +1842b0c00 +18429e400 +184298400 +1842dc000 +1842f4800 +1843ad800",
    "fileproviderd": "+18055f800 .07+5ac0000 .07+5a0d000 .07+5a3f400 +1805f9800 +180540000 +180616c00",
}


def header(path):
    with open(path, "rb") as f:
        head = f.read(0x400)
        if head[:4] != b"dyld":
            raise SystemExit(f"{path}: not a shared cache")
        at, count = struct.unpack_from("<II", head, 0x10)
        f.seek(at)
        rows = f.read(32 * count)
        return head, [struct.unpack_from("<QQQ", rows, 32 * i) for i in range(count)]


def images(path):
    head, _ = header(path)
    at, count = struct.unpack_from("<QQ", head, 0x88)
    out = []
    with open(path, "rb") as f:
        f.seek(at)
        rows = f.read(32 * count)
        for i in range(count):
            start, size, name = struct.unpack_from("<QII", rows, 32 * i + 16)
            f.seek(name)
            out.append((start, start + size, f.read(512).split(b"\0")[0].decode()))
    return out


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    where = sys.argv[1].rstrip("/") + "/" + MAIN
    listed = images(where)
    maps = {}
    groups = {"": " ".join(sys.argv[2:])} if len(sys.argv) > 2 else HOT
    for program, names in groups.items():
        for name in names.split():
            part, offset = name.split("+")
            address = int(offset, 16)
            if part:
                if part not in maps:
                    maps[part] = header(where + part)[1]
                hit = [a + address - o for a, n, o in maps[part] if o <= address < o + n]
                if not hit:
                    print(program, name, "outside its file's mappings")
                    continue
                address = hit[0]
            image = next(((p, address - a) for a, b, p in listed if a <= address < b), None)
            print(program, name, hex(address), "%s + %#x" % image if image else "no image's code")


main()
