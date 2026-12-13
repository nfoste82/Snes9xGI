#!/usr/bin/env python3
"""Independent northern HIGH fixture; reuse the corpus comparator, not its SW oracle."""
import argparse
import json
from pathlib import Path

from alttp_diagonal_interruption_probe import corpus
from alttp_diagonal_rebase_probe import effective, read_pinned

PROFILE = '88a1ca095297975980500fcd8daa9ed77d55675339f9262a0b68017ff89a8ea1'
DISCOVERY = 'e83e0acedf5b3a958371ea744e3e4e20cb83069d39dc14f8001429a57c72d8fd'
BASELINE = '0f3b80fae1f10c490ab1459c1bbccf28b495fda6ab9d6abe54638e64c2954580'


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('baseline', type=Path)
    p.add_argument('candidate', type=Path)
    p.add_argument('discovery', type=Path)
    p.add_argument('--corpus', action='store_true')
    p.add_argument('--profile', type=Path)
    p.add_argument('--rom', type=Path)
    p.add_argument('--editors', nargs=2, type=Path)
    p.add_argument('--output', type=Path)
    args = p.parse_args()
    inventory = json.loads(read_pinned(args.discovery, DISCOVERY))
    before = json.loads(read_pinned(args.baseline, BASELINE))
    after = json.loads(args.candidate.read_bytes())
    assert before['boundary'] == after['boundary'] and after['boundary']['base'] == 48
    key = lambda c: (c['background'], c['x'], c['y'])
    old, new = [{key(c): c for c in d['cells']} for d in (before, after)]
    assert len(old) == len(new) == 8192
    expected = set()
    missing = []
    for mirror in (False, True):
        writer, handler, origin = (31, 15, [52, 4]) if mirror else (20, 13, [2, 13])
        dispatch, = [a for a in inventory['assemblies'] if (a['room'], a['entrance'], a['writer']) == (97, 4, writer)]
        assert (dispatch['handler'], dispatch['origin'], dispatch['repetitions']) == (handler, origin, 10)
        placements = {(c['layer'], c['x'], c['y']): c for c in dispatch['placements']}
        xflip = lambda x: 63-x if mirror else x
        for x in range(2, 5):
            assert old[1, xflip(x), 14]['writer'] == (33 if mirror else 32)
            for row in range(x-1):
                at = 1, xflip(x), 15-x+row
                expected.add(at)
                a, b, claim = old[at], new[at], placements[at]
                phase = 24-8*row
                assert claim['band'] == ('cap','upper','middle')[row]
                assert all(a[k] == claim[k] for k in ('word','tile_hash','hflip','vflip'))
                assert (a['writer'], a['base'], a['plane'], a['local_source'], a.get('diagonal_band_phase')) == (
                    writer, 24, 0, 'authored_default', None)
                w = old[1, xflip(5), 10+row]
                assert all(a[k] == w[k] for k in ('word','tile_hash','hflip','vflip','writer','plane'))
                assert w['diagonal_band_phase'] == phase and w['base'] == 24+phase
                rebased = [v-phase for v in a['local_height']]
                assert len(rebased) == 64 and rebased == w['local_height']
                if (b['base'], b.get('diagonal_band_phase'), b['local_source']) != (24+phase, phase, 'diagonal_band_authored'):
                    missing.append(at)
                    print(f'{at}: expected {24+phase}/{phase}, got {b["base"]}/{b.get("diagonal_band_phase")}')
                else:
                    assert b['local_height'] == rebased and len(effective(b)) == 64, at
    for at, a in old.items():
        b = new[at]
        assert all(a[k] == b[k] for k in ('tile_hash','word','writer','plane','status','hflip','vflip','authored_offset')), at
        assert effective(a) == effective(b), at
        if at not in expected:
            assert a == b, at
    assert sum(bool(c.get('diagonal_band_phase')) for c in old.values()) == 132
    assert len(expected) == 12
    print(f'{12-len(missing)}/12 northern pairs; complete 8192-cell effective projection conserved')
    if args.corpus and not missing:
        args.corpus = args.discovery
        corpus(args, PROFILE)
    return bool(missing)


if __name__ == '__main__':
    raise SystemExit(main())
