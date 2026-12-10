"""Run two wall-order capture probes against the same own-input bundles."""
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys


before, after, root, output = map(Path, sys.argv[1:])
tags = ('', '.dungeon-input.bin', '.dungeon-templates.bin', '.dungeon.json',
        '.profile.toml', '.replacement-input.bin', '.sprite-input.bin', '.terrain-input.bin')


def pins(capture):
    return {tag: hashlib.sha256(p.read_bytes()).hexdigest()
            for tag in tags if (p := Path(str(capture) + tag)).exists()}


def suite(mode):
    scratch = output / f'corpus-{mode}'
    scratch.mkdir(parents=True, exist_ok=True)
    env = {**os.environ, 'S9X_REMASTER_STATIC_ROOM': str(mode), 'ALTTP_REPLAY_OBSERVED_BG': '1'}
    with (output / f'corpus-{mode}.jsonl').open('w') as record:
        for path in sorted(root.glob('*.s9xrmf.dungeon-input.bin')):
            capture = path.with_suffix('').with_suffix('')
            pin = pins(capture)
            results = [subprocess.run([binary, capture, scratch / label], env=env, text=True,
                                      capture_output=True) for label, binary in (('before', before), ('after', after))]
            row = dict(capture=capture.name, pins=pin, stable=pin == pins(capture),
                       runs=[dict(exit=r.returncode, stdout=r.stdout, stderr=r.stderr) for r in results])
            if row['stable'] and not any(r.returncode for r in results):
                for suffix in ('graph', 'pixels', 'altphm'):
                    a, b = [(scratch / f'{x}.{suffix}').read_bytes() for x in ('before', 'after')]
                    row[suffix] = dict(equal=a == b, before_lines=a.count(b'\n') if suffix != 'altphm' else None)
                pairs = [(int(v[-2]), int(v[-1])) for row_text in (scratch / 'after.seams').read_text().splitlines()
                         if (v := row_text.split(','))]
                row['pruned'], row['unknown'] = (sum(reason == target for reason, _ in pairs) for target in (8, 9))
            print(json.dumps(row), file=record, flush=True)


with concurrent.futures.ThreadPoolExecutor(2) as pool:
    list(pool.map(suite, (0, 1)))
