# Indirect Lighting Replacement Plan

## Status and Objective

**Priority update, 2026-10-26 (owner confirmed):** the 5 ms indirect-lighting
target still stands, but performance work is not the active goal. Correct height
coverage for every dungeon room and overworld area takes priority. The milestones
and measurements below are historical context and deferred work, not instructions
to resume lighting optimization ahead of geometry coverage.

Implementation began in September 2026. The independent transport oracle,
explicit material-reflectance data path, sampled GPU bounce estimator, and
scene-wide reflected-light boost are implemented. Connection count controls
work per receiver and per bounce; total work still grows with bounce count.
The Direct field still uses dense emitter enumeration. The user considers the
observed performance acceptable for this milestone. Visual tuning in the
authored dungeon and the reproducible 5 ms acceptance run remain open.

### September 24 milestone: controllable reflected energy

- **Implemented:** Remaster Scene Controls exposes `Reflected Light Boost`
  from 0 to 8 with live preview, undo, and profile saving. Profile schema v12
  and frame schema v17 persist the value. Older profiles and captures default
  to zero.
- **Energy behavior:** the multiplier is larger for darker receiver pixels,
  preserves each pixel's RGB ratios, leaves black absorbing, and caps every
  reflected channel at 0.95. It changes bounce energy without brightening the
  original artwork. The cap also applies to explicit material reflectance.
- **Validated:** portable profile/frame tests pass; the Metal lighting harness
  passes 751/751 checks on Apple M3 Max, including sampled transport, black,
  dark, bright, and white reflectance. The full macOS arm64 Debug app builds
  with the updated Metal shader. An ignored preview app is at
  `build/Snes9x-Reflected-Light-Boost.app`.
- **Observed before boost tuning:** the user saw roughly 2-3 ms indirect GPU
  time with two torches and 4 ms with four torches at 128 connections and one
  bounce; 16 bounces took roughly 40 ms. These are useful interactive
  observations, not a frozen-room benchmark or a post-boost visual review.
- **Next:** inspect the authored dungeon at several boost values and connection
  counts, choose a saved profile value if the image is useful, then capture a
  matching frame/profile for repeatable quality and timing comparisons. Check
  other rooms and moving scenes before changing visibility or adding denoising.
- **Range extension:** the reflected-light boost control and profile/frame
  validation now accept 0 through 8. A portable roundtrip at 8 and rejection
  above 8 pass, and the macOS arm64 Debug app builds. The updated preview app
  is `build/Snes9x-Boost-8.app`.

Completed foundation:

- `remaster/tests/indirect_lighting_reference.h` defines double-precision,
  camera-independent Lambertian finite-patch exchange, represented 2.5D
  visibility, exhaustive evaluation, and a deterministic uniformly sampled
  normalization oracle.
- `remaster/tests/indirect_lighting_reference_test.cpp` passes 19 deterministic and
  statistical checks covering energy, sidedness, blocker semantics, fixed seeds,
  and 4/8/16-sample convergence and variance.
- Profile schema v11 adds optional linear RGB `diffuse_reflectance`; frame schema
  v16 persists its value and authored-presence flag.
- Runtime material resolution uploads per-pixel RGB reflectance plus presence to
  Metal. Authored values override artwork, authored black remains distinct from
  absence, and older profiles/captures retain the exact artwork-derived fallback.
- The production Metal harness passed its initial 737 checks, the portable
  tests passed with warnings as errors, and the synthetic benchmark completed
  with exact accelerated and reference output. Current validation is recorded
  in the milestone above.
- The sampled GPU bounce builds a per-pixel source-power sum tree and mixes power,
  local 33x33, and broad uniform proposals with complete mixture-PDF weighting.
  The profile's sample count now means connections per receiver; every connection
  is averaged in the current frame. The Direct source field uses a
  camera-independent Lambertian response in production.
- The first GPU prototype passed checks for sampled finite-patch convergence,
  camera independence, authored black, and height-aware blockage. A synthetic
  256x224 complete-pipeline benchmark on the M3 Max measured 8 connections at
  0.784 ms for long open paths, 2.512 ms for low blockers, 1.745 ms for tall
  opaque blockers, and 3.352 ms for fractional/unknown blockers (nine-run medians).
  Sixteen connections exceeded 5 ms in the latter scene. These are synthetic
  single-bounce results, not the authored two-torch acceptance room.
- A later Metal harness run passed 744 checks, adding a three-source colored scene
  with fractional blockage compared against the independent exhaustive CPU
  oracle. Fifty-one measured GPU runs per configuration report median, p95,
  p99, and maximum for the combined sampled pipeline and isolated stages. On
  the M3 Max, the fractional/unknown blocker scene measures 3.310 ms median
  and 3.928 ms p95 at 8 connections, versus 6.676 ms median and 7.270 ms p95
  at 16. At 16 connections the known-low-blocker scene reaches 5.608 ms p95.
  Transport and visibility tracing dominate; visibility-field construction
  and source-tree construction each cost under 0.04 ms median in these scenes.
  Isolated stage timings use separate command buffers, so their sum is not the
  complete-pipeline timing.
- A supplied live screenshot shows one bounce at 16 connections, 8.60 ms for
  the whole Metal command buffer, 40.0 displayed FPS, and 13.96 ms lighting
  CPU time. It does not isolate indirect GPU time. At the time of the screenshot,
  the authored profile was v10 and did not contain explicit reflectance. The
  profile uses v11 but the provisional single RGB reflectance values for floor,
  wall faces, wall tops, gold doors, and torch bases were removed after a live
  screenshot showed their indirect light losing per-pixel color. The shader
  now uses painted-pixel albedo for those materials again; the user confirmed
  the colors returned to normal. In the available local schema-v15 capture,
  they cover 43,455 visible pixels after reapplying
  the profile. This capture is not proven to be the exact screenshot frame.
  Freeze a matching capture/profile before treating the room as the 5 ms
  acceptance case.
- The live connection control now permits 1-128 connections per receiver for
  quality and performance experiments. Recent screenshots at unspecified
  settings show 7.50 and 9.05 ms for the entire Metal command buffer, while
  CPU lighting field construction stays near 13.2 ms. Those numbers do not
  isolate indirect GPU work or establish that bounce count is free. Emulation
  frame-start gaps also vary with pacing and skipped/visible frames. Compare
  matched captures and isolated GPU stages before drawing a scaling conclusion.
- In a subsequent live authored-room check, the user observed approximately
  2-3 ms for indirect lighting with two visible torches and 4 ms with four
  torches at 128 connections and one bounce. Sixteen bounces took about 40 ms.
  The user considers this performance acceptable for now. The default setting
  remains available for lower-cost use; the 5 ms one-bounce target and broader
  acceptance scenes still need a reproducible capture-based check.
- Profile schema v12 and frame schema v17 now carry a scene-wide
  `reflectance_boost` control, editable in Remaster Scene Controls from 0 to 8.
  It scales each receiver's per-pixel RGB reflectance together by
  `1 + boost * (1 - luminance)^2`, capped at 0.95 for the largest channel.
  This lifts dark artwork more than light artwork, preserves hue and texture,
  leaves black absorbing, and keeps each channel below its incoming energy.
  It applies to authored reflectance as well as artwork fallback. The default
  zero reproduces the old art-derived response except that fully white authored
  reflectance is capped at 0.95. The Metal harness passes 751 checks including
  dark/bright/black and sampled-bounce cases, and the macOS arm64 Debug build
  includes the changed Metal shader. Visual review in the authored room remains.

The former dense indirect-lighting implementation was not suitable for real-time use.
At 256x224, one configured sample performs a complete dense radial gather rather
than tracing one or a small number of paths per receiver. After frame-tail
pruning, each participating receiver still examines roughly 1,300 in-frame
surface candidates. Candidates with nonzero transfer can each invoke a separate
pixel-by-pixel visibility traversal.

The pre-replacement interactive measurement reported approximately 100 ms of additional Metal GPU
time for one indirect bounce and one sample, on top of a roughly 12 ms frame.
The resulting indirect contribution is also barely visible in Composite view.
Visibility acceleration improves favorable synthetic cases but does not make
the dense gather viable.

Replace it with fixed-budget, height-aware sampled transport whose complete
indirect pipeline targets at most 5 ms per frame on the development Apple M3
Max at 256x224. The budget includes acceleration updates, multiple samples taken
within the current frame, transport, averaging, and any spatial resolve. It does
not include the existing Direct pass.

The 5 ms limit is an acceptance target, not a predicted result. The existing
roughly 12 ms non-indirect frame also leaves less than 5 ms before exceeding a
16.67 ms 60 Hz frame, so the implementation should retain headroom and report
whole-frame timing as well as isolated indirect timing.

## Product Decisions

- Preserve authored, height-aware 2.5D lighting rather than replacing it with a
  purely stylized 2D light-spreading model.
- Preserve authored normals, colored reflection, fractional occlusion, and
  elevated paths that pass over lower blockers.
- Generate and average all lighting samples within the current frame.
- Do not use temporal radiance accumulation, reservoirs, reprojection, or
  previous-frame indirect lighting in the first implementation.
- Accept some initial same-frame Monte Carlo noise. Evaluate a spatial denoiser
  only after the unfiltered estimator has a correct, stable mean.
- Begin with one additional collision. More bounces must share the fixed total
  work budget rather than multiplying it.
- Keep Direct and Indirect as distinct fields and diagnostics.
- Do not use ambient artwork contribution as transport input or repeatedly
  inject emission/direct radiance at later bounce orders.

## Why the Current Model Fails

### Workload

The existing `samples_per_frame` setting counts complete gather realizations,
not rays or connections per pixel. Each realization enumerates 16 angular
sectors, three lanes, and radial cells across the frame. The implementation is
therefore closer to dense approximate radiosity than a bounded path tracer.

At full resolution, the replacement should evaluate a deliberately small number
of useful connections per participating receiver:

| Connections per receiver | Maximum full-frame connections per bounce |
| ---: | ---: |
| 4 | 229,376 |
| 8 | 458,752 |
| 16 | 917,504 |

The first prototype should benchmark 4, 8, and 16 connections per receiver,
starting at 8. Inactive and non-GI pixels should exit before generating work.

### Energy Representation

The current shader derives diffuse reflectance from pre-shaded artwork as
`0.9 * paintedRGB^2.2`. An artwork channel of 0.25 consequently becomes roughly
0.043 reflectance. Baked darkness is interpreted as a strongly absorbing
material, so additional collisions can lose nearly all useful energy even when
the sampling and visibility are correct.

Explicit material diffuse reflectance is now available through profile schema
v11 and frame schema v16. Existing artwork-based reflectance remains the
compatibility/default source until representative materials are authored, but the
real-time preset must not depend on arbitrary bounce gain to compensate for dark
source art.

The ALTTP dungeon art is intentionally dark, so its painted color may be too
absorbing for a useful bounce. The new scene-wide boost compensates based on
per-pixel luminance without lightening visible pixel art. It preserves per-pixel
hue and texture; the provisional constant RGB material reflectance washed those
out. Tile-specific control remains possible future work if the global curve
cannot balance all tiles. Compare a frozen room before choosing a saved value.

The current rough-diffuse collision also evaluates outgoing response toward the
camera, stores only RGB, and reuses that value as radiance traveling toward
other surfaces. This makes intermediate transport camera-dependent and discards
the relevant outgoing direction. The first replacement should use an explicit,
camera-independent Lambertian transport field. View-dependent presentation
must remain separate. Direction-retaining rough or specular transport can be a
later feature after diffuse transport is correct and within budget.

### Existing Biases

The current connection cap and receiver total-form-factor cap must not be copied
unchanged into a stochastic estimator. In particular, the current total includes
blocked and dark candidates before scaling surviving incoming radiance. Develop
and validate finite-patch weighting and estimator normalization against a small
reference first. If a stability clamp remains necessary, expose and test its
bias separately.

## Proposed Transport Estimator

Replace radial candidate enumeration with a fixed number of sampled
surface-to-surface connections per receiver.

For each bounce:

1. Build a GPU sampling hierarchy or distribution over the previous bounce's
   eligible outgoing diffuse power.
2. For each participating receiver, draw a fixed number of candidates from a
   mixture of proposals.
3. Reject impossible facing pairs before visibility traversal.
4. Trace height-aware visibility only for potentially contributing pairs.
5. Evaluate geometric transfer, source emission/radiance, receiver BRDF, and
   explicit receiver reflectance.
6. Divide each contribution by its complete mixture probability density.
7. Average all configured samples, including misses and blocked samples.

The proposal mixture should include:

- A radiance- or power-weighted proposal so small bright surfaces are found.
- A local-distance proposal so nearby, high-form-factor exchange is represented.
- A broad proposal with nonzero probability for every eligible source so the
  estimator remains unbiased over represented geometry.

Do not keep only a subset of the current radial cells while retaining their old
area weights. Reduced deterministic quadrature and Monte Carlo estimation have
different normalization requirements.

Direct lighting may remain unchanged for the first transport prototype. Its
result becomes the source field for the first indirect collision. Later bounce
orders consume only the previous order's outgoing field.

## Geometry and Visibility

The available scene is a visible 2.5D surface representation, not a complete 3D
room:

- Each visible pixel supplies one `(screenX, screenY, authoredZ)` point.
- Normals may be authored independently of the height field and should initially
  be treated as shading normals.
- Reflective surfaces and shadow blockers are independent. A floor may reflect
  while having zero occlusion coverage.
- Occlusion coverage is fractional transmittance, not surface alpha.
- Unknown-height pixels do not block visibility, even with occlusion coverage.
- Hidden floors, ceilings, overhangs, wall backs, and offscreen paths are absent.

The replacement must not silently invent watertight geometry or treat every
reflective pixel as an opaque solid.

### Initial Backend

Use a hierarchical 2.5D XY structure with conservative height bounds and exact
local tests as the baseline intersection backend. Maintain separate data for:

- Reflective surface candidates.
- Known-height blockers and their coverage.
- Unknown-height blockers requiring conservative fallback.

This backend establishes transport correctness without committing to a dense 3D
volume. The existing 8x8 maximum-blocker-height field may inform the hierarchy,
but it cannot locate nonblocking reflective surfaces by itself.

### 3D Distance-Field Prototype

A 3D distance field is feasible and should be evaluated as an acceleration
backend. Use a conservative unsigned distance bound because the represented
surfaces are open patches without a reliable inside/outside classification.
Sphere tracing may skip empty volume, but every near-surface hit must resolve
against exact local geometry and blocker coverage.

Requirements:

- Include thin blockers and reflective patches in conservative distance bounds.
- Never overestimate a safe step; interpolation and quantization must not skip
  thin geometry.
- Do not turn padded acceleration geometry into reflective thickness.
- Apply fractional attenuation once per represented crossing, not once per
  sphere-tracing step.
- Route unknown-height blockers through a conservative exact path.
- Parameterize Z resolution against `coordinate_scale`; do not assume the
  current scale of 128 is a universal maximum.
- Include field construction and rebuilds in performance measurements.

For scale only, a 256x224x128 `R16Float` texture is about 14 MiB before scratch
resources. Memory is plausible on the target hardware, but construction cost,
thin-feature conservatism, and dependent texture reads may make it slower than
the hierarchical 2.5D backend once connection count is bounded.

Benchmark the hierarchy and 3D distance field with the same samples, random
seeds, estimator, and exact-hit policy. Adopt the distance field only if it wins
complete-pipeline time without violating visibility tests.

## Performance Budget

Initial stage allocations for a 5 ms indirect target:

| Stage | Target |
| --- | ---: |
| Source distribution and transport-field preparation | 0.5 ms |
| Visibility acceleration update | 0.5 ms |
| Sampling, intersection, visibility, and scattering | 3.0 ms |
| Same-frame averaging and output resolve | 0.5 ms |
| Headroom | 0.5 ms |
| **Total** | **5.0 ms** |

These are engineering limits, not expected timings. Every stage needs GPU
timestamps in the standalone benchmark. Report median, p95, p99, and maximum,
not only the fastest or average frame.

Measure at least:

- Static geometry with moving lights.
- Animated and scrolling geometry requiring acceleration rebuilds.
- Two authored torches in the reported room.
- Long unoccluded paths.
- Dense low blockers.
- Tall opaque blockers with early termination.
- Fractional and unknown-height blockers.
- 4, 8, and 16 connections per receiver.
- One and two bounce orders sharing a fixed connection budget.

The acceptance run must keep `S9X_REMASTER_GI_METRICS` disabled because its
readbacks and diagnostic passes alter normal GPU cost.

## Reference and Quality Validation

The completed portable CPU reference is the correctness oracle for the new
camera-independent diffuse transport model. It is for small scenes, not a
real-time implementation and not the current dense shader's output.

Required deterministic and statistical cases:

- Neutral walls visibly illuminate a shadowed floor.
- A colored wall transfers the expected hue to a second surface.
- Black reflectance absorbs energy.
- Tiny bright relay patches remain represented in expectation.
- Coplanar and back-facing surfaces obey the chosen sidedness rules.
- Thin walls block without light leaks.
- Elevated paths pass over lower blockers.
- Fractional coverage attenuates rather than becoming binary.
- Unknown-height blockers follow conservative behavior.
- Four, eight, and sixteen samples converge toward the same mean.
- Increasing sample count reduces variance without changing mean brightness.
- Changing camera direction does not change intermediate diffuse transport.
- Fixed seeds produce deterministic test output.

The current 19-check portable suite covers these transport and convergence requirements.
Camera independence is structural: no camera value exists in the reference
transport API. The remaining Phase 1 work is the authored two-torch baseline
archive and its Direct/current-bounce timing and image captures.

Validate the authored two-torch room with a fixed profile, capture, exposure,
and camera. Record Direct, Indirect, Direct+Indirect, and Composite images. The
Indirect field must make a useful, explainable contribution to Composite without
an arbitrary post-transport gain.

If the room remains dark, diagnose in this order:

1. Source distribution and estimator weighting.
2. Represented source/receiver facing.
3. Height-aware visibility.
4. Explicit material reflectance.
5. Missing hidden/offscreen geometry.

Do not compensate by adding artwork ambient to transport, removing facing tests,
or repeatedly reinjecting Direct.

## Spatial Denoising Follow-Up

Do not include denoising in the first estimator-correctness milestone. Once raw
sampling has the correct mean and measured variance, evaluate a small same-frame
spatial filter guided by:

- Height and depth discontinuities.
- Authored or derived normal differences.
- Material identity and reflectance.
- Participation boundaries.
- Blocker edges and disocclusions.

The filter must fit inside the same 5 ms total budget. It must not blur light
through walls, across unrelated sprite layers, or from UI into world surfaces.
Temporal history remains out of scope until same-frame transport has been
evaluated in motion.

## Controls and Diagnostics

Replace or relabel the current sampling control so it describes actual
connections or samples per receiver. One sample must no longer mean one complete
dense gather.

Expose diagnostics for:

- Connections generated and rejected before visibility.
- Visibility rays and average traversal steps.
- Source-distribution construction time.
- Acceleration construction time.
- Sampling/transport time per bounce.
- Resolve/filter time.
- Mean, peak, and total outgoing radiance per order.
- Estimator variance for representative pixels or tiles in benchmark mode.

Keep high-cost readback diagnostics opt-in and out of normal timing runs.

## Implementation Phases

### Phase 1: Baseline and Reference

- [ ] Freeze a reproducible capture/profile for the two-torch room.
- [ ] Record Direct-only and current one-bounce GPU timing and radiance metrics.
- [x] Define explicit Lambertian reflectance and finite-patch transfer equations.
- [x] Build an exhaustive small-scene reference and convergence tests.

Exit criteria: reference equations and energy behavior are reviewed; small-scene
tests cover the required cases; baseline images and timing are archived.

### Phase 2: Fixed-Budget Estimator

- [x] Add explicit diffuse reflectance to the transport field/profile path.
- [x] Build the GPU source-power distribution.
- [x] Implement 4/8/16 sampled connections with mixture-PDF weighting.
- [x] Use existing exact height-aware visibility initially.
- [x] Keep all averaging within the current frame.

The next implementation slice is an authored two-torch capture and direct/current
bounce baseline, now with the reflected-light boost available for visual tuning.
Preserve the room's per-pixel color. The sampled-output comparison includes a
three-source fractional-blockage fixture, and the synthetic benchmark has
isolated-stage timings and complete-pipeline percentiles. Measure estimator
variance and the authored room before visibility-backend replacement or denoising.

Exit criteria: increasing sample count converges toward the exhaustive reference;
camera movement does not alter diffuse intermediate transport; the two-torch
room has visibly useful bounce energy.

### Phase 3: Visibility Backend Comparison

- Implement hierarchical 2.5D surface/blocker traversal.
- Prototype conservative unsigned 3D distance-field construction and tracing.
- Use exact local hit/coverage resolution for both.
- Benchmark complete rebuild and reuse cases with identical transport samples.

Exit criteria: choose one backend based on correctness and complete-pipeline
median/p95/p99 timing. Remove the losing experimental path unless it remains
useful as a documented reference.

### Phase 4: Real-Time Integration

- Allocate a fixed per-frame connection budget across bounce orders.
- [x] Update scene controls to use connections per receiver and expose bounded
  reflected-light boost.
- [ ] Complete per-stage GPU diagnostics in the live authored room.
- Integrate resource reuse and asynchronous presentation safely.
- Preserve all Direct/Indirect/Composite view contracts.

Exit criteria: one useful indirect bounce with multiple same-frame samples is at
or below 5 ms in the authored acceptance room and representative stress scenes,
with no correctness regression in height-aware visibility.

### Phase 5: Noise Reduction and Additional Bounces

- Profile raw variance and add an edge-aware same-frame spatial filter only if
  necessary.
- Evaluate a second bounce by sharing, not duplicating, the fixed work budget.
- Revisit directional rough diffuse or specular transport only after diffuse
  quality and timing are stable.

Exit criteria: the total indirect pipeline, including filtering and all enabled
bounces, remains within the 5 ms target. Image quality improves without temporal
ghosting or cross-surface light leaks.

## Non-Goals for the First Implementation

- Full watertight room reconstruction.
- Hidden or offscreen bounce geometry.
- Temporal accumulation or reprojection.
- ReSTIR-style temporal reservoirs.
- Glossy/specular multi-bounce transport.
- Refraction or participating media.
- Treating the existing artwork as physically calibrated reflectance without
  authoring support.
- Preserving the current dense gather's biased output as visual ground truth.

## First Deliverable

The first implementation deliverable is one camera-independent diffuse indirect
bounce with explicit reflectance, multiple current-frame samples, height-aware
visibility, and isolated GPU stage timings. It must produce visible, physically
explainable energy in the authored two-torch room and demonstrate a credible path
to the 5 ms complete indirect budget before work proceeds to denoising or extra
bounces.
