# SPDX-License-Identifier: GPL-3.0-or-later
"""Build disposable, unsigned identity fixtures without guest or signing material."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

from check_tianmen_resources import APP, OLD, TRIAL, check, link

# Only these installation-specific strings, never a Java class name.
BINDINGS = {"AirDropProvider": ".airdrop", "IosFiles": ".files",
            "LogProvider": ".logs", "PrivilegeBinderProvider": ".privilege",
            "MacDesktop": ""}


def sources(out, pkg):
    src = out / "src"
    shutil.copytree(APP / "src", src)
    if pkg == TRIAL:
        for cls, suffix in BINDINGS.items():
            path = src / "dev/idroid/panel" / (cls + ".java")
            text = path.read_text(encoding="utf-8")
            old = '"' + OLD + suffix + '"'
            check(text.count(old) == 1, cls)
            path.write_text(text.replace(old, '"' + TRIAL + suffix + '"'), encoding="utf-8")


def inspect(out, pkg, args):
    names = link(out, pkg, args.aapt2, args.jar)
    sources(out, pkg)
    jars = sorted((APP / "libs/runtime").glob("*.jar"))
    for name in ("hidden", "classes", "dex"):
        (out / name).mkdir()
    def compile_java(dest, cp, roots):
        paths = [p for root in roots for p in root.rglob("*.java")]
        (out / "sources").write_text("".join('"' + p.as_posix() + '"\n' for p in paths), encoding="utf-8")
        subprocess.run([args.jdk / "javac", "--release", "8", "-Xlint:-options", "-encoding",
                        "UTF-8", "-cp", os.pathsep.join(map(str, cp)), "-d", dest, "@sources"],
                       cwd=out, check=True)
    compile_java("hidden", [args.jar], [APP / "hidden-api"])
    compile_java("classes", [args.jar, out / "hidden", *jars], [out / "src", out / "gen"])
    paths = list((out / "classes").rglob("*.class")) + jars
    (out / "inputs").write_text("".join(p.as_posix()+"\n" for p in paths), encoding="utf-8")
    subprocess.run([args.jdk / "java", "-cp", args.d8, "com.android.tools.r8.D8",
                    "--lib", args.jar, "--min-api", "26", "--output", "dex", "@inputs"],
                   cwd=out, check=True)
    fixture = out / "fixture.apk"
    shutil.copyfile(out / "base.apk", fixture)
    with zipfile.ZipFile(fixture, "a") as archive:
        for path in sorted((out / "dex").glob("classes*.dex")):
            archive.write(path, path.name)
        archive.write(args.library, "lib/arm64-v8a/libidroidpanel.so")
    with zipfile.ZipFile(fixture) as archive:
        dex = [archive.extract(x, out / "verify") for x in archive.namelist()
               if re.fullmatch(r"classes[0-9]*\.dex", x)]
        library = archive.extract("lib/arm64-v8a/libidroidpanel.so", out / "verify")
    check(dex, "empty DEX")
    dump = "\n".join(subprocess.check_output([args.dexdump, x]).decode(errors="replace") for x in dex)
    classes = set(re.findall(r"Class descriptor\s*:\s*'L([^;]+);'", dump))
    for n in names:
        if n.startswith(OLD+"."):
            check(n.replace(".", "/") in classes, "missing component "+n)
    check(not classes.intersection({"android/net/wifi/IWifiManager", "android/bluetooth/IBluetoothManager",
                                    "android/app/IActivityManager"}), "hidden stub leaked")
    symbols = subprocess.check_output([args.nm, "-D", "--defined-only", library], text=True)
    exports = set(re.findall(r"\bJava_dev_idroid_panel_\w+", symbols))
    native = re.findall(r"\(in L(dev/idroid/panel/[^;]+);\)\s+name\s+: '([^']+)'\s+type\s+: '([^']+)'\s+access\s+: [^\n]*\bNATIVE\b", dump)
    required = {"Java_"+cls.replace("/", "_")+"_"+method for cls, method, _ in native}
    check(len(native) == len(required), "overloaded JNI methods need explicit validation")
    check(required and required == exports, "JNI mismatch: "+str(required ^ exports))
    strings = b"".join(Path(x).read_bytes() for x in dex)
    if pkg == TRIAL:
        check(bytes([len(OLD)])+OLD.encode()+b"\x00" not in strings, "old standalone package")
    for suffix in BINDINGS.values():
        if suffix:
            check((pkg+suffix).encode() in strings, "missing "+suffix)
            if pkg == TRIAL:
                check((OLD+suffix).encode() not in strings, "old "+suffix)
    print(pkg, len(classes), "classes", len(native), "native declarations")
    return classes, set(native)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for item in ("jdk", "aapt2", "jar", "d8", "dexdump", "nm", "library"):
        parser.add_argument(item, type=lambda s: Path(s).resolve())
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        old, new = [inspect(Path(tmp)/pkg, pkg, args) for pkg in (OLD, TRIAL)]
        check(old == new, "DEX class or native method differences")
    print("Static fixtures passed. No installation or runtime coexistence tested.")
