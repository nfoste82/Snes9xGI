#!/usr/bin/env python3
"""Compile approved Light World north-wall placements from a live editor snapshot.

Only the generated .north-wall-ramps layer is written; pass --output explicitly.
The calculated sidecar is used as existing placement evidence, not regenerated.
"""
import argparse
import base64
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct


def compile_ramps(manifest, catalog, grid, offsets, calculated):
    ids = manifest['content_ids']
    catalog = {t['content_id']: t for t in catalog['tiles']}
    annotations = []
    for id in ids:
        tile = catalog.get(id, {})
        tile = next((catalog[a] for a in tile.get('aliases', ())
                     if a in catalog and not catalog[a].get('low_variant')), tile)
        annotations.append(tile.get('annotation') or {})
    w = 512
    if len(grid) != w*w*8 or len(calculated) != 2*w*w*3:
        raise ValueError('Expected full Light World grid and calculated layer')
    cells = [(ids[k], annotations[k], flip) for k, flip in struct.iter_unpack('<I3xB', grid)]
    pins = {int(y)*w+int(x): h for key, h in offsets['offsets'].items()
            for world, x, y in [key.split(':')] if world == 'light'}

    def saved(i):
        flag, height = struct.unpack_from('<Bh', calculated, 3*i)
        return pins.get(i, height if flag in (1, 2) else None)

    def wall(i):
        _, a, flip = cells[i]
        return (a.get('role') == 'wall' and a.get('normals') == ['north'] and
                not a.get('context_dependent') and not flip & 2)

    def ground(i):
        _, a, _ = cells[i]
        return a.get('role') == 'floor' and not a.get('context_dependent')

    def art(i):
        return cells[i][0].removeprefix('v1:4bpp:')

    def facing(i, normal, flip):
        _, a, f = cells[i]
        return (a.get('role') == 'wall' and a.get('normals') == [normal] and
                not a.get('context_dependent') and f == flip)

    def plateau(i):
        return ground(i) and art(i) == 'e2feef1e682d8ac0'

    def standard_column(i):
        return (wall(i) and wall(i+w) and wall(i+2*w) and plateau(i+3*w) and
                art(i) in ('412326bd8a38e2e5', 'b9de4310e8207ed5') and
                art(i+w) in ('e637c1c99bcd2d65', '6bf486568c0399ca') and
                art(i+2*w) == 'b5feff4c50e80514')

    def pinned_foliage_contact(i):
        foot = i-w
        return (standard_column(i) and foot in pins and cells[foot][1].get('role') == 'obstacle' and
                not cells[foot][1].get('context_dependent') and cells[foot][2] <= 1 and
                art(foot) in ('a7320c2f2656375e', 'fa04bb784cb34373'))

    # The preview recognizes these foliage-covered feet as part of the same
    # straight bank only when a complete neighboring column meets grass.
    # Require agreeing authored lower contacts throughout the covered span;
    # a stale calculated upper base cannot supply the datum for this case.
    covered_bases = {}
    grass_contacts = set()
    for y in range(1, w-3):
        for x in range(w):
            i = y*w+x
            if not standard_column(i) or art(i-w) != '8b4910f87dcaa021' or not ground(i-w) or i-w not in pins:
                continue
            for d in (-1, 1):
                j = i+d
                while j//w == y and pinned_foliage_contact(j) and pins[j-w] == pins[i-w]:
                    covered_bases[j] = pins[i-w]
                    j += d
                if j != i+d:
                    grass_contacts.add(i)
    for i in grass_contacts:
        covered_bases[i] = pins[i-w]

    # Match the preview's raised strip. Its straight face already meets the
    # inland floor at the normal rate; the two side crests are not missing
    # feet from which to infer a stretched wall.
    normal_rate_ends = set()
    for y in range(1, w-3):
        for x in range(2, w-2):
            i = y*w+x
            if (not plateau(i-w) or not standard_column(i) or not standard_column(i-1) or
                    art(i-w-1) != '007992cecbf383de' or not facing(i-w-1, 'west', 0)):
                continue
            j = i+1
            while j%w and standard_column(j) and plateau(j-w):
                j += 1
            if (j//w != y or j%w >= w-1 or not standard_column(j) or
                    art(j-w) != '243048c6e737fd58' or not facing(j-w, 'east', 0)):
                continue
            if all(facing(k+d*w, 'north_east', flip)
                   for k, flip in ((i-2, 1), (j+1, 0)) for d in range(3)):
                normal_rate_ends.update(range(i-1, j+1))

    rows, counts = {}, Counter()
    complete = {}
    short = []

    def put(i, base3, rise, label):
        row = (i % w, i // w, cells[i][0], cells[i][2], base3, rise, label,
               pins.get(i, 'none'))
        if i in rows and rows[i] != row:
            raise ValueError(f'Overlapping north wall placements at {row[:2]}')
        rows[i] = row
        if i in pins and pins[i]*3 != base3 and rise >= 0:
            counts['wall_pin_overrides' if rise else 'contact_pin_disagreements'] += 1

    for y in range(1, w-2):
        for x in range(w):
            i = y*w+x
            if wall(i-w) or not wall(i) or not wall(i+w):
                continue
            n = 3 if wall(i+2*w) else 2
            if y+n >= w or wall(i+n*w):
                continue
            foot, crest = i-w, i+n*w
            if n == 2:
                # Only decorate complete ramp assemblies. Do not change their bases.
                if (art(i) not in ('412326bd8a38e2e5', 'b9de4310e8207ed5', '2fd949479cbccda8') or
                        art(i+w) != 'b5feff4c50e80514' or not ground(foot) or not ground(crest)):
                    continue
                counts['short_columns'] += 1
                # Dynamic editor labels use the current base (+16 on the crest row).
                put(i+w, 0, -16, 16)
                short.append(i+w)
                continue
            if (art(i) not in ('412326bd8a38e2e5', 'b9de4310e8207ed5', '2fd949479cbccda8') or
                    art(i+w) not in ('e637c1c99bcd2d65', '6bf486568c0399ca') or
                    art(i+2*w) != 'b5feff4c50e80514'):
                counts['unknown_assembly'] += 1
                continue
            counts['three_row_columns'] += 1
            if i in normal_rate_ends:
                counts['normal_rate_ends'] += 1
                continue
            # The already-published crest is the datum if the foot is hidden.
            # For visible ground (including water), use its existing height.
            # A known shelf may corroborate the crest but never replace visible ground.
            lower, upper = saved(foot), saved(crest)
            if i in covered_bases:
                base = covered_bases[i]
                if any(j in pins and 3*pins[j] != 3*base+64*row
                       for row, j in enumerate((i, i+w, i+2*w))):
                    counts['contact_pin_disagreements'] += 1
                    continue
            elif ground(foot) and lower is not None:
                base = lower
                if upper is not None and upper not in (base+48, base+64):
                    counts['ground_crest_disagreements'] += 1
                    continue
            elif upper is not None and ground(crest):
                base = upper-64
                if art(foot) == 'ac442a5e11290261' and lower is not None and upper != lower+64:
                    counts['shelf_crest_disagreements'] += 1
                    continue
            else:
                # A clipped/covered rim can agree with the same column's verified shelf.
                if art(foot) != 'ac442a5e11290261' or lower is None or upper != lower+64:
                    counts['missing_contacts'] += 1
                    continue
                base = lower
            if abs(base) > 32703 or crest in pins and pins[crest] != base+64:
                counts['contact_pin_disagreements'] += 1
                continue
            for j in range(3):
                put(i+j*w, base*3+j*64, 64, base+j*32)
            if ground(crest):
                put(crest, (base+64)*3, 0, base+64)
            counts['published_columns'] += 1
            complete[i] = base

    # At a recessed end the diagonal return replaces the foot of one
    # column and the foot and body of the next. Verify the shelf, shoulder,
    # and cap sequence against an already approved full-height column.
    for i, base in complete.items():
        if i < 2*w or not standard_column(i) or art(i-w) != 'ac442a5e11290261':
            continue
        foot = i-2*w
        if not ground(foot) or art(foot) != '59b4550f7d1390a3' or saved(foot) != base:
            continue
        for d in (-1, 1):
            if not 0 <= i%w+3*d < w:
                continue
            inner, outer = i+d, i+2*d
            f = int(d == 1)
            diagonal = ((inner-w, 'c3a30a166bdae080'), (inner, '9b5793fdc96350de'),
                        (outer, '9a89aeddb7be8cba'), (outer+w, '598d3b16f5a16c5f'),
                        (i+3*d+w, 'ced284ea84bcb160'))
            if not all(art(j) == tile and facing(j, 'north_east', f) for j, tile in diagonal):
                continue
            if not (wall(inner+w) and art(inner+w) in ('e637c1c99bcd2d65', '6bf486568c0399ca') and
                    all(wall(j+2*w) and art(j+2*w) == 'b5feff4c50e80514' and
                        plateau(j+3*w) and saved(j+3*w) == base+64 for j in (inner, outer))):
                continue
            # The inner suffix has the same fractional bases as the intact
            # ramp. The outer cap is one *nominal* tile below the landing.
            suffix = ((inner+w, 64, 64, 32), (inner+2*w, 128, 64, 64), (outer+2*w, 144, 0, 64))
            if any(j in pins for j, *_ in suffix):
                counts['clipped_end_authored_pins'] += 1
                continue
            for j, delta, rise, label in suffix:
                put(j, base*3+delta, rise, base+label)
            counts['published_clipped_ends'] += 1

    # Short banks can end in a lone cardinal cap with a diagonal in the
    # foot slot. A matching contour and landing certify the cap, but the
    # diagonal wall's saved height is never used to set its base.
    short_ends = {}
    for i in short:
        lower, upper = saved(i-2*w), saved(i+w)
        if lower is None or upper != lower+32:
            continue
        for d in (-1, 1):
            if not 0 <= i%w+d < w:
                continue
            j = i+d
            if j in rows or not wall(j) or art(j) != 'b5feff4c50e80514':
                continue
            f = int(d == 1)
            if not (facing(j-w, 'north_east', f) and art(j-w) in ('7a0f2426248a0c4d', '0b1ce67e241f42cf') and
                    facing(j-2*w, 'north_east', f) and art(j-2*w) in ('413d14c7a8246310', '3135d1216d41e1a3')):
                continue
            if not ground(j+w) or saved(j+w) != upper:
                counts['short_end_landing_disagreements'] += 1
                continue
            if j in pins:
                counts['short_end_authored_pins'] += 1
                continue
            short_ends.setdefault(j, set()).add(upper)
    for j, heights in short_ends.items():
        if len(heights) != 1:
            counts['short_end_disagreements'] += 1
            continue
        upper, = heights
        put(j, (upper-16)*3, 0, upper)
        counts['published_short_ends'] += 1

    # The opposite taper also occurs: a diagonal return replaces the crest
    # first, leaving a foot and a north-facing splice, then just a foot.
    # Use the continuous lower shelf and the inner column's landing as
    # contacts. The diagonal tiles certify the taper but supply no heights.
    prefixes = {}
    for i, base in complete.items():
        if i < 2*w or not standard_column(i):
            continue
        for d in (-1, 1):
            if not 0 <= i%w+3*d < w:
                continue
            inner, outer = i+d, i+2*d
            f = int(d == -1)
            if not all(art(j-w) == 'ac442a5e11290261' and cells[j-w][1].get('role') == 'obstacle' and
                       saved(j-w) in (None, base) and ground(j-2*w) and
                       art(j-2*w) == '59b4550f7d1390a3' and saved(j-2*w) == base
                       for j in (i, inner, outer)):
                continue
            if not all(wall(j) and art(j) in ('412326bd8a38e2e5', 'b9de4310e8207ed5') for j in (inner, outer)):
                continue
            if not (facing(inner+w, 'north', f) and art(inner+w) == '3a37cd12d9e22dff' and
                    facing(inner+2*w, 'north_east', f) and art(inner+2*w) == 'ced284ea84bcb160' and
                    ground(inner+3*w) and art(inner+3*w) == ('25aad320871faf37' if f else '2cc57778466aeb43') and
                    saved(inner+3*w) == base+64):
                continue
            if not all(facing(j, 'north_east', f) and art(j) == tile for j, tile in (
                    (outer+w, 'ad64dab80ecb8749'), (outer+2*w, '7a0f2426248a0c4d'),
                    (outer+3*w, 'ced284ea84bcb160'), (i+3*d, '413d14c7a8246310'))):
                continue
            if any(j in pins for j in (inner, inner+w, outer)):
                counts['clipped_prefix_authored_pins'] += 1
                continue
            for j, tier in ((inner, 0), (inner+w, 1), (outer, 0)):
                prefixes.setdefault(j, set()).add((base, tier))
    for j, choices in prefixes.items():
        if j in rows or len(choices) != 1:
            counts['clipped_prefix_disagreements'] += 1
            continue
        (base, tier), = choices
        put(j, base*3+tier*64, 64, base+tier*32)
        counts['published_clipped_prefix_tiles'] += 1
    return rows, counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('snapshot', type=Path, help='directory of live-{world,catalog,height-offsets,calculated-heights}.json and live-light.bin')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    def load(name):
        return json.loads((args.snapshot / f'live-{name}.json').read_text())
    manifest, catalog = load('world'), load('catalog')
    if manifest['rom_sha256'] != catalog['rom_sha256']:
        raise ValueError('Snapshot ROM mismatch')
    grid = (args.snapshot / 'live-light.bin').read_bytes()
    if hashlib.sha256(grid).hexdigest() != manifest['files']['light.bin']:
        raise ValueError('Snapshot placement grid does not match its manifest')
    offsets = load('height-offsets')
    if not offsets['enabled']:
        raise ValueError('Snapshot does not enable overworld placement offsets')
    rows, counts = compile_ramps(manifest, catalog, grid, offsets,
                                base64.b64decode(load('calculated-heights')['cells']))
    with args.output.open('w') as f:
        print('ALTPNW1', manifest['rom_sha256'], file=f)
        for i in sorted(rows):
            print(*rows[i], file=f)
    print(json.dumps(counts, sort_keys=True))


if __name__ == '__main__':
    main()
