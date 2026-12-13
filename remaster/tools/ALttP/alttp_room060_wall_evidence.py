#!/usr/bin/env python3
"""Read-only placement/seam evidence inventory; never supplies height guesses."""
import argparse
import json
from pathlib import Path
import tomllib
import sqlite3
from alttp_room_geometry import RoomSnapshot, RoomProvenance

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--snapshot', type=Path, required=True)
    p.add_argument('--provenance', type=Path, required=True)
    p.add_argument('--profile', type=Path, required=True)
    p.add_argument('--solution', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    p.add_argument('--atlas', type=Path, required=True)
    a = p.parse_args()
    s = RoomSnapshot.read(a.snapshot)
    provenance = RoomProvenance.read(a.provenance, s)
    profile = tomllib.loads(a.profile.read_text())
    assets = {v['tile_hash']: v for v in profile['assets']}
    walls = set(profile['asset_groups']['wall_faces']['tile_hashes'])
    solution = json.loads(a.solution.read_text())
    with sqlite3.connect(f'file:{a.atlas}?mode=ro', uri=True) as connection:
        rom = connection.execute("SELECT value FROM run_info WHERE key='rom_sha256'").fetchone()
        if not rom or rom[0] != profile['game']['rom_sha256']:
            raise ValueError('ROM atlas/profile mismatch')
        objects = [json.loads(r[0]) for r in connection.execute(
            "SELECT data_json FROM world_record WHERE kind IN ('dungeon_objects','dungeon_default_objects')")]
    for obj in provenance.objects:
        candidates = [v for v in objects if v['ordinal'] == obj['ordinal'] and
                      ((obj['phase'] == 0 and v.get('layout_id') == 0) or
                       (obj['phase'] > 0 and v.get('room_id') == s.room and v.get('layer') == obj['phase']))]
        # Verify raw bytes, not merely a matching ordinal/layout guess.
        candidates = [v for v in candidates if (v['raw_a'] | v['raw_b'] << 8) == obj['raw']]
        obj['atlas_candidates'] = candidates
    attrs = Path(str(a.snapshot)+'.attr').read_bytes()[10:]
    records = []
    for c in s.cells[1]:
        if c.tile_hash not in walls:
            continue
        v = assets[c.tile_hash]
        canonical = v['height']
        h = [canonical[(7-y if c.vflip else y)*8+(7-x if c.hflip else x)] for y in range(8) for x in range(8)]
        owner = provenance.owner(1,c.x,c.y)
        rec = dict(x=c.x,y=c.y,tile_hash=c.tile_hash,word=c.word,writer=owner,
                   object=provenance.objects[owner-1] if 0 < owner <= len(provenance.objects) else None,
                   attributes=[attrs[p*4096+c.y*64+c.x] for p in range(2)],
                   height_rows=[h[y*8:y*8+8] for y in range(8)],
                   normal_xyz=v.get('normal_xyz'), neighbors=[])
        for dx,dy in ((1,0),(0,1),(-1,0),(0,-1)):
            x,y=c.x+dx,c.y+dy
            if not (0<=x<64 and 0<=y<64): continue
            n=s.cell(1,x,y)
            av=assets.get(n.tile_hash,{})
            nh=av.get('height')
            if nh is None: continue
            get=lambda xx,yy: nh[(7-yy if n.vflip else yy)*8+(7-xx if n.hflip else xx)]
            edge=[h[(7 if dy>0 else 0 if dy else k)*8+(7 if dx>0 else 0 if dx else k)] for k in range(8)]
            other=[get(0 if dx>0 else 7 if dx else k,0 if dy>0 else 7 if dy else k) for k in range(8)]
            rec['neighbors'].append(dict(x=x,y=y,tile_hash=n.tile_hash,writer=provenance.owner(1,x,y),edge=edge,other_edge=other,differences=[u-v for u,v in zip(edge,other)]))
        records.append(rec)
    a.output.write_text(json.dumps(dict(room=s.room,objects=provenance.objects,wall_placements=records,issues=solution['geometry_component_issues'],issue_placements=solution['issue_placements']),indent=2)+'\n')

if __name__=='__main__': main()
