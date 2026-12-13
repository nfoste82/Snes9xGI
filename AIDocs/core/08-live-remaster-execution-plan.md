# Live Remaster Execution Plan

## Goal

Make the currently implemented replay remaster features work during live
gameplay, with immediate scene-control updates, a reliable inspect/edit/resume
workflow, and a measured real-time quality configuration.

The initial target is ALTTP at native SNES resolution and full native emulation
speed on the development Mac. Complete means live feature parity and
demonstrated performance. A successful build or functioning lighting toggle
alone is insufficient.

## Scope

Implement:

- Continuous in-memory production of complete remaster frames.
- Live presentation through the existing lighting pipeline.
- Emission, occlusion, heights, normals, material participation, direct light,
  indirect bounces, original-art contribution, samples, and within-render
  accumulation.
- Live scene controls and frame-boundary publication of authored edits.
- In-memory inspection using the existing workbench.
- Safe pause/resume, frame advance, reset, save-state, and ROM transitions.
- Profiling, resource reuse, bounded presentation, and a verified real-time
  configuration.
- Explicit fallback for unsupported rendering paths.

Do not make these prerequisites:

- Per-room settings or persistent room identities.
- Every SNES rendering mode.
- Temporal accumulation across frames.
- Hidden or offscreen geometry reconstruction.
- New material-property editors or rendering behavior for currently unused
  material fields.
- Automatic profile file watching.
- Painting directly onto moving gameplay.

## Execution Rules

1. Read `AIDocs/00-index.md`, then the relevant notes before implementation.
2. Inspect the current worktree and recent commits. Preserve unrelated changes.
3. Revalidate the implementation landmarks below; line numbers may drift.
4. Implement milestones in order. Keep each change focused and testable.
5. Update this document after each milestone with actual results and remaining
   work.
6. Never mark a milestone complete without its acceptance checks.
7. Record interactive checks as pending if they could not be performed.
8. Do not commit unless explicitly requested.
9. Keep local documentation local: `AIDocs/` is intentionally excluded from
   Git.

## Existing Architecture

| Area | Starting Points |
| --- | --- |
| Frame boundaries and software rendering | `gfx.cpp`: `S9xStartScreenRefresh`, `S9xUpdateScreen`, `S9xEndScreenRefresh` |
| Metadata collection and profile handoff | `remaster/runtime/remaster.h`: `S9xRemasterBeginFrame`, `S9xRemasterEndFrame`, `S9xRemasterSetProfile` |
| Owned packet and lighting helpers | `remaster/runtime/frame.h`: `RemasterFrame` |
| Live and replay presentation | `macosx/mac-render.mm`: `S9xPutImage`, `DrawRemasterFrame`, `S9xPutImageMetal` |
| Lighting algorithms | `macosx/shaders.metal` |
| Editing, replay, lifecycle | `macosx/mac-os.mm`: `SyncRemasterEditingMetadataToFrame`, scene/edit handlers, pause/resume |
| Menu availability | `macosx/Snes9x/AppDelegate.m` |
| ROM lifecycle | `macosx/mac-snes9x.mm` |
| Portable tests | `remaster/tests/remaster_test.cpp` |
| GPU tests | `macosx/remaster-lighting-test.mm` |

Current behavior:

- Live presentation consumes the stock framebuffer and mutable ownership arrays.
- Replay consumes an owned `RemasterFrame` and prepares the lighting inputs.
- Rich metadata collection is request-driven, not continuous.
- Frame finalization currently couples packet construction to disk capture.
- Ordinary edits update replay; runtime publication is inconsistent across edit,
  Save, and Undo paths.
- Metal allocates resources per render and waits for GPU completion.
- Some unsupported PPU paths lack reliable metadata.

The existing profile schema is v8 and capture schema is v13. Prefer runtime-only
metadata for session and revision bookkeeping unless persistent storage has a
concrete need.

## Invariants

- Stock software color and depth rendering remain authoritative.
- Disabled remastering retains the ordinary low-overhead gameplay path.
- Published packets own their data and are immutable to consumers.
- No asynchronous consumer retains pointers into `GFX`, mutable ownership
  arrays, tile caches, or editor state.
- Each packet uses one coherent profile and settings revision.
- Settings activate at a complete frame boundary.
- Host overlays do not become lighting albedo or emitters.
- Unsupported or invalid input falls back safely instead of reusing stale
  metadata.
- Bounce orders are summed within each sample; complete sample estimates are
  optionally averaged.
- Sample accumulation resets on every render.
- Runtime quality changes never silently rewrite authored profile settings.
- Presentation overload must not discard game simulation or create an unbounded
  queue.

## Milestone 1: Continuous Frame Packets

**Status:** In progress.

### Work

1. Extract owned packet construction from `S9xRemasterEndFrame`.
2. Keep disk serialization as an optional consumer of the completed packet.
3. Add a frame-latched live-remaster request independent of debug visualization
   and capture filenames.
4. Enable the necessary tile observation, instance records, and pixel links for
   live remaster frames.
5. Keep inventory statistics and reporting outside the continuous hot path where
   not required.
6. Finalize after correction passes and before host overlays.
7. Attach runtime frame, session, and profile revision information sufficient to
   reject stale work.
8. Validate dimensions, pitches, table references, and supported coverage before
   presentation.
9. Add lightweight timing for collection and packet construction.

Do not continuously request file captures as an implementation shortcut.

### Acceptance

- Live packets and captures of the same frame contain equivalent color and
  semantic inputs.
- No disk I/O occurs merely because live remastering is enabled.
- Enabling midway through a frame waits until a fully instrumented frame is
  available.
- Disabling releases or reuses resources without stale metadata on re-enable.
- Partial screen updates do not publish partial packets.
- Unsupported interlace and hires paths have explicit fallback, not accidental
  partial support.

## Milestone 2: Live Lighting Parity

**Status:** Not started. Depends on Milestone 1.

### Work

1. Route valid live packets through `DrawRemasterFrame` or a minimally extracted
   shared rendering path.
2. Keep synchronous presentation initially.
3. Make lighting toggles and diagnostic views available during gameplay.
4. Introduce safe publication for lighting enable and view settings.
5. Preserve host messages and crosshairs after lighting.
6. Add explicit participation and coverage handling for unsupported pixels and
   forced blank.
7. Distinguish supported-but-unmatched artwork from unsupported rendering.
8. Add a controlled seed path for deterministic live/replay comparisons.
9. Measure field preparation, GPU passes, and presentation separately.

Preserve the existing surface-debug bypass behavior unless deliberately changed
and documented.

### Acceptance

- Identical packet, settings, and random seed produce equivalent live and replay
  results within documented GPU tolerance.
- All currently implemented lighting controls and views function live.
- Lighting-off output matches the ordinary presenter.
- Unsupported regions retain original color.
- Messages and crosshairs remain visible and unlit.
- Missing drawables and failed presentation do not corrupt subsequent frames.

## Milestone 3: Consistent Live Editing

**Status:** Not started. Depends on Milestone 2.

### Work

1. Introduce one consistent profile-change publication path.
2. Route scene edits, painting, reset, paste, Undo, Redo, and profile loading
   through it.
3. Publish complete compatible profile revisions using the existing
   pending-profile mechanism.
4. Make Save persistence-only; edits must not require Save to affect gameplay.
5. Preserve one undo operation per stroke. Initially coalesce painting
   publication at stroke completion.
6. Refresh retained replay materials, groups, rule matches, and asset metadata,
   not just asset layers.
7. Reject publication when the editing profile does not match the active live
   ROM.
8. Add a way to reopen Scene Controls without reloading the profile.
9. Centralize validation and commit of pending numeric fields.
10. Show dirty state and clearly label profile-wide scope.

Do not let the emulator or renderer read the mutable AppKit editing profile.

### Acceptance

- Every supported edit reaches the next eligible live frame without Save.
- Undo and Redo behave consistently in live and replay views.
- No packet contains mixed profile revisions.
- A replay/profile from ROM B cannot modify paused ROM A.
- Material and rule changes affect replay and live output consistently.
- Invalid values leave the last valid effective settings intact.

Milestones 1 through 3, with timing instrumentation and safe fallback, form the
first playable milestone.

## Milestone 4: Gameplay And Inspection Safety

**Status:** Not started. Depends on Milestone 3.

### Work

1. Check generated emitter stability across scanline draws, partial rerenders,
   scrolling, and animation.
2. Fix unstable emitter grouping if equivalent visible emission produces
   draw-partition-dependent lighting.
3. Verify horizontal and vertical sprite flips transform authored normals
   correctly.
4. Centralize transitions for pause, every resume route, frame advance, reset,
   defrost, ROM changes, and renderer recreation.
5. Invalidate stale packets and queued updates using session identity.
6. Add **Inspect Current Frame** using an owned completed packet and an
   acknowledged pause.
7. Reuse the existing inspector, selection, painting, clipboard, and undo
   behavior.
8. Preserve the editing profile on resume and publish its latest compatible
   revision.
9. Add dirty-change protection for ROM replacement and quit.
10. Ensure single-ROM and multicart loading clear incompatible runtime state
    consistently.
11. Make profile replacement and reload transactional; resolve Save or Discard
    before accepting replacement contents.

A pause flag alone is not proof that the producer has finished a frame.

### Acceptance

- Repeated play, inspect, edit, and resume requires no disk capture round trip.
- Keyboard and menu resume paths leave the same state.
- Frame advance and paused defrost replace the inspection frame predictably.
- ROM switch or reset cannot present an old-session packet.
- Failed profile loading preserves the last valid profile.
- Moving sprites and emitters do not introduce metadata-related flips or
  flicker.
- Emulated mouse controls remain usable.

## Milestone 5: Sustained Real-Time Performance

**Status:** Not started. Depends on Milestone 4.

### Baseline

Use a Release build on identified hardware. Record:

- Game speed and presented frame rate.
- CPU emulation, metadata collection, packet finalization, and field preparation
  timings.
- GPU direct, indirect, accumulation, and composite timings.
- Median, p95, and p99 timing where practical.
- Presentation queue depth, dropped presentations, memory behavior, and audio
  underruns.
- Resolution, light count, bounce count, samples, accumulation mode, and profile
  revision.

Keep `S9X_REMASTER_GI_METRICS` disabled during normal performance measurement;
its readbacks and diagnostic passes perturb results.

### Optimization Order

1. Cache decoded tile identities with tile-cache invalidation.
2. Cache profile matches by the full relevant draw context and profile revision.
3. Replace repeated per-pixel linear metadata searches with indexed lookup.
4. Reuse packet/vector capacity and prepared-field storage.
5. Reuse Metal textures and buffers by dimensions and format.
6. Avoid unnecessary diagnostic passes and resources.
7. Introduce a small bounded frames-in-flight pool with completion-managed
   resource ownership.
8. Remove unconditional GPU waits only after resources cannot be overwritten
   while in use.
9. If necessary, add explicit runtime quality settings for reduced transport
   resolution or candidate sampling.

The indirect kernel samples 16 directions with three lanes every four pixels out
to each direction's frame-exit distance. Before direction-specific bounds were
added, every direction extended to the receiver's farthest frame corner: at
256x224 that attempted about 181 million candidates per bounce and sample, over
half of which were immediately out of bounds. High bounce/sample combinations
are still not assumed to meet real-time budgets because accepted candidates can
also require a pixel-by-pixel visibility traversal.

Keep current accumulation-off behavior unless explicitly changing its contract:
configured chains run and the last realization is displayed. Do not add temporal
accumulation to meet this milestone.

### Acceptance

- A documented GI-enabled configuration with at least one indirect bounce
  sustains native gameplay speed.
- Test the authored room, scrolling, transitions, moving sprites, and
  representative effects.
- Run a sustained gameplay test, not only a single-frame benchmark.
- No audio underruns attributable to remaster processing, unbounded backlog, or
  sustained memory growth.
- Frame pacing and input responsiveness remain acceptable.
- Overload behavior is explicit and bounded.
- Quality settings and unsupported high-cost configurations are documented
  honestly.

Asynchronous presentation does not excuse insufficient GPU throughput. Report
measured quality and performance limits.

## Milestone 6: Final Validation And Handoff

**Status:** Not started. Depends on Milestone 5.

### Automated Coverage

- Continuous packet lifecycle, including enable/disable and partial rerenders.
- Packet validation and unsupported-path fallback.
- Profile activation at frame boundaries.
- Complete replay semantic refresh.
- ROM/session isolation and stale-packet rejection.
- Controlled-seed live/replay parity.
- Sprite normal transforms and emitter partition stability.
- GPU resource reuse and sample-accumulation reset.
- Bounded presentation lifecycle and renderer teardown where testable.

### Commands

Run from the repository root. Use an approved temporary output directory when
required by the execution environment.

Portable tests:

```sh
c++ -std=c++17 -Wall -Wextra -pedantic remaster/tests/remaster_test.cpp \
  -o /tmp/snes9x-remaster-test
/tmp/snes9x-remaster-test
```

Metal tests:

```sh
xcrun clang++ -std=c++17 -fobjc-arc -Wall -Wextra \
  macosx/remaster-lighting-test.mm \
  -framework Foundation -framework Metal \
  -o /tmp/remaster-lighting-test
/tmp/remaster-lighting-test
```

Integration build:

```sh
xcodebuild -project macosx/snes9x.xcodeproj \
  -scheme snes9x \
  -configuration Debug \
  -destination "platform=macOS,arch=arm64" \
  CODE_SIGNING_ALLOWED=NO build
```

Performance build:

```sh
xcodebuild -project macosx/snes9x.xcodeproj \
  -scheme snes9x \
  -configuration Release \
  -destination "platform=macOS,arch=arm64" \
  CODE_SIGNING_ALLOWED=NO build
```

Final review:

```sh
git diff --check
git diff --stat
git status --short
```

### Interactive Matrix

Verify:

- Lighting off and on during gameplay.
- Every diagnostic view and scene setting.
- Unsaved edits, Undo/Redo, Save, and profile replacement.
- Inspect/edit/resume through menu and keyboard paths.
- Frame advance, reset, and save-state load while paused and running.
- ROM/profile mismatch and failed profile load.
- Scrolling, animation, sprites, fades, and scene transitions.
- Unsupported modes, resize/fullscreen, and temporarily unavailable drawables.
- Host overlays and audio continuity.

Use local ROM and save-state assets documented in
`AIDocs/04-working-with-snes9x.md`. Never commit or redistribute them.

### Completion

All milestones must have recorded evidence. Update relevant architecture,
profile, frame-capture, workbench, and runtime documentation. Record unsupported
features explicitly. Do not describe the result as universal SNES coverage.

## Required Handoff

After every milestone or interrupted session, update this document with:

- Completed work and changed files.
- Tests and builds actually run and their results.
- Interactive checks completed versus pending.
- Performance measurements and exact configuration, if applicable.
- Known defects and remaining unsupported cases.
- Design decisions that affect later milestones.
- The next concrete implementation step.

## Current Handoff

- Emissive transport now always executes one mandatory first surface collision,
  displayed as Direct Light. `indirect_bounces` controls additional collisions
  only, so zero indirect bounces still produces direct illumination. Emission,
  direct, and indirect fields are composed separately to prevent double counting.
- Milestone 1 remains in progress.
- `remaster/runtime/remaster.h` now has `S9xRemasterFinalizeFrame`, which constructs an
  owned packet independently of serialization. Disk capture serializes that
  exact packet.
- `S9xRemasterSetLiveFramesEnabled` is a frame-latched request independent of
  surface debug and capture paths. Enabled frames collect the packet metadata
  and retain one completed `RemasterFrame` without disk I/O.
- `S9xRemasterCompletedFrame` exposes the retained packet for immediate
  consumption. It is invalidated at the next frame begin; consumers must not
  retain the pointer across that boundary.
- The macOS presenter now enables packet production with live lighting, consumes
  the completed packet in `S9xPutImage`, and routes it through
  `DrawRemasterFrame` using the active lighting view. CPU fields and texture
  uploads complete before the packet pointer becomes invalid.
- Live lighting and GI diagnostic menu actions are available while a matching
  profile is loaded during gameplay, not only during retained replay.
- Live presentation is explicitly limited to 256-wide frames. Hires,
  pseudo-hires, interlace, missing or malformed packets, and failed remaster
  presentation fall back to the stock framebuffer presenter for that frame.
- ROM replacement disables live packet requests before stopping the old game,
  preventing the previous session's request from carrying into the new ROM.
- `S9xRemasterFrameHasPixelData` validates dimensions and owned pixel-table sizes
  before packet field preparation.
- Frame finalization checks dimensions, pitch arithmetic, and all source metadata
  array extents before copying.
- Inventory and frame request paths now move and clear rather than swap. The old
  swap behavior could re-arm the previous path after a failed capture.
- Portable coverage proves in-memory and written packets serialize to identical
  bytes, invalid dimensions publish no packet, live publication writes no file,
  and enable/disable takes effect on frame boundaries.
- Validation completed after live presentation integration: portable test
  passed, Metal harness passed 129/129, macOS arm64 Debug build succeeded with
  existing warnings, and `git diff --check` passed.
- Interactive checks have not been performed.
- Host messages and crosshairs are drawn into `GFX.Screen` after packet
  finalization. The live packet correctly excludes them from lighting inputs,
  but the live lighting path does not yet composite them over the lit result.
- Interactive testing found no visible lighting in Composite and a significant
  frame-rate impact. The shared draw helper had silently disabled lighting while
  a surface-debug mode was active; lighting now forces Original presentation as
  documented, so Composite and GI diagnostics execute regardless of the prior
  surface-debug selection.
- Immediate hot-path reductions now cache profile matches across frames until
  profile activation, skip inventory-only counters/context outcomes during live
  packets, index metadata/material lookup during field preparation and light
  extraction, and reuse dimension-keyed Metal source, field, radiance, bounce,
  accumulation, and output textures. GI metrics retain dedicated shared
  readback textures.
- The current ALTTP profile requests one indirect bounce and two complete
  samples at 256x224. This section's former 768-candidate estimate became stale
  when transport expanded beyond its old 64-pixel range; see the September 24
  performance investigation below for the corrected workload.
- Validation after the visibility/performance fixes: portable test passed,
  Metal harness passed 129/129, macOS arm64 Debug build succeeded with existing
  warnings, and `git diff --check` passed. The corrected live behavior and
  performance still require interactive retesting.
- Interactive retesting found improved performance but occasional frame-rate
  stalls accompanied by audio hitches. The remaining stall was the live path's
  unconditional `waitUntilCompleted` on the emulation thread.
- Live presentation now uses three independent, reusable Metal resource sets
  and submits without waiting for GPU completion. A completion handler releases
  each set. If all three are busy, the new video presentation is dropped before
  field preparation rather than blocking emulation or adding an unbounded queue;
  replay/editor rendering remains synchronous. Renderer teardown waits until it
  owns all resource sets before releasing Metal objects.
- Validation after bounded asynchronous presentation: portable test passed,
  Metal harness passed 129/129 on Apple M3 Max, macOS arm64 Debug build
  succeeded with existing warnings, and `git diff --check` passed. Audio
  continuity and dropped-presentation behavior require interactive retesting.
- **Capture Remaster Animation** now collects a bounded 120-rendered-frame
  sequence into the existing v12 frame format. The output keeps one
  representative scene, unions decoded assets across the sequence, and adds
  capture-local inferred groups for tile identities occupying the same source
  and 8x8 screen cell over time while retaining the same SNES tile slot. It
  separates adjacent animated components and unrelated map tiles that pass
  through the same cell, and
  gives the existing workbench decoded Previous/Next previews without changing
  profile groups automatically. Observed source/cell tracks take precedence over
  stale profile classification in the capture, so one misclassified animation
  frame cannot split a track or make a neighboring singleton appear as its
   frame. Portable tests cover independently changing adjacent cells and this
  misclassification case; Metal harness passed 129/129 and the macOS arm64 Debug
  build succeeded with existing warnings. Stationary-scene interactive
  validation is pending.
- The inspector treats only capture-local `capture_animation_*` groups as
  Previous/Next frames. Authored asset groups remain semantic material
  classifications and no longer imply that all of their tile hashes are frames
  of one animation.
- Remaining Milestone 1 work: attach runtime frame/session/profile revisions,
  add collection and packet-finalization timing, avoid continuous packet work
  during unsupported wide modes rather than only falling back at presentation,
  and complete interactive ALTTP checks.
- Next action: add runtime packet identity and timing without changing the v12
  serialized capture schema, then use the identity to reject stale live work.

### September 24 Performance Investigation

- Running Debug app CPU sample: 4240/6827 emulation-thread samples blocked in
  `CAMetalLayer nextDrawable`, despite asynchronous GPU completion handling.
- Drawable acquisition, final render encoding, and commit now execute on a serial
  presentation queue. Producer uploads/compute encoding finish before returning;
  queued blocks retain only Metal objects and copied presentation values. Existing
  three slots bound queued plus in-flight work. Synchronous presentation uses the
  same queue. Lifecycle locking covers slot reservation, queue drain, GPU drain,
  and renderer replacement.
- Retest: drawable waits moved entirely to the presentation worker, and the user
  confirmed normal audio; visual pacing still uneven. This does not establish
  sustained 60 presented frames per second. Stock/fallback rendering remains
  synchronous and can still wait for display/GPU completion.
- Synthetic 256x224 M3 Max benchmark, one indirect bounce/two samples: caching
  angular setup once per direction reduced both indirect passes from about
  14.9 ms to 11.1 ms (23-26% across runs). Total stages without debug disk fell
  from about 21 ms to 17 ms; with disk, about 27 ms to 23 ms. Not scene-equivalent:
  flat floor rejects indirect exchange and avoids its visibility traversal.
- Direct Light view skips unused indirect transport unless GI diagnostics request
  it. Zero-bounce transport executes one deterministic sample regardless of the
  configured indirect sample count. Composite quality/settings are unchanged.
- `S9X_REMASTER_FRAME_METRICS=1` logs queue delay, drawable wait, GPU command-buffer
  duration, and resource-slot drops, without GI readback passes. It is opt-in and
  does not measure actual onscreen presentation intervals. Full live-scene timing
  and pacing require broader verification. Latest user retest after the shader
  optimization reports smooth animation. Inspected lit-frame logs show near-zero
  drawable waits, no resource-slot drops, and roughly 12-20 ms GPU durations;
  completion spacing is not consistently 16.7 ms, so locked 60 fps is not proven.
- Validation: portable tests, 286/286 Metal checks, arm64 Debug build, and
  `git diff --check` pass. Hidden-window, resize, replay transitions, and sustained
  performance across other scenes remain interactive coverage gaps.
- Samples per frame, sample accumulation, and indirect bounce edits updated only
  the retained replay frame, leaving live gameplay on whichever profile values
  had last been published. This made maximum transport settings appear permanent
  after lowering the controls. All scene controls now publish edited profiles to
  the running emulator, where they latch at the next complete frame boundary.
- The indirect CPU metric measures command encoding, not isolated GPU execution.
  A 16-sample, 16-bounce configuration encodes 256 full-frame indirect passes and
  can still be expected to overload real-time rendering. Interactive verification
  that reducing the settings restores frame pacing remains pending.
- The initial performance panel mixed partial timings: its FPS value measured Metal
  completion callbacks instead of drawable presentation, GPU duration stayed zero
  unless environment logging was enabled, and field construction and pacing were
  omitted. It now reports drawable presentation cadence, whole-command-buffer GPU
  duration, CPU scene-field construction, CPU upload/encoding, emulation refresh
  phase, and pacing wait in separate labeled rows. The variable frame-start gap
  was removed from the panel because it was easy to mistake for display frame
  time. CPU and GPU readings can describe different recent frames; the panel
  does not claim to isolate direct versus indirect GPU time.
- Enabling the panel also accidentally emitted `NSLog` output for every completed
  frame. Per-frame logging is now restricted to `S9X_REMASTER_FRAME_METRICS`, so the
  act of gathering panel metrics no longer incurs continuous system-log traffic.
- A follow-up indirect-lighting diagnosis found that a 256x224 bounce attempted
  about 181 million candidates per complete sample, averaging 3,161 per
  receiver. Every direction used the receiver's farthest-corner range, so about
  57% of candidates were discarded only after falling outside the frame. The
  shader now computes conservative direction-specific frame-exit bounds and
  jumps over those empty radial tails while preserving the valid samples and
  their accumulation order. Camera-direction normalization also moved outside
  the candidate loop. The Metal harness remains 286/286 and the arm64 Release
  build succeeds. Interactive timing remains pending; pixel-by-pixel visibility
  traversal for accepted candidates is still the fundamental high-cost work.
- User retest at one bounce/one sample reports about 100 ms additional GPU time
  over a roughly 12 ms direct-only frame. "Sample" currently means an entire
  dense radial gather, not a path-tracer sample: approximately 1,300 in-frame
  candidates per receiver remain after tail pruning, with separate pixel DDA
  visibility for each contributing candidate. This is an algorithmic workload
  problem, not evidence that indirect illumination intrinsically costs 8x direct.
- Visibility now uses an 8x8 max-blocker-height field built once per frame and
  reused by direct, indirect, and diagnostics. Empty/below-ray blocks skip pixel
  texture tests; unknown-height blockers force detailed traversal. Repeated-add
  DDA boundary arithmetic is retained to avoid changing corner-cell coverage.
  Sampling count, transport range, BRDF, and radiance accumulation are unchanged.
- Added `macosx/remaster-lighting-benchmark.mm`: standalone Foundation/Metal
  executable, compiled like the lighting tests with `-O2`. It compares the shader
  with `REMASTER_REFERENCE_VISIBILITY=1` against acceleration, using production
  texture formats, 8x8 groups, fixed positive radiance, 2 warmups, and 9 timed
  indirect-only dispatches at 256x224. Synthetic M3 Max medians (ms), reference
  to accelerated: open paths 111.0 to 53.6; known low blockers 262.3 to 181.7;
  tall opaque blockers 101.2 to 101.4; fractional/unknown 244.7 to 229.2.
  Block construction adds about 0.04-0.09 ms in that run. All four output RGB
  images match exactly. These are not captured ALTTP timings or full-frame times.
- Metal regression coverage passes 734/734, including 448 full-frame reference
  comparisons across slopes, block corners, fractional/unknown blockers,
  stochastic samples, partial frame blocks, and off-frame debug-disk endpoints.
  Release build succeeds. Actual authored-room timing/visual retest is pending.
  This is a conservative acceleration, not a real-time solution: dense gather
  remains too expensive. Bounded importance-sampled transport is the next
  architectural step; it changes estimator/noise behavior and needs separate
  energy/convergence validation rather than quietly reducing sample density.
