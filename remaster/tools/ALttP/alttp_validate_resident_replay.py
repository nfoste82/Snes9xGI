"""Validate resident EndFrame exports against pinned native route inputs.

Args: ALTPNR1 route, capture-own profile, verified USA ROM, export directory.
The independent reachability witness is cardinal-only; no compiled map is
manufactured. V2 failures and missing reports produce a nonzero exit.
"""
from pathlib import Path
import hashlib
import json
import struct
import subprocess
import sys

root = Path(__file__).resolve().parents[3]
tools = root/'remaster/tools/ALttP'
sys.path.insert(0,str(tools))
from alttp_collision_reachability import read_attributes, doorway_graph, body_cells
from alttp_validate_room_heights import _fnv

if len(sys.argv) not in (5,6):
    raise SystemExit(__doc__+'\nOptional fifth arg: comma-separated required frames (default: all).')
route_path, profile, rom, out = map(Path, sys.argv[1:5])
required = set(map(int, sys.argv[5].split(','))) if len(sys.argv)==6 else None
route=route_path.read_bytes()
sha=lambda b:hashlib.sha256(b).hexdigest()
assert sha(route)=='b6959d798a0abcf13d8b819d921dbc4b745349ee5847aa50fa01481ffedf1356'
assert sha(profile.read_bytes())=='e18091d8c41f6f357ed59df9f403dd96c9d766511094cd0a57149909923035b1'
assert sha(rom.read_bytes())=='66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb'
frame,i=0,8
failures=0
completed=0
while i<len(route):
    start=i+2
    n,=struct.unpack_from('<H',route,i)
    i=start+n+0x30000
    serial=frame;frame+=1
    if required is not None and serial not in required: continue
    path=out/f'runtime-{serial}.json'
    if not path.is_file(): continue
    s=json.loads(path.read_text());assert s['frame']==serial and s['pipeline']=='resident production EndFrame'
    p,r,v=route[start:start+n],route[start+n:i-65536],route[i-65536:i]
    room,xy,plane=struct.unpack_from('<H',r,0xa0)[0],list(reversed(struct.unpack_from('<2H',r,0x20))),r[0xee]&1
    assert s['room_id']==room and s['link_xy']==xy and s['plane']==plane
    assert s['wram_words_both_bg_fnv']==_fnv(r[0x2000:0x6000])
    assert s['live_plane_bytes_fnv']==_fnv(r[0x12000:0x14000]) and s['vram_fnv']==_fnv(v)
    row=bytearray();words=[]
    for bg in range(3):
        sc,sx,sy,_,name,size=struct.unpack_from('>HHHBHH',p,14+11*bg)
        row+=struct.pack('<5H',sx,(sy+1)&65535,sc,name,size)
        if bg==2:break
        assert size==3
        words.append(b''.join(v[a:a+2] for y in range(64) for x in range(64)
                     for a in [2*(sc+2048*(y//32)+1024*(x//32)+32*(y%32)+x%32)&65535]))
    assert s['bg2_words_fnv1a64']==_fnv(words[1])
    for z in s['directional_geometry']:
        assert z['current_word']==struct.unpack_from('<H',words[z['layer']],2*(z['y']*64+z['x']))[0]
    target=out/f'frame-{serial:03}';target.mkdir(exist_ok=True)
    raw,attr,state,graph,solution,report=(target/name for name in ('complete.raw','complete.attr','state.json','graph.json','production.json','v2.json'))
    raw.write_bytes(b'ALTPPD1\0'+struct.pack('<3H',room,0,0)+(row+bytes(256*6))*224+v+bytes(512))
    attr.write_bytes(b'ALTPAT1\0'+struct.pack('<H',room)+r[0x12000:0x14000])
    live=dict(room_id=room,link_xy=xy,plane=plane,collision_mode=r[0x46c],rom_sha256=sha(rom.read_bytes()),
              module=r[0x10],submodule=r[0x11],frame=serial,transition_evidence='native cardinal only; no independent stair-edge transfer')
    state.write_text(json.dumps(live))
    planes=read_attributes(attr.read_bytes(),room)
    g,pos=doorway_graph(planes,(plane,xy[0]&511,xy[1]&511),[])
    graph.write_text(json.dumps(dict(format='alttp-doorway-graph-review-v1',room_id=room,state=live,graph=g,elevation={},
      attribute_sha256=sha(attr.read_bytes()),planes=[dict(plane=str(k),reachable_foot_positions=len(val),
      reachable_body_cells=body_cells(val,planes[k])) for k,val in enumerate(pos)])))
    for key, file in [('snapshot_fnv1a64',raw),('attributes_fnv1a64',attr),('profile_fnv1a64',profile)]:s[key]=_fnv(file.read_bytes())
    solution.write_text(json.dumps(s))
    cmd=[sys.executable,'-B',str(tools/'alttp_validate_room_heights.py'),'--snapshot',str(raw),'--attributes',str(attr),
      '--state',str(state),'--profile',str(profile),'--graph',str(graph),'--runtime-solution',str(solution),'--rom',str(rom),'--output',str(report)]
    with (target/'gate.log').open('w') as log:result=subprocess.run(cmd,stdout=log,stderr=subprocess.STDOUT)
    details=json.loads(report.read_text()) if report.exists() else {}
    completed+=1
    failures+=result.returncode!=0 or not details
    print(serial,result.returncode,details.get('valid_walkable_placements'),details.get('required_walkable_placements'),
      details.get('per_plane_walkable_denominator'),details.get('unknown_wall_cells'),flush=True)
expected = frame if required is None else len(required)
if completed != expected:
    raise SystemExit(f'expected {expected} complete production exports, found {completed}')
raise SystemExit(bool(failures))
