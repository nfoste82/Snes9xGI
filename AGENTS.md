# Local Agent Instructions

Read `AIDocs/00-index.md` first. It is the documentation table of contents and
points to the smallest relevant project note for the task at hand.

Build the macOS app in **Release only by default**. Build Debug only when the
user explicitly requests it or a specific bug investigation requires Debug
instrumentation/debugging behavior; state that reason. Do not routinely build
both configurations or duplicate validation against both. Release command and
exceptions: `AIDocs/04-working-with-snes9x.md#macos-build`. This overrides older
Debug-build requirements in task runbooks and historical handoffs.

When using subagents, periodically check their latest context-token usage at
substantial task boundaries and before reusing long sessions. Automatically
compact **before beginning received new work** if the estimate is **above
220,000 tokens**; receive and save the assignment first. Do not compact an idle
or completed session merely in anticipation of future work. During ongoing work,
request compaction when the estimate reaches **250,000 tokens**, at a safe
step boundary. Do not check every interaction, poll running work, dump full
contexts, or substitute cumulative usage for context size. See
`AIDocs/05-agent-context-management.md` for checkpoints and the lightweight API.

Remaster files live under `remaster/`: production headers in `runtime/`,
standalone regressions/probes in `tests/`, utilities in `tools/`, and authored
profiles in lowercase `profiles/`. The canonical ALTTP profile is
`remaster/profiles/ALttP/alttp-profile.toml`; game-specific tools live in
`remaster/tools/ALttP/`. Run the curated gate from the repository root with
`python3 remaster/tools/run_remaster_tests.py --suite full` (add `--metal` for
GPU checks). See `remaster/README.md`. Do not recreate the former root folders.

For ALTTP large-area/world height or normal inference, read
`AIDocs/alttp/09-reference-guided-world-authoring.md` before generating geometry.
Use its reference-guided workflow when authored examples are allowed: inspect the
user-corrected castle column and approved tree, segment object parts and relief,
preserve true flat faces/vertical normals alongside smooth curvature, and review
neutral-albedo lighting crops as well as coverage. Explicit height-blind experiments
must retain their input restrictions; never silently import these reference arrays.
Keep generated proposals separate from user-authored reference data. Fallback
ground is not inferred/validated object geometry or solved-height coverage.

For ALTTP dungeon room inspection and issue discovery, delegate to
`room-height-auditor`: it runs scripts/tools, reports defects and coverage gaps,
and improves reusable detection. It does not repair production geometry or art.
For diagnosing or fixing reported room-tile issues that do not require human
authoring, delegate to `room-tile-repair-expert` (formerly `room-height-expert`).
Its scope includes heights, normals/source activation, ownership, composition,
rendering and debug views. Repairs require a repair request; an audit alone is
not repair authorization. Missing/ambiguous authored content is handed back to
the human, not guessed. Both definitions live in `.opencode/agents/`; see
`remaster/tools/ALttP/ROOM-TILE-REPAIR-EXPERT.md` for the role split and handoff.

ALTTP height work targets automatic, correct height coverage for every placed
room tile across the game's hundreds of rooms. Treat each missed wall, floor,
or other surface as a failure class to diagnose and fix in shared metadata,
provenance, classification, support, solving, or projection logic. Rooms060/061
are regression fixtures, not a room-by-room authoring strategy. Require reusable
rules, failure-class regressions, and a corpus-wide coverage audit; record any
remaining evidence gap and the general capability needed to close it. A debug
overlay improvement alone does not complete a runtime-height repair. See
`AIDocs/alttp/07-generalized-height-coverage.md` for the working standard.

Room-height approval additionally requires validation v2 over the complete
ALTPPD1 room, matching ALTPAT1 planes and pinned state. Never accept hash-level
`height` presence or a viewport capture as coverage; require placement floor
bases, effective local sources, fallback ramps/directions, plane denominators,
and explicit missing/conflict counts in the complete-room artifact.
