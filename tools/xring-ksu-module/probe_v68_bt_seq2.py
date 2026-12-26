#!/usr/bin/env python3
"""Read-only probe for the remaining Duo V68AP bluetoothd vendor opcodes (seq=48..69):
prints exact _ACI_* names, reply callback VAs, expected ByteStream reply lengths,
and BRK counts so v31 finishes Duo Bluetooth initialization cleanly with zero BRKs."""
import struct

BT_BIN = "/data/user/0/dev.idroid.panel/files/duo/root/usr/sbin/bluetoothd"

OPCODES = [
    0xff41, 0xfd46, 0xffde, 0xfdac, 0xfe9e, 0xfdc0,
    0xfe93, 0xffbd, 0xff80, 0xfe79, 0xff77, 0xff79,
    0xff7a, 0xfe72, 0xfd20, 0xfe3b, 0xfe19, 0xfdf6,
    0xfe8c, 0xfdbd, 0xff1e,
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


def decode_adrp_add(data, sects, ins_arr, text_va, start_idx, end_idx):
    adrp = {}
    results = []
    pac_targets = []
    n_ins = len(ins_arr)
    for idx in range(max(0, start_idx), min(n_ins, end_idx)):
        ins = ins_arr[idx]
        va = text_va + idx * 4
        if (ins & 0x9f000000) == 0x90000000:
            rd = ins & 0x1f
            imm = (((ins >> 5) & 0x7ffff) << 2) | ((ins >> 29) & 0x3)
            if imm & (1 << 20):
                imm -= (1 << 21)
            adrp[rd] = ((va & ~0xfff) + (imm << 12)) & 0xffffffffffffffff
        elif (ins & 0xff800000) == 0x91000000:
            rd = ins & 0x1f
            rn = (ins >> 5) & 0x1f
            if rn in adrp:
                imm12 = (ins >> 10) & 0xfff
                shift = 12 if ((ins >> 22) & 1) else 0
                tgt = adrp[rn] + (imm12 << shift)
                adrp[rd] = tgt
                results.append((idx, rd, tgt, read_cstr(data, va_to_foff(sects, tgt))))
        elif (ins & 0xfffffc00) in (0xdac12000, 0xdac12400):
            rd = ins & 0x1f
            if rd in adrp:
                pac_targets.append((idx, rd, adrp[rd]))
        elif (ins & 0xffe0ffe0) == 0xaa0003e0:
            rd = ins & 0x1f
            rm = (ins >> 16) & 0x1f
            if rm in adrp:
                adrp[rd] = adrp[rm]
    return results, pac_targets


def find_func_start(ins_arr, idx, max_back=240):
    for i in range(idx, max(0, idx - max_back), -1):
        ins = ins_arr[i]
        if ins in (0xd503237f, 0xd503233f):
            return i
        if i < idx - 2 and ((ins & 0xfffffc1f) == 0xd65f03c0 or ins in (0xd65f0bff, 0xd65f0fff)):
            return i + 1
    return max(0, idx - 60)


def find_func_end(ins_arr, start_idx, max_len=260):
    n = len(ins_arr)
    for i in range(start_idx + 1, min(n, start_idx + max_len)):
        if ins_arr[i] in (0xd503237f, 0xd503233f):
            return i
    return min(n, start_idx + max_len)


def main():
    data = open(BT_BIN, "rb").read()
    sects = parse_macho_sections(data)
    _, _, text_va, text_sz, text_foff = [s for s in sects if s[0] == "__TEXT" and s[1] == "__text"][0]
    ins_arr = struct.unpack_from(f"<{text_sz // 4}I", data, text_foff)
    target_set = set(OPCODES)
    hits = {op: [] for op in OPCODES}
    for idx, ins in enumerate(ins_arr):
        if (ins & 0xffe0001f) == 0x52800000:
            imm = (ins >> 5) & 0xffff
            if imm in target_set:
                hits[imm].append(idx)

    cb_to_ops = {}
    print("=== 1. DUO BT SEQ=48..69 VSC NAMES & CALLBACKS ===")
    for op in OPCODES:
        hs = hits[op]
        if not hs:
            print(f"  0x{op:04x}: NO MOVZ W0 hit")
            continue
        idx = hs[0]
        fstart = find_func_start(ins_arr, idx)
        fend = find_func_end(ins_arr, fstart, max_len=200)
        res, pacs = decode_adrp_add(data, sects, ins_arr, text_va, fstart, fend)
        aci = [s for _, _, _, s in res if s and "_ACI_" in s]
        cbs = [tgt for cidx, _, tgt in pacs if idx - 24 <= cidx <= idx + 6 and text_va <= tgt < text_va + text_sz]
        cb_str = f"0x{cbs[-1]:x}" if cbs else "none"
        if cbs:
            cb_to_ops.setdefault(cbs[-1], []).append(op)
        print(f"  0x{op:04x} func=0x{text_va+fstart:x} name={aci[:1]} cb={cb_str}")

    print("\n=== 2. REPLY CALLBACKS (EXACT BYTESTREAM READ SIZES) ===")
    for cb_va, ops in cb_to_ops.items():
        if cb_va == 0x1002a29e0:
            print(f"  CB 0x{cb_va:x} (known status-only 0B) for [{','.join(f'0x{o:04x}' for o in ops)}]")
            continue
        cb_idx = (cb_va - text_va) // 4
        cb_end = find_func_end(ins_arr, cb_idx, max_len=240)
        res, _ = decode_adrp_add(data, sects, ins_arr, text_va, cb_idx, cb_end)
        strs = []
        for _, _, _, s in res:
            if s and s not in strs:
                strs.append(s)
        brks = sum(1 for i in range(cb_idx, cb_end) if (ins_arr[i] & 0xffe0001f) == 0xd4200000)
        cmps = [(ins_arr[i] >> 10) & 0xfff for i in range(cb_idx, cb_end)
                if (ins_arr[i] & 0xff80001f) == 0x7100001f and ((ins_arr[i] >> 10) & 0xfff) <= 64]
        print(f"  CB 0x{cb_va:x} (brk={brks}, cmps={cmps[:10]}) for [{','.join(f'0x{o:04x}' for o in ops)}]:")
        print(f"    strs={strs[:8]}")


if __name__ == "__main__":
    main()
