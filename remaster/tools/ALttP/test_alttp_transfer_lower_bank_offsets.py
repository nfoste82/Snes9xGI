import json
from pathlib import Path
import tomllib
import unittest

from alttp_transfer_lower_bank_offsets import (
    Scene, connected_inventory, connected_new_scan, inventory, marker_scan, rewrite, scan,
)


class LowerBankTests(unittest.TestCase):
    def test_rewrite_changes_selected_light_bg2_only(self):
        text = 'schema_version = 41\n'
        for world, background in [('light', 1), ('dark', 1), ('light', 0)]:
            text += (f'\n[[overworld_offsets]]\nworld = "{world}"\nbackground = {background}\n'
                     'x = 10\ny = 20\noffset = 0 # preserve\n')
        text += '\n[[assets]]\ntile_hash = "wall"\nheight = [3]\n'
        source = tomllib.loads(text)
        edits = [dict(x=10, y=20, after=-8), dict(x=11, y=20, after=-16)]
        output = rewrite(text, source, edits)
        self.assertIn('offset = -8 # preserve', output)
        parsed = tomllib.loads(output)
        self.assertEqual(parsed['assets'], source['assets'])
        self.assertEqual(parsed['overworld_offsets'][1:3], source['overworld_offsets'][1:])
        self.assertEqual(parsed['overworld_offsets'][-1], dict(world='light', background=1, x=11, y=20, offset=-16))
        with self.assertRaises(ValueError):
            rewrite(text, source, edits + edits)

    def test_review_bank_matches_and_does_not_shift_twice(self):
        root = Path(__file__).resolve().parents[3] / 'build'
        profile = root / 'light-world-relief-review/alttp-light-world-floor-wall-2x.toml'
        cache = root / 'remaster-geometry/tile-atlas-world'
        sidecar = Path(str(profile)+'.calculated-heights.bin')
        if not all(p.exists() for p in (profile, sidecar, cache/'manifest.json', cache/'light.bin')):
            self.skipTest('authored review profile and ROM cache are local build artifacts')
        text = profile.read_text()
        source = tomllib.loads(text)
        grid = (cache/'light.bin').read_bytes()
        ids = json.loads((cache/'manifest.json').read_text())['content_ids']
        calculated = sidecar.read_bytes()[72:]

        art = inventory(Scene(source, grid, ids, calculated))
        self.assertEqual((art['row_count'], art['run_count']), (38, 11))
        self.assertEqual(sum(row['mirrored'] for run in art['runs'] for row in run), 26)
        self.assertEqual(sum(len(run) for run in art['runs']), art['row_count'])
        scene = Scene(source, grid, ids, calculated)
        connected = connected_inventory(scene)
        self.assertEqual(connected['bank_count'], 23)
        old_water = {row['water'] for run in art['runs'] for row in run}
        self.assertLessEqual(old_water, {at for bank in connected['banks'] for at in bank['water']})
        missed = next(bank for bank in connected['banks'] if (336, 156) in bank['wall_cells'])
        self.assertEqual(missed['wall_tier_errors'], {8: 13})
        self.assertIn((337, 156), missed['water'])
        self.assertTrue(old_water.isdisjoint(missed['water']))
        new_banks = connected_new_scan(scene, art, connected)
        self.assertEqual(len(new_banks), 12)
        target = next(bank for bank in new_banks if bank['origin'] == missed['origin'])
        self.assertIn(dict(x=336, y=156, before=-24, after=-32, source='authored'), target['edits'])
        mixed = next(bank for bank in new_banks if bank['origin'] == (366, 164))
        self.assertEqual({e['after']-e['before'] for e in mixed['edits']}, {-8, -16})
        broad = marker_scan(scene, art)
        run = next(r for r in broad if r['origin'] == (160, 156))
        self.assertTrue(run['mirrored'])
        self.assertEqual((run['status'], len(run['edits'])), ('candidate', 23))
        self.assertEqual({e['after']-e['before'] for e in run['edits']}, {-8})
        self.assertEqual(next(r['status'] for r in broad if r['origin'] == (147, 144)), 'skipped')

        def matches(data):
            return {r['origin']: r for r in scan(Scene(data, grid, ids, calculated))}

        first = matches(source)
        bank = first[347, 205]
        self.assertEqual(bank['status'], 'candidate')
        self.assertEqual(first[115, 213]['status'], 'skipped')
        self.assertEqual(len(bank['edits']), 15)
        self.assertEqual({e['after']-e['before'] for e in bank['edits']}, {-8})
        for kind, peak_before, peak_after in [('rim', 8, 1), ('waterline', 11, 3)]:
            joins = [j for j in bank['joins'] if j['kind'] == kind]
            self.assertEqual(max(abs(h) for j in joins for h in j['before']), peak_before)
            self.assertEqual(max(abs(h) for j in joins for h in j['after']), peak_after)
        result = tomllib.loads(rewrite(text, source, bank['edits']))
        self.assertEqual(matches(result)[347, 205]['status'], 'already aligned')


if __name__ == '__main__':
    unittest.main()
