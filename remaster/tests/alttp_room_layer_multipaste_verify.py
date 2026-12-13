"""Independent full-document comparison of the disposable layer-multipaste probe."""
import json
from pathlib import Path
import sys
import tomllib


def verify(before, after, mirror_before, mirror_after, browser_log):
    document = tomllib.loads(before.read_text())
    expected = {r['tile_hash']: r for r in document['assets']}
    height = [-110, 254, 310] + [20]*61
    normal = [128, 128, 128, 8, 120, 200] + [128]*186
    expected['v1:4bpp:c40518b112d0814e']['height'] = height
    expected['v1:4bpp:62112d6380887711']['height'] = height
    expected['v1:4bpp:2ad3233860fffd3b']['flip_horz_normal_xyz'] = normal
    emission = [v for p in range(64) for v in (p, 2, 255-p, p*4)]
    for tile in ('v1:4bpp:2ad3233860fffd3b', 'v1:4bpp:25b414f2340a85a6'):
        expected[tile].update(emission_rgba=emission, emission_color_mask=[0]*64)
        expected[tile].pop('emission_intensity', None)
    contexts = {(r['tile_hash'], r['name']): r for r in document['tile_contexts']}
    contexts['v1:4bpp:773dcf4a53f87b93', 'pixel probe missing height']['normal_xyz'] = normal
    [line] = [line for line in browser_log.read_text().splitlines() if line.startswith('Metadata flush: ')]
    ids = json.loads(line.removeprefix('Metadata flush: '))
    fields = dict(tile_role='unknown', tile_semantics_authored=True, tile_semantic_normals=[],
                  tile_semantic_context_dependent=False, tile_semantic_note='multipaste flush probe')
    expected_mirror = json.loads(mirror_before.read_text())
    for tile in sorted(ids):
        if tile not in expected:
            expected[tile] = {'tile_hash': tile}
            document['assets'].append(expected[tile])
        expected[tile].update(fields)
        expected_mirror['tiles'][tile] = dict(role='unknown', normals=[], context_dependent=False,
                                              note='multipaste flush probe')
    assert document == tomllib.loads(after.read_text()), 'Unexpected parsed profile delta'
    assert expected_mirror == json.loads(mirror_after.read_text()), 'Unexpected annotation mirror delta'
    print('Exact parsed profile/mirror equality outside two heights, two normals, two emissions and explicit Notes flush: PASS')


if __name__ == '__main__':
    verify(*(Path(arg) for arg in sys.argv[1:]))
