#!/usr/bin/env python3
"""Immutable room062 review: explicit research stair playback, no entry invention."""
import argparse, hashlib, json, subprocess, sys, struct
from pathlib import Path
from alttp_room_geometry import RoomSnapshot, RoomProvenance
from alttp_collision_reachability import doorway_graph, stair_edges_from_trace, body_cells, read_attributes

def main():
 p=argparse.ArgumentParser(description=__doc__)
 for name in ('capture','output','rom','before','after','route','reference'):
  p.add_argument('--'+name,type=Path,required=True)
 p.add_argument('--matching-bg-pixels',type=int,default=97957,
                help='exact immutable packet/map identity samples from repair probe')
 a=p.parse_args();out=a.output
 if not out.is_dir():p.error('output must exist')
 state=json.loads(Path(str(a.capture)+'.dungeon.json').read_text())
 raw=out/'live-solver-input.raw';attr=Path(str(raw)+'.attr')
 live=RoomSnapshot.read(raw);ref=RoomSnapshot.read(a.reference)
 provenance=RoomProvenance.read(Path(str(a.reference)+'.prov'),ref)
 assert all(x.word==y.word for l in range(2) for x,y in zip(live.cells[l],ref.cells[l]))
 assert attr.read_bytes()==Path(str(a.reference)+'.attr').read_bytes()
 trace=[json.loads(x) for x in a.route.read_text().splitlines()]
 edges=stair_edges_from_trace(trace,state['room']);assert len(edges)==2
 # These edges are actual reference execution against identical complete maps
 # and collision planes, from an EXPLICIT research start. They do not attest
 # the user's historical door entry or matching Snes9x transition playback.
 for e in edges:e['start_provenance']='explicit_research_upper_landing; not historical entry'
 pin=dict(room_id=state['room'],plane=state['plane'],collision_mode=state['collision_mode'],
          link_xy=state['link_xy'],live_capture=str(a.capture),missing_historical_entry=True,
          transition_parity='reference execution only; fresh Snes9x comparison missing')
 planes=read_attributes(attr.read_bytes(),state['room'])
 graph,positions=doorway_graph(planes,(state['plane'],*(v&511 for v in state['link_xy'])),edges)
 g=dict(format='alttp-doorway-graph-review-v1',room_id=state['room'],state=pin,graph=graph,elevation={},
        attribute_sha256=hashlib.sha256(attr.read_bytes()).hexdigest(),
        planes=[dict(plane=f'gameplay plane {i}',reachable_foot_positions=len(v),
                     reachable_body_cells=body_cells(v,planes[i])) for i,v in enumerate(positions)],
        limits=['historical entry missing','research reference stair playback, not Snes9x parity',
                'unsupported specials stop cardinal expansion'])
 (out/'live-graph.json').write_text(json.dumps(g,indent=2)+'\n')
 (out/'live-state.json').write_text(json.dumps(pin,indent=2)+'\n')
 solution=json.loads((out/'live-runtime.json').read_text())
 bases=[[255]*4096 for _ in range(2)];visible=[255]*4096
 for plane,x,y,base in solution['cells_plane_x_y_base']:
  i=y*64+x;bases[plane][i]=base
  visible[i]=base if visible[i]==255 else max(visible[i],base)
 for v in solution['structural_placements']:visible[v['y']*64+v['x']]=v['floor_base']
 compiled=out/'review-map.bin'
 compiled.write_bytes(b'ALTPHM3\0'+struct.pack('<H',state['room'])+struct.pack('<12288i',*(visible+bases[0]+bases[1])))
 cmd=[sys.executable,'-B',str(Path(__file__).with_name('alttp_validate_room_heights.py')),
      '--graph',str(out/'live-graph.json'),'--snapshot',str(raw),'--attributes',str(attr),
      '--state',str(out/'live-state.json'),'--profile',str(out/'replay-input-profile.toml'),
      '--runtime-solution',str(out/'live-runtime.json'),'--rom',str(a.rom),
      '--height-map',str(compiled),
      '--output',str(out/'validation-v2.json'),'--diagnostic-svg',str(out/'validation-v2.svg')]
 result=subprocess.run(cmd,capture_output=True,text=True)
 before=json.loads(a.before.with_suffix('.json').read_text());after=json.loads(a.after.with_suffix('.json').read_text())
 changes=[];samples=[]
 for b,l in zip(before['layers'],after['layers']):
  for old,new,local in zip(b['cells'],l['cells'],l['local_samples']):
   if old['base']!=new['base'] or old['support']!=new['support']:
    x,y=new['xy'];writer=provenance.owner(l['bg'],x,y)
    changes.append(dict(bg=l['bg'],xy=[x,y],hash=new['hash'],before=old['base'],after=new['base'],
                        support_before=old['support'],support_after=new['support'],writer=writer,
                        writer_record=provenance.objects[writer-1] if 0<writer<=len(provenance.objects) else None))
   if new['xy'] in ([35,12],[35,19],[32,15],[33,16],[32,17],[23,35],[24,35],[25,35],[12,61],[12,62]):
    samples.append(dict(bg=l['bg'],**new,canonical_local=local['height'],before_base=old['base'],
                        effective_after=[v+new['base'] for v in local['height']] if new['base']!=255 else None))
 try:
  from PIL import Image
  for prefix in (a.before,a.after):
   for suffix in ('-captured-composed-height','-recomputed-composed-height'):
    Image.open(str(prefix)+suffix+'.ppm').save(out/(prefix.name+suffix+'.png'))
  for image in out.glob('endframe*.ppm'):
   Image.open(image).save(image.with_suffix('.png'))
 except ImportError:pass
 report=dict(verdict='reviewable but incomplete',pins={s:hashlib.sha256(Path(str(a.capture)+s).read_bytes()).hexdigest()
        for s in ('','.profile.toml','.dungeon.json','.dungeon-input.bin','.dungeon-templates.bin')},state=state,
        matching_final_words=8192,matching_capture_bg_pixels=a.matching_bg_pixels,matching_collision_bytes=8192,
        historical_entry='NOT PRESENT; previous_room=0; no predecessor state/transition/entry cell',
        validator_command=cmd,validator_exit=result.returncode,validator_stdout=result.stdout,validator_stderr=result.stderr,
        graph_plane_denominators=[len(v['reachable_body_cells']) for v in g['planes']],
        changed_placements=len(changes),changes=changes,samples=samples,
        counts=[{k:v for k,v in l.items() if k not in ('cells','local_samples','runtime_instances','doorframes')} for l in after['layers']],
        approval=False,remaining=['complete v2 gate failing','fresh gameplay/transition parity',
                                  'historical grounded doorway anchor absent','unsupported special/dynamic states'])
 manifest=json.loads((out/'replay-manifest.json').read_text())
 report['research_replay']=manifest['research_replay']
 report['selected_profile_sha256']=manifest['selected_profile_sha256']
 report['capture_profile_sha256']=manifest['capture_profile_sha256']
 (out/'room062-review.json').write_text(json.dumps(report,indent=2)+'\n')
 print('validator',result.returncode,'planes',report['graph_plane_denominators'],'changed',len(changes),result.stderr)

if __name__=='__main__':main()
