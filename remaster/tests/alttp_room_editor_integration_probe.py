"""Check a real editor adapter response for the pinned room 0x061 fixture."""
from collections import Counter
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def main(path):
    with open(path) as file:
        result = json.load(file)
    assert result['room_id'] == 0x061 and len(result['cells']) == 8192
    bg2 = result['cells'][4096:]
    checks = []
    # Independently pinned support bases and masks from the complete doorway
    # reconstruction, not inferred from this adapter's scalar output.
    for x, y, datum, frame in [(7, 31, 0, lambda x, y: y < 6), (30, 56, 0, lambda x, y: x < 6),
                              (30, 57, 8, lambda x, y: x < (5 if y < 4 else 6))]:
        c = bg2[y*64+x]
        checks.append((c['status'] == 'calculated_per_pixel' and c['base'] is None and
                       c.get('pixel_effective_height') == [datum+c['local_height'][k] if frame(k%8, k//8) else 0 for k in range(64)] and
                       c.get('pixel_base') == [datum if frame(k%8, k//8) else -c['local_height'][k] for k in range(64)],
                       f'BG2 ({x},{y}) must publish mixed frame/opening effective geometry without a scalar'))
    # Separate pinned runtime-assembly evidence: upper pillar floor 24;
    # lower pot footprint 1431, twelve witnessed contacts, floor 0.
    for x, y, base in [(12, 4, 24), (22, 22, 0)]:
        c = bg2[y*64+x]
        checks.append((c['status'] == 'calculated' and c['base'] == base and c['has_local_height'],
                       f'BG2 ({x},{y}) must publish opaque obstacle base and relief'))
    sheets = [c for c in bg2 if c['tile_hash'] == 'v1:4bpp:c40518b112d0814e']
    checks.append((len(sheets) == 1188 and all(c['base'] == 48 and c['plane'] is None and
                                             c['local_min'] == c['local_max'] == 0 for c in sheets),
                   'all 1188 boundary sheets must use wall placement base 40 + 8, not a collision plane'))
    failed = [reason for ok, reason in checks if not ok]
    for reason in failed:
        print('FAIL:', reason, file=sys.stderr)
    if not failed:
        print('PASS: pinned BG2 obstacle, mixed doorway and boundary projections')
    return bool(failed)


def overrides(editor, raw, profile, rom):
    """Pin actual ROM identities; modify only disposable copies of the profile."""
    raw = str(raw)
    profile_text = Path(profile).read_text()
    args = [editor, raw, raw + '.attr', raw + '.prov']

    def solve(profile):
        return json.loads(subprocess.check_output([*args, str(profile), rom, '248', '448', '0']))

    baseline = solve(profile)
    wall = baseline['boundary']['wall']
    assert wall == dict(background=1, x=14, y=4, plane=0, base=40)

    def cell(result, bg, x, y):
        return result['cells'][bg * 4096 + y * 64 + x]

    def pin(bg, x, y, offset, stale=False):
        c = cell(baseline, bg, x, y)
        assert c['authored_offset'] is None
        return (f'\n[[room_offsets]]\nroom = 97\nbackground = {bg}\nx = {x}\ny = {y}\n'
                f'tile_hash = "{c["tile_hash"]}"\nhflip = {json.dumps(c["hflip"] != stale)}\n'
                f'vflip = {json.dumps(c["vflip"])}\noffset = {offset}\n')

    with tempfile.TemporaryDirectory() as tmp:
        edited = Path(tmp, 'profile.toml')
        edited.write_text(profile_text + pin(1, 14, 4, 80) + pin(1, 0, 1, 0) + pin(1, 30, 56, -16))
        result = solve(edited)
        assert result['boundary']['base'] == 88
        assert cell(result, 1, 1, 1)['base'] == 88
        sheet = cell(result, 1, 0, 1)
        assert sheet['authored_applied'] and sheet['base'] == 0 and sheet['calculated_base'] == 48
        doorway = cell(result, 1, 30, 56)
        assert doorway['authored_applied'] and doorway['base'] == -16 and doorway['calculated_per_pixel']
        assert 'pixel_effective_height' not in doorway and doorway['local_height'] == cell(baseline, 1, 30, 56)['local_height']
        for height, stale, expected in [(80, True, 48), (247, False, 255), (32760, False, None)]:
            edited.write_text(profile_text + pin(1, 14, 4, height, stale))
            result = solve(edited)
            assert result['boundary']['base'] == expected and cell(result, 1, 0, 1)['base'] == expected
            assert cell(result, 1, 14, 4)['authored_applied'] is not stale
    counts = Counter(c['status'] for c in baseline['cells'])
    print(f'PASS: wall/door/sheet overrides, stale flips, visual 255, signed overflow; baseline statuses {dict(counts)}')


if __name__ == '__main__':
    if sys.argv[1] == '--overrides':
        overrides(*sys.argv[2:])
    else:
        sys.exit(main(sys.argv[1]))
