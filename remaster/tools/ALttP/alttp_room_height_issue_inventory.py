#!/usr/bin/env python3
"""Read-only full-room issue inventory; retain every directional conflict."""
import json
import sys
import argparse
from collections import Counter
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('reports', nargs='+')
parser.add_argument('--unknown-walls', action='store_true')
args = parser.parse_args()
for name in args.reports:
    report = json.loads(Path(name).read_text())
    print('summary', json.dumps({k:v for k,v in report.items() if not isinstance(v,(list,dict))},sort_keys=True))
    if args.unknown_walls:
        for r in report.get('unresolved_wall_placements', []):
            print(json.dumps(r, sort_keys=True))
        for r in report.get('geometry_component_issues', []):
            print('component', json.dumps(r, sort_keys=True))
        for r in report.get('mixed_floor_placements', []):
            if r['attached_floor_base'] is None:
                print('mixed_floor_unknown', json.dumps(r,sort_keys=True))
        continue
    if 'wall_placements' in report:
        for r in report['wall_placements']:
            if ((r['x'] in (54,55,56,57,58,59) and r['y'] in (26,27,28,29,40,41,42,43,44,45,46)) or
                (r['y'] in (15,16,17) and 41 <= r['x'] <= 54)):
                print(json.dumps({k: r[k] for k in ('x','y','word','tile_hash','writer','object','height_rows','attributes')},sort_keys=True))
        continue
    seams = report['directional_wall_continuity']
    print(name)
    print(json.dumps({k: seams[k] for k in ('edge_denominator', 'conflicts', 'missing', 'status_counts')}))
    for edge in seams['edges']:
        if edge['status'] == 'effective_seam_conflict':
            print(json.dumps(edge, sort_keys=True))
    for status in ('missing_placement_base', 'unresolved_contact_ownership'):
        counts = Counter((e['layer'], e['plane'], e['tile_hash'], e['neighbor_hash'])
                         for e in seams['edges'] if e['status'] == status)
        print(status, json.dumps([[*k, n] for k, n in counts.most_common()]))
