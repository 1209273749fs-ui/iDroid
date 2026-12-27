#!/usr/bin/env python3
"""Read-only probe for:
1. All 18 Duo V68AP bluetoothd vendor opcodes (0xfff8..0xfd73): exact _ACI_* function names,
   X4 reply callback VAs, ByteStream_NumReadBytesAvail(bs) >= N requirements, and callers of 0xfd73.
2. Where V68AP gets its inner-screen 2007x2853 (@3x) dimensions (plists / registry.bin / BackBoard).
"""
import os
import re
import struct

BASE = "/data/user/0/dev.idroid.panel/files/duo"
ROOT = BASE + "/root"
BT_BIN = ROOT + "/usr/sbin/bluetoothd"

OPCODES = [
    0xfc06, 0xff0b, 0xfe44,
    0xfff8, 0xfdf3, 0xfe01, 0xfe85, 0xffa3, 0xff71,
    0xfda3, 0xff69, 0xffea, 0xff4a, 0xff4b, 0xff4c,
    0xfeec, 0xfe8a, 0xfdad, 0xfd10, 0xfd73,
]


def parse_macho_sections(data):
    off = 0
    magic = struct.unpack_from("<I", data, 0)[0]
    if magic in (0xbebafeca, 0xcafebabe):
        nfat = struct.unpack_from(">I", data, 4)[0]
        for i in range(nfat):
            cputype, _, foff, _, _ = struct.unpack_from(">IIIII", data, 8 + i * 20)
            if cputype == 0x0100000c:
                off = foff
                break
    _, _, _, _, ncmds, _, _, _ = struct.unpack_from("<IIIIIIII", data, off)
    pos = off + 32
    sects = []
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", data, pos)
        if cmd == 0x19:
            segname = data[pos + 8:pos + 24].split(b"\x00", 1)[0].decode("latin1")
            nsects = struct.unpack_from("<I", data, pos + 64)[0]
            spos = pos + 72
            for _ in range(nsects):
                sname = data[spos:spos + 16].split(b"\x00", 1)[0].decode("latin1")
                addr, size, foff, _, _, _, _, _ = struct.unpack_from("<QQIIIIII", data, spos + 32)
                sects.append((segname, sname, addr, size, off + foff))
                spos += 80
        pos += cmdsize
    return sects


def va_to_foff(sects, va):
    for _, _, addr, size, foff in sects:
        if addr <= va < addr + size:
            return foff + (va - addr)
    return None


def read_cstr(data, foff, max_len=120):
    if foff is None or foff < 0 or foff >= len(data):
        return None
    end = data.find(b"\x00", foff, min(len(data), foff + max_len))
    if end <= foff:
        return None
    raw = data[foff:end]
    if all(32 <= b < 127 for b in raw):
        return raw.decode("ascii")
    return None


def decode_adrp_add_in_range(data, sects, ins_arr, text_va, start_idx, end_idx):
    """Return list of (idx, rd, target_va, cstr_or_none) and PACIZA/reg targets."""
    adrp = {}
    results = []
    pac_targets = []
    n_ins = len(ins_arr)
    for idx in range(max(0, start_idx), min(n_ins, end_idx)):
        ins = ins_arr[idx]
        va = text_va + idx * 4
        if (ins & 0x9f000000) == 0x90000000:  # ADRP
            rd = ins & 0x1f
            imm = (((ins >> 5) & 0x7ffff) << 2) | ((ins >> 29) & 0x3)
            if imm & (1 << 20):
                imm -= (1 << 21)
            adrp[rd] = ((va & ~0xfff) + (imm << 12)) & 0xffffffffffffffff
        elif (ins & 0xff800000) == 0x91000000:  # ADD imm12
            rd = ins & 0x1f
            rn = (ins >> 5) & 0x1f
            if rn in adrp:
                imm12 = (ins >> 10) & 0xfff
                shift = 12 if ((ins >> 22) & 1) else 0
                tgt = adrp[rn] + (imm12 << shift)
                adrp[rd] = tgt
                s = read_cstr(data, va_to_foff(sects, tgt))
                results.append((idx, rd, tgt, s))
        elif (ins & 0xfffffc00) == 0xdac12000 or (ins & 0xfffffc00) == 0xdac12400:  # PACIZA / PACIZB / XPACI
            rd = ins & 0x1f
            if rd in adrp:
                pac_targets.append((idx, rd, adrp[rd]))
        elif (ins & 0xffe0ffe0) == 0xaa0003e0:  # MOV Xd, Xm
            rd = ins & 0x1f
            rm = (ins >> 16) & 0x1f
            if rm in adrp:
                adrp[rd] = adrp[rm]
    return results, pac_targets, adrp


def find_func_start(ins_arr, idx, max_back=240):
    """Walk backwards to PACIBSP (0xd503237f) or STP x29,x30 / SUB sp,sp."""
    for i in range(idx, max(0, idx - max_back), -1):
        ins = ins_arr[i]
        if ins == 0xd503237f or ins == 0xd503233f:  # PACIBSP / PACIASP
            return i
        if i < idx - 2 and (ins & 0xfffffc1f) == 0xd65f03c0:  # RET / RETAA / RETAB
            return i + 1
        if i < idx - 2 and ins in (0xd65f0bff, 0xd65f0fff):  # RETAA / RETAB
            return i + 1
    return max(0, idx - 60)


def find_func_end(ins_arr, start_idx, max_len=260):
    n = len(ins_arr)
    for i in range(start_idx + 1, min(n, start_idx + max_len)):
        ins = ins_arr[i]
        if ins in (0xd503237f, 0xd503233f):  # next func PACIBSP
            return i
    return min(n, start_idx + max_len)


def find_callers(ins_arr, text_va, target_idx, max_hits=6):
    """Find BL instructions calling target_idx."""
    callers = []
    for i, ins in enumerate(ins_arr):
        if (ins & 0xfc000000) == 0x94000000:  # BL
            imm26 = ins & 0x3ffffff
            if imm26 & (1 << 25):
                imm26 -= (1 << 26)
            if i + imm26 == target_idx:
                callers.append(i)
                if len(callers) >= max_hits:
                    break
    return callers


def probe_bt_callbacks():
    print("=== 1. ALL 18+ DUO VENDOR OPCODES: EXACT _ACI_* NAMES & REPLY CALLBACKS ===")
    data = open(BT_BIN, "rb").read()
    sects = parse_macho_sections(data)
    text_sec = [s for s in sects if s[0] == "__TEXT" and s[1] == "__text"][0]
    _, _, text_va, text_sz, text_foff = text_sec
    n_ins = text_sz // 4
    ins_arr = struct.unpack_from(f"<{n_ins}I", data, text_foff)

    target_set = set(OPCODES)
    # Find MOVZ W0, #op (specifically rd==0, which is arg0 to SendVendorSpecificCommand!)
    hits = {op: [] for op in OPCODES}
    for idx, ins in enumerate(ins_arr):
        if (ins & 0xffe0001f) == 0x52800000:  # MOVZ W0, #imm16
            imm = (ins >> 5) & 0xffff
            if imm in target_set:
                hits[imm].append(idx)

    cb_to_ops = {}
    for op in OPCODES:
        hs = hits[op]
        if not hs:
            print(f"  0x{op:04x}: NO MOVZ W0 hit")
            continue
        idx = hs[0]
        fstart = find_func_start(ins_arr, idx)
        fend = find_func_end(ins_arr, fstart, max_len=200)
        res, pacs, _ = decode_adrp_add_in_range(data, sects, ins_arr, text_va, fstart, fend)
        aci_names = [s for _, _, _, s in res if s and "_ACI_" in s]
        bs_checks = [s for _, _, _, s in res if s and "ByteStream_NumReadBytesAvail" in s]
        # Find reply callback (PACIZA target in window [idx-16, idx+4])
        cbs = [tgt for cidx, _, tgt in pacs if idx - 20 <= cidx <= idx + 4 and text_va <= tgt < text_va + text_sz]
        cb_str = f"0x{cbs[-1]:x}" if cbs else "none"
        if cbs:
            cb_to_ops.setdefault(cbs[-1], []).append(op)
        print(f"  0x{op:04x} func=0x{text_va+fstart:x} name={aci_names[:1]} cb={cb_str}")

    print("\n=== 2. REPLY CALLBACK DISASSEMBLY (EXPECTED REPLY LENGTHS & BRK ASSERTIONS) ===")
    for cb_va, ops in cb_to_ops.items():
        cb_idx = (cb_va - text_va) // 4
        cb_end = find_func_end(ins_arr, cb_idx, max_len=240)
        res, _, _ = decode_adrp_add_in_range(data, sects, ins_arr, text_va, cb_idx, cb_end)
        strs = []
        for _, _, _, s in res:
            if s and s not in strs:
                strs.append(s)
        # Check for CMP W*, #imm (SUBS WZR, Wn, #imm12: (ins & 0x7f80001f) == 0x7100001f) and BRK (0xd4200000)
        brks = sum(1 for i in range(cb_idx, cb_end) if (ins_arr[i] & 0xffe0001f) == 0xd4200000)
        cmps = []
        for i in range(cb_idx, cb_end):
            ins = ins_arr[i]
            if (ins & 0xff80001f) == 0x7100001f:  # CMP Wn, #imm12
                imm12 = (ins >> 10) & 0xfff
                if imm12 <= 64:
                    cmps.append(imm12)
        op_hex = ",".join(f"0x{o:04x}" for o in ops)
        print(f"  CB 0x{cb_va:x} (len={(cb_end-cb_idx)*4}B, brk={brks}, cmps={cmps[:10]}) for [{op_hex}]:")
        print(f"    strs={strs[:8]}")

    print("\n=== 3. CALLERS OF 0xfd73, 0xfff8, 0xfc06 (WHY BLUETOOTHD EXITS AFTER 0xfd73) ===")
    for op in [0xfd73, 0xfff8, 0xfe44, 0xfc06]:
        if not hits[op]:
            continue
        fstart = find_func_start(ins_arr, hits[op][0])
        callers = find_callers(ins_arr, text_va, fstart, max_hits=4)
        print(f"  0x{op:04x} (func 0x{text_va+fstart:x}) callers={len(callers)}:")
        for cidx in callers:
            cfstart = find_func_start(ins_arr, cidx, max_back=300)
            cfend = find_func_end(ins_arr, cfstart, max_len=320)
            res, _, _ = decode_adrp_add_in_range(data, sects, ins_arr, text_va, max(cfstart, cidx - 40), min(cfend, cidx + 60))
            strs = []
            for _, _, _, s in res:
                if s and s not in strs:
                    strs.append(s)
            print(f"    caller @ 0x{text_va+cidx:x} (in 0x{text_va+cfstart:x}): strs={strs[:8]}")


def probe_dispsec_canvas():
    print("\n=== 4. V68AP INNER SCREEN 2007x2853 SOURCE SCAN ===")
    reg_path = ROOT + "/System/Library/Caches/idroid/registry.bin"
    if os.path.exists(reg_path):
        rb = open(reg_path, "rb").read()
        for val in [2007, 2853, 1398, 2034, 669, 951]:
            p = struct.pack("<I", val)
            cnt = rb.count(p)
            if cnt:
                idx = rb.find(p)
                ctx = rb[max(0, idx - 32):min(len(rb), idx + 32)]
                printable = "".join(chr(b) if 32 <= b < 127 else "." for b in ctx)
                print(f"  registry.bin u32({val}): {cnt} hits, first='{printable}'")
    # Check DeviceTree for 669 / 951 / dispsec / display1
    dt_path = ROOT + "/System/Library/Caches/idroid/DeviceTree"
    if os.path.exists(dt_path):
        dt = open(dt_path, "rb").read()
        for pat in [b"dispsec", b"display1", b"2007", b"2853", b"canvas", b"scale"]:
            cnt = dt.count(pat)
            if cnt:
                idx = dt.find(pat)
                ctx = dt[max(0, idx - 16):min(len(dt), idx + 48)]
                printable = "".join(chr(b) if 32 <= b < 127 else "." for b in ctx)
                print(f"  DeviceTree '{pat.decode()}': {cnt} hits, first='{printable}'")
    # Check identity file
    id_path = ROOT + "/System/Library/Caches/idroid/identity"
    if os.path.exists(id_path):
        print("  identity:", open(id_path, errors="replace").read().strip()[:300])


if __name__ == "__main__":
    probe_bt_callbacks()
    probe_dispsec_canvas()
