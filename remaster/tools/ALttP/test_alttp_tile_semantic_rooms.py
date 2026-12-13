"""Room authoring persistence contract. Authored without running the unit suite."""
from pathlib import Path
import tempfile
import threading
import tomllib
import unittest
from unittest.mock import patch

from alttp_tile_height_offsets import OffsetConflict
from alttp_tile_semantic_rooms import RoomWorkspace


class Store:
    def __init__(self, path):
        self.profile_path = path
        self.lock = threading.Lock()
        self.profile_bytes = path.read_bytes()
        self._profile_document = tomllib.loads(self.profile_bytes.decode())

    def refresh(self):
        return self.revision()

    def revision(self):
        import hashlib
        return hashlib.sha256(self.profile_bytes).hexdigest()


class RoomOffsetPersistence(unittest.TestCase):
    def setUp(self):
        from types import SimpleNamespace
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / 'profile.toml'
        self.original = ('schema_version = 42\n# keep this comment\n'
                         '[lighting_space]\nupper_floor_height = 24\n'
                         '[[assets]]\ntile_hash = "v1:4bpp:1234567890abcdef"\nheight = [1, 2, 3]\n')
        self.path.write_text(self.original)
        self.store = Store(self.path)
        self.workspace = RoomWorkspace(self.store, None, self.path.parent/'renderer', self.path.parent)
        self.cell = SimpleNamespace(tile_hash='v1:4bpp:1234567890abcdef', hflip=False, vflip=True)
        self.workspace._snapshot = lambda room: (self.path.parent/'raw', SimpleNamespace(cell=lambda bg,x,y:self.cell))
        self.workspace._solver_binary = lambda: self.path.parent/'solver'
        self.at = dict(background=1,x=2,y=3,tile_hash=self.cell.tile_hash,hflip=False,vflip=True)
        def native_run(command, **kwargs):
            import json
            parsed = tomllib.loads(Path(command[4]).read_text())
            cells = [{} for _ in range(8192)]
            for row in parsed.get('room_offsets', []):
                cells[row['background']*4096+row['y']*64+row['x']] = dict(authored_applied=True,base=row['offset'])
            return SimpleNamespace(returncode=0,stderr='',stdout=json.dumps(dict(cells=cells)))
        self.native = patch('alttp_tile_semantic_rooms.subprocess.run', side_effect=native_run)
        self.native.start()
        self.addCleanup(self.native.stop)

    def save(self, offset, **changes):
        return self.workspace.save(dict(room=97,values=[dict(self.at,offset=offset,**changes)]),self.store.revision())

    def test_door_inventory_participates_in_snapshot_identity(self):
        root = self.path.parent / 'renderer-fingerprint' / '062'
        root.mkdir(parents=True)
        raw = root / 'room.raw'
        side = Path(str(raw) + '.dungeon-ingress.bin')
        legacy = self.workspace._solve_snapshot_key(raw)
        self.assertIsNone(self.workspace._door_inventory_key(raw))
        payload = b'ALTPIN3\0' + bytes(150)
        side.write_bytes(payload)
        first = self.workspace._solve_snapshot_key(raw)
        self.assertNotEqual(first, legacy)
        inventory = self.workspace._door_inventory_key(raw)
        with self.assertRaisesRegex(ValueError, 'datum provenance'):
            self.workspace._validate_door_evidence(raw, inventory, dict(doorSeeds={}))
        currents = dict(doorSeeds={}, unresolved_door_room_datums_by_bg=[[], []])
        self.workspace._validate_door_evidence(raw, inventory, currents)
        self.assertEqual(self.workspace._height_evidence(currents)['unresolved_door_room_datums_by_bg'], [[], []])
        side.write_bytes(payload[:-1] + b'\x01')
        self.assertNotEqual(self.workspace._solve_snapshot_key(raw),first)
        side.write_bytes(payload[:-1])
        with self.assertRaisesRegex(ValueError, 'inventory size'):
            self.workspace._solve_snapshot_key(raw)

    def test_signed_zero_clear_preserves_unrelated_text(self):
        baseline = tomllib.loads(self.original)
        for offset in (0,-24,48):
            self.save(offset)
            data = tomllib.loads(self.path.read_text())
            self.assertEqual(data['room_offsets'][0]['offset'],offset)
            self.assertEqual(data['assets'],baseline['assets'])
            self.assertEqual(data['lighting_space'],baseline['lighting_space'])
            self.assertIn('# keep this comment',self.path.read_text())
        self.save(None)
        self.assertFalse(tomllib.loads(self.path.read_text()).get('room_offsets'))

    def test_identity_and_revision_guards(self):
        for changes in ({'hflip':True},{'vflip':False},{'tile_hash':'v1:4bpp:0000000000000000'}):
            with self.assertRaises(ValueError):
                self.save(0,**changes)
        with self.assertRaises(OffsetConflict):
            self.workspace.save(dict(room=97,values=[dict(self.at,offset=0)]),'stale')
        self.assertEqual(self.path.read_text(),self.original)

    def test_reject_invalid_values_and_native_parse_failure(self):
        for value in (255,True,1.5,-32768,32768):
            with self.assertRaises(ValueError):
                self.save(value)
        from types import SimpleNamespace
        with patch('alttp_tile_semantic_rooms.subprocess.run',return_value=SimpleNamespace(returncode=1,stderr='invalid profile')):
            with self.assertRaises(ValueError):
                self.save(0)
        self.assertEqual(self.path.read_text(),self.original)

    def test_conflicting_duplicates_rejected(self):
        with self.assertRaises(ValueError):
            self.workspace.save(dict(room=97,values=[dict(self.at,offset=0),dict(self.at,offset=8)]),self.store.revision())

    def test_other_bg_and_room_preserved(self):
        self.save(0)
        self.at['background'] = 0
        self.save(16)
        rows = tomllib.loads(self.path.read_text())['room_offsets']
        self.assertEqual({(r['background'],r['offset']) for r in rows},{(0,16),(1,0)})


if __name__ == '__main__':
    unittest.main()
