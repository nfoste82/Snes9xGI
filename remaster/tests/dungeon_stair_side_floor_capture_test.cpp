// Pinned _026 with its own ingress, room-entry seed, profile and tile inputs.
#define ALTTP_TEST_CAPTURE_RESULT(...) verifyStairSideFloor(__VA_ARGS__)
#include "../runtime/remaster.h"
static void verifyStairSideFloor(const RemasterFrame &,const RemasterFrame &,
	const RemasterDungeonFloorContext &,const RemasterState &,const std::string &);
#include "dungeon_geometry_cache_capture_probe.cpp"

static void verifyStairSideFloor(const RemasterFrame &,const RemasterFrame &frame,
	const RemasterDungeonFloorContext &c,const RemasterState &s,const std::string &)
{
	const auto &lower=s.runtimeDungeonBg1HeightMap;
	check(c.roomIndex==0xb9 && lower.reachability && lower.reachability->qualified,"expected qualified Room0B9 input");
	check(bool(lower.placedFloorSupport),"placed floor support missing");
	for(int cell:{35*64+8,35*64+13,50*64+23,50*64+46}) {
		const int north=cell-64;
		const auto &extension=(*lower.placedFloorSupport)[cell];
		const auto &physical=s.runtimeDungeonHeightMap;
		check(extension.plane==1 && extension.base==0 && lower.offsets[cell]==0 && extension.adjacentWitness==north,
			"stair-side floor did not receive the north apron datum");
		check(extension.placedOwner==lower.occupiedFloorOwners[1][north] &&
			extension.physicalOwner==physical.occupiedFloorOwners[1][north],"floor owners changed");
		check(lower.reachability->body[1][north] && !lower.reachability->body[1][cell] &&
			lower.occupiedFloorOwners[1][cell]<0 && lower.planeOffsets[1][cell]==255,"placement support modified physical occupancy");
	}
	const auto *cache=s.visibleFaceTemplateCache?s.visibleFaceTemplateCache.get():s.staticRoomScene?&s.staticRoomScene->faces:nullptr;
	check(cache && cache->solved && cache->solved->valid,"visible wall graph missing");
	for(const auto &sample:{std::array<int,3>{13,36,0},{13,37,8},{14,37,8},{14,38,16},{23,51,0},{46,51,0},
		{22,49,0},{21,49,8},{20,49,16},{47,49,0},{48,49,8},{49,49,16}}) {
		const auto &wall=cache->solved->cells[0][sample[1]*64+sample[0]];
		check(wall.status==RemasterVisualClaimStatus::Solved && wall.base==sample[2],"wall chain lacks its floor datum");
	}
	check(std::any_of(frame.tileInstances.begin(),frame.tileInstances.end(),[](const auto &i) {
		return i.source==RemasterSourceType::Background && i.sourceIndex==0 &&
			i.tileId.hash==UINT64_C(0x9214aaf974182610) && i.visualClaim.published && i.heightOffset==8;
	}),"wall datum never reached the rendered frame");
}
