#!/usr/bin/env python3
"""Read-only (<3s) V68 (24B91034) Mach-O export trie, ObjC class/method & registry locator.
Finds exact VAs & instruction words for:
1. IODeviceTree:/arm-io properties in registry.json
2. UniformTypeIdentifiers: UTTypeHEIC, UTTypePNG
3. CMCapture: BWImageQueueSinkNode methods, FigCapturePreloadShaders (+ PrewarmThreadSafeSBPs)
4. PhotosFormats: PFParallaxAssetResource, PFFigEncodeCVPixelBufferToData/ToURL, PFFigJPEGDataFromImage
5. PosterBoardServices: PRSCodableImage xrefs to UTTypeHEIC
6. FrontBoardServices: _FBSSnapshot xrefs to kCASnapshotFormatWideGamut
"""
import json
import os
import struct

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"
DYLD_DIR = ROOT + "/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"
REG_JSON = ROOT + "/System/Library/Caches/idroid/registry.json"

# 1. Inspect IODeviceTree:/arm-io in registry.json
print("=== 1. REGISTRY arm-io ===")
if os.path.exists(REG_JSON):
    reg = json.load(open(REG_JSON, "r"))
    def walk(n):
        if n.get("name") in ("arm-io", "disp0", "dispext0", "chosen"):
            props = n.get("props", {})
            keys = sorted(props.keys())
            interesting = {k: props[k] for k in keys if any(w in k.lower() for w in (
                "soc", "chip", "compress", "gamut", "display", "color", "panel", "deep", "format", "isp", "cam"
            ))}
            print(f"  node={n.get('name')} total_props={len(keys)} interesting={interesting}")
        for c in n.get("children", []):
            walk(c)
    walk(reg)
else:
    print("  registry.json MISSING")

# 2. Load subcache mappings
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

_file_cache = {}
def get_bytes(fp):
    if fp not in _file_cache:
        _file_cache[fp] = open(fp, "rb").read()
    return _file_cache[fp]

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
    d = get_bytes(fp)
    return d[off:off + n]

def read_cstr(va, maxlen=160):
    b = read_va(va, maxlen)
    if not b:
        return ""
    z = b.find(b"\x00")
    return (b[:z] if z >= 0 else b).decode("utf-8", "replace")

def strip_ptr(p):
    if p == 0:
        return 0
    cand = p & 0x0000000FFFFFFFFF
    if va_loc(cand)[1] is not None:
        return cand
    cand2 = p & 0x00000007FFFFFFFF
    if va_loc(cand2)[1] is not None:
        return cand2
    return 0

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
        path = d[poff:z].decode("utf-8", "replace")
        imgs[path] = addr
    return imgs

def parse_macho(img_va):
    fn, fp, off = va_loc(img_va)
    if not fp:
        return None
    d = get_bytes(fp)
    magic, _, _, _, ncmds, sizeofcmds, _, _ = struct.unpack_from("<IIIIIIII", d, off)
    if magic != 0xFEEDFACF:
        return None
    pos = off + 32
    segs = {}
    sects = {}
    export_off = export_sz = 0
    for _ in range(ncmds):
        cmd, sz = struct.unpack_from("<II", d, pos)
        if cmd == 0x19:  # LC_SEGMENT_64
            segname = d[pos + 8 : pos + 24].split(b"\x00", 1)[0].decode()
            vmaddr, vmsize, fileoff, filesize, _, _, nsects, _ = struct.unpack_from("<QQQQIIII", d, pos + 24)
            segs[segname] = (vmaddr, vmsize, fileoff, filesize)
            for s in range(nsects):
                so = pos + 72 + s * 80
                sname = d[so : so + 16].split(b"\x00", 1)[0].decode()
                saddr, ssize = struct.unpack_from("<QQ", d, so + 32)
                sects[f"{segname},{sname}"] = (saddr, ssize)
        elif cmd == 0x80000033:  # LC_DYLD_EXPORTS_TRIE
            export_off, export_sz = struct.unpack_from("<II", d, pos + 8)
        elif cmd == 0x80000022:  # LC_DYLD_INFO_ONLY
            export_off, export_sz = struct.unpack_from("<II", d, pos + 40)
        pos += sz
    return {"va": img_va, "fn": fn, "segs": segs, "sects": sects, "export": (export_off, export_sz)}

def read_uleb(buf, i):
    res = shift = 0
    while i < len(buf):
        b = buf[i]
        i += 1
        res |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            break
        shift += 7
    return res, i

def walk_exports(mi, filter_fn):
    eoff, esz = mi["export"]
    if not esz or "__LINKEDIT" not in mi["segs"]:
        return {}
    lvm, lvs, lfoff, lfsz = mi["segs"]["__LINKEDIT"]
    eva = lvm + (eoff - lfoff)
    buf = read_va(eva, esz)
    if not buf:
        return {}
    out = {}
    stack = [(0, "")]
    while stack:
        off, prefix = stack.pop()
        if off >= len(buf):
            continue
        term_sz, i = read_uleb(buf, off)
        if term_sz:
            flags, j = read_uleb(buf, i)
            kind = flags & 3
            if (flags & 8) == 0 and kind == 0:  # regular symbol (not reexport)
                sym_off, _ = read_uleb(buf, j)
                if filter_fn(prefix):
                    out[prefix] = mi["va"] + sym_off
        i = i + term_sz
        if i >= len(buf):
            continue
        nchild = buf[i]
        i += 1
        for _ in range(nchild):
            z = buf.find(b"\x00", i)
            if z < 0:
                break
            edge = buf[i:z].decode("utf-8", "replace")
            child_off, i = read_uleb(buf, z + 1)
            stack.append((child_off, prefix + edge))
    return out

def dump_words(va, count):
    b = read_va(va, count * 4)
    if not b:
        return []
    return [f"{w:08x}" for w in struct.unpack(f"<{count}I", b)]

def decode_adrp_target(words, base_va):
    """Find ADRP+ADD/LDR targets inside a word sequence."""
    hits = []
    for i, w in enumerate(words):
        if (w & 0x9F000000) != 0x90000000:
            continue
        pc = base_va + i * 4
        imm = (((w >> 5) & 0x7FFFF) << 2) | ((w >> 29) & 3)
        if imm & (1 << 20):
            imm -= 1 << 21
        page = (pc & ~0xFFF) + (imm << 12)
        rd = w & 31
        for j in range(1, min(6, len(words) - i)):
            w2 = words[i + j]
            if (w2 & 0xFF800000) == 0x91000000 and ((w2 >> 5) & 31) == rd:
                imm12 = (w2 >> 10) & 0xFFF
                hits.append((pc, pc + j * 4, "ADD", page + imm12))
                break
            if (w2 & 0xFFC00000) == 0xF9400000 and ((w2 >> 5) & 31) == rd:
                imm12 = ((w2 >> 10) & 0xFFF) * 8
                hits.append((pc, pc + j * 4, "LDR", page + imm12))
                break
    return hits

def scan_text_for_targets(mi, target_vas, label_map):
    if "__TEXT,__text" not in mi["sects"]:
        return []
    tva, tsz = mi["sects"]["__TEXT,__text"]
    raw = read_va(tva, tsz)
    if not raw:
        return []
    nwords = tsz // 4
    words = struct.unpack(f"<{nwords}I", raw)
    pages = {}
    for v in target_vas:
        pages.setdefault(v & ~0xFFF, set()).add(v)
    res = []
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
                hi = min(nwords, i + 12)
                res.append((pc, op, cand, label_map.get(cand, hex(cand)), tva + lo * 4, [f"{words[k]:08x}" for k in range(lo, hi)]))
                break
    return res

def find_got_slots(mi, target_va):
    slots = []
    for sname in ("__DATA_CONST,__got", "__AUTH_CONST,__auth_got", "__DATA,__got", "__DATA_CONST,__const"):
        if sname not in mi["sects"]:
            continue
        sva, ssz = mi["sects"][sname]
        raw = read_va(sva, ssz)
        if not raw:
            continue
        for off in range(0, len(raw) - 7, 8):
            val = struct.unpack_from("<Q", raw, off)[0]
            if strip_ptr(val) == target_va:
                slots.append(sva + off)
    return slots

def find_objc_methods(mi, class_names):
    out = []
    for sec in ("__DATA_CONST,__objc_classlist", "__DATA,__objc_classlist"):
        if sec not in mi["sects"]:
            continue
        sva, ssz = mi["sects"][sec]
        raw = read_va(sva, ssz)
        if not raw:
            continue
        for off in range(0, len(raw) - 7, 8):
            cls = strip_ptr(struct.unpack_from("<Q", raw, off)[0])
            if not cls:
                continue
            cls_bytes = read_va(cls, 40)
            if not cls_bytes:
                continue
            isa_raw, _, _, _, data_raw = struct.unpack("<5Q", cls_bytes)
            ro = strip_ptr(data_raw & ~7)
            if not ro:
                continue
            ro_bytes = read_va(ro, 48)
            if not ro_bytes:
                continue
            name_ptr = strip_ptr(struct.unpack_from("<Q", ro_bytes, 24)[0])
            cname = read_cstr(name_ptr)
            if cname not in class_names:
                continue
            # Check both instance methods (cls) and class methods (metaclass = isa)
            for tag, caddr in (("-", cls), ("+", strip_ptr(isa_raw))):
                if not caddr:
                    continue
                cb = read_va(caddr, 40)
                if not cb:
                    continue
                cro = strip_ptr(struct.unpack_from("<Q", cb, 32)[0] & ~7)
                if not cro:
                    continue
                crob = read_va(cro, 48)
                if not crob:
                    continue
                ml_va = strip_ptr(struct.unpack_from("<Q", crob, 32)[0])
                if not ml_va:
                    continue
                ml_hdr = read_va(ml_va, 8)
                if not ml_hdr:
                    continue
                entsize_flags, cnt = struct.unpack("<II", ml_hdr)
                small = (entsize_flags & 0x80000000) != 0
                direct_sel = (entsize_flags & 0x40000000) != 0
                es = entsize_flags & 0xFFFF
                if cnt > 2000 or es == 0:
                    continue
                mb = read_va(ml_va + 8, cnt * es)
                if not mb:
                    continue
                for m in range(cnt):
                    mva = ml_va + 8 + m * es
                    if small:
                        nrel, trel, irel = struct.unpack_from("<iii", mb, m * es)
                        sel_loc = mva + nrel
                        if direct_sel:
                            mname = read_cstr(sel_loc)
                        else:
                            sp = read_va(sel_loc, 8)
                            mname = read_cstr(strip_ptr(struct.unpack("<Q", sp)[0])) if sp else ""
                        imp = mva + 8 + irel
                    else:
                        np, tp, ip = struct.unpack_from("<QQQ", mb, m * es)
                        mname = read_cstr(strip_ptr(np))
                        imp = strip_ptr(ip)
                    out.append((f"{tag}[{cname} {mname}]", imp))
    return out

imgs = read_images()
print("\n=== 2. UTTypeHEIC & UTTypePNG ===")
uti_va = imgs.get("/System/Library/Frameworks/UniformTypeIdentifiers.framework/UniformTypeIdentifiers")
ut_heic = ut_png = 0
if uti_va:
    uti = parse_macho(uti_va)
    ex = walk_exports(uti, lambda s: s in ("_UTTypeHEIC", "_UTTypePNG"))
    ut_heic = ex.get("_UTTypeHEIC", 0)
    ut_png = ex.get("_UTTypePNG", 0)
    print(f"  UniformTypeIdentifiers @ {hex(uti_va)}: UTTypeHEIC={hex(ut_heic)} UTTypePNG={hex(ut_png)}")

print("\n=== 3. CMCapture (BWImageQueueSinkNode & FigCapturePreloadShaders) ===")
cm_va = imgs.get("/System/Library/PrivateFrameworks/CMCapture.framework/CMCapture")
if cm_va:
    cm = parse_macho(cm_va)
    ex = walk_exports(cm, lambda s: "PreloadShader" in s or "PrewarmThread" in s or "CaptureDeviceCreate" in s)
    print("  exports:", {k: hex(v) for k, v in ex.items()})
    if "_FigCapturePreloadShaders" in ex:
        fva = ex["_FigCapturePreloadShaders"]
        raw = read_va(fva, 48 * 4)
        ws = struct.unpack("<48I", raw)
        print(f"  FigCapturePreloadShaders @ {hex(fva)} (sub={va_loc(fva)[0]}):")
        print("   ", " ".join(f"{w:08x}" for w in ws[:24]))
        for pc, pc2, op, targ in decode_adrp_target(ws, fva):
            print(f"    {hex(pc)} {op} -> {hex(targ)}")
            # Check if target is a block descriptor / invoke fn in __TEXT
            fn_t = va_loc(targ)[0]
            if fn_t and targ < 0x1E0000000:
                tw = dump_words(targ, 24)
                if tw:
                    print(f"      code @ {hex(targ)}: {' '.join(tw[:16])}")
    meths = find_objc_methods(cm, {"BWImageQueueSinkNode"})
    print(f"  BWImageQueueSinkNode methods ({len(meths)}):")
    for m, imp in meths:
        if "render" in m.lower() or "sample" in m.lower() or "prepare" in m.lower():
            print(f"    {m} @ {hex(imp)}")

print("\n=== 4. PhotosFormats (PFParallaxAssetResource & PFFigEncode*) ===")
pf_va = imgs.get("/System/Library/PrivateFrameworks/PhotosFormats.framework/PhotosFormats")
if pf_va:
    pf = parse_macho(pf_va)
    ex = walk_exports(pf, lambda s: "PFFigEncodeCVPixelBuffer" in s or "PFFigJPEGData" in s)
    for k, v in sorted(ex.items()):
        print(f"  export {k} @ {hex(v)} (sub={va_loc(v)[0]})")
        raw = read_va(v, 96 * 4)
        if raw:
            ws = struct.unpack("<96I", raw)
            for pc, pc2, op, targ in decode_adrp_target(ws, v):
                val4 = read_va(targ, 4)
                ptr8 = read_va(targ, 8)
                pstr = ""
                if ptr8:
                    p = strip_ptr(struct.unpack("<Q", ptr8)[0])
                    if p:
                        cf = read_va(p, 32)
                        if cf:
                            cp = strip_ptr(struct.unpack_from("<Q", cf, 16)[0])
                            if cp:
                                pstr = read_cstr(cp, 32)
                idx = (pc - v) // 4
                ctx = [f"{ws[k]:08x}" for k in range(idx, min(len(ws), idx + 3))]
                print(f"    {hex(pc)} {op}->{hex(targ)} raw4={val4!r} cf={pstr!r} w={ctx}")
    if ut_heic:
        slots = find_got_slots(pf, ut_heic)
        targs = [ut_heic] + slots
        lmap = {x: "UTTypeHEIC" for x in targs}
        for pc, op, cand, lbl, bva, ctx in scan_text_for_targets(pf, targs, lmap):
            print(f"  PhotosFormats xref {lbl} @ {hex(pc)} ({op} {hex(cand)}, sub={va_loc(pc)[0]}): from {hex(bva)} {' '.join(ctx)}")

print("\n=== 5. PosterBoardServices (PRSCodableImage -> UTTypeHEIC) ===")
pbs_va = imgs.get("/System/Library/PrivateFrameworks/PosterBoardServices.framework/PosterBoardServices")
if pbs_va and ut_heic:
    pbs = parse_macho(pbs_va)
    slots = find_got_slots(pbs, ut_heic)
    targs = [ut_heic] + slots
    lmap = {x: "UTTypeHEIC" for x in targs}
    for pc, op, cand, lbl, bva, ctx in scan_text_for_targets(pbs, targs, lmap):
        print(f"  PosterBoardServices xref {lbl} @ {hex(pc)} ({op} {hex(cand)}, sub={va_loc(pc)[0]}): from {hex(bva)} {' '.join(ctx)}")

print("\n=== 6. FrontBoardServices (_FBSSnapshot -> kCASnapshotFormatWideGamut) ===")
fbs_va = imgs.get("/System/Library/PrivateFrameworks/FrontBoardServices.framework/FrontBoardServices")
qc_va = imgs.get("/System/Library/Frameworks/QuartzCore.framework/QuartzCore")
if fbs_va and qc_va:
    fbs = parse_macho(fbs_va)
    qc = parse_macho(qc_va)
    qex = walk_exports(qc, lambda s: "kCASnapshotFormatWideGamut" in s)
    wg = qex.get("_kCASnapshotFormatWideGamut", 0)
    print(f"  kCASnapshotFormatWideGamut @ {hex(wg)}")
    if wg:
        slots = find_got_slots(fbs, wg)
        targs = [wg] + slots
        lmap = {x: "kCASnapshotFormatWideGamut" for x in targs}
        for pc, op, cand, lbl, bva, ctx in scan_text_for_targets(fbs, targs, lmap):
            print(f"  FrontBoardServices xref {lbl} @ {hex(pc)} ({op} {hex(cand)}, sub={va_loc(pc)[0]}): from {hex(bva)} {' '.join(ctx)}")
