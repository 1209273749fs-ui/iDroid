#!/usr/bin/env python3
"""Read-only (<2s) V68 (24B91034) patch-site locator:
1. Exact VA & 4-byte words of '/System/Library/MediaCapture/ISP.mediacapture' in subcache .13
2. ADRP+ADD xrefs & surrounding instructions for CAEnableDeepFramebuffer in QuartzCore
3. FigCapturePreloadShaders / PrewarmThreadSafeSBPs in CMCapture
4. Checks /Library/Managed Preferences symlink on Duo root
"""
import os
import struct

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"
DYLD_DIR = os.path.join(ROOT, "private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld")

print("=== 0. MANAGED PREFS SYMLINK CHECK ===")
for p in [
    "Library/Managed Preferences",
    "Library/Managed Preferences/mobile",
    "private/var/Managed Preferences",
]:
    full = os.path.join(ROOT, p)
    if os.path.islink(full):
        print(f"  {p} -> {os.readlink(full)}")
    elif os.path.exists(full):
        print(f"  {p} (dir/file exists)")
    else:
        print(f"  {p} MISSING")


def read_mappings(fp):
    with open(fp, "rb") as f:
        hdr = f.read(0x400)
        moff, mcnt = struct.unpack_from("<II", hdr, 16)
        f.seek(moff)
        raw = f.read(mcnt * 32)
    maps = []
    for i in range(mcnt):
        addr, size, foff, maxp, initp = struct.unpack_from("<QQQII", raw, i * 32)
        maps.append((addr, size, foff, initp))
    return maps


def foff_to_va(maps, off):
    for addr, size, foff, _ in maps:
        if foff <= off < foff + size:
            return addr + (off - foff)
    return None


def va_to_foff(maps, va):
    for addr, size, foff, _ in maps:
        if addr <= va < addr + size:
            return foff + (va - addr)
    return None


def find_subcache_for_va(va):
    for fn in sorted(os.listdir(DYLD_DIR)):
        if not fn.startswith("dyld_shared_cache_arm64e_x1"):
            continue
        if fn.endswith((".idroid-islands", ".map", ".atlas", ".symbols")):
            continue
        fp = os.path.join(DYLD_DIR, fn)
        maps = read_mappings(fp)
        foff = va_to_foff(maps, va)
        if foff is not None:
            return fn, fp, maps, foff
    return None, None, None, None


def macho_text_range(fp, maps, img_va):
    foff = va_to_foff(maps, img_va)
    with open(fp, "rb") as f:
        f.seek(foff)
        hdr = f.read(32)
        magic, _, _, _, ncmds, sizeofcmds, _, _ = struct.unpack("<IIIIIIII", hdr)
        if magic != 0xFEEDFACF:
            return None
        cmds = f.read(sizeofcmds)
    pos = 0
    for _ in range(ncmds):
        cmd, sz = struct.unpack_from("<II", cmds, pos)
        if cmd == 0x19:  # LC_SEGMENT_64
            segname = cmds[pos + 8 : pos + 24].split(b"\x00", 1)[0]
            vmaddr, vmsize, fileoff, filesize, _, _, nsects, _ = struct.unpack_from("<QQQQIIII", cmds, pos + 24)
            if segname == b"__TEXT":
                for s in range(nsects):
                    so = pos + 72 + s * 80
                    sname = cmds[so : so + 16].split(b"\x00", 1)[0]
                    saddr, ssize = struct.unpack_from("<QQ", cmds, so + 32)
                    if sname == b"__text":
                        return saddr, ssize
                return vmaddr, vmsize
        pos += sz
    return None


def scan_adrp_add_xrefs(fp, maps, text_va, text_sz, target_vas):
    """Scan __text for ADRP Rd, page + ADD Rd2, Rd, #off matching any target_va."""
    foff = va_to_foff(maps, text_va)
    data = open(fp, "rb").read()
    target_pages = {va & ~0xFFF: [] for va in target_vas}
    for va in target_vas:
        target_pages[va & ~0xFFF].append(va)
    nwords = text_sz // 4
    words = struct.unpack_from(f"<{nwords}I", data, foff)
    results = []
    for i, w in enumerate(words):
        if (w & 0x9F000000) != 0x90000000:
            continue
        pc = text_va + i * 4
        immhi = (w >> 5) & 0x7FFFF
        immlo = (w >> 29) & 0x3
        imm = (immhi << 2) | immlo
        if imm & (1 << 20):
            imm -= 1 << 21
        page = (pc & ~0xFFF) + (imm << 12)
        if page not in target_pages:
            continue
        rd = w & 31
        # Look ahead up to 8 instructions for ADD x?, x{rd}, #imm12
        for j in range(1, min(9, nwords - i)):
            w2 = words[i + j]
            if (w2 & 0xFF800000) == 0x91000000:  # ADD (immediate, 64-bit, shift=0)
                rn2 = (w2 >> 5) & 31
                if rn2 == rd:
                    imm12 = (w2 >> 10) & 0xFFF
                    cand = page + imm12
                    if cand in target_pages[page]:
                        lo = max(0, i - 6)
                        hi = min(nwords, i + 26)
                        dump = [f"{words[k]:08x}" for k in range(lo, hi)]
                        results.append((cand, pc, text_va + lo * 4, dump))
    return results


print("\n=== 1. V68 CAMERA PATH IN SUBCACHE .13 ===")
fp13 = os.path.join(DYLD_DIR, "dyld_shared_cache_arm64e_x1.13")
m13 = read_mappings(fp13)
d13 = open(fp13, "rb").read()
needle = b"/System/Library/MediaCapture/ISP.mediacapture\x00"
pos = d13.find(needle)
if pos >= 0:
    va = foff_to_va(m13, pos)
    # Show the 4-byte aligned window covering "ISP."
    isp_off = pos + len(b"/System/Library/MediaCapture/")
    isp_va = va + len(b"/System/Library/MediaCapture/")
    al_off = isp_off & ~3
    al_va = isp_va & ~3
    w0, w1 = struct.unpack_from("<II", d13, al_off)
    print(f"  str foff={hex(pos)} va={hex(va)} isp_va={hex(isp_va)}")
    print(f"  aligned va={hex(al_va)} raw={d13[al_off:al_off+8]!r} words=[{hex(w0)}, {hex(w1)}]")
else:
    print("  NOT FOUND")

print("\n=== 2. QUARTZCORE CAEnableDeepFramebuffer XREFS ===")
qc_va = 0x184260000
qc_fn, qc_fp, qc_maps, _ = find_subcache_for_va(qc_va)
print(f"  QuartzCore in {qc_fn}")
if qc_fp:
    tr = macho_text_range(qc_fp, qc_maps, qc_va)
    print(f"  QuartzCore __text: {hex(tr[0])} size={hex(tr[1])}")
    d01 = open(qc_fp, "rb").read()
    targets = {}
    for s in [b"CAEnableDeepFramebuffer\x00", b"HasExtendedColorDisplay\x00"]:
        p = d01.find(s)
        if p >= 0:
            v = foff_to_va(qc_maps, p)
            targets[v] = s[:-1].decode()
            print(f"  string {s[:-1].decode()} @ foff={hex(p)} va={hex(v)}")
    # Also find CFSTR (__cfstring) pointing to CAEnableDeepFramebuffer
    xrefs = scan_adrp_add_xrefs(qc_fp, qc_maps, tr[0], tr[1], list(targets.keys()))
    print(f"  direct cstring xrefs: {len(xrefs)}")
    for cand, pc, base_va, dump in xrefs[:6]:
        print(f"  XREF {targets[cand]} @ pc={hex(pc)} (dump from {hex(base_va)}):")
        print("   ", " ".join(dump[:16]))
        print("   ", " ".join(dump[16:]))
    # Also check __cfstring pointers to those strings
    cf_targets = {}
    for sva, sname in targets.items():
        # CFString struct on arm64e: isa(8), flags(8), ptr(8), len(8) - ptr may have PAC tag or be raw/rebased
        pat = struct.pack("<I", sva & 0xFFFFFFFF)
        idx = 0
        while True:
            q = d01.find(pat, idx)
            if q < 0:
                break
            qva = foff_to_va(qc_maps, q)
            if qva and (q & 7) == 0:
                # check if length field at q+8 matches len(sname)
                ln = struct.unpack_from("<Q", d01, q + 8)[0]
                if ln == len(sname):
                    cf_va = qva - 16
                    cf_targets[cf_va] = f"CFSTR({sname})"
                    print(f"  CFSTR({sname}) @ va={hex(cf_va)}")
            idx = q + 4
    if cf_targets:
        cxrefs = scan_adrp_add_xrefs(qc_fp, qc_maps, tr[0], tr[1], list(cf_targets.keys()))
        print(f"  CFSTR xrefs: {len(cxrefs)}")
        for cand, pc, base_va, dump in cxrefs[:6]:
            print(f"  XREF {cf_targets[cand]} @ pc={hex(pc)} (dump from {hex(base_va)}):")
            print("   ", " ".join(dump[:16]))
            print("   ", " ".join(dump[16:]))

print("\n=== 3. CMCAPTURE PrewarmThreadSafeSBPs / FigCapturePreloadShaders ===")
cm_va = 0x1B0404000
cm_fn, cm_fp, cm_maps, _ = find_subcache_for_va(cm_va)
print(f"  CMCapture in {cm_fn}")
if cm_fp:
    tr = macho_text_range(cm_fp, cm_maps, cm_va)
    print(f"  CMCapture __text: {hex(tr[0])} size={hex(tr[1])}")
    dcm = open(cm_fp, "rb").read()
    for s in [b"FigCapturePreloadShaders", b"PrewarmThreadSafeSBPs"]:
        p = dcm.find(s)
        if p >= 0:
            print(f"  found {s.decode()} in {cm_fn} @ foff={hex(p)} va={hex(foff_to_va(cm_maps, p) or 0)}")
