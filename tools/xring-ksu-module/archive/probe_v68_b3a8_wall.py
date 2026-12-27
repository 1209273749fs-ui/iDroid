#!/usr/bin/env python3
"""Read-only (<2s) V68 (24B91034) locator for v20 (b3a8->BGRA + P3 gamut + Wallpaper UTTypePNG):
1. Scans QuartzCore (0x184260000) __text for CADisplay flags copy (ldr [x?,#688] / str [x?,#8856])
   matching D27 0x1843DA054 (P3 gamut bit 3).
2. Inspects registry.bin / arm-io for soc-generation & buffer-compression strings.
3. Parses ObjC classlist in PosterBoardServices & PhotosFormats using plain 64-bit VAs to find
   +[PFParallaxAssetResource saveImage:toURL:error:] and PRSCodableImage methods.
"""
import os
import struct

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"
DYLD_DIR = ROOT + "/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"

print("=== 1. REGISTRY arm-io CHECK ===")
reg_dir = os.path.join(ROOT, "System/Library/Caches/idroid")
if os.path.isdir(reg_dir):
    print("  idroid cache files:", sorted(os.listdir(reg_dir)))
    for fn in sorted(os.listdir(reg_dir)):
        if "registry" in fn:
            b = open(os.path.join(reg_dir, fn), "rb").read()
            for kw in (b"soc-generation", b"universal-buffer-compression", b"H16", b"H17", b"H18", b"T8160"):
                p = b.find(kw)
                if p >= 0:
                    print(f"  {fn} {kw.decode()}: {b[max(0,p-12):p+48]!r}")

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

def read_cstr(va, maxlen=160):
    b = read_va(va, maxlen)
    if not b:
        return ""
    z = b.find(b"\x00")
    return (b[:z] if z >= 0 else b).decode("utf-8", "replace")

def ptr(q):
    if q == 0:
        return 0
    if 0x180000000 <= q < 0x300000000:
        return q
    c = q & 0x0000000FFFFFFFFF
    if 0x180000000 <= c < 0x300000000:
        return c
    return 0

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

imgs = read_images()

print("\n=== 2. QUARTZCORE P3 GAMUT COPY SITE (D27 0x1843DA054 eq) ===")
qc_va = imgs["/System/Library/Frameworks/QuartzCore.framework/QuartzCore"]
qc_sects = parse_sects(qc_va)
tva, tsz = qc_sects["__TEXT,__text"]
raw = read_va(tva, tsz)
nwords = tsz // 4
ws = struct.unpack(f"<{nwords}I", raw)
# Look for LDR [x?, #688] (w: 0xB942B000.. or x: 0xF9415800..) near STR [x?, #8856] (w: 0xB9229800.. or x: 0xF9114C00..)
hits = 0
for i, w in enumerate(ws):
    # 32-bit STR unsigned offset: (w & 0xFFC00000) == 0xB9000000, imm12 = (w>>10)&0xFFF, off = imm12*4
    # 64-bit STR unsigned offset: (w & 0xFFC00000) == 0xF9000000, off = imm12*8
    off = -1
    if (w & 0xFFC00000) == 0xB9000000:
        off = ((w >> 10) & 0xFFF) * 4
    elif (w & 0xFFC00000) == 0xF9000000:
        off = ((w >> 10) & 0xFFF) * 8
    if off in (8856, 8860, 8864, 8852, 8848):
        # Check window +-8 insns for LDR with offset near 688 (680..704)
        lo = max(0, i - 8)
        hi = min(nwords, i + 6)
        near_688 = False
        for k in range(lo, hi):
            wk = ws[k]
            loff = -1
            if (wk & 0xFFC00000) == 0xB9400000:
                loff = ((wk >> 10) & 0xFFF) * 4
            elif (wk & 0xFFC00000) == 0xF9400000:
                loff = ((wk >> 10) & 0xFFF) * 8
            if 672 <= loff <= 720:
                near_688 = True
        if near_688 and hits < 10:
            print(f"  HIT str_off={off} @ {hex(tva + i*4)} (sub={va_loc(tva+i*4)[0]}):")
            print(f"    from {hex(tva+lo*4)}: {' '.join(f'{ws[k]:08x}' for k in range(lo, hi))}")
            hits += 1
print(f"  total QuartzCore hits={hits}")

print("\n=== 3. OBJC CLASSLIST METHODS (PFParallaxAssetResource, PRSCodableImage, _FBSSnapshot) ===")
def dump_objc_class(path, target_names, method_kw):
    va = imgs.get(path)
    if not va:
        return
    sects = parse_sects(va)
    cl = sects.get("__DATA_CONST,__objc_classlist") or sects.get("__DATA,__objc_classlist")
    if not cl:
        print(f"  {path}: no __objc_classlist")
        return
    raw = read_va(cl[0], cl[1])
    for off in range(0, len(raw) - 7, 8):
        cva = ptr(struct.unpack_from("<Q", raw, off)[0])
        if not cva:
            continue
        cb = read_va(cva, 40)
        if not cb:
            continue
        isa, _, _, _, bits = struct.unpack("<5Q", cb)
        ro = ptr(bits & ~7)
        if not ro:
            continue
        rob = read_va(ro, 48)
        if not rob:
            continue
        cname = read_cstr(ptr(struct.unpack_from("<Q", rob, 24)[0]))
        if cname not in target_names:
            continue
        print(f"  CLASS {cname} @ {hex(cva)} (meta={hex(ptr(isa))})")
        for tag, obj in (("-", cva), ("+", ptr(isa))):
            if not obj:
                continue
            ob = read_va(obj, 40)
            if not ob:
                continue
            oro = ptr(struct.unpack_from("<Q", ob, 32)[0] & ~7)
            if not oro:
                continue
            orob = read_va(oro, 48)
            if not orob:
                continue
            ml = ptr(struct.unpack_from("<Q", orob, 32)[0])
            if not ml:
                continue
            hdr = read_va(ml, 8)
            if not hdr:
                continue
            ef, cnt = struct.unpack("<II", hdr)
            small = (ef & 0x80000000) != 0
            direct = (ef & 0x40000000) != 0
            es = ef & 0xFFFF
            mb = read_va(ml + 8, cnt * es)
            if not mb:
                continue
            for m in range(cnt):
                mva = ml + 8 + m * es
                if small:
                    nr, tr, ir = struct.unpack_from("<iii", mb, m * es)
                    sl = mva + nr
                    if direct:
                        mn = read_cstr(sl)
                    else:
                        sp = read_va(sl, 8)
                        mn = read_cstr(ptr(struct.unpack("<Q", sp)[0])) if sp else ""
                    imp = mva + 8 + ir
                else:
                    np, tp, ip = struct.unpack_from("<QQQ", mb, m * es)
                    mn = read_cstr(ptr(np))
                    imp = ptr(ip)
                if any(kw in mn.lower() for kw in method_kw):
                    cw = read_va(imp, 32 * 4)
                    wstr = " ".join(f"{w:08x}" for w in struct.unpack("<32I", cw)) if cw else ""
                    print(f"    {tag}[{cname} {mn}] @ {hex(imp)} (sub={va_loc(imp)[0]})")
                    print(f"      {wstr[:143]}")

dump_objc_class("/System/Library/PrivateFrameworks/PhotosFormats.framework/PhotosFormats", {"PFParallaxAssetResource"}, ("saveimage",))
dump_objc_class("/System/Library/PrivateFrameworks/PosterBoardServices.framework/PosterBoardServices", {"PRSCodableImage"}, ("initwith", "encode", "data", "representation", "cgimage", "url"))
dump_objc_class("/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices", {"_FBSSnapshot"}, ("capture", "snapshot", "init"))
