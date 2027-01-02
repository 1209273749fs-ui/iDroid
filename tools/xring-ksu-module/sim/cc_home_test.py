# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import runpy
from PIL import Image

assess = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'cc_home.py'))['assess_pair']
ref = Image.new('RGB', (40, 28))
ref.paste('white', (0, 0, 20, 28))
dark = Image.new('RGB', ref.size)
center = dark.copy()
center.putpixel((20, 14), (3, 3, 3))
assert assess(ref, ref, ref) == 'home'
assert assess(ref, dark, center) == 'dark-center-change'
assert assess(ref, dark, dark) == 'dark-unconfirmed'
assert assess(ref, dark, ref) == assess(ref, ref, dark) == 'mismatch'
assert assess(dark, dark, dark) != 'home'
assert assess(ref, ref, ref.rotate(90, expand=True)) == 'invalid'
left, right = ref.copy(), ref.copy()
left.paste('black', (0, 0, 10, 1))
right.paste('black', (0, 1, 10, 2))
assert assess(ref, left, right) == 'unstable'
right.paste('black', (0, 1, 11, 2))
assert assess(ref, ref, right) == 'mismatch'
print('home pair checks passed')

# Verification mode may read the app identity and frames, never run a trial.
import io
import sys
import tempfile
from unittest.mock import patch

module = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'cc_home.py'))
png = io.BytesIO()
ref.resize((2364, 1672), Image.Resampling.NEAREST).save(png, format='PNG')
focus = 'mCurrentFocus=Window{0 u0 dev.idroid.panel/dev.idroid.panel.MainActivity}'
with tempfile.TemporaryDirectory() as tmp:
    image = str(Path(tmp) / 'reference.png')
    ref.save(image)
    for fail in (None, 1, 2, 5):
        replies = ['package:/data/app/a/base.apk', 'a' * 64, focus,
                   png.getvalue(), png.getvalue(), focus]
        if fail:
            replies[fail] = 'mismatch'
        with patch.object(sys, 'argv', ['cc_home.py', '3', 'a' * 64, image, 'verify']), \
             patch('subprocess.check_output', side_effect=replies) as read, \
             patch('subprocess.Popen', side_effect=AssertionError('started trial')), \
             patch('time.sleep'):
            try:
                module['main']()
                assert fail is None
            except SystemExit:
                assert fail is not None
            assert read.call_count == (6 if fail is None else fail + 1)
print('read-only verification checks passed')
