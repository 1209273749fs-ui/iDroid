# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the isolated Android gate with SDK 37, JDK 21 and NDK r29."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

SRC = Path(__file__).resolve().parents[1] / 'tianmen'
# One source with iDroid: its class that keeps Android's bars away, and the library that needs.
SHARED = [SRC.parent/'app/src/dev/idroid/panel/BarsAway.java']
BYPASS = SRC.parent/'app/libs/runtime/hiddenapibypass-6.2.jar'


def build(a):
    if a.lab_kernel:
        data = a.lab_kernel.read_bytes()
        if (data[:6] != b'\x7fELF\x02\x01' or data[18:20] != b'\xb7\0' or
                b'--tianmen-check\0' not in data):
            raise ValueError('expected an arm64 ikernel compiled with TIANMEN_LAB')
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        def run(*cmd):
            subprocess.run(cmd, cwd=out, check=True)
        run(a.bt/'aapt2', 'compile', '--dir', SRC/'res', '-o', 'res.zip')
        run(a.bt/'aapt2', 'link', '-o', 'base.apk', '-I', a.jar, '--manifest',
            SRC/'AndroidManifest.xml', 'res.zip')
        run(a.jdk/'javac', '--release', '8', '-encoding', 'UTF-8', '-cp', os.pathsep.join((str(a.jar), str(BYPASS))),
            '-d', out, SRC/'Desk.java', SRC/'Panel.java', SRC/'Lab.java', SRC/'Field.java', SRC/'Gate.java', SRC/'GuestTrial.java', SRC/'TrialQueue.java', *SHARED)
        run(a.jdk/'java', '-cp', a.bt/'lib/d8.jar', 'com.android.tools.r8.D8',
            '--lib', a.jar, '--min-api', '29', '--output', out, *out.rglob('*.class'), BYPASS)
        run(a.clang, '--driver-mode=g++', *(['-DTIANMEN_LAB=1'] if a.lab_kernel else []), '-std=c++17', '-static-libstdc++', '--target=aarch64-linux-android29', '-O2', '-fPIC', '-shared',
            '-Wall', '-Wextra', '-Werror', '-Wl,-z,max-page-size=16384', '-Wl,--exclude-libs,ALL', '-Wl,--strip-all',
            SRC/'gate.cpp', '-landroid', '-o', 'libtianmen.so')
        if a.gpu_include:
            run(a.clang, '--driver-mode=g++', '-std=c++17', '-static-libstdc++',
                '--target=aarch64-linux-android33', '-O2', '-fPIC', '-shared',
                '-Wall', '-Wextra', '-Werror', '-Wl,-z,defs', '-Wl,-z,max-page-size=16384',
                '-Wl,--exclude-libs,ALL', '-Wl,--strip-all', '-I', a.gpu_include,
                '-I', SRC.parent/'kernel', '-I', SRC.parent/'gpu/host',
                SRC/'panel.cpp', '-landroid', '-ldl', '-lEGL', '-lGLESv3', '-lvulkan', '-o', 'libtmpanel.so')
        with zipfile.ZipFile(out/'base.apk', 'a', compression=zipfile.ZIP_DEFLATED) as z:
            z.write(out/'classes.dex', 'classes.dex')
            z.write(out/'libtianmen.so', 'lib/arm64-v8a/libtianmen.so')
            if a.gpu_include:
                z.write(out/'libtmpanel.so', 'lib/arm64-v8a/libtmpanel.so')
            if a.lab_kernel:
                z.writestr('lib/arm64-v8a/libtmkernel.so', data)
                import runpy
                fixture = runpy.run_path(str(SRC.parent/'tests/host/tianmen/guest_fixture.py'))
                for status in (42, 73):
                    folder = out/str(status)
                    fixture['build'](folder, status)
                    z.write(folder/'hello', 'assets/trial/hello'+str(status))
                fixture['frames'](folder, a.clang)
                z.write(folder/'sequence', 'assets/trial/sequence')
                for item in ('cache', 'dyld'):
                    z.write(folder/item, 'assets/trial/'+item)
        if a.check_only:
            run(a.bt/'aapt2', 'dump', 'badging', 'base.apk')
            return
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
    for name in ('jdk', 'bt', 'jar', 'clang'):
        parser.add_argument('--'+name, required=True, type=lambda s: Path(s).resolve())
    parser.add_argument('--gpu-include', type=lambda s: Path(s).resolve(), help='prepared reims-vgpu-c/include')
    parser.add_argument('--lab-kernel', type=Path, help='trusted local TIANMEN_LAB build only')
    parser.add_argument('--check-only', action='store_true', help='temporary unsigned build only')
    for name in ('signer', 'key', 'output'):
        parser.add_argument('--'+name, type=lambda s: Path(s).resolve())
    args = parser.parse_args()
    if not args.check_only and not all((args.signer, args.key, args.output)):
        parser.error('signing requires --signer, --key and --output')
    if not args.check_only and not os.getenv('TIANMEN_STORE_PASS'):
        parser.error("set TIANMEN_STORE_PASS for the separate lab keystore")
    build(args)
