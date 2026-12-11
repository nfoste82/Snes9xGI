// EndFrame regression for immutable same-room datums and live PPU geometry.
#define ALTTP_TEST_CACHE_STAGES
#include "../runtime/remaster.h"
#include "../runtime/lighting_field_cache.h"
#include <iostream>
#include <stdexcept>

uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;

static void require(bool ok,const char *message) { if(!ok)throw std::runtime_error(message); }

static void captureActorLifetime() {
	RemasterDungeonFloorContext c;
	c.indoors=c.verifiedAlttpRom=true;
	auto datums=std::make_unique<RemasterDungeonActorDatums>();
	auto support=std::make_unique<RemasterDungeonHeightMap>();
	c.roomActorDatums=datums.get();c.roomActorSupport=support.get();
	c.hasTerrainActors=true;c.terrainActors[0].z=17;
	auto pinned=S9xRemasterPinDungeonCaptureEvidence(&c,RemasterProfile{},support.get(),0,0,true,false);
	datums.reset();support.reset();
	require(pinned && !pinned->context.roomActorDatums && !pinned->context.roomActorSupport,
		"completed capture retained invocation-local actor pointers");
	require(pinned->map && pinned->context.hasTerrainActors && pinned->context.terrainActors[0].z==17,
		"capture lost owned actor evidence");
}

struct Room {
	RemasterDungeonFloorContext context;
	RemasterProfile profile;
	std::array<uint8_t,16384> maps{};
	std::array<uint8_t,8192> collision;
	std::array<uint8_t,65536> graphics{};
	std::array<uint8_t,12876> templates;
	RemasterTileContentId id;
	uint8_t priority=0;
	bool flipped=false;
	bool actor=false;
	RemasterFrame output;
	static constexpr int cell=650;
	Room() {
		collision.fill(1);templates.fill(255);
		for(int p=0;p<2;p++)for(int y=10;y<16;y++)for(int x=10;x<16;x++)collision[p*4096+y*64+x]=0;
		uint8_t ink[64];std::fill_n(ink,64,1);
		for(int y=0;y<8;y++)graphics[y*2]=255;
		id={S9xRemasterHashTile(4,ink),1,4};
		profile.upperFloorHeight=24;
		profile.assets[id].hasHeight=true;profile.assets[id].tileId=id;
		profile.assetGroups["dungeon_floor"].tileIds={id};
		context.verifiedAlttpRom=context.indoors=true;context.romIdentity=123;
		context.roomIndex=4;context.previousRoomIndex=5;
		context.backgroundScrollX=context.backgroundScrollY=context.linkX=context.linkY=80;
		context.constructedMaps=maps.data();context.graphics=graphics.data();context.collisionAttributes=collision.data();
		context.attributeConstructionState=5;
		context.dungeonTemplateData=templates.data();context.ingress.available=true;
		context.shutterRasterAligned=true;
		context.replacementEvidence.available=true;context.replacementEvidence.room=context.roomIndex;
	}
	void render() {
		auto &s=S9xRemasterState();
		S9xRemasterDungeonCacheStages()={};
		S9xRemasterBeginFrame(64,8,8,8);
		RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.tileId=id;i.ppuPriority=priority;i.hFlip=i.vFlip=flipped;
		s.tileInstances={i,i};s.tileInstances[1].sourceIndex=1;
		for(int p=0;p<64;p++) {
			s.mainOwners[p]=0x02000000;s.mainInstanceIds[p]=1;s.mainTilePixels[p]=flipped?63-p:p;
			s.subOwners[p]=0x02010000;s.subInstanceIds[p]=2;s.subTilePixels[p]=flipped?63-p:p;
		}
		if(actor) {
			i.source=RemasterSourceType::Object;i.sourceIndex=56;i.vramAddress=0x8000;
			s.tileInstances.push_back(i);
			s.mainOwners[0]=0x03380000;s.mainInstanceIds[0]=3;s.mainTilePixels[0]=0;
		}
		s.sceneRgb.assign(64,0);s.scenePixels.resize(64);
		for(int p=0;p<64;++p)s.scenePixels[p]={s.mainOwners[p],s.mainInstanceIds[p],s.mainTilePixels[p]};
		uint16_t screen[64]={};
		S9xRemasterEndFrame(screen,8,8,8,&output,&context);
	}
	void markSamples() {
		auto &s=S9xRemasterState();
		for(auto &projection:s.dungeonProjection)if(projection)projection->invalidate();
		for(auto *m:{&s.runtimeDungeonBg1HeightMap,&s.runtimeDungeonHeightMap}) {
			const int base=m==&s.runtimeDungeonBg1HeightMap?-8:24;
			m->offsets[cell]=base;m->planeOffsets[0][cell]=base;m->planeOffsets[1][cell]=255;
			RemasterDungeonHeightMap::LocalHeightPreview local;local.cell=cell;
			for(int px=0;px<64;px++)local.height[px]=px%8;
			m->localHeightPreviews.push_back(local);
		}
	}
	void verifySamples() {
		for(const auto *pixels:{&output.mainPixels,&output.subPixels})for(const auto &px:*pixels) {
			const auto &i=output.tileInstances.at(px.instanceId-1);
			if(i.heightOffset!=(i.sourceIndex?24:-8) || !i.hasPlacementHeight || i.placementHeight[px.tilePixel]!=px.tilePixel%8) {
				const auto &s=S9xRemasterState();
				const auto &m=i.sourceIndex?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
				std::cerr<<"submodule="<<unsigned(context.submodule)<<" BG"<<unsigned(i.sourceIndex+1)
					<<" base="<<i.heightOffset<<" relief="<<i.hasPlacementHeight<<" map="<<m.offsets[cell]
					<<" valid="<<s.runtimeDungeonHeightValid<<" epoch="<<s.runtimeDungeonHeightEpoch
					<<" hash="<<i.tileId.hash<<'/'<<m.producerHashes[cell]<<'\n';
				require(false,"pressure-plate/shutter handler reset effective geometry");
			}
		}
	}
};

static void residentProfilePublication() {
	S9xRemasterInvalidateDungeonContinuity();
	S9xRemasterSetLiveFramesEnabled(true);
	auto room=std::make_unique<Room>();
	S9xRemasterSetProfile(room->profile);room->render();
	auto &s=S9xRemasterState();
	const auto epoch=s.runtimeDungeonHeightEpoch;
	require(bool(s.dungeonStructure),"resume fixture did not publish resident structure");
	S9xRemasterSetProfile(room->profile);room->render();
	require(s.runtimeDungeonHeightEpoch==epoch && !S9xRemasterDungeonCacheStages().solves,
		"unchanged resident profile rebuilt immutable room");
	// Explicit all-zero occlusion has different runtime presence from absent
	// coverage. A profile comparison must not collapse either one by digest.
	auto &asset=room->profile.assets.at(room->id);
	asset.hasOcclusion=true;asset.occlusion.fill(0);
	S9xRemasterSetProfile(room->profile);room->render();
	require(s.runtimeDungeonHeightEpoch>epoch && S9xRemasterDungeonCacheStages().solves &&
		s.activeProfile.assets.at(room->id).hasOcclusion,"actual edited channel did not publish on resume");
	const auto edited=s.runtimeDungeonHeightEpoch;
	S9xRemasterSetProfile(room->profile);room->context.romIdentity++;room->render();
	require(s.runtimeDungeonHeightEpoch>edited && S9xRemasterDungeonCacheStages().solves &&
		s.dungeonStructure && s.dungeonStructure->rom==room->context.romIdentity,"equal profile preserved a stale ROM lifetime");
	const auto rom=s.runtimeDungeonHeightEpoch;
	S9xRemasterSetProfile(room->profile);room->context.roomSeed={88,88,0};room->render();
	require(s.runtimeDungeonHeightEpoch>rom && S9xRemasterDungeonCacheStages().solves &&
		s.dungeonStructure && s.dungeonStructure->seed.x==88,"equal profile preserved a stale seed");
	const auto seed=s.runtimeDungeonHeightEpoch;
	S9xRemasterSetProfile(room->profile);++room->templates.back();room->render();
	require(s.runtimeDungeonHeightEpoch>seed && S9xRemasterDungeonCacheStages().solves,
		"equal profile preserved stale ROM template bytes");
}

static void normalPolicy() {
	unsetenv("S9X_REMASTER_STATIC_ROOM");
	for(bool different:{false,true}) {
		S9xRemasterInvalidateDungeonContinuity();
		auto room=std::make_unique<Room>();room->flipped=true;
		room->maps[2*Room::cell+1]=room->maps[8192+2*Room::cell+1]=0xc0;
		for(auto &slot:room->context.replacementEvidence.slots)slot.words.fill(1);
		auto &asset=room->profile.assets.at(room->id);asset.hasNormals=true;asset.tileRole=RemasterTileRole::Floor;
		// One supported gameplay plane here; differing overlap is tested separately.
		std::fill(room->collision.begin()+4096,room->collision.end(),uint8_t(1));
		for(unsigned i=0;i<64;i++) {
			asset.normalXyz[3*i]=192;asset.normalXyz[3*i+1]=160;asset.normalXyz[3*i+2]=240;
		}
		uint8_t ink[64];std::fill_n(ink,64,3);
		const RemasterTileContentId next{S9xRemasterHashTile(4,ink),1,4};
		room->profile.assets[next]=asset;room->profile.assets[next].tileId=next;
		room->profile.assets[next].normalIgnoreTileTransform=different;
		room->profile.assets[next].hasOcclusion=true;
		for(int n=0;n<64;++n) {
			room->profile.assets[next].height[n]=n%8;
			room->profile.assets[next].occlusion[n]=n%2?0:255;
		}
		room->profile.assetGroups["dungeon_floor"].tileIds.push_back(next);
		S9xRemasterSetProfile(room->profile);room->render();
		auto &s=S9xRemasterState();const auto prior=s.staticRoomScene;
		const auto *structure=s.dungeonStructure.get();
		require(prior && prior->valid,"normal test did not prepare static scene");
		room->context.submodule=5;
		for(int y=0;y<8;y++)room->graphics[y*2+1]=255;
		room->id=next;room->render();
		auto projected=[&] {
			std::vector<std::tuple<bool,float,float,float>> samples;
			for(const auto *raster:{&room->output.mainPixels,&room->output.subPixels})for(const auto &px:*raster) {
				const auto &i=room->output.tileInstances.at(px.instanceId-1);
				const auto *m=S9xRemasterFrameMetadataForTile(room->output,i.tileId);
				require(m && i.tileId==next && i.hFlip && i.vFlip,"wrong flipped producer");
				const auto g=S9xRemasterResolveFrameGeometry(*m,room->output,px.instanceId-1);
				if(!g.hasNormals) {
					const auto &cell=s.dungeonStructure->cells[i.sourceIndex][Room::cell];
					std::cerr<<"BG"<<int(i.sourceIndex)<<" status="<<int(i.geometryStatus)<<" base="<<i.heightOffset
						<<" initial planes="<<cell.floor[0].base<<'/'<<cell.floor[1].base<<'\n';
				}
				require(g.hasNormals,"static projection lost authored normal");
				require(g.hasHeight && g.height[px.tilePixel]==px.tilePixel%8,"static projection lost current relief or authored zero");
				require(g.hasOcclusion && g.occlusion[px.tilePixel]==(px.tilePixel%2?0:255),"static projection lost current mask");
				float x=g.normalXyz[px.tilePixel*3]-128.f,y=g.normalXyz[px.tilePixel*3+1]-128.f,z=g.normalXyz[px.tilePixel*3+2]-128.f;
				S9xRemasterTransformNormalForTileInstance(i,x,y,z,g.normalIgnoreTileTransform);
				samples.emplace_back(g.normalIgnoreTileTransform,x,y,z);
			}
			return samples;
		};
		const auto warm=projected();
		require(warm.front()==std::make_tuple(different,different?64.f:-64.f,different?32.f:-32.f,112.f),
			"static shutter refresh retained stale normal transform policy");
		require(s.staticRoomScene!=prior && structure && s.dungeonStructure.get()==structure && !S9xRemasterDungeonCacheStages().solves,
			"current authored art did not refresh independently of the structural solve");
		setenv("S9X_REMASTER_STATIC_ROOM","0",1);
		room->render();require(!S9xRemasterDungeonCacheStages().solves && warm==projected(),"flipped normals differ between raster paths");
		RemasterLightingFieldCache fields;fields.update(room->output,false);
		for(size_t n=0;n<64;++n) {
			const auto &px=room->output.mainPixels[n];const auto &i=room->output.tileInstances[px.instanceId-1];
			require(fields.height[2*n]==S9xRemasterSignedHeightField(i.heightOffset,px.tilePixel%8),"current relief did not reach lighting fields");
			require(fields.occlusion[2*n]==(px.tilePixel%2?0:255),"current mask did not reach lighting fields");
		}
		unsetenv("S9X_REMASTER_STATIC_ROOM");
	}
}

static void handlerAdmission() {
	setenv("S9X_REMASTER_STATIC_ROOM","0",1);
	for(int handler:{5,23})for(unsigned fault=0;fault<7;fault++) {
		S9xRemasterInvalidateDungeonContinuity();auto room=std::make_unique<Room>();
		S9xRemasterSetProfile(room->profile);
		if(fault)room->render();
		auto &s=S9xRemasterState();
		room->context.submodule=handler;room->context.savedModule=5;room->context.constructionPhase=handler==23?32:0;
		switch(fault) {
			case 1:S9xRemasterDropDungeonStructure(s);break;
			case 2:room->context.ingress={};break;
			case 3:room->context.previousRoomIndex++;break;
			case 4:room->context.roomSeed={81,80,0};break;
			case 5:room->context.replacementEvidence={};break;
			case 6:room->context.replacementEvidence.room++;break;
		}
		room->render();
		if(S9xRemasterDungeonCacheStages().solves || s.runtimeDungeonHeightValid || s.dungeonSnapshotValid)
			std::cerr<<"handler="<<handler<<" admission fault="<<fault<<" solves="<<S9xRemasterDungeonCacheStages().solves<<'\n';
		require(!S9xRemasterDungeonCacheStages().solves && !s.runtimeDungeonHeightValid && !s.dungeonSnapshotValid,
			"unproved handler admitted a room solve");
	}
}

static void settledCollisionOnly() {
	for(bool staticRoom:{false,true}) {
	if(staticRoom)unsetenv("S9X_REMASTER_STATIC_ROOM");else setenv("S9X_REMASTER_STATIC_ROOM","0",1);
	S9xRemasterInvalidateDungeonContinuity();
	auto room=std::make_unique<Room>();
	S9xRemasterSetProfile(room->profile);room->render();
	const auto &s=S9xRemasterState();
	require(s.runtimeDungeonHeightValid && S9xRemasterDungeonCacheStages().solves>0,"initial settled room did not solve");
	const auto epoch=s.runtimeDungeonHeightEpoch;
	const auto bg1=s.runtimeDungeonBg1HeightMap.planeOffsets,bg2=s.runtimeDungeonHeightMap.planeOffsets;
	const auto scene=s.staticRoomScene;
	for(uint8_t attribute:{1,0x83,0}) {
		room->collision[Room::cell+2]=attribute;room->render();
		const auto &work=S9xRemasterDungeonCacheStages();
		require(!work.solves && !work.classifications && epoch==s.runtimeDungeonHeightEpoch,
			"completed-room collision-only update rebuilt structure or appearance");
		require(bg1==s.runtimeDungeonBg1HeightMap.planeOffsets && bg2==s.runtimeDungeonHeightMap.planeOffsets,
			"completed-room collision-only update changed a gameplay-plane base");
		require(!staticRoom || (scene && s.staticRoomScene==scene),"collision-only update forced static scene preparation");
	}
	}
	setenv("S9X_REMASTER_STATIC_ROOM","0",1);
}

static void delayedUpload() {
	S9xRemasterInvalidateDungeonContinuity();
	auto room=std::make_unique<Room>();
	room->context.roomRasterAttested=room->context.roomRasterAligned=true;
	room->context.ppuMapBase={0x4000,0x5000};room->context.ppuMapSize={3,3};
	S9xRemasterSetProfile(room->profile);room->render();
	const auto &s=S9xRemasterState();const auto *structure=s.dungeonStructure.get();
	require(structure,"missing initial room structure");
	room->context.submodule=5;
	for(int start:{0,8192})room->maps[start+2*Room::cell+1]=0x20;
	room->render(); // future WRAM priority bit is not the actual raster word yet
	for(const auto *r:{&room->output.mainPixels,&room->output.subPixels})
		for(const auto &px:*r)require(!S9xRemasterInstanceGeometryUnresolved(room->output.tileInstances[px.instanceId-1]),
			"future WRAM word displaced still-uploaded PPU owner");
	for(unsigned base:room->context.ppuMapBase)
		room->graphics[2*(base+10*32+10)+1]=0x20;
	room->priority=1;room->render();
	require(s.dungeonStructure.get()==structure && !S9xRemasterDungeonCacheStages().solves,"PPU upload rebuilt structure");
	for(const auto *r:{&room->output.mainPixels,&room->output.subPixels})
		for(const auto &px:*r)require(!S9xRemasterInstanceGeometryUnresolved(room->output.tileInstances[px.instanceId-1]),"uploaded PPU owner rejected");
}

static void parkedStockSplit() {
	S9xRemasterInvalidateDungeonContinuity();
	auto room=std::make_unique<Room>();S9xRemasterSetProfile(room->profile);room->render();
	auto &s=S9xRemasterState();
	s.runtimeDungeonHeightMap.offsets[Room::cell]=0;s.runtimeDungeonHeightMap.offsets[Room::cell+1]=24;
	for(auto &p:s.dungeonProjection)if(p)p->invalidate();
	S9xRemasterBeginFrame(128,16,16,8);
	RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.sourceIndex=1;i.tileId=room->id;
	s.tileInstances={i};s.sceneRgb.assign(128,0);s.scenePixels.resize(128);
	for(int row=0;row<8;++row)for(int col=0;col<16;++col) {
		const int n=16*row+col;const uint8_t pixel=8*row+(col&7);
		s.mainOwners[n]=0x02010000;s.mainInstanceIds[n]=1;s.mainTilePixels[n]=pixel;
		s.scenePixels[n]={0x02010000,1,pixel};
	}
	uint16_t screen[128]{};RemasterFrame f;
	S9xRemasterEndFrame(screen,16,16,8,&f,&room->context);
	for(const auto *r:{&f.mainPixels,&f.scenePixels})for(int n=0;n<128;++n)
		require(f.tileInstances.at((*r)[n].instanceId-1).heightOffset==(n%16>=8?24:0),"parked stock raster lost shared-instance split");
}

static void structuralLifetime() {
	S9xRemasterInvalidateDungeonContinuity();
	auto room=std::make_unique<Room>();room->context.structuralStairsAttested=true;
	S9xRemasterSetProfile(room->profile);room->render();
	require(bool(S9xRemasterState().dungeonStructure),"initial attested stair inventory did not publish");
	room->context.stairCount=1;room->context.stairs[0]={12,12,0,0,true,false};
	room->render();
	require(S9xRemasterDungeonCacheStages().solves>0 && S9xRemasterState().dungeonStructure &&
		S9xRemasterState().dungeonStructure->stairCount==1,"independent permanent stair definitions did not republish the room");
	room->context.structuralStairsAttested=false;room->context.submodule=5;
	room->render();
	require(!S9xRemasterState().dungeonStructure && !S9xRemasterDungeonCacheStages().solves,
		"lost structural proof was solved or retained in the handler");
}

static void currentOffscreenEmitter() {
	S9xRemasterInvalidateDungeonContinuity();
	auto room=std::make_unique<Room>();
	// Supply a unique offscreen BG2 producer while all room coordinates exist.
	const int cell=10*64+12;
	room->maps[2*cell]=1;
	room->context.roomRasterAttested=room->context.roomRasterAligned=true;
	room->context.ppuMapBase={0x4000,0x5000};room->context.ppuMapSize={3,3};
	room->graphics[2*(0x5000+10*32+12)]=1;
	for(int y=0;y<8;++y)room->graphics[32+2*y+1]=255;
	uint8_t ink[64];std::fill_n(ink,64,2);
	const auto id=RemasterTileContentId{S9xRemasterHashTile(4,ink),1,4};
	auto &a=room->profile.assets[id];a.tileId=id;a.tileRole=RemasterTileRole::Floor;
	a.hasHeight=a.hasNormals=a.hasEmission=true;a.emissionRgba[0]=255;a.emissionRgba[3]=16;
	a.normalXyz[0]=192;a.normalXyz[1]=128;a.normalXyz[2]=224;
	// No PPU lifecycle publication without known geometry. Test the production
	// room-source consumer with a known plane-independent visible datum there.
	RemasterFrame f;f.width=256;f.height=8;
	auto map=std::make_unique<RemasterDungeonHeightMap>();map->roomIndex=room->context.roomIndex;
	map->offsets.fill(255);map->offsets[cell]=24;map->producerHashes[cell]=id.hash;
	auto c=room->context;c.backgroundScrollX=128;c.backgroundScrollY=80;
	c.currentRoomAppearance=true;
	auto draw=[&](){f.hiddenEmitters.clear();return S9xRemasterAppendOffscreenRoomLights(f,c,room->profile,map.get(),nullptr,S9xRemasterHashTile);};
	draw();require(f.hiddenEmitters.size()==1 && f.hiddenEmitters[0].z==24*f.lightingCoordinateScale/255.f &&
		f.hiddenEmitters[0].normal[0]>0 && f.hiddenEmitters[0].emission[3]==16,"offscreen source missed current local geometry");
	c.roomRasterAligned=false;draw();require(f.hiddenEmitters.empty(),"unaligned presentation fell back to a WRAM emitter");
	c.roomRasterAligned=true;
	room->graphics[33]=0; // current source's emitting pixel is transparent
	draw();require(f.hiddenEmitters.empty(),"unuploaded or transparent offscreen emitter retained old source");
}

static void subscreenDoorObservation() {
	unsetenv("S9X_REMASTER_STATIC_ROOM"); // exercise the retained compact visual model
	S9xRemasterInvalidateDungeonContinuity();
	auto room=std::make_unique<Room>();
	auto &a=room->profile.assets.at(room->id);a.tileRole=RemasterTileRole::Doorway;
	a.hasDoorframeMask=a.hasNormals=a.hasOcclusion=true;a.doorframeMask=1;
	a.height[0]=3;a.height[1]=5;a.normalXyz[2]=255;a.occlusion[0]=173;
	S9xRemasterSetProfile(room->profile);room->render();auto &s=S9xRemasterState();
	const auto original=s.dungeonStructure.get();
	room->render(); // settle resident presentation dependencies before seeding claims
	const auto run=[&](int bg,bool reference,bool withRegion) {
		if(reference)setenv("S9X_REMASTER_REFERENCE_RESIDENT_PROJECTION","1",1);
		else unsetenv("S9X_REMASTER_REFERENCE_RESIDENT_PROJECTION");
		for(int layer:{0,1}) {
			auto &m=layer?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
			m.doorframeAttachments.clear();m.currentOccurrenceStatus.reset();
			if(layer==bg) {
				m.offsets[Room::cell]=32;m.offsets[Room::cell+1]=255;
				if(withRegion)m.doorframeAttachments.push_back({Room::cell,0,32,1,0x2716,true,24});
				auto status=std::make_shared<std::array<RemasterOccurrenceGeometryStatus,4096>>();
				(*status)[Room::cell+1]=RemasterOccurrenceGeometryStatus::Unresolved;
				(*status)[Room::cell+2]=RemasterOccurrenceGeometryStatus::Conflict;m.currentOccurrenceStatus=status;
			}
		}
		for(auto &p:s.dungeonProjection)if(p)p->invalidate();
		// Give the compact visual consumer an independent, prepared conflict
		// witness. It must annotate marked subscreen ink without publishing a
		// scene offset or marking the opening pixel.
		require(s.staticRoomScene && s.staticRoomScene->compact && s.staticRoomScene->faces.solved,
			"missing compact scene for observation fixture");
		for(int layer:{0,1})s.staticRoomScene->faces.solved->cells[layer][Room::cell]={};
		if(withRegion) {
			auto &claim=s.staticRoomScene->faces.solved->cells[bg][Room::cell];
			claim.mask=1;claim.component=41;claim.status=RemasterVisualClaimStatus::Conflict;claim.frame=true;
		}
		S9xRemasterDungeonCacheStages()={};S9xRemasterBeginFrame(192,24,24,8);
		RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.sourceIndex=bg;i.tileId=room->id;
		auto other=i;other.sourceIndex=1-bg;other.ppuPriority=1; // stock producer cannot borrow a base from the uploaded word
		s.tileInstances={i,other};s.sceneRgb.assign(192,0);s.scenePixels.resize(192);
		for(unsigned n=0;n<192;++n) {
			const uint8_t k=(n/24)*8+n%8;const uint32_t owner=0x02000000|((1-bg)<<16);
			s.mainOwners[n]=owner;s.mainInstanceIds[n]=2;s.mainTilePixels[n]=k;s.scenePixels[n]={owner,2,k};
			s.observedBgPixels[2+bg][n]={uint32_t(0x02000000|(bg<<16)),1,k};s.observedBgDepth[2+bg][n]=1;
		}
		uint16_t screen[192]{};RemasterFrame f;
		S9xRemasterEndFrame(screen,24,24,8,&f,&room->context);
		require(original && s.dungeonStructure.get()==original && !S9xRemasterDungeonCacheStages().solves,"subscreen fixture rebuilt structure");
		const auto verify=[&](const RemasterFrame &packet) {
			RemasterLightingFieldCache cache;cache.update(packet,true,true);
			const auto &r=packet.observedBgPixels[2+bg];
			for(unsigned n:{0,1,8,16}) {
				const auto &px=r[n];const auto &inst=packet.tileInstances.at(px.instanceId-1);
				const auto &channels=cache.channelSources.at(n);
				require(channels.visible.instanceId==packet.scenePixels[n].instanceId && channels.visible.instanceId!=px.instanceId,
					"subscreen geometry replaced the visible stock/scene producer");
				if(n<2) {
					require(inst.heightOffset==(withRegion?(n?19:32):0),"subscreen-only door lost separate marked/opening bases");
					for(auto channel:{RemasterMetadataChannel::Height,RemasterMetadataChannel::Normals,RemasterMetadataChannel::Occlusion})
						require(channels.donors[size_t(channel)].instanceId==px.instanceId,"lighting did not select the subscreen-only door donor");
					require(cache.height[2*n]==S9xRemasterSignedHeightField(withRegion?(n?24:35):(n?5:3),0),"subscreen donor used a tile-wide offset");
				} else {
					require(inst.geometryStatus==(n==8?RemasterOccurrenceGeometryStatus::Unresolved:RemasterOccurrenceGeometryStatus::Conflict),
						"same producer at separate coordinates lost unresolved/conflict status");
					require(!channels.donors[0].instanceId && !channels.donors[1].instanceId && !channels.donors[2].instanceId,
						"unproved subscreen producer donated geometry");
				}
				require(!inst.visualClaim.published,"observation-only door acquired a published visual claim");
				if(withRegion && n<2) {
					const auto status=S9xRemasterPixelVisualClaim(packet,px).status;
					require(status==(n?RemasterVisualClaimStatus::NotEvaluated:RemasterVisualClaimStatus::Conflict),
						("compact subscreen claim mismatch bg="+std::to_string(bg)+" n="+std::to_string(n)+
						" ref="+std::to_string(reference)+" status="+S9xRemasterVisualClaimName(status)).c_str());
				}
			}
		};
		verify(f);std::vector<uint8_t> bytes;auto reopened=std::make_unique<RemasterFrame>();
		require(S9xSerializeRemasterFrame(f,bytes) && S9xDeserializeRemasterFrame(bytes,*reopened),"subscreen-door packet reopen failed");verify(*reopened);
	};
	for(int bg:{0,1})for(bool region:{true,false})for(bool ref:{true,false})run(bg,ref,region);
	unsetenv("S9X_REMASTER_REFERENCE_RESIDENT_PROJECTION");
}

static void offscreenDoorRegions() {
	auto room=std::make_unique<Room>();constexpr int cell=10*64+12;
	auto &a=room->profile.assets.at(room->id);a.tileRole=RemasterTileRole::Doorway;
	a.hasHeight=a.hasNormals=a.hasEmission=true;a.height[0]=0;a.height[1]=5;
	for(int k:{0,1}) {a.emissionRgba[4*k]=255;a.emissionRgba[4*k+3]=32;
		a.normalXyz[3*k]=192;a.normalXyz[3*k+1]=160;a.normalXyz[3*k+2]=224;}
	auto c=room->context;c.currentRoomAppearance=true;c.backgroundScrollX=128;
	// Keep only one current producer exposed to the emitter scan.
	room->maps.fill(0xff);room->maps[2*cell]=0;
	RemasterFrame f;f.width=256;f.height=8;
	auto m=std::make_unique<RemasterDungeonHeightMap>();m->roomIndex=c.roomIndex;
	m->offsets.fill(255);m->offsets[cell]=32;m->producerHashes[cell]=room->id.hash;
	m->doorframeAttachments={{cell,0,32,1,0x2716,true,24},{cell,1,8,1,0x2716,false,0}};
	const auto draw=[&] {f.hiddenEmitters.clear();S9xRemasterAppendOffscreenRoomLights(f,c,room->profile,m.get(),nullptr,S9xRemasterHashTile);};
	for(unsigned flip=0;flip<4;++flip) {
		room->maps[2*cell+1]=flip<<6;m->producerFlips[cell]=flip;draw();
		require(f.hiddenEmitters.size()==2,"mixed emissive doorway lost an opaque sample");
		for(int k:{0,1}) {
			const float x=96+((flip&1)?7-k:k)-128+0.5f,y=((flip&2)?7:0)+0.5f;
			const auto e=std::find_if(f.hiddenEmitters.begin(),f.hiddenEmitters.end(),[&](const auto &p){return p.x==x && p.y==y;});
			require(e!=f.hiddenEmitters.end() && e->z==(k?24:32)*f.lightingCoordinateScale/255.f,
				"offscreen door k0/k1 must use frame +32 and opening +24 (8-unit delta)");
			require((e->normal[0]<0)==bool(flip&1) && (e->normal[1]<0)==bool(flip&2),"offscreen door normal transformed incorrectly");
		}
	}
	auto status=std::make_shared<std::array<RemasterOccurrenceGeometryStatus,4096>>();m->currentOccurrenceStatus=status;
	for(auto bad:{RemasterOccurrenceGeometryStatus::Unresolved,RemasterOccurrenceGeometryStatus::Conflict}) {
		(*status)[cell]=bad;draw();require(f.hiddenEmitters.empty(),"unproved door emitted using an older datum");
	}
	(*status)[cell]=RemasterOccurrenceGeometryStatus::Inherit;
	m->doorframeAttachments[1].visible=true;draw();require(f.hiddenEmitters.empty(),"competing visible plane emitted a geometry claim");
	m->doorframeAttachments[1].visible=false;draw();require(f.hiddenEmitters.size()==2,"restored current door did not emit");
	room->maps[2*cell]=1;
	c.replacementEvidence.slots[0].position=2*cell;c.replacementEvidence.slots[0].words.fill(0);
	draw();require(f.hiddenEmitters.empty(),"changed producer emitted the old door from an inactive replacement slot");
	room->maps[2*cell]=0;draw();require(f.hiddenEmitters.size()==2,"restored exact producer missed warm emitter cache boundary");
	a.normalIgnoreTileTransform=true;draw();
	require(f.hiddenEmitters.size()==2 && f.hiddenEmitters[0].normal[0]>0 && f.hiddenEmitters[0].normal[1]>0,
		"offscreen current authored normal policy failed to bypass H/V");
	// Swap one canonical sample to transparent while retaining an authored
	// emission entry on it. This is a distinct uploaded and certified asset.
	room->graphics[0]&=0xbf;uint8_t ink[64];std::fill_n(ink,64,1);ink[1]=0;
	const RemasterTileContentId masked{S9xRemasterHashTile(4,ink),1,4};
	room->profile.assets[masked]=a;room->profile.assets[masked].tileId=masked;m->producerHashes[cell]=masked.hash;
	draw();require(f.hiddenEmitters.size()==1 && f.hiddenEmitters[0].z==32*f.lightingCoordinateScale/255.f,
		"transparent current opening emitted offscreen");
	setenv("S9X_REMASTER_DISABLE_STATIC_CPU_CACHE","1",1);draw();unsetenv("S9X_REMASTER_DISABLE_STATIC_CPU_CACHE");
	require(f.hiddenEmitters.size()==1 && f.hiddenEmitters[0].z==32*f.lightingCoordinateScale/255.f,
		"cold emitter path disagreed after graphics upload");
}

int main(int argc,char **argv) try {
	captureActorLifetime();
	residentProfilePublication();
	S9xRemasterSetLiveFramesEnabled(true);
	if(argc==2) {
		const std::string mode=argv[1];
		if(mode=="normal")normalPolicy();else if(mode=="admission")handlerAdmission();else if(mode=="collision")settledCollisionOnly();
		else if(mode=="sub-observation")subscreenDoorObservation();else if(mode=="door-emitter")offscreenDoorRegions();else require(false,"unexpected test mode");
		return 0;
	}
	settledCollisionOnly();
	delayedUpload();
	parkedStockSplit();
	structuralLifetime();
	currentOffscreenEmitter();
	subscreenDoorObservation();
	offscreenDoorRegions();
	S9xRemasterInvalidateDungeonContinuity();
	setenv("S9X_REMASTER_STATIC_ROOM","0",1);
	auto room=std::make_unique<Room>();
	S9xRemasterSetProfile(room->profile);room->render();
	auto &s=S9xRemasterState();
	room->markSamples();room->render();room->verifySamples();
	const auto epoch=s.runtimeDungeonHeightEpoch;
	for(int phase:{32,31,16,1,0}) {
		room->context.submodule=phase?23:5;room->context.savedModule=5;room->context.constructionPhase=phase;
		room->render();room->verifySamples();
		require(s.runtimeDungeonHeightEpoch==epoch && !S9xRemasterDungeonCacheStages().solves,"unchanged handler frame rebuilt solve");
		require(s.runtimeDungeonHeightMap.planeOffsets[1][Room::cell]==255,"unknown plane lost during handler");
	}
	room->context.submodule=0;room->render();room->verifySamples();
	require(s.runtimeDungeonHeightEpoch==epoch,"return to gameplay rebuilt unchanged geometry");
	room->context.submodule=23;room->context.constructionPhase=12;room->context.savedModule=5;
	room->priority=1;room->render();
	for(const auto *pixels:{&room->output.mainPixels,&room->output.subPixels})for(const auto &px:*pixels) {
		const auto &i=room->output.tileInstances.at(px.instanceId-1);
		require(!i.heightOffset && !i.hasPlacementHeight,"same hash with wrong PPU priority borrowed placement");
	}
	room->priority=0;room->render();room->verifySamples();
	const int feet=12*64+11;
	// Inject independently chosen actor-plane bases into the test's resident
	// support fixture, not into the mutable appearance map or visible max.
	auto support=std::make_unique<RemasterDungeonRoomStructure>(*s.dungeonStructure);
	support->actor.floor[0][feet]={24,0,RemasterDungeonDatumStatus::Solved};
	support->actor.floor[1][feet]={-8,0,RemasterDungeonDatumStatus::Solved};
	s.dungeonStructure=std::move(support);
	room->actor=true;
	for(unsigned plane:{0u,1u}) {
		room->context.linkPlane=plane;room->render();
		const auto &i=room->output.tileInstances.at(room->output.mainPixels[0].instanceId-1);
		require(i.source==RemasterSourceType::Object && i.heightOffset==(plane?-8:24),"Link did not use actual handler gameplay plane");
	}
	for(auto missing:{RemasterDungeonDatumStatus::Unknown,RemasterDungeonDatumStatus::Conflict,RemasterDungeonDatumStatus::NonGeometric}) {
		auto support=std::make_unique<RemasterDungeonRoomStructure>(*s.dungeonStructure);
		// Deliberately inconsistent numeric payload exercises the status gate.
		support->actor.floor[1][feet]={-8,0,missing};s.dungeonStructure=std::move(support);
		room->render();
		const auto &i=room->output.tileInstances.at(room->output.mainPixels[0].instanceId-1);
		require(i.source==RemasterSourceType::Object && i.heightOffset==0 && !S9xRemasterDungeonCacheStages().solves,
			"Link used unsupported negative datum or re-solved structure on its live plane");
	}
	room->context.linkPlane=0;room->actor=false;
	// Both novel and previously seen connectivity preserve the same structure.
	room->collision[Room::cell+2]=1;room->render();
	require(!S9xRemasterDungeonCacheStages().solves && s.runtimeDungeonHeightEpoch==epoch,"first-seen connectivity solved structure");
	room->collision[Room::cell+2]=0;room->render();
	require(!S9xRemasterDungeonCacheStages().solves && !S9xRemasterDungeonCacheStages().classifications &&
		S9xRemasterDungeonCacheStages().restores==0,"restoring connectivity touched structural state");
	room->collision[Room::cell]=1;room->render();
	require(!S9xRemasterDungeonCacheStages().solves,"handler topology changed structural datums");
	room->context.replacementEvidence.slots[0].state=1;room->render();
	require(S9xRemasterDungeonCacheStages().classifications>0 && !S9xRemasterDungeonCacheStages().solves,"handler did not isolate changed replacement input");
	room->context.constructedMaps=nullptr;room->render();
	require(!S9xRemasterDungeonCacheStages().solves,"incomplete handler constructed a solve");
	room->context.constructedMaps=room->maps.data();room->context.savedModule=9;room->render();
	require(!S9xRemasterDungeonCacheStages().solves,"unsupported pressure-plate return published");
	// Independently change ink without changing coverage, geometry or any
	// prospective replacement address. Then change coverage at the same word.
	S9xRemasterInvalidateDungeonContinuity();
	room=std::make_unique<Room>();
	for(auto &slot:room->context.replacementEvidence.slots)slot.words.fill(1);
	uint8_t ink[64];std::fill_n(ink,64,3);
	const auto next=RemasterTileContentId{S9xRemasterHashTile(4,ink),1,4};
	// Distinct default authored identities can only match if both declarations
	// were already present; publish the complete test profile before the proof.
	auto p=room->profile;p.assets[next]=p.assets.at(room->id);p.assets[next].tileId=next;
	p.assetGroups["dungeon_floor"].tileIds.push_back(next);
	S9xRemasterSetProfile(std::move(p));room->render();
	room->context.submodule=23;room->context.savedModule=5;room->context.constructionPhase=32;
	for(int y=0;y<8;y++)room->graphics[y*2+1]=255;
	room->id=next;room->render();
	require(!S9xRemasterDungeonCacheStages().solves && !S9xRemasterDungeonCacheStages().classifications &&
		s.runtimeDungeonHeightMap.producerHashes[Room::cell]==next.hash,"equal-coverage artwork did not refresh its producer locally");
	room->graphics[0]=room->graphics[1]=0;room->render();
	require(!S9xRemasterDungeonCacheStages().solves && S9xRemasterDungeonCacheStages().classifications,"changed opacity rebuilt structure or failed to refresh");
	// With static projection on, local ink must publish against the new producer.
	unsetenv("S9X_REMASTER_STATIC_ROOM");
	S9xRemasterInvalidateDungeonContinuity();
	room=std::make_unique<Room>();
	auto staticProfile=room->profile;staticProfile.assets[next]=staticProfile.assets.at(room->id);
	staticProfile.assets[next].tileId=next;staticProfile.assetGroups["dungeon_floor"].tileIds.push_back(next);
	for(auto &slot:room->context.replacementEvidence.slots)slot.words.fill(1);
	S9xRemasterSetProfile(std::move(staticProfile));room->render();
	const auto scene=s.staticRoomScene;
	require(scene && scene->valid,"static scene was not prepared");
	room->context.submodule=23;room->context.savedModule=5;room->context.constructionPhase=32;
	for(int y=0;y<8;y++)room->graphics[y*2+1]=255;
	room->id=next;room->render();
	require(s.staticRoomScene==scene && !S9xRemasterDungeonCacheStages().solves && !S9xRemasterDungeonCacheStages().classifications,
		"exact equivalent ink disturbed static geometry");
	for(const auto *pixels:{&room->output.mainPixels,&room->output.subPixels})for(const auto &px:*pixels) {
		const auto &i=room->output.tileInstances.at(px.instanceId-1);
		const auto *asset=S9xRemasterFrameMetadataForTile(room->output,i.tileId);
		const auto g=asset?S9xRemasterResolveFrameGeometry(*asset,room->output,px.instanceId-1):RemasterFrameAssetMetadata{};
		require(i.tileId==next && g.hasHeight && g.height[px.tilePixel]==0,
			"static projection lost current identity or authored zero");
	}
	normalPolicy();handlerAdmission();
	std::cout<<"PASS EndFrame pressure plate and shutter geometry, exact dependencies, flipped normal parity, and fail-closed admission\n";
} catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
