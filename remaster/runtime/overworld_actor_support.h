#ifndef REMASTER_OVERWORLD_ACTOR_SUPPORT_H
#define REMASTER_OVERWORLD_ACTOR_SUPPORT_H
#include "frame.h"
#include "overworld_offsets.h"
#include "tile_hash.h"

// The USA game resolves outdoor collision from the live Map16 buffer, then
// selects a Map8 member and indexes the collision LUT (Overworld_GetTileAttributeAtLocation).
struct RemasterOverworldCollision {
	const uint8_t *maps, *definitions, *attributes;
	int left, top, size;

	bool wordAt(int x, int y, uint16_t &word) const {
		const int dx = x - left, dy = y - top;
		if (dx < 0 || dy < 0 || dx >= size || dy >= size) return false;
		const int index = (dy / 16) * 64 + dx / 16;
		const unsigned tile = maps[index * 2] | unsigned(maps[index * 2 + 1]) << 8;
		if (tile >= 3752) return false;
		const auto *member = definitions + tile * 8 + 2 * (((y & 8) >> 2) | ((x & 8) >> 3));
		word = member[0] | uint16_t(member[1]) << 8;
		return true;
	}
	bool stairs(uint16_t word) const { return attributes[word & 0x1ff] == 0x22; }
};

inline bool S9xRemasterOverworldLandingHeight(const RemasterDungeonFloorContext &c,
	const RemasterProfile &profile,
	uint16_t area, uint16_t word, int x, int y, float &height)
{
	// A landing may be above/below the viewport. Decode only this live Map8
	// member from the current BG2 graphics and use its placement's geometry.
	const unsigned address = c.graphicsBase + (word & 1023) * 32;
	uint8_t indices[64];
	for (unsigned row = 0; row < 8; ++row) for (unsigned col = 0; col < 8; ++col) {
		uint8_t index = 0;
		for (unsigned bit = 0; bit < 4; ++bit)
			index |= ((c.graphics[uint16_t(address + bit / 2 * 16 + row * 2 + bit % 2)] >> (7 - col)) & 1) << bit;
		indices[row * 8 + col] = index;
	}
	RemasterFrameTileInstance instance;
	instance.source = RemasterSourceType::Background;
	instance.sourceIndex = 1;
	instance.tileId = {S9xRemasterHashTile(4, indices), 1, 4};
	instance.hFlip = (word & 0x4000) != 0;
	instance.vFlip = (word & 0x8000) != 0;
	const auto asset = profile.assets.find(instance.tileId);
	if (asset == profile.assets.end() || asset->second.tileRole != RemasterTileRole::Floor) return false;
	const unsigned pixel = (y % 8) * 8 + x % 8;
	const unsigned canonical = S9xRemasterTerrainPixel(pixel, instance.hFlip, instance.vFlip);
	if (!indices[canonical]) return false;
	const RemasterContextLocation at{area, uint16_t(x / 8), uint16_t(y / 8), 1};
	const auto saved = S9xRemasterResolveOverworldOffset(profile, at);
	instance.heightOffset = instance.savedPlacementOffset = saved.value;
	instance.savedPlacementOffsetStatus = saved.status;
	const auto terrain = profile.overworldTerrain.find(at);
	if (terrain != profile.overworldTerrain.end()) instance.terrainOffset = terrain->second;
	S9xRemasterApplyNorthWallRamp(profile, at, instance);
	const auto &metadata = asset->second;
	const RemasterGeometryLayers *local = &metadata;
	if (metadata.geometryByFlip) {
		const auto &variant = metadata.flipGeometry[S9xRemasterGeometryFlipIndex(instance.hFlip, instance.vFlip)];
		if (variant.hasHeight) local = &variant;
	}
	const auto contexts = profile.tileContexts.find(instance.tileId);
	if (contexts != profile.tileContexts.end()) {
		if (const auto *context = S9xRemasterTileContextAt(profile, instance.tileId, contexts->second, &at)) local = context;
	}
	height = float(instance.heightOffset) + (local->hasHeight ? local->height[canonical] : 0);
	if (instance.terrainOffset.hasHeight) height += instance.terrainOffset.height[pixel];
	return std::isfinite(height);
}

inline bool S9xRemasterOverworldClimbSupport(const RemasterDungeonFloorContext &c,
	const RemasterProfile &profile,
	uint16_t area, int x, int y, float &height)
{
	if (!c.overworldWram || !c.overworldRom || !c.graphics || c.submodule != 0 ||
		(c.module != 9 && c.module != 11) || c.linkZ > 0) return false;
	const auto *ram = c.overworldWram;
	if (ram[0x8a] >= 0x80 || ((ram[0x8a] & 0x40) ? 321 : 320) != area) return false;
	const auto read = [ram](unsigned at) { return int(ram[at]) | int(ram[at + 1]) << 8; };
	const int mask = read(0x70a);
	const int left = read(0x70c) * 8, top = read(0x708);
	if ((mask != 0x1f0 && mask != 0x3f0) || read(0x70e) != mask / 8 || left % 16 || top % 16) return false;
	const RemasterOverworldCollision map{ram + 0x2000, c.overworldRom + 0x78000,
		c.overworldRom + 0x71459, left, top, mask + 16};
	uint16_t word;
	if (!map.wordAt(x, y, word) || !map.stairs(word)) return false;

	// Follow the contiguous stair column to both adjacent floors. Interpolate
	// from the last north floor pixel to the first south floor pixel, independent
	// of direction or prior frames. Collision proves traversal; floors supply Z.
	int north = (y & ~7) - 1, south = (y & ~7) + 8;
	uint16_t northWord, southWord;
	do {
		if (!map.wordAt(x, north, northWord)) return false;
		if (!map.stairs(northWord)) break;
		north -= 8;
	} while (true);
	do {
		if (!map.wordAt(x, south, southWord)) return false;
		if (!map.stairs(southWord)) break;
		south += 8;
	} while (true);
	float northHeight, southHeight;
	if (!S9xRemasterOverworldLandingHeight(c, profile, area, northWord, x, north, northHeight) ||
		!S9xRemasterOverworldLandingHeight(c, profile, area, southWord, x, south, southHeight)) return false;
	const float progress = (y - north + ram[0x2a] / 256.f) / (south - north);
	height = northHeight + progress * (southHeight - northHeight);
	return true;
}

// Ordinary ground support still comes from the independently observed BG2
// floor at the same anchor used for climbs.
inline bool S9xRemasterOverworldLinkSupport(const RemasterFrame &f,
	const RemasterDungeonFloorContext &c,float &height,
	const RemasterProfile *profile=nullptr) {
	if(!c.verifiedAlttpRom || c.indoors || f.area.id<320 || f.area.id>321 || !f.width || !f.height)return false;
	const int wx=uint16_t(c.linkX+8),wy=uint16_t(c.linkY+20);
	if (profile && S9xRemasterOverworldClimbSupport(c, *profile, f.area.id, wx, wy, height))
		return true;
	const int x=int16_t(uint16_t(wx-c.backgroundScrollX)),y=int16_t(uint16_t(wy-c.backgroundScrollY));
	if(x<0 || y<0 || x>=int(f.width) || y>=int(f.height))return false;
	const size_t n=size_t(y)*f.width+x;
	for(unsigned plane:{1u,3u}) {
		if(n>=f.observedBgPixels[plane].size())continue;
		const auto &px=f.observedBgPixels[plane][n];
		if(!px.instanceId || px.instanceId>f.tileInstances.size() || px.tilePixel>=64)continue;
		const auto &i=f.tileInstances[px.instanceId-1];
		const auto at=f.contextLocations.find(px.instanceId);
		if(i.source!=RemasterSourceType::Background || i.sourceIndex!=1 || !i.savedPlacementOffsetStatus ||
			at==f.contextLocations.end() || at->second.area!=f.area.id || at->second.background!=1 ||
			at->second.x!=wx/8 || at->second.y!=wy/8)continue;
		const auto *m=S9xRemasterFrameMetadataForTile(f,i.tileId);
		if(!m || S9xRemasterResolveInstanceTileRole(m->tileRole,i)!=RemasterTileRole::Floor || S9xRemasterInstanceGeometryUnresolved(i))return false;
		const auto g=S9xRemasterResolveFrameGeometry(*m,f,px.instanceId-1);
		height=float(i.heightOffset)+(g.hasHeight?g.height[px.tilePixel]:0);
		if(i.terrainOffset.hasHeight)height+=i.terrainOffset.height[S9xRemasterTerrainPixel(px.tilePixel,i.hFlip,i.vFlip)];
		return std::isfinite(height);
	}
	return false;
}

inline bool S9xRemasterApplyOverworldLinkSupport(RemasterFrame &f,
	const RemasterDungeonFloorContext &c,float *sampled=nullptr,
	const RemasterProfile *profile=nullptr) {
	float base=0;if(!S9xRemasterOverworldLinkSupport(f,c,base,profile))return false;
	int block=-1;
	for(const auto &i:f.tileInstances)if(i.source==RemasterSourceType::Object && i.vramAddress>=0x8000 && i.vramAddress<0x8400) {
		const int b=i.sourceIndex>=56 && i.sourceIndex<68?56:i.sourceIndex>=100 && i.sourceIndex<112?100:-1;
		if(b<0)continue;if(block>=0 && block!=b)return false;block=b;
	}
	if(block<0)return false;
	// Keep sub-unit support through the existing float terrain channel. It is a
	// translation only: never rotate Link or replace his authored local relief.
	const int whole=int(std::floor(base));const float fraction=base-whole;
	for(auto &i:f.tileInstances)if(i.source==RemasterSourceType::Object && i.sourceIndex>=block && i.sourceIndex<block+12) {
		i.heightOffset+=whole;
		if(fraction!=0){if(!i.terrainOffset.hasHeight)i.terrainOffset.height.fill(0);for(float &h:i.terrainOffset.height)h+=fraction;i.terrainOffset.hasHeight=true;}
	}
	if(sampled)*sampled=base;return true;
}
#endif
