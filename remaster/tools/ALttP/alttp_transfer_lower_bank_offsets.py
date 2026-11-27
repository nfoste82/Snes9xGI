"""Review-only transfer of the authored Light World lower diagonal bank."""
import argparse
from collections import Counter
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re
import tomllib

from alttp_calculated_heights import CELL as CALCULATED_CELL, CalculatedHeightStore
from alttp_tile_semantic_world import CELL, SIDE, WORLD_FORMAT


REFERENCE = (181, 239)
# Coordinates below are relative to the first flat grass on the four-wall row.
# These strips include the rim and grass, not just the commonly reused wall art.
STRIPS = ((-3, 2, 6), (-2, 1, 6), (-1, 0, 6), (0, 0, 6), (1, 0, 6))
WALLS = frozenset((x, y) for y, first, last in (
    (-3, 6, 6), (-2, 5, 6), (-1, 4, 6), (0, 3, 6), (1, 4, 5))
    for x in range(first, last + 1))
EDGES = ((1, 0, range(7, 64, 8), range(0, 64, 8)),
         (-1, 0, range(0, 64, 8), range(7, 64, 8)),
         (0, 1, range(56, 64), range(8)), (0, -1, range(8), range(56, 64)))
# The editor selects high-half semantic IDs; the ROM map uses their exact
# low-half partners here. Only the exact placed IDs participate in the scan.
BANK_MARKERS = {
    'water': ('v1:4bpp:d8c51dacb39ba043', 'v1:4bpp:913d0774333ea503'),
    'rim': ('v1:4bpp:e7feca2f4e4dcd7b', 'v1:4bpp:b92ce34e395b778b'),
    'grass_lip': ('v1:4bpp:a7861c93ab461b9e', 'v1:4bpp:4268d7ec116fde1e'),
}
TOP_REFERENCE = (346, 150)
TOP_MARKER = 'v1:4bpp:6231ed813d9645ff'
MIRROR_CAP = 'v1:4bpp:e72874d8f7f650dd'


def inventory(scene):
    """Count marker-delimited rows and group consecutive rows into runs.

    Discovery only: even an exact row does not authorize placement edits.
    """
    water, rim, lip = (BANK_MARKERS[k][1] for k in ('water', 'rim', 'grass_lip'))
    # The reference's two alternating face rows; its waterline is on the
    # following row, so take the water marker from there for inventory.
    common = (scene.signature((183, 239)), scene.signature((184, 239)))
    tails = (
        tuple(scene.signature(at) for at in ((186, 238), (187, 238), (186, 240))),
        tuple(scene.signature((x, 239)) for x in range(185, 188)),
    )
    variants = [((rim, 1), *common, *tail, (water, 0)) for tail in tails]
    rows = {}
    for i, (index, _, _, flip) in enumerate(CELL.iter_unpack(scene.grid)):
        if scene.ids[index] != water or flip not in (0, 1):
            continue
        x, y = i % SIDE, i // SIDE
        step = 1-2*flip
        cells = [(x-step*d, y) for d in range(6, -1, -1)]
        actual = tuple((tile, f ^ flip) for tile, f in map(scene.signature, cells))
        if actual not in variants or scene.signature((x-6*step, y-1)) != (lip, 1 ^ flip):
            continue
        row = dict(water=(x, y), rim=cells[0], grass_lip=(x-6*step, y-1), mirrored=bool(flip),
                   variant=variants.index(actual))
        try:
            bases = [scene.geometry(at).base for at in cells]
            row['relative_bases'] = relative = [h-bases[0] for h in bases]
            row['status'] = ({(0, 0, -8, -16, -24, -32, -32): 'reference wall tiers',
                              (0, 0, 0, -8, -16, -24, -32): 'wall tiers 8 high'}.get(tuple(relative),
                                                                                       'mixed bases'))
        except ValueError as exc:
            row.update(status='unresolved', reason=str(exc))
        rows[x, y, step] = row
    runs = []
    for (x, y, step), row in rows.items():
        if (x+step, y-1, step) in rows:
            continue
        run = [row]
        while (x-step, y+1, step) in rows:
            x, y = x-step, y+1
            run.append(rows[x, y, step])
        runs.append(run)
    return dict(markers=BANK_MARKERS, row_count=len(rows), run_count=len(runs),
                row_status=dict(Counter(r['status'] for r in rows.values())), runs=runs)


@dataclass(frozen=True)
class Geometry:
    base: int
    source: str
    relief: tuple


class Scene:
    def __init__(self, profile, grid, ids, calculated):
        self.grid = grid
        self.ids = ids
        self.calculated = calculated
        self.assets = {a['tile_hash']: a for a in profile.get('assets', [])}
        self.contexts = {a['tile_hash'] for a in profile.get('tile_contexts', [])}
        self.obstacles = {m['tile_hash'] for g in profile.get('obstacle_groups', []) for m in g['members']}
        self.offsets = {(r['x'], r['y']): r['offset'] for r in profile.get('overworld_offsets', [])
                        if (r['world'], r['background']) == ('light', 1)}
        self.terrain = {(r['x'], r['y']) for r in profile.get('overworld_terrain', [])
                        if (r['world'], r['background']) == ('light', 1)}

    def signature(self, at):
        x, y = at
        if not (0 <= x < SIDE and 0 <= y < SIDE):
            return None, 0
        i, _, _, flip = CELL.unpack_from(self.grid, (y*SIDE+x)*CELL.size)
        return self.ids[i], flip

    def geometry(self, at):
        tile, flip = self.signature(at)
        a = self.assets.get(tile, {})
        if (tile in self.contexts or at in self.terrain or a.get('geometry_by_flip') or
                a.get('geometry_by_facing') or len(a.get('height', [])) != 64):
            raise ValueError(f'unsupported or missing local relief at {at}')
        if at in self.offsets:
            base, source = self.offsets[at], 'authored'
        else:
            x, y = at
            flag, base = CALCULATED_CELL.unpack_from(self.calculated, (y*SIDE+x)*CALCULATED_CELL.size) if self.calculated else (0, 0)
            if flag != 1:  # Never anchor to default zero, unreached, or conflicting calculation.
                raise ValueError(f'no unambiguous saved base at {at}')
            source = 'calculated'
        transform = (7 if flip & 1 else 0) ^ (56 if flip & 2 else 0)
        return Geometry(base, source, tuple(a['height'][i ^ transform] for i in range(64)))


def add(at, delta):
    return at[0]+delta[0], at[1]+delta[1]


def seam(a, b, edge, changes=(0, 0)):
    return [a.base+changes[0]+a.relief[i]-b.base-changes[1]-b.relief[j]
            for i, j in zip(edge[2], edge[3])]


def study(scene):
    mask = {(x, y) for y, first, last in STRIPS for x in range(first, last+1)}
    signatures = {d: scene.signature(add(REFERENCE, d)) for d in mask}
    geometry = {d: scene.geometry(add(REFERENCE, d)) for d in mask}
    anchor = geometry[0, 0]
    water = scene.geometry((191, 242))  # Flat water on the reference side of the same bank.
    water_signature = scene.signature((191, 242))
    waterline = signatures[6, 1]
    family = {signatures[d]: geometry[d].base-anchor.base for d in WALLS}
    if (set(anchor.relief) != {0} or set(water.relief) != {0} or water.base != anchor.base-32 or
            geometry[6, 1].base != water.base or len(family) != 7 or set(family.values()) != {-8, -16, -24, -32} or
            any(scene.assets[t].get('tile_role') != 'wall' or t in scene.obstacles for t, _ in family)):
        raise ValueError('reference no longer has the expected grass, wall tiers and water anchors')
    return signatures, geometry, family, water_signature, waterline


def wall_faces(scene, family, mirror_cap=None):
    remaining = [set(), set()]
    for i, (index, _, _, flip) in enumerate(CELL.iter_unpack(scene.grid)):
        if flip in (0, 1) and (scene.ids[index], 0) in family:
            remaining[flip].add((i % SIDE, i // SIDE))
        elif flip == 0 and mirror_cap and scene.ids[index] == mirror_cap:
            remaining[1].add((i % SIDE, i // SIDE))
    for flip, cells in enumerate(remaining):
        for origin in sorted(cells, key=lambda p: p[::-1]):
            if origin not in cells:
                continue
            cells.remove(origin)
            face = [origin]
            for at in face:
                for dx, dy, *_ in EDGES:
                    nb = add(at, (dx, dy))
                    if nb in cells:
                        cells.remove(nb)
                        face.append(nb)
            yield flip, origin, sorted(face, key=lambda p: p[::-1])


def connected_inventory(scene):
    """Discover bank faces without requiring the shore markers on the same row."""
    signatures, _, family, _, _ = study(scene)
    water, rim, lip = (BANK_MARKERS[k][1] for k in ('water', 'rim', 'grass_lip'))
    lip_to_wall = signatures[2, 0]  # Inner rim between the outer rim and face.
    banks = []
    rejected = Counter()
    for flip, origin, face in wall_faces(scene, family):
        step = 1-2*flip

        def contacts(at, direction, marker):
            return [nb for nb in (add(at, (step*direction, 0)), add(at, (0, direction)))
                    if scene.signature(nb) == marker]

        shore = {nb for at in face for nb in contacts(at, 1, (water, flip))}
        routes = {(at, inner, outer, grass) for at in face
                  for inner in contacts(at, -1, (lip_to_wall[0], lip_to_wall[1] ^ flip))
                  for outer in contacts(inner, -1, (rim, 1 ^ flip))
                  for grass in contacts(outer, -1, (lip, 1 ^ flip))}
        if not shore or not routes:
            rejected['water only' if shore else 'grass side only' if routes else 'neither side'] += 1
            continue
        bank = dict(origin=origin, mirrored=bool(flip), wall_cells=face, water=sorted(shore),
                    grass_routes=sorted(routes))
        try:
            ground = {scene.geometry(at).base for route in routes for at in route[1:]}
            water_bases = {scene.geometry(at).base for at in shore}
            if len(ground) != 1 or water_bases != {next(iter(ground))-32}:
                bank['status'] = 'mixed anchors'
            else:
                base = next(iter(ground))
                errors = Counter(scene.geometry(at).base-base-family[scene.signature(at)[0], 0] for at in face)
                bank['wall_tier_errors'] = dict(sorted(errors.items()))
                bank['status'] = ({(0,): 'reference wall tiers', (8,): 'wall tiers 8 high'}
                                  .get(tuple(errors), 'mixed wall tiers'))
        except ValueError as exc:
            bank.update(status='unresolved', reason=str(exc))
        banks.append(bank)
    banks.sort(key=lambda bank: bank['origin'][::-1])
    return dict(bank_count=len(banks), status_counts=dict(Counter(bank['status'] for bank in banks)),
                rejected_components=dict(rejected), banks=banks)


def connected_new_scan(scene, art, connected):
    """Fit reference tiers only on banks missed by the earlier row inventory."""
    signatures, _, family, _, waterline = study(scene)
    old_water = {row['water'] for run in art['runs'] for row in run}
    results = []
    for bank in connected['banks']:
        if old_water.intersection(bank['water']):
            continue
        result = dict(origin=bank['origin'], water=bank['water'], mirrored=bank['mirrored'],
                      wall_count=len(bank['wall_cells']))
        try:
            edits, joins = fit_connected_bank(scene, bank, family, signatures[2, 0], waterline)
            results.append(dict(result, status='candidate' if edits else 'already aligned', edits=edits, joins=joins))
        except ValueError as exc:
            results.append(dict(result, status='skipped', reason=str(exc)))
    return results


def fit_connected_bank(scene, bank, family, rim, waterline, *, top_limit=1, cap=None, cap_limit=1):
    if bank['status'] not in ('reference wall tiers', 'wall tiers 8 high', 'mixed wall tiers'):
        raise ValueError('inconsistent or unresolved anchors')
    ground = scene.geometry(bank['grass_routes'][0][-1]).base
    flip = int(bank['mirrored'])
    geometry = {at: scene.geometry(at) for at in bank['wall_cells']}
    deltas = {at: ground+family[scene.signature(at)[0], 0]-g.base for at, g in geometry.items()}
    if any(delta not in ({0, -8, -16} if scene.signature(at)[0] != cap else {0, -16})
           for at, delta in deltas.items()):
        raise ValueError('wall corrections outside supported tier range')
    if any(delta and ((182 <= x <= 187 and 222 <= y <= 240) or (214 <= x <= 297 and 192 <= y <= 281))
           for (x, y), delta in deltas.items()):
        raise ValueError('edits intersect the hand-authored reference or Castle cells')
    joins = []
    for at, a in geometry.items():
        for edge in EDGES:
            nb = add(at, edge[:2])
            if nb in geometry and at > nb:
                continue
            try:
                b = geometry[nb] if nb in geometry else scene.geometry(nb)
            except ValueError as exc:
                joins.append(dict(wall=at, neighbor=nb, kind='unmeasured', reason=str(exc)))
                continue
            tile, flags = scene.signature(nb)
            signature = tile, flags ^ flip
            before = seam(a, b, edge)
            after = seam(a, b, edge, (deltas[at], deltas.get(nb, 0)))
            kind, limit = 'transition', None
            cap_join = cap is not None and cap in (tile, scene.signature(at)[0])
            if nb in geometry:
                kind, limit = 'internal', cap_limit if cap_join else 1
            elif signature == rim and b.base == ground:
                kind, limit = 'rim', 12 if cap_join else top_limit
            elif signature == waterline and b.base == ground-32:
                kind, limit = 'waterline', 3
            elif max(map(abs, before)) <= 1 and not cap_join:
                limit = 3  # Do not split a previously continuous perimeter join.
            if limit is not None and max(map(abs, after)) > limit:
                raise ValueError(f'{kind} edge at {at}/{nb} fails the seam check')
            joins.append(dict(wall=at, neighbor=nb, kind=kind, before=before, after=after))
    if not {'rim', 'waterline'} <= {j['kind'] for j in joins}:
        raise ValueError('missing measured rim or waterline edge')
    return [dict(x=x, y=y, before=g.base, after=g.base+deltas[x, y], source=g.source)
            for (x, y), g in geometry.items() if deltas[x, y]], joins


def top_marker_scan(scene):
    """Transfer the verified top-marker bank, including its distinct mirrored cap."""
    _, _, original, _, waterline = study(scene)
    if scene.signature(TOP_REFERENCE) != (TOP_MARKER, 1):
        raise ValueError('top marker missing at the authored reference')
    datum = scene.geometry(TOP_REFERENCE).base
    family = {}
    for dx, dy in ((1, 0), (0, 1), (1, 1), (0, 2), (1, 2), (2, 2), (0, 3), (1, 3), (0, 4)):
        at = add(TOP_REFERENCE, (dx, dy))
        sig = scene.signature(at)
        tier = scene.geometry(at).base - datum
        if original.get(sig) != tier:
            raise ValueError(f'top-marker reference tier does not agree with the wall family at {at}')
        family[sig] = tier
    if family != original:
        raise ValueError('incomplete wall tier coverage in the authored reference')
    ref_water = add(TOP_REFERENCE, (3, 2))
    if scene.signature(ref_water) != waterline or scene.geometry(ref_water).base != datum-32:
        raise ValueError('water anchor no longer matches the authored reference')
    if scene.assets.get(MIRROR_CAP, {}).get('tile_role') != 'wall' or MIRROR_CAP in scene.obstacles:
        raise ValueError('mirrored cap is not a standalone wall asset')
    # The mirrored art substitutes a single taller cap for the normal shallow
    # top tier. At -16 its edges to the fitted lower tiers are within 7 units,
    # and it improves the contact with the flat top marker.
    tiers = dict(family)
    tiers[MIRROR_CAP, 0] = -16
    results = []
    for flip, origin, face in wall_faces(scene, family, MIRROR_CAP):
        step = 1-2*flip
        top = sorted({nb for x, y in face for nb in ((x-step, y), (x, y-1))
                      if scene.signature(nb) == (TOP_MARKER, 1 ^ flip)})
        if not top:
            continue
        shore = sorted({nb for x, y in face for nb in ((x+step, y), (x, y+1))
                        if scene.signature(nb) == (waterline[0], waterline[1] ^ flip)})
        if not shore:
            continue
        result = dict(origin=origin, top=top, water=shore, mirrored=bool(flip), wall_count=len(face))
        if TOP_REFERENCE in top:
            results.append(dict(result, status='authored reference'))
            continue
        try:
            ground = {scene.geometry(at).base for at in top}
            if len(ground) != 1 or {scene.geometry(at).base for at in shore} != {next(iter(ground))-32}:
                raise ValueError('top and water anchors do not agree')
            if any(any(scene.geometry(at).relief) for at in top):
                raise ValueError('top markers must be flat')
            bank = dict(result, grass_routes=[(top[0],)], wall_cells=face, status='mixed wall tiers')
            edits, joins = fit_connected_bank(scene, bank, tiers, (TOP_MARKER, 1), waterline,
                                             top_limit=6, cap=MIRROR_CAP, cap_limit=7)
            results.append(dict(result, status='candidate' if edits else 'already aligned', edits=edits, joins=joins))
        except ValueError as exc:
            results.append(dict(result, status='skipped', reason=str(exc)))
    return results


def propose(scene, origin, reference):
    signatures, geometry, family, water, waterline = reference
    # These two lower steps touch the same shoreline art, followed by flat water.
    contacts = ((8, -1), (7, 0), (6, 1))
    if (any(scene.signature(add(origin, d)) != waterline for d in contacts) or
            scene.signature(add(origin, (10, 0))) != water):
        raise ValueError('same wall pattern, but water contact/flat-water signature differs')
    cells = {d: scene.geometry(add(origin, d)) for d in signatures.keys() | set(contacts) | {(10, 0)}}
    ground = cells[0, 0].base
    datum = ground-geometry[0, 0].base
    if any(cells[d].base != geometry[d].base+datum for d in signatures.keys()-WALLS) or any(
            cells[d].base != ground-32 for d in (*contacts, (10, 0))):
        raise ValueError('grass/rim or water bases do not agree with the reference')
    shifts = {cells[d].base-(geometry[d].base+datum) for d in WALLS}
    if shifts == {0}:
        return [], []
    if shifts != {8}:
        raise ValueError('wall tiers are not uniformly one 8-unit step too high')

    # Carry the correction across the immediately connected wall variants too:
    # cutting a currently continuous wall-to-wall seam would introduce a step.
    patch = {add(origin, d) for d in WALLS}
    queue = sorted(patch)
    while queue:
        at = queue.pop()
        for edge in EDGES:
            nb = add(at, edge[:2])
            signature = scene.signature(nb)
            if nb in patch or signature not in family:
                continue
            a, b = scene.geometry(at), scene.geometry(nb)
            if max(map(abs, seam(a, b, edge))) <= 1:
                if b.base != ground+family[signature]+8 or len(patch) >= 24:
                    raise ValueError('continuous wall extends beyond the supported tier/patch')
                patch.add(nb)
                queue.append(nb)
    if any(182 <= x <= 187 and 222 <= y <= 240 for x, y in patch):
        raise ValueError('patch intersects the hand-authored reference')
    if any(214 <= x <= 297 and 192 <= y <= 281 for x, y in patch):
        raise ValueError('patch intersects protected Castle cells')

    joins = []
    for at in sorted(patch, key=lambda p: p[::-1]):
        a = scene.geometry(at)
        for edge in EDGES:
            nb = add(at, edge[:2])
            if nb in patch:
                continue
            try:
                b = scene.geometry(nb)
            except ValueError:
                continue
            before = seam(a, b, edge)
            after = seam(a, b, edge, (-8, 0))
            kind = 'transition'
            if scene.signature(nb) == waterline and b.base == ground-32:
                kind, limit = 'waterline', 3
            elif scene.signature(nb) == signatures[2, 0] and b.base == ground:
                kind, limit = 'rim', 1
            if kind != 'transition' and max(map(abs, after)) > limit:
                raise ValueError(f'{kind} edge at {at}/{nb} does not reproduce reference contact')
            joins.append(dict(wall=at, neighbor=nb, kind=kind, before=before, after=after))
    if not {'rim', 'waterline'} <= {j['kind'] for j in joins}:
        raise ValueError('missing measured rim or waterline edge')
    edits = [dict(x=x, y=y, before=scene.geometry((x, y)).base, after=scene.geometry((x, y)).base-8,
                  source=scene.geometry((x, y)).source) for x, y in sorted(patch, key=lambda p: p[::-1])]
    return edits, joins


def scan(scene):
    reference = study(scene)
    signatures = reference[0]
    # Test the relatively distinctive center wall first, then the rest of the stencil.
    ordered = [(6, 0), *sorted(signatures.keys()-{(6, 0)})]
    results = []
    for y in range(3, SIDE-1):
        for x in range(SIDE-10):
            at = x, y
            if at == REFERENCE or not all(scene.signature(add(at, d)) == signatures[d] for d in ordered):
                continue
            try:
                edits, joins = propose(scene, at, reference)
                results.append(dict(origin=at, status='candidate' if edits else 'already aligned', edits=edits, joins=joins))
            except ValueError as exc:
                results.append(dict(origin=at, status='skipped', reason=str(exc)))
    counts = Counter((e['x'], e['y']) for r in results for e in r.get('edits', []))
    for r in results:
        if any(counts[e['x'], e['y']] > 1 for e in r.get('edits', [])):
            r.update(status='skipped', reason='overlapping candidates', edits=[])
    return results


def marker_scan(scene, art):
    signatures, _, family, _, _ = study(scene)
    results = []
    for run in art['runs']:
        result = dict(origin=run[0]['water'], mirrored=run[0]['mirrored'], rows=len(run))
        states = {row['status'] for row in run}
        if states == {'reference wall tiers'}:
            results.append(dict(result, status='already aligned'))
        elif states != {'wall tiers 8 high'}:
            results.append(dict(result, status='skipped', reason='wall tiers are mixed or unresolved'))
        else:
            try:
                edits, joins = propose_marker_run(scene, run, family, signatures[2, 0])
                results.append(dict(result, status='candidate', edits=edits, joins=joins))
            except ValueError as exc:
                results.append(dict(result, status='skipped', reason=str(exc)))
    counts = Counter((e['x'], e['y']) for r in results for e in r.get('edits', []))
    for r in results:
        if any(counts[e['x'], e['y']] > 1 for e in r.get('edits', [])):
            r.update(status='skipped', reason='overlapping candidates', edits=[])
    return results


def propose_marker_run(scene, run, family, rim):
    flip = int(run[0]['mirrored'])
    step = 1-2*flip
    def normalize(at):
        tile, flags = scene.signature(at)
        return tile, flags ^ flip

    ground = scene.geometry(run[0]['rim']).base
    water = (BANK_MARKERS['water'][1], 0)
    patch = set()
    for row in run:
        if (any(scene.geometry(row[k]).base != ground for k in ('rim', 'grass_lip')) or
                scene.geometry(row['water']).base != ground-32):
            raise ValueError('inconsistent rim, grass lip or water datum')
        patch.update(add(row['rim'], (step*d, 0)) for d in range(2, 6))
    # Water markers can disappear where the same face continues into a cap.
    # Follow only measured continuous edges on the same tier family. Bound
    # total growth rather than distance from a marker row to allow long caps.
    max_cells = 2*len(patch)+8
    queue = sorted(patch)
    while queue:
        at = queue.pop()
        a = scene.geometry(at)
        expected = family.get(normalize(at))
        if expected is None or a.base != ground+expected+8:
            raise ValueError(f'wall cell {at} does not match a reference tier')
        for edge in EDGES:
            nb = add(at, edge[:2])
            if nb in patch or normalize(nb) not in family:
                continue
            b = scene.geometry(nb)
            if max(map(abs, seam(a, b, edge))) <= 1:
                if len(patch) >= max_cells:
                    raise ValueError(f'continuous wall extends beyond the supported bank size at {nb}')
                patch.add(nb)
                queue.append(nb)

    if any((182 <= x <= 187 and 222 <= y <= 240) or (214 <= x <= 297 and 192 <= y <= 281) for x, y in patch):
        raise ValueError('patch intersects the reference or protected Castle cells')
    joins = []
    for at in sorted(patch, key=lambda p: p[::-1]):
        a = scene.geometry(at)
        for edge in EDGES:
            nb = add(at, edge[:2])
            if nb in patch:
                continue
            try:
                b = scene.geometry(nb)
            except ValueError as exc:
                joins.append(dict(wall=at, neighbor=nb, kind='unmeasured', reason=str(exc)))
                continue
            before, after = seam(a, b, edge), seam(a, b, edge, (-8, 0))
            kind = 'transition'
            if normalize(nb) == rim and b.base == ground:
                kind, limit = 'rim', 1
            elif normalize(nb) == water and b.base == ground-32:
                kind, limit = 'waterline', 3
            if kind != 'transition' and max(map(abs, after)) > limit:
                raise ValueError(f'{kind} edge at {at}/{nb} does not reproduce reference contact')
            joins.append(dict(wall=at, neighbor=nb, kind=kind, before=before, after=after))
    if not {'rim', 'waterline'} <= {j['kind'] for j in joins}:
        raise ValueError('missing measured rim or waterline edge')
    edits = [dict(x=x, y=y, before=g.base, after=g.base-8, source=g.source)
             for x, y in sorted(patch, key=lambda p: p[::-1]) for g in [scene.geometry((x, y))]]
    return edits, joins


def rewrite(text, profile, edits):
    offsets = {(e['x'], e['y']): e['after'] for e in edits}
    if len(offsets) != len(edits) or any(not -32767 <= h <= 32767 for h in offsets.values()):
        raise ValueError('duplicate coordinates or out-of-range offsets')
    rows = profile.get('overworld_offsets', [])
    remaining = offsets.copy()
    by_row = iter(rows)

    def change(match):
        r = next(by_row)
        at = r['x'], r['y']
        if (r['world'], r['background']) != ('light', 1) or at not in remaining:
            return match[0]
        return re.sub(r'(?m)^(offset\s*=\s*)[+-]?\d+', lambda m: m[1]+str(remaining.pop(at)), match[0], count=1)

    result = re.sub(r'(?ms)^\[\[overworld_offsets\]\][^\n]*\n.*?(?=^\[|\Z)', change, text)
    for (x, y), h in remaining.items():
        result += f'\n[[overworld_offsets]]\nworld = "light"\nbackground = 1\nx = {x}\ny = {y}\noffset = {h}\n'
    expected = [dict(r, offset=offsets[r['x'], r['y']]) if
                (r['world'], r['background']) == ('light', 1) and (r['x'], r['y']) in offsets else r for r in rows]
    expected.extend(dict(world='light', background=1, x=x, y=y, offset=h) for (x, y), h in remaining.items())
    if tomllib.loads(result) != dict(profile, overworld_offsets=expected):
        raise ValueError('rewrite changed data outside the selected offsets')
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ('source', 'world-cache'):
        parser.add_argument('--'+key, type=Path, required=True)
    parser.add_argument('--output', type=Path, help='write a NEW profile; omit to scan without writing')
    parser.add_argument('--target', type=int, nargs=2, metavar=('X', 'Y'), help='first flat grass on the four-wall row')
    parser.add_argument('--all-matches', action='store_true', help='explicitly select every candidate for a separate review')
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument('--marker-runs', action='store_true', help='use the broader bank inventory, including mirrored runs')
    modes.add_argument('--connected-inventory', action='store_true', help='report marker-linked wall faces without writing offsets')
    modes.add_argument('--connected-new', action='store_true', help='fit reference tiers only on banks missed by the marker-row scan')
    modes.add_argument('--top-marker', action='store_true', help='transfer the top-marker shoreline verified at (346, 150)')
    args = parser.parse_args()
    if args.connected_inventory and (args.output or args.target or args.all_matches or args.marker_runs):
        parser.error('--connected-inventory is a standalone read-only scan')
    if args.output and bool(args.target) == args.all_matches:
        parser.error('--output requires exactly one of --target or --all-matches')
    text = args.source.read_bytes().decode()
    profile = tomllib.loads(text)
    if profile.get('overworld_placement', {}).get('mode') != 'authored_overworld_offsets':
        raise ValueError('profile does not enable authored overworld offsets')
    rom = profile['game']['rom_sha256']
    info = json.loads((args.world_cache/'manifest.json').read_text())
    grid = (args.world_cache/'light.bin').read_bytes()
    digest = hashlib.sha256(grid).hexdigest()
    if ((info['format'], info['rom_sha256'], info['size'], info['record_bytes']) != (WORLD_FORMAT, rom, SIDE, CELL.size)
            or len(grid) != SIDE*SIDE*CELL.size or info['files']['light.bin'] != digest):
        raise ValueError('Light World grid does not match the cache manifest/profile ROM')
    calc_path = Path(str(args.source)+'.calculated-heights.bin')
    # Use the editor's sidecar validator and keep the original bytes for output.
    class RomBinding:
        rom_sha256 = rom
    header, calc = CalculatedHeightStore(RomBinding(), None)._read(calc_path)
    scene = Scene(profile, grid, info['content_ids'], calc)
    if args.connected_inventory:
        print(json.dumps(dict(source=str(args.source), source_sha256=hashlib.sha256(text.encode()).hexdigest(),
                              grid_sha256=digest, markers=BANK_MARKERS, **connected_inventory(scene)), indent=2))
        return
    art = inventory(scene)
    if args.top_marker:
        results = top_marker_scan(scene)
    elif args.connected_new:
        results = connected_new_scan(scene, art, connected_inventory(scene))
    else:
        results = marker_scan(scene, art) if args.marker_runs else scan(scene)
    selected = [r for r in results if r['status'] == 'candidate' and
                (args.all_matches or tuple(args.target or ()) == r['origin'])]
    report = dict(source=str(args.source), source_sha256=hashlib.sha256(text.encode()).hexdigest(),
                  grid_sha256=digest, reference=TOP_REFERENCE if args.top_marker else REFERENCE,
                  inventory=art, marker_runs=args.marker_runs, top_marker=args.top_marker,
                  connected_new=args.connected_new,
                  matches=results, selected=[r['origin'] for r in selected])
    if args.output:
        if not selected:
            parser.error('no eligible candidate selected; run without --output to see scan results')
        output = args.output
        exports = {output: rewrite(text, profile, [e for r in selected for e in r['edits']]).encode()}
        if calc is not None:
            exports[Path(str(output)+'.calculated-heights.bin')] = header+calc
        weights = Path(str(args.source)+'.height-weights.json')
        if weights.exists():
            data = json.loads(weights.read_text())
            if data['binding']['rom_sha256'] != rom:
                raise ValueError('weight sidecar ROM does not match profile')
            data['binding']['profile_path'] = str(output.resolve())
            exports[Path(str(output)+'.height-weights.json')] = (json.dumps(data, indent=2, sort_keys=True)+'\n').encode()
        report['output_sha256'] = hashlib.sha256(exports[output]).hexdigest()
        exports[Path(str(output)+'.report.json')] = (json.dumps(report, indent=2)+'\n').encode()
        if any(p.exists() or p.is_symlink() for p in exports):
            parser.error('output or sidecar already exists; choose a new path')
        output.parent.mkdir(parents=True, exist_ok=True)
        for path, data in exports.items():
            with path.open('xb') as target:
                target.write(data)
        print(f'{output}: {sum(len(r["edits"]) for r in selected)} wall offsets in {len(selected)} bank(s)')
    else:
        print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
