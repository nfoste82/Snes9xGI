#ifndef S9X_REMASTER_DUNGEON_ROOM_STRUCTURE_H
#define S9X_REMASTER_DUNGEON_ROOM_STRUCTURE_H

// Published once from both initial solves. No dependencies on the live PPU,
// current collision buffer, or a mutable classification cache are borrowed.
struct RemasterDungeonRoomStructure {
	using Status=RemasterDungeonDatumStatus;
	using Datum=RemasterDungeonDatum;
	struct Cell {
		std::array<Datum,2> floor, surface;
		int32_t attachment=255;
		uint64_t initialHash=0, underlayHash=0;
		uint16_t initialWord=0, underlayWord=0;
		uint8_t underlayPlanes=0,underlaySlot=255;
		RemasterDungeonFloorContext::Surface role=RemasterDungeonFloorContext::Surface::Unknown;
		bool operator==(const Cell &c) const {
			return std::tie(floor,surface,attachment,initialHash,underlayHash,initialWord,underlayWord,underlayPlanes,underlaySlot,role)==
				std::tie(c.floor,c.surface,c.attachment,c.initialHash,c.underlayHash,c.initialWord,c.underlayWord,c.underlayPlanes,c.underlaySlot,c.role);
		}
	};
	std::array<std::array<Cell,4096>,2> cells;
	std::array<std::vector<RemasterDungeonHeightMap::DoorLanding>,2> doorLandings;
	RemasterDungeonActorDatums actor;
	// Initial collision is structural evidence (wall contacts, fallback axes),
	// not a report of current movement or a cache key for the live layer.
	std::array<uint8_t,8192> attributes;
	std::array<uint8_t,65536> initialGraphics;
	uint16_t graphicsBase[2]{};
	uint16_t room=0xffff, predecessor=0xffff;
	uint64_t rom=0,session=0;
	RemasterDungeonRoomSeed seed;
	RemasterDungeonIngress ingress;
	RemasterDungeonFloorContext::EntrySupport entry,bg1Entry;
	std::array<RemasterDungeonFloorContext::Stair,32> stairs;
	uint8_t stairCount=0;
	bool stairsAttested=false;

	void publish(const RemasterDungeonFloorContext &c,uint64_t lifetime,
		const RemasterDungeonHeightMap *const *maps,
		const RemasterDungeonFloorContext::Placement *const *tiles) {
		room=c.roomIndex;predecessor=c.previousRoomIndex;rom=c.romIdentity;session=lifetime;
		seed=c.roomSeed;ingress=c.ingress;
		entry=c.entrySupport;stairs=c.stairs;stairCount=c.stairCount;stairsAttested=c.structuralStairsAttested;
		std::copy_n(c.collisionAttributes,8192,attributes.begin());
		std::copy_n(c.graphics,65536,initialGraphics.begin());
		graphicsBase[0]=c.bg1GraphicsBase==0xffff?c.graphicsBase:c.bg1GraphicsBase;graphicsBase[1]=c.graphicsBase;
		for(int bg=0;bg<2;++bg)doorLandings[bg]=maps[bg]->ordinaryDoorLandings;
		for(int bg=0;bg<2;++bg)for(int i=0;i<4096;++i) {
			const auto &m=*maps[bg];const auto &t=tiles[bg][i];auto &out=cells[bg][i];
			const auto *w=c.constructedMaps+(bg?0:8192)+2*i;
			out.initialHash=t.tileHash;out.initialWord=w[0]|w[1]<<8;out.role=t.surface;
			out.attachment=m.unresolvedDoorPlacement(i)?255:m.offsets[i];
			if(t.structuralReplacement) {
				out.underlayHash=t.structuralReplacement->tileHash;
				out.underlayPlanes=t.replacementPlaneMask;
				for(unsigned n=0;n<c.replacementEvidence.slots.size();++n) {
					const auto &slot=c.replacementEvidence.slots[n];
					if(!slot.ordinaryPotDeclaration || (slot.position&0xc001) || bool(slot.position&0x2000)==bool(bg))continue;
					const int origin=(slot.position&0x1fff)/2;
					const int x=i%64-origin%64,y=i/64-origin/64;
					if(x>=0 && x<2 && y>=0 && y<2){out.underlayWord=slot.words[2*x+y];out.underlaySlot=n;}
				}
			}
			for(int p=0;p<2;++p) {
				const auto &d=m.roomDiagnostics->cells[p*4096+i];
				auto assign=[&](Datum &dest,int32_t base,bool empty,bool missingRoomDatum) {
					if(d.heightConflict)dest={255,d.floorId,Status::Conflict};
					else if(missingRoomDatum && !empty)dest={255,d.floorId,Status::UnresolvedRoomDatum};
					else if(base!=255)dest={base,d.floorId,Status::Solved};
					else if(empty)dest.status=Status::NonGeometric;
				};
				const uint8_t attr=attributes[p*4096+i];
				// USA exact pit attribute: it is not an opaque ground plane.
				const bool pit=attr==0x20 && !(out.underlayPlanes&(1<<p));
				assign(out.floor[p],pit?255:m.planeOffsets[p][i],pit,m.unresolvedDoorFloor(p,i));
				if(bg==1) {
					actor.floor[p][i]=out.floor[p];
					const int owner=m.actorThresholdOwners[p][i],base=m.actorThresholdBases[p][i];
					if(owner==-2)actor.threshold[p][i]={255,owner,Status::Conflict};
					else if(m.unresolvedDoorThresholds && (*m.unresolvedDoorThresholds)[p][i])
						actor.threshold[p][i]={255,owner,Status::UnresolvedRoomDatum};
					else if(owner>=0 && base!=255)actor.threshold[p][i]={base,owner,Status::Solved};
				}
				const auto visibleFloor=(t.surface==RemasterDungeonFloorContext::Surface::Floor || t.diagnosticAuthoredFloor) &&
					!t.structuralReplacement && !m.producerObstacle[i];
				const bool placed=visibleFloor && m.hasProvenPlacementFloor(i,p);
				const int32_t surface=!t.opaqueMask?255:visibleFloor?(placed?m.offsets[i]:m.planeOffsets[p][i]):m.structuralPlaneOffsets[p][i];
				assign(out.surface[p],surface,!t.opaqueMask,visibleFloor?(m.unresolvedDoorFloor(p,i) && !placed):m.unresolvedDoorSurface(p,i));
			}
		}
	}
};

#endif
