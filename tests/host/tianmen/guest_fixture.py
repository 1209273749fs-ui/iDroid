# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate two tiny self-contained arm64 Mach-O fixtures. No system files."""
import struct

PAGE = 16384
ENTRY = 4096


def image(kind, code):
    base = 0x100000000 if kind == 2 else 0
    segment = struct.pack('<II16sQQQQIIII', 0x19, 72, b'__TEXT', base, PAGE,
                          0, PAGE, 5, 5, 0, 0)
    thread = struct.pack('<4I34Q', 5, 288, 6, 68, *([0]*32), base+ENTRY, 0)
    header = struct.pack('<8I', 0xfeedfacf, 0x100000c, 0, kind, 2,
                         len(segment)+len(thread), 0, 0)
    return ((header+segment+thread).ljust(ENTRY, b'\0') + code).ljust(PAGE, b'\0')


def build(directory, status):
    if not 1 <= status < 126:
        raise ValueError("expected nonzero fixture status")
    directory.mkdir()
    # Our linker stub: load the executable header from the Darwin initial
    # stack, advance by our fixed entry offset, branch to the program.
    stub = struct.pack('<3I', 0xf94003e9, 0x91400529, 0xd61f0120)
    # Compute a 32x8 RGBA tile on the guest stack, no embedded image.
    # w3 = pixel index, w4 = blue, w5 = packed pixel, w6 = green.
    tile = struct.pack('<20I',
        0xd11003ff, 0x910003e1, 0x52800003, 0x52800004 | (status << 5),
        0x12001065, 0x531d70a5, 0x53057c66, 0x531b68c6,  # x*8, y*32
        0x2a0620a5, 0x2a0440a5, 0x32081ca5, 0xb8237825,  # pack and store
        0x11000463, 0x7104007f, 0x54fffec1,  # ++index until 256
        0xd2800020, 0xd2808002, 0xd2800090, 0xd4001001, 0x911003ff)  # write(1, sp, 1024), restore sp
    # mov w0, #status; mov x16, #1 (Darwin exit); svc #0x80
    program = struct.pack('<3I', 0x52800000 | (status << 5), 0xd2800030, 0xd4001001)
    # One empty, read-only cache mapping, no framework images.
    cache = bytearray(PAGE)
    struct.pack_into('<16sII', cache, 0, b'dyld_v1  arm64e', 512, 1)
    struct.pack_into('<Q', cache, 0xe8, PAGE)
    struct.pack_into('<QQQII', cache, 512, 0x180000000, PAGE, 0, 1, 1)
    (directory/'cache').write_bytes(cache)
    (directory/'dyld').write_bytes(image(7, stub))
    (directory/'hello').write_bytes(image(2, tile + program))


def frames(directory, clang):
    from pathlib import Path
    import subprocess
    obj = directory / 'frames.o'
    raw = directory / 'frames.bin'
    subprocess.run([clang, '--target=aarch64-linux-android29', '-c',
                    Path(__file__).with_name('frames.S'), '-o', obj], check=True)
    subprocess.run([clang.with_name('llvm-objcopy' + clang.suffix), '-O', 'binary',
                    '--only-section=.text', obj, raw], check=True)
    code = raw.read_bytes()
    if not 0 < len(code) <= PAGE - ENTRY:
        raise ValueError("invalid frame program")
    (directory/'sequence').write_bytes(image(2, code))


if __name__ == '__main__':
    from pathlib import Path
    import sys
    build(Path(sys.argv[1]), int(sys.argv[2]))
