import json
import tomllib
import unittest

from alttp_scale_light_world_relief import BASELINE, SCALED, migrate


def table(kind, **row):
    return f'[[{kind}]]\n' + ''.join(f'{k} = {json.dumps(v)}\n' for k, v in row.items()) + '\n'


class LightWorldReliefTests(unittest.TestCase):
    def test_signed_samples_and_shared_placement_isolation(self):
        samples = [-4, 0, 7, 2] * 16
        normals = [128, 128, 255] * 64
        source = ''.join(table('assets', tile_hash=k, tile_role='wall', height=samples, normal_xyz=normals)
                         for k in ('light', 'shared', 'animated', 'offmap', 'named', 'protected_animation'))
        source += table('tile_contexts', tile_hash='light', name='Overworld face', height=samples)
        source += table('tile_contexts', tile_hash='light', name='Plain')
        source += table('context_bindings', area=321, background=1, x=0, y=0, tile_hash='light', context='Overworld face')
        source += table('tile_contexts', tile_hash='named', name='Face', height=samples)
        source += table('tile_contexts', tile_hash='named', name='Plain')
        for area in (320, 40):
            source += table('context_bindings', area=area, background=1, x=2, y=0, tile_hash='named', context='Face')
        source += table('overworld_offsets', world='light', background=1, x=1, y=0, offset=-20)
        before = tomllib.loads(source)
        result, report = migrate(source, {'light': {(0, 0)}, 'shared': {(1, 0)}, 'named': {(2, 0)}},
                                 {'animated', 'protected_animation'}, {'shared'}, {'protected_animation'})
        after = tomllib.loads(result)
        self.assertEqual(after['assets'][0]['height'], [2*n for n in samples])
        self.assertEqual(after['assets'][0]['normal_xyz'], normals)
        self.assertEqual(after['assets'][2]['height'], [2*n for n in samples])
        for i in (1, 3, 4, 5):
            self.assertEqual(after['assets'][i], before['assets'][i])
        self.assertEqual(after['overworld_offsets'], before['overworld_offsets'])
        self.assertEqual(after['tile_contexts'][1:4], before['tile_contexts'][1:4])
        contexts = {(r['tile_hash'], r['name']): r for r in after['tile_contexts']}
        self.assertEqual(contexts['shared', BASELINE]['height'], samples)
        self.assertEqual(contexts['shared', SCALED]['normal_xyz'], normals)
        self.assertEqual(contexts['shared', SCALED]['height'], [2*n for n in samples])
        bindings = after['context_bindings']
        self.assertEqual(contexts['light', 'Overworld face']['height'], [2*n for n in samples])
        self.assertEqual(bindings[0], before['context_bindings'][0])
        self.assertEqual(bindings[1]['context'], 'Face (Light World 2x)')
        self.assertEqual(bindings[2], before['context_bindings'][2])
        self.assertEqual(bindings[3], dict(area=320, background=1, x=1, y=0, tile_hash='shared', context=SCALED))
        self.assertEqual([r['tile'] for r in report['skipped']], ['protected_animation'])
        with self.assertRaisesRegex(ValueError, 'already contains'):
            migrate(result, {}, set(), set(), set())

    def test_overflow_is_rejected(self):
        source = table('assets', tile_hash='light', tile_role='floor', height=[16384]*64)
        with self.assertRaisesRegex(ValueError, 'overflow'):
            migrate(source, {'light': {(0, 0)}}, set(), set(), set())

    def test_only_floor_and_wall_roles_outside_obstacle_groups(self):
        roles = {'ground': 'floor', 'corner': 'wall_corner', 'prop': 'obstacle',
                 'grass': 'floor', 'door': 'doorway', 'unknown': 'unknown'}
        samples = [-3, 7] * 32
        source = ''.join(table('assets', tile_hash=k, tile_role=role, height=samples)
                         for k, role in roles.items())
        source += table('obstacle_groups', name='Grass')
        source += table('obstacle_groups.members', tile_hash='grass')
        for k in roles:
            source += table('tile_contexts', tile_hash=k, name='Alternative', height=samples)
        result, report = migrate(source, {k: {(i, 0)} for i, k in enumerate(roles)}, set(), set(), {'prop'})
        after = tomllib.loads(result)
        for row in after['assets'] + after['tile_contexts']:
            factor = 2 if row['tile_hash'] in ('ground', 'corner') else 1
            self.assertEqual(row['height'], [factor*n for n in samples])
        self.assertEqual(report['isolated'], [])
        self.assertEqual(report['excluded_asset_roles'], {'obstacle': 1, 'obstacle group member': 1,
                                                          'doorway': 1, 'unknown': 1})


if __name__ == '__main__':
    unittest.main()
