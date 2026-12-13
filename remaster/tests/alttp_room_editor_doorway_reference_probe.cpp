#define ALTTP_EDITOR_ROOM_LIBRARY
#include "../tools/ALttP/alttp_editor_room.cpp"
#include <cassert>

int main()
{
	using Placement=RemasterDungeonFloorContext::Placement;
	using Surface=RemasterDungeonFloorContext::Surface;
	constexpr int i=17;
	Placement t{};
	t.tileHash=42;
	t.opaqueMask=0b111;
	auto m=std::make_unique<RemasterDungeonHeightMap>();
	m->producerHashes[i]=42;
	m->offsets[i]=123; // Never a reference for an active split.
	std::array<int16_t,64> local{};
	local[0]=7;local[1]=2;local[2]=1;
	const auto get=[&](const std::array<int16_t,64> *samples) {
		return doorwayDisplayEditReference(t,*m,RemasterDungeonFrameRegionIndex(m.get()),i,samples);
	};
	const auto *samples=&local;
	m->doorframeAttachments={{i,0,8,0b001,0,true,0},{i,1,88,0b111,0,false,12}};
	for(int flip=0;flip<4;flip++) {
		t.hflip=flip&1;t.vflip=flip&2;
		m->producerFlips[i]=flip;
		assert(get(samples)==8);
		m->producerFlips[i]^=1;
		assert(get(samples)==missingBase);
	}
	m->producerFlips[i]=3;
	m->producerHashes[i]=41;assert(get(samples)==missingBase);m->producerHashes[i]=42;
	m->producerOwnedWall[i]=true;assert(get(samples)==missingBase);m->producerOwnedWall[i]=false;
	m->producerOwnedStair[i]=true;assert(get(samples)==missingBase);m->producerOwnedStair[i]=false;
	m->producerAuthoredObstacle[i]=true;assert(get(samples)==missingBase);m->producerAuthoredObstacle[i]=false;
	t.surface=Surface::OutOfBounds;assert(get(samples)==missingBase);t.surface=Surface::Door;
	auto authored=std::make_shared<std::array<uint8_t,4096>>();
	(*authored)[i]=1;m->authoredRoomOffsets=authored;
	assert(get(samples)==missingBase);m->authoredRoomOffsets.reset();
	m->doorframeAttachments[0].visible=false;assert(get(samples)==missingBase);
	m->doorframeAttachments[0].visible=true;
	assert(get(nullptr)==8); // Frame base still proven, effective frame heights are not.
	m->doorframeAttachments[0].openingBase=255;assert(get(samples)==8); // Partial proof.
	m->doorframeAttachments[0].openingBase=0;
	t.opaqueMask=0b110;assert(get(samples)==missingBase);
	t.opaqueMask=0;assert(get(samples)==missingBase);
	t.opaqueMask=0b111;
	m->doorframeAttachments[0].mask=0;assert(get(samples)==missingBase);
	m->doorframeAttachments[0].mask=1;
	m->doorframeAttachments[0].base=255;assert(get(samples)==missingBase);
	m->doorframeAttachments[0].base=0;assert(get(samples)==0);
	m->doorframeAttachments[0].base=-16;assert(get(samples)==-16);
	m->doorframeAttachments[1]={i,1,-16,0b001,0,true,0};assert(get(samples)==-16);
	m->doorframeAttachments[1].base=8;assert(get(samples)==missingBase);
	m->doorframeAttachments[1].mask=0b010;assert(get(samples)==missingBase);
	m->doorframeAttachments[1].mask=0b1000; // No opaque frame pixels on plane 1.
	m->doorframeAttachments[1].openingBase=1;assert(get(samples)==missingBase);
	m->doorframeAttachments[1].openingBase=255;assert(get(samples)==-16);
	m->doorframeAttachments[1].openingBase=-9; // Agreement at frame pixel, disputed openings.
	assert(get(samples)==missingBase);
	t.opaqueMask=1;assert(get(samples)==-16 && get(nullptr)==missingBase);
	m->doorframeAttachments[0].visible=false;
	m->doorframeAttachments[1].mask=1;assert(get(samples)==8); // Plane 1 alone.
	std::cout<<"PASS: canonical H/V identity, ownership, masks/opacity, hidden and visible planes, conflicts, missing sources, sentinel and signed/zero frame datums\n";
}
