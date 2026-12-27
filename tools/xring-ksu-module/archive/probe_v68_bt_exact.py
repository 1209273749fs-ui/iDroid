#!/usr/bin/env python3
import os, re, struct, plistlib

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"
BT_BIN = os.path.join(ROOT, "usr/sbin/bluetoothd")
CACHE = os.path.join(ROOT, "System/Library/Caches/idroid")

def cstrings_near(buf, off, before=256, after=768):
    lo = max(0, off - before)
    hi = min(len(buf), off + after)
    chunk = buf[lo:hi]
    out = []
    for m in re.finditer(rb"[\x20-\x7e]{3,120}", chunk):
        out.append((lo + m.start(), m.group().decode("ascii", "replace")))
    return out

def parse_macho_segs(buf):
    magic = struct.unpack_from("<I", buf, 0)[0]
    base = 0
    if magic in (0xbebafeca, 0xcafebabe):
        # fat binary
        nfat = struct.unpack_from(">I", buf, 4)[0]
        for i in range(nfat):
            cputype, cpusub, foff, fsz, align = struct.unpack_from(">IIIII", buf, 8 + i * 20)
            if cputype == 0x0100000c:
                base = foff
                break
    magic = struct.unpack_from("<I", buf, base)[0]
    if magic != 0xfeedfacf:
        return base, []
    ncmds = struct.unpack_from("<I", buf, base + 16)[0]
    off = base + 32
    segs = []
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", buf, off)
        if cmd == 0x19:  # LC_SEGMENT_64
            name = buf[off+8:off+24].split(b"\x00", 1)[0].decode("ascii", "replace")
            vmaddr, vmsize, fileoff, filesize = struct.unpack_from("<QQQQ", buf, off + 24)
            segs.append((name, vmaddr, vmsize, base + fileoff, filesize))
        off += cmdsize
    return base, segs

def foff_to_va(segs, foff):
    for name, vm, vsz, fo, fsz in segs:
        if fo <= foff < fo + fsz:
            return vm + (foff - fo)
    return None

def va_to_foff(segs, va):
    for name, vm, vsz, fo, fsz in segs:
        if vm <= va < vm + fsz:
            return fo + (va - vm)
    return None

def read_cstr(buf, segs, va, maxlen=100):
    fo = va_to_foff(segs, va)
    if fo is None or fo < 0 or fo >= len(buf):
        return None
    end = buf.find(b"\x00", fo, min(len(buf), fo + maxlen))
    if end == -1 or end == fo:
        return None
    s = buf[fo:end]
    if all(32 <= c < 127 for c in s):
        return s.decode("ascii")
    return None

def find_adrp_add_xrefs(buf, segs, target_va):
    target_page = target_va & ~0xfff
    target_off = target_va & 0xfff
    hits = []
    for name, vm, vsz, fo, fsz in segs:
        if name != "__TEXT":
            continue
        code = buf[fo:fo+fsz]
        n = len(code) // 4
        for i in range(n - 1):
            w0 = struct.unpack_from("<I", code, i * 4)[0]
            if (w0 & 0x9f000000) != 0x90000000:
                continue
            rd = w0 & 0x1f
            immlo = (w0 >> 29) & 3
            immhi = (w0 >> 5) & 0x7ffff
            imm = (immhi << 2) | immlo
            if imm & (1 << 20):
                imm -= (1 << 21)
            pc = vm + i * 4
            page = (pc & ~0xfff) + (imm << 12)
            if page != target_page:
                continue
            # Look ahead up to 4 instructions for ADD xd, xrd, #target_off
            for k in range(1, min(5, n - i)):
                w1 = struct.unpack_from("<I", code, (i + k) * 4)[0]
                if (w1 & 0xffc00000) == 0x91000000:
                    rn = (w1 >> 5) & 0x1f
                    imm12 = (w1 >> 10) & 0xfff
                    if rn == rd and imm12 == target_off:
                        hits.append(pc)
                        break
    return hits

def strings_in_func_window(buf, segs, center_va, before=0x200, after=0x600):
    fo0 = va_to_foff(segs, center_va - before)
    fo1 = va_to_foff(segs, center_va + after)
    if fo0 is None or fo1 is None:
        return []
    out = []
    seen = set()
    n = (fo1 - fo0) // 4
    for i in range(n - 1):
        w0 = struct.unpack_from("<I", buf, fo0 + i * 4)[0]
        if (w0 & 0x9f000000) != 0x90000000:
            continue
        rd = w0 & 0x1f
        immlo = (w0 >> 29) & 3
        immhi = (w0 >> 5) & 0x7ffff
        imm = (immhi << 2) | immlo
        if imm & (1 << 20):
            imm -= (1 << 21)
        pc = (center_va - before) + i * 4
        page = (pc & ~0xfff) + (imm << 12)
        for k in range(1, min(4, n - i)):
            w1 = struct.unpack_from("<I", buf, fo0 + (i + k) * 4)[0]
            if (w1 & 0xffc00000) == 0x91000000:
                rn = (w1 >> 5) & 0x1f
                imm12 = (w1 >> 10) & 0xfff
                if rn == rd:
                    s = read_cstr(buf, segs, page + imm12)
                    if s and s not in seen:
                        seen.add(s)
                        out.append((hex(pc), s))
                    break
    return out

print("=== 1. V68 BLUETOOTHD TRANSPORT PARSER ===")
if not os.path.exists(BT_BIN):
    print("MISSING:", BT_BIN)
else:
    buf = open(BT_BIN, "rb").read()
    base, segs = parse_macho_segs(buf)
    print(f"size={len(buf)} segs={[(s[0], hex(s[1]), hex(s[4])) for s in segs]}")
    for needle in [b"BT_HCI_TRANSPORT\x00", b"BT_HCI_TRANSPORT", b"/dev/cu.bluetooth", b"HWIdentifiers\x00"]:
        offs = [m.start() for m in re.finditer(re.escape(needle), buf)]
        print(f"\n-- needle {needle!r} hits={len(offs)} --")
        for o in offs[:3]:
            va = foff_to_va(segs, o)
            print(f"  foff={hex(o)} va={hex(va) if va else None}")
            if needle == b"BT_HCI_TRANSPORT\x00" and va:
                xrefs = find_adrp_add_xrefs(buf, segs, va)
                print(f"  xrefs={[hex(x) for x in xrefs]}")
                for xr in xrefs[:2]:
                    print(f"  strings near func {hex(xr)}:")
                    for pc, s in strings_in_func_window(buf, segs, xr, 0x180, 0x900):
                        print(f"    {pc}: {s!r}")
            elif needle == b"HWIdentifiers\x00" and va:
                xrefs = find_adrp_add_xrefs(buf, segs, va)
                print(f"  xrefs={[hex(x) for x in xrefs]}")
                for xr in xrefs[:2]:
                    print(f"  strings near func {hex(xr)}:")
                    for pc, s in strings_in_func_window(buf, segs, xr, 0x200, 0x700):
                        print(f"    {pc}: {s!r}")
            else:
                for so, ss in cstrings_near(buf, o, 128, 384)[:20]:
                    print(f"    {hex(so)}: {ss!r}")

    print("\n=== 2. V68 BLUETOOTHD TRANSPORT / CHIP / IOKIT KEYWORDS ===")
    for pat in [rb"VIRT", rb"MOCK", rb"UART", rb"SOCKET", rb"PIPE", rb"IPC", rb"FIFO", rb"BTHCI", rb"OLYHAL", rb"AppleConvergedIPC[A-Za-z0-9_]*", rb"AppleBluetooth[A-Za-z0-9_]*", rb"AppleOLY[A-Za-z0-9_]*", rb"AppleBT[A-Za-z0-9_]*"]:
        ms = sorted(set(m.group().decode("ascii", "replace") for m in re.finditer(pat, buf)))
        if len(ms) <= 12:
            print(f"  {pat.decode()}: {ms}")
        else:
            print(f"  {pat.decode()}: ({len(ms)}) {ms[:12]}")

print("\n=== 3. LAUNCHD.PLIST BLUETOOTHD CHECK ===")
lp = os.path.join(ROOT, "System/Library/xpc/launchd.plist")
if os.path.exists(lp):
    d = plistlib.load(open(lp, "rb"))
    for sec in ("LaunchDaemons", "Services"):
        m = d.get(sec) or {}
        for k, v in m.items():
            if "bluetooth" in k.lower():
                print(f"  {sec}[{k}]: Program={v.get('Program') or (v.get('ProgramArguments') or [None])[0]} Disabled={v.get('Disabled')} KeepAlive={v.get('KeepAlive')} MachServices={list((v.get('MachServices') or {}).keys())[:5]}")

print("\n=== 4. DEVICETREE BT / OLY / UART NODES ===")
dtp = os.path.join(CACHE, "DeviceTree")
if os.path.exists(dtp):
    dt = open(dtp, "rb").read()
    print(f"DeviceTree size={len(dt)} head16={dt[:16].hex()}")
    for kw in [b"bluetooth", b"bt-", b"oly", b"uart", b"4387", b"4388", b"4397", b"sunburst", b"koa", b"c1", b"n1", b"wireless"]:
        offs = [m.start() for m in re.finditer(kw, dt, re.I)]
        if offs:
            samples = []
            for o in offs[:4]:
                s = dt[max(0, o-20):min(len(dt), o+44)]
                samples.append("".join(chr(c) if 32 <= c < 127 else "." for c in s))
            print(f"  DT {kw.decode()}: {len(offs)} hits -> {samples}")
