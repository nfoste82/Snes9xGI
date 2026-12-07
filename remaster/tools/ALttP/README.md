# ALttP tools

ALttP-specific scripts, portable utilities, tests, metadata, and investigation
notes live here. Run commands from the repository root, for example:

```sh
python3 -B remaster/tools/ALttP/alttp_tile_semantic_atlas.py --help
python3 -B remaster/tools/ALttP/alttp_atlas_profile.py --help
python3 -B -m unittest discover -s remaster/tools/ALttP -p 'test_alttp_*.py'
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_profile_validate.cpp -o /tmp/alttp-profile-validate
```

Profiles are in `remaster/profiles/ALttP/`. Authored tile semantics are in
`remaster/tools/ALttP/alttp-tile-semantics-v1.json`; generated atlas and inspection
artifacts remain under `build/remaster-geometry/`.

## Flag tiles for review

Open a profile, select one or more tiles, then click **Flag for review** in the
left panel. In **Tile grid**, Cmd/Ctrl-click to add or remove tiles from the
selection. In **World map**, use the existing placement selection controls; the
flag covers the exact selected cells, not every copy of their artwork. Describe
the issue and click **Save flag**. Repeat with any selection, even one that overlaps
a previous group.

Flags are stored beside the selected profile in `<profile>.review-flags.json`
(for example, `alttp-profile.toml.review-flags.json`). Point a reviewer or LLM to
that file and ask it to read `groups`. Each entry has its own `id`, `created_at`,
`message`, and `content_ids`. World Map entries also record `world` and `locations`
(zero-based 8×8 tile coordinates, with the placed content ID or `null` for
unresolved artwork). This file is independent of the semantics export and has no
effect on authored metadata, height calculations, or Snes9x rendering.

To discard every group for the selected profile, click **Clear all review flags**
in the left panel and confirm. Cancel leaves the file unchanged. This removes only
review notes, not tile metadata or other profiles' flags.

### For LLM reviewers

After successfully addressing and verifying an issue, remove its group by `id`
from the matching profile's queue. Leave unverified, partially addressed, and
blocked groups in place; reviewing or diagnosing a group alone does not resolve it.
Use exact group IDs, not tile IDs, since multiple issues can share tiles:

```sh
python3 -B remaster/tools/ALttP/alttp_tile_review_flags.py \
  --profile path/to/profile.toml --remove GROUP_ID [ANOTHER_GROUP_ID ...]
```

The command takes the same lock as the editor and preserves groups added while
you were working. Report which IDs were cleared and which remain unresolved. Do
not use the editor's bulk-clear button for routine review cleanup.

## Experimental world height tuning

Semantic profile saves cache the parsed disk snapshot and parse/validate the
edited profile once, rather than repeatedly parsing unchanged geometry arrays.
The validated result is reused by subsequent refreshes; external profile changes
invalidate it. Revision checks, byte-for-byte disk checks before replacement,
obstacle-group preservation and atomic writes remain enabled. Restart the Python
server after updating it (a browser reload alone does not update server code).

Launch the existing semantic editor with an explicit profile (and your existing
atlas/cache paths):

```sh
python3 -B remaster/tools/ALttP/alttp_tile_semantic_atlas.py \
  --atlas build/remaster-geometry/alttp-atlas.sqlite \
  --profile remaster/profiles/ALttP/alttp-profile.toml --browser "Firefox"
```

Click **Open Profile…** next to **Export JSON** to choose another profile TOML
in the macOS file chooser. The running editor server validates the file against
the atlas ROM, logs the new path in the terminal, and reloads the editor without
restarting the server. Cancelling or choosing an invalid profile leaves the
current profile open. The selection lasts until the server is restarted and does
not change the profile loaded by Snes9x. The annotation JSON remains shared;
calculated heights and experimental weights follow the selected profile.

In **World map**, select **Light World or Dark World**, then pan/zoom to the area
you want to inspect. **Help & details** is collapsed by default to preserve map
height; expand it for reference coordinates, exact bounds, algorithm explanations,
legends, saved-weight path and selected-placement diagnostics. A compact status
line remains visible; hover for the full message or expand help to read it.
Opening/closing help changes the visible map bounds, so recalculate after choosing
the layout you want. The open panel scrolls internally at a fixed height.

The editor automatically remembers the active **Tile grid / World map** tab,
world, and **Height controls** (open/closed, overlays, opacity and algorithm) in
browser-local storage. Height controls are shared across both worlds. Each world
separately remembers its map position, zoom, reference tile, reference height and
last successfully calculated area.
Refreshing the page restores that workspace. If it opens on the **World map**
with a previous calculation, the editor reruns that area using the restored
reference and selected algorithm. The automatic run refreshes the display and
traversal arrows without writing the saved height layer. **Recalc previous area**
is still available for a manual rerun. Tile selections and unsaved edits are
not restored. These preferences are not
written into the profile. Use the same browser/profile and server address/port;
clearing site storage resets them. If browser storage is blocked, editing still
works but preferences cannot persist.

World cache v2 uses the displayed phase-0 artwork identity for animated tile
selection, shared metadata and placement counts as well as rendering. Old v1
caches rebuild on startup (requires the ROM and Pillow); restart the server and
reload the page after upgrading so its in-memory manifest and grids match.

In the height overlay, unreached cells with a numeric authored height use that
height's black-to-white shading instead of a magenta checkerboard. Their **Heights**
number is magenta rather than cyan to indicate missing traversal coverage.
Unreached cells without a numeric authored height keep the checkerboard and `?`.
Saving/removing offsets refreshes this display immediately without recalculation;
it never changes the calculation's assignment mask or fills traversal gaps.

Click a tile (preferably known ground), press **Use selected
tile as reference**, and set **Reference height** (default **0**, fractions and
negative values allowed). Enable **Heightmap (raw)** and press **Recalculate
heights**. A reference in the visible area is required: there is no invented zero
and no automatic Light World sand anchoring. Each world retains its own reference
and height for this page session; changing selection alone does not move it.
Non-floor references are allowed with a warning. A magenta cross marks the reference.
**recalc heights (prev area)**, immediately to the right of **Recalculate heights**,
starts disabled and becomes available after a successful calculation. It reuses
the last successful calculation's exact map bounds for the current world, with
current saved metadata, weights, offsets, and reference. Panning or zooming before
pressing it does not change that area. The reference must remain inside the saved
area. Failed, cancelled, or discarded runs do not replace it; a new successful
visible-area calculation does. Both calculation buttons are disabled while running.

The activity indicator next to **Recalculate heights** reports preparation,
worker calculation, verification and rendering with elapsed seconds. **Cancel**
stops the active request without replacing the previous overlay. A successful
calculation automatically enables **Heightmap (raw)** and reports **Complete —
heightmap shown**; it remains possible to toggle the overlay off afterward.
Worker/result-version and rendering errors are displayed rather than silently
leaving a nonworking overlay. Reload the page after updating editor scripts;
the server sends HTML/JavaScript with `Cache-Control: no-store`.

With a profile selected, **Directional walk** saves successful integer results
automatically to `<profile>.calculated-heights.bin` next to the TOML. For either
ground-anchored mode, **Publish calculated heights** saves the reviewed result
after confirmation. Both replace calculated values only inside that rectangle
and world; neither edits baked offsets or uses prior calculations as traversal
seeds. Reopening the editor loads the combined map automatically but respects
your **Heightmap (raw)** setting. Traversal arrows require a fresh calculation.
After upgrading to the 2× overworld scale, recalculate each area you want to
update. Existing saved results are not rescaled or cleared automatically. Use the
approved authored offsets with the new calculation, and enter the reference
height in the new units if the reference cell does not have an authored base.
Fractional or out-of-range results remain preview-only rather than being rounded.
Conflicts retain the displayed first arrival, not a claim of validated geometry.
Unreached cells stay marked in the editor but supply no calculated base in-game.

For a game profile with `authored_overworld_offsets` enabled, the BG2 placement
base is **authored offset (including 0) → saved calculated offset → 0**.
Per-pixel terrain and local tile relief are applied separately. Reload the
profile in Snes9x after recalculating; the app does not watch the file for changes.
Keep the generated file beside its matching profile when copying or sharing it.
**Save offset** and **Bake Current Offset** write the authored layer directly to
the selected TOML, retaining precedence over calculated values, including for
baked zero. Use baking only for values you intend to keep as explicit overrides.

For a separate review of **baked Light World floor and wall relief** (not placement
offsets), run `alttp_scale_light_world_relief.py` with `--source` pointing to the
approved profile, `--atlas` to the semantic atlas database, `--rooms` to the
matching room occurrence index, and `--output` to a new TOML path. It doubles
signed samples on exact Light World map IDs marked floor, wall, or wall corner,
including indexed animation phases and IDs shared with Dark World. Obstacle
group members and other roles remain unchanged. It preserves globals used in rooms or by sprites
and uses hash-checked Light World contexts for their static map placements.
The report lists protected animations and unbound protected
contexts that cannot be isolated with the current binding format, and room
index coverage gaps. It does not rewrite the input or recalculate placements.

To transfer the **lower diagonal shoreline** from the authored Light World
example, run `alttp_transfer_lower_bank_offsets.py --source PROFILE --world-cache
build/remaster-geometry/tile-atlas-world`. With no `--output` it scans and reports
without writing. Add `--target 347 205 --output NEW.toml` to review the bank
whose four-wall row starts at grass cell `(347, 205)`, or use `--all-matches`
instead of `--target` to write all eligible matches to a separate review profile.
The script matches exact tile IDs and flips across several rows and checks both
grass and water levels. It edits only scalar BG2 wall offsets, preserves the
calculated sidecar, and records before/after edge samples, including transitions
to other cliff types that still need visual review. This is not a general shore
solver: different orientations, silhouettes, or water contacts are not inferred.
The report's `inventory` also counts marker-delimited shoreline rows in both
horizontal orientations and groups consecutive diagonal rows into runs. This
broader art inventory is separate from `matches`: it records relative bases
for review. Add `--marker-runs --all-matches --output NEW.toml` to transfer the
broader set explicitly. Only runs uniformly one tier high with agreeing rim,
grass-lip, and water bases qualify. The transfer follows continuous seams to
include matching wall caps and records other perimeter joins for in-game review.
In this mode `--target` takes the first water marker of a run.
Use `--connected-inventory` on its own for the wider, read-only Light World
scan. It finds edge-connected faces made of the reference's seven wall variants
in both horizontal orientations. Water and the rim-to-grass-lip chain must touch
the correct sides of the same face, but need not touch the same row. The report
separates visual matches from tier and anchor checks; one-sided components are
counted separately, and this mode never writes offsets.
Use `--connected-new --all-matches --output NEW.toml` to fit the reference wall
tiers on banks missed by the row scan. This includes mixed wall tiers only when
the anchors agree, the individual drops are supported, and the resulting wall,
rim, and waterline edges pass the seam checks. Earlier row matches are untouched.
Use `--top-marker --all-matches --output NEW.toml` for the distinct shoreline
with flat top tile `v1:4bpp:6231ed813d9645ff`. It reads the verified wall tiers
at `(346, 150)`, leaves that bank untouched, and checks the different cap art
on mirrored banks separately. Connected faces without an agreeing water
anchor do not qualify, even when they reuse the top and wall art.

**Scope: Visible area** snapshots the current viewport after pending saves finish,
snaps outward to whole 8×8 cells, and intersects the 512×512 world grid. The UI
shows exact end-exclusive cell bounds; only these cells are sent to the worker.
There is no hidden southwest/full-world computation or automatic pan/zoom.
Cyan dashed edges mark the latest calculation rectangle in the current session.
Outside it, saved calculated and authored values remain visible; unvisited cells
without either are transparent. Opacity blends grayscale with
artwork; the legend gives the raw numeric black/white endpoints without clamping.
Select a tile to see its raw height (or **UNSET**) and configured placement-flipped
cardinal-axis contributions. Diagonal crossings use one signed weight instead.
Missing heights inside the rectangle are a **magenta/dark-purple checker**, not
grayscale zero. **Orange** marks conflicting arrivals; the first height is retained.
The status reports assigned, missing and conflicting cell counts separately.
**Wall weights** labels walls at zoom ≥3× independently of the height overlay.
**Height traversal arrows** is a separate checkbox, visible at zoom ≥2× and
independent of the grayscale overlay. Recalculate once after loading this update
to record the incoming steps. Arrowheads point from the source tile toward the
destination: **cyan** marks the first arrival that assigned its height, **white**
marks additional agreeing arrivals, and **red** marks rejected conflicting
arrivals. Multiple incoming neighbors, including diagonals, can point to one tile.
Opposing arrows are offset so both heads remain visible. Directions are actual
source coordinates, not the logical N/S/E/W traversal heading through a detour.
Repeated arrivals from the same neighbor/category are merged; this is not an
animated chronological trace. Blocked/unresolved targets have no computed arrival
arrow. References have no invented parent, though real later arrivals can target
them. Selecting a tile lists incoming source directions for all three categories.
Arrows draw only the visible part of the calculated rectangle, remain scoped to
their world/snapshot, and fade with an explicit STALE legend after edits/view changes.

The right panel's **Experimental wall height weight** accepts integers 0–32
(0 disables the contribution), shared across canonical artwork aliases.
The full/reset button explicitly sets 8; the half button sets 4. Three user-confirmed half-slope families
(`437727f0595cb424`, `a8ec34c0c0e99095`, `bcd3a49452020d15`, plus aliases)
default to 4 only when no override exists; all others default to 8. No optimized
v18/v19 weights are used. Weights save atomically to
`<selected-profile>.height-weights.json`, or `<annotations>.height-weights.json`
without a profile. `--height-weights PATH` overrides that path. The UI displays
the exact save path and save failures. This versioned, ROM/profile-bound sidecar
is **not runtime geometry**, and never adds unsupported fields to the profile.
Defaults are not written on GET/launch. Concurrent/stale writes are rejected;
reload after external changes or profile-marker changes. Existing role/facing
edits retain their normal profile/semantic-sidecar save path.
Weights now use format `alttp-experimental-height-weights-v2` and JSON integers.
Legacy v1 sidecars are interpreted at 8× their original values, exactly once;
the next explicit save writes v2. Reads never rewrite those files. The canonical
sidecar has been converted to v2. Authored placement height offsets are not scaled.

Floor metadata includes a **Water** checkbox, defaulting to false. It remains
`role = floor` and shares the normal alias-family save behavior. It affects
lower-side wall crossings in the overworld height tools, not lighting by
itself. The flag persists as `water` in semantic JSON and
`tile_semantic_water` in profile assets; native profile load/save preserves it.
Changing away from Floor removes the flag. No existing tiles are automatically
classified as water.

Use **Heights (zoom ≥3×)** to display numeric heights on visible tiles. This
control, the heightmap/opacity and traversal overlays, calculation buttons/status,
and reference controls live in the left sidebar under collapsible **Height controls**
(shown in World map mode). Sidebar text scales with available column width within
an 11–14px range; checkbox labels stay beside their checkboxes, and opacity uses
a flexible slider on the same row. Short overlay labels retain zoom thresholds
and explanatory tooltips. Existing sidebar search/filter controls
are under **Tile filters & search**. Above the map, **Map instructions & selection
details** is collapsed by default; expand it for navigation help, facing colors,
and the full selection explanation. Offset editing remains above the map.

The **Heights**
checkbox and **Wall weights** uncheck each other. Saved authored heights appear
immediately in cyan and take precedence over calculated values, including after
an offset edit without recalculating. Otherwise labels show calculated heights,
or gray `0` where no calculation exists (display only, not traversal coverage).
Unreached calculated cells display `?`; pixel-authored cells show blue min-max
ranges independently of scalar traversal. Calculated
conflicts display the retained height in orange, and stale calculated labels fade.

**Cmd-click** adds/removes exact map locations. Adding a second location switches
the map highlight from all matching artwork to selected locations only; a normal
click returns to single-tile/type highlighting. Multi-selection replaces the room
preview/provenance/details with compact role/facing and weight controls. Mixed
roles have no highlighted button; mixed weights show `–`. Editing these controls
applies to every selected tile type, preserving independent notes/masks/support
unless a role change makes them inapplicable. Role/weight metadata is still shared
with all copies/aliases of that artwork, not location-specific. Required facings
and corner metadata must be completed before changing selection. Height offsets
apply to every selected location (not other copies of the artwork); mixed scalar
offsets show `–`. Save, **Enter/Return**, and Remove offset operate on the whole
selection in one atomic profile update, preserving independent terrain offsets.
Bulk role/facing/corner edits across different IDs use one metadata batch request,
one profile parse/replacement, one sidecar write, and one post-save grid/map refresh
instead of saving the whole profile once per ID. All annotations are validated
before writing; required facings/corners must be completed first. Alias families
still share metadata, and conflicting alias values reject the whole batch.
Press **Enter/Return** in that input to
save, exactly like **Save offset**.
Enter keeps the offset input focused, and clicking the map while that input is
active preserves focus for repeated tile → numpad value → Enter authoring.
Clicking another control moves focus normally; background saves do not steal it.

**Shift-click** selects the inclusive rectangle between the most recently
selected location and the clicked location, replacing the selection.
**Cmd+Shift-click** adds that rectangle while retaining other selected locations.
The clicked endpoint becomes the anchor for the next Shift-click.

**Option-drag** keeps the map stationary instead of panning.

To isolate context-specific uses of shared artwork (for example, a blank tile
used for water and also non-water surfaces):

1. In **Drag: Pan map** mode, click the desired tile type to highlight its copies.
2. Choose **Drag: Keep selected in box** and drag around the area to retain, or
   **Drag: Remove selected in box** and drag around copies to exclude.
3. The first box converts the highlighted alias-family copies in the **current
   world** into an exact-location selection, then filters it. Other tile types
   inside the rectangle are not added. Further boxes filter only the remaining
   locations; endpoints are inclusive and either drag direction works.
4. Refine with Cmd-click/Cmd+Option-drag as needed, then save an offset or use
   **Bake Current Offset** on those exact locations. Choose **Drag: Pan map** to
   resume normal panning and click a type again to start a new type selection.

Box filtering itself changes no authored data. It does not create contextual
role overrides: role/facing/weight edits still affect shared artwork globally.

**Cmd+Option-drag** toggles exact locations along the mouse path, preserving other
selected locations. Each crossed location toggles only once per drag, including
the starting tile; moving back over it does not undo the change. A new drag can
toggle those locations again. Selection changes still wait for pending edits to
save, and normal dragging, Cmd-click and Shift-click keep their existing behavior.

**Bake Current Offset** (beside Remove offset) saves each selected location's
own scalar base as an authored offset in one atomic profile update.
Baking is explicit human approval: conflicting retained values and stale calculated
values are accepted, and successive selections can be baked without recalculation.
The exact display precedence applies: authored height, otherwise calculated height,
otherwise display-default zero. Even default zeros can be explicitly baked; cells
showing `?` cannot. Every scalar must be representable as an integer in
−32767…32767; any invalid cell prevents the whole bake. Independent pixel terrain
is preserved; the base is baked without including or subtracting pixel detail,
even when the label shows a range. Saving marks the calculation stale
but does not prevent baking another selection. Snapshot/revision checks still
reject external profile edits or changes occurring while a bake is being prepared.
Clicking Bake with unusable values reports the reason beside the offset controls.

**Adjust by** and **Apply adjustment** add a signed integer to each selected
location's own scalar base, then save the new value as an authored
offset in one atomic update. For example, heights 16 and 12 adjusted by `-4`
become 12 and 8, rather than both becoming one common value. Enter/Return in
the adjustment field also applies it. Subsequent adjustments use the newly saved
authored values without requiring recalculation. The same display precedence,
stale/conflict acceptance, `?` rejection, scalar range and terrain preservation
rules as baking apply. This changes only selected locations, not shared artwork.

Check **Only authored heights** beside **Adjust by** to shift only existing
authored scalar offsets in the target selection, including explicit zeros.
Calculated/default heights and tiles with only pixel detail are skipped; no new
scalar offsets are created. Each existing offset receives the same signed delta,
so relative differences are preserved. The result reports adjusted and skipped
counts; no authored targets means nothing is saved. Integer/range validation is
atomic. Per-pixel detail, normals, and the other world remain unchanged. This
unchecked-by-default option applies only to adjustment (including Enter), not
Save, Bake, or Remove. If all-instance mode is enabled, its world-local alias
expansion happens first, then the authored-only filter, with confirmation.

**Apply to all instances in this world** is unchecked by default and is not
persisted. When checked, Save offset (including Enter), Remove offset, Bake and
Apply adjustment expand their targets to every matching artwork/alias-family
location in the current world, including offscreen copies and other contexts.
For multiple selected types, all copies of each type are included. A confirmation
dialog identifies the action, world and total location count; Cancel saves nothing.
The other world is untouched and terrain remains preserved. Bake/adjust still
use each target's own displayed numeric height and reject the entire operation
if any target is unknown or unrepresentable. Uncheck it to resume exact-location
edits, including box-filtered selections.

Select a world-map cell to edit its **Authored height offset**, then **Save offset**
or **Remove offset**. These are exact Light/Dark World BG2 coordinates, not shared
artwork metadata. Saves use the same `[[overworld_offsets]]` profile records as the
native tile inspector, preserve all local geometry/terrain/normals, and enable
`[overworld_placement] mode = "authored_overworld_offsets"` (schema ≥37).
Unlike the native scalar control, saving **0** keeps an explicit zero entry so it
can reset traversal; **Remove offset** removes that scalar entry. Native profile
units are used directly, with no conversion to wall-weight units.

Scalar-offset saves reuse the already parsed artwork/terrain document, first
checking that all text outside scalar-offset, placement-mode and schema sections
is unchanged. Only those editable tables are reparsed, avoiding a full parse of
large pixel arrays per edit. Writes remain immediate, atomic and revision/byte
guarded; this is not delayed autosave. Terrain-removal edits retain the full
preservation-validation path.

Ordinary **Save offset** / **Remove offset** edits update the map locally and
write in a serialized background queue. You can change selection and submit
more scalar edits while a write is in flight; newer local values are reapplied
over older save responses. The queue status distinguishes pending edits from
**All height edits saved to disk**. Closing/reloading with pending edits warns
you. If a write fails, the queue stops and retains local values in the page;
do not close/reload, since those values are not durable. No failed write is
silently retried over an external profile change. Wait for the queue before
shared metadata changes, Bake/Adjust, gradients, or pixel removal. Recalculation
waits for queued saves. These operations retain their existing guarded behavior.

When traversal reaches an authored coordinate, its saved height replaces the
incoming calculated height and traversal continues from there. Different incoming
heights do not conflict at that coordinate. This does not seed unreachable cells,
bypass unresolved facings/wall-boundary rules, or reconcile conflicts elsewhere.
The authored value also wins if the reference is that coordinate. Per-pixel
terrain heights are additive surface detail only and do not change traversal,
whether uniform or nonuniform.
Removing a scalar does not remove independent terrain offsets. Reload after edits
in Snes9x; stale profile revisions reject writes and calculation results.

Use **Height algorithm** above **Recalculate heights** to select **Directional
walk** (the default, with existing save behavior), **Ground-anchored (preview)**,
or **Ground-anchored walk (preview)**. To compare, keep the same reference and
choose **Recalc previous area** after switching. When the calculated result is
ready for runtime, click **Publish calculated heights** and confirm the world
and tile bounds. The button requires a fresh result and a selected profile with
runtime overworld offsets enabled. Changed inputs or a changed calculated layer
require recalculation. Published north-wall ramp data remains separate; its
runtime-supplied bases and pixel detail are preserved without baking their
editor control labels. Other calculated bases must fit the existing signed
integer format; publishing rejects fractional or out-of-range values without
writing. Reload the same profile in Snes9x after publishing.

Both ground-anchored algorithms ignore saved wall weights in their baseline
and contact walks. A dry floor or non-wall support shares the adjoining wall
base; within a wall, cardinal south rises 8 per tile, cardinal north/east/west
rise 16, and diagonal axes each contribute 8 for southern or 16 for northern
faces. Water entry remains +0 for S/E/W, +8 for SE/SW and +16 for N/NE/NW.
Explicit authored heights still take precedence, and differing arrivals remain
conflicts. Directional walk remains weight-based and keeps its save behavior.

**Highlight wall–ground mismatches** in the left-panel **Height controls**
scans the current world and marks candidate walls in green. It checks adjacent
floor on the wall's placed facing side (including flips); diagonal and corner
walls check each facing cardinal edge. It skips water, unresolved floors,
conflicted ground, and pairs without known heights. Authored scalar offsets
(including baked zero) take precedence over calculated bases. The comparison
uses physical bases at active published ramp placements, regardless of how
the ramp controls are labeled.
Per-pixel relief is separate and does not cause a scalar mismatch highlight.
The current calculation takes precedence in its bounds; elsewhere the scan
uses saved data. Pan or zoom to inspect the marks, and press the button again
to clear them. It does not recalculate, save, or change review flags.

**Ground-anchored walk** uses the same wall fits as **Ground-anchored** and then
reruns directional traversal across the calculation area from the original
reference and verified wall-to-terrain contacts. This can carry a fitted crest's
height into the surrounding terrain without using the old wall weights at that
join. Authored heights still win, unverified walls use the directional rules,
and disagreeing contact proposals are not used as seeds. The extra walk does
not refit faces or invent contacts for incomplete ones.

Both previews can complete a clipped cardinal wall at a turn from a fitted
tile with the same placed facing and matching wall artwork. North and south
walls check along their row; east and west walls check along their column.
The turn identifies the interruption, and the fitted contour supplies the
height. Disagreeing fits are left unresolved, and authored offsets and
published ramp bases retain precedence.
During traversal, both previews block obstacle-to-wall steps along a
single-facing wall's contour. Steps across the wall still use the existing
traversal rules.
When a straight wall enters a two-facing cardinal corner along a matching
placed face, the corner takes that face's signed pitch. The walk records the
arrival and ends at the corner, without passing its height to the next tile.

**Ground-anchored** fits verified dirt-wall artwork variants from lower ground contacts,
using the placement-flipped facing and the direction-dependent wall-plane
pitch. Within a verified face, diagonal steps combine the two cardinal deltas;
neither kind of step transfers height to a cardinal-facing wall. Verified
southeast end pieces participate in the same fit. The ground datum is checked
with those faces blocked in a separate walk.
Complete south-facing dirt walls also fit from their lower ground
contact: the foot starts at ground height, successive rows add 8, and each
row stays level across the face regardless of saved directional tile weights.
Taller walls can repeat the three body rows with the verified splice artwork.
Alternate south-wall feet use the same rise when their lower rows match the
placed artwork in order and the foot touches dry ground.
When the crest is offscreen, a matching run with a visible dry foot contact
and at least one body row can still fit, without proposing an inland height.
Incomplete sequences inside the view retain the generic-walk result unless the verified
southeast foot interrupts the cap or splice between two complete straight
runs at matching depths. In that case only the straight foot and body join
their neighbors; the diagonal face is evaluated separately.
Where a fitted crest meets verified inland plateau artwork, the preview also
uses that crest height for the connected dry floor. It does not apply the
proposal to the foot's own floor component or override conflicting authored
heights or competing plateau proposals. A continuous row of saved floor
heights can bound a local shelf without pulling in different heights on the
far side. South-facing and southeast-facing dry feet prefer agreeing floor
references to directional arrivals through another wall.
Verified straight and diagonal rim artwork can also share the base of a
fitted dry crest. This adjusts only the rim placements, not the inland
floor, and leaves saved heights and conflicting fit proposals alone.
The verified five-row north-bank sequence fits from the water or a consistent
authored reference column. From the water edge to the immediate land contact,
its relative bases are `0, 16, 32, 48, 64`. This does not transfer the corrected
height to a neighboring diagonal wall or beyond the matched land contact.
Verified east-bank runs fit from water, a verified dry land contact at the
crest, or consistent authored heights. The exposed foot shares the water base, and
each wall tile westward adds 16 through the crest. The matcher accepts any
number of supported body tiles between the crest and foot, but does not step
through obstacles or diagonal end pieces. If old offsets disagree along a
continuous bank, independently supported cross-sections can still fit from
water. A row with a conflicting authored height retains its fallback.
At the three-tile east bank's exact, correctly flipped crest rim, a saved rim
height takes precedence over the grade behind it. Nearby land pins can supply
evidence when the rim itself is unpinned. Neither changes the slope.
Where open river artwork replaces the narrow edge strip, an exact alternating
shelf-backed east bank can fit from directly authored water contacts. The
matching turn can keep visible east-facing toes at the water base without
transferring that base to the diagonal face.
Ledged river bends can fit from their water contacts when the matching
ledge, staggered diagonal feet, and side-splice artwork identify the wall.
The ledge and side shelf identify the assembly but do not supply heights;
the straight and diagonal faces each take their datum from water.
The overworld wall-plane rule starts a dry foot at its verified ground height.
The flagged Light World island is the reference for lower-side water entry.
In both worlds the waterline stays at the water base, and the first exposed
wall starts at +0 for south, east and west; +8 for southeast and southwest;
and +16 for north, northeast and northwest. These are entry rises only. Uphill steps
on cardinal faces rise 8 for south and 16 for north,
east, and west. On a diagonal face, each uphill axis contributes 8 for southeast
and southwest or 16 for northeast and northwest: a diagonal uphill step adds
both contributions, while a contour step adds zero. Both previews use the
same slope calculation. Artwork and flips still
identify feet, clipped faces, and shelf contacts: direction alone does not
tell which tile meets the ground or whether the plateau is a separate tier.

Saved offsets incompatible with the generic slope remain intact and are
reported as disagreements, rather than selecting an older slope. The
Directional walk applies the same facing-based entry rise on the lower-side water
crossing; its existing weighted traversal still applies on other edges.

On the staggered south-facing diagonal, the waterline step and three more
cardinal steps put the cap 32 above water. The inner shelf is another step inland; the outer rim at
the clipped end can follow its own grade without blocking the wall fit.
The short west-facing shoreline uses mirrored foot and body artwork with a
dedicated crest. Its foot shares the water base, then rises 16 per tile to the
crest. It fits from either the water or the verified land contact; saved
heights that disagree with the profile remain conflicts.
For a dry side bank whose terminal crest is vertically flipped, an explicit
crest pin and independent foot contact can fit the same 16-unit side profile;
a matching pinned shelf can bridge the crest to inland floor. The isolated fit
does not block or donate heights to a neighboring diagonal face.
At a clipped north return, a straight foot can use its directly pinned dry
floor when the adjoining pinned shelf and diagonal artwork agree. It does not
assign or infer the unverified north-wall body.
For a freestanding mound with matching mirrored north returns and paired dry
side banks, the outer feet meet their independently reached, agreeing floor.
The matched cardinal side cross-sections rise 16 per tile from that foot;
unverified inner artwork and adjoining returns are not projected. Conflicting
foot or side pins, or differing floor contacts, reject the complete fit.
When a submerged toe is replaced by water artwork, matching alternating
body, crest and inland-shelf rows identify the same 16-unit profile. The
water contact anchors it; the adjacent shelf and floor meet the crest.
The shorter north shoreline has two wall rows. The foot is 16 above water,
the cap and its grass trim are 32 above it. The matching northwest
and northeast returns use the same tiers and fit through their own water and
plateau contacts, not through the adjoining straight wall. The matched shelf
pieces on these short straight and diagonal runs share the crest's placement
base and retain their own pixel relief. Shelf artwork alone cannot establish
the wall datum.
The taller four-row diagonal variant instead meets the plateau at the cap
base, 64 above water.
Verified south shorelines use a different foot from the dry south wall, with
bases `0, 8, 16, 24, 32` relative to water. Matching southwest and southeast
faces fit separately from the same water or upper plateau, with a cap 32 units
above water. The fit checks the placed artwork and flips;
where a diagonal meets the straight wall it checks the neighboring artwork
without using the neighboring wall as a height source. Conflicting authored
profiles retain the generic-walk fallback.
Tall southwest banks can repeat the diagonal tiers beyond the usual grass
rim. Alternating water-edge rows and a matching staggered cap identify this
shape; the normal southwest pitch applies from the verified water contact,
without using the adjoining cardinal wall as a height reference.
On the verified south-bank turn, ordinary plateau or the matching lip artwork
can complete the wall pattern. The lip is not a height reference: the diagonal
foot at the upper turn uses the water immediately below it.
At a staggered ledge, the matching outer trim and grass edge can share the
verified crest's base. The walk can start from that grass contact rather than
carrying a wall step across it. An unverified outer shelf keeps its own tier.
On a full diagonal with the same grass-backed trim, the inner lip, outer
trim and adjacent grass share the crest base. At a verified side splice,
plain grass can replace the grass-edge tile. Authored shelf tiers take precedence.
When a straight ledged bank clips a diagonal return, the surviving alternating
rows still fit from the diagonal water contact. Straight trim and its matching
grass edge share the straight crest's base when their pins agree.
If the viewport cuts off the crest or its land contact, a matching water/foot
pair and the visible body rows can still fit. A foot-only crop needs an
adjacent matching pair; cropped runs do not propose a plateau height.
On large calculation areas, a connected river or plateau can contain several
authored levels. A verified shoreline contact uses the nearest pins within four
same-surface steps when the component has mixed heights. Conflicting local pins
still cause fallback. An independently supported water contact can fit the wall
without assigning its height to a mixed inland region with no nearby reference.
The verified floor tile directly against a fitted crest can still join it when
the inland region is mixed. This local fit stops at the contact and preserves
authored heights and disagreeing proposals.
Verified dry east/west runs and straight and diagonal north banks can also fit
from their own support contacts. A dry foot uses the floor (or verified shelf)
base, not an additional entry step. A multi-level floor is not flattened to
fit the wall: when a whole face disagrees, complete sections with explicit,
consistent foot heights can still fit. Other sections retain their fallback.

The published Light World `.north-wall-ramps` layer stores ramp controls
separately from ordinary placement offsets. The normal map labels for a
three-row wall show foot / midpoint / crest (`0 / 32 / 64` relative to the
foot). Both ground-anchored previews use the guarded physical bases
(`0 / 21⅓ / 42⅔`) and step onto the crest floor at `64`. A recognized two-row
wall uses `0 / 16` with a final step to the crest floor at `32`. Placement
details show the physical bases and spans. The runtime uses exact thirds for
the stretched bases and adds one third of the original north ramp, leaving
other local height detail and normals untouched.
The layer is bound to the ROM, placed tile hash, flip, and original authored
scalar. Later edits at a placement take precedence. Directional walk and its
saved results remain independent; recalculation does not republish
this layer.
Regenerate from a fresh full-world editor snapshot with
`alttp_publish_north_wall_ramps.py SNAPSHOT --output CANDIDATE`, and review
conflict counts before replacing the published sidecar.
A clipped north turn can use a verified floor edge beyond its shelf, without
borrowing the adjoining wall height. An exact platform edge along a side run
can use the floor at either end when the evidence agrees, without changing the
platform. Opposing side crests at the same height can join the verified plateau
row between them without leveling the wider terrain.
The three-row straight north bank with an immediate plateau can use visible
grass beside foliage-covered columns. The crest and plateau meet at the same
base; the foliage and the adjoining diagonal wall do not supply a datum.
A three-row end facing a raised strip uses the strip's own floor contact and
the normal 16-unit steps; its cap is already level with the plateau. These
ends are excluded from stretched-ramp publication. Their clipped diagonal
returns use the outer ground beyond the shelf, not the straight wall's base.
Verified south doorway jambs and their flanking wall feet use the dry entrance
floor. An inset opening with a verified threshold, lintel, and upper bank
also fits the jamb and lintel at 8 units per row. A matching mirrored opening
can join a taller repeating wall even when the uppermost body row has no
separate cap tile. The lower floor anchors the fit; the upper boundary is
only a shape check, and the opening itself stays untouched.
A south bank interrupted by a terrace uses the terrace floor at
its foot, including at the mirrored turns where floor trim replaces the
lower wall tier.
An arbitrary obstacle is not a datum. The outdoor shelf is only accepted in
a matching bank assembly, with either an explicit shelf height or the exact
outer floor edge as support. If those references disagree, the preview does
not replace the saved height.
For stacked dry side banks and straight north banks with a verified short
crest contact, a solved crest can anchor a second bank's foot through the
intervening dry terrace. This is a single retry for faces
without a datum; it does not cross walls or obstacles, replace an independent
ground height, or propagate beyond the second bank. A verified full-height
diagonal return can also supply the datum for a continuous map-edge terrace
when its floor evidence agrees. A second shelf-backed diagonal can then fit
from that floor, including visible wall tiers whose cap or landing falls
outside the view. Matching shelf trim shares the toe's base; it does not
establish the terrace height.
Full-height dry north diagonals with five wall tiles rise in four 16-unit
steps from foot to plateau. Their shelf artwork can alternate independently
of the wall's facing. A matching full-height return can also use verified
untrimmed floor beside the shelf or directly at the foot. At the north
splice, the next diagonal cap verifies the interrupted artwork, but the
visible diagonal prefix still takes its height from its own ground contact.
Where two full-height diagonal returns enclose a shelf-backed straight recess,
their clipped diagonal tiers still follow the 16-unit plane. The surviving
straight end caps fit one nominal step below the landing, from their own floor
edge. The intact middle columns keep nominal tile bases in the preview but
meet the same full-height landing; the published ramp owns the local stretch.
At a verified clipped end, the published inner body and cap continue the
adjacent stretched column. The outer cap uses its unstretched base one step
below the landing, but its control height still shows the crest. Review these
candidate rows before merging them into the published sidecar.
For inspection, enable **Show north-wall tile bases** under **Height controls**.
This browser-local setting switches the labels to physical bases without
changing traversal or the mismatch check.
The reverse taper can instead leave the foot and a north-facing middle splice,
then just the foot. Publish those surviving rows at their original ramp tiers
only where the matching diagonal return, continuous lower shelf and verified
landing agree. The diagonal tiles are not part of the published ramp.
Short two-row banks can also have a lone north-facing cap beside a complete
column. Publish it only when the mirrored diagonal artwork occupies the
missing foot and the two landing contacts agree with the complete column's
32-unit rise. The cap keeps its nominal 16-unit span. Neither rule publishes
a diagonal tile or replaces an authored offset on a clipped end.
Short dry north returns with the matching foot, body, cap, and floor edge
rise `0 → 16 → 32` relative to the lower floor. When a straight run replaces
the diagonal foot, its visible floor edge supplies the datum for the surviving
diagonal tiles. The offset straight cap fits separately from a neighboring
straight run, not from the diagonal.
At a stepped rim, a verified diagonal body can sit one row inland of its
foot rather than one column inland. Both displacements rise 16; the straight
bank verifies the turn's shape but does not supply its height.
On dry south diagonals, the matching body, cap, and floor border can establish
the crest join without a separately fitted plateau. The cap rises one step
from the fitted body, and the floor border can seed the second walk if it
agrees with authored heights and other contact proposals.
The same join applies where the diagonal shoreline rim artwork is placed
against a verified dry wall body; the artwork alone does not identify water.
At verified turns, a clipped run can use an agreeing
neighbor on the same face; fitted heights do not cross into the adjoining
cardinal or diagonal wall. Authored offsets are not removed by the preview.
Faces without a usable contact or with disagreeing constraints keep the
generic ground-anchored walk and its traversal arrows, with a fallback reason
shown in placement details. Unrelated tiles also retain that generic result;
the preview does not transfer fitted heights into crest, turn, or cave tiles.

**Directional walk** (`diagonal-propagation-v37-3`) uses paths crossing explicit diagonal faces.
Cardinal and diagonal walls apply **one signed contribution**: 2× the saved
weight in both worlds. Climbing adds the destination wall's
contribution on entry; descending subtracts the source wall's on exit. Saved
weights, authored overrides (including the Castle and Kakariko exceptions),
and the entered reference height are not multiplied. Doors and doorways
participate as cardinal walls, including placement flips, no perpendicular
launches, and cardinal/diagonal boundary stops. Overworld doorways that face
south, east, or west after flips use the wall-plane rise (8, 16, or 16 per
uphill tile) instead of their saved tile weights. North-facing doorways and
doors retain their weighted behavior.
They expose exactly one N/E/S/W facing in the editor (no diagonals or multiple
selection). Changing/saving either role requires that facing. Older entries with
no facing remain loaded and retained, including their masks/support/geometry;
they block height propagation as unresolved rather than being guessed or deleted.
Doorway facing is independent of its existing floor-support direction.
From floor, descending entry leaves the first wall at the floor height;
the final wall's subtraction happens on exit onto floor. Traversal
stops each candidate before crossing directly between a cardinal-facing wall and
a diagonal-facing wall (in either direction). This boundary rule applies to all
four logical headings and wall corners too; it does not block floor entry/exit
or same-type wall crossings. No height or arrival arrow is assigned by a blocked
step; the source tile records a cardinal/diagonal boundary stop. Independent
arrivals and sibling candidates can still proceed. **Eastward target selection**
branches to NE (+1,−1) for a SW/NE-facing wall and SE (+1,+1) for a NW/SE-facing
wall, **plus directly E (+1,0) unless both source and target are diagonal walls**.
Westward checks reciprocally branch to NW (−1,−1) for a SE/NW-facing wall and
SW (−1,+1) for a NE/SW-facing wall, plus directly W unless both tiles are diagonal.
Diagonal-to-diagonal horizontal traversal must move diagonally, never laterally.
Direct-E/W entry from ground/cardinal walls and exit onto non-diagonal tiles remain
allowed. If lateral travel is blocked and no diagonal branch matches, that path
stops; selecting its tile reports the specific blocked-continuation reason.
This applies on floor/cardinal tiles as
well as diagonals, and checks placement-flipped facings. Each matching branch
continues independently; a blocked/conflicting branch does not stop its siblings.
A breadth-first directional worklist expands outward from the reference, retaining
the deterministic first-arrival height. References initially launch N, S, E, W;
eastward candidate order is NE, SE, E; westward is NW, SW, W.
Each coordinate/heading is scheduled at most
once (at most four states per visible cell), avoiding exponential re-traversal
or recursive call-stack growth.
Direct E/W is used regardless of the current tile's facing, subject to the lateral
restriction above. Height changes use the logical traversal axis and the flipped
facing, not the geometric diagonal step's dot product.
Selection never skips a candidate merely because it is assigned or conflicted.
Out-of-bounds candidates are ignored, never wrapped to another row. This change
uses reciprocal destination checks in both horizontal directions; vertical target
selection remains source-facing as before. For northward traversal,
NW/SE faces step NW (−1,−1); NE/SW faces step NE (+1,−1). Eastward west-facing
diagonals rise and east-facing diagonals fall; northward south-facing diagonals
rise and north-facing diagonals fall, each by one weight. All use flipped facings.
North/south paths follow the current diagonal tile's crossing heading;
once on a non-diagonal tile those paths resume their original axis on the new
row/column. Climbing facings: N travel on S-facing walls, S on N-facing walls,
E on W-facing walls, W on E-facing walls; opposite facings descend. For each
step, add the destination's positive signed contribution and the source's negative
signed contribution. Evaluate endpoints independently, including facing transitions;
there is no mutable pending-weight state. Reversing the same edge negates its
height change. A 1/2/1 north-wall sequence between floor heights 0 and 4 therefore
has heights `[0,1,3,4,4]` whether crossed southward or northward from those references.
Different movement routes can still disagree. There is no automatic north-wall
2× multiplier; any larger magnitude comes from the authored saved weight.
Horizontal candidates depend on the destination facing, not assignment state;
conflicting branches still stop without overwriting an existing height.
There are no skipped diagonals, terminal overrides or hidden out-of-bounds reads.
The manual reference supplies an arbitrary height origin, not a physically solved
terrain level. A reached horizontal traversal offers north/south traversals if
the immediately above/below neighbor is unassigned; a reached vertical traversal
offers west/east traversals toward unassigned left/right neighbors. This applies
to westward/southward paths too. The new traversals start at the reached coordinate
and use the normal crossing rules, rather than directly assigning the neighbor
the same height. Travel parallel to cardinal wall faces is **straight-only**:
E/W on N/S-facing walls suppresses both perpendicular launches and diagonal
destination checks; N/S on E/W-facing walls suppresses perpendicular launches.
This is determined from semantic facing, including zero-weight walls, not from
whether a height delta happens to be zero. It applies to walls/corners whose
normals are exclusively on that cardinal axis, not mixed-axis corners or floors.
No wall or wall corner launches perpendicular traversals, including cross-wall
cardinal travel and mixed-axis corners. A crossing keeps its originating heading
through intermediate walls, then resumes perpendicular propagation on reaching a
non-wall tile. This prevents southward entry onto a north-facing wall from
launching west/east along its raised surface (and applies in all four directions).
Existing same-heading crossing candidates and height contributions are
unchanged. Accepted continuation is enqueued before its perpendiculars.
Queued heading states are deduplicated even before processing. More paths can
now compete, so heights may change from the former vertical-first sweep; raw
disagreements remain orange and are not reconciled. Paths stop at
the viewport boundary, unresolved sources/roles/wall facings, ambiguous multiple
diagonal facings, a repeated coordinate/traversal-direction state, or conflicting
arrivals. An already assigned tile with an agreeing height can continue in a new
logical traversal direction (N/S/E/W, retaining that axis through diagonal detours).
An arrival disagreeing by more than 1e-9 flags that tile as a conflict and stops
that path without replacing its height. Agreement retains the existing value,
not the incoming floating-point approximation. Unvisited
tiles remain NaN with an explicit assignment mask; no horizontal/vertical fallback
fills them. The manually pinned reference remains set even if its metadata is unknown.
Selecting a tile reports processed traversal directions and recorded stop reasons:
view boundary, direction already processed, unresolved metadata, or conflicting
height. Several reasons can coexist. An unset tile with no recorded stop was not
reached; that does not imply a metadata defect at that tile itself.
Traversal is **path-dependent**: changing reference placement/column can change
the field, not just its offset. There is **no smoothing,
fitting, reconciliation, clamping or plateau/sand repair**. Raw negative values
and discontinuities are intentional inspection output. Multiple normals cancel
by sum-sign, and artwork reuse/context-dependent roles are unresolved limitations.
Unknown roles/sources/facings are counted and block propagation, not treated as
validated zero-height surfaces. Known nonwall roles retain zero contribution.
Dark World uses its own placements/flips and explicit reference, never Light World
anchor coordinates. The pure worker retains an explicit `legacy-sand` mode for
the original reference preset (Light World only, original sand rows492–511 in the
southwest); it is not the editor's default or an implicit fallback.

Recalculation snapshots saved semantic annotations/weights and runs in a local
Web Worker; navigation and editing remain responsive. Edits immediately mark an
existing result **STALE**. Pan/zoom/resize marks stale only if the snapped bounds
change; repeated redraws do not. Changes during a calculation discard its result;
external revisions are checked before accepting it. Recalculate after edits.
No experiment directories, external libraries or CDNs are production dependencies.

Focused regressions (temporary profiles/sidecars only):

```sh
python3 -B -m unittest discover -s remaster/tools/ALttP -p 'test_alttp_tile_*.py'
```

Keep local profile backups out of Git; the canonical profile is versioned already.
Historical snapshots removed during cleanup remain available with `git show`:

```sh
git show e99b2841:Profiles/ALttP/alttp-profile_backup8.toml > build/alttp-profile-backup8.toml
git show e99b2841:Profiles/ALttP/alttp-profile.toml > build/alttp-profile-backup9.toml
git show 15f012b4:Profiles/ALttP/alttp-profile.toml > build/alttp-profile-pre-artwork-emission.toml
```

Backups 9 and 10 were identical. The emission migration tool and its tests are
still supported; its `.toml.bak` safety snapshots are local-only.

Standalone C++ tests and audit tools are not app build inputs. Keep assertion-bearing
regressions and shared replay/corpus harnesses even when they are outside the curated
`remaster/tools/run_remaster_tests.py` suite. One-off hardcoded diagnostic dumpers can be
retired without deleting their historical reports. For profile canonical round-trip
checks, use `alttp_profile_validate.cpp` rather than a separate diagonal checker.

`dungeon_static_assembly.h` is offline declaration/effect research shared by
`alttp_static_assembly_inventory.cpp` and its ROM regressions. It is deliberately
not included by the live frame/runtime headers and cannot authorize geometry.

For assembled NPC poses, facing/animation browsing, canonical tile editing and
image-derived default normals/heights, see [NPC-WORKBENCH.md](NPC-WORKBENCH.md).

Historical notes and generated reports may refer to the former `remaster/tools/alttp…`
paths. Use `remaster/tools/ALttP/alttp…` for those files now. Python module names remain
unchanged; their sibling imports resolve when scripts are run directly.
# Explicit boundary gradients

Height calculation also runs a second, up-to-four-pass nearby-wall fill after the
directional wavefront. Only unassigned resolved walls without authored scalar
offsets or existing conflicts qualify. Diagonal walls inspect one and two steps
along their two ground-parallel tangent directions, using placement-flipped normals:
SE/NW-facing walls check NE/SW, and NE/SW-facing walls check NW/SE. They never
search up/down the wall. Cardinal faces inspect one and two steps along
their tangent axis (E/W for N/S faces, N/S for E/W faces). An intervening different
ID does not block the two-step check, allowing alternating artwork patterns.
Donors must have the exact same placement tile ID, valid metadata,
and an authored scalar or conflict-free calculated height within calculation
bounds. Agreeing donors supply the height; disagreements leave it missing and
are counted separately. Each pass snapshots donor availability, so newly filled
tiles may donate starting on the next pass, never during the same scan. Stop after
four passes or the first pass with no new fills. This does not restart traversal. Results stay
calculated, not baked; status and placement diagnostics identify phase-two copies.
This is an editor inference rule, not validated runtime geometry.

The selected tile’s right-hand detail panel shows a two-row grid of **Art,
Height, Normal, Emission, and Occlusion** previews. A world map click previews
the exact placed tile ID and its selected height/normal context or flip variant,
even when the semantic edit target is a related tile ID. The preview dropdown
can inspect other named contexts without assigning them. Related IDs with
authored layers are linked separately, never used as a fallback. The previews
exclude placement offsets and calculated geometry.
Missing layers are checkered and labeled **Not authored**. Height uses tile-local
min/max grayscale with the numeric range shown; normals use encoded RGB and
occlusion uses raw grayscale. Artwork-colored emission displays grayscale
intensity because the atlas has no live CGRAM palette; explicit emission uses
its authored color multiplied by intensity. Previews are read-only.

Per-pixel placement terrain is also visible in the world editor: **Heights** labels
show blue integer `min-max` ranges (scalar base included), and **Heightmap (raw)**
renders the actual 8×8 field without averaging it or requiring a calculation.
Scalar traversal uses only the per-tile base: an authored scalar offset when
reached, otherwise the calculated height. Uniform and nonuniform pixel arrays
are independent additive detail; neither changes nor blocks scalar traversal.
Labels and pixel shading add detail to that base (display-default zero when no
numeric base is available). Displaying detail does not establish traversal
coverage or seed unreachable tiles. Bake, Adjust and gradients write only bases,
preserving pixel detail without subtracting or averaging it. To discard detail, select locations and
click **Remove per-pixel heights** beside **Remove offset**, then confirm. This
removes only the selected BG2 terrain `height_offset` arrays in the current world,
including uniform arrays. Scalar offsets, per-pixel normals, shared asset geometry,
other locations and the other world remain unchanged. Recalculate afterward.
If height removal leaves a terrain record with only world/background/coordinates,
the empty record is removed too, since the native profile loader rejects it.
Normal-only terrain records remain intact. Native apps built before water semantic
support must be rebuilt to load `tile_semantic_water`; do not strip water annotations
to work around an outdated app.

Per-pixel overworld height offsets must be stored as integers. Normal editor
reads and saves validate them without rounding or rewriting terrain arrays.
The existing profile was migrated once. For a separate legacy profile only,
run `python3 -B remaster/tools/ALttP/alttp_tile_height_offsets.py --round-profile PATH`
explicitly to round pixels to the nearest integer (halves away from zero).
That migration preserves scalar offsets, normals, and unrelated authored data;
it is never part of an ordinary save.

In the world editor, expand **Author gradient between two boundaries**:

1. Select the tiles along one boundary; click **Capture selection as A**.
2. Select the other boundary; click **Capture selection as B**.
3. Enter their absolute traversal heights (for example **48** and **32**).
4. Optionally select a target region and enable **Fill current selection only**.
5. Click **Preview gradient**, inspect the purple cells/height labels, then
   **Save preview** and confirm. Recalculate afterward to inspect arrivals.

The tool interpolates by Euclidean distance to the captured tile samples and
rounds to integer heights. It clips between the boundary shapes row by row for
left/right boundaries, or column by column for upper/lower boundaries, inferring
orientation from the boundary centers. Bends are preserved rather than bridged
by a convex hull. Missing scanlines between samples are linearly interpolated;
unequal spans close with straight end caps connecting corresponding low/high
scanline endpoints. This fills the end wedges up to both lines' ends, without
extending beyond the caps or replacing bent boundaries with a convex hull.
Selected boundary tiles are included. Thick boundaries use their inward
edges for interior clipping. A target selection can further restrict the fill,
but cannot extend it outside the boundaries. Complex looping or crossing shapes
should be split into simpler boundary pairs. This is
explicit surface authoring, not automatic conflict reconciliation or traversal
coverage. Saving overwrites existing scalar offsets in the previewed area,
including boundary values. Previewing is read-only even when every target already
has an offset. The preview and confirmation report the overwrite count. Pixel terrain
does not restrict previews or change the scalar values saved.
No shared artwork semantics, weights, or per-pixel fields change. Capture/preview
state is temporary and is not restored on refresh. Clear/cancel never writes.
