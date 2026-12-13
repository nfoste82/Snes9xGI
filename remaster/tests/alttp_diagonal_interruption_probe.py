#!/usr/bin/env python3
"""Check the pinned southwest interruption against the independent inventory."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess

from alttp_diagonal_rebase_probe import effective, read_pinned


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('inventory', type=Path)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('--corpus', type=Path)
    parser.add_argument('--profile', type=Path)
    parser.add_argument('--rom', type=Path)
    parser.add_argument('--editors', nargs=2, type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    inventory = json.loads(read_pinned(args.inventory, 'f0a04964d078a61d830edc5a6fe79887d040966d47e336cdde855ef7dd90517d'))
    baseline = json.loads(read_pinned(args.baseline, inventory['solve_sha256']))
    candidate = json.loads(args.candidate.read_bytes())
    key = lambda c: (c['background'], c['x'], c['y'])
    old = {key(c): c for c in baseline['cells']}
    new = {key(c): c for c in candidate['cells']}
    assert len(old) == len(new) == 8192
    assert candidate['boundary'] == baseline['boundary']
    expected = {(w['bg']-1, w['x'], w['y']): w for w in inventory['cells']}
    assert len(expected) == 21
    failures = []
    for at, w in expected.items():
        a, b = old[at], new[at]
        assert (a['word'], a['writer'], a['tile_hash'], a['hflip'], a['vflip'], a['plane']) == (
            int(w['word'], 16), w['writer'], w['tile_hash'], w['hflip'], w['vflip'], w['plane'])
        assert a['local_source'] == w['before_source'] and a['base'] == w['before_base']
        phase = w['witness_phase']
        if (b['base'], b.get('diagonal_band_phase'), b['local_source']) != (
                a['base']+phase, phase, 'diagonal_band_continuation'):
            failures.append((at, phase, b['base'], b.get('diagonal_band_phase'), b['local_source']))
        else:
            assert b['local_height'] == [h-phase for h in a['local_height']], at
    for at, a in old.items():
        b = new[at]
        assert all(a[k] == b[k] for k in ('tile_hash','word','writer','plane','status','hflip','vflip')), at
        assert effective(a) == effective(b), at
        if at not in expected and a != b:
            # Mirror of the independently inventoried interrupted strip. This
            # is a fixture oracle, not a runtime coordinate or content rule.
            mirror = (at[0], 63-at[1], at[2])
            assert mirror in expected and a['base'] == 0 and a['local_source'] == 'runtime_preview', at
            phase = expected[mirror]['witness_phase']
            assert (b['base'], b['diagonal_band_phase'], b['local_source']) == (phase, phase, 'diagonal_band_continuation'), at
    for row in failures:
        print('missing pair (BG index,x,y), expected phase, actual base/phase/source:', *row)
    print(f'{21-len(failures)}/21 southwest pairs; complete 8192-cell effective projection conserved')
    if args.corpus and not failures:
        corpus(args, inventory['profile_sha256'])
    return bool(failures)


def corpus(args, profile_sha):
    doc = json.loads(read_pinned(args.corpus, 'e83e0acedf5b3a958371ea744e3e4e20cb83069d39dc14f8001429a57c72d8fd'))
    read_pinned(args.profile, profile_sha)
    read_pinned(args.rom, doc['rom_sha256'])
    claims = {}
    for assembly in doc['assemblies']:
        for c in assembly['placements']:
            claims[(assembly['room'], assembly['entrance'], c['layer'], c['x'], c['y'])] = (
                c.get('final_writer', assembly['writer']), c['word'], assembly['handler'], c['band'])

    def run(record):
        room, entrance = record['room'], record['requested_entrance']
        stem = args.corpus.parent / f'room-{room:03x}-entrance-{entrance}.raw'
        for suffix, sha in record['input_sha256'].items():
            read_pinned(Path(str(stem)+suffix), sha)
        state = record['state']
        seed = [] if record['borrowed_graphics_context'] else [*map(str, state['link_xy']), str(state['plane'])]
        common = [stem, str(stem)+'.attr', str(stem)+'.prov', args.profile, args.rom, *seed]
        a, b = [json.loads(subprocess.check_output([exe, *common])) for exe in args.editors]
        assert len(a['cells']) == len(b['cells']) == 8192 and a['boundary'] == b['boundary']
        groups, counts, changes = Counter(), Counter(cells=8192), []
        for old, new in zip(a['cells'], b['cells']):
            bg, x, y = (old[k] for k in ('background','x','y'))
            at = room, state['entrance'], bg, x, y
            assert all(old[k] == new[k] for k in ('background','x','y','tile_hash','word','writer','status','plane','hflip','vflip')), at
            before, after = old.get('diagonal_band_phase'), new.get('diagonal_band_phase')
            counts['published_before'] += bool(before)
            counts['published_after'] += bool(after)
            claim = claims.get(at)
            if claim and claim[:2] == (old['writer'], old['word']):
                result = ('new_pair' if after and not before else 'prior_pair' if before else 'conflict' if new['status']=='conflict'
                          else 'no_base' if new['base'] is None else 'legacy_solved')
                groups[(claim[2], claim[3], bg, old['hflip'], old['vflip'], old['plane'], result)] += 1
            if old != new:
                assert after and not before and claim and claim[:2] == (old['writer'], old['word']), at
                assert effective(old) == effective(new) and len(effective(old)) == 64, at
                changed_fields = {k for k in old.keys() | new.keys() if old.get(k) != new.get(k)}
                assert changed_fields <= {'base','calculated_base','display_edit_reference',
                    'calculated_display_edit_reference','diagonal_band_phase','local_height','local_min','local_max','local_source'}, at
                assert old['authored_offset'] is None and not old['authored_applied'], at
                assert new['base'] == old['base']+after and new['local_height'] == [h-after for h in old['local_height']], at
                if old['local_source'] == 'authored_default':
                    assert new['local_source'] == 'diagonal_band_authored' and claim[2] in range(9,21), at
                    assert after == {'cap':24,'upper':16,'middle':8}[claim[3]], at
                counts['samples_conserved'] += 64
                changes.append(dict(background=bg, x=x, y=y, phase=after, writer=old['writer'], word=old['word']))
        return counts, groups, dict(room=room, entrance=entrance, changes=changes)

    records = [r for r in doc['rooms'] if r['status']=='scanned']
    totals, groups, changes = Counter(), Counter(), []
    with ThreadPoolExecutor(max_workers=5) as workers:
        for count, group, changed in workers.map(run, records):
            totals.update(count)
            groups.update(group)
            if changed['changes']:
                changes.append(changed)
    result = dict(contexts=len(records), rooms=len({r['room'] for r in records}), totals=totals)
    print(result)
    args.output.write_text(json.dumps(dict(result, groups=[[*k,v] for k,v in groups.items()], changes=changes), indent=2)+'\n')


if __name__ == '__main__':
    raise SystemExit(main())
