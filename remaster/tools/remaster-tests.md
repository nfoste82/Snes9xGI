# Remaster correctness gate

From the repository root, after a fix:

```sh
python3 remaster/tools/run_remaster_tests.py
```

Requires Python 3.9+ (standard library only) and a C++17 compiler (`CXX` or
`c++`). The runner resolves the repository from its own location, so invocation
from another working directory also works. No ROM, emulator, save state, game,
generated room bundle or user-specific capture path is needed. The pthread
stack cases in `full` also load the checked-in
`remaster/profiles/ALttP/alttp-profile.toml`, whose exact bytes are fingerprinted.

## Commands

The full suite includes `surface_mesh` (independent ramps/domains and cached/full
parity), `surface_mesh_build_work` (connected-vertex work bound and plane oracle),
and `lighting_local_selection` (complete fields/donors/claims/samples/normals/mesh
against frozen and fresh consumers). Optional external frozen-header differential
and native scrolling evidence are documented in
`remaster/docs/lighting/room055_scrolling_optimization.md`.

```sh
# Inspect the curated selection; no compiler/GPU or output directory needed.
python3 remaster/tools/run_remaster_tests.py --list
python3 remaster/tools/run_remaster_tests.py --suite full --metal --list

# Essential lifecycle/ownership/height/source regressions (default).
python3 remaster/tools/run_remaster_tests.py --suite quick

# Extended coverage, including doorway frames, reuse, terrain and stack safety.
python3 remaster/tools/run_remaster_tests.py --suite full

# ASan + UBSan; findings terminate the test and fail the aggregate.
python3 remaster/tools/run_remaster_tests.py --sanitize

# Append production shader regressions, after all CPU tests finish.
python3 remaster/tools/run_remaster_tests.py --metal

# Retain independent results, or choose a compiler/timeout explicitly.
python3 remaster/tools/run_remaster_tests.py --suite full --output build/remaster-tests-review
python3 remaster/tools/run_remaster_tests.py --cxx clang++ --timeout 240

# Ignore incremental artifacts and rebuild every selected executable.
python3 remaster/tools/run_remaster_tests.py --suite full --rebuild

# Python runner contracts; no C++ compiler or GPU required.
python3 -m unittest discover -s remaster/tools -p test_run_remaster_tests.py

# Inspect timings from any existing run; no recompilation or test execution.
python3 remaster/tools/run_remaster_tests.py --timings build/remaster-tests/<run>/results.json --top 20
```

`--metal` requires macOS, the Foundation/Metal SDK, and an accessible Metal
device. Missing platform, compiler/framework, device, or runtime shader
compilation is **failure**, never a skip or a pass. The shader suite loads
`macosx/shaders.metal` through the real Metal API. `--sanitize --metal` also
instruments the CPU Objective-C++ test harness; it does not instrument GPU
shader memory. Do not overlap this suite with a live/GPU benchmark. The runner
does not launch any benchmark, emulator, or parallel test workers.

## What runs

| Suite | Test | Production-path contract |
|---|---|---|
| quick | `dungeon_departure_geometry` | Synthetic `EndFrame`: settled/departing geometry, both BGs and pixel-local ramps; partial construction/plane changes, producer/word rejection, retirement, reset/defrost, ROM/profile change |
| quick | `dungeon_transition_cache` | `EndFrame`: construction/collision completion gate, mixed-room source retention, actor plane, fallback ramp, cache epochs |
| quick | `dungeon_geometry_cache` | `EndFrame`: animation reuse versus forced full solve; complete two-BG maps/diagnostics and serialized packet equivalence; producer refresh and geometry dependency invalidation |
| quick | `dungeon_entry_lifecycle` | `EndFrame`: observed door continuity from signed active-plane support; both BGs, stale datum expiration, room jumps/airborne/warp/fall/stair rejection |
| quick | `dungeon_scroll_ownership` | Four directions, loader origins and 16-bit wrap; actual split-instance bases, upload-word and transformed producer rejection |
| quick | `dungeon_background_ownership` | Independent BG/plane structural seams; authored H/V geometry, effective runtime offsets, unresolved-support rejection |
| quick | `dungeon_mixed_floor` | Effective placement base + local foot/ramp composition across flips; preserve authored slope/normals; reject unknown/ambiguous plane ownership |
| quick | `dungeon_disconnected_plane` | Overlapping/disjoint unobserved planes remain explicit; distinct BG graphics bases and complete-input key dependencies |
| quick | `offscreen_continuity` | Production exact-depth source generation and hidden sampling: partial/offscreen area and power, signed positions/HES2 roundtrip, flips/normals, deterministic representative clusters, HUD versus world coverage |
| quick | `held_lamp` | Lamp state/facing/anchor; actual HUD/dialogue/UI ink, transparent HUD and world sprites; invalid-input rejection |
| quick | `sprite_obstacle` | Progressive OBJ layers, independent floor support and rejection of sparse interior contacts |
| quick | `obstacle_group_editor` | Repeated OBJ occurrences, reviewed footprint completion and H/V/Z preservation |
| quick | `paused_obstacle` | Production EndFrame packet retention, same-frame sidecars, paused effective height/normal invariance and bulk Z refresh |
| full adds | `dungeon_placement_reuse` | `EndFrame`: retained placement relations, irrelevant VRAM/actor reuse and complete map/plane/profile invalidation |
| full adds | `held_lamp_hud_lookup` | Shared production indexed HUD classification and scene-color preparation; original-predicate oracle, first-match duplicates, contrasting colors, malformed inputs and actual field-consumer parity |
| full adds | `lighting_local_selection` | Exact local old/new raster and candidate invalidation versus frozen and fresh consumers; complete donors, claims, fields, normals and mesh, authored zeros and global fallbacks |
| full adds | `backdrop_ground` | Signed same-cell BG2 datum for transparent outdoor ground, conflict/legacy fallback, cache invalidation and same-level floor welding |
| full adds | `scalar_floor_ramp` | Tile-wide slope reconstruction from flat scalar placements, preserved ledges and detail, raw height preservation and cached mesh parity |
| full adds | `visible_face_annotation_work` | Invocation-local placement-identity memo work counts, occurrence/cell eviction, forced instance growth and ordered-output differential evidence |
| full adds | `context_location_publication` | `EndFrame`: BG locations remain selectable with zero, one or multiple named contexts; capture roundtrip |
| full adds | `layer_view` | Exhaustive background enable/forced masks, subscreen-only exposure, OBJ exclusion and frame-boundary inspection latch |
| full adds | `tile_selection_highlight` | BG1/BG2 visible selection on main/subscreen; hidden, invalid and independent lighting-scene ownership rejection |
| full adds | `dungeon_corner_cap_region` | Ordered clipped HIGH-corner cap contacts, transforms, authored preservation and malformed/overwritten/incompatible ownership rejection |
| full adds | `dungeon_stair_assembly_support` | Complete stair footprint and rail proof, signed landing datums, transforms, ambiguous sources and competing/plane-mismatched ownership rejection |
| full adds | `doorway_metadata` | Doorway/Door migration, validated directional support and capture roundtrip |
| full adds | `alttp_room_editor_visual_guard` | Production adapter with synthetic H/V and ink masks, exact identity, split and overlapping doorway ownership, authored zero, diagonal phase and mixed-floor pin eligibility |
| full adds | `dungeon_doorway_propagation` | Handler-relative frame bands, nonmask membership, signed relief, flips and split-BG support transport |
| full adds | `dungeon_doorway_column` | Independently proven surviving inner columns, flipped support direction, signed/plane bases and ambiguous-source rejection |
| full adds | `npc_floor_support` | Attested follower body contact, delayed producer plane, clipping independence and contradictory-floor rejection |
| full adds | `npc_transition_floor` | Solver-proven semantic support for transition floors, unchanged traversal denominators and blocked/ambiguous negatives |
| full adds | `dungeon_door_foot` | Explicit floorward contacts, transforms, signed bases and contradictory support rejection |
| full adds | `dungeon_authored_stair` | Producer-owned stair bases reach rendering without replacing authored ramps; unowned stairs retain zero-offset policy |
| full adds | `dungeon_floor_continuity` | Same-BG cardinal floor base continuation despite local relief and narrow strips; preserve flips/local arrays, reject barriers/diagonals/plane and level conflicts without expanding movement |
| full adds | `dungeon_low_wall_support` | Signed relative bases from complete LOW sections, independent phased BG fills or transparent peers, both axes and flips, active cross-plane/alternate-source rejection, and EndFrame graphics invalidation without changing authored or missing local channels |
| full adds | `dungeon_frame_recognition` | Complete ordinary and 4×4 stair doorway frames, all directions/flips and split BGs; interior artwork independence, overwritten-frame and competing-origin rejection |
| full adds | `dungeon_oriented_obstacle` | Horizontal authored support ends mirror west/east, V-symmetric claims share ownership, missing outward support stays unknown |
| full adds | `dungeon_semantic_cache` | `EndFrame`: semantic activation/facing/context/door-mask rebuild versus exact reload reuse |
| full adds | `dungeon_terrain_lifecycle` | Pickup/break support, carried/thrown/landed object plane/Z, OAM transforms and ambiguous ownership rejection |
| full adds | `dungeon_persistent_support_rejection` | Dual-owner footprint remains unresolved without merging components or corrupting constraints |
| full adds | `emitter_patches` | Production visible source clustering: exact member coverage, holes, depth/direction boundaries, reciprocal animation links and separated repeated placements |
| full adds | `sphere_samples` | Production distance-based sample budgets and invalid-input defaults |
| full adds | `profile_save` | Unchanged-disk fast save validation/schema promotion, external-edit merging, reusable conflict choices, pending retries and cross-record validation |
| full adds | `dungeon_small_stack_debug`, `dungeon_small_stack_optimized` | Solver, both application paths and `EndFrame`/cache on 512/544 KiB pthread stacks; checked-in profile; assertions/checks active in both builds |
| opt-in | `metal_lighting` | Synthetic production GPU direct/indirect transport, depth, sampling, hidden sources, patches, visibility and reference comparisons |

The selection is explicit, not a glob of all `*_test.cpp`. Some synthetic
application cases inject already-solved bases to isolate ownership/transport;
they do not prove that those bases were correctly inferred in gameplay.

### ALttP room editor gates

The native `alttp_room_editor_visual_guard_probe.cpp` is registered in `full`.
It takes no ROM, profile, browser, or generated fixture. The curated runner does
not produce an ALttP room bundle or launch an editor server or Chrome. These
additional gates are separate, not part of the portable pass:

- `python3 -B remaster/tests/alttp_room_editor_effective_probe.py EXPORT.json`
  checks capture-matched 0x062 editor projection against independent selected
  scene samples. Supply a native adapter export made with the matching complete
  room input, attributes, provenance, unheadered USA ROM, frozen profile and seed.
  `--fixture 061` instead requires the seeded ROM-default 0x061 export from the
  pinned mixed-floor fixture (Link 248,448, plane 0); it checks both BGs and summary
  counts. The Python checks consume an export (no ROM at check time). `--corpus`
  additionally requires the original corpus manifest, room bundles, ROM, frozen
  profile, and the physical-only baseline and candidate adapter binaries. See
  the probe's arguments.
- `node remaster/tests/alttp_room_editor_browser_probe.mjs SERVER_PORT DEBUG_PORT SCREENSHOT mixed DISPOSABLE_PROFILE`
  runs the 0x061 input/Bake/confirmation/Clear regression in the actual Room
  Editor. `effective` uses the 0x062 default fixture and `doorway` uses the 0x061
  doorway/diagonal fixture. Use Node with built-in `fetch` and `WebSocket` (22+),
  a task-owned Chrome with remote debugging, and a task-owned semantic atlas
  server with the matching ROM, atlas, renderer or complete room cache, native
  adapter and fixture profile. Use non-user ports and disposable profile and
  annotations copies, never the user's live editor; these modes write offsets and
  `doorway` also deletes a group. Pin the fixture inputs separately from runner
  results.

## Output and failure semantics

Each invocation creates a unique directory under `--output` (default
`build/remaster-tests`), prints its `results.json` path, and preserves prior
runs. Inside it:

- `compiler.log`: compiler version output, including errors.
- `<test>/compile.log`, `<test>/run.log`: exact argv and complete combined
  stdout/stderr. Warnings are retained, not suppressed. Setup errors have a
  `runner.log`; failed compilations never execute a stale binary.
- `.build-cache/` under the output parent: current compiled executables and
  dependency manifests, shared across runs with that output parent. Per-run
  executable copies are removed after execution; logs and hashes are retained.
- `results.json`: selection, pass/fail/not-executed counts, commands, process
  exit codes, per-phase seconds, compiler version/executable SHA-256, binary
  SHA-256, Git HEAD/dirty status, source SHA-256 manifests and run environment.
  New reports also contain `timing_summary`: compile/run totals, totals by test
  kind, runner overhead and all tests ranked by compile + execution time.

The runner prints this timing breakdown after each run. `--top N` controls how
many slow cases it prints (default 10). `--timings RESULTS_JSON` reads old or new
reports without modifying them; inspection exits zero even if the **reported
gate failed**, and is not validation. Failed/timed-out attempts count toward
timings, and partial reports are labeled. Process timings measure compilation
(including linking) separately from execution; overhead is elapsed time minus
those phases, including fingerprints, compiler identification and report I/O.

Source manifests conservatively include the selected translation unit, runner,
all `remaster/**/*.h` (including dirty/untracked headers), explicit included
sources and profile inputs, and shaders when selected. This is a local-source
dependency superset,
not a fingerprint of SDK/system headers or the entire compiler toolchain. The
runner checks inputs against suite-start, after each case, and at suite-end;
concurrent edits invalidate the gate. Avoid editing covered inputs during a run.

All selected tests run sequentially even after ordinary failures. A compile
failure, assertion/signal/nonzero exit, timeout, unavailable requested Metal,
source mutation or setup failure makes the aggregate exit **1**. Invalid CLI
usage exits **2**. Interruptions retain a partial JSON report with remaining
selected tests explicitly not executed. Exit **0** requires every selected
case to have a freshly compiled or verified incremental executable and to have
returned zero; `--list` only lists, not validates.

### Incremental builds (default)

Unchanged executables are reused, but **every selected test still executes** on
every invocation. No parallel compilation or parallel execution is enabled.
The first run populates the cache; later runs with the same `--output` parent
reuse it. `--rebuild` forces compilation and refreshes the selected entries.

The compiler's `-MD` dependency files track transitive project and system headers,
including headers outside `remaster/`. Content hashes, not just modification
times, validate reuse. Cache identity additionally includes source path, compiler
command/executable hash/version, flags (including sanitizers), runner hash,
repository location, platform and a hash of the environment. Environment changes
can conservatively rebuild more than necessary. Tests with different compile
flags retain separate variants; source revisions replace the previous artifact
within a variant rather than accumulating historical binaries.

Missing/changed dependencies, corrupt binaries/manifests and failed builds never
reuse an old executable. Sources touched during compilation are not cached;
the existing suite-start/after-case/suite-end source checks remain active.
Per-entry file locks protect concurrent invocations sharing the cache. Use
`--rebuild` after toolchain/SDK/linker-library changes not reflected in compiler
version/executable or dependency headers. This is a local build cache, not a
hermetic toolchain/container.

Compilation timings include cache validation/copy time on reused builds; JSON
marks `compile.cache_hit`, and the console/JSON summary counts reused builds.

Compile flags follow the direct-test commands: `-std=c++17 -Wall -Wextra
-pedantic -O0 -g -UNDEBUG`; stack cases add `-pthread`, and the optimized case
appends `-O2` without disabling assertions. Metal adds `-fobjc-arc -framework
Foundation -framework Metal`. Sanitizing adds `-fsanitize=address,undefined
-fno-omit-frame-pointer -fno-sanitize-recover=all` and fatal runtime options.
Optional fixture/shader-variant environment switches are removed and recorded
so inherited shell settings cannot silently change the synthetic selection.

Wall-clock seconds and timeouts help detect runaway/hanging tests; they are
**not performance thresholds** or evidence of frame/GPU budget compliance.
Performance measurement/comparison belongs to the separate benchmark tooling.

## Suite-duration investigation (December 2026)

Two local full + Metal reports with 148/149 selected cases took 1042/1061 s
(17.4/17.7 minutes). These are diagnostic samples, **not passing baselines**:
both had 12 failed/error cases. Test selection and machine load can change.
The 149-case report broke down as follows:

| Portion | Compile/link | Execute |
|---|---:|---:|
| 142 portable cases | 454.02 s | 504.97 s |
| 7 Metal cases | 89.95 s | 7.90 s |
| Runner/setup/reporting | 4.52 s total | |

Compilation accounts for 51.3% of elapsed time, execution 48.3%, and runner
overhead 0.4%. The largest execution costs were `dungeon_movable_replacement`
(174.38 s), `dungeon_seed_restore` (53.54 s),
`dungeon_corner_candidate_parity` (44.16 s, **already O2**),
`dungeon_input_collision` (23.92 s), and `dungeon_classification_artwork`
(23.77 s). Those five account for 62.3% of execution time. Four native renderer
harnesses cost about 20–22 s each to compile but less than 0.4 s each to run.

Priorities for reducing duration without reducing coverage:

1. Measure targeted optimized builds of expensive O0 cases, preserving
   `-UNDEBUG`, all cases and sanitizer flags. Compare **compile + execute**,
   not execution alone: optimization can make compilation substantially slower.
   Keep dedicated unoptimized stack-safety coverage.
2. Investigate repeated full-room fixture/classifier work in the slowest tests;
   do not remove negative cases or bypass the production path under test.
3. Consider bounded parallel **compilation**, then separately assess safe test
   concurrency. Tests share the repository working directory; filesystem and
   resource isolation must be checked before running them simultaneously.
   Keep GPU tests serialized and separate from live benchmarks.
4. Consider dependency-aware build reuse/PCH for the header-heavy translation
   units. Reuse needs compiler/flags/transitive local dependency validation;
   the provenance manifest alone is not a complete compiler cache key.

Optimizing fingerprint/report code is unlikely to help: even eliminating all
measured runner overhead would save under five seconds in these samples.

Local source reports used for this investigation (not checked-in fixtures):
`build/stair-height-regression/final-full-metal/20261211T004501Z-e0hqwmhp/results.json`
and
`build/door-state-invalidation/immutable-bases/full-tests-final/20261210T214634Z-a74l7gze/results.json`.

## Known legacy fixture and coverage gaps

`remaster/tests/remaster_test.cpp` is deliberately excluded from both default suites.
To investigate it explicitly:

```sh
python3 remaster/tools/run_remaster_tests.py --legacy-smoke
```

On the November4 cleanup baseline it compiles but aborts in `singletonV25Bytes`:
`std::equal(modernTail.begin(), modernTail.end(), result.end() - modernTail.size())`
(baseline line773; cleanup line774). The fixture manufactures v25 and then v16
bytes by deleting hard-coded slices from a current serialized packet; it is not
a pinned historical packet. An earlier version instead reached the v16 decode
assertion, which is why historical reports mention a different failure line.
Its surgery has fallen behind the current format. The earlier hash-vector and
other checks reached before this assertion do not turn the failed executable
into a pass. This opt-in is a normal failure, not an expected-failure allowance.
No production parser or fixture assertion is weakened here. A safe follow-up
is a reviewed, independently constructed/pinned historical packet regression,
not arbitrary offset adjustment merely to obtain a green run.

Not covered by this gate:

- No captured transition corpus, live gameplay/camera comparison, ROM dispatcher
  execution, GUI reset/defrost workflow or complete state-space exploration.
  Synthetic `EndFrame` checks runtime policy, not every actual WRAM sequence.
- No whole-room approval, corpus-wide tile/plane denominator audit or room-wide
  validator. Passing this runner never means room heights are complete/correct.
- `dungeon_frame_interior_test` separately checks the pinned Room061079 complete
  capture bundle (pass its `.s9xrmf` path); it is not silently included in the
  fixture-free gate. The curated `dungeon_frame_recognition` test needs no capture.
- Capture-dependent `hud_emitter_capture_test`, placement-equivalence and
  exact-capture height tests require separately pinned assets; they are not
  run without arguments and then misreported as useful coverage.
- `capture_path_test` uses the host temporary-directory API and is included in
  `full`, alongside retired-setting compatibility and inspector-height checks.
- `offscreen_emitters_test` and `offscreen_emitter_bases_test` explicitly include
  the test-only `legacy_offscreen_reference.h`; those legacy approximation checks are
  not counted as production exact-depth coverage. `offscreen_continuity` covers
  production source continuity/HUD/hidden clustering but is not a substitute
  for all legacy fixture assertions or captured HUD replay evidence.
- Static declaration/effect analysis lives in `remaster/tools/ALttP/dungeon_static_assembly.h`.
  Its read-only inventory and ROM tests remain available; gameplay no longer
  decodes or retains an unconsumed assessment. `dungeon_static_assembly` checks
  fail-closed offline input and absence of production geometry grants.
- This runner does not build the macOS app or verify all renderer modes.

## Observed validation

On Apple M3 Max, Apple clang 17 (arm64 macOS), October 2026:

- Full portable: **18/18**, 52.92 s (before final runner-only reporting hardening).
- Final quick portable: **10/10**, 27.94 s; Python runner contracts **6/6**.
- Quick ASan/UBSan: **10/10**, 57.88 s.
- Quick + Metal: **11/11**, 38.63 s; Metal **1377/1377 checks**, zero failures.
- Explicit legacy investigation: **10/11**, nonzero aggregate, 31.17 s;
  the documented line-739 legacy fixture assertion reproduced.

These are correctness-run elapsed times including compilation, not benchmarks.
Per-run JSON/logs remain under `build/remaster-tests`; rerun after new fixes.
# Performance and gameplay fixtures

See [remaster-regressions.md](remaster-regressions.md) for freeze-based Release
benchmarks, repeated baseline recording, performance failure thresholds and
the distinction between synthetic transition checks and gameplay captures.

## Material lookup construction work

`lighting_material_lookup_work` checks bounded invocation-local material-name
resolution, LAST duplicate material/metadata precedence, explicit empty selectors,
absent default names, missing names, authored zeros and switchbacks. Its optional
`REFERENCE_HEADER` build compares the frozen pre-change field consumer independently.
