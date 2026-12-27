#!/usr/bin/env python3
"""Read-only probe for V68AP (iPhone Duo 24B91034) bluetoothd HCI vendor opcodes,
CrashReporter logs, GPU cache state, and CA_HEARTBEAT_RATE / display refresh support."""
import os
import re
import struct
import glob

BASE = "/data/user/0/dev.idroid.panel/files/duo"
ROOT = BASE + "/root"
BT_BIN = ROOT + "/usr/sbin/bluetoothd"

SETUP_OPCODES = [0xfc06, 0xff0b, 0xfe44]
UNKNOWN_OPCODES = [
    0xfff8, 0xfdf3, 0xfe01, 0xfe85, 0xffa3, 0xff71,
    0xfda3, 0xff69, 0xffea, 0xff4a, 0xff4b, 0xff4c,
    0xfeec, 0xfe8a, 0xfdad, 0xfd10, 0xfd73,
]
KEY_OPCODES = [0xfd73, 0xfd10, 0xfff8, 0xffa3, 0xfeec, 0xfc06, 0xff0b, 0xfe44]


def parse_macho_sections(data):
    """Parse 64-bit Mach-O (or FAT slice) segments & sections."""
    off = 0
    magic = struct.unpack_from("<I", data, 0)[0]
    if magic in (0xbebafeca, 0xcafebabe):
        nfat = struct.unpack_from(">I", data, 4)[0]
        for i in range(nfat):
            cputype, cpusub, foff, fsz, _ = struct.unpack_from(">IIIII", data, 8 + i * 20)
            if cputype == 0x0100000c:  # CPU_TYPE_ARM64
                off = foff
                break
    magic = struct.unpack_from("<I", data, off)[0]
    if magic != 0xfeedfacf:
        return off, []
    _, _, _, _, ncmds, _, _, _ = struct.unpack_from("<IIIIIIII", data, off)
    pos = off + 32
    sects = []
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", data, pos)
        if cmd == 0x19:  # LC_SEGMENT_64
            segname = data[pos + 8:pos + 24].split(b"\x00", 1)[0].decode("latin1")
            nsects = struct.unpack_from("<I", data, pos + 64)[0]
            spos = pos + 72
            for _ in range(nsects):
                sname = data[spos:spos + 16].split(b"\x00", 1)[0].decode("latin1")
                addr, size, foff, _, _, _, _, _ = struct.unpack_from("<QQIIIIII", data, spos + 32)
                sects.append((segname, sname, addr, size, off + foff))
                spos += 80
        pos += cmdsize
    return off, sects


def va_to_foff(sects, va):
    for _, _, addr, size, foff in sects:
        if addr <= va < addr + size:
            return foff + (va - addr)
    return None


def read_cstr(data, foff, max_len=96):
    if foff is None or foff < 0 or foff >= len(data):
        return None
    end = data.find(b"\x00", foff, min(len(data), foff + max_len))
    if end <= foff:
        return None
    raw = data[foff:end]
    if all(32 <= b < 127 for b in raw):
        return raw.decode("ascii")
    return None


def nearby_strings(data, sects, text_foff, text_va, hit_idx, window=48):
    """Resolve ADRP+ADD cstring references within +/- window instructions."""
    found = []
    seen = set()
    start = max(0, hit_idx - window)
    end = hit_idx + window
    # Track recent ADRP per reg
    adrp_val = {}
    for idx in range(start, end):
        foff = text_foff + idx * 4
        if foff + 4 > len(data):
            break
        ins = struct.unpack_from("<I", data, foff)[0]
        va = text_va + idx * 4
        # ADRP: op=1, bit 28..24 = 10000 -> (ins & 0x9f000000) == 0x90000000
        if (ins & 0x9f000000) == 0x90000000:
            rd = ins & 0x1f
            immlo = (ins >> 29) & 0x3
            immhi = (ins >> 5) & 0x7ffff
            imm = (immhi << 2) | immlo
            if imm & (1 << 20):
                imm -= (1 << 21)
            adrp_val[rd] = ((va & ~0xfff) + (imm << 12)) & 0xffffffffffffffff
        # ADD (imm12, 64-bit): (ins & 0xff800000) == 0x91000000
        elif (ins & 0xff800000) == 0x91000000:
            rn = (ins >> 5) & 0x1f
            if rn in adrp_val:
                imm12 = (ins >> 10) & 0xfff
                shift = 12 if ((ins >> 22) & 1) else 0
                target = adrp_val[rn] + (imm12 << shift)
                s = read_cstr(data, va_to_foff(sects, target))
                if s and len(s) >= 3 and s not in seen:
                    seen.add(s)
                    found.append((idx - hit_idx, s))
    return found


def decode_mov_imm16(ins):
    """Return (op_type, rd, imm16) if ins is MOVZ/MOVN Wd/Xd, #imm16 (hw=0)."""
    # MOVZ Wd, #imm16 (shift 0): 0x52800000 mask 0xffe00000
    # MOVZ Xd, #imm16 (shift 0): 0xd2800000 mask 0xffe00000
    # MOVN Wd, #imm16 (shift 0): 0x12800000 mask 0xffe00000
    # MOVN Xd, #imm16 (shift 0): 0x92800000 mask 0xffe00000
    top = ins & 0xffe00000
    rd = ins & 0x1f
    imm16 = (ins >> 5) & 0xffff
    if top in (0x52800000, 0xd2800000):
        return ("MOVZ", rd, imm16)
    if top in (0x12800000, 0x92800000):
        return ("MOVN", rd, (~imm16) & 0xffff)
    return None


def probe_bluetoothd():
    print("=== 1. BLUETOOTHD OPCODE ANALYSIS ===")
    if not os.path.exists(BT_BIN):
        print("  MISSING:", BT_BIN)
        return
    data = open(BT_BIN, "rb").read()
    _, sects = parse_macho_sections(data)
    text_secs = [s for s in sects if s[0] == "__TEXT" and s[1] == "__text"]
    print(f"  bluetoothd size={len(data)} sections={len(sects)} text_secs={len(text_secs)}")
    if not text_secs:
        return
    _, _, text_va, text_sz, text_foff = text_secs[0]
    print(f"  __text va=0x{text_va:x} size=0x{text_sz:x} foff=0x{text_foff:x}")

    # Build fast set of exact 32-bit MOVZ/MOVN Wd/Xd encodings for all target opcodes
    # Opcode val v can be encoded as:
    #   MOVZ Wd/Xd, #v (hw=0)
    #   MOVN Wd, #(~v & 0xffff) -> Wait: MOVN Wd gives 0xffff0000 | v, only if sign-extended; check both!
    # Also check OCF (v & 0x3ff) when paired with OGF (0x3f), or exact v!
    target_set = set(SETUP_OPCODES + UNKNOWN_OPCODES)
    hits_by_op = {op: [] for op in target_set}

    n_ins = text_sz // 4
    ins_arr = struct.unpack_from(f"<{n_ins}I", data, text_foff)
    for idx, ins in enumerate(ins_arr):
        top = ins & 0xffe00000
        if top in (0x52800000, 0xd2800000):
            imm = (ins >> 5) & 0xffff
            if imm in target_set:
                hits_by_op[imm].append((idx, "MOVZ", ins & 0x1f))
        elif top in (0x12800000, 0x92800000):
            inv = (~((ins >> 5) & 0xffff)) & 0xffff
            if inv in target_set:
                # Only count MOVN if not a negative small number (-1..-16) unless specifically tracked
                hits_by_op[inv].append((idx, "MOVN", ins & 0x1f))

    print("  --- MOVZ/MOVN hit counts in __text ---")
    for op in SETUP_OPCODES + UNKNOWN_OPCODES:
        h = hits_by_op[op]
        print(f"    0x{op:04x}: {len(h)} hits")

    print("  --- Detailed context for KEY opcodes (especially 0xfd73) ---")
    for op in KEY_OPCODES:
        h = hits_by_op[op]
        print(f"  * 0x{op:04x} ({len(h)} hits, showing up to 6):")
        for idx, kind, rd in h[:6]:
            va = text_va + idx * 4
            # Check nearby BL / CMP / MOVZ instructions (+/- 16 insns)
            strs = nearby_strings(data, sects, text_foff, text_va, idx, window=48)
            s_preview = [f"{d:+d}:{s}" for d, s in strs[:6]]
            # Also dump +/- 6 instruction words around hit for 0xfd73
            extra = ""
            if op == 0xfd73:
                w = ins_arr[max(0, idx - 6):min(n_ins, idx + 12)]
                extra = " words=" + " ".join(f"{x:08x}" for x in w)
            print(f"      va=0x{va:x} {kind} r{rd} strs={s_preview}{extra}")

    # Also check __const / __DATA_CONST for 16-bit opcode tables containing 0xfd73 & 0xfd10
    print("  --- Table scan for 0xfd73 (u16 LE 73 fd) in non-__text sections ---")
    needle = struct.pack("<H", 0xfd73)
    for seg, sname, addr, size, foff in sects:
        if sname == "__text" or size == 0:
            continue
        blob = data[foff:foff + size]
        pos = 0
        while True:
            p = blob.find(needle, pos)
            if p < 0:
                break
            ctx_start = max(0, p - 16)
            ctx_end = min(len(blob), p + 24)
            # Check if any other unknown/setup opcode appears nearby
            nearby_ops = []
            for o in range(ctx_start, ctx_end - 1, 2):
                v = struct.unpack_from("<H", blob, o)[0]
                if v in target_set:
                    nearby_ops.append(f"0x{v:04x}@{o-p:+d}")
            if len(nearby_ops) >= 2 or sname in ("__const", "__objc_const"):
                print(f"    {seg},{sname} va=0x{addr+p:x} ops={nearby_ops} hex={blob[ctx_start:ctx_end].hex()}")
            pos = p + 2

    # Check ASCII mentions of fd73 / OLY / HCI failure strings
    print("  --- bluetoothd strings matching fd73 / restart / fatal / transport ---")
    for pat in [b"fd73", b"FD73", b"fe44", b"FE44", b"fc06", b"FC06", b"0x%04x", b"HCICommand", b"VendorSpecific"]:
        ms = [m.start() for m in re.finditer(re.escape(pat), data)]
        if ms:
            samples = []
            for off in ms[:4]:
                s = data[max(0, off - 24):min(len(data), off + 48)]
                s = "".join(chr(b) if 32 <= b < 127 else "." for b in s)
                samples.append(s)
            print(f"    pat={pat.decode()}: {len(ms)} hits, sample={samples[:2]}")


def probe_crashes_and_prefs():
    print("\n=== 2. CRASH REPORTER & BLUETOOTH PREFS ===")
    cdir = ROOT + "/private/var/mobile/Library/Logs/CrashReporter"
    if os.path.isdir(cdir):
        files = sorted(glob.glob(cdir + "/*"), key=os.path.getmtime, reverse=True)
        print(f"  CrashReporter total={len(files)}, latest 8:")
        for f in files[:8]:
            print(f"    {os.path.basename(f)} ({os.path.getsize(f)}B)")
        bt_crashes = [f for f in files if "bluetooth" in os.path.basename(f).lower()]
        print(f"  bluetooth crashes={len(bt_crashes)}")
        if bt_crashes:
            txt = open(bt_crashes[0], errors="replace").read(1200)
            print("  latest bt crash head:\n" + txt[:600])
    else:
        print("  CrashReporter dir missing")

    print("\n=== 3. PANEL PREFS, DISPLAY-MODE & GPU PIPELINE CACHE ===")
    for p in [
        "/data/user/0/dev.idroid.panel/shared_prefs/panel.xml",
        BASE + "/display-mode",
        BASE + "/gpu-driver",
    ]:
        if os.path.exists(p):
            print(f"  {os.path.basename(p)}: {open(p, errors='replace').read().strip()[:300]}")
    for gdir in [BASE + "/gpu", "/data/user/0/dev.idroid.panel/files/gpu", "/data/user/0/dev.idroid.panel/cache"]:
        if os.path.isdir(gdir):
            total_b = 0
            cnt = 0
            for r, _, fs in os.walk(gdir):
                for fn in fs:
                    cnt += 1
                    try:
                        total_b += os.path.getsize(os.path.join(r, fn))
                    except OSError:
                        pass
            print(f"  dir {gdir}: {cnt} files, {total_b / (1024*1024):.1f} MiB")


def probe_quartzcore_refresh():
    print("\n=== 4. QUARTZCORE CA_HEARTBEAT_RATE & REFRESH CHECK ===")
    qc_sub = ROOT + "/private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld/dyld_shared_cache_arm64e_x1.01"
    if not os.path.exists(qc_sub):
        print("  subcache .01 missing")
        return
    blob = open(qc_sub, "rb").read()
    for pat in [b"CA_HEARTBEAT_RATE", b"IOMFBDisplayRefresh", b"displayMinRefreshInterval", b"CADisplayMaxRefreshRate", b"CA_ENABLE_PROMOTION"]:
        pos = blob.find(pat)
        print(f"  {pat.decode()}: {'FOUND @ ' + hex(pos) if pos >= 0 else 'NOT FOUND'}")


if __name__ == "__main__":
    probe_bluetoothd()
    probe_crashes_and_prefs()
    probe_quartzcore_refresh()
