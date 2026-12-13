#!/usr/bin/env python3
"""Check 062 editor projection or 061 mixed-floor authoring guards.

Pass a room-editor JSON export made with the matching complete input and frozen
profile (capture-matched 062 by default, seeded ROM-default 061 with --fixture).
This is not a viewport equality or gameplay gate.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
from time import perf_counter

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'/'ALttP'))
from alttp_tile_semantic_rooms import RoomWorkspace


def check_062(data):
    assert data['room_id'] == 0x062 and data['rom_collision_mode'] == 0
    assert len(data['cells']) == 8192
    for x, y, word, hash_, base in ((10, 9, 2132, '83ff6d16868aaa72', 8),
                                   (30, 15, 2128, 'be387ef47891ffd9', 16)):
        cell = data['cells'][y * 64 + x]
        assert (cell['background'], cell['x'], cell['y'], cell['word'], cell['tile_hash'],
                cell['hflip'], cell['vflip']) == (0, x, y, word, f'v1:4bpp:{hash_}', False, False)
        assert cell['base'] is None and cell['status'] == 'conflict' and cell['plane'] is None
        assert set(cell['local_height']) == set(range(8))
        claim = cell.get('visual_claim')
        assert claim, f'BG1 ({x},{y}) has no conditional game-model result (physical-only editor)'
        assert claim['base'] == base and claim['mask'] == 'ffffffffffffffff', claim
        assert claim['status'] == 'Solved' and claim['publication'] == 'conditional', claim
        # Independent capture: room-scroll-adjusted (74,30)/(81,37) and
        # (234,78)/(241,85) are canonical tile samples 0 and 63.
        assert (claim['effective_height'][0], claim['effective_height'][63]) == (base + 7, base)
    assert data['visual_model']['visibility'] == 'unknown'
    assert data['visual_model']['order'] == 'unknown'


def check_061(data):
    assert data['room_id'] == 0x061 and data['rom_default_seed']
    assert len(data['cells']) == 8192
    cell = data['cells'][38 * 64 + 8]
    assert (cell['background'], cell['x'], cell['y'], cell['word'], cell['tile_hash'],
            cell['hflip'], cell['vflip']) == (0, 8, 38, 34972, 'v1:4bpp:4952263cea5a838f', False, True)
    assert cell['base'] == cell['display_edit_reference'] == 0 and not cell['authored_applied']
    assert cell['local_source'] == 'mixed_floor' and cell['local_min'] == 0 and cell['local_max'] == 7
    assert not cell['active_per_pixel'] and cell['visual_claim']['publication'] == 'unavailable'
    assert cell['visual_claim']['status'] == 'Unsupported'
    assert 'partial_mixed_or_unsupported' in cell['authoring_issues']
    for bg in (0, 1):
        rows = data['cells'][bg*4096:(bg+1)*4096]
        mixed = [c for c in rows if c['local_source'] == 'mixed_floor']
        assert len(mixed) == 8  # Independent pinned default-room export: eight per BG.
        assert all(c.get('offset_pin_guard') == 'mixed_floor' for c in mixed)
        group = [c for c in rows if 'partial_mixed_or_unsupported' in c['authoring_issues']]
        summary = data['authoring_summary'][bg]['groups']['partial_mixed_or_unsupported']
        assert summary['placements'] == len(group)
        assert summary['opaque_pixels'] == sum(int(c['opaque_mask'], 16).bit_count() for c in group)
    normal = data['cells'][14 * 64 + 18]
    assert normal['word'] == 4270 and normal['base'] == 0 and normal['local_source'] == 'authored_default'
    assert 'partial_mixed_or_unsupported' in normal['authoring_issues'] and not normal.get('offset_pin_guard')


def run_adapter(binary, raw, profile, rom, seed, provenance=None):
    start = perf_counter()
    result = subprocess.run([binary, raw, str(raw)+'.attr', provenance or str(raw)+'.prov', profile, rom, *seed],
                            check=True, capture_output=True, timeout=120)
    return json.loads(result.stdout), round(perf_counter()-start, 4), len(result.stdout)


def comparison(before, after):
    additions = {'visual_claim', 'opaque_mask', 'effective_known_mask', 'authoring_issues', 'offset_pin_guard'}
    assert len(before['cells']) == len(after['cells']) == 8192
    for a, b in zip(before['cells'], after['cells']):
        assert a == {k: v for k, v in b.items() if k not in additions}, (a, b)
        opaque = int(b['opaque_mask'], 16)
        known = int(b['effective_known_mask'], 16)
        assert known & ~opaque == 0
        v = b.get('visual_claim', {})
        if v.get('publication') == 'conditional':
            mask = int(v['mask'], 16)
            assert v['status'] == 'Solved' and v['component'] is not None
            assert not b['authored_applied'] and mask and mask & ~known == 0
            assert sum(h is not None for h in v['effective_height']) == mask.bit_count()
            assert all((h is not None) == bool(mask & (1 << k)) for k, h in enumerate(v['effective_height']))
    if after['rom_collision_mode']:
        assert not after['visual_model']['available']
        assert not any('visual_claim' in c for c in after['cells'])
    assert before == {**{k: v for k, v in after.items() if k in before and k != 'cells'}, 'cells': before['cells']}

    def baseline_summary(bg):
        # Report legacy displayed references/shading separately; legacy treated
        # numeric physical-conflict bases as effective (and shaded transparent ink).
        rows = after['cells'][bg*4096:(bg+1)*4096]
        masks = [int(c['opaque_mask'], 16) for c in rows]
        shade = [sum(bool(mask & (1 << k)) and h is not None for k, h in enumerate(c['pixel_effective_height']))
                 if c.get('pixel_effective_height') else mask.bit_count() if c['base'] is not None and c['has_local_height'] else 0
                 for c, mask in zip(rows, masks)]
        return dict(placements=4096, opaque_occurrences=sum(bool(m) for m in masks), opaque_pixels=sum(m.bit_count() for m in masks),
                    legacy_numeric_refs=sum(c['display_edit_reference'] is not None and bool(m) for c, m in zip(rows, masks)),
                    legacy_shaded_opaque_pixels=sum(shade),
                    physical_status_conflicts=sum(c['status']=='conflict' and bool(m) for c, m in zip(rows, masks)))

    return dict(before=[baseline_summary(0), baseline_summary(1)], after=after['authoring_summary'])


def corpus(args):
    manifest = json.loads(args.corpus.read_text())
    root = Path(manifest['root'])
    profile_pin = sha256(args.profile.read_bytes()).hexdigest()
    def one(row):
        room = row['room']
        raw = root/room/'room.raw'
        paths = [raw, Path(str(raw)+'.attr'), Path(str(raw)+'.prov')]
        # The state and renderer-output sidecars determine the exact same
        # service seed on both invocations; attest those bytes as well.
        paths += [Path(str(raw)+'.state.json'), raw.parent/'renderer.txt']
        pins = lambda: [sha256(p.read_bytes()).hexdigest() for p in paths]
        try:
            pin = pins()
            assert pin[:3] == row['pins'], 'not the same complete room input as the declared corpus'
            seed = RoomWorkspace._default_seed(int(room, 16), raw)
            a, time_a, bytes_a = run_adapter(args.before, raw, args.profile, args.rom, seed)
            b, time_b, bytes_b = run_adapter(args.after, raw, args.profile, args.rom, seed)
            assert pins() == pin and b['profile_sha256'] == profile_pin
            return dict(room=room, seed=seed, pins=pin, **comparison(a, b), seconds=[time_a, time_b], bytes=[bytes_a, bytes_b])
        except (AssertionError, OSError, KeyError, ValueError, subprocess.SubprocessError) as error:
            return dict(room=room, error=repr(error))
    with ThreadPoolExecutor(max_workers=6) as pool:
        rows = list(pool.map(one, manifest['rows']))
    errors = sum('error' in row for row in rows)
    assert sha256(args.profile.read_bytes()).hexdigest() == profile_pin
    print(json.dumps(dict(root=str(root), profile_sha256=profile_pin, rooms=len(rows), errors=errors, rows=rows), indent=2))
    return bool(errors or len(rows) != manifest['rooms'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('export', type=Path, nargs='?')
    parser.add_argument('--fixture', choices=('062', '061'), default='062',
                        help='062 capture-matched projection or 061 seeded ROM-default mixed floor')
    for name in ('corpus','before','after','profile','rom'):
        parser.add_argument('--'+name, type=Path)
    args = parser.parse_args()
    if args.corpus:
        if not all((args.before, args.after, args.profile, args.rom)):
            parser.error('--corpus requires --before, --after, --profile and --rom')
        sys.exit(corpus(args))
    if not args.export:
        parser.error('provide an export or --corpus')
    data = json.loads(args.export.read_text())
    if args.fixture == '061':
        check_061(data)
        print('061: mixed-floor pin guards on both BGs; physical values and precise authoring scope retained')
    else:
        check_062(data)
        print('062: conditional game-model heights match independent selected scene samples; physical conflict retained')
