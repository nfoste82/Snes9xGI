#!/usr/bin/env python3
"""Focused ROM Room Editor baseline/after conservation and review artifact producer."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import subprocess
import tomllib


PROFILE = 'b0d045c5196b7fd9af234326f5a229ab1ae5331fb3332d71d0abdf29bf74f0d2'
BASELINE = 'eb0e3d8e50ff6597064e469c342bdeb3f882bcc01f3528e03633e7ac6f7611f7'
ROOM_PINS = dict(snapshot='3a437a99b8c42be32c88990af615fc7be263e7eaaac612fe148f92ffd6c363c0',
                 attributes='78e69aea4a4d8e5ff1989269e67477cc407a7b5ab8c961f76f60579b452a2b7f',
                 provenance='e0671230bed444691ea5ad278ba5229caae588be003fb57a3426f625e5f23950',
                 state='c074a2d5743e03cfbb31ad695883b1b3e682d97f6053dec401cfad587c73784a')
PHASES = dict(a4aa6ebd24fefeb7=24, **{'503ab068dfa941d3': 16, '3bc2b767d36c52c3': 8,
              '50d27476d4f95ff0': 24, '32a08f2b82a3bbe6': 16, 'c6c8bc5f9a10e349': 8})


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_pinned(path, sha):
    data = path.read_bytes()
    assert digest(data) == sha, path
    return data


def effective(cell):
    if cell['base'] is None or 'local_height' not in cell:
        return cell.get('pixel_effective_height')
    return [cell['base'] + cell['local_height'][(7-y if cell['vflip'] else y)*8 + (7-x if cell['hflip'] else x)]
            for y in range(8) for x in range(8)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('profile', type=Path)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('--candidate', type=Path)
    parser.add_argument('--after', type=Path)
    parser.add_argument('--corpus', type=Path, help='retained discovery.json with pinned complete contexts')
    parser.add_argument('--editors', nargs=2, type=Path, metavar=('BEFORE', 'AFTER'))
    parser.add_argument('--rom', type=Path)
    parser.add_argument('--corpus-output', type=Path)
    args = parser.parse_args()
    profile = tomllib.loads(read_pinned(args.profile, PROFILE).decode())
    baseline = json.loads(read_pinned(args.baseline, BASELINE))
    before = {(c['background'], c['x'], c['y']): c for c in baseline['cells']}
    assets = {a['tile_hash']: a for a in profile['assets']}
    review = {}
    for suffix, phase in PHASES.items():
        key = 'v1:4bpp:' + suffix
        old = assets[key]['height']
        new = [h - phase for h in old]
        assert len(old) == 64 and all(-32768 <= x <= 32767 for x in new)
        review[key] = dict(phase=phase, fallback=old, band_local=new)
    expected = {(1, 11, y): base for y, base in zip(range(4, 8), (48, 40, 32, 24))}
    expected.update({(1, 11, y): (y-41)*8 for y in range(41, 48)})
    expected.update({(0, 11, y): None for y in range(42, 45)})
    manifest = []
    for at, base in expected.items():
        c = before[at]
        delta = 0 if base is None else base - c['base']
        local = [h - delta for h in c['local_height']]
        if delta:
            assert local == review[c['tile_hash']]['band_local']
        if base is not None:
            assert all(c['base'] + old == base + new for old, new in zip(c['local_height'], local))
        manifest.append(dict(placement=at, word=c['word'], writer=c['writer'], hflip=c['hflip'], vflip=c['vflip'],
                             plane=c['plane'], old_base=c['base'], new_base=base, old_source=c['local_source'],
                             tile_hash=c['tile_hash'], old_local=c['local_height'], new_local=local))
    if args.candidate:
        args.candidate.mkdir(exist_ok=True)
        payload = json.dumps(dict(format='diagonal-band-review-v1', profile_sha256=PROFILE, assets=review), indent=2)+'\n'
        (args.candidate/'candidate.json').write_text(payload)
        (args.candidate/'manifest.json').write_text(json.dumps(dict(
            format='diagonal-band-review-manifest-v1', baseline_sha256=BASELINE, profile_sha256=PROFILE,
            candidate_sha256=digest(payload.encode()), rom_sha256=baseline['rom_sha256'], room=97,
            entrance=4, seed=[248,448,0], rise=50, input_sha256=ROOM_PINS, placements=manifest,
            source_limit='Review only: ALTPRV1 reports value-changing writers, not same-word writes.'), indent=2)+'\n')
    if args.after:
        after = json.loads(args.after.read_bytes())
        assert len(after['cells']) == len(before) == 8192
        for c in after['cells']:
            at = c['background'], c['x'], c['y']
            old = before[at]
            for key in ('tile_hash', 'word', 'writer', 'plane', 'status', 'hflip', 'vflip'):
                assert c[key] == old[key], (at, key, old[key], c[key])
            assert effective(c) == effective(old), (at, 'changed effective pixels')
            if at in expected:
                assert c['base'] == expected[at], (at, c['base'], expected[at])
        assert after['boundary'] == baseline['boundary']
        print('room061: all 8192 selected sources conserve effective pixels; short/composite/unsupported bases match')
        if args.candidate:
            all_pairs = []
            for c in after['cells']:
                if not c.get('diagonal_band_phase'):
                    continue
                at = c['background'], c['x'], c['y']
                all_pairs.append(dict(placement=at, old=before[at], new=c))
            (args.candidate/'room061-published-pairs.json').write_text(json.dumps(all_pairs)+'\n')
    if args.corpus:
        corpus(args, set(review))


def corpus(args, targets):
    discovery = json.loads(read_pinned(args.corpus, 'e83e0acedf5b3a958371ea744e3e4e20cb83069d39dc14f8001429a57c72d8fd'))
    read_pinned(args.rom, discovery['rom_sha256'])
    claims = {(a['room'], a['entrance'], c['layer'], c['x'], c['y']): (c.get('final_writer', a['writer']), c['word'])
              for a in discovery['assemblies'] for c in a['placements'] if c['tile_hash'] in targets}

    def run(record):
        room, entrance = record['room'], record['requested_entrance']
        stem = args.corpus.parent / f'room-{room:03x}-entrance-{entrance}.raw'
        for suffix, sha in record['input_sha256'].items():
            read_pinned(Path(str(stem)+suffix), sha)
        s = record['state']
        seed = [] if record['borrowed_graphics_context'] else [*map(str, s['link_xy']), str(s['plane'])]
        cmd = [stem, str(stem)+'.attr', str(stem)+'.prov', args.profile, args.rom, *seed]
        a, b = [json.loads(subprocess.check_output([exe, *cmd])) for exe in args.editors]
        assert len(a['cells']) == len(b['cells']) == 8192
        assert a['boundary'] == b['boundary']
        counts = Counter(cells=8192)
        for old, new in zip(a['cells'], b['cells']):
            at = room, entrance, old['background'], old['x'], old['y']
            if old['tile_hash'] in targets:
                counts['affected'] += 1
                if claims.get((room, s['entrance'], *at[2:]))==(old['writer'], old['word']):
                    counts['historical_final_writer_word'] += 1
                if new.get('diagonal_band_phase'):
                    counts['affected_rebased'] += 1
                else:
                    counts['affected_legacy_fallback'] += 1
                    if old['base'] is None:
                        counts['affected_unsupported'] += 1
            assert all(old[k] == new[k] for k in ('tile_hash','word','writer','status','plane','hflip','vflip')), at
            if old != new:
                assert new.get('diagonal_band_phase'), at
                assert effective(old) == effective(new), at
                counts['rebased'] += 1
                counts['compared_pixels'] += 64
                counts['flips_'+str(int(old['hflip'])+2*int(old['vflip']))] += 1
                counts['bg'+str(old['background']+1)] += 1
        return dict(room=room, entrance=entrance, **counts)

    records = [r for r in discovery['rooms'] if r['status']=='scanned']
    with ThreadPoolExecutor(max_workers=6) as pool:
        summary = list(pool.map(run, records))
    totals = Counter()
    for r in summary:
        totals.update({k:v for k,v in r.items() if k not in ('room','entrance')})
    result = dict(contexts=len(records), rooms=len({r['room'] for r in records}), totals=totals, records=summary)
    args.corpus_output.write_text(json.dumps(result, indent=2)+'\n')
    print({k:v for k,v in result.items() if k!='records'})


if __name__ == '__main__':
    main()
