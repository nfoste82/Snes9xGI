import json
from http.server import ThreadingHTTPServer
from pathlib import Path
import shutil
import subprocess
import tempfile
import threading
from types import SimpleNamespace
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen

from alttp_tile_semantic_atlas import AnnotationStore, TileCatalog, make_handler
from test_alttp_tile_semantic_atlas import ROM_SHA256, make_database


class TileReviewTests(unittest.TestCase):
    def test_append_groups_and_bind_to_profile(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            make_database(root / 'atlas.sqlite')
            catalog = TileCatalog(root / 'atlas.sqlite')
            first, second = root / 'first.toml', root / 'second.toml'
            original = f'schema_version = 34\n[game]\nrom_sha256 = "{ROM_SHA256}"\n'
            for path in (first, second):
                path.write_text(original)
            store = AnnotationStore(root / 'annotations.json', ROM_SHA256, profile=first)
            before = store.refresh()
            cache = SimpleNamespace(cell=lambda world, x, y: {'content_id': 'bg' if x != 9 else None})
            with ThreadingHTTPServer(('127.0.0.1', 0), make_handler(catalog, store, None, root, cache)) as server:
                thread = threading.Thread(target=server.serve_forever, daemon=True)
                thread.start()
                url = f'http://127.0.0.1:{server.server_port}'

                def post(value, origin=url, clear=False):
                    endpoint = '/api/review-flags/clear' if clear else '/api/review-flags'
                    with urlopen(Request(url + endpoint, data=json.dumps(value).encode(),
                                         headers={'Origin': origin, 'Content-Type': 'application/json'})) as response:
                        self.assertEqual(response.status, 200 if clear else 201)
                        return json.load(response)

                def rejected(value, status, **kwargs):
                    with self.assertRaises(HTTPError) as error:
                        post(value, **kwargs)
                    with error.exception as response:
                        self.assertEqual(response.code, status)

                try:
                    grid = dict(source='tile_grid', profile_path=str(first), content_ids=['bg', 'bg'],
                                message='Check the floor.\nIt looks too high. 🧱')
                    rejected(dict(grid, message='  '), 400)
                    rejected(dict(grid, content_ids=[]), 400)
                    rejected(dict(grid, content_ids=['sprite']), 400)
                    rejected(grid, 403, origin='http://example.test')
                    path = Path(str(first) + '.review-flags.json')
                    self.assertFalse(path.exists())
                    self.assertEqual(post(grid)['group_count'], 1)
                    world = dict(source='world_map', profile_path=str(first), world='dark', message='Compare these placements',
                                 locations=[dict(x=9, y=7), dict(x=6, y=7), dict(x=6, y=8), dict(x=6, y=7)])
                    rejected(dict(world, locations=[dict(x=True, y=0)]), 400)
                    self.assertEqual(post(world)['group_count'], 2)
                    saved = path.read_bytes()
                    document = json.loads(saved)
                    self.assertEqual(document['rom_sha256'], ROM_SHA256)
                    artwork, placements = document['groups']
                    self.assertNotEqual(artwork['id'], placements['id'])
                    self.assertEqual(artwork['message'], grid['message'])
                    self.assertEqual(artwork['content_ids'], ['bg'])
                    self.assertEqual(placements['content_ids'], ['bg'])
                    self.assertEqual(placements['world'], 'dark')
                    self.assertEqual(placements['locations'], [dict(x=6, y=7, content_id='bg'),
                                                              dict(x=9, y=7, content_id=None),
                                                              dict(x=6, y=8, content_id='bg')])
                    self.assertEqual(store.refresh(), before)
                    self.assertFalse(store.path.exists())
                    store.open_profile(second)
                    rejected(grid, 409)
                    self.assertEqual(post(dict(grid, profile_path=str(second)))['group_count'], 1)
                    self.assertEqual(path.read_bytes(), saved)
                    clear = dict(profile_path=str(second), confirm=True)
                    rejected(dict(clear, confirm=False), 400, clear=True)
                    rejected(clear, 403, clear=True, origin='http://example.test')
                    rejected(dict(clear, profile_path=str(first)), 409, clear=True)
                    self.assertEqual(post(clear, clear=True)['removed_count'], 1)
                    self.assertEqual(post(clear, clear=True)['removed_count'], 0)
                    self.assertEqual(json.loads(Path(str(second) + '.review-flags.json').read_text()),
                                     dict(document, groups=[]))
                    self.assertEqual(path.read_bytes(), saved)

                    command = ['python3', '-B', str(Path(__file__).with_name('alttp_tile_review_flags.py')),
                               '--profile', str(first), '--remove', artwork['id']]
                    result = subprocess.run(command, check=True, capture_output=True, text=True)
                    self.assertEqual(json.loads(result.stdout)['removed_count'], 1)
                    self.assertEqual(json.loads(path.read_text()), dict(document, groups=[placements]))
                    self.assertEqual(first.read_text(), original)
                    self.assertEqual(second.read_text(), original)
                finally:
                    server.shutdown()
                    thread.join()

    @unittest.skipUnless(shutil.which('node'), 'requires Node.js')
    def test_editor_dialog(self):
        subprocess.run(['node', Path(__file__).with_suffix('.js')], check=True)
