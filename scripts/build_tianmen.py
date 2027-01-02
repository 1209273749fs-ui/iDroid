# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the isolated Android gate with SDK 37, JDK 21 and NDK r29."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

SRC = Path(__file__).resolve().parents[1] / 'tianmen'


def build(a):
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        def run(*cmd):
            subprocess.run(cmd, cwd=out, check=True)
        run(a.bt/'aapt2', 'compile', '--dir', SRC/'res', '-o', 'res.zip')
        run(a.bt/'aapt2', 'link', '-o', 'base.apk', '-I', a.jar, '--manifest',
            SRC/'AndroidManifest.xml', 'res.zip')
        run(a.jdk/'javac', '--release', '8', '-encoding', 'UTF-8', '-cp', a.jar,
            '-d', out, SRC/'Gate.java')
        run(a.jdk/'java', '-cp', a.bt/'lib/d8.jar', 'com.android.tools.r8.D8',
            '--lib', a.jar, '--min-api', '29', '--output', out, *out.rglob('*.class'))
        run(a.clang, '--driver-mode=g++', '-std=c++17', '-static-libstdc++', '--target=aarch64-linux-android29', '-O2', '-fPIC', '-shared',
            '-Wall', '-Wextra', '-Werror', '-Wl,-z,max-page-size=16384', '-Wl,--exclude-libs,ALL', '-Wl,--strip-all',
            SRC/'gate.cpp', '-landroid', '-o', 'libtianmen.so')
        with zipfile.ZipFile(out/'base.apk', 'a', compression=zipfile.ZIP_DEFLATED) as z:
            z.write(out/'classes.dex', 'classes.dex')
            z.write(out/'libtianmen.so', 'lib/arm64-v8a/libtianmen.so')
        sign = [a.jdk/'java', '-jar', a.signer]
        run(*sign, 'sign', '--ks', a.key, '--ks-pass', 'env:TIANMEN_STORE_PASS',
            '--out', 'signed.apk', 'base.apk')
        run(*sign, 'verify', '--verbose', '--print-certs', 'signed.apk')
        run(a.bt/'aapt2', 'dump', 'badging', 'signed.apk')
        a.output.parent.mkdir(parents=True, exist_ok=True)
        with a.output.open('xb') as dest:
            dest.write((out/'signed.apk').read_bytes())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('jdk', 'bt', 'jar', 'clang', 'signer', 'key', 'output'):
        parser.add_argument('--'+name, required=True, type=lambda s: Path(s).resolve())
    if not os.getenv('TIANMEN_STORE_PASS'):
        parser.error("set TIANMEN_STORE_PASS for the separate lab keystore")
    build(parser.parse_args())
