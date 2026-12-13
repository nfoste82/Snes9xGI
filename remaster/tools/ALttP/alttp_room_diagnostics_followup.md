# 060/live016+020 and 061/live007: reviewable but incomplete

Diagnostic-only follow-up. No profile generation/updates, no runtime-height repair,
no UI/renderer edits, no Xcode build, and no room approval.

## Root causes and observer fix

* `d.wall` previously required the solver's `Surface::Wall`. Deferred authored
  assembly members disappeared from arrows/labels even when their exact ROM
  footprint survived. Recognition now stores separate diagnostic ownership in
  `Placement`, never promotes a solver role or adds a height constraint.
* Height-graph `bad` previously wrote distance `-2` and erased floor IDs. A height
  contradiction is not evidence of contradictory structural tile paths.
  `heightConflict` is separate; an identified support component with unknown base
  can terminate a structural tile count. Path conflicts still require disagreeing
  floor identities/counts on required branches. Missing branches remain `-1`.
* Plateau/backdrop singleton nodes previously acquired floor IDs. IDs now derive
  from reproduced support components. BG1 requires its OWN floor role as well;
  it cannot borrow BG2 artwork classification. Special/pit bytes are not `00`.
* Clipped diagonals are tested independently of the solver's deferred role.
  Monotone authored height derivatives take precedence. Consistent significant
  authored XY normals are fallback axis evidence ONLY on ROM-owned members;
  reviewed east/south reference normals point downhill, so uphill is opposite.
  Flips transform both. Defaults/roughness/sign conflicts remain axis unknown.

Runtime uses no working-directory JSON. Template layouts come from pinned USA
`dungeon.c`: handlers01/02,61/62 perimeter faces and surviving trim-free strips;
05/06 columns;3a/3b and76/77,81..84 decorations; subtype2 outer corners;09..20
diagonal five-cell columns stepped(+1,+/-1). Diagonal ownership requires three
exact rows in two consecutive columns; overwritten members are not admitted.
Explicit flat zero floor, obstacle and stair roles veto diagnostic wall membership.
Same-axis continuation across differing known template ownership stops unknown.
Diagonal point contacts require both intervening cells to be owned wall/support.
There is no nearest-floor search, artwork matching, plane merging, or seam-height
requirement for the diagnostic count.

## API for renderer owner

Existing `wall`, `uphillDirections`, `lowerFloorDistance`, floor IDs/bases and
per-pixel two-plane vectors are unchanged. New runtime-only fields:

* `heightConflict`: display independently of the count; do not replace numbers
  with `!` solely because absolute height failed.
* `axisUnknown`: explicit marker required where wall=true but no proven axis.
* `wallSource`: None/AuthoredRole/RomAssembly; `wallTemplateOffset` records proof.
* `planeObserved`: enumerated scope, NOT upper/lower elevation. Projection picks
  the sole observed plane if neither has solved visual base; two observed planes
  with no visible-base proof remain ambiguous, never selected by Link/nearest.

`lowerFloorDistance=-1` means missing structural path, `-2` path conflict. A known
count may have `lowerFloorBase=255`. No serialized frame/map format changes.

## Complete-room diagnostic counts (current backup)

|input/BG/plane|walls before→after|axes before→after|counts before→after|after unknown/path conflict|
|---|---:|---:|---:|---:|
|060/016 BG2/0|367→991|367→929|192→502|489/0|
|060/016 BG2/1|367→991|367→929|0→0|991/0|
|060/016 BG1/0|243→352|243→336|0→0|352/0|
|060/016 BG1/1|243→352|243→336|0→176|176/0|
|061/007 BG2/0|558→1000|558→846|470→291|709/0|
|061/007 BG1/0|494→632|494→510|400→222|410/0|

Reduced061 numeric coverage is intentional: isolated plateau nodes are no longer
accepted lower floors; template joins without ownership proof stop. It is not a
height-solver regression.060 BG1 previously marked every243 wall on EACH plane as
distance conflict; now267/251 diagnostic members expose HEIGHT conflicts separately.
061 plane1 is unobserved; it receives no floor/count.060 bridge BG2(47,18) remains
plane0 ID8869/base50 and plane1 ID12972/base0. Both survive independently.

Exact added/deferred hash-coordinate inventories are printed by the probe.
Notable061 newly visible hashes:31aba23efb31666b (mixed feet,14 placements),
3bc2b767d36c52c3 (full faces,34),503ab068dfa941d3 (caps,32),
a4aa6ebd24fefeb7 (authored caps,32). For example lower-left diagonal members at
(4,38),(5,39)..(11,45) are3bc;503 at(4,39)..(11,46);a4 at(4,40)..(11,47).
References are remaster/tools/alttp-reference-wall-templates-v1.json, but no profile edits
or calibrated heights are synthesized. Deferred end caps503 at(3,13),(60,13),
(3,38),(60,38), and a4 at(3,12),(60,12),(2,13),(61,13),(2,38),(61,38),
(3,39),(60,39) lack surviving ownership proof and remain unclassified.
Straight assembly-only examples:a19ae88181451d61,2ff1e249201dfe5b,
40ea00e78742379c,bda012c4f7a49a2b,d00ecd4b62335cb1; all exact occurrences
and residuals are in probe output, not inferred hash-wide classifications.

060/020 full-room counts match016; its viewport shows412 identified walls but
334 visible-plane unknown/ties. Labels remain unknown when both planes disagree.
The supplied060 inputs contain no newly recognized3bc/503/a4 diagonal hashes;
do not claim the user's specific bottom-left diagonal fixed without a matching
complete capture identifying that placement/camera. Existing020 is not that crop.

## Tests, gate and visual scope

Portable diagnostics, template recognition, geometry, mixed floor, disconnected
plane, debug-view and remaster smoke tests pass; diagnostic ASan/UBSan passes.
Tests include clipped diagonal end-to-end tile count, flips, conflicting height
with known count, unknown axis, plane isolation/pits, role-deferred ownership
without height arrays, overwritten words, and unchanged serialization.
Read-only probe strips observer fields and asserts exact parity of visible,
plane, structural, mixed-floor, fallback arrays and structural conflict totals:
PASS both BGs for060/016,060/020,061/007.

Mandatory complete-room validation-v2 rerun with the current backup, complete
ALTPPD1/ALTPAT1 fixtures, state/doorway graphs, ROM and compiled ALTPHM3:
055 exit1 support439/439;060 exit1 support711/711,1 conflict,59 unknown walls;
061 exit1 support1552/1570,18 missing. No successful room claim or capture handoff.
These are existing geometry failures, not repaired by this diagnostic work.

Additional signed-pit test fails its pre-existing `schemaVersion==26` assertion;
the current frame format differs. It was not changed here. Capture-height test
is an argument-driven tool, not a zero-argument unit test. Xcode build deliberately
left to main. `git diff --check` passes.

Artifacts in /var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode:
diagnostics-060-after.txt,diagnostics-060-020.txt,diagnostics-061-after.txt;
diagnostic060/061.ppm/png (earlier render snapshots, not final API approval);
room-055/060/061-runtime.json/bin and matching validation-v2 JSON/SVG.
The images show newly labeled structural strips but also HUD/composited unknowns;
they are offline replay diagnostics, not fresh matching gameplay review.

Smallest next action: main consumes heightConflict/axisUnknown separately in UI,
then obtains matching complete bottom-left060 capture if this remains unlabeled.
Do not regenerate profiles or use a viewport packet to approve geometry.
