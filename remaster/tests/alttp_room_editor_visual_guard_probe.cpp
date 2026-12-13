// Exercise the production adapter's conditional publication, in canonical ink
// coordinates. A missing or ambiguous live donor is never simulated as visible.
#define ALTTP_EDITOR_ROOM_LIBRARY
#include "../tools/ALttP/alttp_editor_room.cpp"
#include <cassert>

int main()
{
	using Surface=RemasterDungeonFloorContext::Surface;
	using Status=RemasterVisualClaimStatus;
	auto map=std::make_unique<RemasterDungeonHeightMap>();
	auto &m=*map;
	constexpr int i=468;
	RemasterDungeonFloorContext::Placement t;
	t.tileHash=m.producerHashes[i]=17;
	t.surface=Surface::Wall;t.hasHeight=true;t.height.fill(0);
	t.opaqueMask=UINT64_C(0x8100000000000081);
	RemasterVisibleFaceSolvedCell v{UINT64_C(0xff),8,3,Status::Solved,false};
	const std::array<bool,2> flags={false,true};
	for(bool h:flags)for(bool f:flags) {
		t.hflip=h;t.vflip=f;m.producerFlips[i]=h|(f<<1);
		const uint16_t word=0x123|unsigned(h)<<14|unsigned(f)<<15;
		const auto project=[&](bool split=false,bool contextual=false,const char *source="authored_default",
			const Samples *local=nullptr,const RemasterDungeonHeightMap::DiagonalBand *band=nullptr) {
			return visualProjection(v,t,m,RemasterDungeonFrameRegionIndex(&m),i,word,split,contextual,source,local,band);
		};
		assert(project(false,false,"authored_default",&t.height).mask==0x81);
		assert(project(false,false,"authored_flip",&t.height).base==8);
		assert(!project(true,false,"authored_default",&t.height).mask);
		assert(!project(false,true,"authored_context",&t.height).mask);
		assert(!project(false,false,"runtime_preview",&t.height).mask);
		assert(!project(false,false,"supported_floor",&t.height).mask);
		assert(project().mask && !project().local && !project().boundaryZero);
		m.producerHashes[i]=18;assert(!project().mask);m.producerHashes[i]=17;
		t.hflip=!h;assert(!project().mask);t.hflip=h;
		m.producerFlips[i]^=2;assert(!project().mask);m.producerFlips[i]^=2;
		v.status=Status::Conflict;assert(!project().mask);v.status=Status::Solved;
		m.producerOwnedStair[i]=true;assert(!project().mask);m.producerOwnedStair[i]=false;
		t.stairSourceAmbiguous=true;assert(!project().mask);t.stairSourceAmbiguous=false;
		v.frame=true;
		RemasterDungeonHeightMap::DoorframeAttachment frame{};
		frame.cell=i;frame.visible=true;frame.base=0;frame.openingBase=2;frame.mask=1;
		m.doorframeAttachments.push_back(frame);
		assert(project(true,false,"authored_default",&t.height).mask==1);
		frame.mask=0;frame.openingBase=4;m.doorframeAttachments.push_back(frame);
		assert(!project(true,false,"authored_default",&t.height).mask);
		m.doorframeAttachments.clear();v.frame=false;
		RemasterDungeonHeightMap::DiagonalBand band{i,32,24,word,false,{}};
		m.offsets[i]=8;t.height.fill(24);
		assert(project(false,false,"diagonal_band_authored",&band.local,&band).base==32);
		assert(!mixedFloorPinGuard(255,false,m,i,false,24,&t.height)); // phase-safe diagonal, no mixed-floor datum
		band.word^=0x2000;assert(!project(false,false,"diagonal_band_authored",&band.local,&band).mask);band.word=word;
		band.preview=true;assert(!project(false,false,"diagonal_band_continuation",&band.local,&band).mask);
		// A present zero datum, even when the clamp is a no-op today, still
		// represents a calculated source that a scalar room pin would replace.
		t.height.fill(0);
		m.offsets[i]=m.structuralPlaneOffsets[0][i]=0;
		m.structuralPlaneOffsets[1][i]=255;
		m.mixedFloorBases[0][i]=0;
		m.mixedFloorBases[1][i]=0;
		assert(mixedFloorPinGuard(0,false,m,i,false,0,&t.height));
		assert(!mixedFloorPinGuard(0,false,m,i,false,0,nullptr)); // no mixed local source
		assert(!mixedFloorPinGuard(255,false,m,i,false,0,&t.height)); // no mixed source in current projection
		assert(mixedFloorPinGuard(255,true,m,i,false,0,&t.height)); // pin masks the source, but unedited map retains it
		assert(!mixedFloorPinGuard(255,true,m,i,true,0,&t.height)); // boundary sheet
		assert(!mixedFloorPinGuard(255,true,m,i,false,missingBase,&t.height));
		m.structuralPlaneOffsets[1][i]=0;
		assert(mixedFloorPinGuard(255,true,m,i,false,0,&t.height)); // matching present zero datums
		m.mixedFloorBases[1][i]=255;
		assert(!mixedFloorPinGuard(255,true,m,i,false,0,&t.height)); // missing datum on a matching plane
		m.mixedFloorBases[1][i]=8;
		assert(!mixedFloorPinGuard(255,true,m,i,false,0,&t.height)); // distinct present datums
		m.structuralPlaneOffsets[1][i]=255;
		m.mixedFloorBases[1][i]=0;
	}
	// Late scalar with no matching physical plane is not an editor datum.
	// Use the same kind of terminal BG1 claim as the transformed apron test.
	using Datum=RemasterDungeonDatumProvenance;
	auto d=std::make_shared<RemasterRoomDiagnostics>();m.roomDiagnostics=d;m.hasUnresolvedDoorDatums=true;
	d->cells[4096+i].floorDatum=Datum::DoorRelativeOnly;d->cells[4096+i].relativeFloorBase=0;
	t.surface=Surface::Floor;t.hflip=t.vflip=false;m.producerFlips[i]=0;
	m.offsets[i]=0;for(int p=0;p<2;p++)m.planeOffsets[p][i]=m.structuralPlaneOffsets[p][i]=255;
	auto claims=std::make_shared<RemasterDungeonHeightMap::PlacedFloorSupport>();m.placedFloorSupport=claims;
	(*claims)[i]={1,2,0,1,0,-1,Datum::LegacyRelative};
	m.occupiedFloorOwners[1][i]=1;
	assert(projectBase(t,m,i,{},false,false)==missingBase);
	const auto unavailable=visualProjection(v,t,m,RemasterDungeonFrameRegionIndex(&m),i,0x123,false,false,"authored_default",&t.height,nullptr);
	assert(!unavailable.mask && !unavailable.local && unavailable.base==missingBase);
	assert(effectiveKnownMask(m,i,t.opaqueMask,UINT64_MAX,UINT64_MAX,UINT64_MAX)==0);
	(*claims)[i].datum=Datum::RoomDatum;
	assert(projectBase(t,m,i,{},false,false)==0);
	assert(effectiveKnownMask(m,i,t.opaqueMask,0,UINT64_MAX,UINT64_MAX)==t.opaqueMask);
	auto authored=std::make_shared<std::array<uint8_t,4096>>();(*authored)[i]=1;m.authoredRoomOffsets=authored;
	(*claims)[i].datum=Datum::LegacyRelative;m.offsets[i]=19;
	assert(projectBase(t,m,i,{},false,true)==19);
	assert(effectiveKnownMask(m,i,t.opaqueMask,0,UINT64_MAX,UINT64_MAX)==t.opaqueMask);
	std::cout<<"editor guards: H/V, masked ink, partial doorway, competing pixel offsets, authored zero, placed/contextual source, band phase, mixed-floor datum and identity\n";
}
