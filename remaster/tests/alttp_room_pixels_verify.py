"""Independent semantic diff for the disposable CDP authoring fixtures."""
import argparse
from pathlib import Path
import tomllib

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('fixture', type=Path)
parser.add_argument('height', type=Path)
parser.add_argument('normal', type=Path)
parser.add_argument('channels', type=Path, nargs='?')
parser.add_argument('--variant', nargs=2, type=Path, metavar=('INPUT','RESULT'))
args = parser.parse_args()
load = lambda path: tomllib.loads(path.read_text())
base, height, normal = (load(p) for p in (args.fixture,args.height,args.normal))
names = ['room_offsets', 'obstacle_groups', 'context_bindings', 'asset_groups', 'tile_contexts']
first = 'v1:4bpp:c40518b112d0814e'
flip = 'v1:4bpp:2ad3233860fffd3b'
ctx = 'v1:4bpp:773dcf4a53f87b93'
assets = lambda p: {r['tile_hash']:r for r in p['assets']}

before, after = assets(base), assets(height)
assert after[first]['height'][17:21]==[-32768]*4
assert after[flip]['flip_horz_height'][14]==255
assert after[flip]['flip_horz_height_sampling']==before[flip]['flip_horz_height_sampling']=='linear'
assert after[ctx]['height']==[5]*64
layers = [r for r in height['tile_contexts'] if r['tile_hash']==ctx and r['name']=='pixel probe missing height']
assert len(layers)==1 and layers[0].pop('height')==[0]*49+[-7]+[0]*14
for k in names:
    assert height.get(k)==base.get(k),f'height changed {k}'
for tile,fields in {first:('height',),flip:('flip_horz_height',),ctx:('height',)}.items():
    for field in fields:
        if field in before[tile]:after[tile][field]=before[tile][field]
        else:del after[tile][field]
assert all(base[k]==height[k] for k in base if k!='assets')
assert set(before)<=set(after)
queue_assets=[]
for tile,record in after.items():
    old=before.get(tile,{})
    for k in set(old)|set(record):
        if old.get(k)!=record.get(k):
            assert k in ('tile_hash','tile_role','tile_semantics_authored','tile_semantic_normals','tile_semantic_note','tile_semantic_context_dependent'), (tile,k)
            queue_assets.append(tile)

na=assets(normal)
new=na[flip]['normal_xyz']
assert new[42:45]==[0,128,128]
old=before[flip].get('normal_xyz',[128,128,255]*64)
assert new[:42]+new[45:]==old[:42]+old[45:]
if 'normal_xyz' in before[flip]:na[flip]['normal_xyz']=before[flip]['normal_xyz']
else:del na[flip]['normal_xyz']
assert normal==base, 'normal changed data outside the approved channel'
print(f'Height scope preserved all unrelated geometry and bindings; {len(set(queue_assets))} exact records changed by separately tested semantic queue.')
print('Normal save changed exactly one XYZ sample; full parsed profile otherwise identical.')

if args.channels:
    channels=load(args.channels)
    ca=assets(channels)
    row=ca[flip]
    rgba=row.pop('emission_rgba')
    assert rgba[14*4:15*4]==[17,34,51,20]
    assert rgba[3::4]==[20]*64
    assert row.pop('emission_color_mask')==[0]*64
    if 'emission_intensity' in before[flip]:row['emission_intensity']=before[flip]['emission_intensity']
    for k in ('occlusion','materials'):
        row.pop(k,None)
        if k in before[flip]:row[k]=before[flip][k]
    door='v1:4bpp:482a1674f4994ba7'
    assert 'doorframe_mask' not in ca[door]
    if 'doorframe_mask' in before[door]:ca[door]['doorframe_mask']=before[door]['doorframe_mask']
    assert channels==base, 'shared channel authoring altered unrelated profile fields'
    print('Additional channel save/remove touched only the tested fields; all geometry, pins, and settings unchanged.')

if args.variant:
    source,result=map(load,args.variant)
    old,new=assets(source)[flip],assets(result)[flip]
    assert old['normal_xyz'][3:6]==new['normal_xyz'][3:6]==[128,128,128]
    assert new['normal_xyz'][42:45]==[127,128,255]
    assert new['normal_xyz'][:42]+new['normal_xyz'][45:]==old['normal_xyz'][:42]+old['normal_xyz'][45:]
    assert new.pop('flip_normal_height')==[0]*9+[-4]+[0]*54
    expected=[128,128,255]*64;expected[42:45]=[255,128,128]
    assert new.pop('flip_horz_normal_xyz')==expected
    new['normal_xyz']=old['normal_xyz']
    assert result==source
    print('Variant creation changed exactly the two new channels plus one intentional shared normal sample; all else identical.')
