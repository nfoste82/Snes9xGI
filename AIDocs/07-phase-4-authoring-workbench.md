# Remaster Phase 4: Authoring Workbench

## First Implemented Slice

### Live layer inspection (2026-10-23)

Cmd–Shift–K now cycles All/BG1/BG2, using real raster isolation and fresh ownership
for clicks. Remaster Lighting moved to Cmd–Shift–S; surface debug remains in View
without a shortcut. Paused cycling advances one emulated frame, retains pause,
clears stale selection and preserves GI/debug selection. Cmd–Shift–D/S work in
isolated views; live click-opened packets retain surface diagnostics too. No translucent blend or
file-only hidden-layer reconstruction. BG3/BG4 and Mode7 identity remain outside
this first authoring cycle. See `remaster/docs/authoring/layer_inspection.md` for controls,
tests, dynamic OBJ distinctions and required native review.

### Initial Tile Locations selection (2026-10-23)

The native click inspector now displays `Room tile (x, y) BGn` from the exact
selected occurrence's retained context location, explicitly zero-based 8px tile
units. Outdoor records are labeled World tile. BG1/BG2 without captured location
evidence report unavailable; draw-only NPCs/OBJ/HUD do not claim room coordinates.
Twenty-one inspector source/layout tests pass; fresh native visual review pending.
Release build with coordinate line passes (`build/inspector-tile-coordinates-release-build.log`).
Build Debug/Release sequentially: they share Xcode's build database even across
configurations, and concurrent builds can fail with `database is locked`.

EndFrame now retains independently located BG occurrences even when an identity
has zero or one named context. Previously it pruned these records, preventing
Tile Locations selection to create the contexts in the first place. Supplied
Room051 capture071 has two visible `fda59404d2049e61` doorway occurrences but
zero stored locations; use a fresh live frame after rebuilding. Production
EndFrame/capture-roundtrip regression (also ASan/UBSan), binding and scroll tests
pass. No authored profile edits; fresh native click/assignment/Undo review pending.
See `remaster/historic-investigations/context_location_selection_report.md`.

### Metadata sprite selection repair (2026-10-21)

Superseded by movable sprite footprint authoring: Metadata now retains OBJ
occurrences too, allowing repeated identities in a sprite obstacle assembly.
See [`remaster/docs/geometry/sprite_obstacles.md`](../remaster/docs/geometry/sprite_obstacles.md). Select
Tile Locations remains background-only; use Select Tile Types plus Metadata
and Cmd-click every occurrence, including repeated tile artwork.

The initial repair made Metadata occurrence/obstacle selection apply only to 4bpp Background
instances. OBJ props and NPC tiles retain ordinary identity selection instead
of clearing the selection through an empty background footprint. The movable
Room051 ornament in `frame_room051_003.s9xrmf` is six 16x16 OBJ sprites (OAM
116–121); all 1,518 visible sprite pixels have valid links and now route to
identity selection. `remaster/tests/obstacle_group_editor_test.cpp` accepts this local
capture as an optional argument for the fixture regression. Synthetic tests and
arm64 Debug build pass; fresh native click verification is pending. Use Select
Tile Types for sprites; Select Tile Locations still requires a background
context location. No authored profile or room-height metadata was changed.

### Offline NPC pose workbench (2026-10-12)

Native integration added 2026-10-13: **Window > Remaster NPC Poses** loads the
same generated manifest directly, with actor/context, facing and pose menus,
same-facing playback and click/Command-click routing into the existing inspector.
The native JSON decoder checks canonical hashes and converts SNES BGR555 to the
inspector's RGB555. Separate retained NPC/scene packets keep pose picks out of
game-window presentation. Pose picks stop playback and pause live emulation;
resume clears their selection, and scene clicks return to scene inspection.
Matching loaded-profile edits use existing painting/copy/paste/Undo/Save,
including offline profile load after a pose pick. Effective placement inspection
is disabled because draw-only poses have no gameplay datum. Pose tile variants
are singleton to prevent accidental semantic-group animation-copy operations.
Portable assembly tests and the native-decoder corpus test pass (739 poses,
278,134 opaque canonical picks); arm64 Debug and Release app builds pass. Fresh
interactive window/paint/Undo/save/reload/resume verification is pending.

Follow-up: NPC names now group all graphics/palette contexts, show aggregate
pose counts, and restrict context/pose menus. Whole-pose debug selector provides
Artwork, Normals (instance-flip-aware), raw local Height, Occlusion, Emission,
and Material; profile edits are refreshed on draw. Missing height/material is
magenta. Inspector layer and tile actions have separate rows, with undoable
horizontal/vertical pixel-position flips for authored layers (including the
doorframe mask). Normal-layer flips additionally negate X for a horizontal flip
or Y for a vertical flip (including selected geometry variants); Z, emission
channels and unrelated layer options are retained.
`layer_editor_test.cpp` checks both axes, channel isolation, absent layers and
double-flip identity; pose tests check debug flip orientation, missing-vs-zero
and edited samples; native corpus checks verify NPC grouping/counts.

Pixel Inspector also has **Shift ↑ / ↓ / ← / →** buttons below the flip row.
Each click translates the selected authored layer one displayed pixel within
each selected 8×8 identity, with no wrapping or cross-tile transfer. Exposed
pixels use zero height/emission/doorframe, +Z normals, occlusion 255, or empty
material selector (tile default). Vector directions do not change. Selected
flip-specific geometry uses display-to-canonical translation; named contexts
use existing context-aware layer writes. Missing layers, Artwork, Metadata and
read-only Effective Room height cannot shift. One click is one profile Undo;
other layers/options are preserved. `layer_editor_test.cpp` covers all four
directions, signed heights, channels, clipping/default edges and absent layers.

Pixel Inspector adds **Rotate 90° ↺ / ↻** beside the flip buttons. Each click
rotates only the current authored layer within each selected 8×8 tile, with one
Undo for the selection. Normals rotate XY directions as well as pixel positions;
Z and RGBA channels are unchanged. Emission color-source bits and doorframe bits
rotate with their pixels. Flip-specific geometry rotates in displayed coordinates
while retaining gameplay-space vector directions; named contexts use context-only
writes. Artwork, Metadata, grouping, missing layers and Effective Room height are
not rotatable. Portable layer tests cover both directions, signed values, all
channels/masks, isolation, inverse/four-turn identity and all preview mirrors.
All 18 inspector source/layout tests and the arm64 Debug build passed (2026-10-23).
Interactive click/copy/paste/rotate/Undo verification remains pending.

Roster expansion: `alttp_npc_catalog.py` grows the library from 11 to 69 named
families (134 contexts, 1,265 poses). Explicit room/world subtype filters and
special-overworld exit tables close ordinary NPC context gaps; follower and
Uncle equipment DMA is applied before hashing; RAM/VRAM restored per pose.
Seven Python tests and the full native corpus decoder pass (454,464 picks).
Export audit preserves all 573 existing authored assets and adds 2,348 missing
layers in a separate candidate. General character gaps and borrowed crystal-
maiden context are recorded in `remaster/tools/ALttP/NPC-WORKBENCH.md`; model availability
still does not prove entry graphics/palette parity or gameplay reachability.

`remaster/tools/ALttP/alttp_npc_workbench.py` and its draw-only local-reference harness
provide assembled NPC browsing rather than screen-cell animation tracks. See
`remaster/tools/ALttP/NPC-WORKBENCH.md` for generation/start/edit/export commands and gaps.
The local corpus currently has 52 contexts, 739 modeled/unverified poses across
11 types, 11,288 tile parts and 232 eligible suggested hashes. Automatic local
13-row ramps use the existing runtime sprite-part signature; silhouettes seed
canonical rounded normals, not anatomy recognition. 101 cross-pose normal
conflicts were omitted by the corpus audit. Inherited graphics contexts block
automatic suggestions, background-shared hashes are excluded, existing profile
layers remain authoritative/read-only, and new OBJ prop groups supply matching.
Runtime-parser/serializer-validated candidate export added 586 missing layers and
preserved every field of the source profile's 573 assets. Six tests cover flips,
transparency/ambiguity, profile text preservation, schema/data rejection, browser
JS syntax and HTTP suggestion/save/stale-revision handling. Contact-sheet visual
inspection was performed; interactive browser painting and in-game lighting
verification remain pending. No native application sources or authored profile
were changed by this task. This is partial draw-state coverage, not all NPC poses.

### Optional Doorframe authoring (2026-10-07)

Choose Metadata > tile role `door` and Apply Metadata. The layer dropdown then
offers Doorframe only for that focused Door identity. Its checkbox is the
boolean paint brush: checked true, unchecked false. Click/drag the canonical
8x8 preview to paint; toggling the checkbox with a selected pixel edits that
pixel. Gold pixels are frame; non-frame pixels display existing artwork and
retain existing authored geometry. Purple means mask absent/unknown. The first
paint authors a complete mask initially all false. Reset Layer restores unknown,
not an explicit empty mask. Copy/Paste Layer targets other Door identities only;
Copy/Paste Tile carries all metadata. Apply to Animation explicitly copies the
Door role/semantic annotation and mask while preserving each phase's geometry.
All operations use existing Undo/profile saving; changing away from Door clears
its mask with the same undo snapshot. No sample hashes are annotated by code.
The Authored/Profile vs read-only Effective Room height inspector is unchanged.

Profile v21 / capture v29 semantics are in the format notes. HTML role selection,
note/context saves, refresh and export preserve the optional compact mask; native
profile Door annotations supersede stale sidecars. HTML has no pixel-mask brush.
The atlas compiler carries masks and protects existing Door stair-height arrays,
including stale floor-group cases. Door is an authoring-only structural category,
not a Wall/Floor/Stair classification or a one-cell border-ramp candidate. No
automatic dispatch-provenance attachment, frame base, or floor inference exists.
Door direction/part controls are deferred: the existing wall-facing contract
does not provide a separate door direction model.

October14 persistence investigation: three reported door-art identities lost
nondefault occlusion between historical captures057/066; restored only those
confirmed arrays, preserving newer height edits. Serializer roundtrips all66
saved profiles without observed loss; originating mutation remains unresolved.
Semantic atlas Door edits now preserve existing per-asset doorframe masks when
the annotation omits that independent field (explicit replacement/nonDoor removal
remain supported). Twelve atlas tests and profile persistence regression passed.
See `remaster/historic-investigations/profile_occlusion_recovery_report.md` for source pins and recovery.

Checks: `xcrun clang++ -std=c++17 -Wall -Wextra -pedantic` with
`remaster/{doorframe,doorframe_placement,tile_semantics,profile_role_only,inspector_height,animation_browsing,emission_direction}_test.cpp`;
Python `-B -m unittest test_doorframe_metadata test_alttp_tile_semantic_atlas test_alttp_atlas_profile`
from remaster/tools/ALttP (21 checks). Full arm64 Debug build passed; fresh native
click/drag/toggle/copy/reset/Undo/save/reload visual verification is pending.
Broad remaster smoke hits the previously documented user's 12-vs-11 group
assertion; profiles/metadata authored sources were not modified for testing.
Room060 baseline v2 validator was also run with the existing complete doorway
graph, ALTPPD1/ALTPAT1/state, generated v12 profile and `room-060-v12.bin`:
711/711 walkable placements (437/274 per plane), 106/106 fallback placements,
24 overlap cells and no missing/conflicting support placements; **failed** on
12 compiled-map mismatches. This pre-existing artifact is not room approval and
was not repaired in this authoring-only task. Report retained at
`/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/door-authoring-room060-validation.json`.
No authored Door masks were automatically assigned and no room corpus height
coverage is claimed. Future attachment needs dispatch/assembly provenance and
independent gameplay-plane support, not a uniform door/floor base.

### Native semantic metadata (2026-10-07)

The inspector layer menu now includes **Metadata**: tile role, canonical wall
facing(s), inside/outside corner, context-dependent use, and notes. **Apply Metadata
to Selected Tiles** commits the complete form to the editable profile as one Undo
operation; **Save Profile** persists it and publishes the active profile. Native
edits target selected hashes, not automatic ROM conversion aliases. These semantic
fields are independent of per-pixel normals/heights/materials: classifying a wall
does not regenerate its geometry or rewrite asset groups. Context-dependent roles
are retained for authoring but show unknown in the frame Tile Types diagnostic.

Profile v20 stores full annotations with `tile_semantics_authored = true` and
`tile_semantic_normals`, `tile_semantic_corner`, `tile_semantic_context_dependent`,
`tile_semantic_note`. Explicit unknown records preserve reset intent. Existing
HTML JSON supplies the initial form when no explicit profile annotation exists.
Compiler regeneration gives explicit profile annotations precedence over sidecar
annotations, including alias expansion.

October14 concurrent-save update: Save Profile three-way merges loaded baseline,
session and current disk. Independent tiles merge automatically; conflicting
records open one overwrite-session/keep-disk/cancel dialog. Keep Disk retains
session conflicts and prompts again on later Save; reload/discard clears them.
Settings/materials/groups/area lights also merge, with complete validation.
External rebase clears stale whole-profile Undo snapshots. Portable tests and
Debug/Release builds pass; interactive checks pending. See `remaster/profile_merge.md`.

The app registers the editing profile in
`build/remaster-geometry/semantic-profile.json` on save/open HTML. The protocol-v2
HTML server rereads changed files, mirrors explicit profile annotations to JSON,
and idle browser pages poll every two seconds. Browser writes require the viewed
revision; stale writes are rejected. Profile-backed HTML saves patch semantic
fields in the registered profile, preserving its remaining text/layers. Native
save merges external changes and prompts on conflicting records. Restart pre-v2
servers. The standalone HTML workflow remains JSON-only
when no profile marker exists. Metadata form, browser autosave, and simultaneous
editing need fresh interactive verification.

Release build, native semantics round-trip/validation test, role-only test, ten
semantic atlas tests and eight compiler tests pass. The broad remaster smoke test
currently stops at its hard-coded 12-group assertion: the user's current authored
profile has 11 groups. No authored profile was changed for validation.

### Paused click-to-edit (2026-10-02)

With a matching profile loaded, left-click a tile during live emulation to pause
and capture/select it, or pause first and then click.
The producer thread writes the last complete displayed packet without advancing
the game, then the UI opens it and selects the clicked tile in the existing
inspector/editor. Further clicks select within that retained capture rather than
writing again. CMD-click keeps the existing multi-selection behavior. Lighting
need not be enabled: loading a profile enables inspection packet production.
Emulated mouse devices and freeze selection do not intercept clicks this way.
If the profile was loaded while already paused with no completed packet, allow
one live frame before clicking. Captures still contain original artwork rather
than debug-view tint or GI compositing. Resume/ROM changes cancel pending UI
handoffs. A fresh interactive click/edit/resume check is pending; portable
inspection-packet/capture-path checks and the arm64 Debug build pass.

Repeat-capture lifecycle repair (2026-10-06): Escape/controller and function-button
resume now dispatch to the same UI-thread `resume` method as menu resume, clearing
the retained packet/selection and invalidating pending capture handoffs before
live frames continue. Previously those input paths only changed the pause flag,
so a later click redrew the first capture for one frame while emulation continued.
The producer stays paused until asynchronous UI cleanup finishes; a session check
rejects stale resume requests after ROM changes. Debug and Release builds and
`git diff --check` pass; fresh interactive click/resume/move/click validation is
still pending.

Capture output is now unique: `frame_room061.s9xrmf`, then
`frame_room061_001.s9xrmf`, `_002`, etc. Outdoors it uses Link's hexadecimal world
coordinates, e.g. `frame_overworld_x1234_y5678.s9xrmf`. Other ROMs use `frame` plus
the same unique index rule. Exclusive file creation prevents replacement, including
simultaneous writers. The running menu capture retains its 120-frame animation
behavior; paused menu capture writes one frame immediately. Capturing an already
opened replay uses `frame_replay` to avoid naming unrelated game RAM as its room.
The on-screen message shows the final name for running captures; paused captures
log the actual written path.

The first Phase 4 slice turns the no-ROM capture replay into a selectable frame
inspector. While a `.s9xrmf` capture is open, clicking its image maps the view
coordinate to the captured pixel grid and opens a modeless **Remaster Pixel
Inspector** panel.

The selectable monospaced report includes:

- Captured pixel coordinate and RGB555 value.
- Raw main-screen owner and one-based tile-instance link.
- Versioned decoded tile hash.
- BG/OBJ source and source index.
- Tile number, palette, and VRAM address.
- Profile match status and winning rule line.
- Asset group and material.
- Counts of distinct visible instances and linked visible pixels using the
  selected tile identity.

Selecting a tile also highlights every visible pixel with the same decoded tile
identity in yellow. The highlight is generated from
`S9xRemasterFrameOccurrences()` and remains active when cycling Original,
Surface Overlay, and Surface IDs with `Command-Shift-D`. Pixels with no captured
tile instance still produce a coordinate/color/owner report and clear the tile
highlight.

Selection state and the inspector are cleared when a different capture opens or
live emulation resumes. All inspection data comes from the retained capture; no
ROM, active profile, or mutable live ownership buffer is required.

## Tile Preview And Frame Browsing

### Full-brightness palette artwork (2026-10-07)

Native Artwork mode and the separate artwork reference now prefer full-brightness
palette colors captured at each ordinary BG/OBJ tile draw, before INIDISP,
color-window clipping and color math. CGRAM BGR555 is converted to capture RGB555;
direct-color tiles use their original index/palette formula without brightness.
The clicked occurrence supplies its exact palette; a per-identity fallback retains
complete nonzero-index art for animation variants absent from the representative
scene. Index zero retains the transparent checkerboard. Final scene colors and
existing From Visible Tile/Animation emission-import semantics remain separate.

Frame v30 stores canonical per-instance palette art plus animation fallback art.
Older captures remain readable but require recapture to gain palette artwork.
`remaster/tests/palette_artwork_test.cpp` passes in Release mode: black composition,
hidden opaque pixels, transparency, canonical flips, occurrence-specific colors,
direct color, v30 round trips with/without SCN1, truncation rejection, animation
retention and reads of legacy room041/room041_004 captures. Animation browsing
checks and arm64 Debug/Release app builds pass. Fresh room041 GUI verification
is pending; quit/relaunch the rebuilt app and create a new click capture.

### Authored versus effective height inspection (2026-10-07)

Height mode has **Authored / Profile** and **Effective Room (read only)** preview
domains. Both report the selected canonical pixel's numeric local/effective
height, signed instance base, and whether the local source is authored data,
a placement-local override, or the runtime's base-only zero-local fallback.
The scene pick retains the actual main/subscreen instance and canonical pixel.
Plain clicking an already-highlighted identity clears the selection (restored
2026-10-07); Command-click toggles only that identity in a multi-selection.
The occurrence menu permits an explicit packet-instance choice; multiple matches
without a pick remain ambiguous, and animation variants absent from the
representative frame have no effective preview. No highest-plane selection is
performed. Packet data does not identify the solver rule/gameplay plane, so the
report names the stored local source, not invented provenance.

Effective mode uses nearest canonical samples and the signed Scene Controls
height display range. Reconstruction/derived normals remain authored previews.
Effective mode disables paint/value/fill/step/reset/paste/animation-copy edits.
Copy still copies profile-local data, never placement overrides or base offsets.
A loaded profile is authoritative even when its height layer is missing/reset;
without a profile, captured per-asset local samples are inspectable read-only.
First authoring of a missing layer deliberately initializes local zero samples;
missing layers themselves are reported as missing, not authored zero.

`remaster/tests/inspector_height_test.cpp` checks local 0..7 versus effective 32..39,
overrides, all flips, signed/base-only/missing data, ambiguous/unique/detached
occurrences, profile refresh, local save/undo and schema20 annotation preservation
with assertions active in Release. Debug/Release portable checks, animation
browsing and semantic round-trip checks pass; app build and interactive
pick/occurrence/paint/Undo/Save verification are delegated to the parent task.

### Profile reload/save ordering (2026-10-06)

`loadRemasterProfileChecked:` now resolves pending edits before reading the
requested file. Previously it parsed the old file, prompted to Save, then
activated that pre-save snapshot; reloading the current profile could therefore
discard freshly saved edits in memory and a later save could overwrite them.
This is a demonstrated code path, not proven attribution for the missing torch
layers in `frame_room061_018`. That capture's pinned profile already lacks
height/normal/occlusion/emission layers for `08d88f03548fde48`,
`c9d682aa96f62b62`, and `e9f8444b3af50ba3`; its middle variants retain them.
The root `alttp-profile_backup.toml` has matching torch records. Earlier
`frame_room041_001.s9xrmf.profile.toml` retains the lost layers.

Single-frame inspection filters only packet metadata; the full editable profile
is retained. `animation_browsing_test.cpp` now checks repeated single-frame
refreshes and save/reload after editing the visible phase, including unseen
phase height, normals, emission and depth/omnidirectional flags. Release-mode
portable checks with the room061_007 fixture and the arm64 Release build pass.
Interactive same-profile reload/Save confirmation remains pending. No authored
profile data was restored during this investigation.

### Torch browsing regression (2026-10-03)

The inspector resolves capture-local animation tracks by tile identity before
falling back to an instance's semantic asset group. Profile refresh retains those
tracks and their instance memberships. `frame_room061_007.s9xrmf` contains three
decoded/color-retained variants each for `125926cbfb8f3f5c`, `e9f8444b3af50ba3`,
and `73caad274b5bb270`; `fd86d3ed217c0d03` has one observed identity. The standalone
`remaster/tests/animation_browsing_test.cpp` verifies these counts before/after repeated
profile refreshes, missing/reclassified instance groups, and static-tile fallback.
Compile with C++17, including `-O2 -DNDEBUG`; optional arguments are the `_007`
capture and its `.profile.toml` sidecar. Checks and the arm64 Release build pass.
The prior fix was built only in Debug while the user's active app was Release.
Quit/relaunch the rebuilt Release app to load the correction; a new capture is
unnecessary. Fresh GUI navigation confirmation remains pending.

The inspector's **Open in HTML Metadata Tool** button opens the focused canonical
tile identity (including the currently browsed animation variant) in the default
browser at `http://127.0.0.1:8765/?tile=…`. It probes `/api/status` and reuses an
existing ALTTP Tile Semantics server. Otherwise it opens a foreground launcher
in Terminal and waits for server readiness before opening the browser. Control-C
or closing that Terminal session stops the server. The generated launcher is
`~/Library/Application Support/Snes9x/Remaster/HTML Metadata Tool.command`.
The project location is inferred from the build source path or chosen once via
a folder picker and remembered as `RemasterMetadataToolProjectPath`. Its existing
atlas/database/room-image paths are passed explicitly; no background daemon is
created. Older servers without `/api/status` must be restarted. The button does
not require an editable profile and is disabled when no tile is selected.

The second Phase 4 slice adds a 16x nearest-neighbor preview of the selected
tile's canonical, unflipped 8x8 decoded palette indices to the inspector. Index
zero uses a checkerboard and nonzero indices use a depth-scaled grayscale ramp;
the capture does not yet retain CGRAM colors, so the preview deliberately shows
decoded identity data rather than implying final palette color.

For capture-local animation groups, Previous and Next cycle through animation
frames in capture order. The label reports the frame position, full tile ID,
decoded availability, and visible-pixel count. Choosing a frame updates the
yellow occurrence highlight to that identity. A captured frame that was not
decoded in the representative scene remains navigable and is explicitly
reported as unavailable instead of displaying stale art.

Frame schema v2 stores ordered asset-group membership alongside decoded assets.
The decoder remains compatible with schema v1 captures and derives available
group members from captured instances when explicit membership is absent.

## Per-Pixel Authoring Model

Tile metadata must not be modeled only as one value for an entire tile. Each
canonical decoded 8x8 asset needs independently viewable and editable metadata
layers, including at minimum:

- A per-pixel material selector. One tile may contain several materials, such as
  stone beside water at a pool boundary. The tile-level or rule-level material
  remains useful as a default, but selected pixels can override it with another
  named material.
- A per-pixel occlusion value. Thin features such as jail bars may block light
  on only one or two columns of pixels; the rest of the tile must remain
  non-occluding. Occlusion is independent of the material selector and must not
  be inferred solely from a tile-wide `casts_shadow` flag.
- Per-pixel height, and later normal and emission data, as separate layers rather
  than properties coupled to the visible tile color or occlusion layer.

Each asset with a height layer also has a reconstruction mode. `nearest` is the
default and preserves discrete pixel-sized geometry. `linear` reconstructs a
continuous surface between the same authored pixel-center samples and derives
geometric normals from that surface. This setting is render metadata only:
enabling or disabling interpolation must never resample or mutate the 8x8 height
values. The editor must therefore preserve and display the identical underlying
values in both modes and provide a preview of the reconstructed result.

Linear reconstruction may sample across a tile boundary only when adjacent
instances are compatible members of the same continuous surface; otherwise it
clamps at the tile edge. Authored normals remain independent shading detail, and
height interpolation does not implicitly filter the occlusion layer.

The editor must provide an explicit inspection/edit mode for each layer. A user
must be able to isolate the material map or occlusion map, inspect the numeric or
categorical value under the cursor, paint individual source pixels, and compare
the layer against the decoded tile artwork. Layer overlays may aid context, but
false color cannot be the only way to identify a value.

These maps are authored in the tile's canonical unflipped 8x8 orientation. At
runtime, horizontal and vertical instance flips apply identically to material,
occlusion, height, emission, and artwork coordinates; normal components also
need the corresponding sign transform. Animation frames remain distinct tile
assets, even when the workbench offers operations to copy or apply a layer
across the group.

The original semantic-profile implementation did not satisfy this model: it
resolved one material name for the whole matched tile instance and had no stored
auxiliary maps. The implemented profile/workbench schemas below add per-asset
layer data without expanding the hot visible-pixel buffer into full material
structures.

### Implemented Foundation

Profile schema v2 adds repeatable `[[assets]]` sections keyed by canonical tile
identity. An asset may contain any of these row-major 8x8 layers:

```toml
[[assets]]
tile_hash = "v1:4bpp:0123456789abcdef"
materials = ["stone", "stone", "", ...] # exactly 64 names
occlusion = [255, 255, 0, ...]            # exactly 64 values, 0-255
height = [0, 0, 32, ...]                  # exactly 64 values, 0-255
height_sampling = "linear"                # nearest (default) or linear
```

An empty material selector inherits the material selected by the matching rule.
Nonempty selectors must name a defined material. Occlusion is explicit coverage:
zero does not block and 255 fully blocks, leaving intermediate coverage available
without changing the format. Missing occlusion defaults to 255 for all 64 pixels;
only layers with lower values need storage. Saving profiles and captures omits
all-255 arrays, and resetting occlusion restores implicit 255. Unknown-height
pixels do not occlude even at full coverage. The parser rejects wrong layer sizes, out-of-range
coverage, duplicate tile sections, and unknown material names. Profile schema v1
remains accepted but cannot contain `[[assets]]`.

Frame schema v4 snapshots these layers so the offline inspector remains independent
of the ROM and live profile. The frame decoder remains compatible with schema v1
through v3. The inspector now has Artwork, Material, Occlusion, and Height modes. Material
selectors receive deterministic false colors while inherited pixels use a neutral
checkerboard; occlusion shows effective coverage, including implicit 255, and the
inspector identifies absent overrides as `default 255`. Missing other layers retain
the visible tile artwork and report their absence explicitly. Missing material,
height, normal, and emission layers use a red
checkerboard and are reported explicitly rather than appearing as authored zeros.

Loading the canonical profile beside a capture enables per-pixel editing. The
Material mode paints a named selector or the inherited default; Occlusion and
Height paint byte values. Changing nearest/linear height reconstruction updates
only the asset setting and never changes the 64 height samples. Missing layers
are initialized on first paint. Save deterministically serializes the complete
profile, validates that text with the runtime parser, and atomically replaces the
loaded TOML file. A schema-v1 profile is upgraded to schema v2 when the first
asset layer is authored.

The tile preview now supports click-drag painting. Material clicks retain their
direct paint behavior; an Occlusion or Height click selects a source pixel for
precise slider editing, while dragging paints the current slider value across
each entered cell. The drag snapshots its byte value before selection updates,
so the starting pixel cannot replace the active brush. One drag is one undo
operation. Slider edits and height sampling changes are also undoable through
the standard Edit menu, and dirty state is recalculated against the last loaded
or saved deterministic profile.
When a layer first becomes authored, unchanged values are copied from captured
metadata instead of being reset.

Occlusion mode also provides **Fill Opaque Pixels**. It writes the current byte
value to every nonzero canonical palette index and zero to transparent index-zero
pixels across all selected tile identities as one undoable operation. This gives
multi-tile sprites a fast whole-artwork occlusion workflow without requiring an
NPC-level grouping model.

Height authoring retains normalized 0-255 samples without assigning a game-
specific world unit. The tile preview can isolate or blend artwork with raw
samples, nearest/linear reconstructed height, or normals derived from that
reconstruction. The selected pixel reports both its byte and normalized value.
The shared byte control now provides decrement/increment arrows and a directly
editable numeric field above the slider. **Fill Entire Tile** sets all 64 height
samples from that control before individual refinement. **Tile -1**, **Tile +1**,
**Tile -8**, and **Tile +8** offset every height sample on the focused tile by
the indicated byte amount, clamped to 0-255, preserving the existing map shape
as a single undoable action.
**Apply to Animation** explicitly copies the current map and reconstruction mode
to every variant in the selected asset group as one undoable operation. The GI
debug cycle includes a full-frame **Height** view; missing metadata is purple.
Direct lighting maps normalized height through the profile coordinate scale,
uses three-dimensional receiver-to-emitter distance, and applies provisional
height-derived normals. Pixels without authored receiver or emitter height use
zero. Direct and indirect visibility now march the full three-dimensional segment,
comparing interpolated ray height with authored blocker height; missing-height
occluders retain the legacy infinitely-tall fallback.

The Normal mode authors an independent XYZ vector for each canonical tile pixel.
Six major-axis presets cover flat floors, wall faces, and mirrored orientations;
custom floating-point XYZ fields support slopes and curved details. Typing and
tabbing between fields do not change metadata: the **Update** button to their
right validates and applies the complete vector in one undoable edit. Invalid,
nonfinite, and zero-length directions are rejected without modifying any tile.
Input vectors are normalized into three bytes per pixel, previewed as RGB normal colors, and can
be painted, filled across a tile, reset, or applied across an animation group with
undo. Authored normals override height-derived normals. Runtime horizontal and
vertical tile flips negate the corresponding canonical X and Y components.
Applying both flips rotates the normal 180 degrees around camera-forward +Z,
which handles opposite-facing instances of one wall tile without duplicate normal
maps. Normal mode displays a canonical axis widget beside the tile preview: +X
points right, +Y points down, +Z points toward the viewer, and the selected
normal is drawn in yellow with its Z component. The circle is an interactive
hemisphere picker: its center points along Z, its rim lies in the XY plane, and
intermediate positions combine all three components using
`Z = +/-sqrt(1 - X*X - Y*Y)`. Dragging previews the vector and XYZ fields; releasing
applies it to the selected canonical pixel across selected tiles as one undoable
edit. Dragging outside the circle clamps to its rim. **Cmd-drag** locks the
current XY direction and adjusts Z tilt with relative vertical motion (up increases
the Z magnitude, down decreases it); XY magnitudes scale to retain unit length.
Cmd-click does not snap the vector, and the locked direction survives reaching
the Z pole. A pure Z starting normal, which has no XY direction, defaults to +X
when tilted away from the pole. The same modifier works on the Area Settings
direction picker. **Shift-drag** holds X constant and changes Y with vertical
motion; **Option-drag** holds Y constant and changes X with horizontal motion.
Z is recomputed on the selected hemisphere to keep a unit vector, and motion
clamps at the remaining disk boundary without changing the locked component.
Modified clicks do not snap. Shift+Option holds both components; Cmd takes
precedence over either axis lock. **Back (-Z)** selects the
rear hemisphere and changes each selected normal's Z sign without replacing its
X/Y tilt. The vector fields, presets, picker, and **Fill Entire Tile** remain
available when multi-selection has cleared the canonical pixel selection. In
that state, **Update** remains disabled because it has no pixel destination, but
**Fill Entire Tile** validates, normalizes, and applies the drafted vector to
all selected tile identities. Paint uses the last applied normal rather than
uncommitted numeric text. Before a normal layer is
authored, the preview retains the visible tile artwork rather than showing a
missing-data checkerboard. The last successfully loaded
profile path is retained and a matching profile is reattached when a capture is
reopened, so authoring controls have a valid save target across app launches. A
missing or mismatched profile keeps the capture read-only.

Profile schema v6 adds an undoable **Opposite-Facing Direct Light** tile option
to Normal mode. It evaluates direct light against both `(X, Y, Z)` and
`(-X, -Y, Z)` and keeps the stronger positive response. This supports wall art
reused on opposite faces while preserving viewer-facing normal tilt. Occlusion
and indirect-light transport remain one-sided and unchanged. Frame schema v10
stores the option for replay; older captures treat it as disabled.

Replay selection supports Unity-style multi-editing for Normal mode. A plain
click selects one tile identity; Command-click adds or removes an identity, and
all visible occurrences of every selected identity receive the post-lighting
yellow highlight. The most recently selected identity remains the focused tile
shown in the preview. Normal paint, presets, component edits, whole-tile fill,
normal-layer reset, and opposite-facing direct light apply to all selected tile
identities as one undoable edit. XYZ fields show `-` for components that differ
at the selected canonical pixel, while the opposite-facing checkbox uses its
mixed state. Leaving mixed XYZ fields blank when clicking **Update** preserves
each tile's corresponding components before renormalizing its vector.

Normal mode labels its vector editor and selected-pixel report as per-pixel data,
while opposite-facing direct light is grouped separately as per-tile lighting
metadata. Selecting another canonical pixel changes the normal fields but not
the opposite-facing setting.

The inspector provides **Copy Layer**, **Paste Layer**, **Copy Tile**, and
**Paste Tile** actions backed by the macOS clipboard. Layer copy records the
active category and its complete canonical 8x8 data; Height also includes its
sampling mode, and Normal also includes opposite-facing direct light. Tile copy
records every effective metadata layer and tile option. Paste preserves each
destination tile identity, applies to all selected tile identities as one
undoable operation, and is enabled only for a clipboard payload with the
matching scope and layer.

**Apply Frame to Other Frames** copies every effective metadata layer and tile
option from the currently browsed frame to all other frames in its
current asset group.
This includes material selectors, occlusion, height and its sampling mode,
normals, emission, and opposite-facing direct light. Effective capture metadata
is used when a layer has not yet been overridden in the loaded profile. The
result is stored as authored profile data in one undoable operation.
When a source emission pixel's RGB exactly matches its visible artwork color,
the destination receives only that pixel's emission intensity. Its emission RGB
is regenerated from its own visible artwork, so every frame's artwork-colored
emission continues to match that frame's artwork. Custom emission RGB values
continue to copy unchanged; pixels not visible in either frame also remain
unchanged.

**Apply Tile to Variants** copies every authored metadata layer and tile option
from the currently browsed frame to all frames in its current asset group.
This includes material selectors, occlusion, height and its sampling mode,
normals, emission, and opposite-facing direct light. It intentionally copies
the authored profile record, not capture-only fallback metadata, and is one
undoable operation.

Loading a profile also opens the modeless **Remaster Scene Controls** panel for
settings not tied to one tile. These are profile-wide until explicit room
identity allows them to move to per-room records. **Original Scene RGB
Contribution** scales only the artwork term in the final linear composite and
defaults to 0.65. **Samples Per Frame** selects 1-16 indirect estimates, while
**Accumulate and average samples** defaults on and averages complete independent
bounce chains within one render. Accumulation resets for every emulated/replay
frame and is not temporal history. The panel also includes **Indirect Light Bounces**,
an undoable integer from 0 through 16 with immediate replay preview and profile
save support. The GI debug cycle includes a separate Indirect Light view, and a
small bottom-left overlay in the game view reports the active GI debug mode.
**Height Scale** edits the profile coordinate scale. Saving from either panel or
from the unsaved-changes prompt first validates and commits pending field text,
so clicking Save while that field still has focus cannot serialize its old value.
**Indirect Light Roughness** is an undoable profile-wide value from 0 through 1:
1 preserves diffuse transport, while lower values narrow nonmetallic outgoing
bounce lobes without creating mirror reflections. The continuous lobe is
normalized, but sparse sampling and the transport cap still affect the result;
this is not a physical specular BRDF. Saving the value
requires profile schema v7, and frame schema v11 retains it for replay; older
profiles and captures default to 1.

These controls require profile schema v8 and frame schema v12. Sampling jitters
the existing angular sectors and radial steps; one sample retains the previous
deterministic stencil. Disabling accumulation still runs the configured samples
but displays the last realization instead of averaging them.
Reflective participation and occlusion remain separate: floors and sloped walls
reflect by virtue of being visible surfaces with height and normals, while only
pixels meant to stop a screen-space transport segment need authored occlusion.

The Emission mode paints per-pixel RGBA emission. RGB is selected with a color
well and the byte slider controls intensity, with 25 as the standard 1x value.
The GI debug cycle includes an **Emission** view that displays the per-pixel
authored emission RGB and intensity without direct or indirect lighting.
Clicking selects a pixel without painting it, while dragging paints. The paint
mode chooses Intensity, RGB, or RGB + Intensity; a drag snapshots the chosen
brush values so selecting subsequent pixels cannot change the active stroke.
**From Visible Tile** copies only RGB from the captured RGB555 image and
preserves authored intensity. Its scope can be the selected canonical pixel or
the entire visible tile. **From Visible Animation** applies the same RGB-only
operation to every animation frame that has visible occurrences in the capture.
Unseen source pixels and frames remain unchanged rather than receiving guessed
colors.
The Emission preview has independent Artwork and Emission switches. Artwork is
reconstructed in canonical 8x8 coordinates from visible captured occurrences;
with both switches enabled, emission is additively overlaid for painting context.
**Reset Layer** removes the selected tile's authored layer so material selectors
again inherit the rule material and numeric/emission layers become unauthored.
**Reset Tile** removes all per-pixel metadata authored for that tile. Both actions
are undoable. The inspector remains visible when Snes9x is not the active app.

Image-derived color is intentionally a first implementation. A longer-term
capture-format improvement should retain resolved per-instance palette colors
separately from tile identity. That would reconstruct intrinsic tile colors even
when final scene composition or SNES color math changes the captured image, and
is more accurate than storing only one end-of-frame CGRAM snapshot because CGRAM
may change during a frame.

Frame schema v13 retains the averaged visible RGB555 color and visibility mask
for each canonical tile pixel observed anywhere in an animation capture. This
allows **From Visible Tile**, **From Visible Animation**, emission previews, and
artwork-colored **Apply Frame to Other Frames** behavior to work for variants
that appear only after the representative frame. Schema v1-v12 captures remain
readable, but must be recaptured to gain colors for non-representative variants.

Loading another profile prompts to Save, Cancel, or Discard dirty edits. Opening
a capture from another ROM uses the same protection before detaching the
incompatible editing profile; a compatible capture keeps the profile and edits
attached. Material mode now reports the selected coordinate and material name,
including the inherited default, alongside numeric feedback in the other modes.

## Validation

The portable remaster test passes, including profile/frame v8/v12 round-trip assertions
and linear RGB emission-light summation. The earlier apparent timeout was traced
to an invalid legacy-flip fixture with no subscreen buffer; that fixture and its
schema-v12-to-v6 byte conversion are corrected. The 129-test Metal shader harness, `git diff --check`, and
macOS arm64 Debug build pass. Interactive
validation with the controlled ALTTP capture confirmed click-coordinate mapping,
the inspector contents, yellow highlighting of every visible occurrence of the
selected tile identity, selection updates across different pixels, and highlight
persistence across Original, Surface Overlay, and Surface IDs. The first Phase 4
workbench slice is complete.

Portable tests cover schema v2 group round trips, schema v1 compatibility,
decoded-asset lookup, ordered frame lookup, and the captured-instance fallback.
The macOS arm64 Debug build passes. Interactive validation remains required for
preview orientation, Previous/Next wrapping, unavailable-frame reporting, and
highlight updates while browsing. The drag/undo slice also requires interactive
validation of click-versus-drag behavior, standard Undo/Redo routing, savepoint
dirty-state changes, and each Save/Cancel/Discard path.

The capture command now records 120 rendered frames as one bounded animation
capture. It retains the first frame as the inspectable scene, unions decoded
tile artwork and metadata from the sequence, and proposes capture-local frame
groups for identities that occupy the same source/source-index and 8x8 screen
cell over time and share the same authored profile group classification (or are
all unclassified). Adjacent components therefore form separate tracks, and a
classified door cannot be inferred as a torch frame merely because it later
occupies the same cell. The inferred
groups drive Previous/Next browsing but do not automatically rewrite profile
groups, since camera movement and object replacement can produce false
positives. Keep the scene and camera stationary during capture. Palette-only
animation retains one decoded identity and does not create extra frames.

The explicit normal Update and hemisphere-picker changes pass `git diff --check`
and the macOS arm64 Debug build. Interactive validation is still required for
multi-field typing/tabbing, invalid input, front/back dragging, multi-tile edits,
and one-step Undo/Redo after release.

## Next Workbench Slices

1. Add a reconstructed height-surface preview and cross-tile continuity authoring.
2. Provide structured material,
   surface-class, geometry, and light fields.
