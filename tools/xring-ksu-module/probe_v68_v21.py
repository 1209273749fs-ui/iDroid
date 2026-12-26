#!/usr/bin/env python3
"""Read-only (<3s) V68 (24B91034) exact patch-site locator for v21:
1. V68 QuartzCore: finds __cfstring & ADRP xrefs for CAEnableDeepFramebuffer /
   CADeviceUseCIF10 / 'b3a8' (0x62336138) so we can keep soc-generation=H19 (fixing
   Front Camera regression) while still getting 1-plane BGRA SwapEnd.
2. V68 Wallpaper + PosterBoard storm fix (3 exact D27 equivalents):
   - PosterBoardServices: direct & indirect ADRP+ADD/LDR refs to UTTypeHEIC
   - PhotosFormats: direct & indirect ADRP+ADD/LDR refs to UTTypeHEIC
   - FrontBoardServices: direct & indirect ADRP+ADD/LDR refs to kCASnapshotFormatWideGamut
3. V68 CMCapture: FigCapturePreloadShaders (0x1B074D93C) words + H10/H19 front-cam check.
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

def read_cstr(va, maxlen=160):
    b = read_va(va, maxlen)
    if not b:
        return ""
    z = b.find(b"\x00")
    return (b[:z] if z >= 0 else b).decode("utf-8", "replace")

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

def parse_macho(img_va):
    fn, fp, off = va_loc(img_va)
    d = get_bytes(fp)
    _, _, _, _, ncmds, _, _, _ = struct.unpack_from("<IIIIIIII", d, off)
    pos = off + 32
    segs = {}
    sects = {}
    exp_off = exp_sz = 0
    for _ in range(ncmds):
        cmd, sz = struct.unpack_from("<II", d, pos)
        if cmd == 0x19:
            segname = d[pos + 8 : pos + 24].split(b"\x00", 1)[0].decode()
            vmaddr, vmsize, fileoff, filesize, _, _, nsects, _ = struct.unpack_from("<QQQQIIII", d, pos + 24)
            segs[segname] = (vmaddr, vmsize, fileoff, filesize)
            for s in range(nsects):
                so = pos + 72 + s * 80
                sname = d[so : so + 16].split(b"\x00", 1)[0].decode()
                saddr, ssize = struct.unpack_from("<QQ", d, so + 32)
                sects[f"{segname},{sname}"] = (saddr, ssize)
        elif cmd == 0x80000033:  # LC_DYLD_EXPORTS_TRIE
            exp_off, exp_sz = struct.unpack_from("<II", d, pos + 8)
        elif cmd in (0x22, 0x80000022):  # LC_DYLD_INFO(_ONLY)
            exp_off, exp_sz = struct.unpack_from("<II", d, pos + 40)
        pos += sz
    return fn, fp, segs, sects, exp_off, exp_sz

def read_uleb(buf, pos):
    res = 0
    shift = 0
    while True:
        b = buf[pos]
        pos += 1
        res |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            break
        shift += 7
    return res, pos

def lookup_export(img_va, name):
    _, _, segs, _, eoff, esz = parse_macho(img_va)
    if not eoff or not esz or "__LINKEDIT" not in segs:
        return None
    lvm, lvs, lfoff, lfsz = segs["__LINKEDIT"]
    trie = read_va(lvm + (eoff - lfoff), esz)
    if trie is None:
        return None
    target = name.encode()
    pos = 0
    prefix = b""
    while True:
        term_sz, p = read_uleb(trie, pos)
        if prefix == target and term_sz > 0:
            flags, p2 = read_uleb(trie, p)
            if (flags & 3) == 0:  # regular
                off, _ = read_uleb(trie, p2)
                return img_va + off
            return None
        p = p + term_sz
        nchild = trie[p]
        p += 1
        matched = False
        for _ in range(nchild):
            z = trie.find(b"\x00", p)
            edge = trie[p:z]
            child_off, p = read_uleb(trie, z + 1)
            if target.startswith(prefix + edge):
                prefix += edge
                pos = child_off
                matched = True
                break
        if not matched:
            return None

def scan_adrp_refs(text_va, text_sz, target_set, label, max_hits=12):
    raw = read_va(text_va, text_sz)
    fn, _, _ = va_loc(text_va)
    nwords = text_sz // 4
    words = struct.unpack(f"<{nwords}I", raw)
    # Build page set for fast filtering
    pages = {t & ~0xFFF for t in target_set}
    hits = []
    for i, w in enumerate(words):
        if (w & 0x9F000000) != 0x90000000:
            continue
        pc = text_va + i * 4
        immlo = (w >> 29) & 3
        immhi = (w >> 5) & 0x7FFFF
        imm = (immhi << 2) | immlo
        if imm & (1 << 20):
            imm -= 1 << 21
        page = (pc & ~0xFFF) + (imm << 12)
        if page not in pages:
            continue
        rd = w & 31
        for j in range(1, 5):
            if i + j >= nwords:
                break
            w2 = words[i + j]
            rn = (w2 >> 5) & 31
            if rn != rd:
                continue
            target = None
            kind = None
            if (w2 & 0xFFC00000) == 0x91000000:  # ADD Xd, Xn, #imm12
                off = (w2 >> 10) & 0xFFF
                target = page + off
                kind = "ADD"
            elif (w2 & 0xFFC00000) == 0xF9400000:  # LDR Xt, [Xn, #uimm*8]
                off = ((w2 >> 10) & 0xFFF) * 8
                target = page + off
                kind = "LDR"
            if target in target_set:
                lo = max(0, i - 3)
                hi = min(nwords, i + 10)
                ctx = " ".join(f"{words[k]:08x}" for k in range(lo, hi))
                hits.append((pc, j, kind, target, ctx, text_va + lo * 4))
                if len(hits) >= max_hits:
                    break
        if len(hits) >= max_hits:
            break
    print(f"  [{label}] sub={fn} hits={len(hits)}")
    for pc, j, kind, target, ctx, ctx_va in hits:
        print(f"    @0x{pc:x} (+{j*4} {kind} -> 0x{target:x}) from 0x{ctx_va:x}: {ctx}")
    return hits

def find_pointer_slots(sects, target_va):
    """Find any 8-byte slot in __got/__auth_got/__const/__data pointing to target_va (raw or masked)."""
    slots = set()
    t36 = target_va & 0xFFFFFFFFF
    for k, (sva, ssz) in sects.items():
        if not any(x in k for x in ("__got", "__auth_got", "__const", "__data")):
            continue
        if ssz > 4 * 1024 * 1024:
            continue
        b = read_va(sva, ssz)
        if not b:
            continue
        for off in range(0, len(b) - 7, 8):
            q = struct.unpack_from("<Q", b, off)[0]
            if q == target_va or (q & 0xFFFFFFFFF) == t36:
                slots.add(sva + off)
    return slots

imgs = read_images()

print("=== 0. KEY EXPORTS ===")
ut_va = imgs["/System/Library/Frameworks/UniformTypeIdentifiers.framework/UniformTypeIdentifiers"]
qc_va = imgs["/System/Library/Frameworks/QuartzCore.framework/QuartzCore"]
heic_va = lookup_export(ut_va, "_UTTypeHEIC")
png_va = lookup_export(ut_va, "_UTTypePNG")
wg_va = lookup_export(qc_va, "_kCASnapshotFormatWideGamut")
print(f"  _UTTypeHEIC = {hex(heic_va) if heic_va else None}")
print(f"  _UTTypePNG  = {hex(png_va) if png_va else None}")
print(f"  _kCASnapshotFormatWideGamut = {hex(wg_va) if wg_va else None}")

print("\n=== 1. V68 WALLPAPER & POSTERBOARD SITES ===")
for name, img_path, sym_va, sym_name in [
    ("PosterBoardServices", "/System/Library/PrivateFrameworks/PosterBoardServices.framework/PosterBoardServices", heic_va, "UTTypeHEIC"),
    ("PhotosFormats", "/System/Library/PrivateFrameworks/PhotosFormats.framework/PhotosFormats", heic_va, "UTTypeHEIC"),
    ("FrontBoardServices", "/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices", wg_va, "kCASnapshotFormatWideGamut"),
]:
    if not sym_va or img_path not in imgs:
        print(f"  [{name}] skipped (sym_va={sym_va})")
        continue
    _, _, _, sects, _, _ = parse_macho(imgs[img_path])
    tva, tsz = sects["__TEXT,__text"]
    slots = find_pointer_slots(sects, sym_va)
    targets = {sym_va} | slots
    print(f"  [{name}] {sym_name}=0x{sym_va:x} indirect_slots={[hex(x) for x in sorted(slots)[:8]]}")
    scan_adrp_refs(tva, tsz, targets, f"{name}->{sym_name}", max_hits=10)

print("\n=== 2. QUARTZCORE b3a8 / CAEnableDeepFramebuffer / CADeviceUseCIF10 ===")
_, _, _, qc_sects, _, _ = parse_macho(qc_va)
qc_tva, qc_tsz = qc_sects["__TEXT,__text"]

# 2a. Find __cfstring entries pointing to CAEnableDeepFramebuffer / CADeviceUseCIF10 / HasExtendedColorDisplay
cs_targets = {}
if "__TEXT,__cstring" in qc_sects:
    cva, csz = qc_sects["__TEXT,__cstring"]
    cb = read_va(cva, csz)
    for kw in (b"CAEnableDeepFramebuffer\x00", b"CADeviceUseCIF10\x00", b"HasExtendedColorDisplay\x00"):
        p = cb.find(kw)
        if p >= 0:
            s_va = cva + p
            cs_targets[s_va] = kw[:-1].decode()
            print(f"  cstring {kw[:-1].decode()} @ 0x{s_va:x}")

cf_targets = {}
for sk in ("__DATA_CONST,__cfstring", "__AUTH_CONST,__cfstring", "__DATA,__cfstring"):
    if sk not in qc_sects:
        continue
    fva, fsz = qc_sects[sk]
    fb = read_va(fva, fsz)
    for off in range(0, len(fb) - 31, 32):
        # CFString struct: isa(8), flags(8), data_ptr(8), length(8)
        dp = struct.unpack_from("<Q", fb, off + 16)[0] & 0xFFFFFFFFF
        for s_va, s_name in cs_targets.items():
            if dp == (s_va & 0xFFFFFFFFF):
                cf_targets[fva + off] = f"CFSTR({s_name})"
                print(f"  cfstring {s_name} @ 0x{fva+off:x} ({sk})")

all_qc_targets = set(cs_targets.keys()) | set(cf_targets.keys())
if all_qc_targets:
    scan_adrp_refs(qc_tva, qc_tsz, all_qc_targets, "QuartzCore->DeepFB/CIF10", max_hits=12)

# 2b. Scan QuartzCore __text for immediate 0x62336138 ('b3a8') via movz #0x6138 + movk #0x6233
raw = read_va(qc_tva, qc_tsz)
nwords = qc_tsz // 4
words = struct.unpack(f"<{nwords}I", raw)
b3a8_hits = []
for i, w in enumerate(words):
    # movz wR, #0x6138 -> (w & 0xFFE00000) == 0x52800000 and ((w >> 5) & 0xFFFF) == 0x6138
    if (w & 0xFFE00000) == 0x52800000 and ((w >> 5) & 0xFFFF) == 0x6138:
        rd = w & 31
        for j in range(1, 5):
            if i + j < nwords:
                w2 = words[i + j]
                # movk wR, #0x6233, lsl #16 -> (w2 & 0xFFE0001F) == (0x72A00000 | rd) and ((w2 >> 5) & 0xFFFF) == 0x6233
                if (w2 & 0xFFE0001F) == (0x72A00000 | rd) and ((w2 >> 5) & 0xFFFF) == 0x6233:
                    pc = qc_tva + i * 4
                    lo = max(0, i - 6)
                    hi = min(nwords, i + 10)
                    ctx = " ".join(f"{words[k]:08x}" for k in range(lo, hi))
                    b3a8_hits.append((pc, qc_tva + lo * 4, ctx))
                    break
print(f"  [QuartzCore mov 'b3a8'] hits={len(b3a8_hits)}")
for pc, ctx_va, ctx in b3a8_hits[:10]:
    print(f"    @0x{pc:x} from 0x{ctx_va:x}: {ctx}")

print("\n=== 3. CMCAPTURE soc-generation / FigCapturePreloadShaders ===")
cm_va = imgs["/System/Library/PrivateFrameworks/CMCapture.framework/CMCapture"]
_, _, _, cm_sects, _, _ = parse_macho(cm_va)
if "__TEXT,__cstring" in cm_sects:
    cva, csz = cm_sects["__TEXT,__cstring"]
    cb = read_va(cva, csz)
    for kw in (b"soc-generation", b"H10", b"H16", b"H19", b"FrontCamera", b"Pearl"):
        cnt = cb.count(kw)
        if cnt:
            p = cb.find(kw)
            print(f"  CMCapture cstring {kw.decode()}: count={cnt} sample={cb[max(0,p-16):p+40]!r}")
pre_va = lookup_export(cm_va, "_FigCapturePreloadShaders")
if pre_va:
    fn, _, _ = va_loc(pre_va)
    pb = read_va(pre_va, 160)
    pw = struct.unpack("<40I", pb)
    print(f"  _FigCapturePreloadShaders @ 0x{pre_va:x} (sub={fn}):")
    for row in range(0, 40, 8):
        print(f"    0x{pre_va+row*4:x}: " + " ".join(f"{x:08x}" for x in pw[row:row+8]))
