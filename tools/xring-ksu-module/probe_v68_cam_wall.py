#!/usr/bin/env python3
"""Read-only (<3s) V68 (24B91034) camera & wallpaper diagnostic + symbol locator.
1. Checks Android CAMERA permission & recent iDroidCamera logcat.
2. Checks duo-2 cache stamp, iDr.mediacapture, camera-capabilities.json, V68/D27 AVCaptureSession.plist.
3. Queries dyld_shared_cache_arm64e_x1.symbols & target Mach-Os for exact VAs of:
   - BWImageQueueSinkNode / renderSampleBuffer:forInput:
   - FigCapturePreloadShaders / PrewarmThreadSafeSBPs
   - PRSCodableImage / PFParallaxAssetResource / PFFigEncodeCVPixelBuffer* / _FBSSnapshot
   - UTTypeHEIC / UTTypePNG
"""
import os
import plistlib
import re
import struct
import subprocess

PANEL = "/data/user/0/dev.idroid.panel"
ROOT = PANEL + "/files/duo/root"
DYLD_DIR = ROOT + "/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"


def sh(cmd):
    try:
        return subprocess.check_output(cmd, stderr=subprocess.STDOUT, timeout=5).decode("utf-8", "replace").strip()
    except Exception as e:
        return f"ERR: {e}"


print("=== 1. ANDROID CAMERA PERM & LOGCAT ===")
pkg = sh(["dumpsys", "package", "dev.idroid.panel"])
for line in pkg.splitlines():
    if "CAMERA" in line:
        print(" ", line.strip())
lc = sh(["logcat", "-d", "-t", "50", "-s", "iDroidCamera:*"])
lines = [l for l in lc.splitlines() if not l.startswith("---------")]
print(f"logcat iDroidCamera ({len(lines)} lines):")
for l in lines[-20:]:
    print(" ", l)

print("\n=== 2. FILES & PLIST ===")
for rel in [
    "System/Library/Caches/idroid/cache-patches.version",
    "System/Library/MediaCapture/ISP.mediacapture",
    "System/Library/MediaCapture/iDr.mediacapture",
    "System/Library/PrivateFrameworks/CMCapture.framework/V68/AVCaptureSession.plist",
    "System/Library/PrivateFrameworks/CMCapture.framework/D27/AVCaptureSession.plist",
]:
    p = os.path.join(ROOT, rel)
    if os.path.exists(p):
        extra = ""
        if rel.endswith(".version"):
            extra = " content=" + repr(open(p).read().strip())
        print(f"  OK {rel} ({os.path.getsize(p)}B){extra}")
    else:
        print(f"  MISSING {rel}")

caps = os.path.join(PANEL, "files/camera-capabilities.json")
print("  camera-capabilities.json:", open(caps).read().strip() if os.path.exists(caps) else "MISSING")

v68p = os.path.join(ROOT, "System/Library/PrivateFrameworks/CMCapture.framework/V68/AVCaptureSession.plist")
if os.path.exists(v68p):
    d = plistlib.load(open(v68p, "rb"))
    devs = d.get("AVCaptureDevices", [])
    print(f"  V68 AVCaptureDevices ({len(devs)}):")
    for x in devs:
        ms = x.get("MultiStream") or {}
        fmts = ms.get("FigCaptureStreamFormats") or {}
        presets = list((ms.get("AVCaptureSessionPresets") or {}).keys())
        comp_keys = {k: x[k] for k in x if any(w in k.lower() for w in ("compress", "lossless", "pixel", "8f0", "420", "format", "port"))}
        print(f"    name={x.get('uniqueName')} stream={x.get('iDroidStream')} port={x.get('iDroidPortType')} fmts={fmts} presets={len(presets)} comp={comp_keys}")
    common = d.get("AVCaptureDeviceCommonSettings") or {}
    c_comp = {k: common[k] for k in common if any(w in k.lower() for w in ("compress", "lossless", "pixel", "8f0", "420", "format", "preview", "vis", "metal", "isp"))}
    print("  V68 CommonSettings(filtered):", c_comp)

print("\n=== 3. DYLD SYMBOLS & TARGET FUNCTIONS ===")
sym_fp = os.path.join(DYLD_DIR, "dyld_shared_cache_arm64e_x1.symbols")
targets = [
    b"FigCapturePreloadShaders",
    b"PrewarmThreadSafeSBPs",
    b"BWImageQueueSinkNode",
    b"renderSampleBuffer:forInput:",
    b"PRSCodableImage",
    b"PFParallaxAssetResource",
    b"saveImage:toURL:error:",
    b"PFFigEncodeCVPixelBufferToData",
    b"PFFigEncodeCVPixelBufferToURL",
    b"PFFigJPEGDataFromImage",
    b"_FBSSnapshot",
    b"UTTypeHEIC",
    b"UTTypePNG",
    b"fcc_loadCaptureDeviceCreateFunction",
]

if os.path.exists(sym_fp):
    with open(sym_fp, "rb") as f:
        hdr = f.read(0x100)
        magic = hdr[:16].rstrip(b"\x00").decode("ascii", "replace")
        loc_off, loc_sz = struct.unpack_from("<QQ", hdr, 0x48)
        print(f"  .symbols magic={magic} localSymbolsOffset={hex(loc_off)} size={hex(loc_sz)}")
        if loc_off and loc_sz:
            f.seek(loc_off)
            info = f.read(24)
            nl_off, nl_cnt, str_off, str_sz, ent_off, ent_cnt = struct.unpack("<IIIIII", info)
            print(f"  nlist_cnt={nl_cnt} str_sz={str_sz} entries={ent_cnt}")
            f.seek(loc_off + str_off)
            strtab = f.read(str_sz)
            # Find string offsets matching any target
            wanted_strx = {}
            for t in targets:
                idx = 0
                hits = 0
                while hits < 20:
                    pos = strtab.find(t, idx)
                    if pos < 0:
                        break
                    # Find start and end of NUL-terminated string
                    s0 = strtab.rfind(b"\x00", 0, pos) + 1
                    s1 = strtab.find(b"\x00", pos)
                    if s1 < 0:
                        s1 = len(strtab)
                    full = strtab[s0:s1].decode("utf-8", "replace")
                    if len(full) <= 120:
                        wanted_strx[s0] = full
                        hits += 1
                    idx = s1 + 1
            print(f"  matched string entries: {len(wanted_strx)}")
            # Scan nlist_64 in chunks
            f.seek(loc_off + nl_off)
            found = []
            chunk_n = 65536
            rem = nl_cnt
            while rem > 0:
                take = min(rem, chunk_n)
                buf = f.read(take * 16)
                for off in range(0, len(buf), 16):
                    strx = struct.unpack_from("<I", buf, off)[0]
                    if strx in wanted_strx:
                        val = struct.unpack_from("<Q", buf, off + 8)[0]
                        found.append((val, wanted_strx[strx]))
                rem -= take
            found.sort()
            seen = set()
            for val, name in found:
                key = (val, name)
                if key in seen:
                    continue
                seen.add(key)
                if any(k in name for k in (
                    "FigCapturePreloadShaders", "PrewarmThreadSafeSBPs",
                    "BWImageQueueSinkNode renderSampleBuffer",
                    "PRSCodableImage", "PFParallaxAssetResource saveImage",
                    "PFFigEncodeCVPixelBuffer", "PFFigJPEGDataFromImage",
                    "_FBSSnapshot", "UTTypeHEIC", "UTTypePNG",
                )):
                    print(f"  SYM {hex(val)} {name}")
else:
    print("  .symbols MISSING")
