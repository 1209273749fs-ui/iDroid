# SPDX-License-Identifier: GPL-3.0-or-later
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent


@unittest.skipUnless(sys.platform.startswith('linux'), 'Mesa host test requires Linux')
class PlaneRender(unittest.TestCase):
    def test_software_gles(self):
        if not shutil.which('pkg-config') or subprocess.call(
                ['pkg-config', '--exists', 'egl', 'glesv2']):
            self.skipTest('requires EGL and GLES development headers and Mesa')
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / 'planes'
            subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++17', '-UNDEBUG',
                            '-I', HERE / 'mesa', '-I', HERE.parents[1] / 'kernel',
                            HERE / 'planeandroid.cpp', '-lEGL', '-lGLESv2', '-o', exe],
                           check=True, timeout=90)
            env = dict(os.environ, EGL_PLATFORM='surfaceless', LIBGL_ALWAYS_SOFTWARE='1')
            subprocess.run([exe], env=env, check=True, timeout=30)


if __name__ == '__main__':
    unittest.main()
