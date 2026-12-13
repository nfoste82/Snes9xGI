# Reference-guided world height and normal generation

## Purpose and input contract

Use this workflow when inferring geometry over large overworld areas with user
examples. The goal is to extrapolate **surface interpretation and authoring style**,
not copy a few height constants onto every vaguely similar object. Correct numeric
coverage is necessary but cannot establish reconstruction quality.

There are two distinct experiment modes:

- **Reference-guided:** the brief explicitly permits the reference examples below,
  their crops, arrays and lessons. Record which references were actually loaded.
- **Height-blind:** consume only the brief's allowlisted scene evidence. Do not
  read the profile, reference arrays, previous reconstructions or these examples'
  numerical details if prohibited. Reference-guided results must never be reported
  as an independent height-blind experiment.

Keep the ROM-only sealed bundle unchanged. Supply references beside it as a
separate input set. Historical Opus/Sonnet height-blind briefs remain historical;
write a new brief/run directory rather than changing their recorded conditions.

## Reference examples to inspect, not just mention

### 1. User-corrected castle column: mixed architectural surfaces

Read [the measured comparison](08-column-authoring-reference.md), then open:

- `build/remaster-geometry/column-authoring/user-comparison/geometry-comparison.png`
- `build/remaster-geometry/column-authoring/user-comparison/lighting-comparison.png`

The images show artwork, AI proposal and user correction. Numeric evidence:

- `user-comparison/user-profile.toml`: pinned user snapshot, SHA256
  `e2ac4b574a65ae2d64a2deeab42c077ab154b8e8313bdd6af5724bc7d18b9d33`.
- `user-comparison/assembled.npz`: `new_height` and `new_normals` are the user's
  56-row x32-column assembled fields; `old_*` are the inferior AI proposal.
- `column-tiles.json`: canonical hashes, origins and flip metadata.
- `additions.json`: **original AI proposal, not the corrected reference**.

Paths above are relative to `build/remaster-geometry/column-authoring/`.
Reference crop origin is screen(69,45) in `frame_overworld_x08a7_y0718.s9xrmf`.
Local example coordinates below are(x,y), indexing arrays[y,x].

The user changed84% of unique heights and69% of unique normal vectors. This was
primarily a failure of surface interpretation, not scale calibration:

| Surface example | Inferior initial proposal | User reference | Transferable lesson |
|---|---|---|---|
| Capital recess(5,11) | height32, +Z like surrounding top | height22, +Z recess bottom, separately faced rim | Recesses need depth **and** boundary faces; dark pixels alone are not a mask |
| Raised ornament(15,10) | height36, diagonally front/up | height32, approximately+Y with nz~0; upper ornament reaches38 | Raised ornaments can have fronts, bevels and top facets, not one generic bump |
| Shaft panel face(10,35) | normal(-.19,.59,.78) | normal(-.70,.71,~0) | Allow true vertical facets inside an otherwise curved assembly |
| Shaft front(15,40) | height17, normal(0,.90,.44) | height13, approximately(0,1,0) | Do not bias every face toward the viewer to get pleasing frontal illumination |
| Nearby shaft detail(10,40) | cylinder-like normal | approximately+Z | A horizontal ledge can sit within a visually vertical shaft region |
| Plinth side(0,50) | height4, front/up normal | height0, approximately-X | Square side faces and adjacent ground must not inherit cylinder/deck geometry |

The broad capital also has varying heights rather than one height32 slab. Some
curved lip/foot normals were retained. The lesson is not to eliminate curvature:
it is to put curves, facets, recesses and horizontal ledges in the correct places.
Heights22/32/38 are specific evidence for this column, not a world palette.

### 2. Approved courtyard tree: smooth organic curvature

The user approved the completed tree heights and smooth normals before column
authoring. At the time of the pinned column snapshot, the `Large_tree` obstacle
group and its36 canonical assets preserve that example in the same profile.
Review material:

- `build/remaster-geometry/tree-height-completion/artwork.png`
- `build/remaster-geometry/tree-height-completion/height.png`
- `build/remaster-geometry/tree-height-completion/normals-lighting-comparison.png`
- `build/remaster-geometry/tree-height-completion/normals-additions.json`

The reference crown uses one smooth, slightly tilted hemispherical normal field
across tile boundaries rather than differentiating integer height terraces.
Trunk/roots have separate treatment; ground remains distinct. Transfer this to
**appropriate rounded organic parts**, not to all foliage as one merged blob,
nor to capitals, roofs, faceted rocks or other architectural parts.

These references live in ignored `build/` output, not a portable checked-in
dataset. Before delegating to another checkout/model, stage explicit copies of
the permitted crops/arrays, provenance and coordinate conventions in its input
directory. Verify files and snapshot digest. If missing, report that the reference
is unavailable; do not claim to have inspected it or substitute original AI arrays.

## Required generation workflow

### A. Observe and segment before fitting

1. Inspect a full-area overview, then native-pixel crops of each object family.
   Do not fit every object from a reduced1024-wide overview alone.
2. Inventory families and variations: terrain, water/banks, wall faces/tops,
   corners, roofs, gates, columns, fences, trees, shrubs, rocks and small props.
3. Identify instances and their parts. For a column this includes capital top,
   recess bottoms/rims, ornament, lip, shoulder, shaft faces/panels, foot, plinth
   deck/sides and surrounding ground. Equivalent decomposition applies elsewhere.
4. Label structural boundaries, smooth joins, sharp facets, and uncertain details
   before choosing primitives. Analytic cylinders, ellipses and planes are part
   priors, not permission to smooth the whole bounding box.
5. Use silhouette, repeated structure and contact evidence together. Palette colors
   repeat across unrelated objects. Painted darkness can mean cast shadow, recess,
   material or outline; brightness-to-height is not a reconstruction method.

### B. Establish heights and local response together

6. Anchor supporting terrain/floor and instance bases, then local part heights.
    Respect lower/upper contacts and direction of projected faces. A rough overall
    top-height estimate does not determine a whole object's surface field.
    Keep `scene_height = placement_base + local_height` explicit: elevated authored
    objects retain their local heights/normals; infer the base from neighboring
    support, not a generic floor-number constant or shared tile hash. Save placement
    masks/bases separately, validate authored LOCAL fields against the pinned source,
    and subtract each placement base before exporting composed scene heights back
    to canonical local layers. Never shift ground-floor uses of the same hashes.
7. Do not assume an image region called 'top' is one constant-height plane. Compare
   its projected depth treatment with the reference; record the convention used.
   One example does not uniquely calibrate a universal orthographic camera.
8. Assign normals by surface type: planar on faces, horizontal on genuine ledges,
   smoothly varying on curved parts, discontinuous across sharp face boundaries.
   Use near-zero Z for vertical faces where appropriate. Never globally clamp
   normals toward+Z to make a lighting preview brighter.
9. Author heights and normals from a common part interpretation. Heights determine
   blocking geometry; shading normals determine response. Normals may deliberately
   differ from gradients of the projected/quantized height representation. Explain
   this where important; do not differentiate integer height bands into contour rings.
10. Stop object masks at their actual footprint, including within mixed8x8 tiles.
    Ground should retain its own base/normal, not the nearest prop's height.
    A single visible height field cannot describe independent overlapping surfaces.
    Hidden ground/underpasses need explicit additional representation, not an
    invented ground sample that overwrites the canopy or bridge above it.

### C. Extrapolate by demonstrated similarity

11. Fit and review **one representative per family**, including a hard variation,
    before applying it to hundreds of instances. This is algorithm calibration,
    not manual pixel authoring of every instance.
12. Reuse the fitted part model for matching assemblies with verified orientation,
    size and support context. Transfer topology/part relationships to related but
    nonidentical objects, then refit boundaries and relative proportions.
13. Keep separate nearby tree crowns and disconnected objects. Do not merge them
    merely because their colors/collision samples touch. Do not join structures
    across different bases or weld a prop to a wall without contact evidence.
14. Author in assembled space first, then canonicalize. Profile normals decode as
    byte/127.5-1 and normalize; +X right, +Y down,+Z viewer. H/V tile transforms
    reflect positions and negate X/Y respectively. Check reused hashes, repeated
    placements and flips; context-dependent geometry must not be forced into one
    canonical array. Area inference and runtime publication are separate steps.
15. Collision is supplementary behavior evidence, not physical elevation or
    normal direction. Blocking pixels do not imply full solid columns down to0;
    normal movement samples do not prove an area is ground or one floor level.

## Review gates for a large-area proposal

Produce, open and assess all of the following before calling a candidate better:

- Complete-area heights with a documented fixed scale; explicit confidence and
  authored/inferred/fallback/unknown provenance, not uncertainty encoded as height0.
- A native-resolution normal field with coordinate/encoding conventions when
  normals are part of the task. If only heights are requested, state that a
  height-only result does not establish the reference's intended local lighting.
- Paired artwork/height/normal crops of each family and difficult transitions.
- **Neutral-albedo lighting under left, right and low-front lights**, plus artwork
  lighting. Architecture should survive without painted highlights. Also inspect
  curves for quantization bands, planar regions for unwanted rounding, and faces
  for correct directional response. These are diagnostics, not runtime validation.
- Height seams and angular normal differences only across joins intended to be
  continuous. Sharp facet/recess edges are not errors to smooth away.
- Distinct object silhouettes, recesses, caps, feet and ground contact retained;
  no blank/omitted foliage or low-confidence objects silently flattened away.
- Numerical sanity, unit-normal/finite checks, deterministic regeneration and
  instance reuse/flip consistency. Report distributions and failure examples,
  not merely a favorable solved percentage.
- A concise assumptions ledger: reference used, transferable rule, adaptations,
  confidence and remaining evidence gaps. Compare against the original baseline
  visually, not just via coverage. User preference governs artistic interpretation.

For runtime integration, validate actual effective placement heights, material/
sheet/shell semantics and shadows under low lights. Correct arrays alone do not
prove mesh behavior. Provisional background ground has distinct provenance and
must not count as successful object reconstruction. Existing dungeon complete-room
v2 gates remain unchanged and are outside this overworld reference workflow.

## Copyable brief addition for a reference-guided run

> This run is reference-guided, not height-blind. You may inspect only the explicitly
> supplied user column and approved tree reference assets, in addition to the scene
> artwork/collision inputs listed in this brief. Inspect the reference images and
> numeric fields before generation. Treat corrected column arrays as the reference;
> the original AI column is a failure example. State which files you used.
>
> Reconstruct assemblies as parts: flat/vertical facets, smooth curves, recesses,
> rims, ledges, ornaments, feet and distinct ground. Fit curves within parts without
> smoothing away architectural boundaries. Use smooth authored normals independent
> of quantized height terraces for organic curves; retain vertical normals and
> planar faces for architecture. Reference heights calibrate those objects, not
> every roof/tree/wall. Do not use brightness or collision as a numerical height map.
>
> First validate representative objects from each family using native crops and
> neutral-color lighting from left/right/low-front, then extrapolate matching
> assemblies across the area. Keep uncertainty/provenance separate from heights.
> Include foliage and difficult objects, check bases and orientation, and report
> unsupported assumptions. Preserve the user references and produce separate,
> reproducible candidate outputs. Do not claim runtime correctness from previews.
