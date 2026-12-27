#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read-only 24B91034 UIKitCore diagnostics. No Journal container or user data."""
from pathlib import Path
import re
import struct

BASE = Path("/data/user/0/dev.idroid.panel/files/duo/root/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld")
NAME = "dyld_shared_cache_arm64e_x1"
UUID = "fc6d6d5139133c879f9daff2afe3e936"
PC = 0x1862400D8
LR = 0x186240068


def read(path, offset, count):
    with path.open("rb") as f:
        f.seek(offset)
        return f.read(count)


def mappings(folder):
    if read(folder / NAME, 0x58, 16).hex() != UUID:
        raise ValueError("固件缓存版本不匹配，已停止")
    for path in sorted(folder.glob(NAME + "*")):
        if path.is_symlink() or not path.is_file():
            continue
        header = read(path, 0, 32)
        if len(header) != 32 or not header.startswith(b"dyld_v1"):
            continue
        off, count = struct.unpack_from("<II", header, 16)
        if not 1 <= count <= 256:
            continue
        for start, length, offset, _, _ in struct.iter_unpack("<QQQII", read(path, off, count * 32)):
            yield start, start + length, path, offset


def fetch(maps, addr, size):
    for start, end, path, offset in maps:
        if start <= addr and addr + size <= end:
            return read(path, offset + addr - start, size)
    return b""


def references(code, base):
    # Only adjacent ADRP+ADD or ADR. These are candidate constant addresses.
    prev = None
    for i, (op,) in enumerate(struct.iter_unpack("<I", code)):
        pc = base + i * 4
        if prev and op & 0xff800000 == 0x91000000 and (op >> 5) & 31 == prev[0]:
            yield pc, prev[1] + (((op >> 10) & 4095) << (12 if op & (1 << 22) else 0))
        prev = None
        if op & 0x1f000000 == 0x10000000:
            imm = ((op >> 5) & 0x7ffff) * 4 + ((op >> 29) & 3)
            if imm >= 1 << 20:
                imm -= 1 << 21
            if op >> 31:
                prev = op & 31, (pc & ~4095) + imm * 4096
            else:
                yield pc, pc + imm


def main(folder=BASE):
    maps = list(mappings(folder))
    start = PC - 512
    code = fetch(maps, start, 544)
    if len(code) != 544 or struct.unpack_from("<I", code, 512)[0] & 0xffe0001f != 0xd4200000:
        raise ValueError("未识别到预期 UIKitCore 断点，已停止")
    print("24B91034 UIKitCore 断点位置已确认")
    # Include fixed static addresses seen in the v33 crash. Never read process memory.
    seen = set()
    for origin, addr in list(references(code, start)) + [(0, 0x1EDFDD010), (0, 0x1EE042E30)]:
        if addr in seen:
            continue
        seen.add(addr)
        data = fetch(maps, addr, 224)
        strings = re.findall(rb"[ -~]{5,160}", data)
        hints = [s.decode("ascii") for s in strings if re.search(
            rb"image|resource|asset|color|symbol|bundle|fatal|unexpected|nil|\.swift|journal|icon|font|gamut|style|assert", s, re.I)]
        if hints:
            print(f"{hex(origin) if origin else 'v33'} -> {addr:#x}", hints[:3])
    for addr in (LR - 4, PC - 4):
        op = struct.unpack_from("<I", code, addr - start)[0]
        if op >> 26 == 0x25:
            rel = (op & 0x3ffffff) * 4
            target = addr + (rel if rel < 1 << 27 else rel - (1 << 28))
            print(f"调用 {addr:#x} -> {target:#x}")
    print("检查完成，静态线索不能单独证明崩溃原因。")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, struct.error) as exc:
        raise SystemExit(f"检查停止：{exc}")
