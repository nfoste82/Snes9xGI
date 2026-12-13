# Room062 / immutable004 — reviewable but incomplete

**Actual reported floor-collapse repair implemented and exercised through
production `S9xRemasterEndFrame`. NOT room approval.** Complete v2 exits1.
Parent completed arm64 Debug/Release builds at root `build/{debug,release}/Snes9x.app`,
independently passed the 48-case support-component regression and exact004
production EndFrame probe (including cache/plane/camera checks), inspected
captured/production main-height images, and passed `git diff --check`.
Fresh interactive gameplay comparison remains pending.
No staging, commits, resets/reverts, exclusion, schema30, authored profile/semantic
or backup changes. This continuation supersedes any implication that001 replay
proved the user's later004 live state was fixed.

## New capture proves the prior detector was active

Exact `~/Library/Application Support/Snes9x/Remaster/frame_room062_004.s9xrmf`
has ALL four immutable sidecars. Room98, previous0, settled submodule0,
collision0, Link1220/3413(local196/341), plane0, scroll1100/3306, graphics bases
16384, rise50; stair34/15 **high-north**, changes-plane. Supported ROM
66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb.
Profile FNV f7ff2ac1566b0251. No binary provenance; no older-app assumption.
Evidence itself shows the corrected stair direction was active.

SHA256: packet8d8542e4a98d1573fee4f64c67116c9794a11e93a9bed212a38083bcde2da548;
profile5465e02390809e55561a87edd36b592ffc5678da16fe1ef3294dc095c35a5d6d;
statee6af9790ca5cb49a9b08609a95ae831c0ad86c68089a6eb3310a822933e27cd2;
complete-input785542ec51bb658942e74b5ce8cfe5fb273f2428c4063fc0c83a0c0c679d3cdb;
templatesbe6a8a9c5b436772f96700973307ec81fc31843e06118e0e567b658e59bc5ddd.
No current-profile substitution. Exact004 stock packet/maps: **92,966** BG
identity/flip/camera/canonical pixel samples match (001's97,957 is NOT reused).
All8,192final words and8,192collision bytes match independent reference062;
matching ALTPRV1 is used only for current final writer attestation.
Entry cell−1/predecessor65535/zero state+transition pins: historical061 upper
door entry remains unavailable and is NOT invented.

## Root cause, actual live failure and shared rule

004 profile is different from001. User-authored obstacle changes preserved:
25b414f2340a85a6 now obstacle13..18 instead of wall33..47;
2ad3233860fffd3b now obstacle flat18 instead of48..55;
abe85623ae3f8007 local0..5 instead of1..15;
ba4694946b93ee92 local6..31 instead of17..31; normals also changed. Other
metadata/occlusion differences remain pinned. No array is restored from001.

BG1 still exports the actual24 authored support relation. BG2 instead generated
8false self-edges (4contacts reciprocal): plane1 obstacle12/13/18/19,y61 ->
ceiling y62 with rise−60; ceiling->obstacle+60. Both cells already belong to
the SAME reproduced ordinary movement support component. The obstacle's local
relief and ceiling's local60 are visible artwork heights, not support bases.
Final writer67 phase1 ordinal53 source161 raw59696 is independently recorded
for all4obstacle contacts. Same collision/map snapshot attests the dispatch.
This false support relation creates16equality mismatches after reverse edges,
marks654connected nodes conflicting, and removes every ground support.
Captured evidence: required[550,3506],missing[550,3506],0solved/378unknown walls,
654structural conflicts. Direct solve WITH004 metadata reproduces exactly;
this is not a favorable001 replay or a stale-render/camera-only explanation.

`remaster/runtime/frame.h` now excludes **nonwall obstacle/nonwall contact local seams
only when BOTH placements already belong to the same reproduced movement
component on that plane**. Such contacts cannot constrain a support-height
difference: the support identity is established independently. Visible authored
relief stays untouched. No blanket conflict suppression: ordinary incompatible
floor/floor seams retain their conflicts, different support components retain
existing rules, walls retain signed seams, obstacles still cannot bridge planes.
No room/hash whitelist, floor flood, default rise, array scale/clamp/rewrite,
or retrospective entry anchor. Production cache rebuilds on real profile/input
changes; no cache invalidation workaround was needed for this failure.

## End-to-end proof and pixel results

New `alttp_room062_endframe_probe.cpp` loads004 packet, own profile/templates/
complete maps and state, resets only old runtime instance height results,
reinjects captured stock raster ownership/instances/canonical pixels, runs actual
`BeginFrame`→`FinalizeFrame`→`EndFrame` BG solve order/support transport/cache/
application/publication. No direct solver injection or review maps. Independently
tests second-frame cache reuse, both plane transitions, camera-only stability,
stock RGB/palette preservation and exact profile serialization invariance.
Runtime result: solver support[550,3506],missing[0,0];BG2 walls361/17,
structural conflict count4. BG1 remains422/0walls/0conflicts.

Actual main-buffer sampled upper walkway BG2 at23/24/25,y35:
192canonical pixel samples **captured base0 -> production base24**.
Sub-buffer BG1 samples remain independently owned:23/35base0,
24/35base24,25/35base24. Lower plane support35/19 remains0.
Main image now visibly distinguishes the raised walkway/floor from lower0;
height images were independently opened and inspected. Local obstacle/wall
shape arrays are not flattened. 3,760 placed BG2 records change; BG1 unchanged.
**All8,192local arrays unchanged**.121obstacle placements unresolved-base121→0,
15,488canonical main/sub obstacle samples0local changes. Full per-cell before/
after support/base/final-writer inventory retained in room062-review.json.

004 contains **NO SCN1**; artifact reports scene_pixels0. No captured GI scene
is invented. The separate explicitly labeled synthetic scene test uses the
captured stock raster as scene input to exercise the real production scene swap/
application path, proving upper consumed24 there too. This is not fresh gameplay
or historical scene evidence. Production packet preserves original colors and
per-instance palette arrays; schema30 unchanged. Frame has57,344pixels/buffer.

## Mandatory complete-room gate

Complete ALTPPD1/ALTPAT1 pinned to004; complete graph starts at actual004 seed
and includes both directed real reference-engine stair traversals from the prior
explicit research upper landing against exactly matching complete maps/collision.
No claim of historical entry or Snes9x transition parity. Exact v2 command is in
room062-review.json; includes own captured profile, compiled signed ALTPHM3,
both collision planes and runtime effective local sources.

Exit1:1210/1248walkable;plane denominators[550,698];38missing;76overlap cells;
12/12fallback;361/17solved/unknown BG2 walls;one structure record(count4);
compiled8missing/65mismatches. Directional6400edges:2856continuous,
80seam conflicts,1150missing bases,4missing local,741unresolved ownership.
The broader solver potential scope[550,3506]0missing is NOT room-wide approval.
Unknowns and remaining conflicting local contacts are NOT deleted or filled.

17residual walls are explicitly enumerated in after004.json, at22/7;
3..5/22,4..6/23;9/41..44;4..6/42,3..5/43. They are outside the visible central
walkway crop, not the remaining simple central-floor divergence. Several are
known cardinal/overlay assemblies with absent compatible support ownership.
More assembly/usage/contact evidence is required; no proximity attachment.

## Corpus and preservation

Offline346contexts/319rooms all checked with explicitly pinned004 metadata;
320attempted IDs, room017 unavailable/unsettled. All before/after compared:
2changed contexts(rooms060/062),9508changed plane records. Solved walls38396→39008,
unknown16299→15687,conflicts3681→2473;missing support[6022,0].27/27north handler
claims independently final-writer attested,0unproved; per-context per-cell
changes retained. These2offline changes reflect004 metadata used as a deliberate
research context, not substitution of a fixture's own profile. Nondefault/dynamic
states/unsupported specials/historical doorway continuity remain unenumerated.

Own-profile live125packets:87missing complete evidence,7stale/unsupported,
31accepted. All31before/after compared: **ONLY004 changes**,3760placements;
all30others including001/060028/032/034/043/061032 unchanged. Both-BG solved
28581→28942walls,unknown1771→1410,conflicts1242→592. No live corpus claim beyond
the31complete accepted packets.

Preservation full v2 with own captured profiles:060028711/711365/52walls;
060032711/711387/55;060034711/711387/55;door043711/711399/62;
0610321556/1570support858/0walls. All exits1,unchanged.
Cross-context reference fixtures with004 metadata:055439/4391391/1walls;
060711/711391/62;0611568/1570894/0;all exits1. Unsupported denominator remains.

Pass:48new component tests (both planes/allH/V/local18/37/60), optimized+
ASan/UBSan; ordinary floor-conflict negative retained; stair detection,north
entry signed24/configured50, observed grounded door lifecycle,shared face,
transition cache,geometry,obstacle invariance,40arbitrary semantic diagonal
extent tests,doorframe runtime/placement,palette artwork. Exact060028/032/034
assertion probes pass;043/061032 production EndFrame cache/plane/camera pass.
004 production main24/low0 and synthetic scene24 assertions pass.
`git diff --check` passes. Parent builds/fresh gameplay pending.

## Files, commands, images

This continuation modified ONLY:
- `remaster/runtime/frame.h` (shared dirty file: narrow support-contact fix)
- `remaster/tests/dungeon_obstacle_support_component_test.cpp` (new)
- `remaster/tools/ALttP/alttp_room062_endframe_probe.cpp` (new)
- `remaster/tools/ALttP/alttp_room062_support_review.py` (exact sample count/additional images)
- `remaster/tools/ALttP/alttp_room062_support_corpus.py` (compare-all audit)
- this new report; prior report gets a superseding note.

Artifacts root:
`/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/room062004/`.
Images: `endframe004-captured-main.png`, `endframe004-production-main.png`,
matching sub PNGs; `endframe004-synthetic-production-scene.png` (labeled
synthetic, not historical); `before004/after004-{captured,recomputed}-composed-height.png`.
`endframe004.json/.s9xrmf` are production-path review artifacts.
`before004.json`, `after004.json/.s9xrmf`, `room062-review.json`, immutable replay
manifest, full raw/attr/state/graph, `validation-v2.json/.svg`, `review-map.bin`;
`offline-corpus/corpus.json`, changes;`live-corpus/corpus-summary.json`,
`before-after.json`, all own-profile packets; `fixtures/`, `gate060028/032/034/043`,
`gate061032` full validator reports. Original user inputs untouched.

```sh
ROOT=/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode
CAP="$HOME/Library/Application Support/Snes9x/Remaster/frame_room062_004.s9xrmf"
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_room062_endframe_probe.cpp -o "$ROOT/room062004/endframe-after"
"$ROOT/room062004/endframe-after" "$CAP" "$ROOT/room062004/endframe004"
c++ -std=c++17 -O2 remaster/tests/dungeon_obstacle_support_component_test.cpp -o "$ROOT/room062004/component-test"
"$ROOT/room062004/component-test"
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_runtime_room_heights.cpp -o "$ROOT/room062004/solver-after"
python3 -B remaster/tools/ALttP/alttp_replay_live_height_evidence.py "$CAP" \
 --solver "$ROOT/room062004/solver-after" --output "$ROOT/room062004" \
 --rom build/remaster-geometry/room-preview-engine-v21/zelda3.sfc
python3 -B remaster/tools/ALttP/alttp_room062_support_corpus.py \
 --corpus "$ROOT/diagonal-sets-priority" --profile "$CAP.profile.toml" \
 --before "$ROOT/room062-solver-after" --after "$ROOT/room062004/solver-after" \
 --rom build/remaster-geometry/room-preview-engine-v21/zelda3.sfc \
 --atlas build/remaster-geometry/alttp-atlas.sqlite --output "$ROOT/room062004/offline-corpus" --compare-all
git diff --check
```

Smallest next action: parent rebuild, then fresh004matching upper/lower camera
and actual061upper→062grounded door capture. This task fixes the demonstrated
production failure, but zero-exit full-room gates and fresh gameplay are still
blocked by explicit required-local/structural/ownership gaps. No successful-room
handoff and no claim of game-wide correct geometry.
