#!/usr/bin/env python3
"""Read-only diagnostic for iPhone Duo (V68AP / 24B91034) on device:
1. Checks Managed Preferences (.GlobalPreferences.plist / com.apple.backboardd.plist)
2. Locates dyld_shared_cache_arm64e_x1 subcaches for CMCapture, QuartzCore, PosterBoard, PhotosFormats
3. Extracts exact strings & Mach-O image locations for:
   - V68 Camera (.mediacapture path, ISPCaptureDeviceCreate, AppleH16CamIn / AppleCamera, FigCapturePreloadShaders)
   - V68 Deep Framebuffer (CAEnableDeepFramebuffer, CADeviceUseCIF10, b3a8)
   - V68 Wallpaper save (PRSCodableImage / PFParallaxAssetResource / _FBSSnapshot)
"""
import os
import re
import struct

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"

print("=== 1. MANAGED PREFS ===")
for rel in [
    "private/var/Managed Preferences/mobile/.GlobalPreferences.plist",
    "private/var/Managed Preferences/mobile/com.apple.backboardd.plist",
    "private/var/Managed Preferences/root/.GlobalPreferences.plist",
    "private/var/mobile/Library/Preferences/.GlobalPreferences.plist",
    "private/var/mobile/Library/Preferences/com.apple.backboardd.plist",
]:
    p = os.path.join(ROOT, rel)
    if os.path.exists(p):
        raw = open(p, "rb").read()
        has_deep = b"CAEnableDeepFramebuffer" in raw
        has_cif10 = b"CADeviceUseCIF10" in raw
        print(f"  {rel}: {len(raw)}B deep={has_deep} cif10={has_cif10}")
    else:
        print(f"  {rel}: MISSING")

print("\n=== 2. LOCATE MAIN DYLD SHARED CACHE ===")
cache_dirs = set()
for base in [
    os.path.join(ROOT, "System/Library/Caches/com.apple.dyld"),
    os.path.join(ROOT, "System/Cryptexes/OS/System/Library/Caches/com.apple.dyld"),
    os.path.join(ROOT, "private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"),
]:
    if os.path.isdir(base):
        cache_dirs.add(os.path.realpath(base))

if not cache_dirs:
    for base in [os.path.join(ROOT, "System"), os.path.join(ROOT, "private/preboot")]:
        if not os.path.isdir(base):
            continue
        for r, _, fns in os.walk(base):
            if any(f.startswith("dyld_shared_cache") for f in fns):
                if "DriverKit" not in r:
                    cache_dirs.add(os.path.realpath(r))

print("  dirs:", sorted(cache_dirs))
main_files = []
for d in sorted(cache_dirs):
    for fn in sorted(os.listdir(d)):
        if fn.startswith("dyld_shared_cache_arm64e") and not fn.endswith((".idroid-islands", ".map", ".atlas", ".symbols")):
            main_files.append(os.path.join(d, fn))
print(f"  main subcaches: {len(main_files)} (first 3: {[os.path.basename(x) for x in main_files[:3]]})")

# Parse dyld_shared_cache main header to find exact subcache & VA of target dylibs
target_dylibs = [
    b"CMCapture.framework/CMCapture",
    b"QuartzCore.framework/QuartzCore",
    b"FrontBoardServices.framework/FrontBoardServices",
    b"PosterBoardServices.framework/PosterBoardServices",
    b"PhotosFormats.framework/PhotosFormats",
]

print("\n=== 3. FAST SUBCACHE SCAN ===")
needles = {
    "mediacapture": re.compile(rb"[A-Za-z0-9_./-]{0,45}(?:\.mediacapture|MediaCapture/)[A-Za-z0-9_./-]{0,30}"),
    "isp_create": re.compile(rb"[A-Za-z0-9_]{0,20}(?:ISPCaptureDevice|AppleH1[0-9]CamIn|AppleCamera|H16ISP|H17ISP|H13ISP)[A-Za-z0-9_]{0,30}"),
    "preload": re.compile(rb"[A-Za-z0-9_]{0,20}FigCapturePreloadShaders[A-Za-z0-9_]{0,20}"),
    "ca_deep": re.compile(rb"[A-Za-z0-9_]{0,15}(?:CAEnableDeepFramebuffer|CADeviceUseCIF10|DeepFramebuffer|UseCIF10|EnableHDR|ExtendedColorDisplay)[A-Za-z0-9_]{0,25}"),
}

hits = {k: {} for k in needles}  # key -> {string: subcache_basename}
dylib_where = {}

for fp in main_files:
    bn = os.path.basename(fp)
    try:
        with open(fp, "rb") as f:
            prev = b""
            off = 0
            while True:
                buf = f.read(8 * 1024 * 1024)
                if not buf:
                    break
                chunk = prev + buf
                for td in target_dylibs:
                    if td not in dylib_where and td in chunk:
                        dylib_where[td] = bn
                # Fast pre-filter before regex
                if b"mediacapture" in chunk or b"MediaCapture/" in chunk:
                    for m in needles["mediacapture"].finditer(chunk):
                        s = m.group(0).decode("ascii", "ignore")
                        hits["mediacapture"].setdefault(s, bn)
                if b"ISPCaptureDevice" in chunk or b"CamIn" in chunk or b"AppleCamera" in chunk or b"ISP" in chunk:
                    for m in needles["isp_create"].finditer(chunk):
                        s = m.group(0).decode("ascii", "ignore")
                        if len(hits["isp_create"]) < 60:
                            hits["isp_create"].setdefault(s, bn)
                if b"FigCapturePreloadShaders" in chunk:
                    for m in needles["preload"].finditer(chunk):
                        s = m.group(0).decode("ascii", "ignore")
                        hits["preload"].setdefault(s, bn)
                if b"DeepFramebuffer" in chunk or b"UseCIF10" in chunk:
                    for m in needles["ca_deep"].finditer(chunk):
                        s = m.group(0).decode("ascii", "ignore")
                        hits["ca_deep"].setdefault(s, bn)
                prev = buf[-128:]
                off += len(buf)
    except Exception as e:
        print(f"  ERR {bn}: {e}")

print("  target dylibs:", {k.decode(): v for k, v in dylib_where.items()})
for k, d in hits.items():
    print(f"\n--- {k} ({len(d)}) ---")
    for s, bn in sorted(d.items())[:35]:
        print(f"  [{bn}] {s}")
