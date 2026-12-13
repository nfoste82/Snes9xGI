#!/usr/bin/env python3
"""Audit stair direction failure class over every complete offline context."""
import argparse,json,subprocess,hashlib,sqlite3
from pathlib import Path
from collections import Counter
from alttp_room_geometry import RoomSnapshot,RoomProvenance

def main():
 p=argparse.ArgumentParser(description=__doc__)
 for n in ('corpus','profile','before','after','rom','output','atlas'):p.add_argument('--'+n,type=Path,required=True)
 p.add_argument('--compare-all',action='store_true',help='compare every context for support/relief failure classes')
 a=p.parse_args();assert a.output.is_dir()
 with sqlite3.connect(a.atlas) as db:
  objects=[json.loads(v[0]) for v in db.execute("SELECT data_json FROM world_record WHERE kind='dungeon_objects'")]
 byroom={}
 for obj in objects:byroom.setdefault(obj['room_id'],{})[obj['layer'],obj['ordinal']]=obj
 records=[]
 for raw in sorted(a.corpus.glob('room-*-entrance-*.raw')):
  r=dict(snapshot=str(raw),approval=False);statep=Path(str(raw)+'.state.json');attr=Path(str(raw)+'.attr')
  if not statep.exists() or not attr.exists():r['status']='missing_complete_state';records.append(r);continue
  state=json.loads(statep.read_text());snap=RoomSnapshot.read(raw)
  prov=RoomProvenance.read(Path(str(raw)+'.prov'),snap)
  attest=[];data=attr.read_bytes()[10:]
  for y in range(61):
   for x in range(61):
    if not all(data[p*4096+(y+dy)*64+x+dx]==0x1e for p in range(2) for dy in (1,2) for dx in (1,2)):continue
    owners={prov.owner(l,x+dx,y+dy) for l in range(2) for dy in range(4) for dx in range(4)}
    claims=[]
    for writer in owners:
     if not 0<writer<=len(prov.objects):continue
     w=prov.objects[writer-1];obj=byroom.get(snap.room,{}).get((w['phase'],w['ordinal']))
     if obj and obj['subtype']==2 and obj['object_id']==0x31:claims.append(dict(writer=writer,writer_record=w,object=obj))
    attest.append(dict(xy=[x,y],status='attested_north_handler' if len(claims)==1 else 'unproved_or_ambiguous',claims=claims,
                       final_writers=sorted(owners)))
  r['handler_attestations']=attest
  def solve(exe):
   command=[str(exe),str(raw),str(attr),str(a.profile),*map(str,state['link_xy']),str(state['plane']), '--rom',str(a.rom)]
   v=subprocess.run(command,capture_output=True,text=True)
   return json.loads(v.stdout) if not v.returncode else dict(error=v.stderr)
  d=solve(a.after)
  if 'error' in d:r.update(status='unsupported_solver',error=d['error']);records.append(r);continue
  r.update(status='audited',room=snap.room,required_planes=d['required_planes'],missing_planes=d['missing_planes'],
           solved_walls=d['solved_wall_cells'],unknown_walls=d['unknown_wall_cells'],conflicts=d['structural_conflicts'])
  reasons=Counter('missing_local' if not c['has_local'] else 'unknown_base' if c['base']==255 else 'resolved_not_geometry_approval' for c in d['directional_geometry'])
  r['placed_plane_denominator']=16384;r['placement_reasons']=dict(reasons)
  if attest or a.compare_all:
   old=solve(a.before)
   if 'error' in old:r['before_error']=old['error']
   else:
    r['before_counts']={k:old[k] for k in ('required_planes','missing_planes','solved_wall_cells','unknown_wall_cells','structural_conflicts')}
    changes=[dict(layer=n['layer'],plane=n['plane'],xy=[n['x'],n['y']],before=o['base'],after=n['base'])
             for o,n in zip(old['directional_geometry'],d['directional_geometry']) if o['base']!=n['base']]
    r['changed_plane_records']=len(changes)
    (a.output/(raw.stem+'-changes.json')).write_text(json.dumps(changes,indent=2)+'\n')
  records.append(r)
 report=dict(attempted_rooms=320,available_contexts=len(records),audited_contexts=sum(r['status']=='audited' for r in records),
             audited_rooms=len({r['room'] for r in records if r['status']=='audited'}),records=records,
             statuses=dict(Counter(r['status'] for r in records)),approval=False,
             profile_sha256=hashlib.sha256(a.profile.read_bytes()).hexdigest(),
             affected_contexts=sum(bool(r.get('handler_attestations')) for r in records),
             handler_attestations=dict(Counter(c['status'] for r in records for c in r.get('handler_attestations',[]))),
             totals={k:sum(r.get(k,0) for r in records) for k in ('solved_walls','unknown_walls','conflicts','changed_plane_records')},
             before_totals={k:sum(r.get('before_counts',{}).get(k,0) for r in records) for k in ('solved_wall_cells','unknown_wall_cells','structural_conflicts')},
             changed_contexts=sum(bool(r.get('changed_plane_records')) for r in records),
             missing_planes=[sum(r.get('missing_planes',[0,0])[p] for r in records) for p in range(2)],
             unsupported=['room017 unavailable/unsettled','nondefault state enumeration','historical entry continuity','full movement gates outside checked fixtures'])
 (a.output/'corpus.json').write_text(json.dumps(report,indent=2)+'\n');print({k:v for k,v in report.items() if k!='records'})
if __name__=='__main__':main()
