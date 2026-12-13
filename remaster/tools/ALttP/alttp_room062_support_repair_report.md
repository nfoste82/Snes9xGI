# Room062 / immutable001 — reviewable but incomplete

Superseded for the user's subsequent live failure by
`alttp_room062004_endframe_repair_report.md`:004's own modified metadata creates
false obstacle/ceiling support self-edges. New repair is proved through production
EndFrame, not001 replay. Historical entry and full-room gates remain incomplete.

Generalized **effective runtime floor repair implemented**, not room approval.
Full-room validator v2 exits1. Parent completed Debug/Release builds into root
`build/{debug,release}/Snes9x.app`, independently passed the north-entry runtime
test and exact001 regression, reviewed both height PNGs, and passed
`git diff --check`; fresh gameplay/transition comparison pending.
No commits, staging, reset/revert, exclusions, profile/backup/semantic edits.
Shared dirty frame/remaster changes preserved; schema30/palette/artwork unchanged.

## Exact inputs and evidence

Capture `~/Library/Application Support/Snes9x/Remaster/frame_room062_001.s9xrmf`
has **all four immutable sidecars**: dungeon JSON, complete ALTPDI1, ALTPDT1,
serialized profile. No current-profile substitution. Supported USA ROM SHA256
`66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb`.
Room98, previous-room0, submodule0, collision0; Link1223/3439 (local199/367),
plane0, scroll1103/3332, both graphics bases16384, rise50. Captured stair
34/15 high-south, changes-plane. Entry cell−1, predecessor65535, predecessor
state/transition/destination pins0: **no historical grounded entry attestation**.
Room061 upper-floor source is the user's report, not proved by this packet.
Do not synthesize predecessor97 or a50 entry base from it.

SHA256 pins:

|input|SHA256|
|---|---|
|packet|3ec8a7791856b5a9291a447a3e297a7b5d6206a18a0fb56b54d67b962bd8af7c|
|profile|65dbbfb7748a5b543cec1d8110de3972eba25decc50c28eed3ae3088e4524378|
|state|9284e65f21482d86265a3372538e6ba43d929ed6a2fe68faba93a9a1b58b33eb|
|complete input|73e72f7fd4684d6a783699f017a4b401fa96f5a3a6342eafe574df364c8551c3|
|templates|be6a8a9c5b436772f96700973307ec81fc31843e06118e0e567b658e59bc5ddd|

Profile FNV ac249cc90747d0ba. Complete WRAM/PPU equality passes;97,957 captured
BG pixel identities/flips/camera/canonical samples match. Independently generated
reference room062 has **8,192/8,192 matching final BG words and8,192/8,192 matching
collision bytes**. Its ALTPRV1 can therefore attest current final dispatches;
this does NOT recreate the capture's historical transition or entry.

## Symptom → failing stage → reusable rule

Completed attribute1e was interpreted as high-south. Its table1 subtype2/31
assembly is north-facing: `dung_num_inroom_southdown_stairs` names **descending
while walking south**, not the higher landing. Handler/source mapping agrees
with canonical `STAIR_HIGH_SIDE[(2,0x31)]="north"`. The wrong orientation selected
the wrong plane/components for high/low endpoints, so neither BG exported its
real authored24 support relation. BG1 already solved its north plateau24 by wall
seams; BG2 independently assigned0 to both disconnected graphs.

`S9xRemasterDungeonStairsFromAttributes` now recognizes1e as high-north and
refreshes an existing same-origin table record's orientation/plane behavior only
when its complete reciprocal two-plane handler signature and surviving side
columns pass. Table identity/index retained. Incomplete/overwritten signatures
do not repair records. The reference adapter's southdown label is corrected too.
No room/hash whitelist, plane=height convention, zero-fill, artwork flood,
seam suppression, profile scaling, stair-array rewrite or solver bypass.

After correction BG1 exports the actual signed relation24 and BG2 consumes it
through the existing independently proved stair endpoints. Configured fallback
count0 on both BGs. Local wall/stair profiles compose **once** with signed bases.
Independent plane1 north support stays0 while visible plane0 support is24.

## Actual before/after geometry

|placement|before base/support|after|local source|
|---|---|---|---|
|BG2 north floor35/12 plane0|0|24|preserved flat0|
|same coordinate plane1|0|0|independent support, not upper plane|
|BG2 south floor35/19 plane1|0|0|preserved flat0|
|BG1 north floor35/12|24|24|preserved flat0|
|BG1 south floor35/19|0|0|preserved flat0|
|BG1 wall32/15|0|0|preserved16..23|
|BG1 wall33/16|0|0|preserved8..15|
|BG1 wall32/17|0|0|preserved0..7|
|BG2 wall7/4|−24|0|preserved40..47; effective16..23→40..47|

1,100 placed BG2 records change; BG1 unchanged. By changed visible role:
468floors,109obstacles,361walls,78other placements. Machine report contains every
before/after signed base, both plane arrays and independent final-writer records.
Exact regression verifies **all8,192 local arrays unchanged**,113obstacle
placements and14,464 main/sub canonical obstacle samples:0changed relief samples.
No diagnostic-only overlay repair: recomposed runtime packet and height images
exercise the actual BG application and independent scene/GI buffer path.

## Mandatory complete-room gates

Complete ALTPPD1/ALTPAT1 and pinned live state reconstructed losslessly from
immutable inputs; no viewport denominator. Reference engine executed both signed
stair directions against matching complete inputs from an **explicit research
upper-landing seed280/96**, not fabricated historical Link entry:
plane0(280,103)→plane1(280,146),62frames;
plane1(280,136)→plane0(280,96),58frames.
Both directed edges activate from the capture's actual grounded seed in the
complete cardinal graph. Transition playback is reference evidence only; fresh
Snes9x parity remains unproved. Old reference-state high-side label was wrong and
is NOT silently substituted for the pinned capture.

Validator v2 with compiled signed ALTPHM3 **exit1**:
1,210/1,248 required walkable placements; plane denominators[550,698];38missing;
76overlap cells;12/12fallback placements;361solved/21unknown BG2 walls;
one runtime-structure conflict record(count4);8compiled missing,65mismatches.
Directional inventory:6,432edges;2,856continuous,80effective seam conflicts,
1,162missing bases,4missing local sources,749unresolved contact ownership.
Other boundary/independent-occluder statuses remain explicit. Solver's broader
potential support scope[550,3506],0missing, is **not** substituted for doorway
coverage. No validation gates weakened. More conflicts are exposed, not hidden.

Preservation v2 gates with each packet's own immutable profile/inputs:
060028711/711support365/52walls0conflict records;060032711/711387/55walls1record;
060034711/711387/55walls1record;door060043711/711399/62walls1record;
0610321556/1570support858/0walls0records. All exit1. Before/after live corpus
comparison proves these packets are unchanged by this patch.
Reference055/060/061 using explicitly pinned062001 metadata:439/439,711/711,
1568/1570support;1391/1,391/66,894/12walls;all exit1. These are cross-context
rule checks, not a silent replacement of each fixture's original metadata.

## Corpus audit, independent attestations, unsupported denominator

Offline346contexts/319rooms, all346 audited;320attempted IDs, room017 unavailable/
unsettled. Explicit pinned062001 profile context. Failure class21contexts/21rooms,
27/27north-handler dispatches independently attested from matching final
ALTPRV1+atlas subtype2/31,0unproved/ambiguous claims.13,887changed plane records.
Affected contexts before/after:4307/4307solved walls,1089/1089unknown walls,
317→319structural conflict counts. Whole corpus39,008solved walls,15,829unknown,
2,473conflicts, support missing[6022,0]. Each context has16,384 BG/plane usages,
explicit local/base failure reasons. Nondefault/dynamic states and historical
door entry continuity not enumerated; full doorway validation outside the
declared fixtures is not claimed. Other semantic/ownership gaps remain blockers.

Own-profile gameplay corpus124packets:87missing complete sidecars,7stale or
unsupported replay,30accepted. All30 re-solved before/after. **Only room062 and
room062001 change** (1100each);28other accepted packets unchanged.
Both-BG totals28,159solved walls,1393unknown;conflicts584→588;support missing
[437,3628];1934placements missing local metadata. Counts include explicitly
unobserved/unsupported usages, not a claim of solved geometric coverage.

## Tests, commands and artifacts

Modified/new repository files for THIS task only:

- `remaster/runtime/frame.h` (small detection change within shared dirty file)
- `remaster/tests/dungeon_stair_detection_test.cpp`
- `remaster/tests/dungeon_north_entry_test.cpp`
- `remaster/tools/ALttP/alttp_room_preview_adapter.c`
- `remaster/tools/ALttP/alttp_room062_support_review.py`
- `remaster/tools/ALttP/alttp_room062_support_regression.py`
- `remaster/tools/ALttP/alttp_room062_support_corpus.py`
- this report.

Artifacts root:
`/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/room062/`.
`room062-review.json` preserves hashes,state,commands,samples,all changed cells.
`before001.json`, `after001.json`, `after001.s9xrmf`, matching captured/recomputed
height PNG/PPM; `live-runtime.json`, `live-solver-input.raw(.attr)`, `live-state.json`,
`live-graph.json`, `review-map.bin`, `validation-v2.json/.svg`.
`reference062.raw(.attr,.prov,.state.json)`;`upperroute.raw.route.jsonl`;
`seeded_adapter.c` records explicit research start,`seeded-renderer` executes it.
`offline-corpus/corpus.json`,per-context changes;`live-corpus/corpus-summary.json`,
all own-profile replay packets,`before-after.json`;`fixtures/`, `gate060028/`,
`gate060032/`, `gate060034/`, `gate060043/`, `gate061032/` full-room gate artifacts.
Images: `before001-captured-composed-height.png`,
`before001-recomputed-composed-height.png`,
`after001-captured-composed-height.png`,
`after001-recomputed-composed-height.png`. Grayscale0..100height review, not art
changes or a replacement for fresh original/GI gameplay.

Compile/run:

```sh
ROOT=/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_live_height_repair_probe.cpp -o "$ROOT/room062-probe-after"
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_runtime_room_heights.cpp -o "$ROOT/room062-solver-after"
c++ -std=c++17 -O2 remaster/tests/dungeon_north_entry_test.cpp -o "$ROOT/room062/north-test"
"$ROOT/room062/north-test"
python3 -B remaster/tools/ALttP/alttp_room062_support_regression.py "$ROOT/room062/before001.json" "$ROOT/room062/after001.json"
git diff --check
```

Review/validator exact command is retained in `room062-review.json`; preservation
gate exact orchestration in `$ROOT/room062/gate_preservation.py`. Corpus commands:

```sh
python3 -B remaster/tools/ALttP/alttp_room062_support_corpus.py \
 --corpus "$ROOT/diagonal-sets-priority" \
 --profile "$HOME/Library/Application Support/Snes9x/Remaster/frame_room062_001.s9xrmf.profile.toml" \
 --before "$ROOT/room062-solver" --after "$ROOT/room062-solver-after" \
 --rom build/remaster-geometry/room-preview-engine-v21/zelda3.sfc \
 --atlas build/remaster-geometry/alttp-atlas.sqlite --output "$ROOT/room062/offline-corpus"
python3 -B remaster/tools/ALttP/alttp_audit_live_height_repair.py \
 --captures "$HOME/Library/Application Support/Snes9x/Remaster" \
 --probe "$ROOT/room062-probe-after" --output "$ROOT/room062/live-corpus"
```

Pass: north-entry optimized+ASan/UBSan, stair-detection, observed entry lifecycle,
shared-face, transition-cache, geometry, obstacle-invariance, semantic diagonal
(40actual arbitrary extents5/7/9/12/20all flips), exact061032variable diagonal,
doorframe-runtime, doorframe-placement, palette-artwork;060028/032/034 exact
assertion probes,043full packet replay. New test covers multiple origins,24actual
authored rise/50configured signed fallback, upper entry source24/50 with signed
lower bases, transforms, cross-BG relations, real instance application, stale
pins and incomplete signature rejection. No arbitrary user-array scaling.

## Remaining blockers / smallest next action

The local floor-collapse failure class is repaired. **Room remains incomplete**:
required locals/support38, unknown walls21, structural/seam inconsistencies and
compiled coverage errors must be resolved from canonical usage/assembly/contact
evidence, not forced bases. Historical upper entry cannot be recovered from
previous-room0 and absent pins. Existing observed Module07/02 lifecycle passes;
no evidence justifies changing its invalidation or inventing an anchor now.
Restart parent-built app, reproduce actual room061 upper→room062 doorway with
sequential grounded support and transition capture, inspect both planes/cameras
and stairs/walls/obstacles/GI; retain entry pins and compare source actual height
with destination24relation. If predecessor is50, same-level doorway anchors high50
and signed24relationship puts lower26, not guessed0. That choice requires the
real observed transition, not this static packet. Do not hand off as a successful
room until complete v2 and gameplay gates genuinely pass.
