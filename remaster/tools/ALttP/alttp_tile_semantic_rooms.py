"""ROM-default dungeon workspace for the Map and Room Tile Editor.

No emulator visits or save states are used. The reference room loader expands
ROM objects; the portable runtime adapter supplies geometry, not a Python solver.
"""
from __future__ import annotations

import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import signal
import struct
import subprocess
import tempfile
import threading
import time
import tomllib
from contextlib import contextmanager
from copy import deepcopy

from alttp_room_geometry import RoomSnapshot, RAW_VRAM_OFFSET
from alttp_tile_height_offsets import OffsetConflict, parse_scalar_edit


class RoomCalculationCancelled(ValueError):
    pass


class RoomHeightJob:
    def __init__(self, room, revision, snapshot_key):
        self.room, self.revision, self.snapshot_key = room, revision, snapshot_key
        self.expires = time.monotonic() + 30  # Reservation that never starts (e.g. closed tab).
        self.running = False
        self.cancelled = threading.Event()
        self._launch_lock = threading.Lock()
        self.client_disconnected = None

    def cancel(self):
        with self._launch_lock:
            self.cancelled.set()

    def launch(self, args, **kwargs):
        with self._launch_lock:
            self.check()
            return subprocess.Popen(args, **kwargs)

    def check(self):
        if self.cancelled.is_set() or (self.client_disconnected and self.client_disconnected()):
            raise RoomCalculationCancelled('Room height calculation cancelled')
        if time.monotonic() >= self.expires:
            raise TimeoutError('Room height calculation timed out')


@contextmanager
def calculation_lock(lock, job):
    if not job:
        with lock:
            yield
        return
    job.check()
    while not lock.acquire(timeout=.05):
        job.check()
    try:
        job.check()
        yield
    finally:
        lock.release()


def calculation_process(args, *, timeout, job=None, **kwargs):
    if not job:
        return subprocess.run(args, capture_output=True, text=True, timeout=timeout, **kwargs)
    deadline = time.monotonic() + timeout
    # Only the owning request thread touches this process. Its private process
    # group also covers c++ driver children, which could otherwise retain pipes.
    with job.launch(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                    text=True, start_new_session=True, **kwargs) as process:
        def stop(sig):
            try:
                os.killpg(process.pid, sig)
            except ProcessLookupError:
                pass

        try:
            while True:
                job.check()
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise subprocess.TimeoutExpired(args, timeout)
                try:
                    out, err = process.communicate(timeout=min(.05, remaining))
                    job.check()
                    return subprocess.CompletedProcess(args, process.returncode, out, err)
                except subprocess.TimeoutExpired:
                    continue
        except BaseException:
            stop(signal.SIGTERM)
            try:
                process.communicate(timeout=.25)
            except subprocess.TimeoutExpired:
                stop(signal.SIGKILL)
                process.communicate()  # Drain and reap before unlocking the workspace/build.
            raise


class RoomWorkspace:
    def __init__(self, store, room_index, renderer, cache, solver=None):
        self.store = store
        self.room_index = room_index
        self.renderer = Path(renderer).resolve() if renderer else None
        self.cache = Path(cache).resolve()
        self.solver = Path(solver).resolve() if solver else None
        self.lock = threading.RLock()
        self._snapshot_lock = threading.Lock()
        self._jobs_lock = threading.Condition(threading.Lock())
        self._jobs = {}
        self._jobs_closed = False
        self._results = {}
        self._failures = {}
        self._renderer_signature = None
        self._renderer_fingerprint = None

    def catalog(self):
        connection = self.room_index.connect()
        try:
            rows = {row['room_id']: dict(row) for row in connection.execute(
                'SELECT room_id, status, detail FROM room_status ORDER BY room_id')}
        finally:
            connection.close()
        for room, detail in self._failures.copy().items():
            rows[room] = dict(room_id=room, status='unsupported', detail=detail)
        return dict(source='rom-default', rooms=[rows.get(i, dict(room_id=i,
                    status='unavailable', detail='No room index entry')) for i in range(320)],
                    renderer_available=bool(self.renderer and self.renderer.is_file()))

    @staticmethod
    def room_id(room):
        if type(room) is not int or not 0 <= room < 320:
            raise ValueError('Room must be an integer from 0 to 319')
        return room

    def _snapshot(self, room, job=None):
        with calculation_lock(self._snapshot_lock, job):
            return self._read_snapshot(room, job)

    def _read_snapshot(self, room, job):
        self.room_id(room)
        if not self.renderer or not self.renderer.is_file():
            raise ValueError('ROM room renderer unavailable; supply --room-renderer')
        rom_path = self.renderer.parent / 'zelda3.sfc'
        assets_path = self.renderer.parent / 'zelda3_assets.dat'
        signatures = []
        for path in (self.renderer, rom_path, assets_path):
            stat = path.stat()
            signatures.append((stat.st_mtime_ns, stat.st_size, stat.st_ino))
        if signatures != self._renderer_signature:
            from build_alttp_room_renderer import rom_bytes
            rom = rom_bytes(rom_path)
            if hashlib.sha256(rom).hexdigest() != self.store.rom_sha256:
                raise ValueError('Room renderer ROM fingerprint differs from selected atlas/profile')
            # A cache built by earlier code did not exclude ALTTP_ROUTE_SEED.
            # Do not use those snapshots as evidence of a native default start.
            digest = hashlib.sha256(b'rom-default-door-inventory-v2\0' + self.renderer.read_bytes() + rom)
            with assets_path.open('rb') as source:
                for chunk in iter(lambda: source.read(1024*1024), b''):
                    digest.update(chunk)
            self._renderer_fingerprint = digest.hexdigest()
            self._renderer_signature = signatures
        fingerprint = self._renderer_fingerprint
        folder = self.cache / fingerprint[:20] / f'{room:03x}'
        raw = folder / 'room.raw'
        if (not all(Path(str(raw) + suffix).is_file() for suffix in ('', '.attr', '.prov')) or
                not (folder / 'renderer.txt').is_file()):
            folder.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=folder.parent, prefix=f'{room:03x}-') as directory:
                pending = Path(directory) / 'room.raw'
                env = {k: v for k, v in os.environ.items() if k != 'ALTTP_ROUTE_SEED'}
                result = calculation_process([str(self.renderer), '--linked', hex(room), str(pending),
                                              '-1', '0', '0', '0'], cwd=self.renderer.parent,
                                             timeout=90, env=env, job=job)
                if result.returncode:
                    message = 'ROM room reconstruction failed: ' + result.stderr.strip()[-1500:]
                    self._failures[room] = message
                    raise ValueError(message)
                if 'diagnostic_route_seed' in result.stderr:
                    raise ValueError('ROM-default reconstruction must not use a diagnostic route seed')
                snapshot = RoomSnapshot.read(pending)
                if snapshot.room != room:
                    raise ValueError('Renderer returned the wrong room')
                if not all(Path(str(pending) + suffix).is_file() for suffix in ('.attr', '.prov')):
                    raise ValueError('Renderer needs ALTPAT1 attributes and ALTPRV1 provenance support')
                marker = Path(directory) / 'renderer.txt'
                marker.write_text(result.stdout)
                if job:
                    job.check()
                folder.mkdir(exist_ok=True)
                for item in Path(directory).iterdir():
                    if item != marker:
                        os.replace(item, folder / item.name)
                os.replace(marker, folder / marker.name)
        snapshot = RoomSnapshot.read(raw)
        if snapshot.room != room:
            raise ValueError('Cached ROM reconstruction belongs to another room; rebuild the room cache')
        return raw, snapshot

    @staticmethod
    def _default_seed(room, raw):
        """Use only a settled reference snapshot with a native entrance to this room."""
        try:
            detail = (raw.parent / 'renderer.txt').read_text()
            state = json.loads(Path(str(raw) + '.state.json').read_text())
        except (OSError, ValueError):
            return []
        match = re.fullmatch(r'room=([0-9a-f]+) entrance=(\d+) source_room=([0-9a-f]+) theme=\d+ main=7 sub=0 forced_lit=[01]\s*', detail)
        if (not match or int(match[1], 16) != room or int(match[3], 16) != room or
                not isinstance(state, dict) or state.get('format') != 'alttp-room-traversal-state-v1' or
                state.get('room_id') != room or state.get('entrance') != int(match[2]) or state.get('collision_mode') != 0):
            return []
        xy, plane = state.get('link_xy'), state.get('plane')
        if (not isinstance(xy, list) or len(xy) != 2 or type(plane) is not int or plane not in (0, 1) or
                any(type(v) is not int or not 0 <= v <= limit for v, limit in zip(xy, (496, 487)))):
            return []
        return list(map(str, (*xy, plane)))

    def _solve(self, binary, raw, profile, seed, job=None):
        return calculation_process([str(binary), str(raw), str(raw)+'.attr', str(raw)+'.prov',
                                    str(profile), str(self.renderer.parent / 'zelda3.sfc'), *seed],
                                   timeout=120, job=job)

    @staticmethod
    def _door_inventory_key(raw):
        sidecar = Path(str(raw) + '.dungeon-ingress.bin')
        try:
            # Bounded read: do not trust a cached/external renderer's length.
            with sidecar.open('rb') as source:
                payload = source.read(159)
        except FileNotFoundError:
            return None # explicit legacy absence, not an attested empty inventory
        if len(payload) not in (122, 158):
            raise ValueError('Invalid ROM room door inventory size')
        return hashlib.sha256(payload).hexdigest()

    def _solve_snapshot_key(self, raw):
        return self._snapshot_identity(raw, self._door_inventory_key(raw))

    @staticmethod
    def _snapshot_identity(raw, inventory):
        # Keep the renderer/profile revision contracts, but reject a pending
        # request made against a different door snapshot, even for the same art.
        renderer_key = raw.parent.parent.name
        if inventory is None:
            return renderer_key
        return hashlib.sha256((renderer_key + ':' + inventory).encode()).hexdigest()[:20]

    def _validate_door_evidence(self, raw, inventory, data):
        if self._door_inventory_key(raw) != inventory:
            raise OffsetConflict('ROM room door inventory changed; reload the room')
        if inventory is not None and (not isinstance(data.get('doorSeeds'), dict) or
                not isinstance(data.get('unresolved_door_room_datums_by_bg'), list) or
                len(data['unresolved_door_room_datums_by_bg']) != 2 or
                any(not isinstance(bg, list) for bg in data['unresolved_door_room_datums_by_bg'])):
            raise ValueError('Height adapter does not support the ROM room door inventory and datum provenance')
        if inventory is None and not isinstance(data.get('doorSeeds'), dict):
            data['doorSeeds'] = dict(available=False, completeInventory=False, records=[])

    def _solver_binary(self, job=None):
        if job:
            job.check()
        if self.solver:
            if not self.solver.is_file():
                raise ValueError('Room height adapter unavailable: ' + str(self.solver))
            return self.solver
        root = Path(__file__).resolve().parents[3]
        source = Path(__file__).with_name('alttp_editor_room.cpp')
        inputs = [source, root / 'sha256.cpp', *sorted((root / 'remaster/runtime').glob('*.h'))]
        digest = hashlib.sha256()
        for item in inputs:
            digest.update(item.name.encode())
            digest.update(item.read_bytes())
        folder = self.cache / 'solver'
        folder.mkdir(parents=True, exist_ok=True)
        binary = folder / 'room-editor'
        stamp = folder / 'source.sha256'
        key = digest.hexdigest()
        with (folder / 'build.lock').open('a') as lock:
            if job:
                while True:
                    job.check()
                    try:
                        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                        break
                    except BlockingIOError:
                        job.cancelled.wait(.05)
            else:
                fcntl.flock(lock, fcntl.LOCK_EX)
            if not binary.is_file() or not stamp.is_file() or stamp.read_text() != key:
                pending = folder / 'room-editor.pending'
                try:
                    result = calculation_process(['c++', '-std=c++17', '-O2', '-DNDEBUG', str(source), '-o', str(pending)],
                                                 cwd=root, timeout=180, job=job)
                    if result.returncode:
                        raise ValueError('Could not build room height adapter: ' + result.stderr[-4000:])
                    with self._jobs_lock:
                        if job:
                            job.check()
                        os.replace(pending, binary)
                        stamp.write_text(key)
                finally:
                    pending.unlink(missing_ok=True)
        return binary

    @staticmethod
    def artwork(snapshot):
        assets = {}
        for bg in range(2):
            for cell in snapshot.cells[bg]:
                if cell.tile_hash in assets:
                    continue
                address = (snapshot.layers[bg][1] + (cell.word & 1023) * 16) & 32767
                pixels = []
                for y in range(8):
                    low, high = snapshot.vram[(address+y)&32767], snapshot.vram[(address+y+8)&32767]
                    for x in range(8):
                        bit = 7-x
                        pixels.append(((low >> bit)&1) | (((low >> (bit+8))&1)<<1) |
                                      (((high >> bit)&1)<<2) | (((high >> (bit+8))&1)<<3))
                assets[cell.tile_hash] = pixels
        return assets

    @classmethod
    def _artwork_data(cls, raw, snapshot):
        cgram = struct.unpack_from('<256H', raw.read_bytes(), RAW_VRAM_OFFSET + 65536)
        return dict(assets=cls.artwork(snapshot),
                    palette=[[(v&31)*255//31, ((v>>5)&31)*255//31, ((v>>10)&31)*255//31] for v in cgram],
                    renderer_detail=(raw.parent / 'renderer.txt').read_text())

    def preview(self, room):
        raw, snapshot = self._snapshot(room)
        return dict(room_id=room, source='rom-default', snapshot_key=self._solve_snapshot_key(raw),
                    cells=[dict(background=c.layer, x=c.x, y=c.y, tile_hash=c.tile_hash, word=c.word)
                           for layer in snapshot.cells for c in layer],
                    **self._artwork_data(raw, snapshot))

    def _prune_jobs(self):
        now = time.monotonic()
        for token, job in list(self._jobs.items()):
            if not job.running and now >= job.expires:
                del self._jobs[token]

    def reserve_heights(self, room, revision, snapshot_key):
        self.room_id(room)
        if not isinstance(revision, str) or not re.fullmatch(r'[0-9a-f]{64}', revision):
            raise ValueError('Expected the current profile revision')
        if not isinstance(snapshot_key, str) or not re.fullmatch(r'[0-9a-f]{20}', snapshot_key):
            raise ValueError('Expected a ROM artwork snapshot key')
        with self._jobs_lock:
            self._prune_jobs()
            if self._jobs_closed or len(self._jobs) >= 32:
                raise RuntimeError('Room height jobs are busy; retry shortly')
            token = secrets.token_urlsafe(24)
            self._jobs[token] = RoomHeightJob(room, revision, snapshot_key)
            return token

    def cancel_heights(self, token):
        with self._jobs_lock:
            job = self._jobs.get(token)
            if job:
                job.cancel()
                if not job.running:
                    del self._jobs[token]

    def run_heights(self, token, client_disconnected=None):
        with self._jobs_lock:
            self._prune_jobs()
            job = self._jobs.get(token)
            if not job:
                raise RoomCalculationCancelled('Room height job expired or was cancelled; recalculate to retry')
            if job.running:
                raise ValueError('Room height job already started')
            job.running = True
            job.client_disconnected = client_disconnected
            # More than a full renderer/build/solve cycle, including queue time.
            job.expires = time.monotonic() + 420
        try:
            return self.calculate(job.room, job)
        finally:
            with self._jobs_lock:
                del self._jobs[token]
                self._jobs_lock.notify_all()

    def close(self):
        with self._jobs_lock:
            self._jobs_closed = True
            for token, job in list(self._jobs.items()):
                job.cancel()
                if not job.running:
                    del self._jobs[token]
            # Running threads signal only after their subprocesses are reaped.
            self._jobs_lock.wait_for(lambda: not self._jobs, timeout=2)

    def _publish_result(self, revision, job, key, data):
        if not job:
            self._results = {key: data}
            return data
        with calculation_lock(self.store.lock, job):
            if self.store.refresh() != revision:
                raise OffsetConflict('Profile/metadata changed; recalculate room heights')
            with self._jobs_lock:
                job.check()
                self._results = {key: data}  # Never publish interrupted output; bound memory.
        return data

    def calculate(self, room, job=None):
        with calculation_lock(self.lock, job):
            with calculation_lock(self.store.lock, job):
                revision = self.store.refresh()
                profile = self.store.profile_bytes
                profile_path = self.store.profile_path
                obstacle_groups = deepcopy((self.store._profile_document or {}).get('obstacle_groups', []))
            if job and revision != job.revision:
                raise OffsetConflict('Profile/metadata changed; recalculate room heights')
            if not profile_path:
                raise ValueError('Open a profile before calculating room heights')
            raw, snapshot = self._snapshot(room, job) if job else self._snapshot(room)
            door_inventory = self._door_inventory_key(raw)
            snapshot_key = self._snapshot_identity(raw, door_inventory)
            if job and job.snapshot_key != snapshot_key:
                raise OffsetConflict('ROM artwork changed; reload the room before calculating heights')
            binary = self._solver_binary(job) if job else self._solver_binary()
            seed = self._default_seed(room, raw)
            key = (room, revision, snapshot_key, binary.stat().st_mtime_ns,
                   door_inventory, tuple(seed), os.environ.get('S9X_REMASTER_EXPERIMENTAL_TILE_WALLS', ''))
            if key in self._results:
                return self._publish_result(revision, job, key, self._results[key])
            # Isolate an immutable profile snapshot from concurrent/external writes.
            with tempfile.TemporaryDirectory(dir=self.cache, prefix='calculate-') as directory:
                pinned = Path(directory) / 'profile.toml'
                pinned.write_bytes(profile)
                result = self._solve(binary, raw, pinned, seed, job) if job else self._solve(binary, raw, pinned, seed)
            if result.returncode:
                raise ValueError('Room calculation failed: ' + result.stderr.strip()[-3000:])
            data = json.loads(result.stdout)
            self._validate_door_evidence(raw, door_inventory, data)
            if data.get('format') != 'alttp-room-editor-solve-v1' or data.get('room_id') != room:
                raise ValueError('Height adapter returned the wrong room')
            if data.get('visual_model') is not None and data.get('profile_sha256') != hashlib.sha256(profile).hexdigest():
                raise ValueError('Height adapter returned scene claims for a different profile')
            cells = data.get('cells')
            if (not isinstance(cells, list) or len(cells) != 8192 or
                    any(not isinstance(cell, dict) or (cell.get('background'), cell.get('x'), cell.get('y')) !=
                        (index//4096, index%64, (index%4096)//64) for index, cell in enumerate(cells))):
                raise ValueError('Height adapter returned an incomplete or misordered room')
            data.update(revision=revision, profile_path=str(profile_path), source='rom-default', snapshot_key=snapshot_key,
                        obstacle_groups=obstacle_groups,
                        **self._artwork_data(raw, snapshot),
                        experimental_tile_walls=os.environ.get('S9X_REMASTER_EXPERIMENTAL_TILE_WALLS') == '1')
            return self._publish_result(revision, job, key, data)

    def save(self, value, revision):
        if not isinstance(value, dict):
            raise ValueError('Expected a room-offset edit object')
        room = self.room_id(value['room'])
        entries = value['values']
        if not isinstance(entries, list) or not 0 < len(entries) <= 8192:
            raise ValueError('Expected 1 to 8192 room placements')
        with self.lock:
            raw, snapshot = self._snapshot(room)
            door_inventory = self._door_inventory_key(raw)
            if 'snapshot_key' in value and value['snapshot_key'] != self._snapshot_identity(raw, door_inventory):
                raise OffsetConflict('Room artwork changed; reload before saving')
            targets = {}
            for entry in entries:
                if not isinstance(entry, dict) or set(entry)-{'word'} != {'background', 'x', 'y', 'tile_hash', 'hflip', 'vflip', 'offset'}:
                    raise ValueError('Expected coordinates, artwork identity, flips, and offset')
                bg, x, y = (entry[k] for k in ('background', 'x', 'y'))
                if type(bg) is not int or bg not in (0, 1) or any(type(n) is not int or not 0 <= n < 64 for n in (x, y)):
                    raise ValueError('Expected BG1/BG2 coordinates within 64×64')
                cell = snapshot.cell(bg, x, y)
                if (type(entry['hflip']) is not bool or type(entry['vflip']) is not bool or
                        ('word' in entry and (type(entry['word']) is not int or entry['word'] != cell.word)) or
                    (entry['tile_hash'], entry['hflip'], entry['vflip']) != (cell.tile_hash, cell.hflip, cell.vflip)):
                    raise ValueError('Room artwork changed; reload before saving')
                offset = entry['offset']
                if offset is not None and (type(offset) is not int or not -32767 <= offset <= 32767 or offset == 255):
                    raise ValueError('Offset must be an integer from -32767 to 32767 except reserved 255, or null to clear')
                at = (bg, x, y)
                if at in targets and targets[at] != entry:
                    raise ValueError('Conflicting edits for the same placement')
                targets[at] = entry
            self.store.refresh()
            with self.store.lock:
                store = self.store
                if revision != store.revision():
                    raise OffsetConflict('Profile/metadata changed; recalculate before saving')
                if not store.profile_path:
                    raise ValueError('Open a profile before saving room offsets')
                baseline = store.profile_bytes
                old = store._profile_document
                rows = iter(old.get('room_offsets', []))
                def replace(match):
                    row = next(rows)
                    return '' if row['room'] == room and (row['background'], row['x'], row['y']) in targets else match.group()
                text = re.sub(r'(?ms)^\[\[room_offsets\]\][^\n]*\n.*?(?=^\[|\Z)', replace, baseline.decode())
                for (bg, x, y), entry in sorted(targets.items()):
                    if entry['offset'] is None:
                        continue
                    text += (f'\n[[room_offsets]]\nroom = {room}\nbackground = {bg}\nx = {x}\ny = {y}\n'
                             f'tile_hash = "{entry["tile_hash"]}"\nhflip = {str(entry["hflip"]).lower()}\n'
                             f'vflip = {str(entry["vflip"]).lower()}\noffset = {entry["offset"]}\n')
                # Keep in sync with the native room-offset schema.
                text = re.sub(r'(?m)^schema_version\s*=\s*\d+\s*$',
                              f'schema_version = {max(43, old["schema_version"])}', text, count=1)
                parsed = parse_scalar_edit(text, baseline.decode(), old, 'room_offsets')
                if any(parsed.get(k) != old.get(k) for k in set(parsed)|set(old) if k not in ('schema_version', 'room_offsets')):
                    raise ValueError('Room offset edit changed unrelated profile data')
                pending = None
                try:
                    with tempfile.NamedTemporaryFile(dir=store.profile_path.parent, prefix=store.profile_path.name+'.',
                                                     suffix='.tmp', delete=False) as out:
                        pending = out.name
                        out.write(text.encode())
                        out.flush()
                        os.fsync(out.fileno())
                    validation = self._solve(self._solver_binary(), raw, pending, self._default_seed(room, raw))
                    if validation.returncode:
                        raise ValueError('Native profile validation rejected room edit: ' + validation.stderr[-3000:])
                    checked = json.loads(validation.stdout)
                    self._validate_door_evidence(raw, door_inventory, checked)
                    checked_cells = checked.get('cells', [])
                    if len(checked_cells) != 8192:
                        raise ValueError('Native room validation returned incomplete placements')
                    for (bg, x, y), entry in targets.items():
                        cell = checked_cells[bg*4096+y*64+x]
                        if entry['offset'] is not None and (not cell.get('authored_applied') or cell.get('base') != entry['offset']):
                            raise ValueError(f'BG{bg+1} ({x}, {y}) cannot accept that room base in this state; no changes saved')
                    if store.profile_path.read_bytes() != baseline:
                        raise OffsetConflict('Profile changed on disk; recalculate before saving (' +
                                             hashlib.sha256(baseline).hexdigest()[:12] + ' → ' +
                                             hashlib.sha256(store.profile_path.read_bytes()).hexdigest()[:12] + ')')
                    os.replace(pending, store.profile_path)
                finally:
                    if pending and os.path.exists(pending):
                        os.unlink(pending)
                store.profile_bytes = text.encode()
                store._profile_document = parsed
                self._results.clear()
                return dict(revision=store.revision(), saved=len(targets), room_id=room,
                            cells=checked_cells, **self._height_evidence(checked))

    @staticmethod
    def _height_evidence(solve):
        return {key: solve.get(key) for key in ('limitations', 'boundary', 'visual_model', 'authoring_summary',
                                                'profile_sha256', 'doorSeeds', 'unresolved_door_room_datums_by_bg')}

    def save_obstacle_group(self, value, revision):
        """Author an exact BG footprint; never derive supports from room geometry."""
        from alttp_authored_obstacles import validate_groups
        if not isinstance(value, dict) or set(value) != {'room', 'name', 'existing', 'members'}:
            raise ValueError('Expected room, name, existing group name (or null), and members')
        room = self.room_id(value['room'])
        entries = value['members']
        if not isinstance(entries, list) or not 1 <= len(entries) <= 4096:
            raise ValueError('Select 1 to 4096 members from one background')
        with self.lock:
            raw, snapshot = self._snapshot(room)
            positions, backgrounds, members = set(), set(), []
            for entry in entries:
                if not isinstance(entry, dict) or set(entry) != {'background', 'x', 'y', 'tile_hash', 'hflip', 'vflip', 'z', 'support_contact'}:
                    raise ValueError('Expected exact placement identity, Z, and support contact for every member')
                bg, x, y = (entry[k] for k in ('background', 'x', 'y'))
                if type(bg) is not int or bg not in (0, 1) or any(type(n) is not int or not 0 <= n < 64 for n in (x, y)):
                    raise ValueError('Invalid room member coordinates')
                cell = snapshot.cell(bg, x, y)
                if any(type(entry[k]) is not bool for k in ('hflip', 'vflip', 'support_contact')) or (
                        entry['tile_hash'], entry['hflip'], entry['vflip']) != (cell.tile_hash, cell.hflip, cell.vflip):
                    raise ValueError('Room artwork changed; reselect the footprint')
                if (x, y) in positions:
                    raise ValueError('Duplicate obstacle member position')
                positions.add((x, y))
                backgrounds.add(bg)
                members.append({k: entry[k] for k in ('tile_hash', 'x', 'y', 'hflip', 'vflip', 'z', 'support_contact')})
            if len(backgrounds) != 1:
                raise ValueError('Obstacle groups must use one background layer')
            left, top = min(m['x'] for m in members), min(m['y'] for m in members)
            for member in members:
                member['x'] -= left
                member['y'] -= top
            members.sort(key=lambda m: (m['y'], m['x']))
            self.store.refresh()
            with self.store.lock:
                store = self.store
                if revision != store.revision():
                    raise OffsetConflict('Profile/metadata changed; recalculate before saving')
                if not store.profile_path:
                    raise ValueError('Open a profile before saving obstacle groups')
                baseline, old = store.profile_bytes, store._profile_document
                groups = deepcopy(old.get('obstacle_groups', []))
                existing = value['existing']
                group = dict(name=value['name'], members=members)
                index = None
                if existing is not None:
                    matches = [i for i, g in enumerate(groups) if g['name'] == existing]
                    if len(matches) != 1 or groups[matches[0]].get('sprite_assembly'):
                        raise ValueError('Select an existing background obstacle group')
                    index = matches[0]
                    original = groups[index]
                    mappings = []
                    by_position = {(m['x'], m['y']): m for m in members}
                    seed = original['members'][0]
                    for placed in members:
                        if placed['tile_hash'] != seed['tile_hash']:
                            continue
                        for hf, vf in ((False, False), (True, False), (False, True), (True, True)):
                            ox, oy = placed['x'] - (-seed['x'] if hf else seed['x']), placed['y'] - (-seed['y'] if vf else seed['y'])
                            mapped = []
                            for m in original['members']:
                                at = (ox + (-m['x'] if hf else m['x']), oy + (-m['y'] if vf else m['y']))
                                p = by_position.get(at)
                                if p is None or (p['tile_hash'], p['hflip'], p['vflip']) != (m['tile_hash'], m['hflip'] != hf, m['vflip'] != vf):
                                    break
                                mapped.append(dict(m, z=p['z'], support_contact=p['support_contact']))
                            if len(mapped) == len(members) == len(original['members']):
                                mappings.append(mapped)
                    if len(mappings) != 1:
                        raise ValueError('Existing footprint is stale or ambiguous; select a distinguishing occurrence')
                    group = dict(original, name=value['name'], members=mappings[0])
                    groups[index] = group
                else:
                    groups.append(group)
                version = max(22, old['schema_version'])
                validate_groups(dict(schema_version=version, obstacle_groups=groups))
                block = '\n[[obstacle_groups]]\nname = ' + json.dumps(group['name']) + '\n'
                for flag in ('sprite_assembly', 'movable'):
                    if flag in group:
                        block += f'{flag} = {str(group[flag]).lower()}\n'
                for member in group['members']:
                    block += '\n[[obstacle_groups.members]]\n'
                    for k, v in member.items():
                        block += f'{k} = {str(v).lower() if type(v) is bool else json.dumps(v)}\n'
                pattern = r'(?ms)^\[\[obstacle_groups\]\][^\n]*\n.*?(?=^\[(?!\[obstacle_groups\.members\]\])|\Z)'
                counter = iter(range(len(old.get('obstacle_groups', []))))
                text = re.sub(pattern, lambda m: block.lstrip('\n') if next(counter) == index else m.group(), baseline.decode())
                if index is None:
                    text += block
                text = re.sub(r'(?m)^schema_version\s*=\s*\d+\s*$', f'schema_version = {version}', text, count=1)
                parsed = tomllib.loads(text)
                expected = dict(old, schema_version=version, obstacle_groups=groups)
                if parsed != expected:
                    raise ValueError('Obstacle edit changed unrelated profile data')
                return self._commit_obstacle_groups(room, raw, baseline, text, parsed, groups)

    def delete_obstacle_group(self, value, revision):
        if not isinstance(value, dict) or set(value) != {'room', 'name'} or not isinstance(value['name'], str):
            raise ValueError('Expected room and selected obstacle group name')
        room = self.room_id(value['room'])
        with self.lock:
            raw, _ = self._snapshot(room)
            self.store.refresh()
            with self.store.lock:
                store = self.store
                if revision != store.revision():
                    raise OffsetConflict('Profile/metadata changed; recalculate before deleting')
                if not store.profile_path:
                    raise ValueError('Open a profile before deleting obstacle groups')
                baseline, old = store.profile_bytes, store._profile_document
                groups = deepcopy(old.get('obstacle_groups', []))
                matches = [i for i, g in enumerate(groups) if g['name'] == value['name']]
                if len(matches) != 1 or groups[matches[0]].get('sprite_assembly'):
                    raise ValueError('Select an existing background obstacle group')
                index = matches[0]
                groups.pop(index)
                pattern = r'(?ms)^\[\[obstacle_groups\]\][^\n]*\n.*?(?=^\[(?!\[obstacle_groups\.members\]\])|\Z)'
                counter = iter(range(len(old['obstacle_groups'])))
                text = re.sub(pattern, lambda m: '' if next(counter) == index else m.group(), baseline.decode())
                parsed = tomllib.loads(text)
                expected = dict(old, obstacle_groups=groups)
                if not groups:
                    expected.pop('obstacle_groups')
                if parsed != expected:
                    raise ValueError('Obstacle deletion changed unrelated profile data')
                result = self._commit_obstacle_groups(room, raw, baseline, text, parsed, groups)
                result['deleted'] = value['name']
                return result

    def _commit_obstacle_groups(self, room, raw, baseline, text, parsed, groups):
        """Caller holds workspace/store locks; publish only a native-validated edit."""
        store, pending = self.store, None
        door_inventory = self._door_inventory_key(raw)
        try:
            with tempfile.NamedTemporaryFile(dir=store.profile_path.parent, prefix=store.profile_path.name+'.', suffix='.tmp', delete=False) as out:
                pending = out.name
                out.write(text.encode())
                out.flush()
                os.fsync(out.fileno())
            validation = self._solve(self._solver_binary(), raw, pending, self._default_seed(room, raw))
            if validation.returncode:
                raise ValueError('Native profile validation rejected obstacle edit: ' + validation.stderr[-3000:])
            checked = json.loads(validation.stdout)
            self._validate_door_evidence(raw, door_inventory, checked)
            if checked.get('room_id') != room or len(checked.get('cells', [])) != 8192:
                raise ValueError('Native validation returned an incomplete or wrong room')
            if store.profile_path.read_bytes() != baseline:
                raise OffsetConflict('Profile changed on disk; recalculate before saving')
            os.replace(pending, store.profile_path)
        finally:
            if pending and os.path.exists(pending):
                os.unlink(pending)
        store.profile_bytes, store._profile_document = text.encode(), parsed
        self._results.clear()
        return dict(revision=store.revision(), room_id=room, obstacle_groups=groups,
                    cells=checked['cells'], **self._height_evidence(checked))
