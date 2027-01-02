# SPDX-License-Identifier: GPL-3.0-or-later
"""Tianmen with the engine inside: one app that boots iOS from its own data, without iDroid.

The Java, resources and manifest come from a source tree of iDroid (--source), the programs and
assets from an APK built of the same tree (--engine), and the front page from tianmen/. Class names
stay; the package, and every name Android wants to be one app's alone, becomes Tianmen's, so both
apps can be installed. They must never run the same data.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
OLD, NEW = 'dev.idroid.panel', 'dev.tianmen.duo.lab'
A = '{http://schemas.android.com/apk/res/android}'
# Only the cross-app session of the lab build needs these, or its offline display tests.
OURS = ['Gate.java', 'Field.java', 'Desk.java', 'Lab.java', 'Panel.java', 'GuestTrial.java', 'TrialQueue.java']


def manifest(source, code, name):
    ET.register_namespace('android', A[1:-1])
    root = ET.parse(source/'app/AndroidManifest.xml').getroot()
    app = root.find('application')
    for node in list(root):
        if node.tag == 'permission' and node.get(A+'name') == OLD+'.TIANMEN':
            root.remove(node)
    for node in list(app):
        if node.get(A+'name') == '.TianmenBridge':
            app.remove(node)
    for node in root.iter():
        for key in ('authorities', 'taskAffinity'):
            value = node.get(A+key)
            if value and value.startswith(OLD+'.'):
                node.set(A+key, NEW+value[len(OLD):])
    main = next(n for n in app if n.get(A+'name') == '.MainActivity')
    for node in main.findall('intent-filter'):
        main.remove(node)
    for node in main.findall('meta-data'):
        main.remove(node)
        shortcuts = node
    app.set(A+'debuggable', 'true')  # as iDroid's: the module tells it of short memory with run-as
    app.set(A+'label', '天门')
    app.set(A+'icon', '@drawable/gate')
    gate = ET.SubElement(app, 'activity', {A+'name': NEW+'.Gate', A+'exported': 'true',
                         A+'resizeableActivity': 'true', A+'theme': '@android:style/Theme.Material.NoActionBar'})
    start = ET.SubElement(gate, 'intent-filter')
    ET.SubElement(start, 'action', {A+'name': 'android.intent.action.MAIN'})
    ET.SubElement(start, 'category', {A+'name': 'android.intent.category.LAUNCHER'})
    gate.append(shortcuts)
    ET.SubElement(app, 'activity', {A+'name': NEW+'.Lab', A+'exported': 'false',
                  A+'theme': '@android:style/Theme.Material.NoActionBar'})
    # For tests from adb: the same screen as the front page's button opens.
    ET.SubElement(app, 'activity-alias', {A+'name': NEW+'.DeskTrial', A+'targetActivity': '.MainActivity',
                  A+'exported': 'true', A+'permission': 'android.permission.DUMP'})
    queries = root.find('queries')
    for node in queries.findall('package'):
        if node.get(A+'name') == NEW:
            node.set(A+'name', OLD)
    root.set(A+'versionCode', str(code))
    root.set(A+'versionName', name)
    return ET.tostring(root, encoding='utf-8', xml_declaration=True)


def build(a):
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp)
        def run(*cmd):
            subprocess.run([str(c) for c in cmd], cwd=out, check=True)
        for d in ('gen', 'hidden', 'classes', 'dex'):
            (out/d).mkdir()
        shutil.copytree(a.source/'app/src', out/'src')
        shutil.copytree(a.source/'app/res', out/'res')
        shutil.copytree(ROOT/'tianmen/res', out/'res', dirs_exist_ok=True)
        # Authorities, actions and socket names, which are quoted; a class or package name is not.
        quoted = re.compile(r'("@?)'+re.escape(OLD)+r'(?=[."])')
        for f in (out/'src').rglob('*.java'):
            text = f.read_text('utf-8')
            new = quoted.sub(lambda m: m.group(1)+NEW, text)
            if new != text:
                f.write_text(new, 'utf-8', newline='\n')
        for name in OURS:
            shutil.copy(ROOT/'tianmen'/name, out/'src'/name)
        shortcuts = out/'res/xml/shortcuts.xml'
        shortcuts.write_text(shortcuts.read_text('utf-8').replace(
            'targetPackage="'+OLD+'"', 'targetPackage="'+NEW+'"'), 'utf-8')
        (out/'AndroidManifest.xml').write_bytes(manifest(a.source, a.code, a.name))
        run(a.bt/'aapt2', 'compile', '--dir', 'res', '-o', 'res.zip')
        run(a.bt/'aapt2', 'link', '-o', 'base.apk', '-I', a.jar, '--manifest', 'AndroidManifest.xml',
            '--java', 'gen', '--rename-manifest-package', NEW, 'res.zip')
        javac = [a.jdk/'javac', '-J-Duser.language=en', '-nowarn', '--release', '8', '-Xlint:-options', '-encoding', 'UTF-8']
        hidden = sorted((a.source/'app/hidden-api').rglob('*.java'))
        if hidden:
            run(*javac, '-cp', a.jar, '-d', 'hidden', *hidden)
        jars = sorted((a.source/'app/libs/runtime').glob('*.jar'))
        names = [f.relative_to(out).as_posix() for d in ('src', 'gen') for f in (out/d).rglob('*.java')]
        (out/'sources.txt').write_text('\n'.join(names), 'utf-8')
        run(*javac, '-cp', os.pathsep.join(map(str, [a.jar, out/'hidden', *jars])), '-d', 'classes', '@sources.txt')
        made = [f.relative_to(out).as_posix() for f in (out/'classes').rglob('*.class')]
        (out/'dex.txt').write_text('\n'.join(made + [j.as_posix() for j in jars]), 'utf-8')
        run(a.jdk/'java', '-cp', a.bt/'lib/d8.jar', 'com.android.tools.r8.D8', '--lib', a.jar,
            '--min-api', '29', '--output', 'dex', '@dex.txt')
        with zipfile.ZipFile(out/'base.apk', 'a', compression=zipfile.ZIP_DEFLATED) as z, \
                zipfile.ZipFile(a.engine) as engine, zipfile.ZipFile(a.lab) as lab:
            for f in sorted((out/'dex').glob('*.dex')):
                z.write(f, f.name)
            have = set()
            # Libraries built here go in place of the engine's own of the same name.
            for f in sorted(a.libs.glob('lib*.so')) if a.libs else ():
                name = 'lib/arm64-v8a/'+f.name
                if name not in engine.namelist():
                    raise ValueError('not a library of the engine: '+f.name)
                have.add(name)
                z.write(f, name)
            for src in (engine, lab):
                for item in src.infolist():
                    if item.filename.startswith(('lib/', 'assets/')) and item.filename not in have:
                        have.add(item.filename)
                        z.writestr(item.filename, src.read(item))
            need = {'lib/arm64-v8a/'+n for n in ('libikernel.so', 'libgpuhost.so', 'libreims_vgpu.so',
                    'libidroidpanel.so', 'libfwprep.so', 'libtianmen.so')}
            if need - have:
                raise ValueError('not in the given APKs: ' + ', '.join(sorted(need-have)))
        if a.check_only:
            run(a.bt/'aapt2', 'dump', 'badging', 'base.apk')
            return
        sign = [a.jdk/'java', '-jar', a.signer]
        run(*sign, 'sign', '--ks', a.key, '--ks-pass', 'env:TIANMEN_STORE_PASS', '--out', 'signed.apk', 'base.apk')
        run(*sign, 'verify', '--verbose', '--print-certs', 'signed.apk')
        run(a.bt/'aapt2', 'dump', 'badging', 'signed.apk')
        a.output.parent.mkdir(parents=True, exist_ok=True)
        with a.output.open('xb') as dest:
            dest.write((out/'signed.apk').read_bytes())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    path = lambda s: Path(s).resolve()
    for name in ('source', 'engine', 'lab', 'jdk', 'bt', 'jar'):
        parser.add_argument('--'+name, required=True, type=path)
    parser.add_argument('--libs', type=path)
    parser.add_argument('--code', required=True, type=int)
    parser.add_argument('--name', required=True)
    parser.add_argument('--check-only', action='store_true')
    for name in ('signer', 'key', 'output'):
        parser.add_argument('--'+name, type=path)
    args = parser.parse_args()
    if not args.check_only and not (all((args.signer, args.key, args.output)) and os.getenv('TIANMEN_STORE_PASS')):
        parser.error('signing requires --signer, --key, --output and TIANMEN_STORE_PASS')
    build(args)
