# AI Documentation Index

Read only the documents relevant to the current task. Keep this index compact
and update the relevant topic index whenever a document is added, renamed or removed.

Remaster source layout: [`remaster/README.md`](../remaster/README.md) describes
production `runtime/` headers, standalone `tests/` sources and audit helpers,
`tools/` utilities, lowercase `profiles/` authored data and topic documentation.

Build retention (owner required 2026-11-04): when moving from a prior test build
to its replacement, delete the superseded build and its disposable build
intermediates once the replacement is successfully created/verified and the old
build is no longer in use. Do not accumulate historical test apps/DerivedData.
See [test-build lifecycle](04-working-with-snes9x.md#test-build-lifecycle-and-cleanup).

Current priorities (owner confirmed 2026-10-27): correct height coverage for every
dungeon room and overworld area, and a worst-case 5 ms total CPU+GPU lighting
budget, including large rooms with many lights. Separate static room geometry
from frame-dependent work with explicit dynamic/state invalidation. NPC geometry
proposals were accepted and merged into the canonical profile. Start agents with
fresh contexts, or compact existing contexts before reuse.

- [Working Efficiently with Snes9x](04-working-with-snes9x.md): Repository map, build/test commands, mandatory superseded-build cleanup, runtime controls and common pitfalls. Read before changing or validating Snes9x code.
- [Agent Context Management](05-agent-context-management.md): Periodic lightweight usage checks and automatic safe-boundary compaction above 130,000 tokens; no per-interaction monitoring.
- [Core Architecture and Data Formats](core/00-index.md): Ownership, tile identity, semantic profiles and frame capture/replay; historical architecture and live-integration plans are labeled separately.
- [Authoring and Inspection](../remaster/docs/authoring/00-index.md): Workbench, layer inspection, doorway metadata, signed heights, NPC poses and accepted geometry history.
- [Geometry and Placement](../remaster/docs/geometry/00-index.md): World ownership beneath the HUD, movable obstacles, Link attachments, NPC support and coverage workflows.
- [ALTTP Coverage and World Authoring](alttp/00-index.md): ROM atlas, reconstruction, complete-room validation, generalized coverage and reference-guided world authoring.
- [Lighting and Performance](../remaster/docs/lighting/00-index.md): Occlusion meshes, emission, lamps, offscreen sources, directional lighting, benchmarks and deferred performance targets.
- [Room Audit and Repair Agent Roles](../remaster/tools/ALttP/ROOM-TILE-REPAIR-EXPERT.md): Discovery versus authorized repair, human-authoring boundaries and handoffs; links to the tool-first room auditor.
- [Historic Investigations](../remaster/historic-investigations/00-index.md): Room/capture audits, prior repairs and reproduction evidence. Consult for a matching symptom, not as a current issue list.
