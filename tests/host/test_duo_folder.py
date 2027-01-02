# SPDX-License-Identifier: GPL-3.0-or-later
import itertools
from pathlib import Path
import plistlib
import runpy
import unittest

api = runpy.run_path(str(Path(__file__).resolve().parents[2] /
                         'tools/xring-ksu-module/layout_counts.py'))
IDS = ['fixture.' + c for c in 'abcdef']
BASE = list(range(1, 7))


def check(*folders, loose=(), expected=BASE):
    items = [dict(iconLists=[list(f[:3]), list(f[3:])]) for f in folders]
    doc = dict(iconLists=[[*items, *loose]], buttonBar=['fixture.dock'])
    return api['retained'](api['layout'](plistlib.dumps(doc)), IDS, expected)


class Folder(unittest.TestCase):
    def test_tianmen_staged_layout(self):
        def fixture(*groups, dock=(), fmt=plistlib.FMT_BINARY):
            folders = [dict(iconLists=[[dict(displayIdentifier=k) for k in group[:2]],
                                       list(group[2:])]) for group in groups]
            return plistlib.dumps(dict(iconLists=[folders], buttonBar=list(dock)), fmt=fmt)

        verify = api['import_group_state']
        order = IDS[2:] + IDS[:2]
        before = fixture(order)
        staged = fixture(order, fmt=plistlib.FMT_XML)
        self.assertEqual(verify(before, staged, before, IDS), 'retained')
        for candidate, reason in [
            (fixture(order[:-1]), 'missing-no-plan'),
            (fixture(order[:3], order[3:]), 'outside-or-split'),
            (fixture(IDS), 'reordered'),
            (fixture(order, dock=[IDS[0]]), 'duplicate'),
        ]:
            self.assertEqual(verify(before, candidate, before, IDS), reason)
        self.assertEqual(verify(before, staged, fixture(IDS), IDS), 'source-changed')
        loose = fixture(dock=IDS)
        self.assertEqual(verify(loose, staged, loose, IDS), 'source-not-grouped')
        for bad in (None, b'', b'partial'):
            with self.assertRaises((ValueError, plistlib.InvalidFileException)):
                verify(before, bad, before, IDS)

    def test_order(self):
        for order in itertools.permutations(IDS):
            self.assertEqual(check(order), list(order) == IDS)
        self.assertTrue(check(['other', *IDS]))
        self.assertTrue(check(IDS[::-1], expected=BASE[::-1]))

    def test_loss_duplicate_or_escape(self):
        for i, key in enumerate(IDS):
            rest = IDS[:i] + IDS[i + 1:]
            self.assertFalse(check(rest))
            self.assertFalse(check(rest, loose=[key]))
            self.assertFalse(check(IDS, loose=[key]))
            self.assertFalse(check(IDS + [key]))
            self.assertFalse(check(rest, [key]))

    def test_bad_baseline_or_racing_read(self):
        for bad in [[], BASE[:-1], [1] * 6]:
            with self.assertRaises(ValueError):
                check(IDS, expected=bad)
        reads = iter([b'old', b'MISSING', b'new'])
        with self.assertRaisesRegex(ValueError, 'changed'):
            api['sample'](lambda _: next(reads))

    def test_late_registry_rebuild_and_recovery(self):
        expected = {key: [1] for key in IDS}
        loose = {key: [None] for key in IDS}
        cases = [
            (expected, None, "retained"),
            ({}, None, "missing-no-plan"),
            ({}, expected, "missing-planned"),
            ({}, loose, "missing-plan-changed"),
            (loose, None, "outside-or-split"),
            (dict(reversed(list(expected.items()))), expected, "reordered"),
            ({**expected, IDS[0]: [1, None]}, expected, "duplicate"),
        ]
        for current, desired, state in cases:
            self.assertEqual(api['retention_state'](current, desired, IDS, BASE), state)
