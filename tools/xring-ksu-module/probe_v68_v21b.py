#!/usr/bin/env python3
"""Read-only (<2s) V68 (24B91034) coalesced-GOT locator for v21:
1. Resolves coalesced shared-cache GOT pointers via ADRP+LDR dereference in:
   - PosterBoardServices -> UTTypeHEIC (0x1e0bd0320)  [PRSCodableImage]
   - PhotosFormats       -> UTTypeHEIC (0x1e0bd0320)  [PFParallaxAssetResource]
   - FrontBoardServices  -> kCASnapshotFormatWideGamut (0x1e05d08e0) [_FBSSnapshot]
2. Dumps QuartzCore 0x1842d8050..0x1842d80c0 and helper 0x1842d85b4 to confirm
   exact register/stack safety for the 1-instruction BGRA patch (without H10).
3. Dumps CMCapture _FigCapturePreloadShaders tail (0x1b074d9dc..0x1b074db3c).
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

def read_u64(va):
    b = read_va(va, 8)
    return struct.unpack("<Q", b)[0] if b and len(b) == 8 else 0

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
    return fn, sects

def scan_coalesced_got_refs(img_va, sym_va, label, max_hits=12):
    fn, sects = parse_sects(img_va)
    tva, tsz = sects["__TEXT,__text"]
    raw = read_va(tva, tsz)
    nwords = tsz // 4
    words = struct.unpack(f"<{nwords}I", raw)
    sym36 = sym_va & 0xFFFFFFFFF
    cache_q = {}
    hits = []
    for i, w in enumerate(words):
        if (w & 0x9F000000) != 0x90000000:
            continue
        pc = tva + i * 4
        immlo = (w >> 29) & 3
        immhi = (w >> 5) & 0x7FFFF
        imm = (immhi << 2) | immlo
        if imm & (1 << 20):
            imm -= 1 << 21
        page = (pc & ~0xFFF) + (imm << 12)
        rd = w & 31
        for j in range(1, 5):
            if i + j >= nwords:
                break
            w2 = words[i + j]
            if ((w2 >> 5) & 31) != rd:
                continue
            target = None
            kind = None
            if (w2 & 0xFFC00000) == 0xF9400000:  # LDR Xt, [Xn, #uimm*8]
                target = page + (((w2 >> 10) & 0xFFF) * 8)
                kind = "LDR"
            elif (w2 & 0xFFC00000) == 0x91000000:  # ADD Xd, Xn, #imm12
                target = page + ((w2 >> 10) & 0xFFF)
                kind = "ADD"
            else:
                continue
            matched = False
            if (target & 0xFFFFFFFFF) == sym36:
                matched = True
            elif kind == "LDR":
                q = cache_q.get(target)
                if q is None:
                    q = read_u64(target)
                    cache_q[target] = q
                if (q & 0xFFFFFFFFF) == sym36:
                    matched = True
            if matched:
                lo = max(0, i - 4)
                hi = min(nwords, i + 12)
                ctx = " ".join(f"{words[k]:08x}" for k in range(lo, hi))
                hits.append((pc, j, kind, target, tva + lo * 4, ctx))
                if len(hits) >= max_hits:
                    break
        if len(hits) >= max_hits:
            break
    print(f"  [{label}] sub={fn} hits={len(hits)}")
    for pc, j, kind, target, ctx_va, ctx in hits:
        print(f"    @0x{pc:x} (+{j*4} {kind} slot=0x{target:x}) from 0x{ctx_va:x}: {ctx}")

def dump_words(va, count, label):
    fn, _, _ = va_loc(va)
    b = read_va(va, count * 4)
    ws = struct.unpack(f"<{count}I", b)
    print(f"  [{label}] @0x{va:x} (sub={fn}):")
    for row in range(0, count, 8):
        print(f"    0x{va+row*4:x}: " + " ".join(f"{x:08x}" for x in ws[row:row+8]))

imgs = read_images()

print("=== 1. COALESCED-GOT REFS (WALLPAPER + POSTERBOARD) ===")
scan_coalesced_got_refs(
    imgs["/System/Library/PrivateFrameworks/PosterBoardServices.framework/PosterBoardServices"],
    0x1E0BD0320, "PosterBoardServices->UTTypeHEIC")
scan_coalesced_got_refs(
    imgs["/System/Library/PrivateFrameworks/PhotosFormats.framework/PhotosFormats"],
    0x1E0BD0320, "PhotosFormats->UTTypeHEIC")
scan_coalesced_got_refs(
    imgs["/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices"],
    0x1E05D08E0, "FrontBoardServices->kCASnapshotFormatWideGamut")

print("\n=== 2. QUARTZCORE BGRA HELPER CHECK ===")
dump_words(0x1842D8050, 28, "QuartzCore_select_fmt")
dump_words(0x1842D85B4, 32, "QuartzCore_0x1842d85b4")

print("\n=== 3. CMCAPTURE _FigCapturePreloadShaders TAIL ===")
dump_words(0x1B074D9DC, 48, "FigCapturePreloadShaders_tail")
