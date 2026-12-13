# Generalized ALTTP Height Coverage

## Objective

When a supported room state loads, every placed tile must receive the correct
effective height for its role and ownership. The system must scale to hundreds
of rooms through exhaustive metadata and reusable placement rules. Iteration on
rooms060/061 is useful only when it exposes and eliminates failure classes that
would recur elsewhere.

Canonical tile metadata describes local geometry and semantics. ROM writer and
assembly provenance, final placement words, graphics context, flips, movement
support, and gameplay planes determine contextual placement height. A hash alone
cannot supply elevation or distinguish a bridge from its underpass.

## Required response to a missed surface

1. Pin complete matching inputs and reproduce the omission. Identify the failing
   stage: metadata absent/incomplete, annotation not activated, unsupported ROM
   handler, overwritten provenance, classification rejection, support ownership,
   constraint propagation, runtime representation, or debug projection.
2. Describe the affected failure class, not just the reported room/coordinate.
   Inspect related handler outputs, assembly members, variants and flips.
3. Repair the shared rule or canonical metadata at the failing stage. Preserve
   authored arrays unless reauthoring is authorized. Room rectangles, ad hoc hash
   elevation lists, proximity floors, and guessed zero-height fills do not solve
   the general problem. Legitimate room-state relationships need explicit ROM or
   movement evidence and belong in the general state/provenance model.
4. Add a meaningful failure-class regression and check existing fixtures. Include
   transformations, partial overwrites, plane overlap, and ambiguous negative
   cases when relevant. Audit all available room/state inputs for the same class;
   say exactly what corpus was available and checked.
5. Report metadata, classification, support, effective height and presentation
   separately. Restoring an arrow, count or floor tint does not establish correct
   height. Diagnostic-only work must list its remaining runtime-height gap.
6. For unresolved cases, record the missing evidence/capability, affected
   denominators, and next general implementation step. Unknowns remain visible
   defects to close; conservatism must not become a reason to stop investigating.

## Exhaustive coverage and completion

Maintain two distinct inventories:

- **Asset metadata:** all supported ROM graphics identities/contexts, with roles,
  local height/normal sources, incomplete annotations, activation status, and
  unsupported/context-dependent cases. Flat placeholder arrays and mere `height`
  presence are not evidence of correct geometry.
- **Placed geometry:** every complete-room cell on both BGs and applicable
  gameplay planes/states, including offscreen structures. Report authored local
  source, assembly ownership, floor component/base, effective height, flips,
  fallback ramp/direction, unknowns and conflicts. Account explicitly for empty,
  transparent and non-geometric placements without inflating solved counts.

Audit failure reasons across the corpus, grouped by handler/semantic/ownership
class, so a recurring omission can be fixed once and checked everywhere. A room
fixture regression is necessary evidence, not evidence of game-wide coverage.

Existing complete-room validation v2 remains mandatory for actual height changes
and approval: matching complete room/planes/pinned state, placement floor bases,
effective local sources, fallback ramps/directions, and explicit denominators and
missing/conflict counts. Its reachable-support gate is a minimum. Extend auditing
and validation to cover all relevant placed geometry as coverage grows; a zero
exit for reachable support alone must not imply every wall or decorative surface
is correct. Full coverage requires zero missing/unsupported/conflicting required
geometry in the declared scope and matching gameplay evidence.

## Handoff format

Record: symptom → root cause → generalized rule/metadata fix → failure-class test
→ corpus scope and before/after counts → actual height versus diagnostic result
→ residual failure classes and next shared capability. Preserve the exact ROM,
state and profile pins with the artifacts. Never label a partial overlay repair
as a completed height solution.
