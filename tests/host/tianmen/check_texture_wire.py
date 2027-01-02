# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare target AArch64 packet bytes against the frozen little-endian ABI, no device."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile

SOURCE = b"""
#include "texture_probe.hpp"
struct Fixture {
  tmprobe::SurfaceTexture from, to;
  tmprobe::Copy blit;
};
__attribute__((section(".testwire"),used))
static constexpr Fixture sample{
  tmprobe::texture(104, 1, 103, 15),
  tmprobe::texture(105, 2, 102, 11),
  tmprobe::copy(101, 0x20000, 0x10000)
};
"""

def golden():
    def pack(fmt, *args):
        return struct.pack("<"+fmt, *args)
    def texture(obj, resource, buffer, surface):
        return (pack("II6QII", 521, 160, 0, obj, resource, buffer, 0, 7680, surface, 0)
                + pack("12IQ", 70, 2, 1920, 1080, 1, 1, 1, 1, 1, 0, 0x05040302, 0, 2**64-1)
                + pack("4I2Q2I", 0x52474241, 0, 1920, 1080, 0, 0, 0, 0))
    return (texture(104, 1, 103, 15) + texture(105, 2, 102, 11)
            + pack("II4Q", 768, 248, 1, 101, 106, 208)
            + pack("HHIQQII", 7, 0, 32, 0x20000, 1, 2, 0)
            + pack("HHIQQII", 7, 0, 32, 0x10000, 1, 3, 0)
            + pack("HHIHHI", 3, 0, 8, 12293, 0, 128)
            + pack("15Q", 104, 105, 0, 0, 0, 0, 0, 1920, 1080, 1, 0, 0, 0, 0, 0)
            + pack("HHI", 4, 0, 8))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("clang", type=Path)
    parser.add_argument("wire_include", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as d:
        obj = Path(d)/"packet.o"
        packet = Path(d)/"packet.bin"
        subprocess.run([args.clang, "--target=aarch64-linux-android33", "-std=c++20",
                        "-I", args.wire_include, "-I", Path(__file__).resolve().parent,
                        "-x", "c++", "-c", "-", "-o", obj], input=SOURCE, check=True)
        subprocess.run([args.clang.with_name("llvm-objcopy"+args.clang.suffix),
                        "--dump-section", ".testwire="+str(packet), obj], check=True)
        got = packet.read_bytes()
    want = golden()
    if got != want:
        mismatch = next((i for i,(a,b) in enumerate(zip(got,want)) if a != b),
                        min(len(got),len(want)))
        raise ValueError(f"first mismatch at byte {mismatch}, sizes {len(got)} / {len(want)}")
    print(f"wire OK ({len(got)} bytes)")

if __name__ == "__main__":
    main()
