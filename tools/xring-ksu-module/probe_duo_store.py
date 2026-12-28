#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read only Duo service configuration and two bounded log tails. No raw output."""
import os
import plistlib
import re
import stat
import struct
import sys
import time
from collections import Counter
from pathlib import Path

HOME = Path("/data/user/0/dev.idroid.panel/files/duo")
JOBS = ("amsaccountsd", "appstored", "itunesstored", "jetpackassetd",
        "itunescloudd", "amsengagementd", "akd", "adid", "appleaccountd", "ctkd", "apsd")
NAMES = JOBS + ("AppStore", "accountsd", "mobileactivationd", "installd", "securityd")
AUTH = re.compile(rb"ikernel: account error in (\w+): AKAuthenticationServerError(?:Domain)? -22410")
EXIT = re.compile(rb"ikernel: jetsam: pid \d+ \([^\n,]+/(\w+), host \d+\) (shed |idle-exit )")
CRASH = re.compile(rb"ikernel: guest .{1,80}? \([^\n]+/(\w+) pid \d+\): signal \d+ ")
NAME = {s.encode(): s for s in NAMES + ("atc", "devicecheckd")}


def read_file(path, limit, tail=False):
    # Refuse links outside the guest directory and do not wait on FIFOs.
    if not path.resolve().is_relative_to(HOME.resolve()):
        raise OSError()
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), 'rb') as f:
        st = os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode) or (not tail and st.st_size > limit):
            raise OSError()
        start = max(st.st_size - limit, 0)
        f.seek(start)
        data = f.read(limit)
        return (data.partition(b'\n')[2] if start else data), st.st_mtime, bool(start)


def plist(path):
    try:
        doc = plistlib.loads(read_file(path, 48 << 20)[0])
        if isinstance(doc, dict):
            return doc
    except (OSError, ValueError, RuntimeError, plistlib.InvalidFileException):
        pass
    return None


# Frozen suffixes from launchdDisabledLabels at 67eb9aff. Only these
# and JOBS may reach the terminal, even if a local package adds jobs.
KNOWN = set("""
AccessibilityUIServer CommCenter CommCenterMobileHelper DumpBasebandCrash DumpPanic
FamilyControlsAgent ManagedSettingsAgent Maps.geocorrectiond Maps.mapspushd
MobileInternetSharing OTACrashCopier OTATaskingAgent ScreenTimeSettingsAgent SensorKitALSHelper
StatusKitAgent ThreadCommissionerService UsageTrackingAgent accessibility.axassetsd
accessibility.heard accessoryupdaterd activityawardsd activitysharingd amsengagementd
analyticsagent analyticsd ap.adprivacyd ap.promotedcontentd appleh13camerad appleh16camerad
appmanagedfeaturesd askpermissiond assetsd.nebulad atc audioanalyticsd backupd
batteryintelligenced batterytrapd biomesyncd bluetoothuserd brook.brookcompaniond
bulletindistributord callintelligenced callverificationd cameraispd caraccessoryd carkitd
centaurid cloudpaird cloudtelemetryd cmfsyncagent communicationtrustd companionappd
companioninferenceserviced contacts.donation-agent contacts.postersyncd contextstored coreduetd
corerepaird coreservices.useractivityd corespotlightservice devicecheckd diagnosticspushd
dietapplecamerad dietappleh13camerad dietappleh16camerad dockaccessoryd driverkitd
dt.remotepairingdeviced ecosystemanalyticsd facemetricsd fairplayd.A2 fairplayd.H2 fairplayd.T2
familycircled fileindexerd findmy.findmybeaconingd fitcore.session fitnessintelligenced
frauddefensed gamed geoanalyticsd hangtelemetryd icloud.fmflocatord icloudmailagent ind
inputanalyticsd intelligencecontextd intelligenceflowd intelligenceplatformd intelligencetasksd
iomfb_bics_daemon iomfb_fdr_loader ioupsd itunescloudd libsqlite3.dbtelemetryd logd_reporter
lskdd magicswitchd.companion milod mobile.softwareupdated modelmanagerd mtmergeprops
nand.aspcarry nanophone nanoprefsyncd.2 nanotimekitcompaniond ndoagent nearbyd
networkserviceproxy nfcd osanalytics.osanalyticshelper osanalytics.osanalyticshelper.agent
ospredictiond pairedsyncd parsecd peakpowermanagerd pfd pipelined powerexperienced
privacyaccountingd proactiveeventtrackerd realitycamerad remoteappintentsd remoted replicatord
restorecameraispd retimerd routined rtcreportingd safetyalertsd sensorkitd
servicesintelligenced seserviced signpost.signpost_reporter siriappintentsd siriknowledged
sociallayerd sosd sportsd spotlightknowledged spotlightknowledged.updater suggestd symptomsd
symptomsd-darwin symptomsd-diag symptomsd.distributed symptomsd.helper
systemstats.microstackshot_periodic telephonyutilities.callservicesd terminusd transparencyd
triald uarpassetmanagerd uarpd uarphidd uarppersonalizationd usbctelemetryd usbsmartcardreaderd
videosubscriptionsd visioncompaniond visualintelligenced voicemail.vmd watchdogd watchlistd
watchpresenced wcd wifiFirmwareLoader wifianalyticsd wifip2pd wirelessinsightsd
""".split()) | set(JOBS)

# Only report known firmware labels. Never print service strings, paths or log text.
CLIENTS = {
    "appstored": "System/Library/PrivateFrameworks/AppStoreDaemon.framework/Support/appstored",
    "amsaccountsd": "System/Library/PrivateFrameworks/AppleMediaServices.framework/amsaccountsd",
    "itunesstored": "System/Library/PrivateFrameworks/iTunesStore.framework/Support/itunesstored",
    "jetpackassetd": "System/Library/PrivateFrameworks/JetCore.framework/Support/jetpackassetd",
}
XPC = re.compile(rb"ikernel: account error in (\w+): NSCocoaErrorDomain (4097|4099)")
ENDED = re.compile(rb"ikernel: pid \d+ \([^,]+/(\w+), host \d+\) ended (without notice: host signal |by pid \d+ \([^)]+\): signal )\d+$")
SERVICE = re.compile(rb"\x00(com\.apple\.[a-zA-Z0-9._-]{2,150})\x00")


def read_services(path):
    doc = plist(path)
    jobs = doc.get("LaunchDaemons") if doc else None
    if not isinstance(jobs, dict):
        return {}
    result = {}
    for job in jobs.values():
        if not isinstance(job, dict) or not isinstance(job.get("Label"), str):
            continue
        table = job.get("MachServices")
        result[job["Label"]] = set(table) if isinstance(table, dict) else set()
    return result


def check_interfaces(root, live, orig, disabled):
    if not live or not orig or disabled is None:
        print("接口对照资料不全")
        return
    active = set()
    for label, services in live.items():
        if not disabled.get(label):
            active.update(services)
    for name in JOBS[:6]:
        key = "com.apple." + name
        # v74 deliberately leaves this push wake-up out.
        expected = orig.get(key, set()) - {"com.apple.aps.itunescloudd"}
        print(name, "当前接口", len(live.get(key, set())), "备份应有", len(expected),
              "未注册候选", len(expected - active))
    missing = {}
    for short in KNOWN:
        for svc in orig.get("com.apple." + short, set()) - active:
            if isinstance(svc, str) and svc.startswith("com.apple."):
                missing.setdefault(svc.encode(), set()).add(short)
    paths = {name: root / rel for name, rel in CLIENTS.items()}
    base = root / "private/var/containers/Bundle/Application"
    paths["AppStore"] = root / "Applications/AppStore.app/AppStore"
    if base.resolve().is_relative_to(root.resolve()):
        for child in base.glob("*/AppStore.app/AppStore"):
            if child.resolve().is_relative_to(base.resolve()):
                paths["AppStore"] = child
                break
    for name, path in paths.items():
        try:
            data = read_file(path, 64 << 20)[0]
        except (OSError, RuntimeError):
            print(name, "程序不可读或超限")
            continue
        hits = set()
        # Adjacent nul-terminated names share their boundary byte.
        pos = 0
        while (match := SERVICE.search(data, pos)):
            hits.update(missing.get(match[1], ()))
            pos = match.end() - 1
        del data
        print(name, "静态引用的缺失接口所属服务", " ".join(sorted(hits)) or "未匹配")
    print("静态引用不能证明实际调用，动态生成或框架内的接口可能漏报。")


def configs():
    root = HOME / "root"
    cache = root / "System/Library/xpc/launchd.plist"
    disabled = plist(root / "private/var/db/com.apple.xpc.launchd/disabled.plist")
    if disabled is None:
        print("禁用清单不可读或不存在，无法判断额外禁用项")
    else:
        print("明确禁用", " ".join(j for j in JOBS if disabled.get("com.apple." + j)) or "未见")
    live = read_services(cache)
    orig = read_services(cache.with_suffix(".plist.orig"))
    for title, index in (("当前", live), ("备份", orig)):
        if not index:
            print(title, "任务表不可用")
            continue
        missing = [j for j in JOBS if "com.apple." + j not in index]
        print(title, "未找到的任务标签", " ".join(missing) or "无")
        services = index.get("com.apple.amsaccountsd", set())
        print(title, "商店账号接口", "有" if "com.apple.xpc.amsaccountsd" in services else "未见")
    check_interfaces(root, live, orig, disabled)


def report(data):
    events = Counter()
    for line in data.split(b'\n')[:-1]:
        if len(line) > 2048:
            continue
        m = XPC.fullmatch(line)
        if m and m[1] in NAME:
            events[(NAME[m[1]], "内部连接" + m[2].decode())] += 1
            continue
        m = ENDED.fullmatch(line)
        if m and m[1] in NAME:
            events[(NAME[m[1]], "宿主异常" if m[2].startswith(b"without") else "被终止")] += 1
            continue
        for pattern, label in ((AUTH, "认证-22410"), (EXIT, "回收"), (CRASH, "异常信号")):
            m = pattern.fullmatch(line) if pattern is AUTH else pattern.match(line)
            if m and m[1] in NAME:
                if pattern is EXIT and m[2] == b"idle-exit ":
                    label = "空闲退出"
                events[(NAME[m[1]], label)] += 1
                break
    return "，".join(f"{name} {kind}×{n}" for (name, kind), n in events.items()) or "未见匹配记录"


# Read only the image directory, load commands and C strings. Do not map
# multi-GB cache files into Termux or print arbitrary firmware identifiers.
FRAMEWORKS = set("""
AppStoreKit AppStoreKitInternal AppStoreDaemon AppStoreFoundation StoreKit StoreKitCore
AppleMediaServices AppleMediaServicesUI AppleMediaServicesKit AppleMediaServicesInternal
iTunesStore iTunesCloud iTunesStoreUI StoreServices StoreKitUI JetCore JetEngine
JetUI JetPack AuthKit Accounts AppleAccount AppleIDAuthSupport CoreADI
DeviceCheck CryptoTokenKit MobileActivation ApplePushService
""".split())
CACHE = "dyld_shared_cache_arm64e_x1"


def region(path, offset, size):
    if not path.resolve().is_relative_to(HOME.resolve()) or not 0 <= size <= 8 << 20:
        raise ValueError()
    with os.fdopen(os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), "rb") as f:
        st = os.fstat(f.fileno())
        if not stat.S_ISREG(st.st_mode) or offset < 0 or offset + size > st.st_size:
            raise ValueError()
        f.seek(offset)
        data = f.read(size)
        if len(data) != size:
            raise ValueError()
        return data


def cache_index(directory):
    main = directory / CACHE
    header = region(main, 0, 512)
    if not header.startswith(b"dyld_v1"):
        raise ValueError()
    off, count = struct.unpack_from("<II", header, 0x1c0)
    if not count:
        off, count = struct.unpack_from("<II", header, 24)
    if not 0 < count <= 65536:
        raise ValueError()
    table = region(main, off, count * 32)
    images = {}
    # Path offsets are file-relative in the primary cache, even for subimages.
    file_size = main.stat().st_size
    page = b""
    start = -1
    for addr, pathoff in struct.iter_unpack("<Q16xI4x", table):
        base = pathoff & ~65535
        if base != start:
            start = base
            page = region(main, base, min(65536 + 1024, file_size - base))
        name = page[pathoff-base:pathoff-base+1024].partition(b"\0")[0].split(b"/")[-1]
        if name.isascii() and name.decode() in FRAMEWORKS:
            images[name.decode()] = addr

    mappings = []
    for path in sorted(directory.glob(CACHE + "*")):
        if not re.fullmatch(r"(?:\.[a-zA-Z0-9_-]+)*", path.name[len(CACHE):]) or path.suffix in (".atlas", ".map", ".symbols"):
            continue
        head = region(path, 0, 32)
        if not head.startswith(b"dyld_v1"):
            continue
        off, count = struct.unpack_from("<II", head, 16)
        if count > 128:
            raise ValueError()
        for addr, length, pos in struct.iter_unpack("<QQQ8x", region(path, off, count * 32)):
            mappings.append((addr, length, path, pos))

    def read_vm(at, size):
        for addr, length, path, pos in mappings:
            if addr <= at and at + size <= addr + length:
                return region(path, pos + at - addr, size)
        raise ValueError()

    return images, read_vm


def literals(read, addr):
    magic, count, size = struct.unpack_from("<I12xII", read(addr, 32))
    if magic != 0xfeedfacf or size > 1 << 20:
        raise ValueError()
    commands = read(addr + 32, size)
    pos = 0
    for _ in range(count):
        cmd, length = struct.unpack_from("<II", commands, pos)
        if length < 8 or pos + length > size:
            raise ValueError()
        if cmd == 0x19 and commands[pos+8:pos+24].rstrip(b"\0") == b"__TEXT":
            sections, = struct.unpack_from("<I", commands, pos + 64)
            if 72 + sections * 80 > length:
                raise ValueError()
            for i in range(sections):
                sec = pos + 72 + 80 * i
                if commands[sec:sec+16].rstrip(b"\0") == b"__cstring":
                    at, n = struct.unpack_from("<QQ", commands, sec + 32)
                    return {m[1] for m in re.finditer(
                        rb"(?:^|\x00)(com\.apple\.[a-zA-Z0-9._-]{2,150})(?=\x00)", read(at, n))}
        pos += length
    return None


def frameworks():
    root = HOME / "root"
    cfg = root / "System/Library/xpc/launchd.plist"
    live = read_services(cfg)
    orig = read_services(cfg.with_suffix(".plist.orig"))
    disabled = plist(root / "private/var/db/com.apple.xpc.launchd/disabled.plist")
    if not live or not orig or disabled is None:
        print("服务表不完整，无法对照")
        return
    active = {k.encode() for label, keys in live.items() if not disabled.get(label) for k in keys}
    owners = {}
    for label, keys in orig.items():
        short = label.removeprefix("com.apple.")
        for key in keys:
            if key.encode() not in active:
                owners.setdefault(key.encode(), set()).add(short if short in KNOWN else "其他系统任务")
    directory = root / "private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"
    images, read = cache_index(directory)
    checked, skipped, present, absent = [], [], set(), set()
    for name, addr in sorted(images.items()):
        try:
            refs = literals(read, addr)
        except (ValueError, OSError, struct.error):
            refs = None
        if refs is None:
            skipped.append(name)
            continue
        checked.append(name)
        present.update(refs & active)
        hits = refs & owners.keys()
        absent.update(hits)
        if hits:
            print(name, "候选", " ".join(sorted(set.union(*(owners[k] for k in hits)))))
    print("已读", len(checked), "个框架", " ".join(checked))
    if skipped:
        print("未读到字符串表", " ".join(skipped))
    print("引用的接口去重后，配置中存在", len(present), "缺失或禁用", len(absent))
    print("静态引用无法证明实际调用，也可能漏掉动态拼接的名字。" if checked and present
          else "对照不足，不能判定是否缺少服务。")


# v88. Use only fixed names for output, including when a package supplied
# a job. Never dump the launchd table, preferences, or a raw log line.
MEDIA = JOBS + ("atc", "devicecheckd", "appleidsetupd", "cdpd", "followupd",
                "identityservicesd", "accountsd", "mobileactivationd", "installd", "securityd")
MEDIA_IDS = dict(zip((2, 3, 4, 7, 6, 8, 51, 33), JOBS[:6] + ("atc", "devicecheckd")))


def program_present(root, job):
    args = job.get("ProgramArguments")
    path = job.get("Program") or (args[0] if isinstance(args, list) and args else None)
    if not isinstance(path, str) or not path.startswith("/") or ".." in Path(path).parts:
        return False
    candidates = [root / path.lstrip("/")]
    for kind in ("App", "OS"):
        prefix = "/System/Cryptexes/" + kind + "/"
        base = root / "private/preboot/Cryptexes" / kind
        candidates.append(base / path.removeprefix(prefix).lstrip("/"))
    return any(p.resolve().is_relative_to(root.resolve()) and p.is_file() and p.stat().st_size
               for p in candidates)


def bootstrap_status(root):
    for kind in ("idroid", "vphoned"):
        record = root / "private/var/db" / kind / "bootstrap.plist"
        if record.exists():
            doc = plist(record)
            if not doc:
                return "安装记录无法读取"
            if doc.get("installed") is not False and isinstance(doc.get("jbroot"), str) and doc["jbroot"]:
                for layout in ("rootless", "roothide"):
                    if doc.get("layout") == layout:
                        return layout + " 有安装记录"
            return "未见完整安装记录"
    if any((root / "private/var/jb" / f).exists() for f in (".installed_dopamine", ".idroid-packages")):
        return "仅见旧版安装标记"
    return "未见安装记录"


def check_runtime():
    root = HOME / "root"
    print("插件环境", bootstrap_status(root))
    cache = root / "System/Library/xpc/launchd.plist"
    live = (plist(cache) or {}).get("LaunchDaemons")
    orig = read_services(cache.with_suffix(".plist.orig"))
    disabled = plist(root / "private/var/db/com.apple.xpc.launchd/disabled.plist")
    if not isinstance(live, dict) or not live or not orig or disabled is None:
        print("配置对照资料不全，不能判定")
        return
    jobs = {}
    for job in live.values():
        if isinstance(job, dict) and isinstance(job.get("Label"), str):
            jobs.setdefault(job["Label"], []).append(job)
    try:
        aliases = read_file(root / "System/Library/Caches/idroid/store-aliases", 8192)[0]
        rows = set(aliases.splitlines())
        print("v88 别名表", len(rows), "行")
    except (ValueError, OSError, RuntimeError):
        rows = set()
        print("v88 别名表不可读、缺失或超限")
    ok = 0
    for short in MEDIA:
        label = "com.apple." + short
        entries = jobs.get(label, [])
        if label not in orig:
            print(short, "原厂表无此标签，不判断")
            continue
        if len(entries) != 1:
            print(short, "任务缺失或重名", len(entries))
            continue
        job = entries[0]
        flags = []
        if disabled.get(label, job.get("Disabled", False)):
            flags.append("禁用标志")
        if not program_present(root, job):
            flags.append("未定位程序")
        keys = job.get("MachServices")
        expected = orig[label] - {"com.apple.aps.itunescloudd"}
        missing = expected - set(keys if isinstance(keys, dict) else ())
        if missing:
            flags.append("缺接口×" + str(len(missing)))
        for number, owner in MEDIA_IDS.items():
            if short == owner:
                unseen = sum(f"{number:02d} {k}".encode() not in rows for k in expected)
                if unseen:
                    flags.append("未映射×" + str(unseen))
        if flags or short in ("atc", "devicecheckd", "amsaccountsd"):
            print(short, "，".join(flags) or "配置与程序均找到")
        ok += not flags
    print("配置检查无异常", ok, "/", len(MEDIA))
    try:
        data, stamp, clipped = read_file(HOME / "ikernel.log", 8 << 20, True)
        print("本次日志最后写入", time.strftime("%m-%d %H:%M", time.localtime(stamp)),
              "末尾8MB" if clipped else "", report(data))
    except (OSError, RuntimeError):
        print("本次日志不可读")
    print("只核对文件和配置，不能证明服务已启动、插件生效或登录成功。")


def main():
    if sys.argv[1:] == ["--runtime"]:
        print("Duo v88 本机配置检查 · 只读，不联网")
        try:
            check_runtime()
        except (ValueError, OSError, RuntimeError, TypeError, OverflowError):
            print("本机配置读取未完成，不能判定。")
        return
    if sys.argv[1:] == ["--frameworks"]:
        print("Duo 商店共享框架检查 · 只读固件配置和框架，不读登录日志")
        try:
            frameworks()
        except (OSError, ValueError, RuntimeError, struct.error):
            print("共享缓存或配置无法读取，不能判定是否缺少服务。")
        return
    print("Duo 商店检查 v74 · 只读 · 日志时间为最后写入时间")
    try:
        configs()
    except Exception:
        print("服务配置无法解析")
    for title, name in (("本次", "ikernel.log"), ("上次", "ikernel.previous.log")):
        try:
            data, stamp, clipped = read_file(HOME / name, 8 << 20, True)
            print(title, time.strftime("%m-%d %H:%M", time.localtime(stamp)),
                  "末尾8MB" if clipped else "", report(data))
        except Exception:
            print(title, "无可读日志")
    print("任务标签和日志仅供排查，不代表服务正在运行或已登录。")


if __name__ == "__main__":
    main()
