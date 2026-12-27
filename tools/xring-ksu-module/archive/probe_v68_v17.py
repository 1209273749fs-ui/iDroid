#!/usr/bin/env python3
"""Read-only (<2s) V68 (24B91034) probe for v17:
1. Xiaomi 18 Fold Camera2 IDs: LENS_FACING, SENSOR_ORIENTATION, ZOOM_RANGE, ROTATE_AND_CROP.
2. Full key diff of V68/AVCaptureSession.plist: Back Camera vs Front Camera vs Back Ultra Wide.
3. Exact V68 xrefs via arm64e_x1 low-32-bit GOT matching for:
   - PosterBoardServices: PRSCodableImage -> UTTypeHEIC (0x1e0bd0320)
   - PhotosFormats: PFParallaxAssetResource -> UTTypeHEIC (0x1e0bd0320)
   - FrontBoardServices: _FBSSnapshot -> kCASnapshotFormatWideGamut (0x1e05d08e0)
   - CMCapture: FigCapturePreloadShaders block (0x1e5628de8)
"""
import os
import plistlib
import re
import struct
import subprocess

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"
DYLD_DIR = ROOT + "/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"

print("=== 1. XIAOMI 18 FOLD CAMERA2 ORIENTATIONS ===")
try:
    out = subprocess.check_output(["dumpsys", "media.camera"], stderr=subprocess.STDOUT, timeout=6).decode("utf-8", "replace")
    cur_id = None
    for line in out.splitlines():
        m = re.search(r"Camera\s+(\d+)\s+static information", line)
        if m:
            cur_id = m.group(1)
            print(f"  -- Camera {cur_id} --")
            continue
        if cur_id is not None:
            if any(k in line for k in (
                "android.lens.facing",
                "android.sensor.orientation",
                "android.control.zoomRatioRange",
                "android.scaler.availableRotateAndCropModes",
                "android.logicalMultiCamera.physicalIds",
            )):
                print("   ", line.strip())
            elif line.startswith("  ") and any(k in line for k in ("[", "facing", "orientation")) and len(line) < 120:
                pass
    # Fallback concise grep for values on the next line of dumpsys
    lines = out.splitlines()
    for i, line in enumerate(lines):
        if any(k in line for k in ("Camera ", "android.lens.facing", "android.sensor.orientation", "android.control.zoomRatioRange")):
            if "Camera " in line and "static information" in line:
                print(f"  [HDR] {line.strip()}")
            elif "android." in line:
                nxt = lines[i + 1].strip() if i + 1 < len(lines) else ""
                print(f"    {line.strip()} => {nxt[:100]}")
except Exception as e:
    print("  dumpsys err:", e)

print("\n=== 2. V68 AVCaptureSession.plist BACK vs FRONT KEYS ===")
v68p = os.path.join(ROOT, "System/Library/PrivateFrameworks/CMCapture.framework/V68/AVCaptureSession.plist")
if os.path.exists(v68p):
    d = plistlib.load(open(v68p, "rb"))
    by_name = {x.get("uniqueName"): x for x in d.get("AVCaptureDevices", [])}
    front_keys = set(by_name.get("Front Camera", {}).keys())
    for name in ("Front Camera", "Back Camera", "Back Ultra Wide Camera"):
        dev = by_name.get(name)
        if not dev:
            continue
        extra = {k: dev[k] for k in sorted(dev.keys()) if k != "MultiStream" and (name == "Front Camera" or k not in front_keys or dev[k] != by_name["Front Camera"].get(k))}
        # Truncate large nested dicts
        slim = {}
        for k, v in extra.items():
            if isinstance(v, dict) and len(str(v)) > 80:
                slim[k] = f"<dict keys={list(v.keys())[:6]}>"
            elif isinstance(v, list) and len(str(v)) > 80:
                slim[k] = f"<list len={len(v)}>"
            else:
                slim[k] = v
        print(f"  [{name}] keys={len(dev)} diff_or_all={slim}")

# 3. Load subcaches & find exact V68 xrefs via low-32-bit GOT matching
subcaches = []
for fn in sorted(os.listdir(DYLD_DIR)):
    if not fn.startswith("dyld_shared_cache_arm64e_x1"):
        continue
    if fn.endswith((".idroid-islands", ".map", ".atlas", ".symbols", ".dyldreadonly")):
        continue
    fp = os.path.join(DYLD_DIR, fn)
    with open(fp, "rb") as f:
        hdr = f.read(0x400)
        moff, mcnt = struct.unpack_from("<II", hdr, 16)
        f.seek(moff)
        raw = f.read(mcnt * 32)
    maps = []
    for i in range(mcnt):
        addr, size, foff, maxp, initp = struct.unpack_from("<QQQII", raw, i * 32)
        maps.append((addr, size, foff, initp))
    subcaches.append((fn, fp, maps))

_fc = {}
def get_bytes(fp):
    if fp not in _fc:
        _fc[fp] = open(fp, "rb").read()
    return _fc[fp]

def va_loc(va):
    for fn, fp, maps in subcaches:
        for addr, size, foff, _ in maps:
            if addr <= va < addr + size:
                return fn, fp, foff + (va - addr)
    return None, None, None

def read_va(va, n):
    fn, fp, off = va_loc(va)
    if fp is None:
        return None
    return get_bytes(fp)[off:off + n]

def read_images():
    fp = os.path.join(DYLD_DIR, "dyld_shared_cache_arm64e_x1")
    d = get_bytes(fp)
    ioff, icnt = struct.unpack_from("<II", d, 24)
    if ioff == 0 or icnt == 0:
        ioff, icnt = struct.unpack_from("<II", d, 0x1C0)
    imgs = {}
    for i in range(icnt):
        addr, mtime, inode, poff, pad = struct.unpack_from("<QQQII", d, ioff + i * 32)
        z = d.find(b"\x00", poff)
        imgs[d[poff:z].decode("utf-8", "replace")] = addr
    return imgs

def parse_sects(img_va):
    fn, fp, off = va_loc(img_va)
    d = get_bytes(fp)
    _, _, _, _, ncmds, _, _, _ = struct.unpack_from("<IIIIIIII", d, off)
    pos = off + 32
    sects = {}
    for _ in range(ncmds):
        cmd, sz = struct.unpack_from("<II", d, pos)
        if cmd == 0x19:
            segname = d[pos + 8 : pos + 24].split(b"\x00", 1)[0].decode()
            nsects = struct.unpack_from("<I", d, pos + 64)[0]
            for s in range(nsects):
                so = pos + 72 + s * 80
                sname = d[so : so + 16].split(b"\x00", 1)[0].decode()
                saddr, ssize = struct.unpack_from("<QQ", d, so + 32)
                sects[f"{segname},{sname}"] = (saddr, ssize)
        pos += sz
    return sects

def find_got_by_low32(sects, target_va):
    lo32 = target_va & 0xFFFFFFFF
    slots = []
    for k, (sva, ssz) in sects.items():
        if not any(x in k for x in ("__got", "__auth_got", "__const")):
            continue
        raw = read_va(sva, ssz)
        if not raw:
            continue
        for off in range(0, len(raw) - 7, 8):
            w0, w1 = struct.unpack_from("<II", raw, off)
            if w0 == lo32:
                slots.append((k, sva + off, (w1 << 32) | w0))
    return slots

def scan_text(sects, target_vas):
    tva, tsz = sects["__TEXT,__text"]
    raw = read_va(tva, tsz)
    nwords = tsz // 4
    words = struct.unpack(f"<{nwords}I", raw)
    pages = {}
    for v in target_vas:
        pages.setdefault(v & ~0xFFF, set()).add(v)
    hits = []
    for i, w in enumerate(words):
        if (w & 0x9F000000) != 0x90000000:
            continue
        pc = tva + i * 4
        imm = (((w >> 5) & 0x7FFFF) << 2) | ((w >> 29) & 3)
        if imm & (1 << 20):
            imm -= 1 << 21
        page = (pc & ~0xFFF) + (imm << 12)
        if page not in pages:
            continue
        rd = w & 31
        for j in range(1, min(6, nwords - i)):
            w2 = words[i + j]
            cand = None
            op = ""
            if (w2 & 0xFF800000) == 0x91000000 and ((w2 >> 5) & 31) == rd:
                cand = page + ((w2 >> 10) & 0xFFF)
                op = "ADD"
            elif (w2 & 0xFFC00000) == 0xF9400000 and ((w2 >> 5) & 31) == rd:
                cand = page + ((w2 >> 10) & 0xFFF) * 8
                op = "LDR"
            if cand in pages[page]:
                lo = max(0, i - 4)
                hi = min(nwords, i + 10)
                hits.append((pc, op, cand, tva + lo * 4, [f"{words[k]:08x}" for k in range(lo, hi)]))
                break
    return hits

imgs = read_images()
print("\n=== 3. EXACT V68 WALLPAPER PATCH SITES ===")
for label, path, target_va in [
    ("PosterBoardServices UTTypeHEIC", "/System/Library/PrivateFrameworks/PosterBoardServices.framework/PosterBoardServices", 0x1E0BD0320),
    ("PhotosFormats UTTypeHEIC", "/System/Library/PrivateFrameworks/PhotosFormats.framework/PhotosFormats", 0x1E0BD0320),
    ("FrontBoardServices kCASnapshotFormatWideGamut", "/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices", 0x1E05D08E0),
]:
    va = imgs.get(path)
    if not va:
        print(f"  {label}: image missing")
        continue
    sects = parse_sects(va)
    slots = find_got_by_low32(sects, target_va)
    print(f"  {label}: target={hex(target_va)} got_slots={[(k, hex(s)) for k, s, _ in slots]}")
    targs = [target_va] + [s for _, s, _ in slots]
    for pc, op, cand, bva, ctx in scan_text(sects, targs):
        print(f"    XREF @ {hex(pc)} ({op} {hex(cand)}, sub={va_loc(pc)[0]}): from {hex(bva)} {' '.join(ctx)}")

print("\n=== 4. FigCapturePreloadShaders BLOCK (0x1e5628de8) ===")
blk = read_va(0x1E5628DE8, 32)
if blk:
    q = struct.unpack("<4Q", blk)
    print("  block qwords:", [hex(x) for x in q])
    inv_lo32 = q[2] & 0xFFFFFFFF
    inv_va = 0x100000000 + inv_lo32
    fn, _, _ = va_loc(inv_va)
    print(f"  invoke candidate={hex(inv_va)} sub={fn}")
    if fn:
        code = read_va(inv_va, 40 * 4)
        ws = struct.unpack("<40I", code)
        print("  words:", " ".join(f"{w:08x}" for w in ws[:24]))
        print("        ", " ".join(f"{w:08x}" for w in ws[24:]))
