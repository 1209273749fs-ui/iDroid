#!/usr/bin/env python3
import os, re, struct, subprocess

ROOT = "/data/user/0/dev.idroid.panel/files/duo/root"
CACHE = os.path.join(ROOT, "System/Library/Caches/idroid")

def sh(cmd):
    return subprocess.run(cmd, shell=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True).stdout.strip()

print("=== 1. ANDROID BLUETOOTH STATE & PERMS ===")
print("bluetooth_on:", sh("settings get global bluetooth_on"))
print(sh("dumpsys package dev.idroid.panel | grep -E 'BLUETOOTH|NEARBY' | head -n 12"))

print("\n=== 2. V68AP DEVICETREE PARSE (DISPLAY & BLUETOOTH) ===")
dt_path = os.path.join(CACHE, "DeviceTree")
if not os.path.exists(dt_path):
    print("DeviceTree MISSING at", dt_path)
else:
    data = open(dt_path, "rb").read()
    print(f"DeviceTree size={len(data)} bytes")
    # Search for 2007 (0x7d7), 2853 (0xb25), 1398 (0x576), 2034 (0x7f2) as u32 LE
    for name, val in [("2007", 2007), ("2853", 2853), ("1398", 1398), ("2034", 2034)]:
        pat = struct.pack("<I", val)
        offs = [m.start() for m in re.finditer(re.escape(pat), data)]
        print(f"  u32({name}) hits={len(offs)} sample_offs={[hex(x) for x in offs[:8]]}")

    # Minimal Apple DeviceTree parser (nprops u32, nchildren u32; prop: name[32], len u32 (mask 0x7fffffff), align 4)
    off = 0
    hits = []
    def parse_node(path=""):
        nonlocal off
        if off + 8 > len(data): return
        nprops, nchildren = struct.unpack_from("<II", data, off)
        off += 8
        props = {}
        for _ in range(nprops):
            if off + 36 > len(data): return
            pname = data[off:off+32].split(b"\x00", 1)[0].decode("latin1", "replace")
            plen = struct.unpack_from("<I", data, off+32)[0] & 0x7fffffff
            off += 36
            pval = data[off:off+plen]
            off += (plen + 3) & ~3
            props[pname] = pval
        nname = props.get("name", b"?").split(b"\x00", 1)[0].decode("latin1", "replace")
        full = f"{path}/{nname}"
        low = full.lower()
        if any(k in low for k in ["disp0", "dispsec", "display", "chosen", "product", "bluetooth", "bt", "oly", "wlan", "multi-touch"]):
            interesting = {}
            for k, v in props.items():
                kl = k.lower()
                if any(w in kl for w in ["width", "height", "size", "scale", "pitch", "timing", "panel", "canvas", "dim", "notch", "island", "subtype", "radius", "bt", "blue", "chip", "compat", "model", "uart", "oly", "mac", "fw", "vendor", "prod", "uuid", "frame", "display", "primary"]):
                    if len(v) == 4:
                        u = struct.unpack("<I", v)[0]
                        interesting[k] = f"u32={u} (0x{u:x})"
                    elif len(v) == 8:
                        u1, u2 = struct.unpack("<II", v)
                        interesting[k] = f"u32x2=({u1},{u2})"
                    elif len(v) <= 64 and all(32 <= b < 127 or b == 0 for b in v):
                        interesting[k] = repr(v.rstrip(b"\x00").decode("latin1"))
                    else:
                        interesting[k] = f"bytes({len(v)})={v[:16].hex()}"
            if interesting:
                hits.append((full, interesting))
        for _ in range(nchildren):
            parse_node(full)

    try:
        parse_node()
    except Exception as e:
        print("DT parse err:", e)
    for full, props in hits[:45]:
        print(f"  NODE {full}:")
        for k, v in sorted(props.items()):
            print(f"    {k}: {v}")

print("\n=== 3. V68AP BLUETOOTHD STRINGS ===")
bt_bin = os.path.join(ROOT, "usr/sbin/bluetoothd")
if os.path.exists(bt_bin):
    b = open(bt_bin, "rb").read()
    print(f"bluetoothd size={len(b)} bytes")
    for pat in [b"BT_HCI_TRANSPORT", b"VIRT:", b"/dev/", b"AppleOLYHAL", b"AppleBluetooth", b"AppleConvergedIPC", b"HWIdentifiers", b"Koa", b"4387", b"4388", b"4397", b"N1", b"CoreBluetooth", b"BluetoothModule"]:
        found = [m.start() for m in re.finditer(re.escape(pat), b)]
        if found:
            s = found[0]
            ctx = b[max(0, s-16):min(len(b), s+48)]
            clean = "".join(chr(c) if 32 <= c < 127 else "." for c in ctx)
            print(f"  HIT {pat.decode()}: count={len(found)} sample='{clean}'")
        else:
            print(f"  MISS {pat.decode()}")
else:
    print("bluetoothd MISSING at", bt_bin)

print("\n=== 4. IOS BT PREFS & CRASH LOGS ===")
for p in [
    os.path.join(ROOT, "private/var/mobile/Library/Preferences/com.apple.MobileBluetooth.devices.plist"),
    os.path.join(ROOT, "private/var/mobile/Library/Preferences/com.apple.bluetooth.plist"),
    os.path.join(ROOT, "private/var/root/Library/Preferences/com.apple.bluetooth.plist"),
    os.path.join(ROOT, "private/var/idroid/home-ready"),
]:
    if os.path.exists(p):
        st = os.stat(p)
        print(f"  EXISTS {p.replace(ROOT, '')} size={st.st_size}")
    else:
        print(f"  ABSENT {p.replace(ROOT, '')}")
crash_dir = os.path.join(ROOT, "private/var/mobile/Library/Logs/CrashReporter")
if os.path.isdir(crash_dir):
    files = sorted(os.listdir(crash_dir))[-10:]
    print("  recent crashes:", files)
