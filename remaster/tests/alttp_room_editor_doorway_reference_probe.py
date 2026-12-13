"""Pinned Room 061 adapter acceptance; compare every legacy field, not just bases."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


NEW = {'active_per_pixel', 'display_edit_reference', 'display_edit_reference_source',
       'calculated_display_edit_reference', 'calculated_display_edit_reference_source'}


def main(before_path, after_path):
    with open(before_path) as f:
        before = json.load(f)
    with open(after_path) as f:
        after = json.load(f)
    cells = after['cells']
    assert len(cells) == 8192
    for x, y, expected in [(7, 31, 0), (30, 56, 0), (30, 57, 8)]:
        c = cells[4096 + y*64 + x]
        assert c.get('display_edit_reference') == expected, (
            x, y, expected, c.get('display_edit_reference'), 'legacy px:', bool(c.get('pixel_effective_height')))
        assert c['active_per_pixel'] and c['base'] is c['calculated_base'] is None
        assert c['calculated_display_edit_reference'] == expected
        assert c['display_edit_reference_source'] == c['calculated_display_edit_reference_source'] == 'visible_doorway_frame'
    for c in cells:
        if not c['active_per_pixel']:
            assert c['base'] == c['display_edit_reference']
        if not c.get('calculated_per_pixel'):
            assert c['calculated_base'] == c['calculated_display_edit_reference']
    assert {**after, 'cells': [{k: v for k, v in c.items() if k not in NEW} for c in cells]} == before
    print('PASS: frame references 0/0/8; every legacy field unchanged across 8192 cells')


def stale(editor, raw, profile, rom):
    args = [editor, raw, raw + '.attr', raw + '.prov']

    def solve(path):
        return json.loads(subprocess.check_output([*args, str(path), rom, '248', '448', '0']))

    baseline = solve(profile)
    idx = 4096 + 57*64 + 30
    original = baseline['cells'][idx]
    with tempfile.TemporaryDirectory() as temp:
        disposable = Path(temp, 'profile.toml')
        for key, value in [('vflip', not original['vflip']), ('tile_hash', 'v1:4bpp:0000000000000001')]:
            row = {k: original[k] for k in ['background', 'x', 'y', 'tile_hash', 'hflip', 'vflip']}
            row.update(room=97, offset=-16)
            row[key] = value
            disposable.write_bytes(Path(profile).read_bytes() + ('\n[[room_offsets]]\n' + ''.join(
                f'{k} = {json.dumps(v)}\n' for k, v in row.items())).encode())
            actual = solve(disposable)
            assert actual['cells'][idx] == {**original, 'status': 'stale', 'authored_offset': -16}
            actual['cells'][idx] = original
            assert actual == baseline
    print('PASS: stored stale hash and flip pins preserve the original split, shading, reference, and every other placement')


if __name__ == '__main__':
    if sys.argv[1] == '--stale':
        stale(*sys.argv[2:])
    else:
        main(*sys.argv[1:])
