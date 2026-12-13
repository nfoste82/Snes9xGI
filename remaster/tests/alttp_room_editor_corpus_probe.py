"""Compare startup/candidate editor projection on an existing ROM snapshot corpus."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess
import sys


def main(before, after, root, profile, rom, seed_file):
    seeds = json.loads(Path(seed_file).read_text())

    def check(raw):
        room = raw.parent.name
        tail = [str(raw), str(raw)+'.attr', str(raw)+'.prov', profile, rom]
        try:
            start = json.loads(subprocess.check_output([before, *tail], stderr=subprocess.PIPE, timeout=30))
            final = json.loads(subprocess.check_output([after, *tail, *seeds[str(int(room, 16))]], stderr=subprocess.PIPE, timeout=30))
        except subprocess.CalledProcessError as error:
            return dict(room=room, error=error.stderr.decode(errors='replace'))
        assert start['room_id'] == final['room_id'] == int(room, 16)
        assert len(start['cells']) == len(final['cells']) == 8192
        counts = Counter()
        for a, b in zip(start['cells'], final['cells']):
            assert (a['tile_hash'], a['word'], a['writer']) == (b['tile_hash'], b['word'], b['writer'])
            counts['changed_base'] += a['base'] != b['base']
            counts['gain_scalar'] += a['base'] is None and b['base'] is not None
            counts['loss_scalar'] += a['base'] is not None and b['base'] is None
            counts['per_pixel'] += any(v is not None for v in b.get('pixel_effective_height', []))
            counts['boundary'] += b['status'] == 'calculated_boundary'
            counts['gain_opaque'] += a['status'] == 'transparent' and b['status'] != 'transparent'
            counts['new_conflict'] += a['status'] != 'conflict' and b['status'] == 'conflict'
            counts['pin_change'] += a['authored_applied'] and (not b['authored_applied'] or a['base'] != b['base'])
        return dict(room=room, seed=final['rom_default_seed'], seed_rejected=final['rom_default_seed_rejected'], counts=dict(counts))

    with ThreadPoolExecutor(max_workers=6) as pool:
        rows = list(pool.map(check, sorted(Path(root).glob('*/room.raw'))))
    total = Counter()
    for row in rows:
        total.update(row.get('counts', {}))
    print(json.dumps(dict(rooms=len(rows), errors=sum('error' in row for row in rows), counts=total, rows=rows), indent=2))
    return bool(any('error' in row for row in rows) or total['pin_change'] or total['new_conflict'])


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
