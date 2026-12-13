"""Authored ROM Rooms pixel layers. Never read a height solve to build a draft."""
from copy import deepcopy
from contextlib import nullcontext
from collections import defaultdict
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
from dataclasses import dataclass
import tempfile
import threading
import tomllib
from typing import Callable

from alttp_tile_semantic_rooms import OffsetConflict, calculation_process


FLIPS = ('normal', 'horz', 'vert', 'both')
COORDINATE_FIELDS = {'room', 'background', 'x', 'y', 'tileID', 'word', 'snapshot_key'}
# 8192 full guards plus one 64-pixel clipboard payload; leave headroom for
# named sources/materials, but keep browser-facing request input bounded.
MAX_PIXEL_BODY = 4 * 1024 * 1024


def height_samples(value):
    if not isinstance(value, list) or len(value) != 64 or any(type(n) is not int or not -32768 <= n <= 32767 for n in value):
        raise ValueError('Height requires exactly 64 signed 16-bit integer samples')
    return value


def height_schema(samples):
    return 27 if min(samples) < 0 or max(samples) > 255 else 2


def normal_samples(value):
    # Match the native packed-byte contract. The widget validates new float
    # directions; stored bytes (including neutral triples) round-trip exactly.
    if not isinstance(value, list) or len(value) != 192 or any(type(n) is not int or not 0 <= n <= 255 for n in value):
        raise ValueError('Normals require exactly 192 XYZ bytes')
    return value


@dataclass(frozen=True)
class PixelLayer:
    field: str
    validate: Callable[[object], list]
    minimum_schema: Callable[[list], int]


def exact_array(value, size, valid, description):
    if not isinstance(value, list) or len(value) != size or not all(map(valid, value)):
        raise ValueError(description)
    return value


def byte(n):
    return type(n) is int and 0 <= n <= 255


def emission_samples(value):
    exact_array(value, 320, byte, 'Emission requires 64 packed RGBA + color-source samples')
    if any(v not in (0, 1) for v in value[4::5]):
        raise ValueError('Emission color-source flags must be 0 (artwork) or 1 (custom)')
    return value


# Profile storage/validation descriptor. Future layers need their own native
# source attestation and value-space transform in addition to this codec.
LAYERS = {'height': PixelLayer('height', height_samples, height_schema),
          'normal': PixelLayer('normal_xyz', normal_samples, lambda _: 5),
          'occlusion': PixelLayer('occlusion', lambda a: exact_array(a,64,byte,'Occlusion requires 64 bytes'), lambda _: 2),
          'material': PixelLayer('materials', lambda a: exact_array(a,64,lambda n: isinstance(n,str),'Material requires 64 selectors'), lambda _: 2),
          'doorframe': PixelLayer('doorframe_mask', lambda a: exact_array(a,64,lambda n: type(n) is bool,'Doorframe requires 64 booleans'), lambda _: 21),
          'emission': PixelLayer('emission_rgba', emission_samples, lambda _: 31)}
RESETTABLE = {'occlusion', 'material', 'doorframe', 'emission'}
EMISSION_FIELDS = ('emission_rgba','emission_color_mask','emission_intensity')


def layer_samples(row, layer, field):
    if layer == 'doorframe':
        return [bool(int(row[field],16) >> p & 1) for p in range(64)] if field in row else None
    if layer == 'emission':
        if field in row:
            mask = row.get('emission_color_mask', [1]*64)
            return [v for p in range(64) for v in (*row[field][p*4:p*4+4],mask[p])]
        if 'emission_intensity' in row:
            return [v for n in row['emission_intensity'] for v in (0,0,0,n,0)]
        return None
    return row.get(field)


def layer_fields(row, layer, field, samples):
    if layer == 'doorframe':
        return {field: f'{sum(int(n) << p for p,n in enumerate(samples)):016x}' if samples is not None else None}
    if layer == 'emission':
        if samples is None:
            return dict.fromkeys(EMISSION_FIELDS)
        mask = samples[4::5]
        rgba = [v for p in range(64) for v in samples[p*5:p*5+4]]
        # Artwork-color pixels can carry hidden RGB in native RGBA storage.
        # Compact intensity storage is safe only when it loses no sample data.
        if field not in row and not any(mask) and not any(v for i,v in enumerate(rgba) if i%4!=3):
            return {'emission_intensity': samples[3::5]}
        return {field: rgba,
                'emission_color_mask': mask if ('emission_color_mask' in row or not all(mask)) else None,
                'emission_intensity': None}
    return {field: samples}


def target_shape(target):
    if not isinstance(target, dict) or not isinstance(target.get('layer'), str) or target['layer'] not in LAYERS:
        raise ValueError('Unsupported pixel layer')
    scope = target.get('scope')
    keys = {'tileID', 'layer', 'scope'}
    if scope == 'flip':
        keys.add('flip')
        if type(target.get('flip')) is not int or not 0 <= target['flip'] < 4:
            raise ValueError('Expected flip index 0 to 3')
    elif scope == 'context':
        keys.add('name')
        if not isinstance(target.get('name'), str):
            raise ValueError('Expected an existing named context')
    elif scope != 'default':
        raise ValueError('Unknown pixel target scope')
    if keys != set(target):
        raise ValueError('Invalid pixel target fields')
    if not isinstance(target['tileID'], str) or not re.fullmatch(r'v1:4bpp:[0-9a-f]{16}', target['tileID']):
        raise ValueError('Expected exact 4bpp runtime tile ID')


def storage(target):
    table = 'tile_contexts' if target['scope'] == 'context' else 'assets'
    name = LAYERS[target['layer']].field
    if target['scope'] == 'flip':
        name = f"flip_{FLIPS[target['flip']]}_{name}"
    return table, name


def record_index(document, table, target):
    ids = [i for i, row in enumerate(document.get(table, [])) if row['tile_hash'] == target['tileID']
           and (table != 'tile_contexts' or row['name'] == target['name'])]
    if len(ids) > 1:
        raise ValueError('Ambiguous profile record')
    return ids[0] if ids else None


def source_token(token):
    if token.startswith('context '):
        return 'context', json.loads(token[8:])
    if token.startswith('flip '):
        return 'flip', int(token[5:])
    if token.startswith('default_missing_flip ') or token == 'default':
        return 'default', None
    if token in ('unresolved_facing', 'not_doorway'):
        return token, None
    raise ValueError('Unknown native pixel source')


def source_option(target, row):
    _, field = storage(target)
    return dict(target=target, samples=layer_samples(row,target['layer'],field),
                sampling=row.get(field+'_sampling', 'nearest'),
                normal_ignore_transform=target['scope']=='flip' or row.get('normal_ignore_tile_transform',False))


def patch_layers(text, document, edits):
    expected = deepcopy(document)
    newline = '\r\n' if '\r\n' in text else '\n'
    serialize = lambda value: json.dumps(value, ensure_ascii=False)
    headers = list(re.finditer(r'(?m)^[ \t]*\[', text))
    tables = {}
    for table in {storage(target)[0] for target, _ in edits}:
        record = re.compile(rf'\[\[{table}\]\][ \t]*(?:#|\r?\n|\Z)')
        records = [(m.start(), headers[i+1].start() if i+1 < len(headers) else len(text))
                   for i, m in enumerate(headers) if record.match(text, m.end()-1)]
        rows = document.get(table, [])
        if len(records) != len(rows):
            raise ValueError('Could not locate exact profile table records')
        lookup = defaultdict(list)
        for i, row in enumerate(rows):
            lookup[row['tile_hash'], row.get('name') if table == 'tile_contexts' else None].append(i)
        tables[table] = records, lookup
    schema = document['schema_version']
    groups, tail, removals = defaultdict(list), [], defaultdict(list)
    for target, samples in edits:
        table, field = storage(target)
        layer = target['layer']
        if samples is not None:
            schema = max(schema, LAYERS[layer].minimum_schema(samples))
        indices = tables[table][1][target['tileID'], target.get('name')]
        if len(indices) > 1:
            raise ValueError('Ambiguous profile record')
        if not indices:
            if target['scope'] != 'default' or samples is None:
                raise ValueError('Pixel edits cannot create new contexts or variant records')
            fields = {k:v for k,v in layer_fields({},layer,field,samples).items() if v is not None}
            tail.append(f'{newline}[[{table}]]{newline}tile_hash = "{target["tileID"]}"{newline}')
            tail.extend(f'{k} = {serialize(v)}{newline}' for k,v in fields.items())
            expected.setdefault(table, []).append({'tile_hash': target['tileID'], **fields})
        else:
            groups[table,indices[0]].append((layer,field,samples))
    replacements = []
    for (table,index), updates in groups.items():
        start, end = tables[table][0][index]
        block, row = text[start:end], expected[table][index]
        additions=[]
        for k, v in (pair for layer,field,samples in updates for pair in layer_fields(row,layer,field,samples).items()):
            if k in row and row[k] == v:
                continue
            if k in row:
                raw_value = r'"[0-9a-f]{16}"' if k=='doorframe_mask' else r'\[[^\r\n]*?\]'
                line = re.compile(rf'(?m)^([ \t]*{k}[ \t]*=[ \t]*){raw_value}([ \t]*(?:#[^\r\n]*)?)(?=\r?$)')
                block, n = line.subn(lambda m: (m[1]+serialize(v) if v is not None else '')+m[2], block)
                if n != 1:
                    raise ValueError('Could not locate exact authored pixel assignment')
            elif v is not None:
                additions.append(f'{k} = {serialize(v)}{newline}')
            if v is None: row.pop(k,None)
            else: row[k]=v
        if additions:
            # A newly added color mask must follow existing/new RGBA.
            block += ('' if block.endswith('\n') else newline)+''.join(additions)
        if set(row)=={'tile_hash'} and table=='assets':
            # A bare asset record cannot pass the runtime parser. Remove its
            # two structural lines, leaving its comments byte-for-byte.
            block = re.sub(r'(?m)^[ \t]*(?:\[\[assets\]\]|tile_hash[ \t]*=[ \t]*"[^"]+")[ \t]*', '', block)
            removals[table].append(index)
        replacements.append((start,end,block))
    for table, indices in removals.items():
        for index in sorted(indices,reverse=True): del expected[table][index]
        if not expected[table]: del expected[table]
    chunks, cursor = [], 0
    for start,end,block in sorted(replacements):
        chunks.extend((text[cursor:start],block))
        cursor=end
    text = ''.join([*chunks,text[cursor:],*tail])
    if schema != document['schema_version']:
        text, n = re.subn(r'(?m)^([ \t]*schema_version[ \t]*=[ \t]*)([0-9][0-9_]*)(?=[ \t]*(?:#|\r?$))',
                          lambda m: m[1]+str(schema), text, count=1)
        if n != 1:
            raise ValueError('Could not safely upgrade the profile schema')
        expected['schema_version'] = schema
    parsed = tomllib.loads(text)
    if parsed != expected:
        raise ValueError('Pixel edit changed unrelated profile data; nothing saved')
    return text.encode(), parsed


def patch_layer(text, document, target, samples):
    return patch_layers(text, document, [(target,samples)])


class RoomPixels:
    def __init__(self, workspace):
        self.workspace = workspace
        self.store = workspace.store
        self.build_lock = threading.Lock()
        self.binary = None

    def _binary(self):
        root = Path(__file__).resolve().parents[3]
        source = Path(__file__).with_name('alttp_profile_validate.cpp')
        with self.build_lock:
            if self.binary:
                return self.binary
            digest = hashlib.sha256()
            for path in (source, *sorted((root/'remaster/runtime').glob('*.h'))):
                digest.update(path.name.encode()+b'\0'+path.read_bytes())
            folder = self.workspace.cache / 'pixel-validator' / digest.hexdigest()[:24]
            folder.mkdir(parents=True, exist_ok=True)
            binary = folder / 'profile-validator'
            if not binary.is_file():
                with tempfile.TemporaryDirectory(dir=folder) as tmp:
                    out = Path(tmp) / 'validator'
                    result = calculation_process(['c++', '-std=c++17', '-O2', str(source), '-o', str(out)],
                                                 cwd=root, timeout=120)
                    if result.returncode:
                        raise ValueError('Could not build pixel source validator: ' + result.stderr[-3000:])
                    os.replace(out, binary)
            self.binary = binary
            return binary

    def _placement(self, at):
        self._guard_shape(at)
        raw, snapshot = self.workspace._snapshot(at['room'])
        cell = self._guard_cell(at, raw, snapshot)
        return [c for layer in snapshot.cells for c in layer if c.tile_hash == cell.tile_hash]

    def _guard_shape(self, at):
        if not isinstance(at, dict) or set(at) != COORDINATE_FIELDS:
            raise ValueError('Expected exact ROM placement guard')
        self.workspace.room_id(at['room'])
        bg, x, y = (at[k] for k in ('background', 'x', 'y'))
        if type(bg) is not int or bg not in (0, 1) or any(type(n) is not int or not 0 <= n < 64 for n in (x, y)):
            raise ValueError('Expected BG1/BG2 coordinates within 64×64')
        if type(at['word']) is not int or not 0 <= at['word'] <= 65535:
            raise ValueError('Expected exact PPU word')
        if (not isinstance(at['tileID'], str) or not re.fullmatch(r'v1:4bpp:[0-9a-f]{16}', at['tileID']) or
                not isinstance(at['snapshot_key'], str) or not re.fullmatch(r'[0-9a-f]{20}', at['snapshot_key'])):
            raise ValueError('Expected exact tile ID and ROM snapshot key')

    @staticmethod
    def _guard_cell(at, raw, snapshot):
        bg, x, y = (at[k] for k in ('background', 'x', 'y'))
        cell = snapshot.cell(bg, x, y)
        if (raw.parent.parent.name, cell.tile_hash, cell.word) != (at['snapshot_key'], at['tileID'], at['word']):
            raise OffsetConflict('ROM placement changed; reload the room artwork')
        return cell

    def _attest(self, binary, path, at, cells, document, layer):
        tile = at['tileID']
        rows = ''.join(f"{at['room']} {c.layer} {c.x} {c.y} {c.word>>14}\n" for c in cells)
        result = calculation_process([str(binary), '--pixel-sources', str(path), tile, layer], input=rows, timeout=30)
        if result.returncode:
            raise ValueError('Native pixel profile validation rejected input: ' + result.stderr[-3000:])
        tokens = result.stdout.removesuffix('\n').split('\n')
        if len(tokens) != len(cells):
            raise ValueError('Incomplete native pixel source attestation')
        scopes = self._scopes(cells,tokens,layer)
        return self._options(at, document, layer, scopes)

    @staticmethod
    def _scopes(cells, tokens, layer):
        scope_cells = {}
        missing_flip_cells = {}
        choices = {}
        for cell, token in zip(cells, tokens):
            occurrence = cell.layer*4096+cell.y*64+cell.x
            candidate_flip = None
            key = source_token(token)
            if token.startswith('default_missing_flip '):
                candidate_flip = int(token.removeprefix('default_missing_flip '))
                if candidate_flip != cell.word>>14 or layer not in ('height','normal'):
                    raise ValueError('Invalid native missing-variant attestation')
                missing_flip_cells.setdefault(candidate_flip, []).append(occurrence)
            scope_cells.setdefault(key, []).append(occurrence)
            choices[occurrence] = key, candidate_flip
        return scope_cells, missing_flip_cells, choices

    @staticmethod
    def _options(at, document, layer, scopes, index=None, active_only=False):
        tile = at['tileID']
        scope_cells, missing_flip_cells, choices = scopes
        occurrence = at['background']*4096+at['y']*64+at['x']
        if occurrence not in choices:
            raise OffsetConflict('Selected placement no longer exists')
        choice, create_flip = choices[occurrence]

        def option(scope, variant):
            target = dict(tileID=tile, layer=layer, scope=scope)
            if scope != 'default':
                target['flip' if scope == 'flip' else 'name'] = variant
            table, _ = storage(target)
            if index is None:
                idx = record_index(document, table, target)
                row = document[table][idx] if idx is not None else {}
            else:
                row = index.get((table,tile,target.get('name')), {})
            return dict(source_option(target,row), occurrences=scope_cells.get((scope, variant), []))

        if choice[0] == 'unresolved_facing':
            return dict(active=None, options=[], reason='Facing-specific source requires a resolved gameplay facing; not editable here.')
        if choice[0] == 'not_doorway':
            return dict(active=None, options=[], reason='Doorframe masks require this exact asset to have the authored doorway role.')
        active = option(*choice)
        options = [active]
        if active_only:
            return dict(active=active['target'], options=options)
        if choice[0] == 'context':
            # A missing active context never offers shared fallback. Other
            # existing named channel sources may be chosen explicitly.
            options += [option('context', row['name']) for row in document.get('tile_contexts', [])
                        if row['tile_hash'] == tile and row['name'] != choice[1] and LAYERS[layer].field in row]
        elif choice[0] == 'flip':
            default = option('default', None)
            if default['samples'] is not None:
                options.append(default)
        elif create_flip is not None:
            candidate = option('flip', create_flip)
            if candidate['samples'] is not None:
                raise ValueError('Native and stored missing-variant states disagree')
            options.append(dict(candidate, can_initialize_variant=True, occurrences=missing_flip_cells[create_flip]))
        return dict(active=active['target'], options=options,
                    materials=sorted(document.get('materials', {})) if layer=='material' else [])

    @staticmethod
    def _placement_label(at):
        return f'BG{at["background"]+1} ({at["x"]}, {at["y"]})'

    def _batch_input(self, value):
        if not isinstance(value, dict) or set(value) != {'placements','focus','target','samples','profile_path'}:
            raise ValueError('Expected a pinned selection and one typed clipboard layer')
        placements, focus, target = (value[k] for k in ('placements','focus','target'))
        if not isinstance(placements,list) or not 2 <= len(placements) <= 8192 or type(focus) is not int or not 0 <= focus < len(placements):
            raise ValueError('Expected 2–8192 selected placements and a focused placement index')
        target_shape(target)
        samples = LAYERS[target['layer']].validate(value['samples'])
        for at in placements:
            self._guard_shape(at)
        if len({(at['room'],at['snapshot_key']) for at in placements}) != 1:
            raise ValueError('All selected placements must be from the same room snapshot')
        if len({(at['background'],at['x'],at['y']) for at in placements}) != len(placements):
            raise ValueError('Duplicate placement in selected batch')
        return placements,focus,target,samples

    def _batch_sources(self, path, document, placements, focus, target):
        room, layer = placements[0]['room'], target['layer']
        raw, snapshot = self.workspace._snapshot(room)
        stale = []
        for at in placements:
            try:
                self._guard_cell(at, raw, snapshot)
            except OffsetConflict:
                stale.append(self._placement_label(at))
        if stale:
            raise OffsetConflict(f'ROM placement changed for {len(stale)} of {len(placements)} selected placements: '
                                 + ', '.join(stale[:4]) + '; reload the room artwork')
        tiles = {at['tileID'] for at in placements}
        cells = [c for plane in snapshot.cells for c in plane if c.tile_hash in tiles]
        rows = ''.join(f'{c.tile_hash} {room} {c.layer} {c.x} {c.y} {c.word>>14}\n' for c in cells)
        command = [str(self._binary()), '--room-pixel-sources', str(path), layer]
        result = calculation_process(command, input=rows, timeout=30)
        tokens = result.stdout.splitlines()
        if result.returncode or len(tokens) != len(cells):
            raise ValueError('Native pixel profile validation rejected batch: ' + result.stderr[-3000:])
        by_tile = defaultdict(lambda: ([],[]))
        for c,token in zip(cells,tokens):
            scoped, evidence = by_tile[c.tile_hash]
            scoped.append(c)
            evidence.append(token)
        scopes = {tile:self._scopes(*data,layer) for tile,data in by_tile.items()}
        index = {}
        for table in ('assets','tile_contexts'):
            for row in document.get(table, []):
                k = table,row['tile_hash'],row.get('name') if table=='tile_contexts' else None
                if k in index:
                    raise ValueError('Ambiguous profile record')
                index[k] = row
        matches, rejected = {}, []
        focus_active = None
        for i,at in enumerate(placements):
            source = self._options(at,document,layer,scopes[at['tileID']],index,active_only=i!=focus)
            if i == focus:
                focus_active = source['active']
            chosen = next((o for o in source['options'] if o['target']==(target if i==focus else source['active'])),None)
            if chosen is None:
                rejected.append((at, source.get('reason','Focused source is no longer attested')))
                continue
            t = chosen['target']
            k = t['tileID'], t['scope'], t.get('name',t.get('flip'))
            matches.setdefault(k,dict(chosen,matched=[]))['matched'].append(i)
        if rejected:
            details = '; '.join(f'{self._placement_label(at)}: {reason}' for at,reason in rejected[:4])
            raise OffsetConflict(f'{len(rejected)} of {len(placements)} selected placements are not writable: {details}')
        missing = next((o for o in matches.values() if o.get('can_initialize_variant')),None)
        if missing:
            occurrences = set(missing['occurrences'])
            others = [at for i,at in enumerate(placements) if i!=focus and
                      at['background']*4096+at['y']*64+at['x'] in occurrences]
            if others:
                raise ValueError(f'Explicit missing flip would change the active source at {len(others)} other selected placements '
                                 f'(e.g. {self._placement_label(others[0])}); initialize it with a single selection first.')
        return dict(sources=list(matches.values()), active=focus_active)

    def _batch_check(self, value, revision, write=False):
        placements,focus,target,samples = self._batch_input(value)
        store = self.store
        with store.lock:
            if store.refresh()!=revision or not store.profile_path or str(store.profile_path)!=value['profile_path']:
                raise OffsetConflict('Profile or metadata changed; review the retained draft against the latest source')
            destination, baseline, document = store.profile_path, store.profile_bytes, store._profile_document
            sidecar = store._sidecar_snapshot
            with tempfile.TemporaryDirectory(dir=self.workspace.cache) as tmp:
                pinned = Path(tmp) / 'profile.toml'
                pinned.write_bytes(baseline)
                result = self._batch_sources(pinned,document,placements,focus,target)
            if target['layer']=='material' and set(samples)-{''}-set(document.get('materials', {})):
                raise ValueError('Material selectors must name existing profile materials or inherit')
            if write:
                changes = [(o['target'],samples) for o in result['sources'] if o['samples']!=samples]
                def check(staged):
                    checked = self._batch_sources(staged,parsed,placements,focus,target)
                    if ([(o['target'],o['matched']) for o in checked['sources']] !=
                            [(o['target'],o['matched']) for o in result['sources']] or
                            any(o['samples']!=samples for o in checked['sources'])):
                        raise ValueError('Native candidate did not retain every selected pixel source')
                    return checked
                if changes:
                    payload,parsed = patch_layers(baseline.decode(),document,changes)
                    return self._publish(destination,baseline,sidecar,revision,payload,parsed,changes,check)
                result.update(prior_revision=revision,annotations={},sidecar_warning=store.sidecar_warning)
            if (store._sidecar_bytes()!=sidecar or destination.read_bytes()!=baseline):
                raise OffsetConflict('Profile or annotations changed during pixel attestation')
            return dict(result, revision=revision, profile_path=str(destination))

    def attest_batch(self, value, revision):
        return self._batch_check(value, revision)

    def read(self, at, layer='height'):
        if layer not in LAYERS:
            raise ValueError('Unsupported pixel layer')
        cells = self._placement(at)
        with self.store.lock:
            revision = self.store.refresh()
            path, baseline, document = self.store.profile_path, self.store.profile_bytes, self.store._profile_document
        if not path:
            raise ValueError('Open a profile before editing pixels')
        binary = self._binary()
        with tempfile.TemporaryDirectory(dir=self.workspace.cache) as tmp:
            pinned = Path(tmp) / 'profile.toml'
            pinned.write_bytes(baseline)
            result = self._attest(binary, pinned, at, cells, document, layer)
        return dict(result, placement=at, revision=revision, profile_path=str(path))

    def overlay(self, room, layer, snapshot_key, revision):
        """Only authored source samples, not effective geometry or aliases."""
        if layer not in LAYERS or layer == 'height':
            raise ValueError('Unsupported room overlay layer')
        raw, snapshot = self.workspace._snapshot(self.workspace.room_id(room))
        if raw.parent.parent.name != snapshot_key:
            raise OffsetConflict('ROM artwork changed; reload the room')
        with self.store.lock:
            if self.store.refresh() != revision:
                raise OffsetConflict('Profile changed; reload current metadata')
            path, baseline, document = self.store.profile_path, self.store.profile_bytes, self.store._profile_document
        if not path:
            raise ValueError('Open a profile before viewing authored metadata')
        cells = [c for plane in snapshot.cells for c in plane]
        binary = self._binary()
        with tempfile.TemporaryDirectory(dir=self.workspace.cache) as tmp:
            pinned = Path(tmp) / 'profile.toml'
            pinned.write_bytes(baseline)
            rows = ''.join(f'{c.tile_hash} {room} {c.layer} {c.x} {c.y} {c.word>>14}\n' for c in cells)
            process = calculation_process([str(binary),'--room-pixel-sources',str(pinned),layer],input=rows,timeout=30)
        tokens = process.stdout.splitlines()
        if process.returncode or len(tokens) != len(cells):
            raise ValueError('Incomplete native room overlay source attestation: ' + process.stderr[-2000:])
        assets = {row['tile_hash']:row for row in document.get('assets', [])}
        contexts = {(row['tile_hash'],row['name']):row for row in document.get('tile_contexts', [])}
        indices, sources = {}, []
        placements = [None] * 8192
        for cell, token in zip(cells, tokens):
            scope, variant = source_token(token)
            k = cell.tile_hash, scope, variant
            if k not in indices:
                target = dict(tileID=cell.tile_hash,layer=layer,scope=scope)
                if scope in ('unresolved_facing', 'not_doorway'):
                    option = dict(target=target,samples=None)
                else:
                    if scope == 'context':
                        target['name'] = variant
                    if scope == 'flip':
                        target['flip'] = variant
                    row = contexts[(cell.tile_hash,variant)] if scope == 'context' else assets.get(cell.tile_hash,{})
                    option = source_option(target,row)
                indices[k] = len(sources)
                sources.append(option)
            placements[cell.layer*4096+cell.y*64+cell.x] = indices[k]
        if None in placements:
            raise ValueError('Incomplete room overlay placement map')
        return dict(room_id=room,layer=layer,snapshot_key=snapshot_key,revision=revision,profile_path=str(path),
                    sources=sources,placements=placements)

    def save(self, value, revision):
        if isinstance(value,dict) and 'placements' in value:
            return self._batch_check(value,revision,write=True)
        if not isinstance(value, dict) or set(value) != {'placement', 'target', 'samples'}:
            raise ValueError('Expected placement, typed pixel target, and full sample array')
        at, target = value['placement'], value['target']
        target_shape(target)
        layer=target['layer']
        samples = None if value['samples'] is None and layer in RESETTABLE else LAYERS[layer].validate(value['samples'])
        cells = self._placement(at)
        binary = self._binary()
        store = self.store
        with store.lock:
            if store.refresh() != revision or not store.profile_path:
                raise OffsetConflict('Profile or metadata changed; review the retained draft against the latest source')
            destination, baseline, document = store.profile_path, store.profile_bytes, store._profile_document
            sidecar = store._sidecar_snapshot
            with tempfile.TemporaryDirectory(dir=self.workspace.cache) as tmp:
                pinned = Path(tmp) / 'profile.toml'
                pinned.write_bytes(baseline)
                sources = self._attest(binary, pinned, at, cells, document, layer)
            if not any(o['target'] == target for o in sources['options']):
                raise OffsetConflict('Pixel source is not attested for this placement')
            if layer == 'material' and samples is not None and set(samples)-{''}-set(sources['materials']):
                raise ValueError('Material selectors must name existing profile materials or inherit')
            previous = next(o['samples'] for o in sources['options'] if o['target']==target)
            if samples is None and previous is None:
                raise ValueError('No authored layer to reset')
            payload, parsed = patch_layer(baseline.decode(), document, target, samples)
            def check(staged):
                checked = self._attest(binary, staged, at, cells, parsed, layer)
                if not any(o['target'] == target and o['samples'] == samples for o in checked['options']):
                    raise ValueError('Native candidate did not retain the selected pixel source')
                return dict(checked, placement=at)
            return self._publish(destination,baseline,sidecar,revision,payload,parsed,[(target,samples)],check)

    def _publish(self, destination, baseline, sidecar, revision, payload, parsed, changes, check):
        store = self.store
        annotations, next_tiles = {}, None
        mirror_stage = nullcontext()
        for target,samples in changes:
            if target['layer'] == 'doorframe':
                # In contrast to the other layers, the exact doorway mask is
                # mirrored by the existing semantic store. Stage both files
                # before the profile commit; never roll the profile back.
                from alttp_tile_semantic_atlas import validate_annotation
                tile = target['tileID']
                annotation = dict(store.tiles[tile])
                if samples is None:
                    annotation.pop('doorframe_mask',None)
                else:
                    annotation['doorframe_mask'] = parsed['assets'][record_index(parsed,'assets',target)]['doorframe_mask']
                annotations[tile] = validate_annotation(annotation,allow_incomplete=True)
        if annotations:
            next_tiles = {**store.tiles, **annotations}
            mirror_payload = store._sidecar_payload(next_tiles)
            mirror_stage = store._stage(store.path,mirror_payload)
        with mirror_stage as mirror, store._stage(destination, payload) as staged:
            checked = check(staged)
            if staged.read_bytes() != payload:
                raise ValueError('Staged pixel profile changed during validation; nothing saved')
            if store.refresh() != revision or store.profile_path != destination or store._sidecar_bytes() != sidecar or destination.read_bytes() != baseline:
                raise OffsetConflict('Profile or annotations changed on disk; no pixels saved')
            os.replace(staged, destination)
            store.profile_bytes, store._profile_document = payload, parsed
            if mirror is not None:
                store.tiles = next_tiles
                try:
                    if destination.read_bytes()!=payload:
                        raise ValueError('profile changed after commit; mirror will be rebuilt from current data')
                    store._publish_sidecar(mirror,sidecar,mirror_payload)
                    store.sidecar_warning=None
                except (OSError,ValueError) as error:
                    store._warn_sidecar(error)
            store._refresh_signature = None
            return dict(checked, revision=store.revision(), prior_revision=revision, profile_path=str(destination),
                        sidecar_warning=store.sidecar_warning, annotations=annotations)
