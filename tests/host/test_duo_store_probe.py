# SPDX-License-Identifier: GPL-3.0-or-later
import contextlib
import importlib.util
import io
from pathlib import Path
import plistlib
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


if __name__ == "__main__":
    unittest.main()
