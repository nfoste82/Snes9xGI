"""Focused Room Pixel Inspector tests; all saves use disposable files."""
from pathlib import Path
import os
import tempfile
import tomllib
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from alttp_tile_semantic_atlas import AnnotationStore
from alttp_tile_semantic_rooms import RoomWorkspace, OffsetConflict
from alttp_pixel_inspector import RoomPixels


ROM = '66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb'
ID = 'v1:4bpp:1234567890abcdef'
OTHER = 'v1:4bpp:aaaaaaaaaaaaaaaa'
ZERO = [0] * 64
NORMAL = [128, 128, 255] * 64


class RoomPixelsTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.folder = Path(directory.name).resolve()
        self.profile = self.folder / 'profile.toml'
        self.annotations = self.folder / 'annotations.json'
        self.store = AnnotationStore(self.annotations, ROM, profile=self.profile)
        self.workspace = RoomWorkspace(self.store, None, None, self.folder)
        self.cells = [[SimpleNamespace(tile_hash=OTHER, word=0, layer=bg, x=i%64, y=i//64)
                       for i in range(4096)] for bg in range(2)]
        for i, flip in enumerate(range(4)):
            self.cells[1][i] = SimpleNamespace(tile_hash=ID, word=flip << 14, layer=1, x=i, y=0)
        self.workspace._snapshot = lambda room: (self.folder / '01234567890123456789' / '061' / 'room.raw',
            SimpleNamespace(cells=self.cells, cell=lambda bg,x,y:self.cells[bg][y*64+x]))
        self.service = RoomPixels(self.workspace)
        if binary := os.environ.get('ROOM_PIXEL_VALIDATOR'):
            self.service._binary = lambda: Path(binary)
        self.header = f'schema_version = 43 # preserve schema comment\n[game]\ntitle = "ALTTP"\nrom_sha256 = "{ROM}"\n'

    def write(self, body):
        self.profile.write_text(self.header + body)

    def guard(self, x=0):
        return dict(room=97, background=1, x=x, y=0, tileID=ID, word=x << 14,
                    snapshot_key='01234567890123456789')

    def save(self, src, samples, **options):
        return self.service.save(dict(placement=src['placement'], target=src['active'], samples=samples, **options), src['revision'])

    def test_runtime_context_and_flip_attestation(self):
        asset = f'[[assets]]\ntile_hash = "{ID}"\nheight = {ZERO}\ngeometry_by_flip = true\nflip_horz_height = {[9]*64}\n'
        self.write(asset)
        flip = self.service.read(self.guard(1))
        self.assertEqual(flip['active']['flip'], 1)
        self.assertEqual(flip['options'][0]['samples'][0], 9)
        self.assertEqual(self.service.read(self.guard(2))['active']['scope'], 'default')
        ctx = f'[[tile_contexts]]\ntile_hash = "{ID}"\nname = "one"\nnormal_xyz = {NORMAL}\n'
        self.write(asset + ctx)
        only = self.service.read(self.guard(1))
        self.assertEqual(only['active']['name'], 'one')
        self.assertIsNone(only['options'][0]['samples'])
        with self.assertRaises(OffsetConflict):
            self.service.save(dict(placement=only['placement'], target=flip['options'][1]['target'], samples=ZERO), only['revision'])
        other = f'[[tile_contexts]]\ntile_hash = "{ID}"\nname = "two"\nheight = {[8]*64}\n'
        binding = f'[[context_bindings]]\narea = 97\nbackground = 1\nx = 1\ny = 0\ntile_hash = "{ID}"\ncontext = "one"\n'
        self.write(asset + ctx + other + binding)
        one = self.service.read(self.guard(1))
        self.assertEqual(one['active']['scope'], 'context')
        self.assertEqual(one['options'][0]['occurrences'], [4097])
        self.assertEqual(self.service.read(self.guard(2))['active']['scope'], 'default')
        self.assertEqual(self.save(one, [-3]*64)['options'][0]['samples'], [-3]*64)
        self.assertIn(other, self.profile.read_text())
        self.assertIn(binding, self.profile.read_text())

    def test_atomic_exact_patch_and_stale_guards(self):
        other = f'[[assets]]\ntile_hash = "{OTHER}"\nheight = {ZERO}\n'
        body = (f'[[assets]] # target\ntile_hash = "{ID}"\nheight = {ZERO} # keep\n'
                f'height_sampling = "linear"\nnormal_xyz = {NORMAL}\n\n' + other +
                f'[[room_offsets]]\nroom = 97\nbackground = 1\nx = 0\ny = 0\n'
                f'tile_hash = "{ID}"\nhflip = false\nvflip = false\noffset = 0\n')
        self.write(body)
        src = self.service.read(self.guard())
        original = self.profile.read_bytes()
        for bad in ([False]*64, [1.0]*64, [0]*63, [-32769]*64, [32768]*64, None):
            with self.assertRaises(ValueError): self.save(src, bad)
            self.assertEqual(self.profile.read_bytes(), original)
        with self.assertRaises(OffsetConflict):
            self.service.save(dict(placement={**src['placement'], 'word': 1}, target=src['active'], samples=ZERO), src['revision'])
        with self.assertRaises(ValueError):
            self.service.save(dict(placement=src['placement'], target={**src['active'],'layer':'unsupported'}, samples=ZERO), src['revision'])
        with patch('alttp_pixel_inspector.os.replace', side_effect=OSError('injected rename failure')):
            with self.assertRaisesRegex(OSError, 'injected'): self.save(src, [255]*64)
        self.assertEqual(self.profile.read_bytes(), original)
        samples = [-32768, 32767, 255] + [0]*61
        saved = self.save(src, samples)
        self.assertEqual(saved['options'][0]['samples'], samples)
        self.assertEqual(saved['options'][0]['sampling'], 'linear')
        self.assertEqual(self.profile.read_text(), (self.header + body).replace(f'height = {ZERO} # keep', f'height = {samples} # keep'))
        self.assertFalse(self.annotations.exists())
        with self.profile.open('a') as out: out.write('# external writer\n')
        with self.assertRaises(OffsetConflict): self.save(saved, ZERO)
        self.assertTrue(self.profile.read_text().endswith('# external writer\n'))

    def test_missing_asset_explicit_initialization_and_facing_rejection(self):
        self.write('')
        src = self.service.read(self.guard())
        self.assertIsNone(src['options'][0]['samples'])
        saved = self.save(src, ZERO)
        self.assertEqual(saved['options'][0]['samples'], ZERO)
        self.write(f'[[assets]]\ntile_hash = "{ID}"\ngeometry_by_facing = true\n')
        self.assertFalse(self.service.read(self.guard())['options'])
        with self.assertRaises(OffsetConflict):
            self.service.save(dict(placement=self.guard(), target=saved['active'], samples=ZERO), self.store.refresh())

    def test_legacy_schema_upgrade_and_native_candidate_failure(self):
        self.header = self.header.replace('43 #', '26 #')
        self.write(f'[[assets]]\ntile_hash = "{ID}"\nheight = {ZERO}\n')
        src = self.service.read(self.guard())
        original = self.profile.read_bytes()
        real = self.service._attest
        def reject_candidate(binary, path, at, cells, document, layer):
            # Inject invalid candidate bytes only in the staged copy; actual
            # runtime parser, not a fake return value, rejects publication.
            if path.parent.resolve() == self.profile.parent.resolve():
                path.write_text(path.read_text().replace(f'height = {[-1]*64}', 'height = [1]'))
            return real(binary, path, at, cells, document, layer)
        with patch.object(self.service, '_attest', side_effect=reject_candidate):
            with self.assertRaisesRegex(ValueError, 'Native pixel profile validation rejected'):
                self.save(src, [-1]*64)
        self.assertEqual(self.profile.read_bytes(), original)
        self.assertEqual(list(self.folder.glob('profile.toml.*.tmp')), [])
        self.save(src, [-1]*64)
        self.assertIn('27 # preserve schema comment', self.profile.read_text())
        self.assertEqual(tomllib.loads(self.profile.read_text())['assets'][0]['height'], [-1]*64)

    def test_normal_scope_is_independent_of_height_and_preserves_it(self):
        self.write(f'[[assets]]\ntile_hash = "{ID}"\nheight = {ZERO}\nnormal_xyz = {NORMAL}\n'
                   f'geometry_by_flip = true\nflip_horz_height = {[1]*64}\nflip_vert_normal_xyz = {NORMAL}\n')
        self.assertEqual(self.service.read(self.guard(1))['active']['scope'], 'flip')
        self.assertEqual(self.service.read(self.guard(1), 'normal')['active']['scope'], 'default')
        flipped = self.service.read(self.guard(2), 'normal')
        self.assertEqual(flipped['active']['flip'], 2)
        self.assertTrue(flipped['options'][0]['normal_ignore_transform'])
        self.assertEqual(flipped['options'][0]['occurrences'], [4098])
        for bad in ([0]*64,[False]*192,[256]*192):
            with self.assertRaises(ValueError): self.save(flipped,bad)
        self.save(flipped,[255,128,128]*64)
        record=tomllib.loads(self.profile.read_text())['assets'][0]
        self.assertEqual((record['height'],record['flip_horz_height'],record['normal_xyz']), (ZERO,[1]*64,NORMAL))
        self.assertEqual(record['flip_vert_normal_xyz'],[255,128,128]*64)

    def test_preserve_native_neutral_normal_triplet_on_unrelated_edit(self):
        normals=NORMAL[:]; normals[3:6]=[128,128,128]; normals[6:9]=[127,128,127]
        self.write(f'[[assets]]\ntile_hash = "{ID}"\nnormal_xyz = {normals}\nheight = {ZERO}\n')
        src=self.service.read(self.guard(),'normal')
        variant=src['options'][0]['samples'][:]; variant[:3]=[255,128,128]
        self.save(src,variant)
        self.assertEqual(self.service.read(self.guard(),'normal')['options'][0]['samples'],variant)
        self.assertEqual(self.service.read(self.guard())['options'][0]['samples'],ZERO)

    def test_missing_flip_variants_are_explicit_and_only_for_current_source(self):
        for flip in range(4):
            for layer,initial in [('height',ZERO),('normal',NORMAL)]:
                with self.subTest(flip=flip,layer=layer):
                    self.write(f'[[assets]]\ntile_hash = "{ID}"\nheight = {[8]*64}\nnormal_xyz = {NORMAL}\ngeometry_by_flip = true\n')
                    src=self.service.read(self.guard(flip),layer)
                    target=dict(tileID=ID,layer=layer,scope='flip',flip=flip)
                    self.assertEqual(src['active']['scope'],'default')
                    self.assertEqual(src['options'][0]['target'],src['active'])
                    missing=next(o for o in src['options'] if o['target']==target)
                    self.assertIsNone(missing['samples'])
                    self.assertTrue(missing['can_initialize_variant'])
                    self.assertEqual(missing['occurrences'],[4096+flip])
                    payload=dict(placement=src['placement'],target=target,samples=initial)
                    with self.assertRaises(OffsetConflict):self.service.save({**payload,'target':{**target,'flip':(flip+1)%4}},src['revision'])
                    self.service.save(payload,src['revision'])
                    current=self.service.read(self.guard(flip),layer)
                    self.assertEqual(current['active'],target)
                    self.assertEqual(current['options'][0]['samples'],initial)
                    self.assertEqual(self.service.read(self.guard((flip+1)%4),layer)['active']['scope'],'default')
                    self.assertEqual(self.service.read(self.guard(flip),'normal' if layer=='height' else 'height')['active']['scope'],'default')
                    with self.assertRaises(OffsetConflict):self.service.save(payload,src['revision'])
        for flag,contexts in [('false',''),('true',f'[[tile_contexts]]\ntile_hash = "{ID}"\nname = "blocks variant"\n')]:
            self.write(f'[[assets]]\ntile_hash = "{ID}"\nheight = {[8]*64}\ngeometry_by_flip = {flag}\n'+contexts)
            src=self.service.read(self.guard(1))
            self.assertFalse(any(o['target']['scope']=='flip' for o in src['options']))
            with self.assertRaises(OffsetConflict):self.service.save(dict(placement=src['placement'], target=dict(tileID=ID,layer='height',scope='flip',flip=1),samples=ZERO),src['revision'])
        # Multiple contexts bind exact locations, not all matching flipped art.
        self.cells[1][4]=SimpleNamespace(tile_hash=ID,word=1<<14,layer=1,x=4,y=0)
        self.write(f'[[assets]]\ntile_hash = "{ID}"\ngeometry_by_flip = true\nheight = {ZERO}\n'
                   f'[[tile_contexts]]\ntile_hash = "{ID}"\nname = "bound"\nheight = {[9]*64}\n'
                   f'[[tile_contexts]]\ntile_hash = "{ID}"\nname = "other"\n'
                   f'[[context_bindings]]\narea = 97\nbackground = 1\nx = 4\ny = 0\ntile_hash = "{ID}"\ncontext = "bound"\n')
        src=self.service.read(self.guard(1))
        target=src['options'][1]['target']
        self.assertEqual(src['options'][1]['occurrences'],[4097])
        self.service.save(dict(placement=src['placement'],target=target,samples=[-1]*64),src['revision'])
        self.assertEqual(self.service.read(self.guard(1))['active'],target)
        bound=self.service.read({**self.guard(1),'x':4})
        self.assertEqual(bound['active']['name'],'bound')
        self.assertEqual(bound['options'][0]['samples'],[9]*64)

    def test_shared_occlusion_and_material_reset_and_strict_shapes(self):
        self.write('[materials.stone]\ndiffuse_reflectance = [0.2, 0.2, 0.2]\n')
        src=self.service.read(self.guard(1),'occlusion')
        self.assertIsNone(src['options'][0]['samples'])
        for bad in ([256]*64,[-1]*64,[True]*64,[0]*63):
            with self.assertRaises(ValueError): self.save(src,bad)
        authored=self.save(src,[255]*63+[12])
        self.assertEqual(authored['active']['scope'],'default')
        material=self.service.read(self.guard(3),'material')
        self.assertIn('stone',material['materials'])
        with self.assertRaisesRegex(ValueError,'existing'):
            self.save(material,['unknown']*64)
        self.save(material,['']*63+['stone'])
        removed=self.save(self.service.read(self.guard(0),'occlusion'),None)
        self.assertIsNone(removed['options'][0]['samples'])
        self.assertEqual(tomllib.loads(self.profile.read_text())['assets'][0]['materials'][-1],'stone')
        self.save(self.service.read(self.guard(),'material'),None)
        self.assertNotIn('assets',tomllib.loads(self.profile.read_text()))

    def test_emission_intensity_rgb_mask_and_untouched_options(self):
        self.write(f'[[assets]]\ntile_hash = "{ID}"\nheight = {ZERO}\nemission_intensity = {[5]*64}\n'
                   'emission_depth = 2\nemission_omnidirectional = true\n')
        src=self.service.read(self.guard(2),'emission')
        initial=src['options'][0]['samples']
        rgb=list(initial);rgb[:5]=[11,22,33,5,1]
        for bad in ([0]*319,[0,0,0,256,0]*64,[0,0,0,0,2]*64):
            with self.assertRaises(ValueError): self.save(src,bad)
        saved=self.save(src,rgb)
        self.assertEqual(saved['options'][0]['samples'],rgb)
        intensity=list(rgb);intensity[8]=16
        saved=self.save(saved,intensity)
        self.assertEqual(saved['options'][0]['samples'],intensity)
        self.save(saved,None)
        asset=tomllib.loads(self.profile.read_text())['assets'][0]
        self.assertEqual(asset,{'tile_hash':ID,'height':ZERO,'emission_depth':2,'emission_omnidirectional':True})

    def test_emission_hidden_rgb_promotes_intensity_storage_without_losing_samples(self):
        self.write(f'[[assets]]\ntile_hash = "{ID}"\nemission_intensity = {[5]*64}\n'
                   'emission_depth = 2\nemission_omnidirectional = true\n')
        src = self.service.read(self.guard(), 'emission')
        values = [v for p in range(64) for v in (p, 0, 255-p, p*4, 0)]
        saved = self.save(src, values)
        self.assertEqual(saved['options'][0]['samples'], values)
        row = tomllib.loads(self.profile.read_text())['assets'][0]
        self.assertEqual(row, {'tile_hash': ID, 'emission_rgba': [v for i,v in enumerate(values) if i%5!=4],
                               'emission_color_mask': [0]*64, 'emission_depth': 2, 'emission_omnidirectional': True})

    def test_doorframe_explicit_empty_mirror_and_removal(self):
        self.write(f'[[assets]]\ntile_hash = "{ID}"\nheight = {ZERO}\n')
        non=self.service.read(self.guard(),'doorframe')
        self.assertEqual(non['options'],[])
        with self.assertRaises(OffsetConflict):
            self.service.save(dict(placement=self.guard(),target=dict(tileID=ID,scope='default',layer='doorframe'),samples=[False]*64),non['revision'])
        with self.profile.open('a') as out: out.write('tile_role = "doorway"\n')
        src=self.service.read(self.guard(),'doorframe')
        with self.assertRaises(ValueError):self.save(src,[0]*64)
        empty=self.save(src,[False]*64)
        self.assertEqual(empty['annotations'][ID]['doorframe_mask'],'0000000000000000')
        self.assertIn('0000000000000000',self.annotations.read_text())
        with patch.object(self.store,'_publish_sidecar',side_effect=OSError('mirror failure')):
            mixed=self.save(empty,[True]+[False]*62+[True])
        self.assertIn('mirror failure',mixed['sidecar_warning'])
        self.assertIn('8000000000000001',self.profile.read_text())
        self.assertNotIn('8000000000000001',self.annotations.read_text())
        fresh=self.service.read(self.guard(),'doorframe')
        self.assertIn('8000000000000001',self.annotations.read_text())
        removed=self.save(fresh,None)
        self.assertNotIn('doorframe_mask',removed['annotations'][ID])
        self.assertNotIn('doorframe_mask',self.annotations.read_text())
        self.assertNotIn('doorframe_mask',self.profile.read_text())

    def selection_batch(self, layer, samples, guards=None, focus=0):
        other=self.cells[1][4]
        guards=guards or [self.guard(),self.guard(1),{**self.guard(), 'x':4, 'tileID':other.tile_hash,'word':other.word}]
        src=self.service.read(guards[focus],layer)
        return dict(placements=guards,focus=focus,target=src['active'],samples=samples,profile_path=str(self.profile)),src['revision']

    def test_batch_all_six_layers_one_commit_with_exact_parsed_isolation(self):
        body=(f'[materials.stone]\nroughness = 0.5\n'
              f'[[assets]]\ntile_hash = "{ID}"\ntile_role = "doorway"\nheight = {ZERO}\nheight_sampling = "linear"\n'
              f'geometry_by_flip = true\nflip_horz_height = {[8]*64}\nflip_horz_normal_xyz = {NORMAL}\n'
              f'normal_xyz = {NORMAL}\nemission_intensity = {[2]*64}\nemission_depth = 2\nemission_omnidirectional = true\n'
              f'[[assets]]\ntile_hash = "{OTHER}"\ntile_role = "doorway"\nnormal_ignore_tile_transform = true\n')
        raw_emission=[v for p in range(64) for v in (p,2,255-p,p*4,p%2)]
        height=[-32768,255,32767]+[0]*61
        normal=[128,128,128,4,100,3]+NORMAL[6:]
        for layer, samples, fields in [
            ('height',height,{'height':height}), ('normal',normal,{'normal_xyz':normal}),
            ('occlusion',[0]+[255]*63,{'occlusion':[0]+[255]*63}),
            ('material',['stone']+['']*63,{'materials':['stone']+['']*63}),
            ('emission',raw_emission,{'emission_rgba':[v for i,v in enumerate(raw_emission) if i%5!=4],
                                      'emission_color_mask':raw_emission[4::5]}),
            ('doorframe',[False]*63+[True],{'doorframe_mask':'8000000000000000'})]:
            with self.subTest(layer=layer):
                self.write(body)
                original=self.profile.read_bytes()
                expected=tomllib.loads(original.decode())
                op, revision=self.selection_batch(layer,samples)
                read=self.service.attest_batch(op,revision)
                self.assertEqual(read['profile_path'],str(self.profile))
                self.assertEqual(self.profile.read_bytes(),original)
                self.assertEqual([o['matched'] for o in read['sources']],[[0],[1],[2]] if layer in ('height','normal') else [[0,1],[2]])
                with patch('alttp_pixel_inspector.os.replace', wraps=os.replace) as rename:
                    saved=self.service.save(op,revision)
                self.assertEqual([c.args[1] for c in rename.call_args_list].count(self.profile),1)
                self.assertNotEqual(saved['revision'],revision)
                self.assertTrue(all(o['samples']==samples for o in saved['sources']))
                for row in expected['assets']: row.update(fields)
                if layer in ('height','normal'): expected['assets'][0].update({'flip_horz_'+next(iter(fields)):samples})
                if layer=='emission': del expected['assets'][0]['emission_intensity']
                self.assertEqual(tomllib.loads(self.profile.read_text()),expected)
                if layer=='doorframe':
                    self.assertEqual({k:a['doorframe_mask'] for k,a in saved['annotations'].items()},dict.fromkeys([ID,OTHER],'8000000000000000'))

    def test_batch_contexts_repeats_and_room_sized_selection(self):
        self.write(f'[[assets]]\ntile_hash = "{ID}"\nheight = {ZERO}\n'
                   f'[[tile_contexts]]\ntile_hash = "{ID}"\nname = "one"\nnormal_xyz = {NORMAL}\n'
                   f'[[tile_contexts]]\ntile_hash = "{ID}"\nname = "two"\nheight = {[8]*64}\n'
                   + ''.join(f'[[context_bindings]]\narea = 97\nbackground = 1\nx = {x}\ny = 0\n'
                             f'tile_hash = "{ID}"\ncontext = "{name}"\n' for x,name in enumerate(['one','two','one'])))
        op, rev=self.selection_batch('height',[-8]*64, [self.guard(x) for x in range(4)])
        read=self.service.attest_batch(op,rev)
        self.assertEqual([(o['target'].get('name'),o['matched']) for o in read['sources']], [('one',[0,2]),('two',[1]),(None,[3])])
        self.assertIsNone(read['sources'][0]['samples'])
        self.assertEqual(len(self.service.save(op,rev)['sources']),3)
        # Same 8192 guard rows as Select Layer across both planes; samples are
        # transmitted once, but every selected placement is verified.
        selected=[dict(room=97,background=c.layer,x=c.x,y=c.y,tileID=c.tile_hash,word=c.word,
                       snapshot_key='01234567890123456789') for plane in self.cells for c in plane]
        op, rev=self.selection_batch('normal',NORMAL,selected,4096)
        out=self.service.save(op,rev)
        self.assertEqual(sum(len(o['matched']) for o in out['sources']),8192)
        self.assertEqual(len(out['sources']),4)

    def test_batch_rejects_invalid_or_stale_and_candidate_failure(self):
        self.write(f'[[assets]]\ntile_hash = "{ID}"\ntile_role = "doorway"\nheight = {ZERO}\n')
        op,rev=self.selection_batch('doorframe',[False]*64)
        original=self.profile.read_bytes()
        for action in (self.service.attest_batch,self.service.save):
            with self.assertRaisesRegex(OffsetConflict,r'1 of 3.*BG2 \(4, 0\)'):
                action(op,rev)
            self.assertEqual(self.profile.read_bytes(),original)
        op,rev=self.selection_batch('material',['unknown']*64)
        with self.assertRaisesRegex(ValueError,'existing profile materials'): self.service.attest_batch(op,rev)
        op,rev=self.selection_batch('height',[-12]*64)
        bad={**op,'placements':[*op['placements'][:2],{**op['placements'][2],'word':1}]}
        with self.assertRaisesRegex(OffsetConflict,'ROM placement changed'): self.service.save(bad,rev)
        real=self.service._batch_sources
        def reject(path,document,placements,focus,target):
            if path.parent==self.profile.parent:
                path.write_text(path.read_text().replace(f'height = {[-12]*64}', 'height = [1]'))
            return real(path,document,placements,focus,target)
        with patch.object(self.service,'_batch_sources',side_effect=reject):
            with self.assertRaisesRegex(ValueError,'Native pixel profile validation rejected batch'):
                self.service.save(op,rev)
        self.assertEqual(self.profile.read_bytes(),original)
        with self.profile.open('a') as file: file.write('# external edit\n')
        with self.assertRaises(OffsetConflict): self.service.save(op,rev)
        self.assertEqual(self.profile.read_bytes(),original+b'# external edit\n')

    def test_batch_doorframe_mirror_failure_does_not_undo_profile(self):
        self.write(''.join(f'[[assets]]\ntile_hash = "{tile}"\ntile_role = "doorway"\n' for tile in (ID,OTHER)))
        op,rev=self.selection_batch('doorframe',[True]*64)
        before=self.annotations.read_bytes()
        with patch.object(self.store,'_publish_sidecar',side_effect=OSError('failed batch mirror')):
            result=self.service.save(op,rev)
        self.assertIn('failed batch mirror',result['sidecar_warning'])
        self.assertEqual(self.annotations.read_bytes(),before)
        self.assertEqual([r['doorframe_mask'] for r in tomllib.loads(self.profile.read_text())['assets']], ['ffffffffffffffff']*2)
        self.service.read(self.guard(),'doorframe')
        self.assertEqual(self.annotations.read_text().count('ffffffffffffffff'),2)

    def test_batch_focus_alternate_does_not_retarget_other_placements(self):
        self.write(f'[[assets]]\ntile_hash = "{ID}"\ngeometry_by_flip = true\nnormal_xyz = {NORMAL}\n')
        op,rev=self.selection_batch('normal',[128]*192,focus=1)
        self.assertEqual([s['target']['scope'] for s in self.service.attest_batch(op,rev)['sources']],['default','default'])
        src=self.service.read(self.guard(1),'normal')
        op['target']=src['options'][1]['target']
        duplicate=dict(x=5,y=0)
        self.cells[1][5]=SimpleNamespace(tile_hash=ID,word=1<<14,layer=1,**duplicate)
        repeated={**op,'placements':[*op['placements'],{**self.guard(1),**duplicate}]}
        with self.assertRaisesRegex(ValueError,r'Explicit missing flip.*BG2 \(5, 0\)'):
            self.service.attest_batch(repeated,rev)
        saved=self.service.save(op,rev)
        self.assertEqual([s['target']['scope'] for s in saved['sources']], ['default','flip','default'])
        self.assertFalse(any(s['target'].get('flip') in (0,2,3) for s in saved['sources']))


if __name__ == '__main__':
    unittest.main()
