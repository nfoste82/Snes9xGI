# Remaster Phase 3: Frame Captures

Frame v39 appends doorway support/direction bytes per asset metadata record.
Doorway is appended role10; Door remains8 for actual leaves. Pre-v39 captures
migrate historical Door8 to Doorway10 without changing baked placement offsets.
See `remaster/historic-investigations/doorway_support_report.md` and `remaster/docs/authoring/doorway_authoring.md`.

Frame v35 stores ordinary, facing/flip, and placement-local height layers as
64 signed little-endian int16 samples; schemas before v35 decode the original
unsigned bytes. GPU fields and /255 coordinate-scale calibration are unchanged.
See `remaster/docs/authoring/signed_heights.md`.

Optional `HES1` trailing appendix stores source-only HUD-covered emission (current
schema unchanged). Tag + u32 count, then 33 bytes/pixel: finite float XYZ, depth,
normal XYZ, authored RGBA bytes, strict omnidirectional byte. No receiver/scene
pixels are replaced. SCN1 may precede HES1; bounded records and duplicate/truncated
appendices are rejected. Older captures decode unchanged; older readers reject
captures with HES1. See `remaster/docs/lighting/offscreen_emitters.md` for transport and checks.

Frame v29 adds Door (stable role value 8, appended without renumbering other
roles). Only Door asset metadata has an extension after the omnidirectional
byte: a strict 0/1 mask-present byte, then a little-endian uint64 if present.
Non-door records gain zero bytes. Absent and present-zero differ. Masks are
canonical row-major (bit y*8+x); packet tilePixel is already canonical, while
placement-space sampling applies H/V once. v1-v28 decode without masks; Door
role is rejected in those legacy versions. v29 requires an updated reader.
The v28 SCN1 appendix is unchanged. Masks are authoring metadata only and do
not supply placement heights or doorframe attachment evidence.

Frame v25 adds a one-byte authored tile role after each v24 asset-metadata
combined-emitter list. Values are the stable `RemasterTileRole` enum (unknown,
floor, wall, wall corner, obstacle, stair top, stair bottom, other); invalid
values fail deserialization. Older frame versions default to unknown. The
Tile Types overlay uses captured roles independently of lighting and preserves
sprites/HUD. v23 and earlier compatibility checks remain in the portable
test, including removal of the new role byte when constructing older fixtures.

Capture schema v19 is current. Schema v14 adds camera direction, schema v15 adds
the height-preview multiplier, schema v16 adds optional explicit linear RGB
diffuse reflectance to material snapshots, and schema v17 adds scene-wide
reflected-light boost. Schemas v1-v13 decode with camera
direction `[0, 0, -1]`; captures through v15 use artwork-derived compatibility
reflectance when no loaded profile supplies an explicit value.
Schema v18 stores each tile instance's PPU sprite priority and applied height
offset. Schema v19 stores an optional Link normal turn for generated side
silhouettes. Older captures decode with these values zero.

## Implemented Slice

The first Phase 3 slice adds an owned, platform-neutral `RemasterFrame` and a
versioned deterministic binary capture. It contains:

- The tightly packed original RGB555 game frame.
- Main-screen and subscreen visible owner metadata.
- Per-pixel links to deterministic tile-instance records.
- Separate main/subscreen links remain authoritative. A main-screen backdrop
  with instance zero is not missing metadata when color math uses a linked
  subscreen BG/OBJ contributor; replay lighting and Pixel Inspector select that
  decoded contributor and report both owners. Supported BG/OBJ owners with a
  zero instance remain a capture defect and are counted separately by
  `remaster/tools/remaster_frame_summary.cpp`.
- Tile identities, source context, palette, VRAM address, profile match status,
  winning rule line, asset group, and material name.
- Canonical decoded 8x8 tile indices.
- A snapshot of profile material values used for offline work.
- The profile ROM SHA-256 and an empty versioned light table reserved for later
  authored lights.

The packet uses only fixed-width integers, floats, strings, and owned standard
containers. It contains no Metal, Objective-C, PPU, or `GFX` types.

Frame schema v4 adds canonical 8x8 height samples and each asset's nearest or
linear reconstruction setting. Frame schema v5 adds the exact canonical 8x8
source coordinate for every linked visible pixel. The decoder retains v1-v4
compatibility; older captures simply have no exact source coordinate and cannot
drive per-pixel remaster lighting.

Frame schema v6 snapshots each asset's optional per-pixel RGBA emission layer.
The decoder retains v1-v5 compatibility; those captures simply have no authored
emission data.

Frame schema v7 snapshots the profile lighting-space coordinate scale. Frame
schema v8 adds authored per-pixel normals and tile-instance horizontal/vertical
flip flags. Frame schema v9 stores the selected indirect-bounce count. Older
captures use scale 16, have no authored normals or explicit flips, and disable
indirect transport respectively. Visible v5-v7 instances infer legacy flips from
the direction their canonical source coordinates advance.

Frame schema v10 snapshots each asset's `direct_lighting_opposite_facing`
setting. Captures through v9 decode it as disabled. The setting affects only the
direct-light normal response; it does not alter visibility or indirect transport.

Frame schema v11 snapshots the profile-wide indirect roughness. Captures through
v10 decode it as `1`, preserving diffuse Lambertian bounce transport.

Frame schema v12 snapshots original-scene RGB contribution, samples per frame,
and within-render sample accumulation. Older captures default to `0.65`, one
sample, and accumulation enabled.

Frame schema v13 snapshots an averaged visible RGB555 color and visibility mask
for each canonical tile pixel observed during a bounded animation capture. This
retains artwork colors for identities that are absent from the representative
frame while keeping schema v1-v12 captures readable.

Frame schema v14 snapshots the finite nonzero camera-direction vector. Frame
schema v15 snapshots the height-preview multiplier. Frame schema v16 appends an
authored-presence byte and, when present, three linear RGB float components to
each material record. The presence byte distinguishes authored black from an old
or unauthored material. Frame schema v17 stores a finite `reflectance_boost` in
`[0, 8]` after the other lighting-space settings. Captures through v16 decode
it as zero. The decoder remains compatible with schemas v1-v16.

## Capture Workflow

On macOS, press `Command-Shift-F` or select **View > Capture Remaster Frame**.
The matching remaster profile must be loaded first; captures without an active
profile are rejected because they cannot contain authored metadata. The next
completed live frame is written atomically to:

```text
~/Library/Application Support/Snes9x/Remaster/frame.s9xrmf
```

Capture is request-driven. Normal frames do not build the asset, instance, or
pixel-link tables. Interlaced rendering continues to finalize only after the
completed display field. Finalization runs after mid-line correction rerenders
and before host messages are drawn, so the stored color and metadata describe
the authoritative game frame rather than macOS overlays.

## Binary Format

The v1 stream starts with the eight-byte magic `S9XRMF\0\1`. Every scalar is
encoded explicitly in little-endian order; no native struct memory, padding,
pointer, path, timestamp, or host-dependent `size_t` value is serialized.
Floats use their 32-bit IEEE representation. Tables have fixed canonical order:

- Pixels are row-major and exclude framebuffer pitch padding.
- Assets and materials use their ordered map traversal.
- Tile instances use deterministic software-render encounter order.
- Each visible `instanceId` is one-based; zero means no captured tile instance.

`S9xWriteRemasterFrame()` uses a temporary sibling followed by rename, matching
the inventory's failure-safe publication behavior.

## Offline Inspection

`S9xReadRemasterFrame()` strictly decodes supported v1-v17 captures and rejects
bad magic, unknown versions, truncation, trailing bytes, invalid enums,
impossible counts, and out-of-range instance references.

Portable helpers support the Phase 4 workbench's initial data path:

- `S9xRemasterFrameInstanceAt()` maps a captured screen coordinate to its tile
  instance, asset identity, profile rule, group, and material.
- `S9xRemasterFrameOccurrences()` returns every main- or subscreen pixel using a
  selected tile identity.

## Offline Replay

On macOS, pause emulation or leave it stopped, then select **View > Open
Remaster Frame...** and choose a `.s9xrmf` capture. The engine strictly decodes
and retains the owned packet, then presents its tightly packed RGB555 image
through the existing Metal path without running an emulated frame or copying
into `GFX.Screen`.

The existing `Command-Shift-K` debug control cycles Original, Surface Overlay,
and Surface IDs while replaying. These views use the retained packet's captured
main-screen owners rather than mutable live ownership arrays. Resuming emulation
releases replay state and restores normal live presentation. Metal presentation
is serialized, source and owner pitches are explicit, invalid dimensions are
rejected, and a missing drawable is reported as a presentation failure.

`Command-Shift-L` toggles the offline remaster-lighting result. `Command-Shift-D`
enables lighting and cycles focused GI diagnostics:

- Composite: the final painted ambient, direct-light, emission, and accumulated
  indirect-light result.
- Occlusion: authored samples range from green at zero to red at full
  occlusion; tile pixels without an authored override display default 255 coverage.
- Visibility: cyan pixels see the test light and near-black pixels are shadowed.
- Direct Light: only the warm direct-light contribution, without ambient.
- Difference: an amplified absolute difference from the original captured frame.
- Height: the reconstructed lighting-space height field.
- Indirect Light: accumulated indirect contribution without ambient or direct.
- Normals: the instance-transformed authored or height-derived normal field.
- Direct + Indirect Light: both transport contributions without painted ambient.

Authored emission replaces the temporary center-screen test light. Visible
emissive pixels add self-emission and each visible emissive tile instance produces
one provisional point light at its emission-weighted XY position and authored
height, with a minimum height byte of one. Its RGB radiance derives from the
visible emissive source pixels and their intensities. The current influence scale
is 96 source pixels with inverse-quadratic-style falloff.

These views deliberately force original-color presentation rather than mixing
with Surface Overlay or Surface IDs, so each image isolates one lighting input or
result. Use the lighting toggle to compare the selected GI view with the original.

## Validation

The portable C++14 test constructs a synthetic packet, serializes it twice,
checks exact byte equality, decodes it, verifies explicit diffuse-reflectance
presence and RGB values, verifies pixel inspection and occurrence lookup, and
rejects malformed dimensions and a truncated stream. It also drives the
request/begin/draw/observe/winning-pixel/end lifecycle and reads the resulting
capture from disk.

The macOS arm64 Debug target builds successfully. Existing deployment-target
warnings remain upstream noise.

The offline replay implementation passes the portable test and macOS arm64
Debug build. Interactive validation with the controlled ALTTP capture confirmed
that **Open Remaster Frame...** presents the packet with no ROM loaded and that
`Command-Shift-D` visibly cycles its Original, Surface Overlay, and Surface IDs
views. Because no emulated framebuffer or live ownership arrays exist in this
test, it conclusively exercises the retained capture packet. This satisfies the
Phase 3 offline replay exit criterion.

The first real ALTTP capture decoded successfully with the expected profile ROM
hash. It contains a 256x224 color frame, 95 decoded assets, eight material
snapshots, and 1,312 tile instances. All 57,344 main-screen pixels link to valid
instances; all eight authored semantic groups are represented and no instance
has an ambiguous profile result. The subscreen has no linked pixels in this
scene. The baseline file is 1,105,643 bytes with SHA-256
`7e4422a3ad90b396a854fd571edb176ca9512cdd864c58ee1ff66e5c44b7477e`.

A second human-timed capture after defrost was structurally identical but not
byte-identical: it retained 1,312 instances while ten gold-door observations
moved from an authored animation frame to an unmatched frame. Its size was
1,105,453 bytes and SHA-256 was
`def29cb09b71f2dada474dc5c944fb309ba87af6f4e8d043a371bd9566864bb0`.
This is expected emulated-frame variation, not serializer nondeterminism. The
remaining byte-identity test must pause immediately after defrost and capture at
the same explicit frame-advance offset on both runs. The macOS freeze selector
now restores its entry pause state rather than unconditionally resuming, so the
test can pause, queue capture, and then enter the defrost selector. A successful
defrost schedules exactly one live frame to replace the selector preview and
returns to the paused state.

That controlled workflow was repeated twice with the ALTTP profile loaded. Both
captures were exactly 1,105,453 bytes and had SHA-256
`4d84790434f47d666c6ba3b4f75806fea7d06533de9d4c587fe70d68f25c188a`.
Their decoded structure was identical: 95 assets, eight materials, 1,312 tile
instances, 1,130 matched instances, zero ambiguous instances, and all 57,344
main-screen pixels linked to valid instances. This satisfies the Phase 3
deterministic-capture exit criterion for the selected save-state frame.

## Remaining Phase 3 Work

1. Add logical sprite instances and constituent tile links rather than exposing
   only OAM-indexed tile instances.
2. Add explicit unsupported-path and color-composition metadata where the
   existing owner sentinel is insufficient.
3. Extend the live macOS presenter to consume every frame from a finalized
   packet. Offline replay already uses only the immutable captured packet, while
   normal live presentation still reads the active ownership arrays.
