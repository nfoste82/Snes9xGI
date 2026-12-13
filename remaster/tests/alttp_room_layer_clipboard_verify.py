"""Independently check the profile/sidecar diff of the layer-clipboard browser probe."""
import argparse
import json
from pathlib import Path
import tomllib

parser = argparse.ArgumentParser(description=__doc__)
for name in ('fixture', 'profile', 'before_annotations', 'after_annotations'):
    parser.add_argument(name, type=Path)
args = parser.parse_args()

baseline = tomllib.loads(args.fixture.read_text())
actual = tomllib.loads(args.profile.read_text())
assets = {row['tile_hash'].rsplit(':', 1)[-1]: row for row in baseline['assets']}
source = assets['c40518b112d0814e']
flip = assets['2ad3233860fffd3b']
dest = assets['62112d6380887711']
intensity = assets['25b414f2340a85a6']
dest.update(height=list(source['height']), occlusion=flip['occlusion'], materials=flip['materials'])
ctx = next(row for row in baseline['tile_contexts'] if row['name'] == 'pixel probe missing height')
ctx['height'] = list(source['height'])
flip['flip_horz_normal_xyz'] = source['normal_xyz']
source['emission_rgba'] = [v for n in intensity.pop('emission_intensity') for v in (0, 0, 0, n)]
source['emission_color_mask'] = [0]*64
intensity.update(emission_rgba=flip['emission_rgba'], emission_color_mask=flip['emission_color_mask'])
door = assets['28159eebb8b262ac']
door['doorframe_mask'] = assets['482a1674f4994ba7']['doorframe_mask']
assert actual.keys() == baseline.keys()
for key in actual:
    if key == 'assets':
        assert len(actual[key]) == len(baseline[key])
        for row, expected in zip(actual[key], baseline[key]):
            assert row == expected, (row['tile_hash'], sorted(k for k in row.keys() | expected.keys()
                                                           if row.get(k) != expected.get(k)))
    else:
        assert actual[key] == baseline[key], key

sidecar = json.loads(args.before_annotations.read_text())
sidecar['tiles'][door['tile_hash']]['doorframe_mask'] = door['doorframe_mask']
assert json.loads(args.after_annotations.read_text()) == sidecar, 'unrelated mirror change'
print('Exact semantic diff: only selected layers/sources changed; settings and all unrelated profile/mirror fields preserved.')
