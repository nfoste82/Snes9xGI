# Fresh060043 split-door runtime repair

Verdict: **room0x060/current captured state: reviewable but incomplete**.
The pictured east frame is repaired in actual packet reconstruction; room-wide
approval remains blocked. No app termination, profile/semantic edits, git index
or exclude changes. Parent completed arm64 Release and Debug builds after the
repair, both passing; independently reran the split-door runtime test and packet
sample preservation checker, both passing. Parent inspected both replay images.
`git diff --check` passed. Fresh interactive gameplay comparison remains pending.

## Pins and failure

Immutable artifacts in
`/var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/door060043/`.
Packet SHA256 `a545016f3127a8ce005eeaa88221a241455d190d2aebd4f6a47ea59a6771887f`.
Profile SHA256 `afea8d8e9cbce9c45393aa789e47c1fb2048e7e953ee3a0c076e1b0efd0ccf2c`,
serialized FNV312ad99a17d6232a. `pins.json` includes all appended sidecars.
Schema30, room96(previous97), settled module7/submodule0, collision mode0,
Link(418,3327), plane1, scroll(256,3220), graphics bases16384, map bases[4096,0],
sizes[3,3], rise50. ROM is the established SHA66871d66…009cfb.
Complete WRAM/PPU maps match;92650 visible BG samples also match decoded art,
canonical pixels, placement flips and camera mapping. Not room061.

`RoomDraw_OneSidedLowerShutters_East` (`dungeon.c:3403..3426`) selects remapped
door art, writes two inner columns onBG1, the outer column onBG2, then applies
priority-only writes to the high wall. Ordinary single-BG template recognition
therefore missed all these regions. Generalized compiler now recognizes the
same complete twelve-word footprint with the **dispatch's cross-BG ownership**.
North/south/west equivalent high-range operations are recognized too. Source
selection is actual ROM template identity, not room/hash/type elevation lists.
Different graphics contexts and changed identity/flips reject; priority writes
preserve. Partial/cross-BG overwrite rejects the entire ownership footprint.

Split parts can attach through proved wall tangent contacts even where the
opposite BG's retained column has a different corner template. Every marked
seam sample must imply the same signed base. Axial extrapolation still requires
the authored unit slope. Existing plane visibility rules retain visible owner
and reject genuine ambiguity; hidden plane28 cannot veto visible base16.
No floor/wall/obstacle solver arrays or authored arrays are modified.

## Effective proof and images

Complete adapter actually applies every attached region through frame-instance
splitting, including offscreen. Fresh pictured source0x2fd2, origin(56,31):

* BG2(58,31..34): unattached0..7 -> base16/effective16..23.
* BG1(57,31/34): unattached0..7 -> base8/marked effective8..15.
* BG1(56,31/34): proved base0; retains0..7.

`samples.json`:340 visible frame samples change;204 Door samples remain.
Screen(208,100/108/116/124):0->16, canonical pixels7/63, marked.
Screen(200,100):0->8, marked. Screen(202,106):2->2, unmarked opening;
screen(200,124):0->0, unmarked. The probe verifies authored metadata unchanged.
Portable tests additionally preserve original offset3 and stair openings.

Review images: `before.png`, `after.png` (0..100 grayscale composed effective
height), plus PPM originals. Door is screenx192..215,y100..131.
Review packets: `before.s9xrmf`, `after.s9xrmf`. These apply reconstructed
runtime geometry to captured ownership; they are not new gameplay evidence or
a lighting capture. The actual runtime calls the same compiler/solver/apply.

## Gates and corpus

Complete default fixtures (both BGs/planes,16384 records each, full graphs and
compiled maps), validationv2 all exit1:

|room|supports|planes|missing|conflicts|unknown walls|frames solved/required|
|---|---|---|---|---|---|---|
|055|439/439|439,0|0|0|1|18/18|
|060|711/711|437,274|0|1|62|16/20|
|061|1556/1570|1570,0|14|0|8|24/28|

Four residual060 BG2 frame cells:(46,60),(49,60),(60,15),(60,18), intact
templates but no accepted solved compatible structural contacts. No guessing.

Fresh043 exact complete snapshot/attributes/profile/runtime map were supplied
to v2 with an independent ordinary unit-pixel graph at observed room-local
seed(418,255),plane1. Current-state stair playback is absent, explicitly not
borrowed. Validator exits2: **torch lacks unanimous same-plane support**.
This is an existing non-door structural validation rejection; no successful
v2 JSON produced. `validate043.py`, graph.json,state.json,map.bin preserve the
exact attempt. Complete runtime required planes[1581,3628],missing[0,0],
BG2 walls399/62/conflicts3; BG1 walls252/0/conflicts4. Zero missing runtime
support is not approval or proof of the independently unobserved stair edges.

Updated available live corpus:83 indoor packets,32 complete replays,51 missing
complete sidecars. Current-profile research replays recorded in corpus.json;
fresh043 itself uses its exact pinned profile. Not hundreds-of-rooms coverage.

## Reproduction and tests

Set OUT to the immutable directory above; from repository root:

```sh
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_live_height_repair_probe.cpp -o "$OUT/probe-after"
"$OUT/probe-after" "$OUT/frame_room060_043.s9xrmf" "$OUT/after"
c++ -std=c++17 -O2 remaster/tools/ALttP/alttp_runtime_room_heights.cpp -o "$OUT/solver"
python3 -B remaster/tools/ALttP/alttp_replay_live_height_evidence.py \
 "$OUT/frame_room060_043.s9xrmf" --solver "$OUT/solver" --output "$OUT" \
 --rom build/remaster-geometry/room-preview-engine-v21/zelda3.sfc
python3 -B /var/folders/hk/2wk9yqf564g4c39vrly7dgd80000gq/T/opencode/validate043.py
python3 -B remaster/tools/ALttP/alttp_run_runtime_height_fixtures.py \
 --solver "$OUT/solver" --fixtures build/remaster-geometry/surface-audit-room-local \
 --profile "$OUT/frame_room060_043.s9xrmf.profile.toml" --output "$OUT" \
 --rom build/remaster-geometry/room-preview-engine-v21/zelda3.sfc
python3 -B remaster/tools/ALttP/alttp_audit_doorframe_corpus.py \
 --captures "$HOME/Library/Application Support/Snes9x/Remaster" \
 --solver "$OUT/solver" --profile "$OUT/frame_room060_043.s9xrmf.profile.toml" \
 --rom build/remaster-geometry/room-preview-engine-v21/zelda3.sfc --output "$OUT"
git diff --check
```

Nine portable tests passed again; new split tests cover all four directions,
both backgrounds, remapped template variants, priority writes, negative cross-BG
overwrites. Python region audit1 and validator23 passed. Real packet integration
`ALTTP_RUNTIME028_REGRESSION=1`,032,034 all passed with own captured profiles,
preserving their exact assertions. `alttp_doorframe_packet_samples.cpp` checks
effective before/after and rejects any changed unmarked Door pixel.
No schema serialization edits or compatibility-test edits.

Next: parent build and fresh actual gameplay comparison of the repaired east
frame. Room approval still requires matching complete directed movement/stair
evidence and resolution of existing non-door validation blockers; do not change
floor geometry simply to make this door task's gate green.
