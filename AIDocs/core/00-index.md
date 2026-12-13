# Core Architecture and Data Formats

Read only the relevant contract or implementation note. Return to the
[primary index](../00-index.md) for authoring, geometry, lighting and ALTTP work.
All commands and inline repository paths are relative to the repository root
unless explicitly stated otherwise.

## Implementation and data contracts

- [Visible Ownership](02-phase-1-visible-ownership.md): Raster ownership, lifecycle, debug views and renderer coverage limits.
- [Tile Identity](03-phase-2-tile-identity.md): Canonical decoded hashes, inventory capture and identity compatibility.
- [Semantic Profiles](05-semantic-profiles.md): Profile grammar, rule resolution, authored metadata, compatibility and loading.
- [Frame Captures](06-phase-3-frame-captures.md): Owned frame packets, binary capture, replay and compatibility.
- [Continuous Frame Recording](../../remaster/docs/authoring/frame_recording.md): Bounded async recordings, native timeline, immutable runtime evidence and current-profile editing.

These notes accumulated phase history alongside newer contracts. Old “next slice”
lists and schema-current claims may be stale; verify against current runtime code
and the newer feature notes before changing formats or planning implementation.

## Historical architecture and execution plans

- [Architecture and Roadmap](01-architecture-and-roadmap.md): Original technical handoff, architectural principles and proposed implementation sequence.
- [Live Remaster Execution Plan](08-live-remaster-execution-plan.md): Early live integration plan and performance/lifecycle handoffs.

These are historical plans, not the current backlog. In particular, live lighting
and editing progressed beyond their original milestone labels. Correct room and
world height coverage is the current priority; consult the [ALTTP index](../alttp/00-index.md).
