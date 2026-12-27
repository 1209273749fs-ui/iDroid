# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[2]
def block(source, signature):
    start=source.index(signature); end=source.index("{",start)+1; depth=1
    while depth:
        depth+=(source[end]=="{")-(source[end]=="}"); end+=1
    return source[start:end]

JAVA = 'public class CpuRefresh {\n static class Context {}\n static class RefreshMode {\n  static int selected; int hz;\n  static RefreshMode current(Context c) { RefreshMode m=new RefreshMode();m.hz=selected;return m; }\n }\n static float screen;\n static float allowedRate(Context c, boolean saver) { return screen; }\n __METHOD__\n public static void main(String[] args) {\n  for(int chosen:new int[]{0,30,60}) for(float hardware:new float[]{0,5,30,59.94f,60,90,120,144}) {\n   RefreshMode.selected=chosen;screen=hardware;\n   int expected=chosen<=0 || hardware<10 ? 0 : Math.round(Math.min(chosen,hardware));\n   int actual=limitedRate(new Context());\n   if(actual!=expected) throw new AssertionError("selected "+chosen+" at panel "+hardware+": "+actual+" != "+expected);\n  }\n  System.out.println("CPU refresh: selected equality, lower panel, Auto and missing rate: OK");\n }\n}\n'

class CpuRefreshLimitTest(unittest.TestCase):
    @unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "requires JDK")
    def test_duo_refresh_default(self):
        source = (ROOT / "app/src/dev/idroid/panel/Gpu.java").read_text()
        method = block(source, "static RefreshMode current(")
        java = """
class RefreshDefaults {
    static class Build { static String DEVICE = "lhasa"; }
    enum Device {
        DUO, PHONE;
        static Device active = DUO;
        static Device current(Context c) { return active; }
    }
    static class Context {
        static final int MODE_PRIVATE = 0;
        String saved;
        Boolean legacy;
        Context getSharedPreferences(String key, int mode) { return this; }
        String getString(String key, String fallback) { return saved; }
        boolean getBoolean(String key, boolean fallback) { return legacy == null ? fallback : legacy; }
    }
    static class WatchSettings {
        static String string(Context c, String key, String fallback) { return c.getString(key, fallback); }
        static boolean flag(Context c, String key, boolean fallback) { return c.getBoolean(key, fallback); }
    }
    enum RefreshMode {
        AUTO, HZ60, HZ30;
        static final String PREF = "refresh_mode", LEGACY_CAP_60 = "cap-60hz";
        __METHOD__
    }
    public static void main(String[] args) {
        Context c = new Context();
        assert RefreshMode.current(c) == RefreshMode.AUTO;
        for (RefreshMode m : RefreshMode.values()) {
            c.saved = m.name();
            assert RefreshMode.current(c) == m;
        }
        c.saved = null;
        c.legacy = false;
        assert RefreshMode.current(c) == RefreshMode.AUTO;
        c.legacy = null;
        Device.active = Device.PHONE;
        assert RefreshMode.current(c) == RefreshMode.AUTO;
        Device.active = Device.DUO;
        Build.DEVICE = "other";
        assert RefreshMode.current(c) == RefreshMode.AUTO;
        c.legacy = true;
        assert RefreshMode.current(c) == RefreshMode.HZ60;
    }
}
"""
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "RefreshDefaults.java"
            path.write_text(java.replace("__METHOD__", method.replace("android.content.SharedPreferences", "Context")))
            subprocess.run(["javac", "--release", "8", str(path)], check=True, timeout=30)
            subprocess.run(["java", "-ea", "-cp", d, "RefreshDefaults"], check=True, timeout=30)

    @unittest.skipUnless(shutil.which("javac") and shutil.which("java"), "requires JDK")
    def test_real_selected_rate_helper(self):
        source=(ROOT/"app/src/dev/idroid/panel/Gpu.java").read_text()
        method=block(source,"static int limitedRate(")
        with tempfile.TemporaryDirectory() as d:
            p=Path(d); (p/"CpuRefresh.java").write_text(JAVA.replace("__METHOD__",method))
            subprocess.run(["javac","--release","8","-d",d,str(p/"CpuRefresh.java")],check=True,timeout=30)
            subprocess.run(["java","-cp",d,"CpuRefresh"],check=True,timeout=30)
if __name__=="__main__": unittest.main()
