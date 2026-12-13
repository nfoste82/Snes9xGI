# Working Efficiently with Snes9x

This is a practical guide for future coding agents working on this macOS
Snes9x remaster fork. Prefer the commands and paths here over rediscovering the
same setup. Update this document when a command, path, or architectural fact is
proved wrong or a more reliable workflow is found.

## Session Startup

1. Read `AIDocs/00-index.md`, then only the documents relevant to the task.
2. Run `git status --short --ignored` and `git log --oneline -5`.
3. Treat `AIDocs/` and root `AGENTS.md` as intentionally local-only. They are
   excluded by `.git/info/exclude`, not by a tracked `.gitignore`.
4. Do not clean, reset, or revert unrelated changes. The worktree may be shared.
5. Establish whether the task affects portable core code, the macOS frontend,
   or both; use the narrowest useful verification first.

The remaster fork started from upstream commit
`cf2b0e5d1759a0dd143949db238e377d146b83ff`. Phase 1 is commit `ef946fd7` and
Phase 2 is commit `ae059546` in this branch's current history.

## Repository Map

- `gfx.cpp`, `gfx.h`: PPU frame orchestration, BG/OBJ setup, screen composition,
  and remaster frame lifecycle integration.
- `tile.cpp`: Tile conversion and cache metadata.
- `tileimpl.h`, `tileimpl-n1x1.cpp`: Hot tile rasterization paths. Pixel-owner
  metadata must follow the same stock depth-test decision as color writes.
- `remaster/runtime/remaster.h`: Platform-neutral remaster state and helpers. It is
  currently header-based and used by both core integration and tests.
- `remaster/runtime/profile.h`: Strict semantic profile parser and deterministic rule
  matcher. Read `AIDocs/core/05-semantic-profiles.md` before changing its format.
- `remaster/runtime/types.h`: Small remaster enums shared without pulling runtime state
  into the profile parser.
- `remaster/tests/`: Standalone regressions, capture probes, corpus audits, and
  test-only helpers; these are not app build inputs.
- `remaster/tools/`: Test/benchmark runners and utilities; game-specific authoring
  and evidence tools are in `remaster/tools/ALttP/`.
- `remaster/profiles/ALttP/alttp-profile.toml`: Canonical authored ALTTP profile.
  Preserve local edits; generated proposals belong in separate review outputs.
- `remaster/README.md`: Current layout. The former root `tools/` and `Profiles/`
  directories no longer exist; do not recreate them or add compatibility copies.
- `macosx/Snes9x/AppDelegate.m`: View menu items, keyboard shortcuts, and menu
  validation.
- `macosx/mac-os.h`, `macosx/mac-os.mm`: macOS-to-core command bridges and
  application-support paths.
- `macosx/mac-render.mm`: Metal presentation boundary and debug visualization.
- `macosx/shaders.metal`: Metal presentation shaders.
- `macosx/snes9x.xcodeproj`: Shared `snes9x` scheme used for the macOS build.

The core must remain independent of Metal. Stock software rendering is
authoritative; remaster metadata observes its decisions and Metal consumes the
result at the presentation boundary.

## Fast Verification

Run the curated gate from the repository root (including when compiling tests
whose fixtures use repository-relative paths):

```sh
python3 remaster/tools/run_remaster_tests.py --suite quick
python3 remaster/tools/run_remaster_tests.py --suite full
# Add --metal for production GPU shader checks.
python3 -B -m unittest discover -s remaster/tools -p 'test_*.py'
```

The monolithic `remaster/tests/remaster_test.cpp` is a legacy opt-in, not the
default smoke gate: its manufactured historical-frame fixture has a known
serialization failure. See `remaster/tools/remaster-tests.md` for limitations
and `--legacy-smoke`. Its fixed tile-hash vector remains a compatibility
boundary; do not update it casually when refactoring.

Before considering a change complete, also run:

```sh
git diff --check
```

Use `git diff --stat`, `git diff -- <paths>`, and `git status --short` to keep
the review focused. Local AI documentation will not appear in ordinary status
output because it is ignored; use `git status --short --ignored` when checking
its exclusion deliberately.

## macOS Build

Owner policy: **build Release only by default**. Build Debug only if the user
requests it or a specific bug requires Debug instrumentation/debugging behavior;
record the reason. Do not routinely build both configurations or run the same
validation against both. A required app build means Release unless one of these
exceptions applies, even if an older runbook or handoff specifies Debug. This
policy concerns app configurations, not targeted standalone sanitizer or
small-stack tests that genuinely exercise distinct behavior.

The proven command-line build is:

```sh
xcodebuild -project macosx/snes9x.xcodeproj \
  -scheme snes9x \
  -configuration Release \
  -destination "platform=macOS,arch=arm64" \
  CODE_SIGNING_ALLOWED=NO build
```

Important details:

- Run it from the repository root.
- Use the lowercase shared scheme name `snes9x`.
- Keep `CODE_SIGNING_ALLOWED=NO`; local validation does not need signing.
- Products go to the project-root `build/debug/Snes9x.app` and
  `build/release/Snes9x.app`, configured by project-level
  `CONFIGURATION_BUILD_DIR` for Debug and Release. Both product directories are
  explicitly gitignored. Intermediate files remain in Xcode DerivedData.
- The target declares macOS 10.12 while modern Xcode recommends a newer target.
  Deployment-target and deprecated-API warnings are known upstream noise unless
  a change introduces a new warning or turns one into an error.
- A successful incremental build is the normal full verification. Do not clean
  the active build's DerivedData between incremental builds; it wastes time and
  can hide incremental-build issues. This does not permit retaining superseded
  test-build intermediates; see the lifecycle policy below.
- In a restricted workspace, use `-derivedDataPath /tmp/<task-specific-name>`
  so Xcode can write its products. This host's Metal launcher may report a
  missing Metal Toolchain inside the filesystem sandbox, even though a mounted
  Metal Toolchain exists. A full arm64 Debug build succeeded with host access
  on September 24, 2026, including `shaders.metal`. The Metal test passed
  751/751 checks with GPU access. Inside the sandbox, direct Metal compilation
  worked by calling the mounted toolchain's `metal` binary with
  `-fmodules-cache-path=/tmp/<task-specific-name>`; its default cache path under
  `~/.cache/clang` was not writable. Setting
  `EXCLUDED_SOURCE_FILE_NAMES=shaders.metal` only checks macOS source compilation
  and produces an app without the updated shader.
- The latest ignored room-inspection bundle is `build/Snes9x-RoomHeight-v10.app`.
  Quit an older running copy before opening it; rebuilding does not replace a
  running app's code.
- The opt-in geometry review build is `build/Snes9x-GeometryReview-v1.app`.
  Load `build/remaster-geometry/alttp-profile-wall-review.toml` in that build;
  its sibling `.geometry-review/` directory supplies room `0x055` and `0x061`
  BG2 placement maps during live play. These are review artifacts and do not
  alter the checked-in profile's tile metadata. The checked-in
  `alttp-profile.toml` lacks the candidate's stair height/normal arrays.
- A copied Xcode app can retain its old bundle-directory modification date even
  when the executable is new. Verify the copied binary against the Xcode build,
  ad hoc sign the copied bundle with `codesign --force --deep --sign -`, verify
  it with `codesign --verify --deep --strict`, and touch the outer `.app`
  directory so Finder shows the current build date.

To inspect settings without building:

```sh
xcodebuild -project macosx/snes9x.xcodeproj \
  -scheme snes9x \
  -configuration Release \
  -destination "platform=macOS,arch=arm64" \
  -showBuildSettings
```

The Xcode project has no dedicated remaster test target. Compile the portable
test directly, then use the full app build for integration coverage.

## Test-Build Lifecycle and Cleanup

Owner requirement (2026-11-04): **when moving on to a new test build, delete the
old test build once the replacement is successfully created and verified.**
Agents must perform this handoff cleanup, not leave it for the user. Historical
test builds have been accumulating more than 50 GB per day.

- Keep only the current useful test build for a given task/variant. Prefer
  reusing its build/output location instead of minting another versioned app,
  product directory or DerivedData tree for every iteration.
- At replacement handoff and task completion, remove the superseded `.app`,
  duplicate framework/metallib products, task-specific DerivedData, intermediate
  object/module caches, and disposable compiled probes. Inspect exact paths and
  ownership first; do not recursively remove an entire mixed-purpose experiment
  directory or broad `build/` tree.
- Never delete a running app, a build/source closure used by an active test or
  another session, or an artifact still needed for an active comparison. Once
  that use ends, perform the deferred cleanup promptly. Keep baseline/candidate
  pairs only while the comparison requires them, unless the user explicitly
  requests longer retention. Ask if ownership or continued use is unclear.
- Preserve static test inputs (especially copied freezes/ROM fixtures), authored
  profiles and geometry maps, performance baselines, captures needed as regression
  inputs, source changes, and compact evidence such as reports/logs/hashes and
  reproduction commands. Retaining evidence does not require keeping every
  compiled app or full DerivedData tree. Record removed build paths in the report
  so stale links are not presented as available products.
- Do not discard the last working build before its replacement succeeds. Do not
  delete the current default Release app merely because an unrelated isolated
  experiment was built. On replacing a default or user-facing test build, retain
  the replacement and remove obsolete duplicate test copies after handoff.
- Summarize which superseded artifacts were removed and any temporary retention
  exception in the final handoff. Cleanup is part of delivering the new build.

## Local Runtime Assets

The development ROM and freeze state are local and must never be committed or
redistributed:

```text
ROM:    ~/Downloads/Zelda_ALTTP.zip
Freeze: ~/Library/Application Support/Snes9x/Freezes/Zelda_ALTTP.000.frz
```

Known hashes for reproducibility:

```text
ALTTP ROM SHA-256: 66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb
Freeze SHA-256:    7caa94c333dd8eacfa4bbeb483aaa63917b90b5cc5cb5641a59dd9eaaaf5b8d9
```

Use the freeze to reach the selected ALTTP dungeon room rather than manually
replaying to it. Interactive emulator checks require the GUI and visual user
confirmation; command-line builds and portable tests do not prove menu state,
shortcut handling, or frame appearance.

## Remaster Runtime Controls

- **View > Capture Per-Frame Performance (10 Seconds Max)** records request-only
  schema2 CPU/room-cache reasons, skipped frames, audio/limiter pacing and actual
  presentation callbacks without animation capture. Outputs `performance-*.jsonl`
  in the Remaster support folder; cap600/timeout10seconds. Detailed profiling can
  be compiled out consistently using `S9X_REMASTER_PROFILING=0`. GPU stage counters
  default off during bounded captures to avoid perturbation. Usage and summary/
  timeline tools: `remaster/docs/lighting/per_frame_profiling.md`.

- **File > Open Previous Game and Windows** (Command-Shift-O) restores the last
  ROM, matching profile, Profile Controls/Area Settings/NPC Poses visibility and pause state.
  **Audio > Toggle Mute Audio** shows a checkmark when muted and persists output
  mute independently of core/save-state mute. Window placement includes physical display identity and
  falls back to centering when absent. See [Workspace](../macosx/workspace.md)
  for behavior, edge cases and native smoke-check results.
- `Command-Shift-K` cycles live All layers, BG1 only, BG2 only. Isolated views
  hide OBJ/other BGs, preserve the chosen lighting/debug view, and use fresh raster ownership
  for picking; paused cycling advances one emulated frame. File-only replays cannot
  reveal missing layers. No 33% blend. See `remaster/docs/authoring/layer_inspection.md`.
- The View menu's Remaster Debug entry cycles Original, Surface Overlay,
  Surface IDs, Tile Types, and Floors / Wall Distances. Tile Types uses explicit HTML-workbench roles
  compiled as profile-v18 `tile_role` asset metadata: floor green, wall blue,
  corner purple, obstacle orange, stair top cyan, stair bottom pink, other gray,
   unknown red. **View > Show Tile Metadata Types** selects it directly, with a
   color legend in the menu tooltip. Artwork remains visible through a 2/3-strength
   tint on BG and OBJ tiles; HUD is preserved. The overlay shows authored roles,
   independent of unresolved/conflicting runtime geometry support. It works live with lighting disabled, and overrides GI
  presentation while selected without changing the lighting toggle. The role is
  retained in frame-v25 captures; older captures default to unknown unless a
  current profile is applied. Compile/reload the generated semantic profile to
  see newly saved annotations. No classification is guessed from materials.
- `Command-Shift-I` or **View > Capture Remaster Tile Inventory** requests a
  capture of the next completed rendered frame.
- `Command-Shift-F` or **View > Capture Remaster Frame** writes the next
  completed live frame to `frame.s9xrmf` for offline replay and inspection.
  Live capture-completion/info text is also drawn over remaster lighting/debug
  views (including Direct, Direct + Indirect, and Composite), using a final
  presentation-only overlay. It respects AutoDisplayMessages and the stock
  message timeout; it does not enter captures, lighting inputs or accumulation.
  Regressions: `macosx/remaster-notification-test.cpp` (portable/sanitizers) and
  `macosx/remaster-notification-metal-test.mm` (production presentation shader).
- **View > Open Remaster Frame...** opens a `.s9xrmf` while emulation is paused
  or stopped and presents its original color without running emulation.
  View > Remaster Debug cycles captured Original, Surface Overlay, Surface IDs and Tile Types;
  resuming clears the retained replay packet.
- For ALTTP offline room inspection, open a generated ordinary or
  `-proposed.s9xrmf` packet through this menu, then use the Height debug view.
  Scene Controls' Height range min/max initialize from the capture's visible
  effective heights and can be narrowed to 50–100 for an upper-floor review;
  max must exceed min. The proposed packet adds review-only BG2 placement
  offsets and does not change the loaded profile or live room masks. The
  producer, local paths, report fields, and remaining accuracy limits are in
  [ALTTP Elevation Reconstruction](alttp/05-elevation-reconstruction.md#reproduce-and-inspect-one-proposed-room).
- `Command-Shift-S` toggles remaster lighting during replay. `Command-Shift-D`
  enables lighting and cycles Composite, Occlusion, Visibility, Direct Light,
   Height, Indirect Light, Normals, Direct + Indirect Light, and
   Emission, Mesh, and Metadata Types. Metadata Types shares the authored-role
   tint with the View menu overlay, bypassing lighting without altering metadata.
   Cycling GI views exits the separate surface diagnostic mode. Mesh shows actual triangle fans/shells/wall closure in a
  fixed oblique projection: green provisional ground, cyan sheets, amber shells,
  pink closed walls. Unauthored background relief defaults to a local height-0
  sheet at its placement base; sprites/UI and explicit unresolved placements are
  excluded. Provisional ground does not count as authored/solved height coverage. Use
  paused inspection; selection remains in original screen coordinates. See
  `remaster/docs/lighting/lighting.md` for the courtyard mixed sheet/shell finding and exporter.
  Emission displays the per-pixel authored emission RGB and intensity
  as consumed by the lighting path.
- Open the matching game before choosing **View > Load Remaster Profile...**.
  The profile loader compares its ROM SHA-256 against the active game. If no
  game has been opened, it can report "Profile ROM SHA-256 does not match the
  running game" even when the profile and intended ROM actually match. The
  ALTTP profile expects the ROM hash listed above.
- **View > Load Remaster Profile...** parses a `.toml` profile, verifies its ROM
  SHA-256, activates it at the next frame boundary, and opens the modeless
  scene-controls panel. That panel edits original-scene RGB contribution, connections
  per receiver (averaged within the current frame), height scale, indirect
  bounce count, and reflected-light boost with undo and immediate preview.
  Reflected-light boost lifts darker painted pixels more and caps reflected RGB
  below incoming light. Camera direction and roughness
  controls are disabled while diffuse transport is Lambertian.
- Inventory output is
  `~/Library/Application Support/Snes9x/Remaster/tile-inventory.json`.
- Frame captures are written under
  `~/Library/Application Support/Snes9x/Remaster/`, named `frame_room061.s9xrmf`
  indoors or `frame_overworld_x1234_y5678.s9xrmf` outdoors (hexadecimal IDs/XY).
  Existing names receive `_001`, `_002`, etc.; no captures are overwritten.
  With a profile loaded, pause and left-click to capture/select a tile immediately
  for editing. Paused menu capture writes a single frame; running capture collects
  the usual 120-frame animation. See the workbench note for lifecycle details.
- Freeze/defrost previews bypass the live ownership buffer; inspect a live frame
  after loading a freeze rather than judging the preview image.
- While remaster lighting is active, right-click toggles a session-only debug
  sphere light and opens radius/center-height/intensity/color controls. Right-drag moves;
  Cmd–right-drag up/down raises/lowers center height at source-pixel scale and
  updates the panel without changing XY. Dragging does not toggle on release.
  Emulated mouse devices keep their right-button
  controls. Radius and height use source pixels; intensity 25 is the standard
  calibrated emission level. Use Composite to see its circle, or contribution
  views to inspect reflected light without the circle's self-emission. Direct
  Light excludes indirect bounces by design; use Direct + Indirect or Composite
  when comparing bounce settings. The light is not saved in profiles/captures.
- The macOS freeze selector preserves the pause state it had on entry. Entering
  it while paused schedules exactly one live frame after a successful defrost,
  replacing the selector preview before returning to the paused state. Queue a
  frame capture before opening the selector to capture that deterministic frame.
- Inventory capture is request-driven. Normal emulation intentionally avoids
  hash-map and hashing overhead.
- Set `S9X_REMASTER_GI_METRICS=1` in the app environment for retained-replay GI
  diagnostics. Logging includes active bounce count, roughness, original-scene
  contribution, connection count, generated
  light parameters, direct/bounce/accumulated radiance metrics, and first-bounce
  distance/cosine/visibility stages. The GPU readback is expensive and should
   remain disabled during normal use.

For a runtime inventory check, verify that the JSON exists, is nonempty, has
zero collisions, and has plausible nonzero `draw contexts`, `tile cache visits`,
and assets. `contexts`, `visible_bounds`, and `visible_cells` connect hashes to
their final screen locations for authoring. Asset counts are frame-dependent;
the initial Phase 2 ALTTP frame had 22 unique assets, 1,641 draw contexts, and
392 cache visits, while the later authored-room capture observed 95 visible
assets.

## Navigating the Renderer

Do not read all of `gfx.cpp` or every generated tile variant linearly. Search
for these landmarks, then read bounded context around each match:

- `S9xStartScreenRefresh`: Correct ownership/inventory frame-begin boundary.
- `S9xUpdateScreen`: May run for partial frame flushes; do not assume one call
  equals one emulated frame.
- `RenderScreen`: Main PPU screen rendering orchestration.
- `DrawBackground`: Normal BG setup and draw context.
- `DrawBackgroundMosaic`: Special BG path with different ownership coverage.
- `DrawBackgroundOffset`: Offset-per-tile special path.
- `DrawOBJS`: OAM/object setup and draw context.
- `ConvertTile`: Decoded tile cache population and bit-depth metadata.
- `CachedTile`: Canonical decoded tile data used by ordinary tile inventory.
- `GFX.ZBuffer` and depth comparisons: The winning-pixel decision that owner
  metadata must mirror exactly.

Trace behavior in this order:

1. Frame lifecycle.
2. BG or OBJ draw-context setup.
3. Tile cache conversion and lookup.
4. Rasterizer depth test and color write.
5. macOS upload and Metal presentation.

Do not infer physical scene depth from PPU priority. PPU priority controls
visibility; authored `zMin`/`zMax` will represent physical geometry separately.

## Renderer Coverage Traps

- Normal, clipped, mosaic, offset-per-tile, Mode 7, hires, pseudo-hires, and
  interlace are distinct concerns. A hook in the ordinary tile path does not
  prove all renderer variants are covered.
- Phase 1 ownership covers normal-width ordinary/clipped Mode 0-4 BG tiles,
  ordinary/clipped OBJ tiles, backdrop, and forced blank. Unsupported paths use
  an obvious sentinel rather than stale metadata.
- Phase 2 inventory also observes mosaic and offset-per-tile BG cache visits,
  but that does not imply those paths have visible-pixel ownership support.
- Hires even/odd decoded cache entries are not canonical ordinary 8x8 tiles and
  are excluded from current content hashing.
- Mode 7 is not currently tile-cache hashed.
- Interlaced inventory must finalize after the completed display field.
- Main screen and subscreen ownership are separate. Color math can eventually
  require both; a single final visible ID is not universally sufficient.
- Mid-line re-rendering must clear only the affected ownership span before it
  is redrawn. Clearing exclusively at final presentation is incorrect.
- Host overlays such as messages and crosshairs are not PPU-owned surfaces.

## Identity Rules

Current decoded tile IDs are versioned 64-bit FNV-1a hashes over source kind,
bit depth, 8x8 dimensions, and 64 unflipped decoded palette-index bytes.
Palette, screen position, source layer, priority, and final RGB are deliberately
excluded. IDs have the form:

```text
v1:<depth>bpp:<16 lowercase hexadecimal digits>
```

Always hash canonical unflipped cache content. Preserve flips as draw metadata.
If the payload or algorithm must change, introduce a new hash version instead
of silently changing v1.

## Efficient Change Strategy

December 7 overworld Armos: `frame_overworld_x0f50_y064e_001.s9xrmf` and its
`ALTPOW1` input sidecar reproduce two sprite-$51 assemblies
with base 0 over BG2 floor 160. The live actor pass matches the frame-start
actor and latched OAM head/body/shadow to each statue, then samples the BG2
floor at the game's `(spriteX+8, spriteY+12)` contact using rendered scroll.
The exact capture regression replay moved 320 draw records (866 visible pixels)
to base 160. `remaster/tests/overworld_link_support_test.cpp` exercises separate
statue bases, signed fractional support, and missing or ambiguous OAM ownership.
Old packets retain their recorded heights; recapture with the new build for
visual inspection.

Doorway metadata: Metadata inspector distinguishes fixed Doorway from actual
Door. Explicit support contact plus canonical cardinal floorward direction are
asset-level fields; H/V placements transform directions. Legacy Door annotations
migrate to Doorway; never guess support flags from exterior/hidden floor artwork.
See remaster/docs/authoring/doorway_authoring.md for controls and manual acceptance checks.

October24 stair attachment: complete ROM4x4stairs consume verified lower landing
datum with authored rail endpoint check, producer identity and terminal plane
offsets; no new metadata/array edits. Exact05107116BG1membersbase0/rise24,
overwritten BG2 rejected,288BG1walls retained. Independent stairv2passes32members;
whole-roomv2stillfails doors/BG2map gaps.98captures196BGsolves attach1888members,
old audit fields unchanged. Current canonical profile45815e preserved; exact071
uses own9ff343profile. See remaster/historic-investigations/dungeon_stair_attachment_report.md.

October23 corner-cap repair: ordered HIGH-corner cap-region recognition excludes
only inappropriate exterior-floor equality; arrays unchanged. Exact051071BG1
0/288solved/419conflicts→288/288/0; middle wall examplesbase8. Independent
production147451pixels andASan replay agree.35accepted own-pin corpus states
BG1unknown7542→54/no losses;70profile pins rejected. V2stillfails separate
BG2/stair/door/compiled-map evidence gaps; no complete-room approval. Release/
Debugbuilds pass. See remaster/historic-investigations/dungeon_corner_cap_region_report.md.

October23 background inspection: live Cmd–Shift–K now owns All/BG1/BG2 instead
of surface debug; lighting moved to Cmd–Shift–S. Isolated raster unions enabled
main/sub chosen BG onto main with no color math/OBJ and no ALTTP scene recovery;
paused cycling advances one frame, stale callbacks/picks invalidated. Authored
profile unchanged. Release/Debugbuilds,22inspector checks and mask/context ASan
pass; native launch probe timed out, GUI review pending. See remaster/docs/authoring/layer_inspection.md.

October23 Room051071 investigation: authored arrays intact, but BG1 structural
cap/face support contradictions leave0/288walls solved (419conflict events);
center stairs lack placement bases and southern door overwritten bands lack
dispatch ownership. No safe height fix/profile changes retained. Exact production
replay147451pixels independently reproduced; complete-room v2 still fails.
Separate Tile Locations publication pruning fixed (zero/one contexts selectable),
native Debug/Release builds pass. Evidence `remaster/historic-investigations/dungeon_room051071_runtime_report.md`
and `remaster/historic-investigations/context_location_selection_report.md`; live review pending.

October22 Room051052 follow-up corrects prior missing-wall diagnosis: authored
east/west ramps attach through exact tangent seams to independently supported
authored column assemblies;48wall bases restored, arrays immutable. Explicit
BG1stair receivers recover256scene pixels. Context/placement/flip sources now
covered by regression and effective audit.64complete AS+12build bundles audited;
19states recover48walls each,4new conflicting tangent datums explicitly counted.
Roomv2 still fails862/886supports,24unknown BG2walls,8conflicts; no room approval.
Final quick16/16, narrowASan and arm64Debugbuild pass (service restart fixed prior
SIGTRAP). Details `remaster/historic-investigations/dungeon_room051052_report.md`.

October22 Room051049: exact latched mantle producer plus complete VRAM restores
wholly clipped OBJ children as identity-only evidence, preserving full-footprint
ownership and room-wide contact checks (1022visible blocker pixels recoverbase24).
Physical empty-scene BG1 receiver repair now includes authored Floor, restoring
13704lower-floor field pixels in own048 without altering authored arrays/bases.
Upper east/west shells remain blocked by a24-use foot hash missing local height;
no guessed ramp metadata added. Current123indoor/12room scene audit restores34285
pixels across4captures; sprite134packet/46supported audit losesnone, repairs049.
Mandatory v2 exits1:862/886supports,72unknown BG2walls; Debug xcodebuild SIGTRAP
before compilation. Details `remaster/historic-investigations/dungeon_room051049_report.md`.

October22 Room061083 west-door follow-up: recognition already worked, but a
ROM-owned clipped high-wall cap plateau invalidated tangent seam agreement.
Shared attachment now excludes plateau samples only after complete canonical
section/ownership proof; authored arrays/masks unchanged, eight west bases40/32/24,
independent opening24. Failure-class regressions cover axes/flips/BGs/signed
datums and malformed/ownerless negatives; north/diagonals retained. Current corpus
55complete Application Support bundles plus10build bundles: no prior attachments
lost,48added in six061states; old125bundle corpus cannot be fully rerun because
sidecars disappeared externally. Independent EndFrame169630samples/ASan consumer
512changed pixels/full portable28of28pass. Exact083/055/060/061whole-room gates
remain blocked by separate geometry issues; no approval. Xcode Debug/Release
SIGTRAP before compilation, Metal compiler XPCfailure: no new verified app bundle.
Evidence `build/room061083-repair/REPORT.md`; review packet
`build/room061083-reviewed.s9xrmf`; parent checks
`build/room061083-parent-verification.md`.

October22 Room061079 frame/diagonal repair: shared ordinary/4x4 stair entrance
recognition proves the complete structural frame independently of opening art.
Placement-local cardinal cross sections now activate matching authored diagonal
bands without replacing local relief; exact079 NW/NE receive24. No authored
profile edits.125complete capture states/16rooms audited; attachment follow-up
preserves all2356prior records, adds87. New fixture-free frame regression covers
288transformed/split/interior/overwrite cases. Complete-room validation remains
blocked by southwest generated-diagonal provenance and060corner seams; no room
approval. Evidence/reproduction: `build/room061079-repair/REPORT.md`; independent
consumer checks: `build/room061079-parent-verification.md`. Fresh gameplay review
remains pending; use a new live capture, since original079 retains baked offsets.
Final Debug/Release builds and full+Metal29/29pass; exact079 and fixture-free
recognition checks independently passASan/UBSan. Review packet:
`build/room061079-reviewed.s9xrmf`.

October22 transition follow-up072: throne-room061↔051 uses Module07 decimal18/19
straight inter-room stairs, not ordinary door02. Geometry lifetime/publication
now follows actual stair phases(load3,scroll10,destination-only11). Real reference
N400/S400 snapshots exercise801frames/342stair/120scroll with production EndFrame,
both BGs and early destination readiness. Debug/Release builds pass; no new
authored arrays or level-door anchors. Fresh interactive Snes9x review pending;
room-v2 provenance gates remain blocked. See
`remaster/historic-investigations/dungeon_straight_stair_transition_report.md`.

October22 obstacle occurrence orientation: inspector grid/dropdown follow selected
placement mirrors with stable member indexes. A unique contact row/column defines
the supporting end; direction transforms with placement, resolving horizontal
V-symmetric claims. Own03964wall-pillar members recover24; corpus144members
recovered/no losses, conflicts unchanged. See `remaster/historic-investigations/obstacle_orientation_report.md`.

October22 Room051039: independent complete stair rails prove24 despite unrelated
BG1wall cycle; preserve verified relation so BG2 no longer falls back50. Declared
zero-side foot contacts restore16near-stair pillar members24. Lower BG1walls and
west/east symmetric decoration ownership remain unresolved; no array edits or
blanket fills. See `remaster/historic-investigations/dungeon_room051039_report.md` for evidence/gaps.

October22 transition timing: USA loader replaces A2 with current at phase2 while
outgoing room is visible. Frozen predecessor identity now survives that scratch
update. Read-only complete collision builder prepares destination at phase2,
before camera phase8, instead of waiting for incremental collision completion.
Reference-engine differential320rooms/2,621,440cells exact; both supplied051040/
061071 packets retain exact BG geometry in controlled departure ablations. Debug
build passed; fresh interactive traversal pending, roomv2 gates still fail.
See `remaster/historic-investigations/dungeon_transition_timing_report.md` for scope and commands.

October22 Room051035 narrow floors: authored Floor relief0..1 was deferred from
plateau seams and unreachable by a complete Link body. Terminal same-BG cardinal
floor-base continuation restores eight usages to50 without expanding movement,
altering relief or joining planes/unequal bases. Corpus346contexts/319rooms
recovers400floor claims, conflicts unchanged; mandatory v2 still fails existing
geometry. See `remaster/historic-investigations/dungeon_floor_continuity_report.md` for pins/denominators.

October22 Room051030 platform/thrones: DC chest-platform complete ROM perimeter
classification restores34border bases50; interior furniture contacts trace their
own footprint edge and explicit solved zero-local floor strips to one occupied
component, restoring32throne members without profile edits. Production packet
checks4197affected pixel usages. Complete-roomv2 still fails other geometry;
see `remaster/historic-investigations/dungeon_room051_obstacles_report.md` for tests/pins and scope.

October22 movable blocker purple while scrolling: EndFrame mixed next-frame WRAM
camera/OAM staging with displayed PPU slots. Frame-start actor/camera plus actual
DMA-latched PPU entries retain verified ownership during left/right scrolling.
No profile/floor-solver changes. Native production EndFrame/Metal movement
regressions pass Debug/Release; see `remaster/historic-investigations/sprite_obstacle_movement_report.md`.

October21 Room051 follow-up: actual current schema30profile has16sprite members
but24physical occurrences, all16height/normal layers present. Native compiled-app
Metal readback verifies1518normal/unknown-height pixels on010; live freeze005
verifies1486visible pixels. Explicit reviewed completion+contemporaneous sidecars
resolves plane0/base50; no authored file edited. Metadata offers Complete Footprint
confirmation/Undo and actual evidence status; runtime rejects interior contacts.
Paused captures bypass complete-sidecar writer: old009/010cannot prove support.
Production debug-kernel4608channel regression is part of--metal. ASan smallstack
overflow was EndFrame's large map temporary; heap fallback lowers237728→40000bytes.
See `remaster/historic-investigations/sprite_obstacle_authoring_report.md` for PNGs, commands and room-v2
failures; missing-normal symptom not reproduced in fresh Debug/Release output.

October20 outdoor church tree fringe: capture x0758/y0463 has 2,009 backdrop-only
pixels through transparent foliage, not missing authored tile ownership. Verified
ALTTP outdoor backdrop now gets provisional zero-base ground sheets in lighting;
inspector explains why no decoded tile can be selected there. No profile edits
or authored coverage claim. Four captures preserve every visible authored height;
backdrop regressions and field/mesh equivalence pass. See
`remaster/historic-investigations/backdrop_ground_report.md`. Fresh GUI confirmation remains pending.

October20 Esc/resume height loss: editor profile publication revokes runtime
solve validity even with an unchanged key. EndFrame must rebuild invalid solves,
not skip on key equality. `dungeon_profile_resume_test.cpp` and capture probe
`ALTTP_PROFILE_RESUME_REGRESSION=1` cover repeated publication and exact both-BG
packet/map invariance. Room002009 captures missing application;010 recovered.
The separate upper/lower shell datum discontinuity remains unresolved; see
`remaster/historic-investigations/dungeon_room002_resume_report.md`. Release build passed; GUI review pending.

October 20 quit crash: `SNES9X_Quit()` only saves SRAM/cheats, not thread shutdown.
`S9xEngine.stop/quit` now requests an atomic stop, joins the launch-time dispatch
group, drains Metal presentation before saving, and gates late drawable callbacks.
Release/Debug builds and native empty/immediate/playing/paused/restart shutdown
checks passed; manual menu/Command-Q confirmation remains pending. See
`macosx/quit-lifecycle-test.md` for the regression command and original evidence.

Dungeon dialog height lifecycle: module14/submodule2 RenderText overlays the
saved world module at USA WRAM$010c. The height path now accepts only saved7
with complete dungeon inputs; native evidence adds `saved_module` (legacy
sidecars are unknown, not implicitly7). Do not treat text handler2 as dungeon
door-scroll2 or reset consumed entry support during text. See
`remaster/historic-investigations/dungeon_dialog_height_report.md` and its production EndFrame regression.

October 7 video/audio stutter investigation: live Release sampling identified
repeated complete-room placement classification in EndFrame, hidden because
`emulationFrameMs` was sampled on entry to EndScreenRefresh. It now includes
finalization/presentation CPU work. BG1/BG2 placements are retained separately
within a solve boundary; template probes stop immediately on exact rejection.
The controlled EndFrame cache-miss benchmark fell from ~25.5 to ~4.2 ms.
`dungeon_placement_reuse_test.cpp` checks relation transport and invalidation;
`dungeon_placement_equivalence_test.cpp` inventories all Placement fields.
055/060/061, both BGs and six flip/overwrite variants matched all 147,456
placement records before/after, as did complete runtime JSON/maps. Validation
v2 retains preexisting coverage failures; this is performance equivalence, not
height approval. Release build passed and the user confirmed smooth video and
audio after relaunch. Pacing wait includes intentional sleep and is not itself
active CPU cost. Cache-miss frequency still needs separate profiling if future
scene workloads exceed the frame budget; do not weaken state invalidation.

October 14 room060 stair follow-up: own capture071 pinned-input replay identified
plane changes repeating classification and three solves. Classification now has
an independent exact input snapshot; boundary-local movement scratch shares only
exact collision/ordered-seed components across related solves. Plane/entry solve
invalidation remains intact. Controlled alternating-plane EndFrame cost fell
from ~52.5 to ~21.2 ms with byte-identical packets/inventories; this remains above
the frame budget and is not live traversal timing. Classification-plane, movement,
small-stack and placement equivalence regressions passed; Debug/Release apps built.
See `remaster/historic-investigations/dungeon_classification_plane_report.md` for commands and remaining
complete-room validation failures. Fresh interactive stair validation is pending.

October 14 authored-wall inspector: room060 capture071 hashes 767c76ae0c8b752a,
b514e9a7068a3c8a and d00ecd4b62335cb1 retain authored gradients16..23/32..39.
The scene preview multiplier12 clipped tile-local grayscale, hiding gradients.
Tile-local raw/interpolated previews now use actual nonflat sample min/max and
ignore the scene multiplier; the inspector reports actual range/flatness and
signed pixel values. This is display contrast, not normalization of stored bands
or a runtime geometry repair. Inspector regressions and Debug/Release builds
passed; fresh GUI inspection was not performed. Existing captures need no rewrite.

Room060 own079 corner attachment: overwritten ordered-corner endpoints now require
independent perpendicular seam evidence; clipped high corners attach using both
proven wall faces, excluding cap samples from wall votes. No hash/room exceptions
or profile edits. Low-corner missing placements solve base8; visible southeast
high corner solves base40 (effective40..46). Corpus319/320 rooms audited, conflict
counts unchanged; complete-room v2 still fails and ceiling-region contact remains
unproved. Debug/Release builds passed; fresh gameplay comparison pending. See
`remaster/historic-investigations/dungeon_corner079_report.md` for exact inputs, regressions and gaps.

The macOS NSThread emulation stack is roughly 544 KiB. Do not allocate complete
room placement grids or movement-visited arrays on it. The Oct 2 profile-load
crash (`Snes9x-2026-10-02-142033.ips`) was a stack guard fault in
`S9xRemasterBuildDungeonHeightMap`, caused by its 485,072-byte visited array
nested under EndFrame's 278,528-byte placements. Solver/apply/caller scratch now
uses invocation-local heap ownership. `remaster/tests/dungeon_small_stack_test.cpp`
exercises solver, both application paths, and EndFrame/cache on 512/544 KiB
pthread stacks, with checks active in Release. Compile with both `-O2 -DNDEBUG`
and `-O0 -g`, `-std=c++17 -pthread`, and run with `alttp-profile.toml`; optional
complete fixtures accept the runtime adapter arguments. All 16 synthetic/pinned
055/060/061 cases passed. Debug/Release macOS builds passed. No fresh GUI profile
load was performed. The root profile is valid legacy metadata; incomplete
classifications do not warrant rejection. Native profile loading now turns C++
allocation/standard exceptions into the existing error alert and preflights
saved-text serialization before replacing the editor's loaded profile.

1. Keep edits to upstream renderer hot paths tiny and put new logic under
   `remaster/` where practical.
2. Capture context once per draw or tile call, not through allocations or map
   lookups inside every pixel write.
3. Keep stock color and depth behavior untouched. Write metadata only where the
   stock renderer wins its depth test.
4. Clear unsupported output to explicit sentinels so missing coverage is visible.
5. Add a portable deterministic test for pure algorithms before relying on the
   GUI.
6. Build the full macOS app after core checks pass.
7. Perform an interactive ALTTP check when a change affects frame lifecycle,
   menus, shortcuts, ownership visualization, captures, or presentation.
8. Record newly discovered limitations and exact proven commands here or in a
   numbered phase document.

Avoid broad formatting changes in `gfx.cpp`, `tileimpl.h`, and macOS frontend
files. They increase merge conflict risk with upstream and obscure behavioral
changes in performance-sensitive code.

## Definition of Done

For a typical remaster change:

- The narrow portable test passes when applicable.
- The macOS arm64 Release app builds with code signing disabled. Build Debug
  instead/additionally only when explicitly requested or needed for a specific
  bug investigation; document that exception rather than routinely building both.
- `git diff --check` passes.
- The diff contains no accidental ROM, freeze, inventory, DerivedData, or local
  documentation files.
- Stock rendering remains authoritative and unchanged when remaster features
  are disabled.
- Unsupported renderer paths fail visibly and safely rather than retaining
  stale metadata.
- An interactive check is completed, or explicitly called out as not performed,
  when the behavior cannot be established from automated checks.
