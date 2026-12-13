# Remaster Phase 2: Tile Identity Foundation

## Scope Completed

This slice adds stable decoded tile identities and a one-frame observed-asset
inventory. It does not yet implement profile parsing, rule matching, asset
groups, or authored ALTTP room semantics.

## Tile Identity

Ordinary decoded 2-, 4-, and 8-bit SNES tiles are hashed from this versioned
payload:

```text
hash version = 1
source kind = 1 (decoded SNES tile)
bit depth
width = 8
height = 8
64 unflipped decoded palette-index bytes in row-major order
```

The algorithm is 64-bit FNV-1a. Exported IDs use this form:

```text
v1:<depth>bpp:<16 lowercase hexadecimal digits>
```

Palette, flips, priority, source layer, screen position, and final RGB colors
are excluded from the content hash. The unflipped cache content is always
hashed; flip state remains draw metadata.

The fixed test vector in `remaster/tests/remaster_test.cpp` protects the v1 format
from accidental compatibility changes.

## Inventory Capture

On macOS, use `Command-Shift-I` or **View > Capture Remaster Tile Inventory**.
The next completed rendered frame is written to:

```text
~/Library/Application Support/Snes9x/Remaster/tile-inventory.json
```

The JSON contains:

- Schema and hash versions.
- Hash algorithm and collision count.
- Draw-context and tile-cache-visit diagnostics.
- One entry per unique decoded content hash.
- Observation count and source mask.
- One example source, source index, tile number, palette, and VRAM address.
- The decoded 8x8 palette-index grid.

Only capture frames pay hashing and inventory-map costs. Normal emulation keeps
the Phase 1 debug hook cost but does not hash tiles or update the inventory.

## Rendering Coverage

The inventory observes ordinary, clipped, mosaic, and offset-per-tile BG tile
cache visits, plus OBJ tile cache visits. Ownership metadata remains explicitly
unsupported for the Phase 1 special renderers; inventory recognition and
visible-pixel ownership support are intentionally separate.

Interlaced captures finalize after the completed display field. Hires decoded
caches remain excluded because their even/odd cache entries do not represent a
canonical ordinary 8x8 tile. Mode 7 is not tile-cache hashed in this slice.

## Validation

The ALTTP runtime capture produced:

```text
unique assets:     22
draw contexts:     1641
tile cache visits: 392
hash collisions:   0
```

The exact asset set depends on the rendered game frame. The generated JSON is
local runtime output and is not part of the repository.

Portable smoke test:

```sh
c++ -std=c++17 -Wall -Wextra -pedantic remaster/tests/remaster_test.cpp \
  -o /tmp/snes9x-remaster-test && /tmp/snes9x-remaster-test
```

The macOS arm64 Debug build succeeds with the same upstream deployment-target
and deprecated-API warnings documented in Phase 1.

## Next Slice

1. Add a small, strict, versioned profile format without a large dependency.
2. Parse materials, asset groups, and matching rules.
3. Resolve rules by deterministic specificity and diagnose ties.
4. Use controlled ALTTP captures to author floor, wall, door, torch, Link, and
   one prop for the selected room.
