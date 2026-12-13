"""Create a disposable room 0x061 pixel-authoring fixture from a pinned profile."""
import argparse
import json
from pathlib import Path
import re
import tomllib

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('baseline', type=Path)
parser.add_argument('preview', type=Path)
parser.add_argument('output', type=Path, help='new file; never overwrites an existing profile')
parser.add_argument('--neutral-normals', action='store_true', help='retain native-valid neutral triples in the H variant probe')
parser.add_argument('--overlays', action='store_true', help='add contrasting channels only to the disposable fixture')
parser.add_argument('--clipboard', action='store_true', help='add asymmetric clipboard source/target samples to the disposable fixture')
args = parser.parse_args()
preview = json.loads(args.preview.read_bytes())
assert preview['room_id'] == 97
text = args.baseline.read_text()
doc = tomllib.loads(text)
cells = preview['cells']
flip = cells[4096 + 4*64 + 13]
ctx = cells[4096 + 15*64 + 5]
assert flip['word'] >> 14 == 1 and ctx['word'] >> 14 == 2
assert flip['tile_hash'] == 'v1:4bpp:2ad3233860fffd3b' and ctx['tile_hash'] == 'v1:4bpp:773dcf4a53f87b93'
assert not any(r['tile_hash'] in (flip['tile_hash'], ctx['tile_hash']) for r in doc.get('tile_contexts', []))
assert not any((r['area'], r['background'], r['x'], r['y']) == (97, 1, 5, 15) for r in doc.get('context_bindings', []))
sections = re.finditer(r'(?ms)^\[\[assets\]\]\n.*?(?=^\[|\Z)', text)
record = next(m for m in sections if f'tile_hash = "{flip["tile_hash"]}"' in m[0])
assert 'geometry_by_flip' not in record[0]
height = json.dumps(list(range(64)))
at = record.start()+len('[[assets]]\n')
text = text[:at] + f'geometry_by_flip = true\nflip_horz_height = {height}\nflip_horz_height_sampling = "linear"\n' + text[at:]
if args.neutral_normals:
    flip_record = next(m for m in re.finditer(r'(?ms)^\[\[assets\]\]\n.*?(?=^\[|\Z)', text)
                       if f'tile_hash = "{flip["tile_hash"]}"' in m[0])
    neutral = [128,128,255]*64
    neutral[3:6] = [128,128,128]
    line = 'normal_xyz = '+json.dumps(neutral)+'\n'
    block, count = re.subn(r'(?m)^normal_xyz = [^\n]*\n',line,flip_record[0])
    if not count:
        block = block.replace('[[assets]]\n','[[assets]]\n'+line,1)
    text = text[:flip_record.start()]+block+text[flip_record.end():]
text += (f'\n[[tile_contexts]]\ntile_hash = "{ctx["tile_hash"]}"\nname = "pixel probe missing height"\n'
         f'normal_xyz = {json.dumps([128, 128, 255]*64)}\n'
         f'\n[[tile_contexts]]\ntile_hash = "{ctx["tile_hash"]}"\nname = "pixel probe alternate"\nheight = {height}\n'
         f'\n[[context_bindings]]\narea = 97\nbackground = 1\nx = 5\ny = 15\n'
         f'tile_hash = "{ctx["tile_hash"]}"\ncontext = "pixel probe missing height"\n')
if args.overlays:
    # Different canonical coordinates, palettes, transform behavior and native
    # source scopes are observable rather than relying on constant arrays.
    for x,y in ((1,1),(13,4),(5,15),(58,15),(30,6)):
        tile = cells[4096 + y*64 + x]['tile_hash']
        record = next(m for m in re.finditer(r'(?ms)^\[\[assets\]\]\n.*?(?=^\[|\Z)', text) if f'tile_hash = "{tile}"' in m[0])
        block = record[0].rstrip()+'\n'
        edits = dict(normal_xyz=[b for i in range(64) for b in (17+i,65+i,180+i)])
        if x == 13:
            block = re.sub(r'(?m)^emission_intensity = [^\n]*\n','',block)
            edits.update(occlusion=[i*4 for i in range(64)],materials=['dungeon_floor' if i%2 else '' for i in range(64)],
                         emission_rgba=[b for i in range(64) for b in (80+i,130,220,30+i*3)],emission_color_mask=[i%2 for i in range(64)])
        if x == 30:
            edits.update(doorframe_mask='aaaaaaaaaaaaaaaa')
        for key,val in edits.items():
            line=f'{key} = {json.dumps(val)}\n'
            block, n = re.subn(rf'(?m)^{key} = [^\n]*\n',line,block)
            if not n: block+=line
        text=text[:record.start()]+block+'\n'+text[record.end():]
    # Same BG1 ID at multiple placements: only one gets the fixed-direction
    # context; a second named context keeps it from applying globally.
    bg = cells[1*64+1]
    assert not any(r['tile_hash']==bg['tile_hash'] for r in doc.get('tile_contexts', []))
    text += (f'\n[[tile_contexts]]\ntile_hash = "{bg["tile_hash"]}"\nname = "overlay BG1 context"\n'
             f'normal_xyz = {json.dumps([41, 93, 234]*64)}\nnormal_ignore_tile_transform = true\n'
             f'\n[[tile_contexts]]\ntile_hash = "{bg["tile_hash"]}"\nname = "overlay BG1 unused"\n'
             f'normal_xyz = {json.dumps([130, 160, 246]*64)}\n'
             f'\n[[context_bindings]]\narea = 97\nbackground = 0\nx = 1\ny = 1\n'
             f'tile_hash = "{bg["tile_hash"]}"\ncontext = "overlay BG1 context"\n')
if args.clipboard:
    def edit(x, y, **edits):
        tile = cells[4096 + y*64 + x]['tile_hash']
        record = next(m for m in re.finditer(r'(?ms)^\[\[assets\]\]\n.*?(?=^\[|\Z)', text)
                      if f'tile_hash = "{tile}"' in m[0])
        block = record[0].rstrip()+'\n'
        for key, value in edits.items():
            block = re.sub(rf'(?m)^{key} = [^\n]*\n', '', block)
            if value is not None:
                block += f'{key} = {json.dumps(value)}\n'
        return text[:record.start()]+block+'\n'+text[record.end():]

    source_normals = [b for i in range(64) for b in (20+i,200-i,180+i)]
    source_normals[3:6] = [128,128,128]
    text = edit(1,1, height=[-32768,255,32767]+list(range(3,64)), normal_xyz=source_normals,
                emission_intensity=None, emission_rgba=[9,8,7,6]*64, emission_depth=3)
    text = edit(13,4, emission_intensity=None, emission_rgba=[b for i in range(64) for b in (20+i,4,7,i)],
                emission_color_mask=[0]*64, occlusion=[i*4 for i in range(64)],
                materials=['dungeon_floor' if i%2 else '' for i in range(64)])
    text = edit(12,5, emission_intensity=[i*3 for i in range(64)], emission_rgba=None,
                emission_color_mask=None, emission_depth=7, emission_omnidirectional=True)
    text = edit(14,4, occlusion=None, materials=None)
    text = edit(30,4, doorframe_mask=None)
with args.output.open('x') as out:
    out.write(text)
