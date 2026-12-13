# User-authored castle column reference

## Evidence and preservation

Comparison requested after approximately four hours of manual user authoring.
Reference capture: `frame_overworld_x08a7_y0718.s9xrmf`. Column screen origin
(69,45), 32x56 pixels, 28 placements, 14 unique canonical identities reused H-flipped.
This is overworld reference-object authoring, not dungeon room-height approval.

- Live profile: `remaster/profiles/ALttP/alttp-profile.toml`.
- User snapshot: `build/remaster-geometry/column-authoring/user-comparison/user-profile.toml`.
- Snapshot SHA256: `e2ac4b574a65ae2d64a2deeab42c077ab154b8e8313bdd6af5724bc7d18b9d33`.
- Original AI arrays: `build/remaster-geometry/column-authoring/additions.json`.
- Pre-AI profile: `build/remaster-geometry/column-authoring/pre-columns-profile.toml`.
- Read-only comparison script: `build/remaster-geometry/column-authoring/compare-user.py`.
- Detailed rows/per-tile changes: `user-comparison/comparison.json`.
- Assembled data: `user-comparison/assembled.npz`.
- Geometry and diagnostic-light comparisons: `geometry-comparison.png`,
  `lighting-comparison.png`, under `user-comparison/`.

Do not run `author.py` to compare user work: it regenerates original proposal
artifacts and then asserts profile equality against the obsolete AI proposal.
Do not restore those proposal arrays over the user-authored profile.

## Measured changes

- 750/896 canonical height samples changed (1500/1792 assembled footprint pixels).
- 621/896 canonical normal vectors changed; 13/14 normal arrays changed.
- All14 height arrays changed. Heights span0..38 versus AI0..36.
- Mean absolute height difference3.70; maximum16. This is not a uniform scale shift.
- Mean angular normal difference28.66 degrees, median31.11;960 assembled pixels
  differ by more than30 degrees. Runtime-style decoded/normalized vectors used.
- Approximately vertical normals (abs(nz)<.02):304 assembled pixels versus AI0.
  Near-upward normals (nz>.99):454 versus AI760.
- No noncolumn asset changed against the preserved starting profile. Column
  nongeometry fields were preserved. Height preview multiplier changed12->6;
  coordinate_scale remains200. Do not mistake preview contrast for height scaling.
- Native profile parser/serialization round-trip passed. Analysis did not edit
  the live profile; no in-game shadow validation performed in this comparison.

## Interpretation by surface

### Capital

AI treated almost all the capital's broad upper region as one height32/+Z slab.
User heights instead decline across the projected surface, including at its
outer edge: first rows32,31,30,30,29,28... . User normals also vary over the stone
between recesses, rather than assigning +Z to nearly the entire top.

Dark decorative openings are explicitly recessed: sample(5,11) goes32->22;
central opening samples(15,18) and(15,20) go32->22 with approximately+Z normals.
Their boundaries have distinct face normals. AI deliberately omitted this depth,
mistaking ambiguity in the image for justification to flatten recognizable relief.

Green ornament is not a centered generic chamfered square: centerline top reaches
38 and then descends38,37,36,35,34,...32. Front sample(15,10) is near+Y with nz~0,
versus AI's diagonal+Y/+Z. Respect this raised front-facing volume.

### Capital lip and shoulder

Some broad curved-lip normals survive: at(15,24), user(-.03,.93,.37) is almost
AI(-.03,.92,.39), but height32->28. The user did not reject all analytic curvature;
the major issue was its placement, extent, elevation, and missing relief detail.
At(15,32), the shoulder is height21 rather than26, with a more upward-facing
normal(approximately0,.39,.92).

### Shaft and panels

User normals explicitly separate flat/inset/faceted regions within the curved
body. Example(10,35): AI(-.19,.59,.78), user(-.70,.71,~0). Center front sample
(15,40): height17->13, normal(0,.90,.44)->(0,1,~0). Nearby(10,40) is+Z instead.
Thus the green/decorative panel region is not a flush generic cylinder. Exact
intent of each face should remain a user interpretation, not a universal rule
that all green pixels or dark pixels imply a particular material or shape.

### Foot and square plinth

User retains some original rounded-foot normals but changes its contour/elevation.
The plinth resolves horizontal deck, side faces, chamfers and front distinctly.
At(0,50) height4->0, normal near+Y/+Z becomes-X; at(2,50) height4->3 with a
left/up bevel; at(15,51) height4->3 becomes a gentler front/up normal. Ground
beside the column reaches0 rather than carrying the AI's rectangular height2/4
padding. Do not automatically extend the nearest object's height across a tile.

## Reusable authoring lessons

1. Segment visible structural parts and their small relief faces before fitting
   smooth models. A cylinder/ellipse is a part prior, not the whole object.
2. Projected 'top' pixels need not share one height. Use this user reference to
   calibrate stylized depth/projection, without deriving a universal camera ratio
   from one object.
3. Explicitly model recess bottoms, boundary faces, shoulders, raised ornaments,
   inset panels and plinth bevels. Do not discard all painted detail as texture.
4. Use planar normals for actual faces, including nz~0 vertical faces. Do not add
   a universal positive-Z tilt merely to make every surface receive frontal light.
5. Preserve smooth curvature where the surface really curves, with deliberate
   discontinuities at facet boundaries. Smoothing must not erase the architecture.
6. Separate base footprint/ground from the object even within the same8x8 tile.
7. Judge neutral-albedo normal lighting as well as artwork shading: the user's
   architecture remains identifiable without its painted highlights; the AI version
   reduces to a largely smooth cap and cylinder. Numeric coverage is not quality.
8. Height controls occlusion; normals control local response. Author both from
   the same surface interpretation, but do not force normals to be derivatives of
   quantized height bands or force every chamfer to be smooth.

These are lessons for future proposals, not authorization to alter this reference
or automatically propagate its heights/material assumptions to unrelated objects.
