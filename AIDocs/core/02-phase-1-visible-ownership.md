# Remaster Phase 1: Visible Ownership

## Baseline

- Upstream commit: `cf2b0e5d1759a0dd143949db238e377d146b83ff`
- ROM: *The Legend of Zelda: A Link to the Past* (USA), 1 MiB
- ROM SHA-256: `66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb`
- Local freeze state: `Zelda_ALTTP.000.frz`
- Freeze SHA-256: `7caa94c333dd8eacfa4bbeb483aaa63917b90b5cc5cb5641a59dd9eaaaf5b8d9`

The ROM and freeze state are local-only and are not part of the repository.

## Scope

### Floors / Wall Distances debug view

Shift+Command+K cycles Original → Surface Overlay → Surface IDs → Tile Types →
Floors / Wall Distances → Original. The new runtime dungeon overlay shows each
solved support component in a distinct stable color (disconnected equal-height
floors remain separate). Independent gameplay planes are retained; unresolved
plane selection uses split colors rather than merging their support identities.
Unresolved support is pink hatched. Sprites and ALTTP HUD remain readable.

Walls have two-ended height-axis arrows: cyan points uphill, orange downhill.
Placement flips are applied; corners can have multiple axes. Labels count accepted
downhill structural tile contacts to the lower supporting floor: first wall tile is 1,
then 2, 3, etc. This is not height divided by eight. `?` means unresolved or
ambiguous lower support, `!` conflicting structural paths. A red top-edge mark
indicates a height-solver conflict independently of the distance number; an orange
X in the arrow position means the height axis is unknown. Authored and exact
ROM-owned wall assembly members are shown even when deferred from solver roles.
Identified floors retain their color with red hatching if their base is unsolved.
Labels/arrows are rendered at
4× resolution before Metal presentation to stay readable within 8×8 tiles.

Diagnostics observe the existing complete-room solve without modifying profiles
or height decisions. Projection is enabled only while this view is selected;
runtime vectors are not serialized into captures. Old replay packets without
complete-room diagnostics show their original image, not invented measurements.
Portable tests: `remaster/tests/room_diagnostics_test.cpp` and
`remaster/tests/room_debug_view_test.cpp`; complete016 replay probe:
`remaster/tools/ALttP/alttp_room_diagnostics_probe.cpp`.

The first implementation records the PPU source that wins each normal-width
pixel depth test. It maintains separate main-screen and subscreen owner buffers.
The macOS frontend currently visualizes the main-screen owner.

Supported ownership sources:

- Ordinary and clipped Mode 0-4 background tiles using `DrawBackground()`.
- Ordinary and clipped object tiles using `DrawOBJS()`.
- Backdrop pixels.
- Forced-blank pixels, represented by a dedicated sentinel.

Explicitly unsupported in this slice:

- Mosaic backgrounds.
- Offset-per-tile backgrounds.
- Mode 7.
- Hires, pseudo-hires, and interlace pixel ownership.
- Host overlays such as messages and crosshairs.
- Stable asset, surface, material, or logical sprite identities.

Unsupported pixels retain stock rendering and appear magenta only in remaster
debug views.

## Lifecycle

Ownership buffers begin at `S9xStartScreenRefresh()`, not
`S9xUpdateScreen()`. The latter can be called multiple times for partial frame
flushes. Mid-line re-render spans clear only their affected ownership range
before being rendered again.

The debug mode requested by the UI is latched at frame begin so a frame cannot
be partially instrumented.

## Diagnostic Owner

The current 32-bit value is frame-local debug data:

```text
31..24  source type
23..16  BG index or OAM index
15..0   tile word
```

This is not the future `SurfaceId` or content hash. Its purpose is to prove that
metadata follows the stock renderer's visibility decisions.

## Debug Views

On macOS, `Command-Shift-K` or the View menu cycles:

1. Original
2. Surface Overlay
3. Surface IDs
4. Tile Types
5. Floors / Wall Distances

The original framebuffer remains unchanged. False coloring is applied only at
the Metal presentation boundary. Freeze/defrost previews bypass the live owner
buffer.

## Validation

The selected ALTTP dungeon room was checked with Link, an enemy, HUD elements,
animated torches, floor, walls, and scrolling. Visible owner boundaries aligned
with the stock image and no broad unsupported regions were present in the
normal Mode 1 scene.

Build command:

```sh
xcodebuild -project macosx/snes9x.xcodeproj \
  -scheme snes9x \
  -configuration Debug \
  -destination "platform=macOS,arch=arm64" \
  CODE_SIGNING_ALLOWED=NO build
```
