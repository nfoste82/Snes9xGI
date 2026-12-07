import struct
import unittest

from alttp_publish_north_wall_ramps import compile_ramps


class NorthWallRampTest(unittest.TestCase):
    def test_pinned_foliage_bank_uses_lower_contact_instead_of_stale_landing(self):
        art = [('8b4910f87dcaa021', 'floor'), ('a7320c2f2656375e', 'obstacle'),
               ('e2feef1e682d8ac0', 'floor'), ('412326bd8a38e2e5', 'wall'),
               ('e637c1c99bcd2d65', 'wall'), ('b5feff4c50e80514', 'wall')]
        ids = ['v1:4bpp:' + tile for tile, _ in art]
        catalog = {'tiles': [dict(content_id=id, annotation=dict(role=role,
                    normals=['north'] if role == 'wall' else [])) for id, (_, role) in zip(ids, art)]}
        grid = bytearray(512*512*8)
        calculated = bytearray(2*512*512*3)
        for y, row in enumerate(((1, 0), (3, 3), (4, 4), (5, 5), (2, 2)), 307):
            for x, tile in enumerate(row):
                struct.pack_into('<I', grid, 8*(y*512+x), tile)
                if y == 311:
                    struct.pack_into('<Bh', calculated, 3*(y*512+x), 1, 64)
        snapshot = ({'content_ids': ids}, catalog, grid)
        offsets = {'offsets': {'light:0:307': -32, 'light:1:307': -32}}
        rows, _ = compile_ramps(*snapshot, offsets, calculated)
        for x in (0, 1):
            self.assertEqual([rows[(308+j)*512+x][4:7] for j in range(4)],
                             [(-96, 64, -32), (-32, 64, 0), (32, 64, 32), (96, 0, 32)])
        offsets['offsets']['light:0:311'] = 64
        rows, _ = compile_ramps(*snapshot, offsets, calculated)
        self.assertNotIn(308*512, rows)

    def test_clipped_prefix_keeps_only_the_north_facing_rows(self):
        tiles = dict(g=('59b4550f7d1390a3', 'floor', None), s=('ac442a5e11290261', 'obstacle', None),
                     p=('e2feef1e682d8ac0', 'floor', None), r=('2cc57778466aeb43', 'floor', None),
                     f=('412326bd8a38e2e5', 'wall', 'north'), b=('e637c1c99bcd2d65', 'wall', 'north'),
                     c=('b5feff4c50e80514', 'wall', 'north'), t=('3a37cd12d9e22dff', 'wall', 'north'),
                     d=('413d14c7a8246310', 'wall', 'north_east'), v=('ad64dab80ecb8749', 'wall', 'north_east'),
                     n=('7a0f2426248a0c4d', 'wall', 'north_east'), k=('ced284ea84bcb160', 'wall', 'north_east'))
        ids = ['v1:4bpp:' + tile for tile, _, _ in tiles.values()]
        catalog = {'tiles': [dict(content_id=id, annotation=dict(role=role, normals=[normal] if normal else []))
                            for id, (_, role, normal) in zip(ids, tiles.values())]}
        grid = bytearray(512*512*8)
        calculated = bytearray(2*512*512*3)
        for y, line in enumerate(('gggg', 'ssss', 'fffd', 'btvv', 'cknv', 'prkv'), 200):
            for x, tile in enumerate(line, 100):
                i = y*512+x
                struct.pack_into('<I', grid, i*8, list(tiles).index(tile))
                if tile in 'gspr':
                    struct.pack_into('<Bh', calculated, i*3, 1, 32 if tile in 'gs' else 96)
        snapshot = ({'content_ids': ids}, catalog, grid)
        rows, counts = compile_ramps(*snapshot, {'offsets': {'light:101:204': 120}}, calculated)
        self.assertEqual(counts['published_clipped_prefix_tiles'], 3)
        for x, y, base, label in ((101, 202, 96, 32), (102, 202, 96, 32), (101, 203, 160, 64)):
            self.assertEqual(rows[y*512+x][4:8], (base, 64, label, 'none'))
        self.assertNotIn(204*512+101, rows)
        rows, counts = compile_ramps(*snapshot, {'offsets': {'light:102:202': 40}}, calculated)
        self.assertEqual(counts['clipped_prefix_authored_pins'], 1)
        self.assertNotIn(203*512+101, rows)
        rows, _ = compile_ramps(*snapshot, {'offsets': {'light:101:205': 80}}, calculated)
        self.assertNotIn(203*512+101, rows)

    def test_short_diagonal_join_uses_cardinal_floor_and_landing(self):
        art = {
            'p': ('e2feef1e682d8ac0', None), 'g': ('59b4550f7d1390a3', None),
            'f': ('412326bd8a38e2e5', 'north'), 'c': ('b5feff4c50e80514', 'north'),
            'd': ('413d14c7a8246310', 'north_east'), 'b': ('7a0f2426248a0c4d', 'north_east'),
        }
        ids = ['v1:4bpp:' + tile for tile, _ in art.values()]
        catalog = {'tiles': [dict(content_id=id, annotation=dict(
            role='wall' if normal else 'floor', normals=[normal] if normal else []))
            for id, (_, normal) in zip(ids, art.values())]}
        grid = bytearray(512*512*8)
        calculated = bytearray(2*512*512*3)
        for y, line in enumerate(('dggd', 'bffb', 'cccc', 'pppp'), 200):
            for x, k in enumerate(line, 100):
                i = y*512+x
                struct.pack_into('<I3xB', grid, i*8, list(art).index(k), int(x == 103 and k in 'db'))
                if k in 'gp':
                    struct.pack_into('<Bh', calculated, i*3, 1, -32 if k == 'g' else 0)
        snapshot = ({'content_ids': ids}, catalog, grid)
        # Conflicting diagonal artwork heights must not become cardinal datums.
        offsets = {'offsets': {'light:100:201': 48}}
        rows, counts = compile_ramps(*snapshot, offsets, calculated)
        self.assertEqual(counts['published_short_ends'], 2)
        for x in (100, 103):
            self.assertEqual(rows[202*512+x][4:8], (-48, 0, 0, 'none'))
            self.assertNotIn(201*512+x, rows)
        # An authored cap is left alone, and a disagreeing landing is not fitted.
        offsets['offsets']['light:100:202'] = -16
        struct.pack_into('<Bh', calculated, (203*512+103)*3, 1, 8)
        rows, counts = compile_ramps(*snapshot, offsets, calculated)
        self.assertEqual(counts['short_end_authored_pins'], 1)
        self.assertEqual(counts['short_end_landing_disagreements'], 1)
        self.assertNotIn(202*512+100, rows)
        self.assertNotIn(202*512+103, rows)

    def test_clipped_end_publishes_only_surviving_wall_rows(self):
        art = dict(p=('e2feef1e682d8ac0', None), g=('59b4550f7d1390a3', None),
                   s=('ac442a5e11290261', None), f=('412326bd8a38e2e5', 'north'),
                   b=('e637c1c99bcd2d65', 'north'), c=('b5feff4c50e80514', 'north'),
                   t=('c3a30a166bdae080', 'north_east'), u=('9b5793fdc96350de', 'north_east'),
                   v=('9a89aeddb7be8cba', 'north_east'), h=('598d3b16f5a16c5f', 'north_east'),
                   k=('ced284ea84bcb160', 'north_east'))
        ids = ['v1:4bpp:' + tile for tile, _ in art.values()]
        catalog = {'tiles': [dict(content_id=id, annotation=dict(
            role='obstacle' if k == 's' else 'wall' if normal else 'floor',
            normals=[normal] if normal else [])) for id, (k, (_, normal)) in zip(ids, art.items())]}
        grid = bytearray(512*512*8)
        calculated = bytearray(2*512*512*3)
        for y, line in enumerate(['pppgppp', 'pptstpp', 'pvufuvp', 'khbbb hk'.replace(' ', ''),
                                  'pcccccp', 'ppppppp'], 506):
            for x, k in enumerate(line, 434):
                i = y*512+x
                struct.pack_into('<I3xB', grid, i*8, list(art).index(k), int(x > 437 and k in 'tuvhk'))
                if (y, k) in ((506, 'g'), (507, 's'), (511, 'p')):
                    struct.pack_into('<Bh', calculated, i*3, 1, 96 if y == 511 else 32)
        snapshot = ({'content_ids': ids}, catalog, grid)
        rows, counts = compile_ramps(*snapshot, {'offsets': {}}, calculated)
        self.assertEqual(counts['published_clipped_ends'], 2)
        for outer, inner in ((435, 436), (439, 438)):
            self.assertEqual(rows[509*512+inner][4:8], (160, 64, 64, 'none'))
            self.assertEqual(rows[510*512+inner][4:8], (224, 64, 96, 'none'))
            self.assertEqual(rows[510*512+outer][4:8], (240, 0, 96, 'none'))
            self.assertNotIn(508*512+inner, rows)
            self.assertNotIn(509*512+outer, rows)
        pinned, counts = compile_ramps(*snapshot, {'offsets': {'light:435:510': 80}}, calculated)
        self.assertEqual(counts['clipped_end_authored_pins'], 1)
        self.assertEqual(pinned[509*512+436][4:8], (160, 64, 64, 'none'))
        self.assertNotIn(510*512+435, pinned)
        self.assertIn(510*512+439, pinned)

    def test_raised_strip_end_is_not_published_as_a_stretch(self):
        art = {
            'p': ('e2feef1e682d8ac0', None), 'w': ('007992cecbf383de', 'west'),
            'e': ('243048c6e737fd58', 'east'), 'd': ('0b1ce67e241f42cf', 'north_east'),
            'f': ('412326bd8a38e2e5', 'north'), 'b': ('e637c1c99bcd2d65', 'north'),
            'c': ('b5feff4c50e80514', 'north'),
        }
        ids = ['v1:4bpp:' + id for id, _ in art.values()]
        catalog = {'tiles': [dict(content_id=id, annotation=dict(
            role='wall' if normal else 'floor', normals=[normal] if normal else []))
            for id, (_, normal) in zip(ids, art.values())]}
        grid = bytearray(512*512*8)
        calculated = bytearray(2*512*512*3)
        for y, line in enumerate(['pwppep', 'dffffd', 'dbbbbd', 'dccccd', 'pppppp'], 200):
            for x, k in enumerate(line, 100):
                i = y*512+x
                struct.pack_into('<I3xB', grid, 8*i, list(art).index(k), int(k == 'd' and x == 100))
                if y in (200, 204):
                    struct.pack_into('<Bh', calculated, 3*i, 1, 32 if y == 200 else 64)
        snapshot = ({'content_ids': ids}, catalog, grid, {'offsets': {}}, calculated)
        rows, counts = compile_ramps(*snapshot)
        self.assertEqual(counts['normal_rate_ends'], 4)
        self.assertFalse(rows)
        # Removing the mirrored return invalidates the exception. An outer
        # column would otherwise be stretched from the saved crest alone.
        grid[8*(201*512+100)+7] = 0
        rows, counts = compile_ramps(*snapshot)
        self.assertEqual(counts['normal_rate_ends'], 0)
        self.assertEqual(rows[201*512+101][5], 64)

    def test_publication_separates_labels_and_bases(self):
        ids = ['e2feef1e682d8ac0', '412326bd8a38e2e5', 'e637c1c99bcd2d65', 'b5feff4c50e80514']
        ids = ['v1:4bpp:' + id for id in ids]
        catalog = {'tiles': [dict(content_id=id, annotation=dict(role='wall' if i else 'floor',
                    normals=['north'] if i else [])) for i, id in enumerate(ids)]}
        grid = bytearray(512*512*8)
        calculated = bytearray(2*512*512*3)
        for x, y, sequence, heights in ((10, 508, [1, 2, 3], [0, 0, 16, 32, 48]),
                                         (11, 508, [1, 3], [0, 0, 16, 32]),
                                         (12, 508, [1, 2, 3], [0, 0, 16, 32, 32])):
            for dy, art in enumerate(sequence):
                struct.pack_into('<I', grid, 8*((y+dy)*512+x), art)
            for dy, h in enumerate(heights, -1):
                struct.pack_into('<Bh', calculated, 3*((y+dy)*512+x), 1, h)
        offsets = {'offsets': {'light:10:509': 16}}
        rows, counts = compile_ramps({'content_ids': ids}, catalog, grid, offsets, calculated)
        self.assertEqual([rows[(508+j)*512+10][4:7] for j in range(4)],
                         [(0, 64, 0), (64, 64, 32), (128, 64, 64), (192, 0, 64)])
        self.assertEqual(rows[509*512+10][7], 16)
        self.assertEqual(rows[509*512+11][5:7], (-16, 16))
        self.assertNotIn(508*512+12, rows)
        self.assertEqual(counts['ground_crest_disagreements'], 1)
