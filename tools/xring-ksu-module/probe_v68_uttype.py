#!/usr/bin/env python3
"""Read-only (<2s) V68 (24B91034) UTTypeHEIC/PRSCodableImage/PFParallaxAssetResource & _FBSSnapshot locator.
Scans PosterBoardServices, PhotosFormats, and FrontBoardServices for any ADRP targeting the
UTType* page (0x1e0bd0000) or kCASnapshotFormatWideGamut page (0x1e05d0000), plus checks all
__DATA/__DATA_CONST/__AUTH_CONST sections for pointers to UTTypeHEIC/kCASnapshotFormatWideGamut.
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

def scan_page(sects, want_pages, label):
    tva, tsz = sects["__TEXT,__text"]
    raw = read_va(tva, tsz)
    nwords = tsz // 4
    words = struct.unpack(f"<{nwords}I", raw)
    hits = 0
    for i, w in enumerate(words):
        if (w & 0x9F000000) != 0x90000000:
            continue
        pc = tva + i * 4
        imm = (((w >> 5) & 0x7FFFF) << 2) | ((w >> 29) & 3)
        if imm & (1 << 20):
            imm -= 1 << 21
        page = (pc & ~0xFFF) + (imm << 12)
        if page not in want_pages:
            continue
        rd = w & 31
        nxt = [f"{words[k]:08x}" for k in range(i, min(nwords, i + 6))]
        off_str = ""
        for j in range(1, min(5, nwords - i)):
            w2 = words[i + j]
            if (w2 & 0xFF800000) == 0x91000000 and ((w2 >> 5) & 31) == rd:
                off_str = f"ADD->{hex(page + ((w2 >> 10) & 0xFFF))}"
                break
            if (w2 & 0xFFC00000) == 0xF9400000 and ((w2 >> 5) & 31) == rd:
                off_str = f"LDR->{hex(page + ((w2 >> 10) & 0xFFF) * 8)}"
                break
        if hits < 15:
            print(f"  [{label}] {hex(pc)} page={hex(page)} {off_str} w={' '.join(nxt)}")
        hits += 1
    print(f"  [{label}] total page hits={hits}")

imgs = read_images()
for label, path, pages in [
    ("PosterBoardServices -> UTType page", "/System/Library/PrivateFrameworks/PosterBoardServices.framework/PosterBoardServices", {0x1E0BD0000}),
    ("PhotosFormats -> UTType page", "/System/Library/PrivateFrameworks/PhotosFormats.framework/PhotosFormats", {0x1E0BD0000}),
    ("FrontBoardServices -> kCASnapshot page", "/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices", {0x1E05D0000}),
]:
    va = imgs.get(path)
    if not va:
        continue
    sects = parse_sects(va)
    print(f"=== {label} (sects={[k for k in sects if 'got' in k or 'const' in k][:8]}) ===")
    scan_page(sects, pages, label)
    # Also scan ALL non-TEXT sections for any 32-bit offset matching UTTypeHEIC/kCASnapshot
    target_lo = 0xE0BD0320 if 0x1E0BD0000 in pages else 0xE05D08E0
    pat = struct.pack("<I", target_lo)
    for k, (sva, ssz) in sects.items():
        if k.startswith("__TEXT"):
            continue
        r = read_va(sva, ssz)
        if not r:
            continue
        idx = 0
        while True:
            p = r.find(pat, idx)
            if p < 0:
                break
            print(f"  [DATA MATCH] {k} @ {hex(sva + p)}")
            idx = p + 4
