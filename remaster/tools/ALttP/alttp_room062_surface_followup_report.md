# Room062 / post004 surfaces — reviewable but incomplete

## Actual live followup (010–013): reusable runtime repairs, still incomplete

The earlier focus on BG2(22,7) was incomplete, not an authored-array error.
Newest available packet is013;010–013 all schema30, SCN1 absent, and ALL lack
complete sidecars. Own exclusive-created copies of all14 room062 packets and
available sidecars are now pinned under `$NEW/inputs/`, with SHA256/mtime/size
inventory `inputs.json`:3complete packets (unnumbered,001,004),11incomplete.
No newer camera/state/plane is invented from004. Research profile SHA256 is
`a16b9a9d2cc2c387f57137ca173145b69113f27f0958af03a271a2010c2500cc`.

Actual012 has BG2 instance1271, H/V00, main64pixels at screen48..55,55..62:
base0, effective0..7. Its co-located BG1 instance231 is sub64pixels at base16.
BG2 instance1276 H/V10 at152..159,55..62 is already base16. Actual011 has the
same contrast at72..79 versus176..183.013's three BG2 occurrences are all
base16; its viewport does NOT disprove the omitted corner in011/012. All these
instances preserve exact canonical max(7-x,7-y), with no placement override.
010 also contains a separate V-flipped base0 occurrence; without complete
state/camera its room ownership remains unproved. Do not call all live symptoms
resolved or map these pixels to004 without a fresh matching complete capture.

Complete004 production EndFrame with explicit pinned research metadata reveals
BG2(9,7), not just(22,7): terminal low template0xbe6, surviving inward south
branch base0, north high face template0xb66 independently solved base0,attr04.
The high edge has local24; exact corner extension is8, yielding16. Its WEST
curved high face also survives. Previously these ordered HIGH-corner columns
were assigned wallTemplateOffset but NOT ownership accepted by terminal04.
Straight counterpart22/7 already had highPerimeterFace and therefore passed.
ROM `LoadType1ObjectSubtype2`00..07 emits HIGH4x4 templates;08..0f emits LOW
counterparts on both BGs. This is the reusable failure class, not a hash rule.

Implemented in `remaster/runtime/remaster.h` / `remaster/runtime/frame.h`: separately track
`highCornerFace` for exact surviving three-word columns with classified endpoints,
authored relief, and unique HIGH-template claim. Partial word/flip overwrite,
explicit obstacle, missing authored relief or multiple distinct owners reject.
Terminal04 accepts this independently solved ownership only before all8exact
transformed seam checks. No extension to nonblocking plane1, no borrowed BG1
base, no new datum, no authored array replacement. Keep it SEPARATE from
highPerimeterFace: reusing that broad flag initially altered unrelated graph
anchoring in room015; final scope restores only four terminal placements and
leaves that room unchanged. This intermediate broad proposal was rejected.

Second independently reproduced runtime bug: BeginFrame activates pending
profiles and marks geometry dirty, but EndFrame hashed only height/normals/groups.
Role/facing activation with identical arrays generated the SAME solve key, so
dirty detection reached the boundary yet keyed solve reused old geometry.
Profile geometry identity now includes bit depth, role, semantic activation,
facing list, corner kind, context dependence and doorframe mask/presence. No
reload/restart accusation: this defect could persist THROUGH a correct reload.
Regression tests five semantic-only mutations in the actual production lifecycle
and identical reload/cache reuse. Artwork/palette metadata remains excluded.

### Production application, serialization and capture evidence

Actual EndFrame runs independent BG1 solve, transports signed support relations,
re-solves BG2, applies by producer identity/flips and room-local pixel position;
BG1 is not used as a visible-base donor. New production probe inventories ALL
8BG1+8BG2 occurrences with both structural plane bases. Final9/7 and22/7 are
structuralplane0=16,plane1=unknown; BG1 counterparts retain own plane1=16.
Offscreen9/7 was additionally tested with explicitly synthetic stock observations
through EndFrame main/sub/SCN1 swap: each effective pixel equals
16+max(7-x,7-y), no local override; camera alone retains cached solve.
This synthetic exercise is NOT fresh gameplay evidence. Actual004 SCN1 remains
absent. Schema30 roundtrip checks every instance offset/local array unchanged.
`mac-render.mm`631–638 consumes signed instance offset plus canonical local
source exactly once (`S9xRemasterSignedHeightField`); no evidence here of offset
serialization/render loss. Authored0..7 and effective16..23 are separate values.

Missing newer sidecars have a concrete source path: paused capture in
`macosx/mac-os.mm`1257–1282 serializes CompletedFrame directly and writes a unique
packet, bypassing core EndFrame's first-animation-frame evidence pin/writer at
2523ff. Thus a paused packet can be current/correctly loaded yet lack sidecars.
This session did NOT modify that shared frontend or fabricate sidecars. Closing
this evidence gap needs retained complete evidence paired with the completed
packet for paused capture, not serialization of current RAM next to an older
CompletedFrame. Core running animation capture already pins first-frame inputs.

### Results, audit and gates

Research004 BG2 walls672/8 →673/7, structural conflict count3 unchanged;
BG1 walls464/0 unchanged. Exactly one BG2 structural placement restored in this
state. Own-profile004 was separately preserved/replayed:362/16 walls, not the
research coverage result. No captured profile was silently substituted.

Final full v2: ALTPPD1/ALTPAT1 input equality, original complete directed doorway
graph/state, pinned research profile/runtime JSON, and newly exported production
signed ALTPHM3 review map. **exit1**:1248/1248walkable, planes[550,698],76overlap,
0missing support,12/12fallback,673solved/7unknown walls. Compiled map2missing,
67mismatch (NOT an old compiled map); directional continuity78conflict edges,
1927missing ownership/base contacts,9152edge denominator. No gate waived or
successful/publishable claim. Unknown high-cap/wall/ownership and compiled-source
alignment remain blockers beyond this terminal repair.

Offline corpus346complete default contexts/319rooms: all346 compared before/after
using SAME pinned research profile.4plane placements restored in3contexts:
052(5,24),(9,58);062(9,7);081(47,55), allBG2plane0base16. Solved walls
87996→88000, unknown256556→256552, conflicts1288unchanged; supportmissing[529,0]
unchanged. Every context enumerates both BGs/planes (16384placed-plane records);
this is not full geometry approval or empty-art accounting. Room017 unsettled,
nondefault/dynamic states, fullmovement outside fixtures and matching gameplay
remain explicitly unsupported. Live corpus134packets:31replayedOWNprofiles,
96missing complete evidence,7refused stale/unsupported. No unseen rooms claimed.

Tests PASS: new32HIGH-template/allflip ownership cases + partial overwrite,
obstacle/ambiguous negatives (optimized andASan/UBSan); new production semantic
cache test (optimized andASan/UBSan); terminalcorner, authoredstair,40arbitrary061
semanticdiagonal cases, entrylifecycle, obstacleinvariance, paletteartwork;
exact060028/032/034 regression assertions;004own/research EndFrame cache/plane/
camera, schema30 roundtrip and synthetic offscreen effective-source tests.
`git diff --check`PASS. Parent owns arm64 Debug build and independent validation;
no build/commit/stage/reset/excludes/profile/semantic-source/frontend edits here.

Changed this followup only:
- `remaster/runtime/remaster.h`, `remaster/runtime/frame.h` runtime ownership/cache repair.
- new `remaster/tests/dungeon_high_corner_ownership_test.cpp`,
  `remaster/tests/dungeon_semantic_cache_test.cpp`.
- `remaster/tools/ALttP/alttp_room062_endframe_probe.cpp` expanded production regression.
- new `remaster/tools/ALttP/alttp_corner_occurrence_probe.cpp`,
  `alttp_audit_high_corner_repair.py`, `alttp_pin_corner_inputs.py`.
- this report. All preexisting shared work retained.

`NEW=/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/room062-live-followup`
contains own pinned inputs, production-final.json/.s9xrmf/main+subPPM/review-map.bin,
live-runtime.json, solver wrapper/attr, replay-manifest.json, validation-v2.json/SVG,
corpus.json, live-corpus/corpus-summary.json and060regression packets. All are
review artifacts; old before/after intermediate files are not final scope.

Exact principal verification commands (repository root, NEW as above):
```sh
c++ -std=c++17 -O2 remaster/tests/dungeon_high_corner_ownership_test.cpp -o "$NEW/high-corner-test"
"$NEW/high-corner-test"
c++ -std=c++17 -O2 remaster/tests/dungeon_semantic_cache_test.cpp -o "$NEW/cache-test"
"$NEW/cache-test"
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_room062_endframe_probe.cpp -o "$NEW/endframe-final"
"$NEW/endframe-final" "$NEW/inputs/frame_room062_004.s9xrmf" "$NEW/production-final" "$NEW/inputs/research-profile.toml"
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_runtime_room_heights.cpp -o "$NEW/solver"
python3 -B remaster/tools/ALttP/alttp_audit_high_corner_repair.py --corpus /var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/diagonal-sets-priority --profile "$NEW/inputs/research-profile.toml" --rom build/remaster-geometry/room-preview-engine-v21/zelda3.sfc --before /var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/room062-surfaces/solver-corner --after "$NEW/solver" --output "$NEW"
python3 -B remaster/tools/ALttP/alttp_validate_room_heights.py --graph /var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/room062-surfaces/live-graph.json --snapshot "$NEW/live-solver-input.raw" --attributes "$NEW/live-solver-input.raw.attr" --state /var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/room062-surfaces/live-state.json --profile "$NEW/replay-input-profile.toml" --runtime-solution "$NEW/live-runtime.json" --height-map "$NEW/production-final-review-map.bin" --rom build/remaster-geometry/room-preview-engine-v21/zelda3.sfc --output "$NEW/validation-v2.json" --diagnostic-svg "$NEW/validation-v2.svg"
git diff --check
```
Parent independently passed the 32 transformed ownership cases, production
semantic-cache regression, and exact004 production EndFrame probe with the
explicit pinned research profile. Both BG2(9,7) and(22,7) resolve base16;
production reports673solved/7unknown walls and cache/plane/camera PASS.
Arm64 Release and Debug builds succeeded into `build/release/` and `build/debug/`;
`git diff --check` passed. This does not replace matching fresh gameplay evidence.

Smallest next action: retain fresh matching COMPLETE evidence
for the011/012viewport (and010V-flipped omission). Prefer fix to paused paired
evidence lifecycle over asking the user to repeat blind reload/restart. Runtime
repair is implemented, but fullroom approval/gameplay confirmation remains blocked.

## Corner continuation — corrected root cause and actual repair

Supersedes the earlier16vs17 claim below: full runtime trace proves the existing
exact max-ramp model ALREADY extrapolates the neighboring pixel center with
step1. All8high-edge samples: high local24/base0,corner edge7,extended8,
so candidate24−8=16; inward surviving branch independently implies16.
No authored conflict exists at22/7. The real failing predicate rejected completed
attribute04before testing the already solved ROM-owned high-perimeter face.
Shared terminal contact accepts04ONLY for separately proved highPerimeterFace
with nonzero wallTemplateOffset and independently solved structural base.
Nonblocking00/unsupported/unowned04,unknown bases and full-seam conflicts still
reject. No change to arrays,corner extrapolation,plane ownership or classification.
Corner22/7now structuralplane0base16,effective16..23;plane1remainsunknown.

Validator independently recognizes exact counterpart triangle,final terminal
word,one surviving ordered inward branch and complementary classified high face;
requires independently solved template provenance and overlapping structural
plane,then evaluates exact transformed max profile OUTSIDE0..7(all8samples),
not a zero clipped tangent derivative. Gate remainsexit1,not waived.
Research004counts now1248/1248support,672/8solved/unknownwalls,3structuralconflicts;
compiled8missing/65mismatch remain. ExactlyONEBG2 placement changed by corner
repair,alllocalarraysunchanged. ProductionEndFrame672/8passes cache/plane/camera.
Prior statement that38missing were fixed applies ONLYcurrent-profile research
activation:acceptedown-profile004still1210/1248(38missing),never combined.

Regression `remaster/tools/ALttP/alttp_room062_corner_regression.cpp`: exact complete004
with explicit current metadata,base16,maxclippedprofile,independentplanes;
unproved04/missingtemplate/onepixelcontactmismatchreject. Existing transformed
terminal tests,060028/032/034,40arbitrary061semanticdiagonal,obstacle and stair
tests pass. New packet-local006/007/008 regression applies attempted24to actual
captured stair role instances onmain/sub,verifiesoffset0/nooverride;doesNOTclaim
full productionEndFrame for packets lacking maps/state/camera sidecars.

Corner-only346contextaudit:6contexts/10restoredplaneplacements;87986→87996solved
walls,256566→256556unknown,conflicts1288unchanged,supportmissing[529,0].
Independent fullpublicationstate/room017/dynamicdenominators unchanged.
New artifacts `corner-after.json/.s9xrmf`, `corner-production.json/.s9xrmf`,
`corner-corpus/corpus.json`+changes,`stair006008-regression.jsonl`;
fullsamples/output `corner-hightrace` retains trace demonstrating24−8=16.
Additional modifiedfiles: `remaster/tests/dungeon_terminal_corner_test.cpp`,
`remaster/tools/ALttP/alttp_validate_room_heights.py`,newcornerregression,packet-samples.
No profile/user-array edits in this continuation.

Missing-only cardinal metadata authoring completed; shared authored-stair
double-base protection repaired. Bridge/corrected-wall semantic activation
implemented and reported corner22/7 repaired. Fresh capture complete sidecars
remain missing; no successful-room claim. Parent completed arm64 Release and
Debug builds into `build/release/` and `build/debug/`, independently passed the
authored-stair and cardinal-missing tests, and passed `git diff --check`.

## Authority, exact inputs and scope

User-approved intrinsic rule for missing metadata only: canonical EAST7-x,
SOUTH7-y, range0..7. Existing height/normal/occlusion/emission arrays MUST remain.
Canonical semantic source `remaster/tools/ALttP/alttp-tile-semantics-v1.json` unchanged.
Current authoring profile `remaster/profiles/ALttP/alttp-profile.toml` surgically extended.
526assets now parse as schema21; settings/materials/groups/rules unchanged.
User corrected93d1a8051feaeee9,40ea00e78742379c,2ff1e249201dfe5b,a19ae88181451d61
all already contained7-x; no rewriting. ee78ea413516533b retains max(7-x,7-y)
inside-corner array. ded4f16afe03288a retains18..20 array and authored normals.

Global semantics denominator366wall/wall_corner IDs with exact east or south
in facing list. Before45with local metadata,321missing. Of those,251unambiguous
single-facing wall identities were absent assets: authored251once, all284single
east/south IDs now have heights (**single-facing missing0**).70missing multi-facing
corners remain explicit; no arbitrary single-face selection or southeast match.
Total after296with existing/added heights,70unresolved. All275original asset
records preserved during missing-height addition; activation adds only semantic
fields, never changes arrays. Canonical role/facing activation27existing assets
plus5reported assets;2explicit incompatible role conflicts retained unchanged
(25b414f2340a85a6/ba4694946b93ee92). New251assets activate wall role/facing without
inventing lighting normals or material settings.

Newer packets005..009exist but NONE has complete dungeon state/maps/templates/
profile sidecars. Independent packet inspection confirms006/007/008 authored
ded4 top instances18..20 with **base24,effective42..44**, no local override.
009 has ee78BG2base0local0..7 and93dBG2base0local0..7. This is actual packet
evidence, not a guessed prior app. Neither packet alone pins camera/full room
state/graphics/provenance. Attempted006reuse against004's complete maps/camera
was rejected `stale packet/maps/camera`; **no fabricated006sidecars**.

Complete matching analysis uses immutable004 (own-profile pins in004 report)
plus an explicitly selected current-profile **research** replay. Captured004
metadata NEVER silently replaced for approval. Research selected profile SHA256
4b2c8530ca35449cce49548bad01d424637cb2b1c828abb6df61cb9ac341851d;
ROM66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb;
room98/collision0/Link1220,3413/plane0/scroll1100,3306/rise50.
92,966capturedBGpixel samples match004maps,8,192fullwords+collisionbytes match
reference062; historical entry absent and not inferred from061.

## Three failure classes

### Metadata activation / same asset different placement

Existing assets with user-authored arrays but no `tile_role`/semantic fields
were unknown except where a ROM template independently promoted them. This
explains identical identity looking correct at one occurrence and wrong at
another. Activation compiles canonical role/facing to native profile fields,
including `tile_semantic_corner="inside"` for ee78. Adds no floor base on hash.
After research activation:93dflank cells22/29,y17..38solve visible base16,
canonical local0..7 -> effective16..23; lower plane support remains independently
0or−8 where its own structural contacts solve. Both H-flips transform correctly.
43/37wall40ea base24,44/37wall2ff base32,45/37walla19base40, preserving each
intrinsic0..7 once. Other occurrences have independent contextual levels.

### Authored stair role vs group

`ded4` had explicit stair_top but was not in legacy stair groups. Solver ignored
that role; Apply treated it as ordinary solved floor, adding24 to absolute
authored18..20. Other stair-group members were exempt, creating the one-high-tile
symptom. Shared fix: classification maps StairTop/Bottom to Stair; actual BG
application and fallback guard recognize those explicit roles as well as groups.
No stair-array scaling/reinterpretation; expected effective18..20,offset0.
Both BGs/24or50bases,main/sub and fallback attempts regression-tested. Obstacle
relief still receives its contextual support base. Classifier support scopes
unchanged; packet006/007/008 exact full-room replays require fresh sidecars.

### Inside corner contact repaired

ee78at22/7uses preserved inside fold0..7,Hflip. Both the surviving low branch
and the exact extrapolated complementary high face prove base16. Completed
attribute04 had incorrectly vetoed the owned high-perimeter contact before
seam evaluation. The narrow shared repair and independent negative proofs are
recorded in the continuation above; no authored-array change or guessed base.

## Effective results and mandatory gates

Research004current-profile production EndFrame passes complete cache/plane/
camera lifecycle; solver support missing[0,0],BG2walls671solved/9unknown,
3structural conflict count;BG1walls464/0/0. Arrays preserved. Main/sub pixel
application actual production exercised;004SCN1absent stays explicit.
Research before activation361/17BG2walls;476placed records change after
activation, no arbitrary room-specific runtime rule.

Complete004ALTPPD1/ALTPAT1+pinned actual state+both directed reference stair
edges+compiledsignedALTPHM3+research profile validatorv2 **exit1**:
1248/1248required walkable (previous1210/1248);planes[550,698];0missing support,
76overlap;671/9walls;one structure record(count3);8compiledmissing/65mismatch.
These residual compiled/source/ownership conflicts remain blockers, not a pass.
Report and manifest explicitly distinguish research selected/captured profile.

Cross-context055/060/061 current metadata:060v2exit1,711/711support,1015/11walls.
055validator **exit2**, independent corner proof rejects missing both surviving
ROM branches.061validator **exit2**, independent diagonal-preview proof rejects
activation-expanded classification. These are genuine validation/proof gaps
exposed by broad authoring activation, not suppressed/changed to approve rooms.
Existing own-profile060/061fixtures remain separate preservation checks.

Offline346contexts/319rooms,current-profile research:all346audited,
87986solved/256566unknownBG2walls,1288conflicts,supportmissing[529,0].
This denominator explicitly expands with new metadata; asset metadata presence
is NOT geometry coverage. Before/after runtime-only stair policy comparison with
same current profile:0geometry-plane base changes across346.27/27north-handler
claims independently attested. Room017/default-state/dynamic/fullmovement gaps
retained. Live corpus130packets:31acceptedownprofiles,92missing evidence,
7stale/unsupported;all31replayed, no current profile substitution.

Tests: new8authored-stair role/BG/base cases optimized+ASan/UBSan; missing-only
authoring regression;terminal two-face seams/underpass rejection;shared faces,
grounded entry lifecycle;48obstacle component cases;obstacle shape invariance;
40arbitrary diagonal extents/allflips;doorframe/palette;exact060028/032/034
assertions;004own-profile production regression all PASS.`git diff --check`PASS.
No commits/staging/revert/reset/schema/exclusion/semantic-source changes.

## Modified files and artifacts

- `remaster/profiles/ALttP/alttp-profile.toml`:251absent cardinal local assets and semantic
  activation only; all prior authored arrays preserved.
- `remaster/runtime/frame.h`: explicit authored stair application/fallback exclusion.
- `remaster/runtime/remaster.h`: explicit StairTop/Bottom classification.
- `remaster/tests/dungeon_authored_stair_test.cpp` (new).
- `remaster/tools/ALttP/alttp_author_cardinal_missing.py`, `test_cardinal_missing.py` (new).
- `remaster/tools/ALttP/alttp_room062_packet_samples.cpp` (new).
- `remaster/tools/ALttP/alttp_room062_endframe_probe.cpp`: explicit research profile option.
- `remaster/tools/ALttP/alttp_live_height_repair_probe.cpp`: explicit research packet option;
  mismatch still rejects, not useful as006approval.
- `remaster/tools/ALttP/alttp_room062_support_review.py`: selected/captured research pins.
- this report.

Artifacts root
`/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/room062-surfaces/`:
cardinal-authoring.json,cardinal-activation.json;all-room062-packet-samples.json;
research-current/research-final.json/.s9xrmf with captured/recomputedheightPNG;
research-production.json/.s9xrmf,`research-production-production-main.png` and
subPNG(actual EndFrame path,research metadata);replay-manifest.json;
fullraw/attr/state/graph/runtime/compiledmap,validation-v2.json/.svg;
offline-corpus/corpus.json/changes;live-corpus/corpus-summary.json+ownpackets;
fixtureswith explicit validator failures. No user packet/profile sidecars edited.

Commands (ROOT is approved temp root):

```sh
python3 -B remaster/tools/ALttP/alttp_author_cardinal_missing.py \
 --profile remaster/profiles/ALttP/alttp-profile.toml --semantics remaster/tools/ALttP/alttp-tile-semantics-v1.json \
 --report "$ROOT/room062-surfaces/cardinal-audit.json"
c++ -std=c++17 -O2 remaster/tests/dungeon_authored_stair_test.cpp -o "$ROOT/room062-surfaces/stair-test"
"$ROOT/room062-surfaces/stair-test"
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_room062_endframe_probe.cpp -o "$ROOT/room062-surfaces/endframe"
"$ROOT/room062-surfaces/endframe" "$HOME/Library/Application Support/Snes9x/Remaster/frame_room062_004.s9xrmf" \
 "$ROOT/room062-surfaces/research-production" remaster/profiles/ALttP/alttp-profile.toml
git diff --check
```

Smallest next action: fresh capture after profile reload with complete sidecars,
including corner22/7 and stair/bridge camera; parent build. Continue owned-region
corner boundary/projection and independent validator classification alignment.
Until those prove and full v2 exits0, room is not successful or capture-approved.
