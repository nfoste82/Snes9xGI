# Snes9xGI

**Realistic lighting for SNES games, built on Snes9x.**

Snes9xGI is an experimental fork of [Snes9x](https://github.com/snes9xgit/snes9x)
that aims to bring dynamic lighting, shadows, and indirect illumination to classic
Super Nintendo games while preserving their original pixel art and gameplay.

The goal is more than a screen-space filter: give the original tiles and sprites
enough surface and scene information for light to interact with the game world.
Torches, lamps, and other light sources can illuminate nearby surfaces, geometry
can block light, and reflected light can contribute to the scene.

## How it works

The remaster pipeline builds on the emulator's original rendering rather than
replacing the game with a separately authored 3D remake:

- **Track the original artwork.** Tile and sprite metadata follows the SNES
  renderer's visibility and composition decisions.
- **Describe the surfaces.** Game-specific profiles supply heights, surface
  normals, materials, and light-emission properties. Placement and room geometry
  provide context beyond the appearance of an individual tile.
- **Light the scene.** The lighting renderer uses that information for direct
  illumination, shadowing, and indirect light, then presents the relit artwork.
- **Inspect and refine.** Debug views, profile editors, capture/replay tools, and
  regression tests support geometry authoring and lighting development.

## Current status

This is an active development project, not a finished lighting upgrade for every
SNES game.

- **macOS only:** the lighting features are currently compatible only with macOS,
  using Metal-based lighting and presentation. The shared remaster code is
  platform-neutral, but the upstream Windows, Linux, and other frontends do not
  currently support this lighting pipeline.
- **Development testing only:** relighting is currently tested through development
  features, debug modes, and authoring tools. It is not yet integrated into
  in-game menus or a finished player-facing setup flow. The macOS app's View-menu
  controls described below are development controls, not in-game menus.
- **Primary game:** *The Legend of Zelda: A Link to the Past*. Its authored
  profile and game-specific tooling are the main development focus.
- **Ongoing work:** reliable height and surface coverage across dungeon rooms and
  overworld areas, correct lighting and occlusion, and real-time performance.

Support for other games is a project goal, not an automatic benefit of loading
any ROM. Meaningful relighting depends on the available game profile and scene
metadata; geometry coverage and visual quality remain works in progress.

### A Link to the Past ROM identification

The canonical profile identifies its target ROM by **SHA-256**:

```text
66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb
```

Compatibility with other ROM revisions, regions, translations, or patched copies
has not been established. Do not assume the profile supports every version of
the game. The hash is calculated from the ROM data **without a 512-byte copier
header**; a headered file's whole-file checksum will differ.

## Build and test on macOS (development workflow)

With Xcode and its command-line tools installed, build from the repository root:

```sh
xcodebuild -project macosx/snes9x.xcodeproj \
  -scheme snes9x \
  -configuration Debug \
  -destination "platform=macOS,arch=arm64" \
  CODE_SIGNING_ALLOWED=NO build
```

This command targets Apple Silicon and produces `build/debug/Snes9x.app`.
The lighting renderer requires Metal support and the Metal shader toolchain.

To test through the app's development controls, open a game, then use the
**View** menu's **Load Remaster Profile…**
command to select a matching profile. The canonical *A Link to the Past* profile
is [`remaster/profiles/ALttP/alttp-profile.toml`](remaster/profiles/ALttP/alttp-profile.toml).
Use **Remaster Lighting** to toggle relighting. The View menu also exposes
lighting/debug views; the Window menu contains the native editors and inspectors.

Game ROMs are not included.

## Testing hotkeys and mouse controls

These are the current macOS remaster shortcuts, not SNES controller bindings.
`⌘` means Command, `⇧` Shift, and `⌥` Option. Load the matching ROM and profile
first; some commands require a live game rather than a file replay.

| Shortcut | Action |
| --- | --- |
| `⌘O` | Open a game ROM. |
| `⌘⇧O` | Open Previous Game and Windows (restore the saved workspace). |
| `⌘R` | Resume paused emulation; clears the inspector selection. |
| `⌘⇧S` | Toggle Remaster Lighting. |
| `⌘⇧D` | Cycle GI debug views, including composite, height, normals, occlusion, visibility, emission, lighting contributions, and mesh. Also enables lighting. Read the current view name in the View menu/overlay. |
| `⌘⇧K` | Cycle All layers → BG1 only → BG2 only → All layers. Live inspection only; while paused, advances one frame and stays paused. |
| `⌘⇧W` | Toggle the saved world height-offset diagnostic; press again to restore the previous view. |
| `⌘⇧I` | Capture a remaster tile inventory. |
| `⌘⇧F` | Capture a short remaster animation (120 frames, approximately two seconds). |
| `⌘⇧H` | Generate and open the current dungeon room's height-trace dashboard. |
| `⌘⇧R` | Open the Remaster Recording window to record or scrub a longer sequence. |
| `⌘Z` / `⌘⇧Z` | Undo/redo profile edits with the Pixel Inspector or profile/area settings window focused (Edit menu). Text fields may handle their own text undo. |

The following testing actions use the mouse:

| Control | Action |
| --- | --- |
| Click game artwork | With a matching profile loaded, pause and select the visible tile/pixel in the Pixel Inspector. |
| `⌘`-click artwork | Add/remove tiles from the inspector selection. Selection mode determines whether these are tile identities or exact background locations. |
| Right-click game artwork | Position and toggle a session-only debug light; opens its controls when enabled. Requires lighting and a matching live profile or suitable paused capture. |
| Right-drag | Move the debug light across the scene. |
| `⌘` + right-drag vertically | Adjust the debug light's height. |

Debug-light gestures are unavailable when emulating a SNES mouse/light gun.
They do not author permanent game light sources or save to the profile.

**Menu-only controls:** **View → Remaster Debug: …** cycles Original, Surface
Overlay, Surface IDs, Tile Types, and Floors / Wall Distances. **Show Tile Metadata
Types**, **GI Debug: Normal Offsets**, **Load Remaster Profile…**, **Open Remaster
Frame…**, and **Capture Per-Frame Performance (10 Seconds Max)** also have no
assigned remaster hotkey. Open **Window → Profile Controls** for global lighting
settings and **Window → Area Settings** for room/world settings.

Layer isolation hides other backgrounds and sprites; it is useful for picking
otherwise hidden tiles, but its lighting is not a complete-scene reference. BG1
and BG2 are rendering layers, not necessarily the game's upper and lower floors.
Capture/report output is normally written under
`~/Library/Application Support/Snes9x/Remaster/`.

## Inspection and authoring tools

**Work on a copy of the profile when experimenting.** Native editors keep changes
in the editing session until **Save Profile**; the browser-based Map and Room Tile Editor
editor autosaves completed annotations to disk. Reload the profile in Snes9x after
browser edits. Avoid editing the same data simultaneously in both tools, and read
any save-conflict warnings before overwriting anything.

### Map and Room Tile Editor

Use this browser tool to classify background artwork as floors, walls, corners,
stairs, obstacles, doorways, and other surface types, and inspect where it is used.
It is separate from per-pixel height/normal painting.

**Open from the app:** click a background tile in the game to open the Pixel
Inspector, then click **Map and Room Tile Editor**. The app opens the focused
tile at `http://127.0.0.1:8765/`, starting a server in a visible Terminal window if
needed. It may ask you to locate the project folder.

**Local data is required:** this is a source-checkout development tool, not a
self-contained feature of a copied `.app`. It needs Python 3.11+ (for `tomllib`),
the generated atlas database and room occurrence data/reference renderer. Legacy
tile-context thumbnails additionally use generated room images; the full Rooms
workspace renders directly from reconstructed tilemaps. Building the world cache
also requires Pillow and your matching ROM.
These ROM-derived inputs are not included in Git; merely compiling the app does
not generate them. See [ALttP tooling](remaster/tools/ALttP/README.md) and the
`--help` output of `alttp_atlas.py`, `build_alttp_room_renderer.py`, and
`alttp_room_gallery.py` for the generation tools and their inputs.

With those local inputs prepared, you can also start it from the repository root:

```sh
python3 -B remaster/tools/ALttP/alttp_tile_semantic_atlas.py \
  --atlas build/remaster-geometry/alttp-atlas.sqlite \
  --profile remaster/profiles/ALttP/alttp-profile.toml \
  --rom /path/to/your/alttp.sfc \
  --open
```

The default room renderer is
`build/remaster-geometry/room-preview-engine-v21/alttp-room-preview`, and room
images default to `build/remaster-geometry/room-gallery-room-local/images`.
Use `--room-renderer`, `--room-images`, and `--room-index` for alternate local
paths. Stop the server with **Control-C in its Terminal**; closing the browser
does not stop it. If port 8765 is occupied, stop the old server or use `--port`
for a manually launched instance (the app's launcher expects 8765).

**Basic workflow:**

1. Check **Editing profile** at the top; use **Open Profile…** to change it.
2. In **Tile grid**, expand **Tile filters & search** to filter by role, graphics
   pack, hash, or note. Select a tile and inspect its usage/provenance. Grid artwork
   uses a diagnostic palette, not necessarily its in-game colors.
3. Choose its **Tile role**. Supply a facing for walls/doors/doorways, or two
   cardinal facings plus inside/outside classification for corners. **Doorway**
   means a structural frame/opening; **Door** means the actual leaf/barrier.
4. Add notes or mark **Context-dependent use** when one artwork identity has
   incompatible meanings in different placements. Wait for the saved status;
   incomplete required fields are not saved. Semantics do not automatically
   supply finished per-pixel geometry.
5. Use **World map** to browse Light/Dark World placements and their height
   overlays. Experimental height calculations are proposals, not validated
    geometry; review them before publishing or baking values.
   Use **Rooms** to choose any of the 320 ROM room slots without visiting it in
   gameplay. The editor reconstructs both complete tilemaps, calculates heights,
   and lets you select placements to **Save offset**, **Bake selected current
   offsets**, or **Clear authored offsets**. BG1/BG2 isolation exposes hidden
   placements. Unknown room geometry remains marked, not silently filled in.
6. For issues you do not want to edit, select tiles (`⌘`/Ctrl-click adds to the
   grid selection), choose **Flag for review**, enter a description, and **Save
   flag**. Flags are stored separately from runtime metadata. **Export JSON**
   exports the semantic annotations.

See the [tool guide](remaster/tools/ALttP/README.md) for world-height controls,
review flags, and persistence details.

### Pixel Inspector

**Open:** load a matching profile, then click a tile in the game window. The game
pauses and opens **Tile and Pixel Inspector**. After an initial selection,
**Window → Remaster Tile Editor** brings it back if hidden. You can also select
tiles in an opened remaster capture or the NPC Poses window.

1. Choose **Select Tile Types** to edit shared artwork identities, or **Select
   Tile Locations** for exact background placements/context assignment.
   `⌘`-click adds/removes selections. An identity edit can affect many occurrences,
   not just the clicked copy. Inspect the source, tile hash, and room/world
   coordinates before changing shared data.
2. Choose a layer: Artwork, Height, Normals, Occlusion, Emission, Material, or
   Metadata. The upper enlarged tile is the working preview; the lower one is an
   artwork reference. Click/drag editable pixel layers and use their value/brush
   controls or **Fill Tile**. In Metadata, use **Apply Metadata to Selected Tiles**
   to commit the form to the editing session.
3. For Height, distinguish **Authored / Profile** from **Effective Room (read
   only)**. Authored height is local relief; effective room height includes
   placement/support information and cannot be painted directly.
4. Use **Copy/Paste Layer** for just the chosen layer, or **Copy/Paste Tile** for
   whole-tile metadata. Flip, rotate, and **Shift** arrow buttons transform the
   current editable layer; these are buttons, not keyboard shortcuts. The normal
   direction widget supports `⌘`-drag for tilt, `⇧`-drag to lock X, and `⌥`-drag to
   lock Y.
5. Use **Previous/Next** to inspect available animation counterparts. Review the
   destination scope before applying edits across an animation or selection.
6. Use **Edit → Undo/Redo** with the inspector focused, then **Save Profile** to
   persist your changes. Resume with `⌘R` to test them in motion.

Use `⌘⇧K` to expose BG1/BG2 before picking a hidden surface. Re-select after a
layer change: the old selection is cleared and a paused change advances one frame.

### NPC Poses inspector

**Open:** **Window → NPC Poses**. This native window requires the generated pose
library, normally `build/remaster-geometry/npc-workbench/poses.json`; use **Load
Pose Library…** for another manifest. It does not need a browser server, but the
library is not bundled ROM artwork.

If you have already prepared the supported ROM-backed reference engine, generate
the library from the repository root:

```sh
python3 -B remaster/tools/ALttP/alttp_npc_workbench.py --generate \
  --engine build/remaster-geometry/room-preview-engine-v21
```

Generation requires the built reference engine and SDL2/`sdl2-config`; see the
[NPC workbench guide](remaster/tools/ALttP/NPC-WORKBENCH.md) for setup and limits.

1. Select an NPC, its **Graphics/Palette Context**, facing, and pose. Use **Play
   Animation** to check the current facing in motion. **Ignore duplicate frames**
   simplifies the pose list without removing frames from animation playback.
2. Use **Debug View** to compare artwork, normals, height, occlusion, emission, or
   material against the untinted **Original Artwork** pane. Height's min/max
   fields change the display range, not the stored geometry.
3. Click an opaque tile in either pane to stop playback and inspect it in the
   Pixel Inspector. `⌘`-click extends the selection; **Select all tiles** selects
   the pose's visible identities. Load the matching profile to edit, and use
   **Save Profile** to persist native edits.
4. For bulk authoring, Height offers **Generate Height Ramp**, and Normals offers
   **Apply Normals to All Tiles**. Check whether the scope is the current pose or
   **All animations/poses for this NPC**. Existing authored layers are preserved
   unless the relevant overwrite checkbox is enabled. Read conflict reports
   rather than assuming a shared tile can use one shape in every pose.

These are draw-only reference poses with partial coverage, not proof of every
gameplay state. **Effective Room** inspection is unavailable because synthetic
poses have no gameplay placement. Native edits change the loaded profile; the
separate HTML NPC workbench uses a draft/export workflow instead.

### Room Dashboard (Dungeon height trace)

**Open:** in a live dungeon room with the matching profile loaded, choose
**View → Trace Dungeon Heights…** or press `⌘⇧H`. This writes a self-contained HTML
report and opens it in your browser with the title **Dungeon height trace**.
It is a snapshot, not a live editor; generate it again after changes. File-replay
presentation must be exited/resumed before requesting a fresh live report.

1. Start with **Layers → Both, side by side** to inspect both complete 64×64
   background tile planes, including surfaces hidden in the gameplay view.
   Full-room ordering and captured gameplay-composite views are available when
   the report contains the corresponding evidence.
2. Choose an **Overlay**: Problems, Metadata type, Solver surface classification,
   Placement base, Published height/normals, Solver local height, Authored normals,
   Winning BG, Reachability, Collision plane, or Room art. Read the legend; missing,
   unanchored, conflicting, and unsupported tiles are not interchangeable.
3. Click a map pixel to inspect its tile, or enter **BG**, **X**, and **Y** and
   click **Find** (zero-based tile coordinates, 0–63). With the map focused, arrow
   keys move to adjacent tiles. In a full-room stack, **Shift-click** inspects the
   other background rather than the visible winner.
4. Filter the **Problems** list and select an entry to jump to it. Inspect its
   details and **Wall support sources** to understand missing/conflicting support.
5. Use **Start**, **−1**, **Play**, **+1**, **End**, the **Stage** selector, or the
   timeline slider to follow solver decisions. Click an entry under **Recorded
   decisions for this tile** to jump to that decision. **Show traced paths** helps
   follow support propagation.

This dashboard diagnoses geometry and support; it does not save repairs or
establish complete-room validation by itself. Make authored corrections in the
appropriate editor, save/reload, and generate a fresh report to compare.

## Development and documentation

The lighting and remaster work lives under [`remaster/`](remaster/README.md):

| Path | Contents |
| --- | --- |
| `remaster/runtime/` | Shared remaster implementation and data formats |
| `remaster/profiles/` | Authored game profiles |
| `remaster/tools/` | Authoring tools, test runners, and game-specific utilities |
| `remaster/tests/` | Standalone regressions, scene probes, and coverage audits |
| `macosx/` | macOS frontend, Metal presentation, and shaders |

Further reading:

- [Lighting and performance](remaster/docs/lighting/00-index.md)
- [Geometry and placement](remaster/docs/geometry/00-index.md)
- [Authoring and inspection](remaster/docs/authoring/00-index.md)
- [Remaster test guide](remaster/tools/remaster-tests.md)
- [A Link to the Past tools](remaster/tools/ALttP/README.md)

Run the curated portable regression suite from the repository root:

```sh
python3 remaster/tools/run_remaster_tests.py --suite full
```

Add `--metal` to include GPU checks on a supported macOS setup. Some probes
require separately supplied captures or other fixtures; see the test guide for
requirements and coverage limits.

## Upstream and license

Snes9xGI is a fork, **not the official Snes9x repository**. It builds on the work
of the Snes9x authors and contributors. For the original emulator and general
emulation documentation, see [upstream Snes9x](https://github.com/snes9xgit/snes9x)
and its [wiki](https://github.com/snes9xgit/snes9x/wiki). Upstream builds do not
include this fork's lighting work.

See [LICENSE](LICENSE) for the Snes9x license and copyright notices.
