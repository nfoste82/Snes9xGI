// Continuous actor support across both intra-room stair orientations/planes.
#include "../runtime/remaster.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <stdexcept>

uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;

static void checkEndFrameLanding()
{
	// Three authored 8px wall faces separate two solved floor components on
	// the same plane. No height-map values are injected into the live consumer.
	auto maps=std::make_unique<std::array<uint8_t,16384>>();
	auto gfx=std::make_unique<std::array<uint8_t,65536>>();
	auto attr=std::make_unique<std::array<uint8_t,8192>>();attr->fill(1);
	uint8_t pixels[64]={};
	const RemasterTileContentId floor={S9xRemasterHashTile(4,pixels),1,4};
	std::fill_n(pixels,64,1);
	const RemasterTileContentId wall={S9xRemasterHashTile(4,pixels),1,4};
	RemasterProfile profile;profile.upperFloorHeight=50;
	profile.assets[floor].hasHeight=true;profile.assets[wall].hasHeight=true;
	profile.assetGroups["dungeon_floor"].tileIds.push_back(floor);
	profile.assetGroups["wall_faces"].tileIds.push_back(wall);
	for(int y=0;y<8;y++) {
		(*gfx)[32+y*2]=255;
		for(int x=0;x<8;x++)profile.assets[wall].height[y*8+x]=y;
	}
	for(int y:{12,18})for(int yy=y;yy<y+3;yy++)for(int x=8;x<18;x++)(*attr)[yy*64+x]=0;
	for(int bg=0;bg<2;bg++)for(int y=15;y<18;y++)for(int x=8;x<18;x++)(*maps)[bg*8192+(y*64+x)*2]=1;
	RemasterDungeonFloorContext c;c.verifiedAlttpRom=c.indoors=c.groundedEvidence=true;
	c.roomIndex=7;c.romIdentity=123;c.linkX=80;c.stairCount=1;c.stairs[0].x=10;c.stairs[0].y=14;
	c.constructedMaps=maps->data();c.graphics=gfx->data();c.collisionAttributes=attr->data();
	S9xRemasterSetProfile(profile);S9xRemasterSetLiveFramesEnabled(true);
	auto &s=S9xRemasterState();uint16_t screen[64]={};
	auto require=[](bool ok,const char *message) { if(!ok)throw std::runtime_error(message); };
	// The final handler and first settled frame have the same solved high
	// landing. Check both paths and a subsequent warm frame without moving BGs.
	auto actors=[&](int submodule,int linkY,int expectedBase,bool ambiguous) {
		c.submodule=submodule;c.linkY=linkY;c.backgroundScrollX=80;c.backgroundScrollY=152;
		S9xRemasterBeginFrame(64,8,8,8);
		auto obj=[&](int slot,int vram,int offset) {
			RemasterFrameTileInstance t;t.source=RemasterSourceType::Object;t.sourceIndex=slot;
			t.vramAddress=vram;t.heightOffset=offset;t.hFlip=t.vFlip=true;
			s.tileInstances.push_back(t);
		};
		obj(58,0x8000,0); // dedicated Link DMA body
		obj(67,0x9000,3); // sub-only attachment has its own local offset
		obj(22,0x9000,-2); // scene-only independent grounded actor
		obj(23,0x9000,4); // overlapping stock-only actor is not the physical owner
		if(ambiguous)obj(100,0x8000,0); // conflicting DMA claim, neither block attested
		s.sceneRgb.assign(64,0);
		s.scenePixels.assign(64,{S9xRemasterOwner(RemasterSourceType::Backdrop,0,0),0,0});
		const auto owner=S9xRemasterOwner(RemasterSourceType::Object,0,0);
		s.scenePixels[9]={owner,3,62};
		if(!ambiguous)s.scenePixels[0]={owner,1,63};
		s.mainOwners[9]=s.subOwners[0]=owner;
		s.mainInstanceIds[9]=4;s.mainTilePixels[9]=62;
		s.subInstanceIds[0]=2;s.subTilePixels[0]=63;
		RemasterFrame packet;S9xRemasterEndFrame(screen,8,8,8,&packet,&c);
		require(s.runtimeDungeonHeightValid && s.runtimeDungeonHeightMap.planeOffsets[0][19*64+10]==24 &&
			s.runtimeDungeonHeightMap.planeOffsets[0][13*64+10]==0,"independent high/low landing solve changed");
		require(packet.tileInstances.size()>=(ambiguous?5:4) && packet.mainPixels[9].instanceId==4 &&
			packet.subPixels[0].instanceId==2 && packet.scenePixels.size()==64 &&
			packet.scenePixels[9].instanceId==3,"EndFrame must preserve split stock/sub/scene actor ownership");
		const int bases[]={expectedBase,3+expectedBase,22,4,0};
		for(int n=0;n<(ambiguous?5:4);++n) {
			const auto &part=packet.tileInstances[n];
			if(part.heightOffset!=bases[n]) {
				std::cerr<<"submodule="<<submodule<<" static="<<S9xRemasterStaticRoomEnabled()<<" slot="
					<<unsigned(part.sourceIndex)<<" got="<<part.heightOffset<<" expected="<<bases[n]<<'\n';
				require(false,"EndFrame actor datum differs from solved landing");
			}
		}
	};
	for(const char *staticSetting:{"0","1"}) {
		setenv("S9X_REMASTER_STATIC_ROOM",staticSetting,1);
		s.staticRoomScene.reset();
		actors(16,18*8,24,false);
		require(!s.staticRoomScene || !s.staticRoomScene->valid,"active stair handler must use dynamic projection");
		actors(0,18*8,24,false);
		require(bool(s.staticRoomScene && s.staticRoomScene->valid)==S9xRemasterStaticRoomEnabled(),"static-room branch not exercised");
		actors(0,18*8+1,24,false);
		actors(0,18*8,0,true);
		actors(0,13*8-20,0,false); // solved zero, not a cached 24
	}
	std::cout<<"EndFrame handler16 and static cold/warm landing actor parity PASS\n";
}

int main() try
{
	for (bool highNorth : {false, true}) for (bool changesPlane : {false, true})
		for (int plane : {0, 1}) for (int block : {56, 100})
	{
		RemasterDungeonFloorContext c;
		c.verifiedAlttpRom = c.indoors = true;
		c.roomIndex = 7; c.linkPlane = plane;
		c.stairCount = 1;
		c.stairs[0] = {10, 12, 0, 0, highNorth, changesPlane};
		c.linkX = 11 * 8; // foot center inside the two-column stair corridor
		auto map = std::make_unique<RemasterDungeonHeightMap>();
		map->roomIndex = 7; map->hasPlaneOffsets = true;
		map->offsets.fill(91);
		map->planeOffsets[0].fill(17); map->planeOffsets[1].fill(23);
		const int north = 11 * 64 + 11, south = 16 * 64 + 11;
		const int np = changesPlane ? (highNorth ? 0 : 1) : plane;
		const int sp = changesPlane ? (highNorth ? 1 : 0) : plane;
		const int a = highNorth ? 48 : -16, b = highNorth ? -16 : 48;
		for (int dx : {0, 1}) {
			map->planeOffsets[np][north + dx] = a;
			map->planeOffsets[sp][south + dx] = b;
		}
		// Ascending/descending, every pixel, with either collision plane selected.
		for (int direction : {-1, 1}) for (int step = 0; step <= 32; step++)
		{
			const int progress = direction > 0 ? step : 32 - step;
			c.linkY = 12 * 8 + progress - 20;
			c.submodule = highNorth ? 8 : 16;
			const int expected = (a * (32 - progress) + b * progress) / 32;
			assert(S9xRemasterLinkFloorHeight(c, *map) == expected);
			RemasterFrame f;
			f.width = f.height = 1;
			f.mainPixels.resize(1); f.subPixels.resize(1);
			for (int n = 0; n < 12; n++) {
				RemasterFrameTileInstance part;
				part.source = RemasterSourceType::Object; part.sourceIndex = block + n;
				part.vramAddress = n ? 0x9000 : 0x8000;
				part.heightOffset = n - 3;
				part.hasPlacementHeight = true; part.placementHeight.fill(n + 1);
				f.tileInstances.push_back(part);
			}
			f.subPixels[0].instanceId = 12; // sub-only equipment also inherits
			S9xRemasterApplyDungeonHeightMap(f, c, *map);
			for (int n = 0; n < 12; n++) {
				assert(f.tileInstances[n].heightOffset == n - 3 + expected);
				assert(f.tileInstances[n].placementHeight[0] == n + 1);
			}
			S9xRemasterApplyDungeonHeightMap(f, c, *map, nullptr, nullptr, 0);
			assert(f.tileInstances[0].heightOffset == expected - 3);
		}
		c.linkY = 12 * 8 + 16 - 20;
		const int ordinary = plane ? 23 : 17;
		// Settled approach and dialog use the same spatial height, without history.
		c.submodule = 0; assert(S9xRemasterLinkFloorHeight(c, *map) == 16);
		c.module = 14; c.savedModule = 7; c.submodule = 2;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 16);
		c.savedModule = 9; assert(S9xRemasterLinkFloorHeight(c, *map) == ordinary);
		c.module = 7; c.submodule = 0;
		// Missing/conflicting landings, unverified ROM, other transitions and
		// legacy maps retain their existing support rather than inventing ramps.
		map->planeOffsets[np][north] = 255;
		assert(S9xRemasterLinkFloorHeight(c, *map) == ordinary);
		map->planeOffsets[np][north] = a + 1;
		assert(S9xRemasterLinkFloorHeight(c, *map) == ordinary);
		map->planeOffsets[np][north] = a;
		// Non-integral rises round in the existing signed placement units.
		for (int dx : {0, 1}) map->planeOffsets[sp][south + dx] = b + 1;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 17);
		for (int dx : {0, 1}) map->planeOffsets[sp][south + dx] = b;
		// A second overlapping stair with incompatible landing support is not
		// resolved by record order.
		c.stairCount = 2; c.stairs[1] = c.stairs[0]; c.stairs[1].y++;
		assert(S9xRemasterLinkFloorHeight(c, *map) == ordinary);
		c.stairCount = 1;
		c.verifiedAlttpRom = false;
		assert(S9xRemasterLinkFloorHeight(c, *map) == ordinary);
		c.verifiedAlttpRom = true; c.submodule = 2;
		assert(S9xRemasterLinkFloorHeight(c, *map) == ordinary);
		c.submodule = 0; map->hasPlaneOffsets = false;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 91);
		map->hasPlaneOffsets = true;
		// Outside the corridor, including adjacent underpasses, never interpolate.
		c.linkX -= 16;
		assert(S9xRemasterLinkFloorHeight(c, *map) == ordinary);
		c.linkX += 16; c.linkY = 12 * 8 - 1 - 20;
		assert(S9xRemasterLinkFloorHeight(c, *map) == map->planeOffsets[plane][north + 1]);
		c.linkY = 12 * 8 + 33 - 20;
		assert(S9xRemasterLinkFloorHeight(c, *map) == map->planeOffsets[plane][south + 1]);
		map->roomIndex = 8;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
	}
	// The ROM can keep the old collision plane for several frames after the
	// foot anchor leaves the 32px tread. Only the adjoining, solved landing
	// in the active handler's corridor may bridge that delayed switch.
	for (bool highNorth : {false, true}) for (bool northEnd : {false, true}) {
		RemasterDungeonFloorContext c;
		c.verifiedAlttpRom = c.indoors = true;
		c.roomIndex = 7; c.stairCount = 1;
		c.stairs[0] = {10, 12, 0, 0, highNorth, true};
		const int handler = highNorth ? 8 : 16;
		c.submodule = handler;
		auto map = std::make_unique<RemasterDungeonHeightMap>();
		map->roomIndex = c.roomIndex; map->hasPlaneOffsets = true;
		for (auto &plane : map->planeOffsets) plane.fill(255);
		std::array<uint8_t, 8192> collision;
		collision.fill(0x1c);
		c.collisionAttributes = collision.data();
		const int np = highNorth ? 0 : 1, sp = 1 - np;
		const int north = 11 * 64 + 11, south = 16 * 64 + 11;
		const int a = highNorth ? 24 : 0, b = highNorth ? 0 : 24;
		for (int dx : {0, 1}) {
			map->planeOffsets[np][north + dx] = a;
			map->planeOffsets[sp][south + dx] = b;
			collision[np * 4096 + north + dx] = collision[sp * 4096 + south + dx] = 0;
		}
		const int landingPlane = northEnd ? np : sp;
		const int cell = northEnd ? north : south;
		const int base = northEnd ? a : b;
		c.linkPlane = 1 - landingPlane;
		c.linkX = 11 * 8;
		c.linkY = cell / 64 * 8 + 3 - 20;
		assert(S9xRemasterLinkFloorHeight(c, *map) == base);
		RemasterFrame f;
		f.width = f.height = 1;
		f.mainPixels.resize(1);
		RemasterFrameTileInstance link;
		link.source = RemasterSourceType::Object; link.sourceIndex = 100; link.vramAddress = 0x8000;
		link.heightOffset = 3;
		f.tileInstances.push_back(link);
		S9xRemasterApplyDungeonHeightMap(f, c, *map);
		assert(f.tileInstances.front().heightOffset == 3 + base);
		c.linkPlane = landingPlane; c.submodule = 0;
		assert(S9xRemasterLinkFloorHeight(c, *map) == base);
		c.linkPlane = 1 - landingPlane;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
		c.submodule = highNorth ? 16 : 8;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
		c.submodule = handler;
		c.linkX -= 16;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
		c.linkX += 16; c.linkY += northEnd ? -8 : 8;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
		c.linkY -= northEnd ? -8 : 8;
		map->planeOffsets[c.linkPlane][cell + 1] = 7;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 7);
		map->planeOffsets[c.linkPlane][cell + 1] = 255;
		c.stairCount = 2; c.stairs[1] = c.stairs[0];
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
		c.stairCount = 1;
		collision[landingPlane * 4096 + cell + 1] = 1;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
		collision[landingPlane * 4096 + cell + 1] = 0;
		map->planeOffsets[landingPlane][cell + 1] = base + 1;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
		map->planeOffsets[landingPlane][cell + 1] = base;
		map->planeOffsets[northEnd ? sp : np][(northEnd ? south : north) + 1] = 255;
		assert(S9xRemasterLinkFloorHeight(c, *map) == 255);
	}
	std::cout << "Link stair interpolation PASS\n";
	checkEndFrameLanding();
} catch(const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
