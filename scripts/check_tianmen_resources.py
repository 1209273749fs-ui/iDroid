# SPDX-License-Identifier: GPL-3.0-or-later
"""Link two temporary resource packages. Never sign, install, or use guest data."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

APP = Path(__file__).resolve().parents[1] / "app"
OLD = "dev.idroid.panel"
TRIAL = "test.tianmen.offline"
ANDROID = "{http://schemas.android.com/apk/res/android}"
PROVIDERS = {"watchsettings", "logs", "airdrop", "privilege", "shizuku", "files"}


def check(ok, message):
    if not ok:
        raise ValueError(message)


def prepare(out, pkg):
    shutil.copytree(APP / "res", out / "res")
    tree = ET.parse(APP / "AndroidManifest.xml")
    root = tree.getroot()
    check(root.get("package") == OLD and ANDROID+"sharedUserId" not in root.attrib, "identity")
    if pkg == OLD:
        shutil.copyfile(APP / "AndroidManifest.xml", out / "AndroidManifest.xml")
        return
    check(pkg == TRIAL, "unexpected trial identity")
    root.set("package", pkg)
    for node in root.iter():
        for key in ("authorities", "taskAffinity"):
            attr = ANDROID + key
            if node.get(attr):
                check(node.get(attr).startswith(OLD+"."), key)
                node.set(attr, pkg + node.get(attr)[len(OLD):])
        if node.tag in ("application", "activity", "activity-alias", "service", "receiver", "provider"):
            for key in ("name", "targetActivity"):
                attr = ANDROID + key
                if node.get(attr, "").startswith("."):
                    node.set(attr, OLD + node.get(attr))
    tree.write(out / "AndroidManifest.xml", encoding="utf-8")
    path = out / "res/xml/shortcuts.xml"
    tree = ET.parse(path)
    for node in tree.iter("intent"):
        check(node.get(ANDROID+"targetPackage") == OLD, "shortcut package")
        node.set(ANDROID+"targetPackage", pkg)
    tree.write(path, encoding="utf-8")


def values(dump, key):
    return re.findall(r" A: (?:(?:http://schemas[.]android[.]com/apk/res/)?android:)?" + key + r'(?:\(0x[0-9a-fA-F]+\))?="([^"]*)"', dump)


def link(out, pkg, aapt, jar):
    prepare(out, pkg)
    def run(*args):
        return subprocess.check_output([aapt, *args], cwd=out, encoding="utf-8")
    run("compile", "--dir", "res", "-o", "res.zip")
    run("link", "--debug-mode", "-o", "base.apk", "-I", jar, "--manifest",
        "AndroidManifest.xml", "--java", "gen", "--custom-package", OLD, "res.zip")
    manifest = run("dump", "xmltree", "base.apk", "--file", "AndroidManifest.xml")
    shortcut = run("dump", "xmltree", "base.apk", "--file", "res/xml/shortcuts.xml")
    check(values(manifest, "package") == [pkg], "compiled package")
    check(sorted(values(manifest, "authorities")) == sorted(pkg+"."+s for s in PROVIDERS), "providers")
    check(sorted(filter(bool, values(manifest, "taskAffinity"))) ==
          [pkg+".settings", pkg+".watch"], "tasks")
    check(values(shortcut, "targetPackage") == [pkg], "shortcut target")
    check(values(shortcut, "targetClass") == [OLD+".SettingsActivity"], "settings class")
    check((out / "gen/dev/idroid/panel/R.java").is_file(), "R class")
    names = [pkg+n if n.startswith(".") else n for n in values(manifest, "name")]
    check(OLD+".MainActivity" in names and OLD+".SettingsActivity" in names, "entry points")
    return sorted(names)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("aapt2", type=Path)
    parser.add_argument("android_jar", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        old, new = [link(Path(tmp)/pkg, pkg, args.aapt2.resolve(), args.android_jar.resolve())
                    for pkg in (OLD, TRIAL)]
        check(old == new, "unexpected class or permission changes")
    print("Linked resource identities passed. DEX, JNI and coexistence not tested.")
