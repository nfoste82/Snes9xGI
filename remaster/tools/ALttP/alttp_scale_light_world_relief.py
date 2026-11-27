"""Generate a separate profile with doubled authored Light World floor/wall relief."""
import argparse
from collections import Counter, defaultdict
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import re
import sqlite3
import tomllib


HEIGHT = re.compile(r'(?:(?:flip|facing)_[a-z]+_)?height\Z')
SURFACE_ROLES = {'floor', 'wall', 'wall_corner'}
LAYERS = ('height', 'height_sampling', 'normal_xyz', 'normal_ignore_tile_transform',
          'direct_lighting_opposite_facing')
SCALED = 'Light World 2x relief'
BASELINE = 'Unscaled default relief'


def read_evidence(atlas, rooms, rom):
    def ids(db, query):
        return {r[0] for r in db.execute(query) if r[0] is not None}

    if dict(atlas.execute('SELECT key, value FROM run_info')).get('rom_sha256') != rom:
        raise ValueError('Atlas ROM does not match profile')
    info = dict(rooms.execute('SELECT key, value FROM metadata'))
    if (info.get('rom_sha256'), info.get('format')) != (rom, 'alttp-tile-room-occurrences-v2'):
        raise ValueError('Room occurrence index format or ROM does not match')
    statuses = dict(rooms.execute('SELECT room_id, status FROM room_status'))
    if set(statuses) != set(range(320)):
        raise ValueError('Room index is incomplete')
    static = defaultdict(set)
    for q, x, y, tile in atlas.execute('''SELECT quadrant_index,x,y,content_id
        FROM overworld_base_tile_usage WHERE quadrant_index < 64 AND content_id IS NOT NULL'''):
        static[tile].add((64 * (q % 8) + x, 64 * (q // 8) + y))
    animated = ids(atlas, 'SELECT DISTINCT content_id FROM overworld_animated_tile_usage WHERE quadrant_index < 64')
    indoor = ids(rooms, 'SELECT content_id FROM occurrence UNION SELECT content_id FROM loaded_art')
    sprites = ids(atlas, "SELECT DISTINCT content_id FROM graphics_source WHERE source_kind IN ('link','sprite')")
    return static, animated, indoor, sprites, [n for n, status in statuses.items() if status != 'indexed']


def doubled(values):
    if len(values) != 64 or any(type(n) is not int or not -16384 <= n <= 16383 for n in values):
        raise ValueError('Expected 64 signed samples that can double without overflow')
    return [2*n for n in values]


def migrate(text, static, animated, indoor, sprites):
    source = tomllib.loads(text)
    expected = deepcopy(source)
    light = static.keys() | animated
    roles = {row['tile_hash']: row.get('tile_role') for row in source.get('assets', [])}
    obstacle_members = {member['tile_hash'] for group in source.get('obstacle_groups', [])
                        for member in group.get('members', [])}
    eligible = {tile for tile in light if roles.get(tile) in SURFACE_ROLES} - obstacle_members
    excluded_roles = Counter()
    by_context = defaultdict(dict)
    for row in source.get('tile_contexts', []):
        if row['name'] in (BASELINE, SCALED) or row['name'].endswith(' (Light World 2x)'):
            raise ValueError('Source already contains Light World relief migration contexts')
        by_context[row['tile_hash']][row['name']] = row
    bindings = expected.setdefault('context_bindings', [])
    locations = {(b['area'], b['background'], b['x'], b['y']): b for b in bindings}
    indoor = indoor | {b['tile_hash'] for b in bindings if b['area'] < 320}
    # A Dark World occurrence does not disqualify a Light World map ID.
    protected = indoor | sprites
    changes, added, new_bindings = {}, [], []
    global_assets, global_contexts, isolated, skipped = [], [], [], []

    def add_context(tile, name, layers, scale):
        if name in by_context[tile] or any(c['tile_hash'] == tile and c['name'] == name for c in added):
            raise ValueError(f'Context already exists: {tile} {name}')
        row = {k: layers[k] for k in LAYERS if k in layers}
        if scale:
            row['height'] = doubled(row['height'])
        added.append(dict(tile_hash=tile, name=name, **row))

    for row in expected.get('assets', []):
        tile = row['tile_hash']
        fields = {k: v for k, v in row.items() if HEIGHT.fullmatch(k) and any(v)} if tile in light else {}
        if not fields:
            continue
        if tile not in eligible:
            excluded_roles['obstacle group member' if tile in obstacle_members else roles.get(tile) or 'unclassified'] += 1
            continue
        if tile not in protected:
            fields = {k: doubled(v) for k, v in fields.items()}
            changes['assets', tile, None] = fields
            row.update(fields)
            global_assets.append(tile)
            continue
        # A binding can only select one hash per cell. Do not bind animated
        # cells to a single phase, or replace any explicit existing assignment.
        if len(by_context[tile]) == 1 or any(k.startswith(('flip_', 'facing_', 'geometry_by_')) for k in row):
            skipped.append(dict(tile=tile, reason='Global context or geometry variants prevent safe default isolation'))
            continue
        cells = []
        for x, y in sorted(static.get(tile, ()), key=lambda xy: xy[::-1]):
            if (320, 1, x, y) not in locations:
                cells.append((x, y))
            elif locations[320, 1, x, y]['tile_hash'] != tile:
                skipped.append(dict(tile=tile, cell=(x, y), reason='Existing binding expects a different hash'))
        if tile in animated:
            skipped.append(dict(tile=tile, reason='Shared animated hash; per-cell bindings cannot cover changing phases'))
        if not cells:
            continue
        if not by_context[tile]:
            add_context(tile, BASELINE, row, False)  # two contexts prevent implicit global selection
        add_context(tile, SCALED, row, True)
        new_bindings.extend(dict(area=320, background=1, x=x, y=y, tile_hash=tile, context=SCALED) for x, y in cells)
        isolated.append(dict(tile=tile, context=SCALED, bindings=len(cells)))

    for row in expected.get('tile_contexts', []):
        tile, name = row['tile_hash'], row['name']
        if tile not in eligible or not any(row.get('height', ())):
            continue
        if tile not in protected:
            row['height'] = doubled(row['height'])
            changes['tile_contexts', tile, name] = dict(height=row['height'])
            global_contexts.append(dict(tile=tile, context=name))
            continue
        selected = [b for b in bindings if b['area'] == 320 and b['tile_hash'] == tile and b['context'] == name]
        if selected:
            new_name = f'{name} (Light World 2x)'
            add_context(tile, new_name, row, True)
            for b in selected:
                b['context'] = new_name
            isolated.append(dict(tile=tile, context=new_name, bindings=len(selected)))
        else:
            skipped.append(dict(tile=tile, context=name, reason='Shared context has no explicit Light World bindings'))

    def rewrite(match):
        table = match[1]
        row, = tomllib.loads(match[0])[table]
        if table == 'context_bindings':
            b = locations[row['area'], row['background'], row['x'], row['y']]
            fields = {'context': b['context']} if b['context'] != row['context'] else {}
        else:
            fields = changes.get((table, row['tile_hash'], row.get('name')), {})
        block = match[0]
        for key, value in fields.items():
            block = re.sub(rf'(?m)^({key}[ \t]*=[ \t]*)(?:\[[\s\S]*?\]|"[^\n]*")',
                           lambda m: m[1] + json.dumps(value), block, count=1)
        return block

    result = re.sub(r'(?ms)^\[\[(assets|tile_contexts|context_bindings)\]\][^\n]*\n.*?(?=^\[|\Z)', rewrite, text)
    for table, rows in [('tile_contexts', added), ('context_bindings', new_bindings)]:
        if rows:
            expected.setdefault(table, []).extend(rows)
        for row in rows:
            result += f'\n[[{table}]]\n' + ''.join(f'{k} = {json.dumps(v)}\n' for k, v in row.items())
    if not bindings and not new_bindings and 'context_bindings' not in source:
        expected.pop('context_bindings')
    if tomllib.loads(result) != expected:
        raise ValueError('Text rewrite differs from verified migration plan')
    return result, dict(global_assets=global_assets, global_contexts=global_contexts, isolated=isolated,
                        new_bindings=len(new_bindings), skipped=skipped, excluded_asset_roles=dict(excluded_roles))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ('source', 'atlas', 'rooms', 'output'):
        parser.add_argument(f'--{option}', required=True, type=Path)
    args = parser.parse_args()
    raw = args.source.read_bytes()
    rom = tomllib.loads(raw.decode())['game']['rom_sha256']
    with sqlite3.connect(args.atlas.resolve().as_uri() + '?mode=ro', uri=True) as atlas, \
         sqlite3.connect(args.rooms.resolve().as_uri() + '?mode=ro', uri=True) as rooms:
        *evidence, unsupported = read_evidence(atlas, rooms, rom)
    result, report = migrate(raw.decode(), *evidence)
    report.update(source=str(args.source), source_sha256=hashlib.sha256(raw).hexdigest(),
                  output_sha256=hashlib.sha256(result.encode()).hexdigest(), unsupported_rooms=unsupported)
    # The calculated layer is data; the weight sidecar additionally binds to
    # the selected path. Do not touch either source file or any weight values.
    sidecars = {}
    for suffix in ('.calculated-heights.bin', '.height-weights.json'):
        path = Path(str(args.source) + suffix)
        if not path.exists():
            continue
        data = path.read_bytes()
        if suffix.endswith('.json'):
            weights = json.loads(data)
            if weights['binding']['rom_sha256'] != rom:
                raise ValueError('Weight sidecar ROM does not match profile')
            weights['binding']['profile_path'] = str(args.output.resolve())
            data = (json.dumps(weights, indent=2, sort_keys=True) + '\n').encode()
        sidecars[suffix] = data
    args.output.parent.mkdir(exist_ok=True, parents=True)
    with args.output.open('xb') as f:
        f.write(result.encode())
    for suffix, data in sidecars.items():
        with Path(str(args.output) + suffix).open('xb') as f:
            f.write(data)
    Path(str(args.output) + '.report.json').write_text(json.dumps(report, indent=2) + '\n')
    print({k: len(report[k]) for k in ('global_assets', 'global_contexts', 'isolated', 'skipped')})
    print('New bindings:', report['new_bindings'], '| Skips:', dict(Counter(s['reason'] for s in report['skipped'])))


if __name__ == '__main__':
    main()
