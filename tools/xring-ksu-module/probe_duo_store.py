#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Read only Duo service configuration and two bounded log tails. No raw output."""
import os
import plistlib
import re
import stat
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
NAME = {s.encode(): s for s in NAMES}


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


def main():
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
