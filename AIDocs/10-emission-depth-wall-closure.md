# Emission depth and wall closure

See `remaster/docs/lighting/lighting.md` for the renderer contract. Profile schema 14 adds
tile-wide `emission_depth` (0–64 source pixels); capture schema 21 appends its
float to each metadata record. Old captures default to zero. The Emission
inspector exposes the setting for selected tiles with undo, copy, and reset.
Four normalized direct-light samples extend outward along transformed shading
normals, emitting omnidirectionally for nonzero depth. Zero remains planar.

October 20 paused/live handoff: inspector depth edits refreshed the retained
preview but were never published on resume (Save/Undo did publish). `S9xEngine`
now queues the current session profile before releasing pause, so unsaved depth
and other inspector edits reach the next live frame without writing the file.
Portable handoff assertions pass; the full smoke test later stops at its existing
stale `assetGroups.size() == 11` expectation against the current checked-in ALTTP
profile (also reproduced with the unmodified test). Room012 capture019 passes
dirty/full field equivalence including emission-depth mutations. Debug arm64
build and diff check pass. Fresh GUI pause/edit/resume appearance remains pending.

WallFace/ordinary WallTop mesh patches have side closure to placement floor
base; floors/rails/props do not. Solid receiver bias is outward geometric normal.
Normal-driven promotion of adjacent unclassified pixels was removed after it
closed the elevated jail crossbar `v1:4bpp:c43a8c5e3814af21` down to the floor.
Unclassified details remain finite even with lateral normals and wall neighbors.
Production classification is shared in `remaster/runtime/surface_mesh_material.h`.

Updated captured jail frame SHA256:
`ec948719645332ea08ffc41093095e3c0992e0e888cb21587e6bcd45a25aadfc`.
Historical results with the removed frontier: at sphere XY104.5,50.5 radius10 center heights10/15/20, both opposite receivers
(164,50) and (170,50) block all128 samples. Same-cell floors remain clear.
2,322 accelerated/reference/exhaustive rays agree. No authored heights or capture
file were changed. These captured leak results require fresh verification with
the corrected classifier. Live appearance needs user review.

Validation: portable remaster suite passes including emission profile/frame
round trips, v16 compatibility, invalid depth; latest mesh checks33/33; Metal1215/1215;
arm64 Debug app builds; diff check passes. Temporary capture investigation lives
under the approved opencode temp directory as `jail-mesh-investigation.mm`.

Subsequent direct-leak diagnosis at center height5/radius2: old captured divider
ramps are unclassified finite elevated shells; current profile additionally sets
zero occlusion on `bda012c4f7a49a2b`, `d00ecd4b62335cb1`, `a19ae88181451d61`,
and adjoining WallTop `773dcf4a53f87b93`. At assumed XY104.5,50.5, both opposite
receivers have 0 blocked/128 clear samples, with accelerated/reference/exhaustive
agreement. XY is not captured and remains a hypothesis. Capture/profile differ
on21 assets; a fresh matching capture is needed to diagnose the current screenshot.
No production fix or profile change was applied for this later report.

Tabletop self-shadow fix: finite shells extrude in Z, but the old dominant-normal
voxel endpoint bias could leave rays inside shells when artwork normals tilt.
Shell endpoints now keep XY centered and reach actual top/bottom Z faces; proper
crossings inside endpoint cells still block. New coplanar tiled tabletop fixtures
failed32 checks before the fix and pass afterward, including separate Prop domains,
sphere/authored/indirect illumination and below-table blocking. Current capture
table heights0 differ from saved profile height6 (physical Z4.706 at scale200),
and saved opacity varies among tiles. Exact screenshot appearance needs matching
capture and sphere parameters. Profile unchanged.

Fresh schema21 capture SHA256
`dac43dd8d1bebccbb96bddc252062348624b380e57eda76e8ceb0f42fd4e9340`
reproduces remaining table defect using embedded metadata (bounce count0).
Fixes: known endpoints use their face regardless of occlusion; minmod monotone
slopes prevent flat-top corner overshoot at descending edges. Sphere radius3,
height7.5,intensity100, estimated XY90.5,158.5: blocked/128 before→after at
(40,151)69→10, (40,158)69→10, (50,158)33→10, (53,158)128→10. Last receiver
changes from zero direct illumination to lit. Remaining intersections preserved.
XY is screenshot-derived, not captured; X82 also checked. Profile/capture unchanged.
