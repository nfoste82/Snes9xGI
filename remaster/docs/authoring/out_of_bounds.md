# Out-of-bounds sheets

Choose **Metadata → Tile role → out-of-bounds** in the native tile inspector,
then apply/save the metadata as usual. The ALTTP semantic workbench also offers
this explicit role (the historical label refers to a crest plateau). No assets
are automatically assigned the role. The metadata overlay uses sage.

## Room datum

The common placement offset for explicit OOB is **8 units above the maximum
final structural wall placement offset across both complete BG maps**. A
classified Wall votes only when its final representative matches a valid
structural base on at least one plane, with matching producer identity and
flips. Unknown, ambiguous, or unsupported wall placements do not vote. For
example, wall placement **40** gives OOB placement **48**, regardless of the
wall's local edge height, visibility, camera, or experimental visual wall mode.
If there is no eligible wall, OOB remains explicitly unanchored. Signed bases
are supported; an unrepresentable result stays unsupported. The visual claim
can represent a valid numeric offset of 255 without treating it as the physical
map's unknown marker.

The datum does not depend on contacts, floor/plane ownership of adjacent walls,
local height, or connectivity. An authored local 5 on OOB with offset 48 is
effective height 53; an authored zero is present, not missing. Nonflat relief,
authored normals, and masks remain intact. If the corresponding channel is
absent, a solved role-only occurrence receives a semantic zero-local plane or
geometric +Z normal, separately labeled as non-authored in the inspector.

## Ownership and mesh

This is visual geometry, **not Floor**, walkability, collision, or actor support.
It cannot supply geometry to the physical solver and cannot inherit the lower
BG's physical datum. Selected main, subscreen, scene, and under-HUD observed
occurrences use the same datum only when their placement identity, transformed
sample and source agree. Hidden observations do not become selected geometry;
ambiguous, overwritten or context-dependent sources remain unsupported. A
partially exposed verified placement can receive the datum, but a missing edge
does not certify connectivity.

Mesh components are independent of a shared offset. Continuation requires
validated cardinal edges; overlapping BG occurrences and disconnected equal
heights do not by themselves join. These sheets remain separate from walls and
underpasses and have no thickness or vertical wall closure. Until a claim is
published, consumers report unknown absolute height rather than using authored
local relief alone or borrowing a lower BG.

See `dungeon_out_of_bounds_test.cpp`, the focused OOB regressions, and the
own-input capture/room trace probes for CPU and placement checks. The complete
room trace reports the OOB denominator, eligible wall count, and max witness.
Targeted checks do not approve the rest of a room.
