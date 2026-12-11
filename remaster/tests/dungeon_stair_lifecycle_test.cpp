// Fixture-free production EndFrame path. Independently authored ink and actor
// landings; no ROM, capture, room-coordinate workaround or pre-baked pixels.
#define ALTTP_TEST_CACHE_STAGES
#include "../runtime/remaster.h"
#include "../runtime/lighting_field_cache.h"
#include <iostream>
#include <stdexcept>

uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;

static void require(bool ok,const char *message) {if(!ok)throw std::runtime_error(message);}

struct Room {
	static constexpr int cell=650, other=cell+1;
	static constexpr unsigned width=16, height=8, count=width*height;
	static constexpr uint16_t flip=0xc000;
	RemasterDungeonFloorContext c;
	RemasterProfile profile;
	std::array<uint8_t,16384> maps{};
	std::array<uint8_t,8192> collision{};
	std::array<uint8_t,65536> graphics{};
	std::array<uint8_t,12876> templates{};
	std::array<RemasterTileContentId,3> ids;
	RemasterFrame frame;
	RemasterLightingFieldCache fields;
	bool scene=true,actor=true;
	int x1=80;
	Room() {
		collision.fill(1);templates.fill(255);
		for(int p:{0,1})for(int y=9;y<26;y++)for(int x=9;x<17;x++)collision[p*4096+y*64+x]=0;
		c.verifiedAlttpRom=c.indoors=true;c.romIdentity=123;c.roomIndex=4;c.previousRoomIndex=5;
		c.backgroundScrollX=c.backgroundScrollY=80;c.linkX=80;c.linkY=60;
		c.roomSeed={80,80,0};c.constructedMaps=maps.data();c.collisionAttributes=collision.data();
		c.graphics=graphics.data();c.dungeonTemplateData=templates.data();c.attributeConstructionState=5;
		c.ingress.available=true;c.replacementEvidence.available=true;c.replacementEvidence.room=c.roomIndex;
		c.ppuMapBase={0x4000,0x5000};c.ppuMapSize={3,3};c.roomRasterAttested=c.roomRasterAligned=true;
		for(auto &s:c.replacementEvidence.slots)s.words.fill(0x3ff);
		profile.upperFloorHeight=24;
		for(unsigned n=0;n<ids.size();++n) {
			const unsigned val=n+1;
			uint8_t ink[64];std::fill_n(ink,64,val);ids[n]={S9xRemasterHashTile(4,ink),1,4};
			for(unsigned y=0;y<8;++y){graphics[32*n+2*y]=val&1?255:0;graphics[32*n+2*y+1]=val&2?255:0;}
			auto &a=profile.assets[ids[n]];a.tileId=ids[n];a.tileRole=RemasterTileRole::Floor;
			profile.assetGroups["dungeon_floor"].tileIds.push_back(ids[n]);
			a.hasHeight=a.hasNormals=true;a.hasOcclusion=n!=2;a.normalIgnoreTileTransform=n==1;
			for(unsigned k=0;k<64;++k) {
				a.height[k]=n?int(k%8)-3+int(n):0;a.occlusion[k]=k%2?0:255;
				a.normalXyz[3*k]=192;a.normalXyz[3*k+1]=160;a.normalXyz[3*k+2]=240;
			}
		}
		for(int bg:{0,1})for(int i:{cell,other})wram(bg,i,flip),upload(bg,i,flip);
	}
	void wram(int bg,int i,uint16_t w) {auto *p=maps.data()+(bg?0:8192)+2*i;p[0]=w;p[1]=w>>8;}
	uint8_t *ppu(int bg,int i) {
		const unsigned x=i%64,y=i/64;
		return graphics.data()+2*(c.ppuMapBase[bg]+1024*(2*(y/32)+x/32)+32*(y%32)+x%32);
	}
	void upload(int bg,int i,uint16_t w) {auto *p=ppu(bg,i);p[0]=w;p[1]=w>>8;}
	void render() {
		auto &s=S9xRemasterState();S9xRemasterDungeonCacheStages()={};
		S9xRemasterBeginFrame(count,width,width,height);
		for(int bg:{0,1}) {
			std::map<int,uint32_t> draws;
			for(unsigned n=0;n<count;++n) {
				const unsigned x=(bg?80:x1)+n%width,y=80+n/width,i=y/8*64+x/8;
				const auto *w=ppu(bg,i);
				auto it=draws.find(i);
				if(it==draws.end()) {
					RemasterFrameTileInstance t;t.source=RemasterSourceType::Background;t.sourceIndex=bg;
					t.tileNumber=w[0];t.palette=(w[1]>>2)&7;t.ppuPriority=(w[1]>>5)&1;t.hFlip=w[1]&0x40;t.vFlip=w[1]&0x80;
					t.tileId=ids.at(t.tileNumber);s.tileInstances.push_back(t);it=draws.emplace(i,s.tileInstances.size()).first;
				}
				const auto &t=s.tileInstances[it->second-1];
				(bg?s.mainOwners:s.subOwners)[n]=0x02000000|(bg<<16);
				(bg?s.mainInstanceIds:s.subInstanceIds)[n]=it->second;
				(bg?s.mainTilePixels:s.subTilePixels)[n]=(t.vFlip?7-y%8:y%8)*8+(t.hFlip?7-x%8:x%8);
			}
		}
		if(actor) {
			RemasterFrameTileInstance t;t.source=RemasterSourceType::Object;t.sourceIndex=56;t.vramAddress=0x8000;
			s.tileInstances.push_back(t);s.mainOwners[0]=0x03380000;s.mainInstanceIds[0]=s.tileInstances.size();s.mainTilePixels[0]=0;
		}
		if(scene) {
			s.sceneRgb.assign(count,0);s.scenePixels.resize(count);
			for(size_t n=0;n<count;n++)s.scenePixels[n]={s.mainOwners[n],s.mainInstanceIds[n],s.mainTilePixels[n]};
		}
		const uint16_t rgb[count]{};
		const std::array<int,4> sx={x1,80,0,0},sy={80,80,0,0};
		RemasterAreaContext area;area.id=c.roomIndex;
		S9xRemasterEndFrame(rgb,width,width,height,&frame,&c,nullptr,&area,0,nullptr,
			c.roomRasterAligned?&sx:nullptr,c.roomRasterAligned?&sy:nullptr,nullptr,nullptr,nullptr,nullptr,0,nullptr,c.roomRasterAligned);
		fields.update(frame,scene);
	}
	void channels(int art,bool permit=true) const {
		RemasterFrameChannelResolver resolver(frame);
		for(auto *r:{&frame.mainPixels,&frame.subPixels,&frame.scenePixels})for(size_t n=0;n<r->size();++n) {
			const auto &px=(*r)[n];const auto &i=frame.tileInstances.at(px.instanceId-1);
			if(i.source==RemasterSourceType::Object)continue;
			const auto &g=resolver.effective.at(px.instanceId-1);
			if(!permit) {
				require(S9xRemasterInstanceGeometryUnresolved(i) && i.heightOffset==0 && !i.visualClaim.published &&
					!g.hasHeight && !g.hasNormals && !g.hasOcclusion,"unaligned BG borrowed channels or a room datum");
				continue;
			}
			const int source=n%width<8?art:0;
			const unsigned k=8*(7-n/width)+7-(n%8);
			if(!(i.tileId==ids[source] && i.hFlip && i.vFlip && px.tilePixel==k && g.hasHeight)) {
				std::cerr<<"handler="<<int(c.submodule)<<" phase="<<int(c.constructionPhase)<<" screen="<<n%width<<','<<n/width
					<<" BG="<<int(i.sourceIndex+1)<<" occurrence="<<int(i.geometryStatus)<<" hasHeight="<<g.hasHeight<<'\n';
				require(false,"current PPU owner lost geometry");
			}
			const int signedHeight=source?int(k%8)-3+source:0;
			require(g.height[k]==signedHeight && g.hasNormals && g.normalIgnoreTileTransform==(source==1) &&
				g.normalXyz[3*k]==192 && g.normalXyz[3*k+1]==160 && g.normalXyz[3*k+2]==240 &&
				g.hasOcclusion==(source!=2) && (!g.hasOcclusion || g.occlusion[k]==(k%2?0:255)),
				"current PPU tile did not preserve signed/zero/absent authored channels");
			if((scene && r==&frame.scenePixels) || (!scene && r==&frame.mainPixels))
				require(fields.height[2*n]==S9xRemasterSignedHeightField(i.heightOffset,signedHeight) &&
					fields.height[2*n+1]==1 && fields.authoredNormals[n] &&
					(source==1?fields.surface[4*n+1]>0:fields.surface[4*n+1]<0) &&
					(source==1?fields.surface[4*n+2]>0:fields.surface[4*n+2]<0),
					"authored height and H/V normal policy did not reach final CPU lighting fields");
		}
	}
	void link(int expected) const {
		const auto &i=frame.tileInstances.at(frame.mainPixels[0].instanceId-1);
		require(i.source==RemasterSourceType::Object && i.heightOffset==expected,"Link did not use live plane/ramp progress");
	}
};

static void sequence(int handler,bool reverse,bool scene) {
	S9xRemasterInvalidateDungeonContinuity();
	auto r=std::make_unique<Room>();r->scene=scene;
	r->c.linkPlane=reverse;
	S9xRemasterSetProfile(r->profile);r->render();
	auto &s=S9xRemasterState();require(s.dungeonStructure && S9xRemasterDungeonCacheStages().solves,"initial EndFrame solve missing");
	// Independently chosen certified landing bases on both game planes. This
	// controls actor evidence only; projected walls/backgrounds are untouched.
	auto support=std::make_unique<RemasterDungeonRoomStructure>(*s.dungeonStructure);
	const bool northHigh=handler==8;
	const int north=15*64+11,south=20*64+11,standing=10*64+11;
	for(int col:{0,1}) {
		support->actor.floor[northHigh?0:1][north+col]={northHigh?24:-8,11,RemasterDungeonDatumStatus::Solved};
		support->actor.floor[northHigh?1:0][south+col]={northHigh?-8:24,12,RemasterDungeonDatumStatus::Solved};
	}
	support->actor.floor[0][standing]={24,11,RemasterDungeonDatumStatus::Solved};
	support->actor.floor[1][standing]={-8,12,RemasterDungeonDatumStatus::Solved};
	s.dungeonStructure=std::move(support);
	auto structure=s.dungeonStructure.get();const auto epoch=s.runtimeDungeonHeightEpoch;
	const auto frozen=std::make_unique<RemasterDungeonRoomStructure>(*structure);
	const auto live=[&] {
		r->render();require(s.dungeonStructure.get()==structure && s.runtimeDungeonHeightEpoch==epoch &&
			!S9xRemasterDungeonCacheStages().solves && s.dungeonStructure->cells==frozen->cells,"stair disturbed immutable room inventory");
	};
	r->c.stairCount=1;r->c.stairs[0]={10,16,0,0,northHigh,true};
	live();r->channels(0);r->link(reverse?-8:24);
	r->c.submodule=handler;r->c.ingress={};
	r->c.roomRasterAligned=S9xRemasterDungeonRoomRasterPhase(7,handler,0,0,0);
	live();r->channels(0);r->link(reverse?-8:24);
	// Async DMA: WRAM writes ahead of the PPU. Only the actual raster can
	// select (different) local height, normal transform and mask bytes.
	for(int bg:{0,1})r->wram(bg,Room::cell,Room::flip|0x2001);
	r->c.constructionPhase=1;r->c.linkPlane=!reverse;
	r->c.linkY=16*8-20+(northHigh==reverse?24:8);
	live();r->channels(0);r->link(reverse?0:16);
	const auto &evidence=s.completedDungeonEvidence;
	require(evidence && evidence->context.submodule==handler && evidence->context.constructionPhase==1 &&
		evidence->context.linkY==r->c.linkY && evidence->context.linkPlane==r->c.linkPlane,
		"BG presentation normalization escaped into raw capture evidence");
	for(int bg:{0,1})r->upload(bg,Room::cell,Room::flip|0x2001);
	r->c.linkY=16*8-20+(northHigh==reverse?8:24);
	live();r->channels(1);r->link(reverse?16:0);
	for(int bg:{0,1})r->upload(bg,Room::cell,Room::flip|2);
	live();r->channels(2);
	// Same registers and inventories, but unequal observed scroll. A far edge
	// also stays unproved even when its hash happens to repeat in the room.
	r->x1=81;r->c.roomRasterAligned=false;
	live();r->channels(2,false);
	r->x1=80;r->c.roomRasterAligned=true;r->c.submodule=r->c.constructionPhase=0;
	r->c.ingress.available=true;r->c.linkY=60;
	live();r->channels(2);r->link(reverse?24:-8);

	// Actor support guards remain active: an invalid status cannot resurrect
	// the old base from the numeric payload on a real plane overlap.
	support=std::make_unique<RemasterDungeonRoomStructure>(*s.dungeonStructure);
	support->actor.floor[r->c.linkPlane][standing].status=RemasterDungeonDatumStatus::Conflict;
	s.dungeonStructure=std::move(support);structure=s.dungeonStructure.get();
	live();r->link(0);
}

static void contextBinding() {
	S9xRemasterInvalidateDungeonContinuity();auto r=std::make_unique<Room>();r->actor=false;
	auto &contexts=r->profile.tileContexts[r->ids[0]];
	contexts["Placed"].hasHeight=true;contexts["Placed"].height.fill(-4);
	contexts["Unbound"].hasHeight=true;contexts["Unbound"].height.fill(99);
	r->profile.contextBindings[{r->c.roomIndex,10,10,1}]={r->ids[0],"Placed"};
	S9xRemasterSetProfile(r->profile);
	for(int handler:{0,8,16,0}) {
		r->c.submodule=handler;r->c.constructionPhase=handler?1:0;r->c.ingress.available=!handler;
		r->render();RemasterFrameChannelResolver resolver(r->frame);
		for(auto *raster:{&r->frame.mainPixels,&r->frame.subPixels,&r->frame.scenePixels})for(unsigned n=0;n<raster->size();++n) {
			const auto &p=(*raster)[n];const auto &i=r->frame.tileInstances.at(p.instanceId-1);const auto &g=resolver.effective.at(p.instanceId-1);
			require(g.hasHeight && g.height[p.tilePixel]==(i.sourceIndex && n%Room::width<8?-4:0),
				"attested stationary placement lost its bound context or leaked to a repeated tile");
		}
	}
}

static void admission() {
	for(int handler:{8,16}) {
		require(S9xRemasterDungeonRoomRasterPhase(7,handler,0,0,0) && S9xRemasterDungeonRoomRasterPhase(7,handler,1,0,0) &&
			!S9xRemasterDungeonRoomRasterPhase(7,handler,2,0,0) && !S9xRemasterDungeonRoomRasterPhase(7,handler,0,0,1),"invalid stair raster phase");
		for(int fault=0;fault<10;++fault) {
			S9xRemasterInvalidateDungeonContinuity();auto r=std::make_unique<Room>();
			S9xRemasterSetProfile(r->profile);r->render();
			auto &s=S9xRemasterState();require(bool(s.dungeonStructure),"initial negative fixture structure missing");
			r->c.submodule=handler;
			switch(fault) {
				case 0:r->c.submodule=2;r->c.constructionPhase=1;break; // true room-loader, incomplete
				case 1:r->c.roomIndex++;break;
				case 2:r->c.romIdentity++;break;
				case 3:r->c.roomSeed.x++;break;
				case 4:S9xRemasterInvalidateDungeonContinuity();break;
				case 5:r->profile.upperFloorHeight=32;S9xRemasterSetProfile(r->profile);break;
				case 6:r->c.constructedMaps=nullptr;break;
				case 7:r->c.ingress.slots[0]++;break;
				case 8:r->c.structuralStairsAttested=true;r->c.stairCount=1;break;
				case 9:r->c.roomTransitionFlags=1;break;
			}
			r->c.roomRasterAligned=S9xRemasterDungeonRoomRasterPhase(r->c.module,r->c.submodule,r->c.constructionPhase,0,r->c.roomTransitionFlags);
			r->render();require(!s.dungeonStructure,"reused revoked structural certificate during handler");
		}
	}
}

int main() try {
	S9xRemasterSetLiveFramesEnabled(true);
	for(bool reference:{false,true}) {
		if(reference)setenv("S9X_REMASTER_REFERENCE_RESIDENT_PROJECTION","1",1);
		for(int handler:{8,16})for(bool reverse:{false,true})for(bool scene:{false,true})sequence(handler,reverse,scene);
		contextBinding();
	}
	admission();
	std::cout<<"PASS EndFrame 8/16 both directions, immutable BG/planes, live actors, current PPU channels, delayed DMA, unaligned raster and certificate negatives\n";
} catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
