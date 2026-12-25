#!/usr/bin/env python3
"""Read-only (<2s) V68 wallpaper patch finder:
1. Inspects actual raw 64-bit GOT entries in PosterBoardServices & PhotosFormats & FrontBoardServices
   (comparing against cache base 0x180000000 and dyld chained fixup offset encoding).
2. Directly locates PRSCodableImage / PFParallaxAssetResource / _FBSSnapshot methods via
   __objc_methnames + __objc_classlist.
"""
import os
import struct

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"
DYLD_DIR = ROOT + "/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"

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
        addr, _, _, poff, _ = struct.unpack_from("<QQQII", d, ioff + i * 32)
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

def decode_ptr(q):
    """Decode arm64e_x1 shared cache pointer (raw, PAC-signed, or 0x180000000+delta)."""
    if q == 0:
        return 0
    # Common dyld shared cache slide_info v3/v5:
    # Check low 32 bits as offset from 0x180000000 or 0x100000000, or low 36 bits directly
    for cand in (
        q & 0x0000000FFFFFFFFF,
        0x180000000 + (q & 0xFFFFFFFF),
        0x180000000 + (q & 0x00000003FFFFFFFF),
    ):
        if 0x180000000 <= cand < 0x300000000 and va_loc(cand)[1] is not None:
            return cand
    return 0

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
                lo = max(0, i - 3)
                hi = min(nwords, i + 9)
                hits.append((pc, op, cand, tva + lo * 4, [f"{words[k]:08x}" for k in range(lo, hi)]))
                break
    return hits

imgs = read_images()
for label, path, target_va in [
    ("PosterBoardServices UTTypeHEIC", "/System/Library/PrivateFrameworks/PosterBoardServices.framework/PosterBoardServices", 0x1E0BD0320),
    ("PhotosFormats UTTypeHEIC", "/System/Library/PrivateFrameworks/PhotosFormats.framework/PhotosFormats", 0x1E0BD0320),
    ("FrontBoardServices kCASnapshotFormatWideGamut", "/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices", 0x1E05D08E0),
]:
    va = imgs.get(path)
    sects = parse_sects(va)
    print(f"=== {label} (target={hex(target_va)}, delta={hex(target_va - 0x180000000)}) ===")
    got_sec = sects.get("__DATA_CONST,__got")
    if got_sec:
        raw = read_va(got_sec[0], min(got_sec[1], 64))
        print("  sample __got qwords:", [hex(x) for x in struct.unpack(f"<{len(raw)//8}Q", raw)])
    matches = []
    for k, (sva, ssz) in sects.items():
        if "got" not in k and "const" not in k:
            continue
        if k.startswith("__TEXT"):
            continue
        raw = read_va(sva, ssz)
        if not raw:
            continue
        for off in range(0, len(raw) - 7, 8):
            q = struct.unpack_from("<Q", raw, off)[0]
            if decode_ptr(q) == target_va:
                matches.append((k, sva + off, q))
    print("  matched slots:", [(k, hex(a), hex(q)) for k, a, q in matches])
    if matches:
        for pc, op, cand, bva, ctx in scan_text(sects, [a for _, a, _ in matches]):
            print(f"    XREF @ {hex(pc)} ({op} {hex(cand)}): from {hex(bva)} {' '.join(ctx)}")
