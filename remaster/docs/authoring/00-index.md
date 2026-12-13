# Authoring and Inspection

Current editing workflows and accepted geometry provenance. Read only the relevant
guide; commands and inline paths use the repository root unless stated otherwise.
Return to the [primary index](../../../AIDocs/00-index.md).

## Editing and inspection workflows

- [Authoring Workbench](../../../AIDocs/07-phase-4-authoring-workbench.md): Pixel selection, inspector layers, animation browsing, editing and validation.
- [Tile Review Flags](../../tools/ALttP/README.md#flag-tiles-for-review): Profile-specific review groups, bulk clearing and LLM cleanup by group ID.
- [Map and Room Tile Editor](../../tools/ALttP/README.md#map-and-room-tile-editor-rom-rooms): ROM-default room catalogue, shared-runtime height previews, guarded per-placement base offsets, baking and BG isolation without gameplay captures.
- [Room Obstacle Groups](../../tools/ALttP/README.md#room-obstacle-groups): Multi-select reusable BG footprints, name groups, and author member support contacts and relative Z with native-validated in-place saves.
- [Layer Inspection](layer_inspection.md): Live All/BG1/BG2 isolation, picking, shortcuts and replay limits.
- [Continuous Frame Recording](frame_recording.md): Native recorder/timeline, immutable evidence, current-profile preview, revisions and storage limits.
- [Doorway Authoring](doorway_authoring.md): Doorway versus Door roles and directional support contacts.
- [Out-of-bounds Sheets](out_of_bounds.md): Explicit unreachable sheets at the maximum structural wall placement offset + 8; authoring, sources and limits.
- [Signed Authored Heights](signed_heights.md): Signed local layers, editing controls, units and compatibility.
- [NPC Pose Workbench](../../tools/ALttP/NPC-WORKBENCH.md): Assembled NPC poses, action/facing browsing, pixel editing and export.

## Accepted geometry and proposal history

Accepted NPC proposals are merged into the canonical profile (owner confirmed
2026-10-26). Old candidate-generation paths are provenance, not instructions to
overwrite subsequent authored work. Acceptance does not erase recorded validation
or seam limitations.

- [Link Geometry](../../tools/ALttP/LINK-GEOMETRY.md): Accepted Link geometry, preservation and flip handling.
- [Original Humanoid Pass](../../tools/ALttP/HUMANOID-GEOMETRY.md): Link promotion and the rejected broad first pass, superseded by accepted revisions.
- [Reference NPC Revisions](../../tools/ALttP/REFERENCE-NPC-GEOMETRY.md): Armos, sword guards, Ganon and Agahnim revision history.
- [Remaining Biped Normals](../../tools/ALttP/BIPED-NORMALS.md): Accepted normals-only work and recorded seam risks.

Tool manuals remain beside their tools. The workbench's local-only agent note
remains under `AIDocs/`. For placement rather than local artwork, see
[Geometry and Placement](../geometry/00-index.md); for world authoring references,
see the [ALTTP index](../../../AIDocs/alttp/00-index.md).
