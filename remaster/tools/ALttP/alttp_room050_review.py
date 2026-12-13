"""Own room050 evidence inventory; no source mutation or approval shortcuts."""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
from alttp_collision_reachability import doorway_graph, body_cells, read_attributes
from alttp_room_geometry import RoomSnapshot, RoomProvenance

p = argparse.ArgumentParser()
p.add_argument('--capture', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--rom', type=Path, required=True)
a = p.parse_args()
s = json.loads(Path(str(a.capture)+'.dungeon.json').read_text())
raw = a.output/'live-solver-input.raw'
attr = Path(str(raw)+'.attr')
planes = read_attributes(attr.read_bytes(), s['room'])
graph, positions = doorway_graph(planes, (s['plane'], *(v & 511 for v in s['link_xy'])), [])
pin = dict(room_id=s['room'], link_xy=s['link_xy'], plane=s['plane'], collision_mode=s['collision_mode'],
           rom_sha256=s['rom_sha256'], source_capture=str(a.capture),
           transition_evidence='No stairs retained; special edges unmodeled')
g = dict(format='alttp-doorway-graph-review-v1', room_id=s['room'], state=pin, graph=graph, elevation={},
         attribute_sha256=hashlib.sha256(attr.read_bytes()).hexdigest(),
         planes=[dict(plane=str(i), reachable_foot_positions=len(v), reachable_body_cells=body_cells(v, planes[i])) for i,v in enumerate(positions)])
(a.output/'live-state.json').write_text(json.dumps(pin,indent=2)+'\n')
(a.output/'live-graph.json').write_text(json.dumps(g,indent=2)+'\n')
r = json.loads((a.output/'live-runtime.json').read_text())
placements_path = a.output/'classified-placements.json'
if placements_path.exists():
    placements = json.loads(placements_path.read_text())
    groups = collections.Counter((v['surface'],v['height'],v['template'],tuple(v['attrs']),v['base']==255) for v in placements)
    (a.output/'failure-classes.json').write_text(json.dumps([
        dict(surface=k[0],has_local=k[1],template=k[2],attributes=k[3],unresolved=k[4],count=v)
        for k,v in sorted(groups.items())],indent=2)+'\n')
    corpus=Path('/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/diagonal-sets-priority')
    ref=RoomSnapshot.read(corpus/'room-050-entrance--1.raw')
    prov=RoomProvenance.read(corpus/'room-050-entrance--1.raw.prov',ref)
    live=RoomSnapshot.read(raw)
    matches=[i for i,(x,y) in enumerate(zip(ref.cells[1],live.cells[1])) if x.word==y.word]
    # Matching final words permit a comparison, NOT historical live dispatch
    # attestation. Record changed cells explicitly; no reference writer reuse.
    (a.output/'provenance-comparison.json').write_text(json.dumps(dict(
        reference=str(corpus/'room-050-entrance--1.raw'),
        exact_final_word_count=len(matches),changed_final_word_count=4096-len(matches),
        missing_live_dispatch_sidecar=True,
        reference_writer_classes=dict(collections.Counter(
            str(prov.objects[prov.owners[1][i]-1]) if 0<prov.owners[1][i]<=len(prov.objects) else str(prov.owners[1][i])
            for i in matches if placements[i]['surface']==2 and placements[i]['base']==255))),indent=2)+'\n')
bases = [[255]*4096 for _ in range(2)]; visible = [255]*4096
for plane,x,y,b in r['cells_plane_x_y_base']:
    i=y*64+x; bases[plane][i]=b; visible[i]=b if visible[i]==255 else max(visible[i],b)
for v in r['structural_placements']:
    visible[v['y']*64+v['x']]=v['floor_base']
compiled = a.output/'review-map.bin'
compiled.write_bytes(b'ALTPHM3\0'+struct.pack('<H',s['room'])+struct.pack('<12288i',*(visible+bases[0]+bases[1])))
cmd=[sys.executable,'-B','remaster/tools/ALttP/alttp_validate_room_heights.py','--graph',str(a.output/'live-graph.json'),
     '--snapshot',str(raw),'--attributes',str(attr),'--state',str(a.output/'live-state.json'),
     '--profile',str(a.output/'replay-input-profile.toml'),'--runtime-solution',str(a.output/'live-runtime.json'),
     '--height-map',str(compiled),'--rom',str(a.rom),'--output',str(a.output/'validation-v2.json'),
     '--diagnostic-svg',str(a.output/'validation-v2.svg')]
run=subprocess.run(cmd,capture_output=True,text=True)
pins={suffix or 'packet':hashlib.sha256(Path(str(a.capture)+suffix).read_bytes()).hexdigest()
      for suffix in ('','.profile.toml','.dungeon.json','.dungeon-input.bin','.dungeon-templates.bin','.terrain-input.bin')}
record=dict(state={k:v for k,v in s.items() if k not in ('plane_bases','visible_bases')},pins=pins,
            command=cmd,exit=run.returncode,stdout=run.stdout,stderr=run.stderr,
            reachable_support_denominators=[len(v['reachable_body_cells']) for v in g['planes']],
            collision_histograms=[dict(collections.Counter(v)) for v in planes],approval=False)
(a.output/'gate.json').write_text(json.dumps(record,indent=2)+'\n')
validation=json.loads((a.output/'validation-v2.json').read_text())
summary={k:v for k,v in validation.items() if not isinstance(v,(dict,list))}
for k,v in validation.items():
    if isinstance(v,list):summary[k+'_count']=len(v)
corpus_path=a.output/'corpus.json'
if corpus_path.exists():
    corpus=json.loads(corpus_path.read_text())
    summary['corpus']=dict(contexts=corpus['contexts'],rooms=corpus['rooms'],
        unknown_walls=sum(v['unknown_walls'] for v in corpus['records']),
        unobserved_solid_wall_omissions=sum(v['unobserved_solid_wall_omissions'] for v in corpus['records']),
        unobserved_rom_wall_omissions=sum(v['unobserved_rom_wall_omissions'] for v in corpus['records']),
        conflicts=sum(v['conflicts'] for v in corpus['records']),
        missing_planes=[sum(v['missing'][p] for v in corpus['records']) for p in range(2)],
        unmodeled_room_ids=320-corpus['rooms'],unmodeled_dynamic_states=True,
        room050=[v for v in corpus['records'] if v['room']==0x50])
(a.output/'summary.json').write_text(json.dumps(summary,indent=2)+'\n')
print('room',hex(s['room']),'validator exit',run.returncode,'supports',record['reachable_support_denominators'])
print(run.stderr)
