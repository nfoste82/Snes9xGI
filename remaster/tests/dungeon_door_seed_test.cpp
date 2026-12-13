#include "../runtime/remaster.h"
#include <cstdlib>
#include <iostream>

uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;

static void check(bool good,const char *what) {
	if(!good){std::cerr<<what<<'\n';std::exit(1);}
}

int main() {
	std::array<uint8_t,8192> attr;
	auto context=std::make_unique<RemasterDungeonFloorContext>();auto &c=*context;
	c.roomIndex=98;c.verifiedAlttpRom=c.indoors=true;c.collisionAttributes=attr.data();
	c.linkX=320;c.linkY=320;c.linkPlane=0;c.ingress.available=true;c.ingress.hasToggleInventory=true;
	auto word=[&](int i,int w){c.ingress.slots[i]=w&255;c.ingress.slots[i+1]=w>>8;};
	struct Door { int addr,dir,type,x,y,plane; };
	// Expected body origins from the producer boundaries (not a solver output).
	const Door doors[]={{0x2f8a,2,64,64,248,1},{0x239c,0,64,120,72,1},
		{0x1d1c,1,0,120,448,0},{0x07b4,3,28,192,120,0},{0x123c,0,70,248,328,0},
		{0x27ae,3,68,168,120,1}};
	attr.fill(1);
	for(unsigned k=0;k<sizeof(doors)/sizeof(*doors);++k) {
		const auto &d=doors[k];word(2*k,(k<<8)|d.type);word(32+2*k,d.addr);word(64+2*k,d.dir);
		for(int row:{d.y/8+1,d.y/8+2})for(int col:{d.x/8,d.x/8+1})attr[d.plane*4096+row*64+col]=0;
	}
	for(int yy:{41,42})for(int xx:{40,41})attr[yy*64+xx]=0;
	word(96,0x1d1c); // the same south exit, not a second start
	word(34+2*5,0x4001); // invalid occupied slot; unused zero slots are not doors
	c.ingress.toggles[0]=2;
	const int westTrigger=32*64+3;
	c.ingress.toggles[4]=westTrigger&255;c.ingress.toggles[5]=westTrigger>>8;
	for(int i:{0,1,64,65})attr[4096+westTrigger+i]=0x95;
	for(int yy:{16,17})for(int xx:{27,28})attr[yy*64+xx]=0xf3;
	for(int yy:{16,17})for(int xx:{24,25})attr[4096+yy*64+xx]=0xf5;
	const auto proof=S9xRemasterBuildDungeonDoorSeeds(c.ingress,attr.data());
	check(proof.records.size()==9,"real slots, invalid occupied slot, duplicate exit and actual trigger only");
	check(proof.records[7].status==RemasterDungeonDoorSeedStatus::Coalesced && proof.records[7].alias==2,"duplicate exit");
	check(proof.records[8].status==RemasterDungeonDoorSeedStatus::Coalesced && proof.records[8].alias==0 && proof.unmodeledTransition,"west 95 trigger shares landing, never a transition arc");
	for(unsigned k=0;k<6;k++) {
		const auto &d=doors[k];const auto &s=proof.records[k];
		check(s.status==RemasterDungeonDoorSeedStatus::Admitted && s.x==d.x && s.y==d.y && s.plane==d.plane,"directional landing");
	}
	const auto reach=S9xRemasterBuildDungeonReachability(c);
	check(reach && reach->doors==6 && reach->body[1][32*64+8] && reach->body[1][10*64+15],"lower west/north and independent door starts");
	check(!reach->body[0][32*64+8] && !reach->body[0][16*64+27] && attr[16*64+27]==0xf3,"no wrong-plane or closed-leaf traversal");
	check(reach->body[0][41*64+40] && !reach->equivalent((488+248)*497+64),"Link evidence stays independent");
	const auto key=S9xRemasterDungeonHeightInputKey(c,50);
	word(32,0x0f8a); // identical room and artwork, different gameplay plane
	check(key!=S9xRemasterDungeonHeightInputKey(c,50),"input identity depends on the door plane");
	word(32,0x2f8a);
	attr[4096+32*64+8]=1; // overwrite a landing, not the door marker
	const auto blocked=S9xRemasterBuildDungeonDoorSeeds(c.ingress,attr.data());
	check(blocked.records[0].status==RemasterDungeonDoorSeedStatus::BlockedLanding,"overwritten landing stays unresolved");
	attr[4096+32*64+8]=0;
	const int leaf=16*64+27;attr[leaf]=0x81;
	const auto opened=S9xRemasterBuildDungeonDoorSeeds(c.ingress,attr.data());
	check(opened.records[3]==proof.records[3],"open and closed share the same interior landing");
	// The actual shared physical solver must start plane 1 even with Link on
	// plane 0 and no plane-changing staircase. Keep the owned heights separate.
	auto tiles=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();
	for(int i:{32*64+8,32*64+9,33*64+8,33*64+9,10*64+15,10*64+16,11*64+15,11*64+16,41*64+40}) {
		auto &t=(*tiles)[i];t.surface=RemasterDungeonFloorContext::Surface::Floor;
		t.hasHeight=t.diagnosticAuthoredFloor=true;t.opaqueMask=UINT64_MAX;
		// This controlled BG usage belongs to exactly one plane. Do not
		// conflate a separate pre-existing decorative plateau with its base.
		t.structuralFloorPlaneMask=i==41*64+40?1:2;
	}
	c.placements=tiles->data();
	auto movement=std::make_unique<RemasterDungeonMovementCache>();c.movementCache=movement.get();
	const auto entryKey=S9xRemasterDungeonEntryStateKey(c,50);
	word(64,0);
	check(entryKey!=S9xRemasterDungeonEntryStateKey(c,50),"entry attestation expires on door orientation change");
	word(64,2);
	auto checkPlacementKey=[&] {
		using Placement=RemasterDungeonFloorContext::Placement;
		const auto classifiedKey=S9xRemasterDungeonEntryStateKey(c,50);
		auto &t=(*tiles)[0];const auto original=t;
		auto field=[&](auto member,auto value,const char *name) {
			t.*member=value;
			check(!t.sameGeometry(original) && classifiedKey!=S9xRemasterDungeonEntryStateKey(c,50),name);
			t=original;
		};
		field(&Placement::doorAssembly,1,"key: doorAssembly");
		field(&Placement::doorTemplateOffset,0x2716,"key: doorTemplateOffset");
		field(&Placement::doorDirection,0,"key: doorDirection");
		field(&Placement::splitDoorPart,true,"key: splitDoorPart");
		field(&Placement::closedDoorAssembly,true,"key: closedDoorAssembly");
		field(&Placement::hasDoorframeMask,true,"key: hasDoorframeMask");
		field(&Placement::doorframeMask,UINT64_C(1)<<63,"key: doorframeMask");
		field(&Placement::diagonalHeightPreview,true,"key: diagonalHeightPreview");
		field(&Placement::diagonalAuthoredPreserved,true,"key: diagonalAuthoredPreserved");
		field(&Placement::diagonalPreviewRow,1,"key: diagonalPreviewRow");
		field(&Placement::diagonalPreviewFoot,-1,"key: diagonalPreviewFoot");
		field(&Placement::diagonalIntercept,-65536,"key: diagonalIntercept");
		field(&Placement::diagonalMinimum,-2,"key: diagonalMinimum");
		field(&Placement::diagonalMaximum,4,"key: diagonalMaximum");
		field(&Placement::diagonalBandPhase,1,"key: diagonalBandPhase");
		field(&Placement::diagonalBandWitness,4096,"key: diagonalBandWitness");
		field(&Placement::semanticSoutheastWall,true,"key: semanticSoutheastWall");
		field(&Placement::semanticBoundaryKnown,true,"key: semanticBoundaryKnown");
		field(&Placement::diagnosticWallTemplateOffset,1,"key: diagnosticWallTemplateOffset");
		field(&Placement::diagnosticUphillDirections,1,"key: diagnosticUphillDirections");
		field(&Placement::diagnosticNormalUphill,1,"key: diagnosticNormalUphill");
		field(&Placement::diagnosticAuthoredFloor,true,"key: diagnosticAuthoredFloor");
		field(&Placement::diagnosticRomFloorTrim,true,"key: diagnosticRomFloorTrim");
		field(&Placement::hasHeight,true,"key: absent height is not authored zero");
		Placement replacement;replacement.tileHash=2;replacement.hasHeight=true;
		field(&Placement::structuralReplacement,std::make_shared<const Placement>(replacement),"key: absent replacement");
		t.structuralReplacement=std::make_shared<const Placement>(replacement);
		const auto withReplacement=S9xRemasterDungeonEntryStateKey(c,50);
		const auto replaced=t;
		t.structuralReplacement=std::make_shared<const Placement>(replacement);
		check(t.sameGeometry(replaced) && withReplacement==S9xRemasterDungeonEntryStateKey(c,50),"key: replacement pointer identity is not evidence");
		replacement.doorDirection=2;
		t.structuralReplacement=std::make_shared<const Placement>(replacement);
		check(!t.sameGeometry(replaced) && withReplacement!=S9xRemasterDungeonEntryStateKey(c,50),"key: replacement geometry, not only hash and height");
		t=original;
	};
	auto physical=std::make_unique<RemasterDungeonHeightMap>();
	check(S9xRemasterBuildDungeonHeightMap(c,50,*physical),"physical solve with door seeds");
	check(physical->occupiedFloorOwners[1][32*64+8]>=0 && physical->occupiedFloorOwners[1][10*64+15]>=0 &&
		physical->occupiedFloorOwners[1][32*64+8]!=physical->occupiedFloorOwners[1][10*64+15],"both independently seeded lower components");
	constexpr int west=32*64+8, link=41*64+40, high=11*64+15, extension=10*64+15, low=16*64+15;
	using Datum=RemasterDungeonDatumProvenance;
	auto evidence=[&](int p,int i){return physical->floorDatumProvenance(p,i);};
	check(physical->occupiedFloorOwners[0][west]<0 && physical->occupiedFloorOwners[0][link]>=0 &&
		physical->planeOffsets[0][link]==0 && evidence(0,link)==Datum::LegacyRelative,
		"no plane merge; existing Link-relative group is not an absolute anchor");
	check(physical->planeOffsets[1][west]==255 && physical->offsets[west]==255 &&
		evidence(1,west)==Datum::DoorRelativeOnly && (*tiles)[west].height[0]==0 &&
		S9xRemasterDungeonActorDatum(c,*physical,1,west,true)==255,
		"occupied door body with authored local zero has no room or actor base");
	// A real 00 body exists on the same plane even without the new door
	// algorithm once the legacy candidate path activates that plane.
	for(int i:{west,west+1,west+64,west+65}) {
		(*tiles)[i].floorPlaneMask=2;(*tiles)[i].distinctLowerUsage=true;
	}
	c.hasLinkMovementSeed=false;
	check(S9xRemasterBuildDungeonHeightMap(c,50,*physical) && physical->occupiedFloorOwners[1][west]>=0 &&
		physical->planeOffsets[1][west]==0 && evidence(1,west)==Datum::LegacyRelative,
		"offline legacy candidate plus admitted door: preserve the existing relative convention");
	for(int i:{west,west+1,west+64,west+65}) {
		(*tiles)[i].floorPlaneMask=0;(*tiles)[i].distinctLowerUsage=false;
	}
	// A signed stair fallback still relates the two independent door-started
	// regions. Neither door places an absolute zero at its own landing.
	c.stairCount=1;c.stairs[0].x=14;c.stairs[0].y=12;c.stairs[0].highIsNorth=true;
	for(int row=16;row<18;row++)for(int col:{15,16}) {
		const int i=row*64+col;attr[4096+i]=0;(*tiles)[i]=(*tiles)[10*64+15];
	}
	// The doors[] loop clears rows 10/11; row 10 is part of this door's
	// body, but not the stair endpoint. Inspect a separate authored flat
	// at (14,11), outside both legal bodies, as a structural-only control.
	const int outside=high-1;(*tiles)[outside]=(*tiles)[high];
	check(attr[4096+high]==0 && attr[4096+low]==0 && attr[4096+outside]==1 && attr[4096+extension]==0,
		"independent collision oracle: both endpoint bodies and an unoccupied flat");
	for(int bg:{0,1}) {
		c.placementBackgroundIndex=bg;
		auto solve=[&]{return S9xRemasterBuildDungeonHeightMap(c,50,*physical);};
		check(solve() && physical->configuredStairFallbacks==1 &&
			physical->occupiedFloorOwners[1][high]>=0 && physical->occupiedFloorOwners[1][low]>=0 &&
			physical->occupiedFloorOwners[1][high]!=physical->occupiedFloorOwners[1][low] &&
			physical->occupiedFloorOwners[1][outside]<0 &&
			physical->planeOffsets[1][high]==255 && physical->planeOffsets[1][low]==255 &&
			evidence(1,high)==Datum::DoorRelativeOnly && evidence(1,low)==Datum::DoorRelativeOnly,
			"both physical BG solves retain distinct occupied stair endpoints without publishing a datum");
		const auto *h=physical->roomDiagnostics.get();
		check(h->cells[4096+high].relativeFloorBase==50 && h->cells[4096+low].relativeFloorBase==0 &&
			h->cells[4096+high].datumGroup==h->cells[4096+low].datumGroup &&
			h->cells[4096+west].datumGroup!=h->cells[4096+high].datumGroup,
			"diagnostic-only signed relative constraint and separate group identity");
		check(solve() && physical->planeOffsets[1][high]==255 && evidence(1,high)==Datum::DoorRelativeOnly &&
			physical->roomDiagnostics->cells[4096+high].relativeFloorBase==50,
			"movement scratch reuse retains the reason and relative witness, not a numeric datum");
		c.previousRoomIndex=c.roomIndex-1;
		c.entrySupport={4096+high,0,c.previousRoomIndex,17,31,S9xRemasterDungeonEntryStateKey(c,50)};
		check(solve() && !physical->entrySupportConsumed && !physical->entryRelativeConnection &&
			physical->planeOffsets[1][high]==255,"untyped adapter entry is not a live event or a new-group datum");
		// Solver oracle only: an explicit synthetic attestation, neither a
		// grounded predecessor sample nor a claim of a live observed event.
		c.entrySupport={4096+high,0,c.previousRoomIndex,17,31,S9xRemasterDungeonEntryStateKey(c,50),Datum::RoomDatum};
		check(solve() && physical->entrySupportConsumed && physical->planeOffsets[1][high]==0 &&
			physical->planeOffsets[1][low]==-50 && physical->planeOffsets[1][west]==255 &&
			evidence(1,high)==Datum::RoomDatum && evidence(1,low)==Datum::RoomDatum &&
			S9xRemasterDungeonActorDatum(c,*physical,1,low,true)==-50,
			"verified entry zero anchors only its signed group; low stair support is negative");
		c.entrySupport.base=23;
		check(solve() && physical->entrySupportConsumed && physical->planeOffsets[1][high]==23 &&
			physical->planeOffsets[1][low]==-27,"preserve nonzero verified entry instead of normalizing it");
		c.stairs[1]=c.stairs[0];c.stairs[1].highIsNorth=false;c.stairCount=2;
		c.entrySupport.destinationState=S9xRemasterDungeonEntryStateKey(c,50);
		check(solve() && !physical->entrySupportConsumed && physical->planeOffsets[1][high]==255 &&
			physical->roomDiagnostics->cells[4096+high].heightConflict && physical->structuralConflicts>0,
			"entry evidence does not hide a contradictory signed stair");
		c.stairCount=1;c.entrySupport.destinationState=S9xRemasterDungeonEntryStateKey(c,50);
		c.entrySupport.destinationState^=1;
		check(solve() && !physical->entrySupportConsumed && physical->planeOffsets[1][high]==255 &&
			evidence(1,high)==Datum::DoorRelativeOnly,"stale entry cannot resurrect the room base");
		c.entrySupport={};
	}
	// EndFrame records the predecessor, observes 07/02, then admits the real
	// completed contact. Only the source of the independent datum is synthetic.
	// Keep construction seed p0 (unrelated body) and live arrival p1 distinct.
	{
		auto maps=std::make_unique<std::array<uint8_t,16384>>();
		auto gfx=std::make_unique<std::array<uint8_t,65536>>();
		auto rom=std::make_unique<std::array<uint8_t,12876>>();
		constexpr int bg1Base=0x8000;
		for(int y=0;y<8;y++)(*gfx)[bg1Base+y*2]=(*gfx)[y*2]=255;
		// Same flat role/relief for both ink variants, so BG2's independent
		// peer checks still see an opaque zero floor. Only BG1's decoded
		// occurrence identity changes, and this tile is outside either landing.
		constexpr int bg1OnlyTile=bg1Base+32;
		for(int y=0;y<8;y++)(*gfx)[bg1OnlyTile+y*2]=255;
		(*maps)[8192]=1;
		uint8_t pixels[64];std::fill_n(pixels,64,1);
		const RemasterTileContentId id{S9xRemasterHashTile(4,pixels),1,4};
		RemasterProfile p;p.upperFloorHeight=50;p.assets[id].hasHeight=true;p.assets[id].tileRole=RemasterTileRole::Floor;
		pixels[7]=2;
		p.assets[{S9xRemasterHashTile(4,pixels),1,4}]=p.assets[id];
		// Isolated BG1-only north frame, mirrored horizontally. Distinct words
		// identify its twelve parts; all jamb/lintel parts share authored Door
		// role/mask and the four opening parts share the ordinary floor asset.
		constexpr int frameX=46,frameY=48,frameOrigin=frameY*64+frameX,frameSource=0x2716;
		std::fill_n(pixels,64,2);
		auto &doorAsset=p.assets[{S9xRemasterHashTile(4,pixels),1,4}];
		doorAsset.tileRole=RemasterTileRole::Doorway;doorAsset.hasHeight=true;
		doorAsset.hasDoorframeMask=true;doorAsset.doorframeMask=UINT64_MAX;
		auto frameWords=[&](bool install) {
			for(int x=0;x<4;x++)for(int y=0;y<3;y++) {
				const int part=x*3+y,tile=2+part,cell=frameOrigin+y*64+3-x;
				(*rom)[frameSource+2*part]=install?tile:0;
				(*maps)[8192+2*cell]=install?tile:0;
				(*maps)[8192+2*cell+1]=install?0x40:0;
			}
		};
		for(int x=0;x<4;x++)for(int y=0;y<3;y++)for(int py=0;py<8;py++) {
			const bool opening=x>0 && x<3 && y>0;
			(*gfx)[bg1Base+32*(2+x*3+y)+2*py+(opening?0:1)]=255;
		}
		S9xRemasterSetProfile(p);S9xRemasterSetLiveFramesEnabled(true);
		uint16_t rgb[64]={};auto frame=[&](const auto &ctx){S9xRemasterBeginFrame(64,8,8,8);S9xRemasterEndFrame(rgb,8,8,8,nullptr,&ctx);};
		auto &s=S9xRemasterState();
		// Legacy, proved zero, stale body, conflict, stale collision, late
		// observation, stale native inventory, stale BG1 graphics, and a proved
		// zero followed by a destination template-only change respectively.
		for(int mode:{0,1,2,3,4,5,6,7,8}) {
			const bool templateChange=mode==8,provedZero=mode==1 || templateChange;
			S9xRemasterInvalidateDungeonContinuity();
			auto live=c;live.placements=nullptr;live.movementCache=nullptr;live.constructedMaps=maps->data();
			live.graphics=gfx->data();live.bg1GraphicsBase=bg1Base;live.dungeonTemplateData=rom->data();live.attributeConstructionState=5;
			live.romIdentity=11;live.roomIndex=c.roomIndex-1;live.previousRoomIndex=0xffff;
			live.linkX=120;live.linkY=72;live.linkPlane=1;live.hasLinkMovementSeed=true;live.groundedEvidence=true;
			live.stairCount=0;live.ingress={};frame(live);
			check(s.transitionSupport.valid && s.transitionSupport.base==0 &&
				s.transitionSupport.plane==1 && s.transitionSupport.cell==4096+high+1,
				"production recorder encodes the plane-1 predecessor once, before the handler");
			if(mode && mode!=5) {
				// Upstream fixture: four independently attested zero floor samples.
				// Do not inject an EntrySupport or a pending event in the live path.
				auto &m=s.runtimeDungeonHeightMap;auto d=std::make_shared<RemasterRoomDiagnostics>(*m.roomDiagnostics);
				for(int i:{extension,extension+1,high,high+1})d->cells[4096+i].floorDatum=Datum::RoomDatum;
				m.roomDiagnostics=d;
				frame(live);
				check(s.transitionSupport.valid && s.transitionSupport.base==0,"production recorder accepts independent zero");
			}
			if(mode==2) {live.linkX=112;frame(live);check(!s.transitionSupport.valid,"changed body invalidates stale predecessor");}
			// Change a non-body collision dependency only on the first handler
			// frame: old numeric base and all four grounded body bytes still agree.
			if(mode==4)attr[4096+west]=1;
			if(mode==4)check(s.transitionSupport.base==0 && attr[4096+extension]==0 && attr[4096+extension+1]==0 &&
				attr[4096+high]==0 && attr[4096+high+1]==0,"coincident dependency edit leaves predecessor contact ordinary");
			live.roomIndex=c.roomIndex;live.previousRoomIndex=c.roomIndex-1;live.submodule=2;
			if(mode==5)live.constructionPhase=3;
			RemasterDungeonDepartureInventory sourceInventory;
			sourceInventory.ingress=live.ingress;
			if(mode==6)sourceInventory.ingress=c.ingress;
			if(mode==7){(*gfx)[bg1OnlyTile]^=1;(*gfx)[bg1OnlyTile+1]^=1;}
			// Use the same separate inventory channel as the native pre-loader;
			// the EndFrame floor context does not own the source door inventory.
			S9xRemasterBeginFrame(64,8,8,8);
			S9xRemasterEndFrame(rgb,8,8,8,nullptr,&live,nullptr,nullptr,0,nullptr,
				nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,0,nullptr,true,-1,&sourceInventory);
			const bool observed=mode==0 || provedZero || mode==3;
			check(s.transitionSupport.pending==observed,"only an unchanged pre-loader source can latch the door event");
			if(mode==4)attr[4096+west]=0;
			if(mode==7){(*gfx)[bg1OnlyTile]^=1;(*gfx)[bg1OnlyTile+1]^=1;}
			if(templateChange)frameWords(true); // destination construction only, not the frozen source
			live.constructionPhase=3;live.ingress=c.ingress;live.stairCount=1;frame(live);
			check(s.transitionSupport.pending==observed,"construction neither revokes verified source nor revives rejected source");
			live.submodule=0;live.constructionPhase=0;live.roomSeed={320,320,0};live.linkX=120;
			if(mode==3){live.stairCount=2;live.stairs[1]=live.stairs[0];live.stairs[1].highIsNorth=false;}
			frame(live);frame(live);
			const auto epoch=s.runtimeDungeonHeightEpoch;frame(live);
			check(s.dungeonStructure && s.runtimeDungeonHeightEpoch==epoch,"both production BGs retained after settled contact");
			for(int bg:{0,1}) {
				const auto &m=bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
				const auto &cell=s.dungeonStructure->cells[bg][low];
				check(m.entrySupportConsumed==provedZero && m.entryRelativeConnection==(mode==0),"retained entry evidence distinguishes datum and relative connection");
				check(m.planeOffsets[1][high]==(provedZero?0:255) && m.planeOffsets[1][low]==(provedZero?-50:255) &&
					cell.attachment==(provedZero?-50:255) && cell.floor[1].base==(provedZero?-50:255),"production physical and scene bases follow signed datum proof");
			}
			check(s.dungeonStructure->actor.floor[1][low].base==(provedZero?-50:255),"retained actor does not consume relative gauge");
			check(s.runtimeEntryRoom==(mode==0 || provedZero?live.roomIndex:0xffff),"rejected observation leaves no retained entry");
			if(templateChange) {
				using Context=RemasterDungeonFloorContext;
				const auto bg2Entry=s.runtimeEntrySupport;
				check(bg2Entry.cell>=0 && s.runtimeBg1EntrySupport.cell>=0 && s.dungeonRetainedBg1 && s.dungeonRetainedBg2,
					"template-only witness starts with independently installed pins and classified placements");
				const auto bg1Before=std::make_unique<std::array<Context::Placement,4096>>(*s.dungeonRetainedBg1);
				const auto bg2Before=std::make_unique<std::array<Context::Placement,4096>>(*s.dungeonRetainedBg2);
				const auto mapsBefore=std::make_unique<std::array<uint8_t,16384>>(*maps);
				const auto gfxBefore=std::make_unique<std::array<uint8_t,65536>>(*gfx);
				const auto attrBefore=attr;
				auto checkClassified=[&](bool restored) {
					check(*maps==*mapsBefore && *gfx==*gfxBefore && attr==attrBefore && s.dungeonRetainedBg1 && s.dungeonRetainedBg2,
						"same final map, graphics and collision bytes through completed template rebuild");
					for(int i=0;i<4096;i++) {
						const auto &old=(*bg1Before)[i],&upper=(*s.dungeonRetainedBg2)[i],&oldUpper=(*bg2Before)[i];
						auto lower=(*s.dungeonRetainedBg1)[i];
						const int x=i%64-frameX,y=i/64-frameY;
						if(x>=0 && x<4 && y>=0 && y<3) {
							const bool opening=x>0 && x<3 && y>0;
							check(old.surface==(opening?Context::Surface::Floor:Context::Surface::Door) && old.hflip &&
								old.hasHeight && old.height[0]==0 && old.hasDoorframeMask==!opening &&
								old.doorframeMask==(opening?0:UINT64_MAX) && !old.splitDoorPart && !old.closedDoorAssembly &&
								old.doorAssembly==frameOrigin+1 && old.doorDirection==0 && old.doorTemplateOffset==frameSource &&
								lower.doorAssembly==(restored?frameOrigin+1:0) && lower.doorDirection==(restored?0:0xff) &&
								lower.doorTemplateOffset==(restored?frameSource:0),"actual BG1 classification loses/restores exact frame and opening ownership");
							lower.doorAssembly=old.doorAssembly;lower.doorDirection=old.doorDirection;lower.doorTemplateOffset=old.doorTemplateOffset;
						}
						check(lower.sameGeometry(old) && lower.tileHash==old.tileHash && lower.opaqueMask==old.opaqueMask &&
							upper.sameGeometry(oldUpper) && upper.tileHash==oldUpper.tileHash && upper.opaqueMask==oldUpper.opaqueMask,
							"only BG1 frame ownership changes, not other geometry or either BG's tile identities");
					}
				};
				auto checkPins=[&] {
					check(s.runtimeEntryRoom==live.roomIndex && s.runtimeEntrySupport==bg2Entry && s.runtimeBg1EntrySupport.cell<0 &&
						s.dungeonStructure && s.dungeonStructure->entry==bg2Entry && s.dungeonStructure->bg1Entry.cell<0 &&
						!s.runtimeDungeonBg1HeightMap.entrySupportConsumed && !s.runtimeDungeonBg1HeightMap.entryRelativeConnection &&
						s.runtimeDungeonHeightMap.entrySupportConsumed && s.runtimeDungeonHeightMap.planeOffsets[1][low]==-50,
						"template change expires only BG1's pin; restoration cannot resurrect it");
				};
			// Break the last jamb word while leaving the candidate's anchor intact.
			constexpr int lastJamb=frameSource+2*11;
			(*rom)[lastJamb]=0x7f;frame(live);
				check(s.runtimeDungeonHeightEpoch>epoch,"template-only edit forces a completed production rebuild");
				checkClassified(false);checkPins();
				const auto editedEpoch=s.runtimeDungeonHeightEpoch;
			(*rom)[lastJamb]=13;frame(live);
				check(s.runtimeDungeonHeightEpoch>editedEpoch,"restored template also rebuilds");
				checkClassified(true);checkPins();
				frameWords(false);
			}
			if(mode<=1) {
				check(s.runtimeEntrySupport.predecessorCell==4096+high+1 &&
					s.runtimeEntrySupport.predecessorDatum==(mode?Datum::RoomDatum:Datum::LegacyRelative) &&
					s.runtimeBg1EntrySupport.predecessorState==s.runtimeEntrySupport.predecessorState &&
					s.runtimeBg1EntrySupport.destinationState!=s.runtimeEntrySupport.destinationState,
					"both BGs own destination pins but share the same encoded predecessor proof");
				const auto bg2Entry=s.runtimeEntrySupport;
				const auto anchoredEpoch=s.runtimeDungeonHeightEpoch;
				const auto beforeBg1Hash=s.runtimeDungeonBg1HeightMap.producerHashes[0];
				const auto beforeBg2Hash=s.runtimeDungeonHeightMap.producerHashes[0];
				(*gfx)[bg1OnlyTile]^=1;(*gfx)[bg1OnlyTile+1]^=1;frame(live);
				check(s.runtimeEntrySupport==bg2Entry && s.runtimeBg1EntrySupport.cell<0 &&
					s.runtimeDungeonBg1HeightMap.producerHashes[0]!=beforeBg1Hash &&
					s.runtimeDungeonHeightMap.producerHashes[0]==beforeBg2Hash &&
					s.runtimeDungeonHeightEpoch>anchoredEpoch && s.dungeonStructure &&
					s.dungeonStructure->entry==bg2Entry && s.dungeonStructure->bg1Entry.cell<0 &&
					!s.runtimeDungeonBg1HeightMap.entrySupportConsumed && !s.runtimeDungeonBg1HeightMap.entryRelativeConnection &&
					s.runtimeDungeonHeightMap.planeOffsets[1][low]==(mode==1?-50:255) &&
					s.dungeonStructure->cells[0][low].floor[1].base==255,
					"BG1-only proof change replaces retained geometry without revoking the BG2 pin or base");
				(*gfx)[bg1OnlyTile]^=1;(*gfx)[bg1OnlyTile+1]^=1;frame(live);
				check(s.runtimeEntrySupport==bg2Entry && s.runtimeBg1EntrySupport.cell<0 && s.dungeonStructure &&
					s.runtimeDungeonBg1HeightMap.producerHashes[0]==beforeBg1Hash &&
					s.runtimeDungeonHeightMap.producerHashes[0]==beforeBg2Hash &&
					s.dungeonStructure->entry==bg2Entry && s.dungeonStructure->bg1Entry.cell<0 &&
					!s.runtimeDungeonBg1HeightMap.entrySupportConsumed && !s.runtimeDungeonBg1HeightMap.entryRelativeConnection &&
					s.runtimeDungeonHeightMap.planeOffsets[1][low]==(mode==1?-50:255) &&
					s.dungeonStructure->cells[0][low].floor[1].base==255,
					"restored BG1 graphics cannot resurrect the expired entry");
				// Invalidate an exact landing byte, not BG presentation alone.
				attr[4096+extension]=1;frame(live);
				check(s.runtimeEntryRoom==0xffff && !s.runtimeDungeonHeightMap.entrySupportConsumed &&
					!s.runtimeDungeonBg1HeightMap.entryRelativeConnection,"changed destination landing expires both entry pins");
				attr[4096+extension]=0;frame(live);
				check(s.runtimeEntryRoom==0xffff && s.runtimeDungeonHeightMap.planeOffsets[1][low]==255,"restored bytes cannot resurrect an expired event");
			}
		}
		S9xRemasterInvalidateDungeonContinuity();
	}
	checkPlacementKey();
	c.placementBackgroundIndex=1;c.previousRoomIndex=0xffff;
	// Coincident legal body cells on the upper plane already have a legacy
	// datum. That independent support cannot place distinct BG1 lower art.
	c.stairCount=0;c.hasLinkMovementSeed=true;
	for(int row:{32,33})for(int col:{8,9})attr[row*64+col]=0;
	for(int i:{west,west+1,west+64,west+65}) {
		(*tiles)[i].distinctLowerUsage=true;(*tiles)[i].structuralFloorPlaneMask=3;
	}
	c.placementBackgroundIndex=0;
	check(S9xRemasterBuildDungeonHeightMap(c,50,*physical) && physical->planeOffsets[0][west]==0 &&
		physical->planeOffsets[1][west]==255 && physical->unresolvedDoorPlacement(west),
		"valid upper legacy support cannot substitute for separately owned BG1 lower artwork");
	for(int row:{32,33})for(int col:{8,9})attr[row*64+col]=1;
	c.placementBackgroundIndex=1;
	// Actual EndFrame cold publication/retention on both BGs, including a
	// landing-only change with identical maps and inventory bytes.
	auto maps=std::make_unique<std::array<uint8_t,16384>>();
	auto vram=std::make_unique<std::array<uint8_t,65536>>();
	auto templates=std::make_unique<std::array<uint8_t,12876>>();
	c.constructedMaps=maps->data();c.graphics=vram->data();c.dungeonTemplateData=templates->data();
	c.romIdentity=1;c.attributeConstructionState=5;c.placements=nullptr;c.stairCount=0;c.hasLinkMovementSeed=true;
	RemasterProfile profile;profile.upperFloorHeight=50;
	S9xRemasterSetProfile(profile);S9xRemasterSetLiveFramesEnabled(true);
	uint16_t rgb[64]={};
	auto endFrame=[&]{S9xRemasterBeginFrame(64,8,8,8);S9xRemasterEndFrame(rgb,8,8,8,nullptr,&c);};
	endFrame();
	auto &state=S9xRemasterState();
	auto sameProof=[&](RemasterDungeonDoorSeedStatus expected) {
		const auto &a=state.runtimeDungeonBg1HeightMap.reachability,&b=state.runtimeDungeonHeightMap.reachability;
		return state.runtimeDungeonHeightValid && a && b && a->doorSeeds==b->doorSeeds &&
			!b->doorSeeds.records.empty() && b->doorSeeds.records[0].status==expected;
	};
	check(sameProof(RemasterDungeonDoorSeedStatus::Admitted),"production BG1/BG2 door seed proof");
	auto retainedUnresolved=[&] {
		return state.dungeonStructure &&
			state.dungeonStructure->cells[0][west].floor[1].status==RemasterDungeonDatumStatus::UnresolvedRoomDatum &&
			state.dungeonStructure->cells[1][west].floor[1].status==RemasterDungeonDatumStatus::UnresolvedRoomDatum &&
			state.dungeonStructure->actor.floor[1][west].base==255 &&
			state.runtimeDungeonBg1HeightMap.unresolvedDoorFloor(1,west) &&
			state.runtimeDungeonHeightMap.unresolvedDoorFloor(1,west);
	};
	check(retainedUnresolved(),"production room structure and actor support retain explicit unresolved datum on both BGs");
	const auto epoch=state.runtimeDungeonHeightEpoch;
	endFrame();
	check(state.runtimeDungeonHeightEpoch==epoch && sameProof(RemasterDungeonDoorSeedStatus::Admitted) && retainedUnresolved(),
		"retain identical solve, door proof and unresolved datum reason");
	attr[4096+32*64+8]=1;
	endFrame();
	check(state.runtimeDungeonHeightEpoch>epoch && sameProof(RemasterDungeonDoorSeedStatus::BlockedLanding),"invalidate retained door landing");
	attr[4096+32*64+8]=0;

	// An unresolved special declaration is still counted, even with ambiguous
	// overlapping lanes; never synthesize a second plane start from it.
	word(32,0); // remove actual slot zero, leave the trigger record
	word(64,0);
	for(int i:{0,1,64,65})attr[westTrigger+i]=0x95;
	const auto ambiguous=S9xRemasterBuildDungeonDoorSeeds(c.ingress,attr.data());
	check(ambiguous.records.back().status==RemasterDungeonDoorSeedStatus::AmbiguousDoor,"ambiguous plane is explicit");
	for(int i:{0,1,64,65})attr[westTrigger+i]=1;
	check(S9xRemasterBuildDungeonDoorSeeds(c.ingress,attr.data()).records.back().status==
		RemasterDungeonDoorSeedStatus::Admitted,"standalone toggle can seed proved interior without modeling its transition");
}
