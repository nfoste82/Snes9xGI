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

	bool wordAt(int x, int y, uint16_t &word, uint16_t *map16 = nullptr) const {
		if (!maps) return false;
		const int dx = x - left, dy = y - top;
		if (dx < 0 || dy < 0 || dx >= size || dy >= size) return false;
		const int index = (dy / 16) * 64 + dx / 16;
		const unsigned tile = maps[index * 2] | unsigned(maps[index * 2 + 1]) << 8;
		if (tile >= 3752) return false;
		const auto *member = definitions + tile * 8 + 2 * (((y & 8) >> 2) | ((x & 8) >> 3));
		word = member[0] | uint16_t(member[1]) << 8;
		if (map16) *map16 = tile;
		return true;
	}
	bool stairs(uint16_t word) const { return attributes[word & 0x1ff] == 0x22; }
};

inline RemasterOverworldCollision S9xRemasterOverworldSupportMap(
	const RemasterDungeonFloorContext &c, uint16_t area)
{
	if (!c.overworldWram || !c.overworldRom || !c.graphics || c.submodule != 0 ||
		(c.module != 9 && c.module != 11)) return {};
	const auto *ram = c.overworldWram;
	if (ram[0x8a] >= 0x80 || ((ram[0x8a] & 0x40) ? 321 : 320) != area) return {};
	const auto read = [ram](unsigned at) { return int(ram[at]) | int(ram[at + 1]) << 8; };
	const int mask = read(0x70a);
	const int left = read(0x70c) * 8, top = read(0x708);
	if ((mask != 0x1f0 && mask != 0x3f0) || read(0x70e) != mask / 8 || left % 16 || top % 16)
		return {};
	return RemasterOverworldCollision{ram + 0x2000, c.overworldRom + 0x78000,
		c.overworldRom + 0x71459, left, top, mask + 16};
}

inline RemasterTileContentId S9xRemasterOverworldSupportArtwork(
	const RemasterDungeonFloorContext &c, uint16_t word, uint8_t (&indices)[64])
{
	const unsigned address = c.graphicsBase + (word & 1023) * 32;
	for (unsigned row = 0; row < 8; ++row) for (unsigned col = 0; col < 8; ++col) {
		uint8_t index = 0;
		for (unsigned bit = 0; bit < 4; ++bit)
			index |= ((c.graphics[uint16_t(address + bit / 2 * 16 + row * 2 + bit % 2)] >> (7 - col)) & 1) << bit;
		indices[row * 8 + col] = index;
	}
	return {S9xRemasterHashTile(4, indices), 1, 4};
}

inline bool S9xRemasterOverworldLandingHeight(const RemasterDungeonFloorContext &c,
	const RemasterProfile &profile,
	uint16_t area, uint16_t word, int x, int y, float &height)
{
	// A landing may be offscreen. Decode this live Map8 member rather than
	// depending on a visible raster occurrence.
	uint8_t indices[64];
	RemasterFrameTileInstance instance;
	instance.source = RemasterSourceType::Background;
	instance.sourceIndex = 1;
	instance.tileId = S9xRemasterOverworldSupportArtwork(c, word, indices);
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
	const auto map = S9xRemasterOverworldSupportMap(c, area);
	if (c.linkZ > 0) return false;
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
	const float progress = (y - north + c.overworldWram[0x2a] / 256.f) / (south - north);
	height = northHeight + progress * (southHeight - northHeight);
	return true;
}

// Sample independently observed BG2, including floor covered by an OBJ.
inline bool S9xRemasterOverworldGroundSupport(const RemasterFrame &f,
	const RemasterDungeonFloorContext &c, int wx, int wy, int scrollX, int scrollY, float &height)
{
	const int x=int16_t(uint16_t(wx-scrollX)),y=int16_t(uint16_t(wy-scrollY));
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
		if(S9xRemasterInstanceGeometryUnresolved(i))return false;
		const auto role = S9xRemasterResolveInstanceTileRole(m ? m->tileRole : RemasterTileRole::Unknown, i);
		if (role == RemasterTileRole::Unknown && i.savedPlacementOffsetStatus >= 2) {
			// The game's sword/bomb grass replacement ($0DC5) is walkable,
			// even when its dynamically introduced artwork has no floor metadata.
			// Require agreement between the live map and the observed BG2 raster.
			const auto map = S9xRemasterOverworldSupportMap(c, f.area.id);
			uint16_t word, map16;
			uint8_t indices[64];
			const unsigned pixel = S9xRemasterTerrainPixel(px.tilePixel, i.hFlip, i.vFlip);
			if (map.wordAt(wx, wy, word, &map16) && map16 == 0x0dc5 &&
				pixel == unsigned((wy & 7) * 8 + (wx & 7)) &&
				i.hFlip == bool(word & 0x4000) && i.vFlip == bool(word & 0x8000) &&
				i.tileId == S9xRemasterOverworldSupportArtwork(c, word, indices) && indices[px.tilePixel]) {
				height = float(i.savedPlacementOffset);
				if (i.terrainOffset.hasHeight) height += i.terrainOffset.height[pixel];
				return std::isfinite(height);
			}
		}
		if (!m || role != RemasterTileRole::Floor) return false;
		const auto g=S9xRemasterResolveFrameGeometry(*m,f,px.instanceId-1);
		height=float(i.heightOffset)+(g.hasHeight?g.height[px.tilePixel]:0);
		if(i.terrainOffset.hasHeight)height+=i.terrainOffset.height[S9xRemasterTerrainPixel(px.tilePixel,i.hFlip,i.vFlip)];
		return std::isfinite(height);
	}
	return false;
}

inline bool S9xRemasterOverworldLinkSupport(const RemasterFrame &f,
	const RemasterDungeonFloorContext &c,float &height,
	const RemasterProfile *profile=nullptr) {
	if(!c.verifiedAlttpRom || c.indoors || f.area.id<320 || f.area.id>321 || !f.width || !f.height)return false;
	const int wx=uint16_t(c.linkX+8),wy=uint16_t(c.linkY+20);
	if (profile && S9xRemasterOverworldClimbSupport(c, *profile, f.area.id, wx, wy, height))
		return true;
	return S9xRemasterOverworldGroundSupport(f,c,wx,wy,c.backgroundScrollX,c.backgroundScrollY,height);
}

// Preserve fractional ground support as a translation, without rotating or
// replacing the actor's local relief.
inline void S9xRemasterTranslateOverworldActor(RemasterFrameTileInstance &instance, float height)
{
	const int whole = int(std::floor(height));
	instance.heightOffset += whole;
	const float fraction = height - whole;
	if (fraction != 0) {
		if (!instance.terrainOffset.hasHeight) instance.terrainOffset.height.fill(0);
		for (float &sample : instance.terrainOffset.height) sample += fraction;
		instance.terrainOffset.hasHeight = true;
	}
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
	for(auto &i:f.tileInstances)if(i.source==RemasterSourceType::Object && i.sourceIndex>=block && i.sourceIndex<block+12)
		S9xRemasterTranslateOverworldActor(i, base);
	if(sampled)*sampled=base;return true;
}

inline void S9xRemasterApplyOverworldArmosSupport(RemasterFrame &frame,
	const RemasterDungeonFloorContext &context, int scrollX, int scrollY)
{
	if (!context.verifiedAlttpRom || context.indoors || !context.hasObstacleActors ||
		(context.module != 9 && context.module != 11) || context.submodule != 0 ||
		(frame.area.id != 320 && frame.area.id != 321)) return;

	struct SlotSupport { unsigned owners = 0; bool hasGround = false; float height = 0; };
	std::array<SlotSupport, 128> support = {};
	bool hasSupport = false;
	for (const auto &actor : context.obstacleActors) {
		if (actor.type != 0x51 || actor.state != 9 || actor.z != 0) continue;
		const unsigned x = (actor.x - context.actorScrollX) & 511;
		const int y = int16_t(uint16_t(actor.y - context.actorScrollY));
		if (y < -16 || y >= 240) continue;

		// USA Armos_Draw ($85:B7EF) emits two consecutive 16x16 entries at
		// (x,y-16) and (x,y), then the standard shadow at (x,y+10).
		// Match the latched entries to this actor, independent of OAM allocation.
		const auto &oam = context.terrainOam;
		size_t first = oam.size();
		for (size_t slot = 0; slot + 1 < oam.size(); ++slot) {
			const auto &head = oam[slot], &body = oam[slot + 1];
			const auto headY = y < 0 ? uint8_t(240) : uint8_t(y - 16);
			if (head.size != 2 || body.size != 2 || head.x != x || body.x != x ||
				head.name != 0xc0 || body.name != 0xe0 || head.y != headY || body.y != uint8_t(y) ||
				head.flags != body.flags || (head.flags & 0xc1) != 1) continue;
			if (first != oam.size()) { first = oam.size(); break; }
			first = slot;
		}
		if (first == oam.size()) continue;

		float height = 0;
		// Sprite_CheckTileProperty($68) samples (x+8,y+12) for the ground.
		const bool grounded = S9xRemasterOverworldGroundSupport(frame, context,
			uint16_t(actor.x + 8), uint16_t(actor.y + 12), scrollX, scrollY, height);
		const auto claim = [&](size_t slot) {
			auto &entry = support[slot];
			++entry.owners;
			entry.hasGround = grounded;
			entry.height = height;
		};
		claim(first);
		claim(first + 1);
		if (first + 2 < oam.size() && y + 10 >= -16 && y + 10 < 240) {
			const auto &shadow = oam[first + 2];
			if (shadow.size == 2 && shadow.x == x && shadow.y == uint8_t(y + 10) &&
				shadow.name == 0x6c && shadow.flags == ((oam[first].flags & 0x30) | 8))
				claim(first + 2);
		}
		hasSupport |= grounded;
	}
	if (!hasSupport) return;

	for (auto &instance : frame.tileInstances) {
		if (instance.source != RemasterSourceType::Object || instance.sourceIndex >= support.size()) continue;
		const auto &entry = support[instance.sourceIndex];
		if (entry.owners != 1 || !entry.hasGround) continue;
		const auto &o = context.terrainOam[instance.sourceIndex];
		const int child = instance.tileNumber - (o.name | ((o.flags & 1) << 8));
		if ((child == 0 || child == 1 || child == 16 || child == 17) &&
			instance.palette == ((o.flags >> 1) & 7) && instance.ppuPriority == ((o.flags >> 4) & 3))
			S9xRemasterTranslateOverworldActor(instance, entry.height);
	}
}
#endif
