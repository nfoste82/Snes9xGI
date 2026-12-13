# room060 transition diagnosis (2026-10-03)

## ROM-template continuation implemented (supersedes the blocker below)

The source data is available: supported ROM predefined table `$80:9B52`
(file offset0x1b52),6438 words; reference handler01/02 emits2x4 columns,
handler61/62 emits4x2 rows. Verified exact final word sequences identify the
three face rows/columns independently of overwritten floor trim. Recognition
requires authored relief and classified wall seeds, rejects explicit non-wall
roles, and never uses normals as classification. A bounded three-cell intact
column between two wall endpoints handles decorated end columns. All four
directional templates include their actual flip bits; no hash-wide reclassification.

Live gfx adapter now supplies this ROM table after its existing fingerprint gate.
Optional portable `--rom` input is SHA256-pinned by replay/fixture scripts and
independently by validator. Old adapters/captures without the pointer retain
conservative previous behavior. No ALTPDI1/frame format change. New captures add
optional `ALTPDT1` `.dungeon-templates.bin` (table only, no graphics); replay
checks it against the pinned ROM when present. Cache key and fast cache track
template input availability. Runtime records template offsets in structural
placements. Validator independently repeats final-word recognition from the ROM,
not the runtime's assertion, and rejects forged/overwritten template members.

Confirmed upper chain at44,4..6, writer1, with all local arrays unchanged:

|cell|authored row span|old visible base|new visible base|new effective span|
|---|---|---|---|---|
|44,6|7..0|50|50|57..50|
|44,5|39..32|unresolved assembly/fallback only|26|65..58|
|44,4|47..40|no upper structural base (lower candidate-48)|26|73..66|

This is50 ->57 ->58 ->65 ->66 ->73 continuity, NOT adding50 to every profile.
Lower-plane structural values survive separately. Further upper side chains
gain anchors through these assemblies and tangent seams.

Additional concrete cause: writer50 is subtype0 handler**2f**, Rail Wall,
NOT handler47's similarly shaped unused waterfall. The reference switch at
dungeon.c625..642 writes a complete start/middle/end run over its repeated trim
row. Exact060 words match source0x688: face8846,8850,8868...,8851,c846 over
8e2 trim. Recognition requires the entire14..29-cell run and trim, not a guessed
rectangle. The trim is structural support relief, not another floor plane or wall
step. It receives same-plane support base through explicit trim connectivity;
the face solves from that base and keeps its slope. One-cell fallback must NOT
erase this already-plane-specific attachment. Validator independently recognizes
the run and checks every trim base against unanimous reachable same-plane contacts.

At `(43,15)` old structural planes[unknown,unknown] ->[42,-8]; visible base42,
local0..7 produces42..49. `(43,16)` old[unknown,unknown] ->[50,0], retaining
authored trim relief. Floor `(43,17)` remains plane0 base50; no phantom lower
floor is created there. Side chain `(41,8..14)` old[unknown,-8] ->[42,-8],
so the previously lower-only visible wall now selects the upper structure while
preserving plane1's signed descent. Handler08/09 source explicitly writes BOTH
BG maps; the corrected rail path supplies its upper structural attachment, not
a universal50 or assumption that a pit contains a second lower floor.

Correction to the investigation commentary: “unused waterfall” applies to
handler47, not writer50's handler2f. The source switch was checked directly
before implementing the rail rule. `(59,5)` still lacks a compatible solved
plane0 seam despite its bounded template recognition; it is not counted as
fixed by a nearby floor. The full `(44,4..6)` chain has a synthetic complete-
coordinate frame-application regression proving26/26/50 are applied once and
authored slopes are not replaced; this is not003 viewport comparison.

Final complete-room v2 + ALTPHM3 after both implementations:

|room|support|planes|solved/unknown walls before -> after|conflict records|exit|
|---|---|---|---|---|---|
|055|439/439|439,0|986/232 ->1486/20|0|1|
|060|711/711|437,274|367/122 ->858/12|1|1|
|061|1570/1570|1570,0|662/88 ->844/44|0|1|

Denominators increase as previously unclassified template members are included;
counts are not just reassignment of the old wall set. Missing supports0 each.
No geometric equality/component issues remain in060; residual structure conflict
record remains explicit.12 unknown060 walls: eight921eab... perimeter end cells,
54,26 and54,40 b487... corner members (handlers0e/0f),60,42 end and57,43 corner.
They require their own corner/overlay template contacts, not nearest-floor fill.
All rooms still exit1, NOT approved. Same artifact paths below now contain final
ROM-backed outputs; `template-comparison.json` tracks before stored planes and
final replay plus checked writer inventory. Packet parity remains unavailable.

Regression commands: direct `c++ -std=c++17 -O2` builds/runs for
`dungeon_template_wall_test.cpp`, geometry/mixed-floor/signed-pit tests and
`alttp_room060_live003_regression.cpp CAPTURE ROM`;15 Python validator/compiler
tests (`PYTHONPATH=tools python3 -B -m unittest ...`); exact061003 capture
mixed-only test WITH ROM input retains foot24..24 and147 slope pixels,
512KiB stack. `git diff --check` passes. Root profile/local arrays never edited.
Parent owns app builds and matching fresh visual review. Next structural work is
the enumerated corner/end assemblies, not another blanket offset.

## Exact live003 follow-up: reviewable but incomplete

Replayed exact003 profile snapshot and complete ALTPDI1 inputs. Supported ROM,
room060/previous061, settled submodule0, collision0, plane0, Link304,3278,
final scroll256,3172, graphics16384, rise50, one stair46,42/south-high/changing
plane. WRAM/PPU mismatch0. Before changes, **every stored plane base matches
fresh replay**, including367 solved/122 unknown walls. This is not the earlier
missing-stair or stale-cache bug. Complete BG2 words also match pinned reference
provenance, allowing a writer inventory comparison (not a live writer trace).

Confirmed fix: collision-solid `dungeon_floor` pattern usages were treated as
isolated supporting plateaus. Exclude only those solid usages from structural
floor nodes per gameplay plane, retaining explicit `wall_tops` and all authored
arrays. Exact003 has912 changed coordinate records: unsupported pattern bases
become unknown on the excluded plane; all required support and wall counts are
unchanged. `(44,3)` changes planes[0,0] ->[unknown,unknown]. This removes the
isolated-flat negative-base component issue; it does NOT repair wall ownership.

Representative chains (stored and replayed wall bases agree):

* Upper north `(44,6)` writer1, local rows7..0, visible base50 remains solved.
  `(44,5)` same writer, `1d1d21bba4282b17` rows39..32 is **unclassified**;
  `(44,4)` `62112d6380887711` rows47..40 stays structurally unknown on plane0.
  On plane1 its base-48 persists even after removing the solid pattern node:
  it is attached laterally to an established support graph. Thus the solid cap
  was not its sole cause; changing it to an arbitrary upper offset is unjustified.
  The writer1 handler01 emits2x4 wall template pieces, but runtime receives no
  writer/template ownership. Height/normal similarity cannot supply that input.
* Lower `(41,7..9)` writer33 has plane1 base-8; east-facing authored7..0
  yields effective-1..-8. It is **assigned**, not missing. Whether this BG2
  face belongs to that lower support still needs plane/assembly ownership.
* Upper/lower south `(41,42..45)` writers37/39 retain independent structural
  bases42/-8; east-facing relief7..0 composes to49..42/-1..-8. Do not flatten
  that ramp to50 or merge the actor support planes.
* `(59,6..9)` is correctly based50 on the visible upper structure. The further
  north `(59,5)` unclassified middle prevents propagation to `(59,4)` upper cap.

Packet parity blocker: the003 sidecars describe the final animation frame,
not necessarily the retained first packet. No Y origin0..511 at supplied X256
matches **all** main/sub BG2 identities and canonical pixels. Final-scroll
sampling disagrees at screen0,0 (tilePixel56 vs32). Do not produce claimed
before/after screen heights by reapplying that final camera to this packet.
The regression explicitly detects this limitation rather than approving a crop.

Complete-room validation v2 + ALTPHM3, immutable exact003 profile snapshot:

|room|support|planes|solved/unknown walls|conflict records before -> after|exit|
|---|---|---|---|---|---|
|055|439/439|439,0|986/232|1 -> 1|1|
|060|711/711|437,274|367/122|2 -> 1|1|
|061|1570/1570|1570,0|662/88|1 -> 0|1|

All required missing support counts0. All rooms remain incomplete because of
unknown walls and remaining audit issues. Full JSON effective-placement lists,
floor bases/local sources, fallback ramps/directions, plane denominators and
compiled-map checks are in
`/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/room060-live003/`
as `room-055-validation-v2.json`, `room-060-validation-v2.json`,
`room-061-validation-v2.json`, matching SVGs/runtime JSON/ALTPHM3 `.bin`, and
`fixture-input-manifest.json`. `comparison.json` preserves before; after is
`comparison-after.json`. `live-runtime.json` is final-sidecar solver-only scope
1581/3628, not the verified doorway denominator437/274.

Portable geometry, mixed-floor, signed-pit, exact003 diagnostic regression and
14 validator/compiler tests pass. Preserved061003 mixed-floor capture test:
105 foot pixels20 ->24, below-floor105 ->0,147 slope pixels unchanged;
512KiB stack passes. `git diff --check` passes. No root profile, local normals,
local heights, cap seam, app build or commit changed. Parent owns Debug/Release.
Next smallest engineering action: supply verified reusable handler/template
ownership to runtime and validator for the unclassified wall middle placements;
then solve their full seams. Pause/single-frame capture is needed to eliminate
the packet/final-sidecar temporal mismatch, but is not a room approval handoff.

## Signed downward-wall follow-up

User steering establishes that a supported platform can descend into a bottomless
pit: authored decreasing wall heights do not require a second reachable floor.
Existing bidirectional full-seam gradient and tangent constraints were already
consistent in the 194-node group; byte representation rejected its 80 negative
bases. Runtime now accepts those bases when the graph has established support.
The 1024-node isolated-flat graph still reports 104 unsupported negative nodes;
its collidable cap is not promoted to a ground anchor. No new floor plane, room
rectangle, profile array change, nearby-floor fill, or authored gradient repair.

Representation: int32 instance offsets and room maps, bounded bases -32767..32767;
255 remains reserved unknown for legacy API compatibility. Effective height is
signed base plus unchanged byte local relief. Frame26 serializes little-endian
signed32 offsets; frame1..25 retain their old decode. ALTPHM3 stores three
little-endian signed32 4096-cell arrays (visible, plane0, plane1), header as v2,
unknown255. ALTPHM1/2 still load; compiler retains v2 for byte-range reports.
Metal height upload is RG32Float v2 (signed height/255, known0/1), synchronized
with shader/debug decode and `height-rg32float-v2.bin` benchmark snapshots.
Mesh/GPU patch struct layouts are unchanged; their existing float Z survives.
Scene Controls accepts negative min/max; choose e.g. -32..0 to inspect descent.
Floor datum remains0, without rendering-origin bias. Unknown is still unknown,
not a clipped zero. Placement-local grounded clamps stay bytes; a clamp that
cannot fit remains explicitly unresolved rather than wrapping.

Pinned complete-room v2 + ALTPHM3 gates:

|room|support|planes|solved/unknown walls|conflict records|exit|
|---|---|---|---|---|---|
|055|439/439|439,0|986/232|1|1|
|060|711/711|437,274|367/122|2|1|
|061|1570/1570|1570,0|662/88|1|1|

Missing required supports0 each. Room060 gains24 visible walls; all80 previously
rejected negative nodes survive independently (visible selection can pick the
other solved plane). Remaining isolated-cap and fallback/attachment conflicts
are not hidden. Compiled-map disagreements remain explicit, including missing
plane fallback cells; none of these rooms is approved. Reports/artifacts are in
the preapproved temporary `signed-height-review/` directory. Profile is an
immutable copy of exact live002 serialized snapshot, not a new candidate.

Exact live002 comparison: 43162 visible BG2 identities/origins match; tracked
corrected heights remain50,50,50,54,57,52. Solver-only denominator1581,3628 has
zero missing; overlap2814 is diagnostic, NOT verified doorway bridge coverage.
Existing061003 mixed-floor regression remains24..24 with147 slope pixels retained.
Portable signed pit regression covers four flips, downward chain, tangent without
direct floor, isolated unknown, no phantom plane, signed CPU/GPU value, frame26
roundtrip/frame25 decode and ALTPHM3 C++ read. Python validator/compiler14 tests
pass. Geometry/mixed/disconnected/stair/cache tests pass. Debug/Release complete060
512/544KiB stack tests pass. Broad remaster smoke reaches its pre-existing root
profile group-count assertion (`assetGroups.size()==11`), after schema tests pass;
root was not changed to satisfy it. No macOS app/GPU build, interactive review,
root/backups edit or commit. Verdict: reviewable but incomplete. Next: reconstruct
remaining cap/face ownership; parent build and fresh matched gameplay review are
still required, but only a zero complete-room gate permits approval/capture handoff.

## Fresh live002: reproduced cause and correction

### Disconnected floors without stairs

Runtime now inventories candidate supporting floor usages independently from
height solving. BG2 and BG1 are decoded with their own graphics bases. Require
classified authored-zero floor metadata over an entire16x16 legal collision
body; lower candidates additionally require distinct BG usage or collision
usage. Identical duplicated maps/planes, isolated00 bytes and wall art do not
prove another floor. This is conservative candidate evidence, not an observed
movement seed or a claim that every BG layer has a gameplay elevation.

New outputs: `candidate_floor_cells`, `unobserved_floor_cells`,
`disconnected_plane_candidates`, `plane_relationship_unresolved`. Without stairs,
two candidate planes are explicitly detected even when Link enters on only one
plane. The other remains unknown255/unobserved; it is not flooded or normalized
to a second0, and configured rise50 is NOT a disconnected-plane constraint.
The observed graph's approved relative-zero convention remains relative only;
it cannot establish equal absolute heights across these disconnected planes.
Numeric separation still requires an authored assembly path, signed transition,
or accepted independent anchor. Header collision modes1..4 require their moving/
double-layer rules before this static mode0 solver may accept movement; BG1 use
alone is not a license to bypass that gate.

Portable test `dungeon_disconnected_plane_test.cpp` covers overlapping and
disjoint floor bodies with zero stairs, either-plane entry, BG1 wall exclusion,
duplicate-map exclusion, collision-distinct repeated art, unknown separation,
independent BG graphics bases and BG1-only graphics cache invalidation.
Graphics hashing/fast cache now track referenced tiles in BOTH BG maps.

Current pinned candidate counts055[469,0],060[0,62],061[876,0]. Exact live060
also[0,62]; neither claims stairless disconnected floors in these fixtures.
Upper060 metadata lacks sufficient classified complete floor bodies for this
candidate inventory; its existing accepted stair solve remains intact. This
denominator is deliberately distinct from doorway support and solved placement
counts. Stair fix060 and approved-by-user061 shape/mixed-floor regressions pass.
Final complete validation-v2/ALTPHM2 results remain unchanged from wall follow-up
(all exits1); exact-live approval graph remains unavailable. No app build,
root/profile metadata edit or commit.

### Targeted wall follow-up

Read-only ROM-matched atlas plus validated ALTPRV1 writer/final-map inventory
is now `wall-evidence.json`, produced by `alttp_room060_wall_evidence.py`.
Every wall record has transformed 8x8 heights, all cardinal seam samples,
neighbor hashes, writer and raw-byte-verified atlas handler candidates.

One additional generic runtime correction is retained: an unknown BG overlay
at a movement support cell cannot supply its authored relief as that support's
local seam height. Use the support component's base (local0), independently of
visible artwork. This removes all10 equality mismatches in the194-node group;
it does not erase the80 negative bases. Exact solver missing planes0,3354 ->0,0.
This is NOT a new movement approval: semantic-seed denominator1581,3628 remains
larger than the pinned doorway denominator437,274. Visible solved/unknown walls
stay343/146. Solver overlap becomes2758 including broad diagnostic seeds, not
2758 verified bridge cells. All exact live sampled visible heights unchanged.

Specific evidence, not an authored contradiction hidden by tolerance:

* `(41,45)` `ee78ea413516533b` (V-flipped corner), `(42,45)`
  `be387ef47891ffd9`, `(43,45)` `767c76ae0c8b752a`, `(44,45)`
  `be387ef47891ffd9` have perfectly matching tangent edges `[0..7]`.
  Writer39 is subtype2 handler09, object0117 at41,42. The lower-plane
  support under `(41..42,46)` carries visible `810d672fdabc4677` local3
  (writer59, subtype0 handler22, object0037 at40,46); adjacent `(44,46)`
  plain support is local0. Previous solver forced the corner/tangent bases
  -5 and -8, a false3-unit disagreement. Overlay/support separation removes it.
* `(41,8)` `b514e9a7068a3c8a` is authored `[7..0]` downhill east,
  writer33 subtype2 handler08 at41,7. Its west pixel7 plus boundary step1
  contacts plane1 support base0 under `(40,8)` overlay
  `a60be53f5ef57310`, forcing structural base-8. This is a single consistent
  equality, not a competing authored gradient. Accepting BG2 wall ownership
  of this lower-plane contact is the unresolved semantic assumption.
* `(44,4)` `62112d6380887711`, writer1 default-layout0 subtype0 handler01,
  has rows47..40. Above `(44,3)`, `c40518b112d0814e` is collision-solid
  `dungeon_floor` local0, writer8. Treating that art as a zero-datum plateau
  forces wall base-48. It has NO movement support. Below is ungrouped
  `1d1d21bba4282b17`, same writer1, rows39..32, normals largely+Y; then
  `(44,6)` classified `5768a1539b91642c` rows7..0. A same-assembly full seam
  would require the latter base24 above the middle base, NOT equal offsets.
  The missing semantic middle breaks the contact path to solved upper support.

Attempted generic affine+normal continuation and removal of isolated-flat data
were discarded: the former lacks positive writer/region ownership in live WRAM
and validator classification; the latter disconnects room061's approved relative
graph. No image-based classification, profile edit or room-specific patch retained.
Exact all-sample matching was NOT relaxed: the disputed seams already match;
averaging/tolerance would repair the wrong problem.

Smallest required semantic decision: approve a reusable default-wall handler01
cap/face/middle/foot assembly (including ungrouped `1d1d21bba4282b17`) and
declare whether handler08/09 BG2 faces occlude rather than geometrically contact
the lower-plane support. A collision-solid cap must inherit that assembly's
seam height, not independently receive floor0. This is semantic ownership,
not permission to change authored arrays or choose an arbitrary wall offset.

Final pinned gates: support439/439,711/711,1570/1570; walls986/232,343/146,
662/88; conflict records1,3,1; all exit1. The extra060 `runtime_structure`
record is4 fallback/attachment conflicts exposed once lower support is solved,
not a new equality mismatch. No exact-live complete doorway gate available.
Geometry/overlay regression, live060, preserved061003, mixed-floor, validator,
512/544KiB Debug/release and diff checks pass; parent still owns app build.

Verdict: **reviewable but incomplete**. Upper-floor/attached-wall regression
fixed; remaining wall assemblies are not approved or claimed fixed.

Inputs: `frame_room060_002.s9xrmf` and exact `.s9xrmf.dungeon.json`,
`.s9xrmf.dungeon-input.bin`, `.s9xrmf.profile.toml` siblings in application
support. Supported ROM 66871d66…6009cfb. Room060, previous061, submodule0,
collision0, plane0, Link472,3192 (local472,120), scroll256,3085 (local256,13),
graphics base16384, rise50. Profile serialized FNV69a1af3dc7270bc3.
Cache key1325274346709458060, epoch101, applied room96: this is a fresh
destination solve, not evidence of the old consumed cache invalidation bug.
Complete WRAM/PPU mismatch0; both complete maps and attributes match pinned060
byte-for-byte. Graphics/room-state identity is still independent of entry state.
43162 visible main/sub BG2 pixels match exact identity, flips and sampling.

Actual defect: recorded stairs=[] despite completed 2x2 `3e` handler cores on
both planes at47..48,43..44. Runtime loop used $49e (wet count) as the final
end of the south table, dropping a $49c-only plane-changing stair. Counts are
independent, not cumulative. Handler source also writes subtype1 1b into table1
while its attributes are installed through table2; hardcoding table names is
not sufficient. Runtime now decodes complete surviving collision handler
signatures (both cores plus compatible side blockers), preserves special kinds,
and recovers one south-high plane-changing stair46,42. The diagnostic does NOT
contain raw count bytes, so their exact live values cannot be reported.

Authored profiles untouched. Rise remains configured50 for this cross-plane
stair relation: there is no accepted authored wall path joining those landings.
No universal50, nearest floor, room rectangle or wall-plane ownership guess.

Exact live packet reapplication:

|screen|captured effective|corrected effective|
|---|---:|---:|
|100,140|0|50|
|200,140|0|50|
|40,60|0|50|
|220,60|4|54|
|100,35|7|57|
|180,120|2|52|

Solver-only support denominator changes1581,0 ->1581,3628; missing0,0 ->0,3354.
These extra scopes include semantic flat-placement seeds, NOT proved live
doorway reachability; never report711/711 as exact live support approval.
Plane overlap30 survives independently. Walls273/216 solved/unknown ->343/146.
Remaining issues:194-node lower-plane group,10 unequal seam constraints and80
negative bases;1024-node isolated-flat group,104 negative bases. Structural
bad-node count298, not298 independent root causes. Visible BG2 ownership of
lower-plane colliders is not provided by collision alone. An experimental BG1
identity restriction was discarded: different artwork is not positive assembly
ownership and it did not fix the wall geometry. These walls require compatible
semantic region/assembly contacts, not a blanket upper-entry offset.

Final whole-room validation v2/ALTPHM2 on pinned complete055/060/061 remains
439/439,711/711,1570/1570 supports; denominators439,0 /437,274 /1570,0;
walls986/232,343/146,662/88; conflict records1,2,1; all exits1.
Reports include floor bases, authored/local clamp sources, fallback ramps and
directions, plane denominators and missing/conflict counts. No exact-live
same-state complete doorway/transition graph exists: live wrapper has empty
painted ownership and is deliberately solver-only, not a linked approval packet.

Artifacts: preapproved temporary `room060-live002/`, input comparison,
live solver wrapper/ALTPAT1, live-runtime JSON, all three pinned runtime JSON,
ALTPHM2 binaries, validation-v2 JSON/SVG and immutable profile manifest.
New `alttp_room060_live_regression.cpp` and `dungeon_stair_detection_test.cpp`
guard exact packet/application and all six supported dry handler signatures.
Existing061003 mixed-floor, diagonal/cardinal tests and profile arrays preserved.
Portable Debug/release512/544KiB, cache lifecycle, geometry, mixed-floor and ten
validator tests pass. No app build (parent owns it), commit or new gameplay
approval. Next action: parent arm64 Debug build; structural region/assembly
ownership reconstruction is still necessary before a successful room handoff.

Verdict: **blocked by missing live evidence**; complete fixture is reviewable
but incomplete. No room is approved and no root/backup profile was edited.

## Established evidence

`frame_room060_001.s9xrmf` is schema25, supported USA ROM. All101 captured
asset height/normal arrays match `alttp-profile-reference-diagonal-v2.toml`
and current root; v12 differs at21 height and30 normal arrays. Profile path,
Link plane, stair tables, WRAM maps and cache lifecycle are absent in this
old packet. Do not confuse metadata equivalence with a loaded-file digest.

All45133 visible main/sub BG2 pixels agree with pinned full room060 fixture
hashes, canonical tilePixels and H/V flips at PPU sampling origin256,1.
This is not an attestation that unseen maps/collision/state match.
Fixture state: entrance3, Link376,472, plane0, collision0, south-high
plane-changing stair46,42. Walking from061 is a different unrecorded state.

Exact packet reapplication against that fixture (not a new app capture):

| screen | cell | captured offset/effective | fixture offset/effective |
|---|---|---|---|
|100,140|44,17|0/0|50/50|
|200,140|57,17|0/0|50/50|
|40,60|37,7|0/0|50/50|
|220,60|59,7|0/4|50/54|
|100,35|44,4|0/43|unknown retained0/43|
|180,120|54,15|0/4|unknown retained0/4|

Two structural issue groups remain:194 nodes with10 equality mismatches and
80 negative bases;1024 nodes with0 equality mismatches and104 negative bases,
isolated-flat datum. A universal50 would conceal these issues. With stair
records removed, upper-entry plane0 yields upper base0; plane1 yields unknown
upper and0 solved walls. These reproduce plausible symptoms but **do not
prove missing stairs/wrong plane was the live cause**.

## Runtime changes

Retain room/load invalidation until settled publication: previously an ID
change observed during nonzero submodule consumed `roomChanged`, so identical
destination input bytes could leave the previous input key in use indefinitely.
Invalidate snapshot on room change and unpublishable construction. Track
collision mode in fast cache comparison too. Synthetic061->060 regression
reproduces this defect; it is not established as this packet's sole cause.
Existing061 ramp/seam/mixed-floor behavior and exact normals are unchanged.

Height trace (`S9X_REMASTER_DUNGEON_HEIGHT_TRACE=/absolute/path/events.jsonl`)
now logs lifecycle events, not camera/actor movement every frame. Includes
room/previous/submodule, plane, rise, geometry profile key, observed/published
keys, epochs, denominator/missing/wall/conflict counts and application source.

Each successful indoor frame capture automatically writes siblings:

* `.profile.toml`: canonical exact loaded profile snapshot, separate from source.
* `.dungeon-input.bin`: ALTPDI1 magic, complete16384-byte WRAM maps,
  8192-byte collision planes,65536-byte VRAM.
* `.dungeon.json`: state, sampling origins, PPU map bases/sizes, profile snapshot
  FNV digest, keys/epoch, stairs, visible/independent plane arrays and issue counts.

Sidecars describe the **final captured animation frame**; pause for a single
frame to pin state. They are diagnostics, never a coverage approval artifact.
`alttp_replay_live_height_evidence.py CAPTURE --solver SOLVER --output EXISTING_DIR`
verifies complete WRAM/PPU equality and settled state, then replays original
inputs through the portable solver. Its raw wrapper has empty painted ownership,
is solver-only, and cannot masquerade as a matching gameplay export. A complete
same-state movement/doorway graph and validation v2 remain required.

## Checks and remaining action

Current/reference complete validation v2 with ALTPHM2, per-placement sources,
fallback ramps/directions and full plane denominators:

|room|support|planes|solved/unknown walls|conflict records|exit|
|---|---|---|---|---|---|
|055|439/439|439,0|986/232|1|1|
|060|711/711|437,274|343/146|2|1|
|061|1570/1570|1570,0|662/88|1|1|

Candidate v12 is not equivalent:0550/439,060711/711,0610/1570 supports;
walls0/926,53/144,0/504; conflicts2 each; all exits1. Do not load it as a fix.
Artifacts: preapproved temporary `room060-current-review/` and `room060-v12-review/`.

Portable tests: transition/cache, exact060 identity/origin/application, geometry,
mixed floors, ten validator unit tests, preserved061003 mixed-floor regression,
Debug512/544KiB complete060 stack. Sidecar generation/replay smoke passed.
No app build (explicitly requested), no interactive after-capture, no commit.

Next developer step: build arm64 Debug with documented xcodebuild command,
quit old app, launch new app with event trace. User reproduction: load same
working profile, pause/capture061, walk west into060, wait until scrolling
finishes, pause/capture060. Traverse the room stair down/up and capture each
plane at the bridge/underpass. Send packets plus three siblings and event log.
This is evidence collection, not an approved room/capture handoff. The new
sidecars distinguish missing runtime stairs, wrong plane, incomplete/stale WRAM
or PPU publication, wrong profile, and explicit structural conflicts.
