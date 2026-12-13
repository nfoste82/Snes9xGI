# Semantic Profiles

## Scope Completed

This Phase 2 continuation began the strict, platform-neutral semantic profile
foundation, which now provides:

- A small versioned TOML-like parser with no external dependency; schema v13 is
  current and schemas v1-v12 remain loadable.
- ROM SHA-256 binding.
- Named material definitions.
- Named asset groups for animated tile hashes.
- Contextual rules and deterministic specificity resolution.
- Runtime ambiguity diagnostics.
- macOS profile loading through the View menu.
- Profile match results in tile inventory captures.
- Canonical per-tile material, occlusion, height, normal, and emission layers.
- Profile-wide lighting coordinate scale, original-scene contribution, indirect
  bounce count/roughness, reflected-light boost, and stochastic sampling controls.
- An optional `lighting_space.upper_floor_height` byte in schema v13. The
  verified US ALTTP runtime adapter adds this to upper-floor OAM tile
  instances indoors; the default is zero. The captured room `0x61` contains
  both floors on BG2. The runtime has hand-checked spatial masks for rooms
  `0x055`, `0x060`, and `0x061`. A profile-adjacent `.geometry-review/`
  directory can supply opt-in 64×64 BG2 placement maps for live testing in
  selected rooms; these maps are separate from tile metadata in the TOML.

The checked-in ALTTP profile contains authored room mappings and embedded
per-pixel metadata. Explicit authored light records, external auxiliary texture
references, and profile hot reload remain future work; visible emission currently
generates provisional point lights.

## Profile Format

### Save-path implementation

The native editor uses `S9xRemasterPrepareProfileSave` in
`remaster/runtime/profile_merge.h`. Exact equality of baseline/disk bytes and no
pending conflicts permits one validated serialization without a merge. External
edits prepare a reusable record merge plan, finalized/validated after the user's
conflict choice. The editor rechecks disk bytes before atomic replacement and
writes the already validated text through `S9xRemasterWriteValidatedProfileText`;
other callers retain the validating `S9xRemasterWriteProfile` entry point. A clean
successful save clears dirty flags directly instead of round-tripping the profile
again. File format and schema compatibility are unchanged. Regression:
`remaster/tests/profile_save_test.cpp` (full gate); optional first argument runs
complete-profile byte parity and old/new preparation timing, second argument
tests an exact-byte atomic write to a disposable output path.

Profile v35 adds optional `reflectance_boost` in [0,8] to each
`[area_scene_settings.room_NNN]` / shared `[area_scene_settings.overworld]`.
Missing values inherit `lighting_space.reflectance_boost`, now labeled
Reflected Light Boost [Default] in Profile Controls. Area Settings has a
slider/numeric field and Use profile default checkbox. Captures retain the
effective value in the existing boost field. See `remaster/docs/lighting/area_lighting.md`.

Profile v34 separates `tile_role = "doorway"` (fixed frame) from `"door"`
(actual closed/movable door). Pre-v34 Door assets load as Doorway; current
canonical assets are migrated without changing local geometry or masks.
Doorway adds `doorway_support = true/false`; true requires
`doorway_support_direction = "north"/"south"/"east"/"west"` toward its supporting
floor in canonical artwork orientation. Runtime H/V transforms that direction.
Migration leaves support flags false rather than guessing. The Metadata inspector
exposes the flag and direction; Doorframe painting is restricted to Doorway.
See `remaster/docs/authoring/doorway_authoring.md` and the backend implementation report for
runtime ownership limits; adding a Door role does not infer closed/locked states.

Emitter Patch Size has been retired. Legacy `lighting_space.emitter_patch_size`
values1..5 are validated then ignored; saving omits the key. No runtime or scene
setting remains. Frame-v22+ retains a reserved byte (read/discard legacy1..5,
write1) without a schema/layout change. Representative Emitters is unchanged;
zero now uses individual emitting pixels, not rectangular grouping. Historical
profile backups are intentionally untouched.

Profile v33 adds `[area_scene_settings.room_NNN]` and the shared
`[area_scene_settings.overworld]`: optional `original_scene_contribution` in
[0,1] defaults to0.035 in identified areas, and optional `representative_emitters`
in[0,8] inherits the profile-wide count when omitted. Zero disables approximation.
Area Settings edits/persists these independently from directional lighting;
both outdoor worlds share the same scene settings. Captures retain effective
values in existing fields. See `remaster/docs/lighting/area_lighting.md`.

Profile v32 adds optional `lighting_space.link_lamp_brightness` in [0,1600],
default200. Profile Controls supplies a slider/numeric field with scene-setting
Undo, save merging and live/paused-live preview. Zero suppresses lamp transport
only; torches are unchanged. Saved captures retain baked brightness and need
recapture (the live-only lamp index is not serialized). See
`remaster/tests/link_lamp_brightness_test.cpp` and `remaster/docs/lighting/offscreen_emitters.md`.

Profile v31 separates emission intensity from optional explicit per-pixel RGB.
`emission_intensity` is 64 bytes: every pixel uses its current instance palette
artwork RGB (not a hash-level sampled palette), multiplied by the retained
intensity. Legacy `emission_rgba` remains explicitly colored. A mixed layer uses
RGBA plus `emission_color_mask` (64 0/1 values following RGBA): 1 selects explicit
RGB, 0 selects artwork. Intensity and RGBA are mutually exclusive. Frame v38 stores
the mask after the metadata table; old captures default to all-explicit.
Native new intensity layers default to artwork; RGB/Both painting sets overrides
only on touched pixels. Import Artwork clears touched overrides; intensity-only
edits preserve them. Copy/animation and layer shifts/flips retain the mask.
Runtime sources, NPC/debug previews and offscreen room lights resolve current
palette colors; offscreen CGRAM is emitter input, not height-solver identity.
The explicit migration script `remaster/tools/ALttP/migrate_artwork_emission.py` backs up
the active profile before replacing RGBA with intensity-only arrays and verifies
all unrelated TOML values and every intensity are unchanged. Historical backups
are not migrated. See `remaster/tests/artwork_emission_test.cpp` for palette/override/
profile/capture compatibility checks. Interactive palette/painting review pending.

Profile v30 adds optional `sprite_assembly = true` on `[[obstacle_groups]]`.
These dynamic OBJ footprints preserve repeated occurrences and flips, never
claim fixed background solver cells, and add one proven contact-floor base plus
member Z×8 to manually authored local heights. See
[`remaster/docs/geometry/sprite_obstacles.md`](../../remaster/docs/geometry/sprite_obstacles.md) for authoring,
support evidence, persistence and explicit unresolved cases. Legacy groups omit
the key and keep their existing background semantics.

Profile v29 adds sparse `[[context_bindings]]`: `area` (0..319 room,320 Light
World,321 Dark World), zero-based `background`, game-space 8px tile coordinates
`x`/`y`, expected `tile_hash`, and named `context`. Only identities with at least
two named contexts may have records. One context applies globally without location
records; unassigned multi-context occurrences keep default geometry. Hash checks
reject obsolete assignments after map edits. Rename updates bindings; removal
cleans bindings, including all records when fewer than two contexts remain.

Select Tile Types retains global geometry editing/preview. Select Tile Locations
highlights individual occurrences; Command-click multi-selects, and Assign Context
commits the previewed context to those locations. None+Assign clears bindings.
Cycling alone never assigns. In location mode it selects/highlights the visible
occurrences of the selected tile types using the newly cycled context; None selects
unassigned/default occurrences. Empty matches stay unhighlighted without falling
back to the entire tile type, and retain the type scope for further cycling.
Save merging treats each binding independently.

Frame v37 optionally appends CTL1 stable BG occurrence locations, including
zero/one-context identities so initial location selection works. Old captures
that pruned these records require recapture.
Verified ALttP supplies BG1/BG2 coordinates: unwrapped WRAM scroll/world identity
outdoors, room-local512px coordinates/room identity indoors. Dungeon transition
frames do not guess room membership; assign after the room settles. Inconsistent
ownership-derived locations are omitted. OAM, HUD/BG3, other games, and old captures
are unsupported for location assignment. Per-occurrence context height/normals
override local geometry without changing placement elevation or dungeon solving.
Lighting caches invalidate changed context samples. Location evidence does not
assign a context automatically or relax sparse profile binding rules.

Profile v28 adds sparse global `[[tile_contexts]]` records: `tile_hash`, `name`,
optional signed `height`/`height_sampling`, `normal_xyz`, and normal transform/
opposite-facing flags. Names are nonempty, at most128 UTF-8 bytes, without control
characters or leading/trailing spaces; `None` is reserved case-insensitively.
The identity/name pair is unique. The first context on a context-free tile copies
existing effective local height/normal layers and normal options without clearing
the default asset. Additional contexts start with independent missing layers;
there is no ongoing implicit inheritance. Ordinary
tiles serialize no context keys/records and have no per-tile/frame context fields.
The Pixel Inspector header is Context/name, Add Context, Remove Context, arrows.
Editing None creates the first named alternative. Saved window placement is
migrated to the new fixed content size so this header remains below the title bar.
The header edits names, adds/removes contexts and cycles through
default (`None`) plus alphabetical named alternatives. Rename/remove operates on
selected tile types; conflicts reject the whole rename. Copy Tile into a context
copies geometry and normal options only; material/emission/semantic layers remain
shared. Profile and asset-snapshot Undo preserve context data. Save merging treats
each identity/name record independently. Selection previews that named alternative
globally in editor frames; it is not a persistent runtime placement binding or an
automatic context classifier. Flip/facing overrides and animation propagation are
disabled while editing named contexts. Context-bearing profiles require the new
binary to load; legacy profiles need no migration until a context is saved.

Profile v27 adds signed int16 local heights, exactly 64 integers in
[-32768, 32767], including facing/flip overrides. Legacy profile schemas retain
0..255 height validation. Serialization automatically requires v27 for samples
outside the legacy range. Frame v35 stores height samples as signed little-endian
16-bit values; old captures retain unsigned-byte decoding. Physical units remain
`(placement base + local sample) / 255 * coordinate_scale`. See
`remaster/docs/authoring/signed_heights.md` for authoring controls and verification.

Profile v25 adds `geometry_by_flip` and
`flip_{normal,horz,vert,both}_{height,normal_xyz,height_sampling}`. Frame v33
appends a second designation/four geometry records after the legacy facing
records. Runtime and NPC debug resolve by actual instance H/V flags, not actor
direction. Explicit flip-set normal vectors are gameplay-space (no second H/V
reflection or yaw); missing layers fall back independently to ordinary asset
layers with their existing transform policy. Inspector previews and picking map
selected flip state to canonical array positions. Animation-wide edits skip
designated tiles. Legacy facing arrays remain independently preserved.

Profile v24 adds `geometry_by_facing` (default false) and optional
`facing_{north,south,east,west}_{height,normal_xyz,height_sampling}` asset keys.
Height arrays contain 64 bytes, normals 192; sampling nearest/linear requires a
height layer. Inactive overrides persist. Each missing override layer falls back
independently to the ordinary asset layer when rendering. Native inspector
authoring chooses Default or one facing explicitly; animation-wide geometry
operations skip designated tiles. Frame v32 stores designation/four layer records
and instance `geometryFacing` (0 unknown/default, 1 north, 2 south, 3 east, 4 west)
after normalYaw. Metadata extension follows v31's transform flag. NPC pose decoder
supplies explicit facing; live general NPC/weapon ownership annotation is not yet
implemented and uses default, never flip-bit inference.

Profile v23 adds optional `[[assets]].normal_ignore_tile_transform = true`.
Defaults false; suppresses H/V vector reflection and instance normal yaw for
authored normal arrays. Pixel lookup still follows the artwork's canonical flip
mapping. The Normals inspector exposes this as “Tile: Ignore flips/rotation for
normals”, with multi-edit and Undo. Option-only assets are valid. Frame v31
appends one strict boolean byte per metadata record after the doorframe payload;
older captures default false. NPC preview and runtime lighting-field cache use
the same transform policy; changing the flag invalidates cached surface normals.

Profile v22 adds global reusable `[[obstacle_groups]]` records with unique `name`
and nested `[[obstacle_groups.members]]`: required `tile_hash`, signed tile-unit
`x`, `y`, `z`, booleans `hflip`, `vflip`, `support_contact`. Identities may repeat
within and across groups; only complete placed footprints establish ownership.
Competing complete claims reject in full, without ordering/size precedence. At least one
explicit contact is required. Runtime matches complete footprints including
mirrors, establishes one independently evidenced floor base from all contacts,
and preserves authored local heights with only that floor base added. Members
without authored height data use a runtime-only displayed bottom0/top7 ramp
plus `z*8` and the shared floor base. Mixed groups use this rule per member;
generated arrays never modify profile assets. Incomplete/overlapping/
ambiguous footprints or disagreeing supports stay unresolved. Frame schema30 is
unchanged. Native Pixel Inspector Metadata mode authors one example globally;
Cmd-click each occurrence, Create Obstacle Group, then edit members in its
footprint preview and Save Profile. See `remaster/historic-investigations/dungeon_authored_obstacle_report.md`
for exact contact semantics, independent validation and current coverage gaps.

Profile v21 adds the `door` tile role and optional `doorframe_mask` on Door
assets only. The mask is a quoted string of exactly 16 lowercase hexadecimal
digits, interpreted as a uint64: bit `y*8+x` is the canonical top-left-origin
8x8 pixel (bit 0 top left). No array or numeric coercions are accepted. Absent
means un-authored/unknown; `"0000000000000000"` is an explicitly empty mask and
must survive saves. Non-door assets have no serialized mask payload. True
identifies frame pixels only; false does not infer floor, stairs, empty space,
or height. All authored heights/normals remain independent. Serialization
upgrades to v21 only for Door metadata (or a previously v21 profile). Existing
v1-v20 remain readable; older binaries cannot read v21.

Profile v20 adds full semantic annotations to `[[assets]]`:
`tile_semantics_authored = true`, `tile_semantic_normals` (direction strings),
`tile_semantic_corner` (inside/outside for corners),
`tile_semantic_context_dependent`, and `tile_semantic_note`.
Wall annotations require one facing; corners require two distinct cardinal
facings and a corner type. Other roles require no facings. Explicit unknown
annotations are valid and persist reset intent. Strings also support escaped
newline, carriage return, and tab. Native Metadata editing and protocol-v2 HTML
synchronization are described in the workbench note.

Profile v18 adds optional `[[assets]].tile_role`: `unknown`, `floor`, `wall`,
`wall_corner`, `obstacle`, `stair_top`, `stair_bottom`, `other`, or `particle`
(`door` additionally requires v21). Particle is an authored label only, with no
implicit lighting or geometry behavior; it appears in native Metadata and atlas
role pickers and uses a pale lavender Tile Types tint. Existing role IDs remain
unchanged and frame captures retain it. This is exact
authored semantic provenance for the Tile Types diagnostic, independent of
material groups and floor-height validity. Unspecified roles default to unknown.
The atlas compiler emits the field for complete, context-independent annotations
and replaces stale labels on recompilation. Profile serialization and native
metadata editing preserve it. Older schemas reject the field.

Profiles use the `.toml` extension, but v1 intentionally accepts only the
documented subset. Unknown sections, unknown keys, duplicate keys/names,
malformed values, unsupported hash versions, invalid references, and invalid
ranges are errors.

Example:

```toml
schema_version = 1

[game]
title = "The Legend of Zelda: A Link to the Past"
rom_sha256 = "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb"

[materials.dungeon_floor]
surface_class = "floor"
diffuse_reflectance = [0.72, 0.68, 0.61]
roughness = 0.82
metalness = 0.0
specular_level = 0.25
z_min = 0.0
z_max = 0.0
receives_gi = true
casts_shadow = false

[materials.wet_floor]
surface_class = "floor"
roughness = 0.45

[asset_groups.animated_floor]
tile_hashes = ["v1:4bpp:0123456789abcdef", "v1:4bpp:1111111111111111"]
material = "dungeon_floor"

[[rules]]
asset_group = "animated_floor"

[[rules]]
asset_group = "animated_floor"
source = "background"
source_index = 1
palette = 5
material = "wet_floor"
```

Supported material keys:

- `surface_class`: `unclassified`, `floor`, `wall_face`, `wall_top`,
  `character`, `prop`, `effect`, or `user_interface`.
- `roughness`, `metalness`, and `specular_level`: finite values in `[0, 1]`.
- `diffuse_reflectance`: optional linear RGB array with three finite components
  in `[0, 1]`; requires schema v11.
- `z_min` and `z_max`, with `z_min <= z_max`.
- `receives_gi` and `casts_shadow` booleans.

`[lighting_space].reflectance_boost` is a scene-wide float in `[0, 8]` and
requires schema v12. It defaults to `0` for older profiles. Scene Controls can
edit and save it. The renderer starts with each pixel's painted linear RGB
reflectance, or the material's explicit `diffuse_reflectance` where present.
It computes luminance `Y = 0.2126 R + 0.7152 G + 0.0722 B`, then scales all
three channels by `1 + boost * (1 - clamp(Y, 0, 1))^2`. The common scale keeps
pixel hue and tile texture while lifting darker surfaces more. Scaling stops
when the largest reflected RGB channel reaches `0.95`; black remains black.
The boost affects reflected light only, leaving the visible original artwork
and emissive pixels unchanged. This is an artistic compensation for baked-dark
art, not a claim that painted colors are measured material reflectance.

Asset groups require a nonempty `tile_hashes` string array. A tile hash may
belong to only one group. A group may provide a default `material` inherited by
rules that select the group.

Each rule requires exactly one of `tile_hash` or `asset_group`, and must resolve
to a material either directly or through its group. Optional match predicates
are:

- `source`: `background`, `object`, or `backdrop`.
- `source_index`: BG index or OAM index; requires `source`. BG indices are 0-3
  and backdrop index is 0.
- `palette`: 0-7.

Names may contain ASCII letters, digits, underscores, and hyphens. Strings
support only escaped quotes and escaped backslashes. Tile IDs must use the
existing lowercase `v1:<depth>bpp:<16 hex digits>` format.

## Rule Resolution

Identity matching is always required and contributes one specificity point.
Each specified contextual predicate contributes another point. The matching
rule with the highest specificity wins.

File order is not a tie-breaker. Multiple matching rules with the same highest
specificity produce `Ambiguous`, even if they currently name the same material.
This prevents accidental behavior changes when a profile is reordered or a
material definition later changes.

## Runtime Loading

With a ROM running, select **View > Load Remaster Profile...** and choose a
`.toml` file. The loader:

1. Parses and fully validates the candidate profile.
2. Compares `game.rom_sha256` with `Memory.ROMSHA256`.
3. Displays all parse diagnostics if loading fails.
4. Activates a valid profile at the next frame boundary.

Start the matching game before loading a profile. If no game is open, the
current loader may say "Profile ROM SHA-256 does not match the running game"
because it compares against `Memory.ROMSHA256` without an active ROM. This was observed with
the ALTTP profile; opening the game first resolved it. A real mismatch after
the game is running means the loaded ROM differs from `game.rom_sha256`.

Loading another ROM clears the active profile before attempting the ROM load,
so semantics cannot leak across games. Loading a profile does not alter stock
rendering.

Large profiles are parsed once on load. The canonical saved snapshot skips a
second validation parse because the loaded profile has already passed the
parser. Save still validates. Live and captured frames carry metadata only for
tiles found in that frame, and Scene Controls update scalar settings without
serializing or copying the complete asset atlas. The on-disk profile grammar
and existing authored asset records are unchanged.

## Inventory Diagnostics

After loading a profile, capture the next tile inventory with
`Command-Shift-I`. The root `profile_loaded` field distinguishes an evaluated
profile from a capture made without one.

Each asset contains:

- `profile_matches`: Material/group outcomes and observation counts. Multiple
  outcomes are valid when one content hash is used under different contexts.
- `profile_unmatched_observations`: Observations for which no rule matched.
- `profile_ambiguous_observations`: Observations with tied highest-specificity
  rules.
- `profile_conflicting_rule_lines`: Sorted source lines involved in runtime
  ambiguity.
- `contexts`: Every distinct source, source index, tile number, palette, and
  VRAM-address context observed for the hash.
- `visible_pixels` and `visible_bounds`: Final main-screen winning pixels and
  their inclusive screen-space extent.
- `visible_cells`: Final winning-pixel coverage aggregated into 8x8 screen
  cells for visual profile authoring.

Matching runs only during requested inventory captures. Normal emulation does
not hash or profile-match tile visits. Inventory files are written to a
temporary sibling and atomically renamed so external readers never observe a
partially written JSON document.

## Authored ALTTP Room

`alttp-profile.toml` now contains eight semantic groups for the
selected dungeon capture:

- The repeated dungeon floor/background fill.
- Wall faces and wall tops.
- Gold doors.
- Coarse Link sprite pieces.
- An animated torch base and blue flame.
- BG2 HUD artwork excluded as user interface.

The authored profile uses schema v11 but currently omits explicit diffuse
reflectance. A live room review found that the provisional single RGB values
for floor, wall faces, wall tops, gold doors, and torch bases washed out the
original per-pixel color in bounced light. Those values were removed, so the
renderer again derives albedo from each painted pixel. The user confirmed that
the colors returned to normal after reloading the profile. Future authored
reflectance needs per-pixel color preservation or a visually reviewed material
model before it is enabled for this profile.

The corrected runtime capture matched 66 of 94 visible hashes across all eight
groups, with zero ambiguous observations and zero hash collisions. The floor
hash matched 354 observations and 19,141 final visible pixels; 25 independent
BG2 HUD hashes matched the HUD group.

The same freeze was then reloaded and captured from a live frame. All eight
groups resolved again with zero ambiguity and zero collisions: 66 of 95 hashes
matched, the floor matched 339 observations, and all 25 HUD hashes remained
independently classified. A final capture after camera movement also retained
all eight groups with zero ambiguity and zero collisions. That frame matched 55
of 95 hashes; the floor matched 448 observations, all 25 HUD hashes remained
classified, and both authored gold-door frames were visible. Differences in
asset and observation counts are expected consequences of scrolling, clipping,
and animation rather than changes in profile resolution.

BG1 dungeon art continues behind the HUD. Transparent pixels in the BG2 HUD
correctly expose that world layer, so the dotted BG1 tile appearing both above
and below the room boundary is not a UI/world semantic collision. The BG2 HUD
art remains classified as user interface and the BG1 tile as dungeon floor.
The remaining unmatched hashes are other BG1 room-detail art, not evidence of a
shared HUD asset.

## Validation

Portable validation passes under the app's C++14 standard with warnings as
errors:

```sh
c++ -std=c++14 -Wall -Wextra -Werror -pedantic \
  remaster/tests/remaster_test.cpp -o /tmp/snes9x-remaster-test && \
  /tmp/snes9x-remaster-test
```

Coverage includes valid parsing, material defaults, optional diffuse-reflectance
round trips and validation, animated groups, inherited materials, contextual
specificity, three-way ambiguity, malformed profiles, strict strings, invalid
source context, frame-boundary profile activation, and aggregated inventory
outcomes. The portable test also loads the repository's schema-v11 ALTTP profile.
Separate legacy cases verify that profiles without explicit reflectance remain
compatible.

The macOS arm64 Debug app builds successfully. Existing deployment-target,
deprecated API, and unrelated upstream warnings remain.

Phase 2 is complete: decoded tile identities are inspectable, unknown assets
remain visible in inventory diagnostics, ambiguous rules are diagnosed, and
the authored scene resolves consistently after save-state reload and camera
movement.

## Next Work

Profile schema v2 supports canonical per-tile `[[assets]]` metadata with
64-entry material-selector, byte-valued occlusion, and byte-valued height
layers. Height assets select `nearest` or `linear` runtime reconstruction without
changing the authored samples. Schema v1 remains loadable. Deterministic profile
serialization validates its output through the runtime parser before atomically
replacing the loaded TOML file. New frame captures retain this metadata for
offline inspection and editing.

Absent occlusion metadata means full coverage (255) for every tile pixel. The
editor starts new occlusion overrides from that default and resetting the layer
restores it. Profile and frame serialization omit all-255 occlusion arrays;
profile serialization also omits an asset table containing only default
occlusion. Explicit lower values, including all-zero layers, are preserved.
Coverage still requires known effective height to block visibility.

Profile schema v3 adds `emission_rgba`, exactly 256 row-major bytes for the 64
canonical tile pixels. RGB is the authored sRGB emission color and A is a linear
intensity byte: 0 disables emission, 25 is the standard 1x level, and 255 is
10.2x. Emission remains independent from material and occlusion.

Profile schema v19 adds optional per-asset `emission_omnidirectional = true`.
It removes the direct source-facing cosine independently of the shading normal
and emission depth. Older profiles default false (directional at depth zero).
The Emission inspector checkbox supports multi-edit, undo, save, copy/reset,
and animation metadata application. Frame v27 retains the boolean, with strict
0/1 validation and directional defaults for older captures. Positive emission
depth remains omnidirectional as before; later reflected bounces remain diffuse.

Renderer calibration now maps that 1x level to 100 linear radiance units, not
display-white radiance 1. This is an intentional renderer-wide brightness change
for existing profiles/captures, not a schema change or extra gain per bounce.
The calibration is applied once to the emission seed (including self-emission).
For scale: an unoccluded white 32-pixel emitter 32 pixels horizontally from a
floor 16 units below gives roughly 0.286 times the floor's original linear RGB
at intensity 25 with Lambertian reflection. At 200 it gives eight times that.
Actual color, facing, area, distance, roughness, and visibility still matter.
Profiles without explicit diffuse reflectance retain this historical behavior;
schema v11 materials can now override it with authored linear RGB reflectance.

Profile schema v4 adds `[lighting_space].coordinate_scale`. Normalized height
bytes map to source-pixel-equivalent third-coordinate units as
`height / 255 * coordinate_scale`. Scale 255 makes one height byte equal one
source pixel; scale 8 compresses a 32-byte difference to about one pixel. Missing
receiver and emitter height is always zero. Frame schema v7 captures this scale,
while v1-v6 frames retain the default scale of 16 when decoded.

Profile schema v5 adds per-pixel `normal_xyz`, exactly 192 row-major bytes: XYZ
for each of the 64 canonical tile pixels. Each component decodes as
`byte / 127.5 - 1`; rendering normalizes the resulting vector. Canonical +X is
screen-right, +Y is screen-down, and +Z points toward the viewer. Frame schema
v8 captures normals and tile-instance flip flags; horizontal and vertical flips
negate X and Y respectively. When no authored normal layer exists, rendering
continues to derive provisional normals from height.
Schema v5-v7 captures already contain canonical tile-pixel coordinates but not
the instance flip flags. The decoder infers H/V orientation for visible legacy
instances from the direction those coordinates advance across screen pixels, so
normal lighting and the Normals debug view can still display instance-space
directions. A heavily clipped instance without two visible comparable pixels on
an axis cannot provide evidence for that axis and remains unflipped.

Profile schema v6 adds the per-asset boolean
`direct_lighting_opposite_facing`. When enabled, direct lighting evaluates both
the authored normal and `(-X, -Y, Z)`, using the stronger positive response for
each light. This supports unchanged tile artwork reused on opposing wall faces
without turning its viewer-facing tilt away from the camera. The option does not
change occlusion or indirect source and receiver cosine terms.
The Normals debug view displays the primary instance-transformed normal only; it
does not choose a color for the alternate `(-X, -Y, Z)` direct-light candidate,
because that candidate is selected independently for each light direction.
The mandatory first collision evaluates this option on the receiver, taking the
maximum complete cosine-times-Oren-Nayar response, not the sum. Source emission
remains one-sided; subsequent indirect collisions ignore this direct-only option.

Profile schema v7 introduced `[lighting_space].indirect_roughness`. The control
is now the profile-wide diffuse surface roughness used by an Oren-Nayar BRDF:
`0` is Lambertian and `1` is maximally rough. It applies to every represented
surface-scattering event. It does not alter self-emission. Frame schema v11
captures the value; older captures default to `1`.

Profile schema v9 adds `[lighting_space].camera_direction`, exactly three finite
numbers forming a nonzero vector. It is the camera's forward direction in the
same coordinate system as surface normals and defaults to `[0, 0, -1]`. The
renderer normalizes it and uses its opposite as the surface-to-camera direction.
Scene Controls edits X/Y/Z as one undoable value and publishes changes to live
frames at a frame boundary. Frame schema v14 captures the vector; v1-v13 captures
retain the default.

Profile schema v8 adds three provisional profile-wide scene controls. These are
expected to move to per-room data once rooms have explicit identities:

- `original_scene_contribution` is finite in `[0, 1]` and defaults to `0.65`.
  It multiplies the original artwork's linear RGB contribution in the final
  composite; it does not alter albedo, emitted radiance, direct light, or bounce
  seeds.
- `samples_per_frame` is an integer in `[1, 128]` and defaults to `1`.
  In the sampled indirect renderer it means connections per receiver per bounce.
  Values above 16 are available for visual and performance experiments and can
  be substantially more expensive; they are not the real-time target.
- `sample_accumulation` is a boolean and defaults to `true`.

Frame schema v12 captures all three values. Earlier profiles and captures use
the defaults above.

`[lighting_space].indirect_bounces` is a profile-wide integer in `[0, 16]`.
The renderer always performs one emissive-surface-to-receiver collision and
classifies that field as Direct. The configured value controls additional
collisions classified as Indirect; zero disables indirect transport without
disabling direct illumination. Direct enumerates all visible non-UI emissive pixels
from a CPU-built index buffer, with unit represented pixel area and no distance
cutoff. It is computed once per frame and reused across indirect realizations.
Additional collisions perform screen-space surface exchange using 16 angular
sectors, three lanes, and four-pixel radial cells out to the frame bounds, with
no fixed distance or energy cutoff. Each receiver's farthest frame corner bounds
the radial loop, including jitter margin; out-of-frame samples contribute zero.
Each connection has its own height-aware visibility test: a blocked lower
endpoint does not terminate the search for a farther, higher visible endpoint.
Samples originate at the receiver pixel center, not its corner,
to avoid asymmetric rounding of opposite directions. Transfer uses strict source and receiver cosine terms, represented
sample area, inverse-square distance, and a total form-factor cap below one.
Blocked or out-of-bounds directions contribute zero and are never renormalized
into a fog-like average. Transport begins from per-pixel emissive radiance. Each
pass propagates only the preceding collision. Direct is preserved separately;
only later collisions enter indirect accumulation. Direct and indirect visibility share a pixel-grid segment traversal,
including blockers between radiance samples and fractional occlusion coverage.
Authored height allows elevated surfaces to become visible beyond lower blockers. Missing-height pixels do not
occlude, even when they have authored occlusion coverage. Per-pixel material resolution honors
`receives_gi`, and user-interface materials bypass world lighting. Frame schema
v9 captures the selected count. Frame schema v10 captures the per-asset
opposite-facing direct-light option; older captures default it to disabled.

Visible emission is no longer collapsed into provisional point lights. Each
visible emissive pixel remains a surface-radiance seed with its own position,
normal, color, and intensity, avoiding the former duplicate point-light plus
surface-emission contribution. Visibility marches complete connections between
represented surface samples, compares interpolated ray height with authored
blocker height, and treats occlusion coverage as transmittance. Missing-height
pixels do not block visibility. Lighting and composition operate in approximate
linear color. Reflection uses schema-v11 `diffuse_reflectance` directly when
authored. Otherwise it treats original artwork as compatibility RGB material
albedo: `0.9 * pow(paintedRGB, 2.2)` for normalized source colors. Each bounce
multiplies incoming linear RGB radiance by the receiving surface's albedo exactly once.
Already-reflected source radiance is neither gamma-decoded nor multiplied by its
source material again. This supports color bleeding and channel-selective
absorption. Compatibility black absorbs all channels and compatibility white
reflectance remains 0.9. Authored `[0, 0, 0]` is preserved as absorbing rather
than interpreted as absence. Frame schema v16 stores both the three float
components and an authored-presence flag; captures through v15 decode with
reflectance absent and use the artwork compatibility path.
Visibility debug uses diagnostic stage 4 of the mandatory emitter collision,
then presents its result in cyan through the composite pass. It measures maximum
transmittance to visible emissive pixels independently of normals, roughness,
albedo, or receiver `receives_gi`; UI pixels still bypass the diagnostic. It uses
the full emitter list and transport visibility traversal, so black means all
represented connections are blocked or no other visible emitter exists. The
old sparse stencil and roughly 64-pixel cutoff no longer apply to this view. No
indirect collisions run in this view, and diagnostic values never seed physical
transport. The former seed-pass Visibility output was constant black after point
light removal; yellow rectangles on that output were selection overlays, not
visibility. Tests cover emission-seed-to-visibility-to-presentation, partial and
full blockers, low and missing-height blockers, and facing-independent visibility
in float/half radiance. Added tests cover a one-pixel emitter 100 pixels away,
unit-area analytic attenuation, blockers beyond 64 pixels, jitter-independent
Direct, tiny emitters between old stencil cells, and a higher +Z receiver that
has clear visibility but rejects Direct until lowered below its emitter
(231 total Metal checks passing, including indirect transfer at 122 pixels,
far full/fractional/low blockers, and higher radiance beyond a blocked lower
connection). Full emitter enumeration costs receivers times
emitters plus segment traversal; live frame-time impact is not yet measured.
The former byte-luminance indirect workaround is removed. Dark artwork now
absorbs more than that workaround allowed; this is expected under the chosen
artwork-as-material-color model, not repeated gamma decoding of light.

Emission RGB is decoded with the same approximate transfer function before
per-pixel intensity weighting; alpha/intensity stays linear. Self-emission is
independent of surface albedo.

The Oren-Nayar outgoing hemisphere test now accepts the finite grazing limit
(`N dot V == 0`) while still rejecting negative values. This fixes exactly
edge-on Lambertian walls incorrectly returning zero. Camera-dependent RGB
feedback remains a directionless transport approximation, not a complete rough
surface transport solution.

## Session Debug Light

Occlusion now uses finite pixel voxels rather than downward-solid height columns.
Each known-height pixel occupies its XY cell and physical Z center ±0.5 source
pixel units, independent of height scale. Direct, disk, diagnostic, and indirect
visibility intersect the segment with this finite volume; rays below raised
opaque rails remain clear. The block accelerator stores bottom/top envelopes
in RG32Float. See [Pixel-Voxel Occlusion](../../remaster/docs/lighting/lighting.md) for the geometry
contract and the future volumetric-light-shaft idea. The portable reference passes
36 checks; the Metal harness passes 823 checks, including 448 acceleration parity
comparisons. The arm64 Debug app builds successfully. These checks establish
renderer behavior, not complete-room height approval or interactive appearance.

With remaster lighting active, right-click in the scene toggles a session-only
spherical area emitter at that location and opens its settings panel. Right-drag
(three view-point threshold) moves it without changing its enabled state, even
on release. Emulated mouse/light-gun input takes priority. The panel edits enabled,
radius and height (0-4096 source-pixel units), float intensity (0-10000, same
calibration as authored emission), and sRGB color. Closing keeps the light;
ROM/replay replacement resets it. Neither profiles nor SNES state are modified.

The sphere emits in all directions. Radius is physical XYZ extent, not influence
range; height is the center, and zero radius/intensity emits nothing. Its analytic
geometry is independent from scene height layers and may extend off-screen.
Visibility traverses represented blockers but cannot infer off-screen occlusion.
Deterministic solid-angle quadrature (128 samples) intersects the sphere for XYZ
light endpoints, including different heights. Inside receivers see a two-sided
enclosing emissive boundary with the existing stability cap. It shares Direct's
receiver facing, roughness, albedo, and visibility. Only Direct injects its energy;
reflected Direct seeds the existing indirect chain. A separate visible sphere
glow uses its camera-facing curved surface in Composite/Emission and is hidden
by higher geometry and UI; it never enters scene albedo. Contribution views
exclude that glow. Cmd–right-drag adjusts center height instead of XY: up raises,
down lowers, at source-pixel scale, clamped to 0–4096 with immediate panel updates.
The Metal harness now passes 881 checks (456 accelerator comparisons); see
`remaster/docs/lighting/lighting.md` for the connected triangle visibility implementation.
Floor/WallFace/ordinary WallTop surfaces connect across tile seams, with inside/
outside corners following their composed height ramps and authored shading
normals retained independently. OAM slots are isolated object domains; complete
logical multi-slot actors are not identified by the packet. Finite triangle shells
retain rails, gaps, and pixel silhouettes. Mesh construction passes 13 checks.
The earlier sphere tests include upward/sideways
emission, upper-extent illumination, analytic sphere irradiance, interior and
surface limits, front-surface glow, and voxel visibility parity. Continuous opaque
floor and authored-emitter-sheet fixtures verify that shallow rays escape their
own geometry. Surface visibility endpoints use outward voxel faces, leaving
shading centers and analytic sphere endpoints intact; center-based rays caused
the square floor footprint and missing torch illumination. A GPU probe of the
saved 256×224/scale-200 room capture restores clear light rays on 14,363 of 15,043
opaque height-zero floor pixels (previously 886), with raised blockers retained.

Live state is mutex-published. Replay updates redraw immediately; paused-live
updates request producer-thread presentation of the existing completed packet
without advancing emulation. Transition clearing drains any in-flight paused
preview before replay/disable/reset presentation. GUI gesture and performance
validation remain manual. Metal harness: 286/286 checks, including disk area,
intensity/color, large-radius analytic reference, blockers, height-50 rejection,
UI/GI participation, zero radius, presentation separation, and secondary bounce.
Portable tests and arm64 Debug build pass; existing warnings remain.

The receiver weight cap of 0.95 and maximum albedo of 0.9 bound each next-bounce
channel peak to 0.855 times the preceding field's peak. This is a stability bound,
not proof of global power conservation: projected sample areas, missing geometry,
and the asymmetric sampling stencil remain approximations.

The current position field remains screen X/Y plus authored Z rather than a
full room-space reconstruction. Visible pixels act as surfels; hidden and
offscreen geometry is unavailable. Sparse indirect radiance sampling can miss a
small emitter, and projected pixel area is only an approximation for steep wall
faces. Coplanar front-facing surfaces exchange no diffuse light; increasing bounce
count does not reconstruct missing room geometry. These limitations need an explicit
room projection and blocker intervals before adding more transport complexity.

Replay opening now applies compatible loaded profile metadata before presentation,
including bounce count (pre-v9 captures default to zero). Surface debug colors and
selection highlights no longer enter lighting albedo. Surface diagnostics bypass
GI. Selection uses a separate final compute pass after lighting, so the yellow
tint remains visible in GI views without becoming reflected or bounced energy.

The local v7 capture lacks explicit instance flip flags; legacy inference above
supplies them where visible tile coordinates provide enough evidence. At the
September 2026 lighting diagnosis, the edited ALTTP profile uses scale 8 and
height bytes 0-50. The speckled +Z surface is fully opaque at byte 50, while the
two emissive assets emit at bytes 32-36 and 29-31. It therefore sits above those
emitters in the current viewer-facing Z coordinate and cannot receive their
light on its +Z face. Increasing scale changes grazing angles but never reverses
this ordering. Other floor regions need their own height comparison.

Author clarification: the height-50 tiles described above are intentional
out-of-bounds geometry, NOT the playable floor. The playable floor should be at
height zero. The material name `dungeon_floor` is not sufficient to distinguish
these regions. Height-50 rejection is expected and does not diagnose the reported
darkness on the playable floor; do not lower those tiles or cite them as its cause.

A follow-up diagnosis of the local schema-v13 capture with the current scale-64
profile found that moving Direct into the collision kernel had dropped the
opposite-facing receiver option. Restoring it rescues wall/door connections, not
the classified floor: all 24,885 dungeon-floor pixels remain at height byte 50,
above the 384 visible emitter pixels at bytes 29-36. The saved capture/profile
use emission intensity 7, not the user's runtime 200, so this is not an exact
screenshot reproduction. Do not change authored geometry or add ambient as a
substitute for correcting facing. Metal coverage now includes actual emission
seed readback feeding direct collisions, opposite-facing on/off and indirect
isolation, intensity 10-to-200 linearity, and composite field separation with
zero/one additional bounce in float/half radiance (171 checks passing).

Generated lights retain their authored emission-weighted height, with only a
byte-one minimum. Coverage does not disable a surface's own light reception.
Coplanar +Z surfaces cannot exchange diffuse light, and a highest +Z surface
cannot receive bounce from lower surfaces. Opposite-facing direct support does
not make the indirect geometry two-sided. More bounces cannot create a missing
transport path; successive orders also lose energy to albedo, visibility, and
unrepresented geometry. Do not add ambient to the transport seed, repeatedly
inject direct light, or remove cosine rejection to disguise these limitations.

`macosx/remaster-lighting-test.mm` compiles the actual shaders at runtime and checks
direct/indirect visibility, fractional coverage, coplanar rejection, material
participation, mirrored diagonal sampling, and analytic +/-Z Lambertian responses
at scales 8 and 255. A real 16-pass chain feeds each outgoing field into the next
pass, checks second-order reach, accumulation, energy decay, and black-surface
absorption. The chain also runs with production RGBA16Float radiance textures and
requires the 16-bounce accumulation to exceed the first bounce monotonically.
These synthetic tests do not prove the authored room's appearance. Its header
documents the standalone compile command.

Set `S9X_REMASTER_GI_METRICS=1` in the app environment to read back the exact
production radiance textures after a replay draw. The log reports actual Direct (not the emission seed),
each outgoing bounce, and each accumulated field with linear RGB sums, peaks,
nonzero-pixel counts, significant-pixel bounds (threshold `1/4096`), and
accumulated-energy deltas. It also reports the active bounce count and roughness,
then every generated light's position, linear color, intensity, and radius. This
distinguishes missing light seeds from transport loss before changing authored
geometry or sampling. Diagnostics use shared RGBA16Float textures and
snapshot every ping-pong output before reuse, so enable them only while measuring
a retained capture. Compare bounce counts with the Original surface view and
lighting enabled; other surface diagnostics may bypass the final GI composite.
The lighting-view cycle includes separate direct, indirect, and direct + indirect
contribution views. All three use the same 4x diagnostic exposure; the combined
view excludes the painted ambient term so transport can be inspected directly.
For bounce one, the log also reruns transport into diagnostic scratch fields:
`distance` includes represented sample area and distance attenuation but no
normal response, `cosine` adds source and receiver normal response, and `visible`
adds occlusion but precedes receiver albedo. Comparing those fields with `bounce
1` helps separate orientation, visibility, and material absorption without
changing normal transport. The `visible` stage also includes the transport cap,
so its difference from `cosine` is not exclusively occlusion. A normalized narrow
lobe can exceed the distance-only response; stage values need not decrease when
roughness is below one.

Historically, the authored-room budget before the provisional reflectance split retained about
1.3% from distance-only exchange through source/receiver cosines, 95% through
visibility, and only 2.4% through receiver albedo. That established visibility
was not the collapse and motivated a temporary byte-luminance workaround. The
current RGB model intentionally supersedes that workaround: decoding the artwork
at each surface is not decoding transported radiance twice. Normal rejection
remains a geometric constraint rather than a gain control.

The Metal shader harness currently passes 129 tests. Roughness coverage checks
that narrowing redirects angled transport while retaining normal-aligned energy,
and that smooth second-order chained transport remains present. These tests use
the production shaders but synthetic geometry; they do not establish that an
authored room contains a represented path between two surfaces.
RGB tests cover direct/indirect albedo agreement, channel rejection, unclamped
linear HDR transport, independent self-emission, and two-bounce products of
different material colors in both float and production half-float radiance fields.
The portable test passes, including per-pixel linear emission-light summation.

Indirect sampling now jitters each angular sector and radial step with a hashed
per-pixel, per-bounce, per-sample seed when `samples_per_frame` exceeds one. Each
sample runs a complete independent bounce chain. With accumulation enabled, an
incremental mean combines those final indirect estimates during the current
render command only; the mean resets before the next emulated or replay render.
Bounce orders remain summed inside each chain and accumulated light is never fed
back as a later bounce. With accumulation disabled, one jittered realization is
rendered (or the deterministic baseline when sample count is one).

This remains stratified jitter over represented sample cells, not a path tracer.
The first camera-facing collision uses incoming and outgoing directions in the
rough diffuse BRDF, but later radiance fields still collapse direction to RGB.
They therefore cannot evaluate a directionally exact BRDF at every path vertex.
It retains each cell's represented area weight and does not recover hidden or
offscreen geometry. A true path-traced material system still requires rays that
discover intersections while retaining direction and throughput. Temporal history and
its scene-change invalidation are deliberately not implemented because this
control's accumulation lifetime is one rendered frame.

1. Extend the Phase 3 packet with logical sprite instances and any additional
   unsupported-path or color-composition metadata needed by authoring.
2. Continue the Phase 4 workbench with structured geometry and light fields,
   drag painting, and reconstructed height-surface previews.
3. Interactively validate ROM mismatch alerts and ROM-switch clearing as
   additional integration coverage.
4. Add profile hot reload as part of the workbench's live validation loop.
5. Add lights and auxiliary texture references when required by later renderer
   work.
