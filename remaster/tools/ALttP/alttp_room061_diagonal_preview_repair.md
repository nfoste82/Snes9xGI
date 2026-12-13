# Room061 / immutable 026: reviewable but incomplete

Effective runtime preview implemented; **user-authorized zero-based authored
overwrite completed 2026-10-08** (see final section). Complete-room v2 exits **1**. Do not approve the room or hand it
back as gate-passing capture work. Parent completed arm64 Release and Debug
builds and independent runtime regression verification. Fresh interactive
comparison remains pending.

## Pins and diagnosis

Newest available complete gameplay packet: `frame_room061_026.s9xrmf` in
`~/Library/Application Support/Snes9x/Remaster/`. Companion `_025` is a second
camera position using the same immutable profile. Older complete packets exist
through `_006`, but have older metadata. Both selected pins have ROM SHA256
`66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb`,
profile serialized FNV `f74055715c8f06ed`, profile SHA256
`a5c5768d768db4a524ad56366e1ed028dab18acfccc26f46f278da8e253ae071`.
Current profile was byte-identical when inspected, including all four diagonal
arrays; it was **not substituted** into the selected replays.

026: room97, settled submodule0, collision mode0, Link `[594,3167]`, plane0,
scroll `[512,3073]`, both graphics bases16384, both complete PPU maps size3,
configured rise50. 025: Link `[654,3345]`, scroll `[534,3238]`.
All input/template/profile sidecars exist. WRAM/PPU full-map comparison passed.
Matching captured BG pixels:112587/112531 for026/025. Input digests, including
packet, state, template and entire VRAM/map blob, are in `diagonal-review.json`
and `replay-manifest.json`; never identify a changed state by room ID alone.

Failure class: high-diagonal handler outputs had authored local arrays but no
activated structural wall role. Existing final-word diagnostic ownership saw
the stepped columns; it did not promote them into runtime geometry. The local
arrays also reused half-speed `ceil((14-x-y)/2)` relief across successive bands,
which cannot join the neighboring unit-slope cardinal walls. A constant room
offset cannot correct this repeated-band discontinuity.

ROM source table is at SNES80:9b52 (file0x1b52). Verified handler09..14 emits
five-word columns stepped(+1,-1) or(+1,+1), minimum6 repetitions; handler15..20
is a separate LOW diagonal and remains untouched. Room061 final high template
offsets0x470/0x484 and reverse-order0x47a/0x48e. Overwritten end words remain
unclaimed; surviving bounded companion strips can retain ownership.

Canonical five-word order for0x470:

| band | word | identity | authored span | effective preview local span |
|---|---|---|---|---|
| cap |0880|a4aa6ebd24fefeb7|0..5|41..48|
| upper face |0881|503ab068dfa941d3|0..7|33..47|
| middle |089a|3bc2b767d36c52c3|0..7|25..39|
| foot |089b|31aba23efb31666b|0..6|24..31|
| floor trim |10ab|1a032ad7756c49db|0|unchanged|

Thus the duplicate503 ID is one upper-face seam, **not** the distinct terminal
cap artwork. The actual canonical artwork is rendered in
`canonical-cap-upper-middle-foot-artwork.png`. A user question remains: was the
fourth named seam intended to mean503's upper face, or the distinct a4aa cap?
No authored overwrite is justified by that duplicate. The runtime assembly
preview includes the structurally proven cap without changing its authored data.

## Shared rule and effective representation

Only ROM-owned high-diagonal placements participate. Both authored cardinal
perimeter template cross-sections (0x2e8 and0x2c8) must independently reproduce
three exact unit-slope8-pixel bands and agree on the foot datum. In these pins
the foot sample is24; **it is not derived from configured rise50**.
Explicit floor/obstacle/stair/door usage vetoes promotion. Missing arrays,
disagreeing cross-sections and ambiguous repeated row ownership are rejected.

For canonical band `r=0..3`, proposal:

```
local(x,y) = foot + clip(31 - 8*r - x - y, 0, 24)
```

H/V flips select canonical band and transform sampling, not authored arrays.
The solver extends this exact clipped function at seams (the last derivative
alone misses clipping-boundary steps). Bases still come from the existing
signed support/structural constraint solve; no neighbor flood, guessed base,
hash/room whitelist, staircase or door reinterpretation is added.
Map-local arrays survive cache/source-room replay and are installed using
existing `hasPlacementHeight` packet representation. Instances split by placed
cell; identities/flips must match producer evidence and base must be solved.
Asset metadata, normals, emission, authored arrays and floor trim are unchanged.

Example canonical first rows, room-local cells:

* `(11,4)` cap: `[5,5,5,5,5,5,5,5]` → `[48,48,48,48,48,48,48,48]`, base0.
* `(11,5)` upper: `[7,7,6,6,5,5,4,4]` → `[47,46,45,44,43,42,41,40]`, base0.
* `(11,6)` middle: same old row → `[39,38,37,36,35,34,33,32]`, base0.
* `(11,7)` foot: `[6,6,4,4,3,3,2,0]` → `[31,30,29,28,27,26,25,24]`, base0.
* Mirrored `(52,5)` has the same canonical local array; display H flip reverses it.
* Reverse `(11,46)` has base-1 from existing structural constraints, **not**
  forced to0: its displayed right seam exactly meets adjoining cardinal band
 32..39. Pixel-center unit-step joins need not mean identical adjacent samples.

Residual: preview-owned edges976 across two planes:354 continuous,460 independent
support/occluder,80 missing neighbor placement base,56 missing neighbor local,
16 incompatible-facing boundaries,10 unresolved ownership; **zero preview
effective seam conflicts**. These are not all122 fully sealed assemblies.
Unmarked detail is not independently reauthored; the proposed shell replaces
effective local height on proven bands only. Detailed relief proposals require
later region-mask review, not blind authored array copying.

## Results and blockers

Both selected immutable camera replays:

* BG2 solved/unknown walls704/8 →826/8; solver conflicts0 unchanged.
* BG1 solved/unknown496/14 unchanged, solver conflicts0.
* All122 preview placements have solved bases; configured stair fallbacks0.
* Solver support-base coverage1570/1570, plane denominators[1570,0]. No plane
  overlap here; independent-plane regression coverage remains in room060.

Complete-room v2:1556/1570 effective supports; **14 missing local metadata**,
not missing solved bases. Fallback118/118; BG2 unknown walls8. Whole-directional
inventory16384 cells (2BG×2planes×4096),2688 wall-plane placements,10752 wall
edges:38 conflicts,4270 missing edges outside proved preview contacts.
Marked door placements24/28 solved. No compiled placement map for the live pin.
Geometry/support conflict lists empty; room success false.

The complete doorway/stair graph is reused **only after exact ALTPAT1 SHA256
equality** (`78e69aea4a4d8e5ff1989269e67477cc407a7b5ab8c961f76f60579b452a2b7f`).
Its original reference state is retained as `source_graph_state`; live seed is
explicitly repinned and missing exact-live transition/gameplay parity recorded.
This is not new complete movement proof for all dynamic states.

Existing full reference fixtures with this immutable profile and compiled
ALTPHM3 maps:055 support439/439, walls1391/1, conflicts0;060 support711/711,
walls399/62, conflict1;061 support1556/1570, walls826/8, conflicts0. Every v2
fixture exits1; these preexisting blockers were not guessed away.

Available live corpus:87 packets,34 complete replays across041(4),060(21),
061(9);53 unsupported missing full input/profile sidecars,0 refused complete
inputs. Corpus is explicitly **research replay with the selected immutable
026 profile**, not silent substitution/approval for older captures. Nine061
packets each have122 preview placements (244 plane records);041/060 have0.
This is3 rooms, not all320 rooms or every switch/water/door state. Missing
template/state/graphics coverage remains outside this corpus.

## Reproduce

Use an existing, verified output parent; no captured input may be overwritten.
Local artifact root in this run:
`/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode`.
Python tooling requires Pillow (the run's `diagonal-venv/bin/python` has it).

```sh
ROOT=/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode
CAP="$HOME/Library/Application Support/Snes9x/Remaster/frame_room061_026.s9xrmf"
ROM=build/remaster-geometry/room-preview-engine-v21/zelda3.sfc
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_live_height_repair_probe.cpp -o "$ROOT/diagonal-probe-after"
"$ROOT/diagonal-probe-after" "$CAP" "$ROOT/diagonal-after026"
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_runtime_room_heights.cpp -o "$ROOT/diagonal-solver"
python3 -B remaster/tools/ALttP/alttp_replay_live_height_evidence.py "$CAP" \
 --solver "$ROOT/diagonal-solver" --rom "$ROM" --output "$ROOT/diagonal-validation"
python3 -B remaster/tools/ALttP/alttp_diagonal_preview_review.py --capture "$CAP" \
 --rom "$ROM" --output "$ROOT/diagonal-validation" \
 --before "$ROOT/diagonal-before026" --after "$ROOT/diagonal-after026" \
 --complete-graph build/remaster-geometry/surface-audit-room-local/room-061-doorway-graph.json
c++ -std=c++17 -O2 remaster/tests/dungeon_diagonal_preview_test.cpp -o "$ROOT/diagonal-test"
"$ROOT/diagonal-test" "$CAP"
```

Before artifacts were produced with the pre-change probe binary, not by
resetting this shared worktree. Exact validator invocation is recorded in
`diagonal-validation/diagonal-review.json`. Review packets:
`diagonal-after026.s9xrmf`, `diagonal-after025.s9xrmf`; immutable captured and
recomputed grayscale PNGs live in `diagonal-validation/`. Open the review packet
via Open Remaster Frame and Height view; it is a proposal, **not capture approval**.

Corpus command uses `alttp_audit_doorframe_corpus.py` with `--captures` the live
Remaster directory, `--solver "$ROOT/diagonal-solver"`, `--profile "$CAP.profile.toml"`,
`--rom "$ROM"`, `--output "$ROOT/diagonal-corpus"`. Full fixture command uses
`alttp_run_runtime_height_fixtures.py` with `--fixtures
build/remaster-geometry/surface-audit-room-local`, same solver/profile/ROM and
existing `diagonal-fixtures` output directory.

Tests: independent Python preview2 tests and new122-placement transformed/runtime-packet test pass, including
partial overwrite, isolated art, repeated-row ambiguity, door veto,
cross-section disagreement and serialized profile immutability. Existing
geometry, template-wall, complete-assembly, cross-BG support, terminal-corner,
perimeter-flank, small-stack, doorframe runtime/placement tests pass. Validator
23 tests pass. Pinned room060028/032/034 probe assertions pass unchanged.
`git diff --check` passes. Parent independently compiled and passed the
122-placement regression and built arm64 Release and Debug after the indexed
preview follow-up. No fresh interactive gameplay comparison performed.
Parent inspected the before/after026 composed-height PNGs. Image inspection confirms a
continuous preview slope in026, not correctness of every seam/state.

Smallest next actions: parent build for inspectable preview, user confirms the
duplicate seam/cap intention, then review canonical region/detail masks before
authorizing any authored overwrite. To approve the room, separately implement
missing semantic locals/ownership and exact-state transition parity and clear
all complete-room gates. Future authored proposal is the derived clipped ramp
above (with reviewed detail regions), **do not apply it without approval**.

## Indexed application follow-up

Parent reports Release and Debug builds passed and inspected continuous026
before/after ramp. Final builds remain with parent after this follow-up.
`frame.h` preview pass now builds heap-backed4096-cell pointer indices once
for each current/source map, preserving first matching entry and all existing
ownership/base/flip checks. Both-empty preview maps skip the entire additional
pixel pass and index allocation. Per-pixel preview lookup is constant-time,
instead of scanning122 entries. Explicit screen-coordinate casts follow
nonzero/signed dimension and pixel-span bounds; the reported size_t-to-int
warning is eliminated (narrow test compiled with `-Wshorten-64-to-32`).

Indexed026 replay packet is **byte-identical** to `diagonal-after026.s9xrmf`.
122-placement runtime/profile-immutability regression passes. Small-stack test
now explicitly exercises a nonempty indexed preview;512/544KiB worker budgets
pass with both `-O2 -DNDEBUG` and `-O0 -g`. Root/captured profile SHA256 remains
`a5c5768d768db4a524ad56366e1ed028dab18acfccc26f46f278da8e253ae071`.
Complete-room v2 rerun still exits1, with unchanged geometry/blockers.
`git diff --check` passes. Follow-up files: `remaster/runtime/frame.h`,
`remaster/tests/dungeon_small_stack_test.cpp`, and this report.

## User-authorized zero-based authoring (2026-10-08)

User approved the visual four-band assembly, explicitly including the distinct
`a4aa6ebd24fefeb7` cap, and requested overwriting its canonical heights starting
at zero. This supersedes the earlier approval questions/prohibitions above;
it does **not** approve complete-room coverage.

Only four `height` arrays in `remaster/profiles/ALttP/alttp-profile.toml` changed:
foot `31aba23efb31666b` **0..7**, middle `3bc2b767d36c52c3` **1..15**,
upper `503ab068dfa941d3` **9..23**, cap `a4aa6ebd24fefeb7` **17..24**.
Canonical row order remains cap/upper/middle/foot (`r=0..3`), with
`height(x,y)=clip(31-8*r-x-y,0,24)`. This subtracts the common runtime foot
datum24 from the entire assembled shell, not each tile's minimum. Cap clipping
is retained; all three vertical pixel-center seams descend by exactly one at
all eight samples. Normals, roles, sampling, masks, settings, trim, and every
unrelated asset/byte remain unchanged. No backups, immutable capture sidecars,
semantic JSON, runtime code, or staged/index content were modified.

Before editing, current profile SHA256 exactly matched immutable026:
`a5c5768d768db4a524ad56366e1ed028dab18acfccc26f46f278da8e253ae071`.
Updated SHA256: `d991dc00da1bed28ad4db6e925711efa8f59c8bed84ead693028f2055cac92ef`;
native serialized FNV: `cd07b5fd34b6ee48`. Existing native profile validator
passed strict load/serialize/parse and canonical reserialization equality:
schema21,206 assets,205 height layers,183 normal layers. Full TOML and byte
comparison against the inspected pre-edit snapshot passed after excluding
exactly the four approved height lines.

Explicit `--research-profile` replays with the freshly compiled existing runtime
solver checked025 and026. Each complete runtime result is identical to its own
old-profile baseline except profile identity, including122 preview placements
(244 independent-plane records), all bases, arrays, transformed ownership,
support relationships and directional geometry. Current preview does **not**
depend on the four old local array values: it requires their presence, then
replaces them with the ROM-owned shell derived from both cardinal sections.
It still uses cardinal foot24, so effective spans24..31/25..39/33..47/41..48
and approved placement seams remain unchanged. **No runtime adjustment needed.**
Outside proven preview placements the canonical zero-based authored arrays apply;
this check is not proof of every other room/state usage.

Complete-room validator was rerun through the existing review tool with the
complete collision-matched doorway graph, linked snapshot, updated research
profile, state and runtime solution (no compiled map exists for this live pin).
Exit**1** unchanged:1556/1570 valid supports,14 missing local sources,
plane denominators[1570,0], no overlap,118/118 fallbacks,826/8 solved/unknown BG2
walls, no solver constraint conflicts; directional inventory2688 wall-plane
placements/10752 edges retains38 conflicts and4270 missing edges. Validation
JSON differs from prior only in input/profile pins. Room remains **reviewable
but incomplete**; fresh interactive gameplay comparison remains unperformed.

Artifacts under the preapproved temp root: `diagonal-zero026/` (research replay,
complete v2 JSON/SVG, exact validator command in `diagonal-review.json`),
`diagonal-zero025/`, `diagonal-zero025-baseline/`, and
`diagonal-zero-verification.json`. Existing native validation and narrow exact
comparisons passed; `git diff --check` passed. No app rebuild needed.
Reload **View > Load Remaster Profile... > remaster/profiles/ALttP/alttp-profile.toml**
for live use/authoring. Immutable Open Remaster Frame packets retain their
captured metadata; do not replace their profiles to simulate a fresh capture.
