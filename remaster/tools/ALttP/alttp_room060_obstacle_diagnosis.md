# Room060 / 011 final state: reviewable but incomplete

No room approval. Mandatory complete-room validation v2 still exits 1.
No profile/semantic files were edited and no Xcode build was run.

## Two separate failures

- Captures012 and013 each contain four BG2 instances of both requested hashes.
  Their captured role is Unknown, local relief0..7, placement base0, effective
  height0..7, without a placement-local override. Capture014 has neither hash.
  These newer packets have no complete dungeon input/profile sidecars; they
  establish captured metadata/values, not room/camera/support parity.
- Pinned011 profile also has Unknown roles and no semantic group for either
  hash. At inspection time the HTML semantic JSON labels fd86d3ed217c0d03 as
  obstacle, but has no73caad274b5bb270 entry. Root TOML has neither explicit
  tile_role at these asset entries and has zero local arrays, unlike011's0..7.
  HTML semantics are not the runtime's loaded profile. Main agent owns compiler,
  metadata activation and preservation of all user-authored files.
- Setting BOTH roles to Obstacle in memory alone did not fix the old solver:
  plane0 remained unknown255, plane1 support0, visible0. Direct cardinal
  neighbors are reproduced ordinary support50 on plane0 but Unknown artwork;
  the old graph required classified Floor neighbors (except proven rail trim).
  The generic fallback also correctly skips cells occupied on another plane.
  Removing that safeguard would regress008; it is not the fix.

## Narrow general fix

`remaster/runtime/frame.h`: authored Obstacle may make a cardinal support-base equality
with a reproduced movement-component neighbor whose artwork is Unknown. Local
relief is NOT a seam label. Every contact participates in the ordinary constraint
solve; planes remain independent. No obstacle-to-obstacle flood, diagonal shortcut,
room/hash special case, flattening or collider ramp was added.

Exact011 final complete BG2 target denominator is8 (none on BG1):

| hash suffix | room-local cells | corrected plane bases | visible effective |
|---|---|---|---|
|73caad274b5bb270|(44,54),(45,54),(50,54),(51,54)|50 /0|50 + authored0..7 =50..57|
|fd86d3ed217c0d03|(44,55),(45,55),(50,55),(51,55)|50 /0|50 + authored0..7 =50..57|

Both obstacle roles are supplied ONLY in an in-memory experiment. Authored arrays
are unchanged. Without runtime role activation, the corrected code intentionally
still yields visible0. If a selected newly compiled profile has local0 instead,
the expected effective height is50, not57; no metadata compiler or solver should
invent missing relief. Thus compile/reload alone was insufficient for the pinned
old algorithm; updated runtime AND authored obstacle metadata are required.

## Automated validation and limits

- New `dungeon_obstacle_support_test.cpp`: unknown support artwork with local3
  does not bias obstacle base50; obstacle relief0..7 survives four flips and frame
  application without an override; overlap50/0; Unknown usage is not auto-lifted;
  isolated obstacle remains unresolved.
- New `alttp_obstacle_height_probe.cpp`: read-only packet/profile inspection plus
  exact011 complete-map experiment with pinned packet/input/profile SHA256 and
  assertions for all8 placements. Does not recompose the mismatched011 packet.
- Ten narrow portable dungeon tests pass; exact005,008,011 pass, preserving BG1
  lower walls16/8/0, independent bridge/underpass50/0, caps74/0, corner26/66 and
  complete880-wall chains. Validator/compiler Python20 tests and diff--check pass.
- Required fixture runner executed with complete ALTPPD1, ALTPAT1, doorway graph,
  state, immutable011 profile copy, supported ROM and generated ALTPHM3. Room060:
  supports711/711, planes[437,274], missing0, overlap24, fallback90/90, walls880/880,
  unknown walls0, conflict records0, directional conflicts0/9744, missing bases241,
  unresolved ownership849, mixed-floor unknown7/conflicts0. Exit1. Other rooms:
  supports439/439 and1570/1570, unknown walls4 and40; both exit1.
- This gate uses the immutable captured profile WITHOUT the experimental role
  mutations. The target fix's numeric proof is the separate exact8-placement
  in-memory regression; main must rerun the complete gate on the activated
  candidate. No authored profile was generated here.

Artifacts: `/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/obstacle-support-review/`
contains runtime JSON, ALTPHM3, validation JSON/SVG for055/060/061, fixture input
manifest/profile copy, exact005/008/011 logs and obstacle experiment log.

Next: main compiles the user's semantic metadata while preserving their intended
local arrays, verifies BOTH obstacle roles in the selected runtime profile, builds
the runtime change, reloads that profile, and reruns complete validation v2.
Only after a zero gate can the room be handed back for matching gameplay review.
No fresh visual validation or screenshot-aligned011 claim is made here.

## Actual metadata-updated candidate gate (follow-up)

**Blocked by conflicting geometry evidence; do not promote this candidate.**
Validated `build/remaster-geometry/alttp-profile-metadata-updated.toml` unchanged
with the new runtime rule, complete matching ALTPPD1/ALTPAT1 fixtures, doorway
graphs/states, supported ROM and generated ALTPHM3. All three v2 gates exit1.
Pinned candidate SHA256:
`eb84c3d435875bf79a15acbf21d98459de52e381e939ddc80620eb320a32bbaf`.
The fixture manifest confirms the candidate did not change during the run.
Compiler report's earlier SHA6bfad871... predates main's candidate-only role edit;
the gate records the actual post-edit bytes, not that stale report digest.

| room | required supports solved | plane denominator | solved / unknown BG2 walls | directional conflicts | missing bases / ownership | mixed unknown |
|---|---|---|---|---|---|---|
|055|439/439|[439,0]|1606 /4|23|8644 /882|20|
|060|0/711|[437,274]|480 /540|0 (unsolved seams are missing)|4382 /412|57|
|061|1570/1570|[1570,0]|810 /158|22|4316 /210|172|

Room060 has711 missing required supports, one conflicting geometry component
with879 invalid nodes and28 equality mismatch records (not879 independent
contradictions). Runtime structural_conflicts879. No compiled-map identity errors.
Overlap24 remains enumerated but NO50/0 overlap solution is proved. Fallback
denominator0/0 is not an improvement: support solving failed before border
enumeration. Mixed-floor conflicts0 do not erase57 unknowns. Directional
denominator10864; missing records4794. Effective-height solved placements480.

### Direct actual obstacle evidence

Both requested hashes load as `tile_role=obstacle`; fd86 also belongs to obstacles.
Both preserve canonical local arrays0..0. On all eight target BG2 cells in the
pinned011 final maps (same coordinates as table above), gameplay attributes are
0x27/0, BOTH solved plane bases are unknown255, visible base unknown255, fallback0.
Ordinary adjacent floor contacts are now classified Floor but their own bases are
also unresolved. New support rule cannot attach to a contradictory support graph.

Therefore **the actual candidate does NOT establish effective50**. Fifty is the
expected `solved support50 + local0` only once a consistent support solve exists.
At runtime these unknown placements retain their baked defaults; zero local
relief and no placement offset would remain0. Sentinel255 is UNKNOWN, not an
effective height. Do not claim obstacle activation succeeded merely from role
presence. No actual profile/candidate was modified to force50.

Exact final011 context also fails: BG2 walls480/540, structural_conflicts883,
missing support[437,3628] within its broader[1581,3628] scope; BG1 walls0/338,
structural_conflicts1092. Prior west chain42, corner26/66, caps74/0 and
bridge50/0 reference placements all become unresolved in this candidate.
These are final-sidecar numeric comparisons, not recomposition of old011 packet.

### Compiler geometry concerns (not an obstacle-rule regression)

Read-only comparison confirms26 changed local height arrays versus current root,
110 versus pinned011. Zero normal changes/settings preservation does not imply
height-geometry preservation. Actual root->candidate examples:

-2ff1e249201dfe5b:32..39 ->0..7
-d00ecd4b62335cb1:32..39 ->0..7
-a19ae88181451d61:40..47 ->0..7
-25b414f2340a85a6:33..47 ->0..7
-ba4694946b93ee92:17..31 ->0..7
-03d2ddebca7395fb and1a032ad7756c49db: Wall0..7 ->Floor0

The first complete-room conflicting edges include plane1 placements(61,29),
(61,30),(60,30),(60,31),(59,31). Exact011 final maps at those same positions
include the three overwritten wall identities above; mismatches include24-unit
disagreements. They merit authored local-profile/seam review, not clamping.

An explicitly labeled in-memory diagnostic restored all26 root height arrays
while retaining candidate roles/groups. It STILL failed final011 BG2: walls480/540,
structural_conflicts833, same missing support[437,3628], obstacles unresolved.
Thus those array overwrites are meaningful risks but not established as the only
cause; broader semantic reclassification/contact changes also need inventory.
No diagnostic variant was written as a profile, map or approved result.

Artifacts are in the sibling `obstacle-support-review/candidate/`: pinned input
manifest/profile copy, full runtime JSON/ALTPHM3/validation JSON/SVG for all three
rooms, `audit.txt`, `actual011.txt`, and `original-heights-experiment.txt`.
Read-only audit helper: `remaster/tools/alttp_obstacle_candidate_audit.py`. Probe now
supports `candidate011-final-sidecars` without changing its loaded metadata;
the original pinned-profile regression mode remains intact.

No additional runtime rule changes or Xcode builds in this follow-up. Main reports
Debug passed and Release pending; neither establishes room geometry. Smallest next
action: reconcile compiled semantic roles/local-profile overwrites with accepted
wall geometry and inventory the28 contradictory equalities, then regenerate a
separate candidate and repeat the complete gate. Manual load is NOT an approval
or a successful obstacle50 test with the current candidate. No fresh visual review.

## Source-preserving activation integration (latest)

**Room060: reviewable but incomplete.** The candidate-wide contradiction is now
resolved without changing root/JSON or weakening the runtime seam solver.
New candidate: `build/remaster-geometry/alttp-profile-metadata-activation.toml`,
actual post candidate-only73ca obstacle edit SHA256
`c9b4074ddb001418c99d927e8673ef3ccca08d91273c52097c516cdd3f23f96f`.
The failed generic metadata-updated candidate is unchanged and remains evidence.

### Why merely restoring26 arrays did not work

Role-isolation experiments on exact011 final maps retained root arrays throughout:
removing new Floor roles still failed, removing new Obstacle roles still failed,
but removing new Wall roles restored880 solved walls/0 conflict/zero missing
support and obstacle50/0. The explicit global wall labels promoted previously
unclassified absolute-profile pieces outside the bounded ROM-template assembly
that owns their usage. Exact contacts implicated in the28 mismatch inventory:
plane1(61,29)->(61,30), (60,30)->(61,30), (60,30)->(60,31),
(59,31)->(60,31), with additional reciprocal/duplicate records. Identities include
a19ae88181451d61 (40..47), d00ecd4b62335cb1 and2ff1e249201dfe5b (32..39).
At(61,30),(60,30), intact bounded assembly evidence is absent despite classified
endpoints elsewhere. The contradictory24-unit joins remained with root arrays
because the new global role, not just the array rewrite, added these contacts.
Floor reclassification is a separate incompatible contract for03d2ddebca7395fb
and1a032ad7756c49db, which already have explicit authored Wall roles/local0..7.

### Principled opt-in compiler integration

`remaster/tools/alttp_atlas_profile.py --preserve-authored-geometry` now:

- Preserves EVERY existing height array, including zero placeholders; normals,
  occlusion/emission and settings remain invariant. Does not downgrade schema.
- Keeps explicit source tile roles and existing structural group contracts.
  Conflicting annotations are deferred and reported, never silently replaced.
- Defers a newly global Wall/Corner annotation on existing NONZERO unclassified
  relief: this is assembly-only authored geometry until ownership or intentional
  reauthoring resolves the usage. Runtime exact-template recognition remains
  active. New unknown zero-local roles and obstacles still activate.
- Default remains false: prior explicit geometry regeneration workflow remains.
  No room/hash allowlist and no selective deletion of validator failure records.

Nine expanded annotations are deferred in the generated report: the two explicit
Wall->Floor conflicts above plus25b414f2340a85a6,2ff1e249201dfe5b,
361720bd8d468d37,a19ae88181451d61,a9b6cfd6b17c9385,ba4694946b93ee92,
d00ecd4b62335cb1 as newly global wall/corner on existing absolute relief.
916 raw/980 expanded annotations;971 retained after those9 explicit deferrals.
Group additions184 floors,19 walls,42 obstacles.73ca obstacle is candidate-only.
Compiler report digest predates that one candidate edit; fixture manifest records
the actual bytes. Four layer-change counts versus current root are ALL0;
settings preserved; source/candidate schema18/18. Regeneration workflows remain
tested, including source schema28, and do not modify the input.

Reproduce generation (then add73ca role to NEW candidate only):

```sh
python3 -B remaster/tools/alttp_atlas_profile.py \
  --atlas build/remaster-geometry/alttp-atlas.sqlite \
  --source alttp-profile.toml \
  --output build/remaster-geometry/alttp-profile-metadata-activation.toml \
  --report build/remaster-geometry/alttp-profile-metadata-activation-report.json \
  --preserve-authored-geometry
```

### Actual activation geometry and mandatory gate

Exact011 final8 target placements now ALL have plane bases50/0, visible base50,
authored local0..0, effective50..50, no fallback. The activation probe asserts
all8 plus independent bridge50/0, cap74/0, west chain42 and corner26/66.
Exact011 broader support scope[1581,3628] has zero missing/zero conflicts.
BG2 walls880 solved/50 unknown. The newly classified50 unknown walls have local
zero arrays (e.g6653847a2b03b492 at34,15, attr2/0) and no proved structural datum;
zero height metadata alone is not solved geometry.

Complete-room v2 still exits1 for all rooms; this is NOT a room approval:

| room | support / planes | walls solved / unknown | directional conflicts | missing bases / ownership | mixed unknown |
|---|---|---|---|---|---|
|055|439/439 [439,0]|1542 /4|23|8356 /1082|20|
|060|711/711 [437,274]|880 /50|0|2345 /527|7|
|061|1570/1570 [1570,0]|746 /176|22|4104 /250|96|

Room060 overlap24, support missing0, runtime/component/equality conflicts0;
effective placements1689, fallback22/22. BG2 unknown50 is an honestly increased
classified denominator versus pinned011's880/0. No missing/conflict statuses
were normalized away. Additional compiled-map checks report36 mismatches and8
missing entries. Examples: c9254894bb09de73(59,15),810d672fdabc4677(56,25),
ba4694946b93ee92(44,59) have attr2/0 and runtime visible lower support0, upper
base unknown. Validator independently proposes upper fallback50 there using the
narrow doorway scope, while runtime excludes a collider if ordinary occupied
support exists on another plane in its broader room solve (accepted008 rule).
An eight-cell set includes ccdfce079b151621(46,9) attr0x1c/2. These scope/contact
disagreements remain failures, not permission to overwrite lower support or fill
the compiled map from validator suggestions. The validator now also excludes
fallback for occupied support present in its OWN enumerated either-plane scope;
new regression protects that rule, but broader-scope differences remain explicit.

User decision is required for the9 deferred semantic contracts and authored local
profiles/ownership for newly declared zero-height walls. Do not "fix" those by
generic ramps in activation mode. Automated obstacle50 proof is real; room-wide
wall/ownership/publication proof is still incomplete. Manual loading can activate
the metadata but is not an approved capture handoff while the gate is nonzero.

Latest artifacts: `obstacle-support-review/preserved/` contains complete runtime
JSON/ALTPHM3/v2 JSON/SVG, immutable activation profile and manifest, role-isolation
logs, `activation011.txt`, `activation-audit.txt`, exact005/008/011 test logs.
Ten portable dungeon tests, exact005/008/011,28 Python checks and diff--check pass.
No Xcode builds. No accepted runtime rules changed beyond the initial direct
obstacle support fix; experimental pit/floor changes were rejected and removed.
Main can continue its builds, but must report the remaining gate failures and
obtain fresh matching captures only after the whole-room gate is genuinely zero.
