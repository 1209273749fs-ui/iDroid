# SPDX-License-Identifier: GPL-3.0-or-later
import contextlib
import importlib.util
import io
from pathlib import Path
import plistlib
import struct
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parents[2] / "tools/xring-ksu-module/probe_duo_store.py"
spec = importlib.util.spec_from_file_location("store_probe", SCRIPT)
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class StoreProbe(unittest.TestCase):
    def test_sources(self):
        data = (b"ikernel: account error in AppStore: NSCocoaErrorDomain 4099\n"
                b"ikernel: account error in appstored: NSCocoaErrorDomain 4099\n"
                b"ikernel: account error in private: NSCocoaErrorDomain 4099\n"
                b"ikernel: account error in akd: NSCocoaErrorDomain 4099 private\n"
                b"ikernel: pid 12 (/private/appstored, host 20) ended without notice: host signal 11\n"
                b"ikernel: account error in AppStore: NSCocoaErrorDomain 4099")
        self.assertEqual(probe.report(data),
                         "AppStore 内部连接4099×1，appstored 内部连接4099×1，appstored 宿主异常×1")

    def test_owners(self):
        with tempfile.TemporaryDirectory() as directory:
            probe.HOME = Path(directory)
            root = probe.HOME / "root"
            app = root / "private/var/containers/Bundle/Application/test/AppStore.app/AppStore"
            app.parent.mkdir(parents=True)
            app.write_bytes(b"\0com.apple.shared\0com.apple.private\0com.apple.other\0")
            cache = root / "test.plist"
            cache.write_bytes(plistlib.dumps({"LaunchDaemons": {
                "app": {"Label": "com.apple.appstored", "MachServices": {"com.apple.shared": True}}
            }}, fmt=plistlib.FMT_BINARY))
            live = probe.read_services(cache)
            orig = {"com.apple.appstored": {"com.apple.shared"},
                    "com.apple.amsengagementd": {"com.apple.private"},
                    "com.apple.private": {"com.apple.other"},
                    "com.apple.itunescloudd": {"com.apple.aps.itunescloudd", "com.apple.shared"}}
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                probe.check_interfaces(root, live, orig, {})
            self.assertIn("AppStore 静态引用的缺失接口所属服务 amsengagementd\n", out.getvalue())
            self.assertIn("itunescloudd 当前接口 0 备份应有 1 未注册候选 0", out.getvalue())
            self.assertNotIn("private", out.getvalue())


    def test_frameworks(self):
        with tempfile.TemporaryDirectory() as directory:
            probe.HOME = Path(directory)
            root = probe.HOME / "root"
            cache = root / "private/preboot/Cryptexes/OS/System/Library/Caches/com.apple.dyld"
            cache.mkdir(parents=True)
            main = bytearray(1024)
            main[:7] = b"dyld_v1"
            struct.pack_into("<II", main, 0x1c0, 512, 1)
            struct.pack_into("<Q16xI", main, 512, 0x10000, 600)
            path = b"/Frameworks/StoreKit.framework/StoreKit"
            main[600:600+len(path)] = path
            (cache / probe.CACHE).write_bytes(main)
            sub = bytearray(2048)
            sub[:7] = b"dyld_v1"
            struct.pack_into("<II", sub, 16, 64, 1)
            struct.pack_into("<QQQ", sub, 64, 0x10000, 1536, 512)
            struct.pack_into("<I12xII", sub, 512, 0xfeedfacf, 1, 152)
            struct.pack_into("<II16s40xI", sub, 544, 0x19, 152, b"__TEXT", 1)
            data = b"com.apple.shared\0com.apple.hidden\0com.apple.secret\0user@example.org\0"
            struct.pack_into("<16s16xQQ", sub, 616, b"__cstring", 0x10200, len(data))
            sub[1024:1024+len(data)] = data
            part = cache / (probe.CACHE + ".01")
            part.write_bytes(sub)

            def save(path, doc):
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(plistlib.dumps(doc))

            cfg = root / "System/Library/xpc/launchd.plist"
            jobs = {label: {"Label": "com.apple." + label, "MachServices": {"com.apple." + svc: True}}
                    for label, svc in (("appstored", "shared"), ("gamed", "hidden"),
                                       ("private", "secret"), ("analyticsd", "shared"))}
            save(cfg.with_suffix(".plist.orig"), {"LaunchDaemons": jobs})
            save(cfg, {"LaunchDaemons": {k: jobs[k] for k in ("appstored", "gamed")}})
            save(root / "private/var/db/com.apple.xpc.launchd/disabled.plist", {"com.apple.gamed": True})

            def check():
                out = io.StringIO()
                with contextlib.redirect_stdout(out):
                    probe.frameworks()
                return out.getvalue()

            result = check()
            self.assertIn("StoreKit 候选 gamed 其他系统任务", result)
            self.assertIn("配置中存在 1 缺失或禁用 2", result)
            for item in ("hidden", "secret", "private", "example.org", "analyticsd"):
                self.assertNotIn(item, result)
            part.write_bytes(sub[:1025])
            self.assertIn("对照不足", check())
            self.assertNotIn("候选", check())


if __name__ == "__main__":
    unittest.main()
