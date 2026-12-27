#!/usr/bin/env python3
"""Fast (<1s) read-only X-ray of iPhone Duo (V68AP / 24B91034):
1. Dumps Managed & mobile Preferences plists to see why backboardd still uses 2-plane b3a8.
2. Reads dyld_shared_cache_arm64e_x1 image table for MediaCapture/ISP and target frameworks.
3. Prints surrounding strings around CAEnableDeepFramebuffer, AppleCamera/AppleH16CamIn,
   and ISPCaptureDeviceCreate/H16ISPCaptureDeviceCreate.
4. Dumps disp0/dispsec property names from registry.bin.
"""
import os
import plistlib
import struct

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"
DYLD_DIR = os.path.join(ROOT, "private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld")

print("=== 1. PREFS CONTENTS ===")
for rel in [
    "private/var/Managed Preferences/mobile/.GlobalPreferences.plist",
    "private/var/Managed Preferences/mobile/com.apple.backboardd.plist",
    "private/var/mobile/Library/Preferences/.GlobalPreferences.plist",
    "private/var/mobile/Library/Preferences/com.apple.backboardd.plist",
]:
    p = os.path.join(ROOT, rel)
    if not os.path.exists(p):
        print(f"  {rel}: MISSING")
        continue
    try:
        d = plistlib.load(open(p, "rb"))
        print(f"  {rel}: {d}")
    except Exception as e:
        print(f"  {rel}: ERR {e} raw={open(p,'rb').read()[:200]!r}")

print("\n=== 2. DYLD SHARED CACHE IMAGE TABLE ===")
main_path = os.path.join(DYLD_DIR, "dyld_shared_cache_arm64e_x1")
with open(main_path, "rb") as f:
    hdr = f.read(0x400)
magic = hdr[:16].rstrip(b"\x00").decode("ascii", "ignore")
mapping_off, mapping_cnt, img_off, img_cnt = struct.unpack_from("<IIII", hdr, 16)
# Newer dyld_cache_header also has imagesOffset/Count at 0x1c0 if img_off == 0
if img_cnt == 0 and len(hdr) >= 0x1d0:
    img_off, img_cnt = struct.unpack_from("<II", hdr, 0x1c0)
print(f"  magic={magic} img_off={hex(img_off)} img_cnt={img_cnt}")

interesting = (
    b"MediaCapture", b"mediacapture", b"CMCapture", b"QuartzCore",
    b"FrontBoardServices", b"PosterBoardServices", b"PhotosFormats",
)
with open(main_path, "rb") as f:
    f.seek(img_off)
    entries = f.read(img_cnt * 32)
    # Read paths lazily
    for i in range(img_cnt):
        addr, mod_time, inode, path_off, pad = struct.unpack_from("<QQQII", entries, i * 32)
        f.seek(path_off)
        raw = f.read(256).split(b"\x00", 1)[0]
        if any(k in raw for k in interesting):
            print(f"  img[{i}] addr={hex(addr)} {raw.decode('ascii', 'ignore')}")


def dump_nearby(subcache, needle, radius=512):
    fp = os.path.join(DYLD_DIR, subcache)
    data = open(fp, "rb").read()
    idx = 0
    found = 0
    while found < 3:
        pos = data.find(needle, idx)
        if pos < 0:
            break
        found += 1
        lo = max(0, pos - radius)
        hi = min(len(data), pos + len(needle) + radius)
        seg = data[lo:hi]
        strs = [s.decode("ascii", "ignore") for s in seg.split(b"\x00") if len(s) >= 4 and all(32 <= b < 127 for b in s)]
        print(f"  [{subcache}@{hex(pos)}] nearby({needle.decode()}): {strs}")
        idx = pos + len(needle)


print("\n=== 3. SURROUNDING STRINGS ===")
dump_nearby("dyld_shared_cache_arm64e_x1.01", b"CAEnableDeepFramebuffer", 384)
dump_nearby("dyld_shared_cache_arm64e_x1.11", b"AppleH16CamIn", 256)
dump_nearby("dyld_shared_cache_arm64e_x1.13", b"ISPCaptureDeviceCreate", 384)
dump_nearby("dyld_shared_cache_arm64e_x1.13", b"H16ISPCaptureDeviceCreate", 384)
dump_nearby("dyld_shared_cache_arm64e_x1.13", b"/System/Library/MediaCapture/", 384)

print("\n=== 4. REGISTRY DISP0/DISPSEC CHECK ===")
reg = open(os.path.join(ROOT, "System/Library/Caches/idroid/registry.bin"), "rb").read()
for kw in [b"disp0", b"dispsec", b"color-elements", b"enable-deep", b"extended-color", b"gamut", b"pixel-format", b"edr", b"HDR", b"AppleCamera", b"iDroidCamera"]:
    c = reg.count(kw)
    if c:
        print(f"  reg count({kw.decode()}): {c}")
