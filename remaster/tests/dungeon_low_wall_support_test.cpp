// Complete low-wall section: floor datums must agree with the actual authored
// cross section, including when ROM-owned flat landing art has no local array.
#include "../runtime/remaster.h"
#include <iostream>
#include <stdexcept>

uint32_t *S9xRemasterCurrentOwners = nullptr;
uint32_t S9xRemasterCurrentOwner = REMASTER_OWNER_UNSUPPORTED;

static void require(bool ok, const char *why)
{
	if (!ok) throw std::runtime_error(why);
}

int main(int argc, char **argv) try
{
	using Context = RemasterDungeonFloorContext;
	using Surface = Context::Surface;
	auto map = std::make_unique<RemasterDungeonHeightMap>();
	auto tiles = std::make_unique<std::array<Context::Placement, 4096>>();
	std::array<uint8_t, 8192> collision;
	std::array<uint8_t, 16384> words;
	std::array<uint8_t, 12876> rom;
	std::vector<uint8_t> graphics(65536, 0xff);
	Context c;
	c.verifiedAlttpRom = c.indoors = true;
	c.roomIndex = 0x123;
	c.placements = tiles->data();
	c.collisionAttributes = collision.data();
	c.constructedMaps = words.data();
	c.dungeonTemplateData = rom.data();
	c.graphics = graphics.data();
	auto write = [](auto &bytes, int address, int word) {
		bytes[address] = uint8_t(word);
		bytes[address + 1] = uint8_t(word >> 8);
	};
	auto place = [&](int i, int word, uint8_t attr) {
		write(words, 2 * i, word);
		write(words, 8192 + 2 * i, word);
		collision[i] = collision[4096 + i] = attr;
		auto &t = (*tiles)[i];
		t.tileHash = (word & 0x3ff) + 1;
		t.hflip = word & 0x4000;
		t.vflip = word & 0x8000;
		t.opaqueMask = UINT64_MAX;
	};
	int positives = 0, negatives = 0;
	constexpr int activeCrossPlaneOverlap = 21;
	constexpr int classifiedDefault = 23, classifiedForeignBinding = 24, classifiedWallContext = 25,
		classifiedWallFlip = 26, classifiedWallFacing = 27, classifiedPeerContext = 28,
		classifiedBlankPeerWithRole = 29, classifiedLandingCache = 30, replacementUnderlay = 31,
		incompatibleFillInk = 32;
	for (int axis = 0; axis < 2; ++axis)
	for (int flip = 0; flip < 4; ++flip)
	for (int mode = 0; mode <= incompatibleFillInk; ++mode)
	{
		if (argc > 1 && mode != std::stoi(argv[1])) continue;
		if (mode == 13 && axis) continue; // stairs only have north/south landings
		c.stairCount = 0;
		collision.fill(1);
		words.fill(0);
		rom.fill(0);
		tiles->fill({});
		std::fill(graphics.begin(), graphics.end(), uint8_t(0xff));
		const int source = axis ? 0x308 : 0x328;
		const int transpose = axis ? 1 : 64;
		const int tangent = axis ? 64 : 1;
		const int mirror = flip & (axis ? 1 : 2);
		const int mirrorTangent = flip & (axis ? 2 : 1);
		const int origin = 20 * 64 + 20;
		const int transform = ((flip & 1) ? 0x4000 : 0) | ((flip & 2) ? 0x8000 : 0);
		auto cell = [&](int lane, int depth) {
			return origin + (mirrorTangent ? 1 - lane : lane) * tangent +
				(mirror ? 3 - depth : depth) * transpose;
		};
		auto floorWord = [](int i) { return 0x140 + i % 2 + 2 * (i / 64 % 2); };
		for (int y = 0; y < 2; ++y) for (int x = 0; x < 4; ++x)
		{
			write(rom, 0x20 + 2 * (4 * y + x), 0x140 + x % 2 + y * 2);
			write(rom, 0x60 + 2 * (4 * y + x), 0x940 + x % 2 + y * 2);
		}
		for (int lane = -3; lane <= 4; ++lane) {
			for (int depth = -6; depth <= -1; ++depth)
				place(cell(lane, depth), floorWord(cell(lane, depth)), 0);
			for (int depth = 4; depth <= 9; ++depth)
				place(cell(lane, depth), floorWord(cell(lane, depth)), 0);
		}
		for (int lane = 0; lane < 2; ++lane) for (int depth = 0; depth < 4; ++depth) {
			const int word = 0x100 + lane * 4 + depth;
			write(rom, source + 2 * (lane * 4 + depth), word);
			const int i = cell(lane, depth);
			place(i, word ^ transform, depth == 0 ? (axis ? 0x2a : (mirror ? 0x28 : 0x29)) : depth == 1 ? 1 : depth == 2 ? 4 : 0);
			if (depth == 3) continue;
			auto &t = (*tiles)[i];
			t.surface = Surface::Wall;
			t.hasHeight = true;
			t.wallDownhill = axis ? RemasterSupportDirection::East : RemasterSupportDirection::South;
			for (int k = 0; k < 64; ++k) t.height[k] = 7 - (axis ? k % 8 : k / 8);
		}
		const int high = cell(0, -1), low = cell(0, 3), mid = cell(0, 1);
		const int seed = cell(0, 6);
		c.linkX = (seed % 64) * 8;
		c.linkY = (seed / 64 - 1) * 8;
		if (mode == 1) (*tiles)[mid].hasHeight = false;
		if (mode == 2) (*tiles)[mid].surface = Surface::Unknown;
		if (mode == 3) place(high, 0x180, 0); // plain collision is not floor artwork ownership
		if (mode == 4) write(words, 8192 + 2 * mid, 0x181); // different competing BG art
		if (mode == 5) collision[4096 + mid] = 0; // same artwork not the same physical plane/face
		if (mode == 6) write(words, 2 * cell(1, 3), 0x181); // incomplete dispatched trim
		if (mode == 7) (*tiles)[mid].stairSourceAmbiguous = true;
		if (mode == 8) (*tiles)[high].authoredObstacle = true;
		if (mode == 9) (*tiles)[low].opaqueMask = 0;
		if (mode == 10) { // valid authored zero is not an absence
			for (int end : {high, low, cell(1, -1), cell(1, 3)}) {
				(*tiles)[end].surface = Surface::Floor;
				(*tiles)[end].hasHeight = true;
			}
		}
		if (mode == 11) (*tiles)[mid].wallDownhill = RemasterSupportDirection::Unknown;
		if (mode == 12) { // Two equally exact, overlapping two-lane section claims.
			for (int lane = 0; lane < 3; ++lane) for (int depth = 0; depth < 4; ++depth) {
				const int i = cell(lane, depth), word = 0x100 + depth;
				if (lane < 2) write(rom, source + 2 * (lane * 4 + depth), word);
				if (lane == 2) (*tiles)[i] = (*tiles)[cell(0, depth)];
				place(i, word ^ transform, collision[cell(0, depth)]);
			}
		}
		if (mode == 13) {
			// Same-plane stair points to the opposite high side. It cannot
			// silently reverse or erase the section's independent wall rise.
			const int y = origin / 64, x = cell(0, 0) % 64;
			c.stairCount = 1;
			c.stairs[0] = {};
			c.stairs[0].x = x - 1;
			c.stairs[0].y = y;
			c.stairs[0].highIsNorth = mirror;
		}
		if (mode == 14) write(words, 8192 + 2 * cell(0, 4), 0x2181); // opaque BG1 at inward low landing
		if (mode == 15) write(words, 8192 + 2 * cell(0, -2), 0x2181); // opaque BG1 at high interior
		if (mode == 16) write(words, 8192 + 2 * cell(1, 5), 0x181); // unknown opacity owner, no priority assumption
		if (mode == 17) { // Fully transparent unknown BG1 may expose BG2; partial ink is not proof.
			std::fill_n(graphics.begin() + 0x181 * 32, 32, 0);
			write(words, 8192 + 2 * cell(0, -1), 0x2181);
			write(words, 8192 + 2 * cell(1, 4), 0x181);
		}
		if (mode == 18) {
			std::fill_n(graphics.begin() + 0x181 * 32, 32, 0);
			graphics[0x181 * 32] = 1; // a single visible pixel of unknown art can compete
			write(words, 8192 + 2 * cell(1, 4), 0x181);
		}
		if (mode == 19 || mode == 20) {
			for (int lane = 0; lane < 2; ++lane) for (int depth : {-1, -2, 4, 5}) {
				const int i = cell(lane, depth);
				write(words, 8192 + 2 * i, floorWord(i) | 0x800); // true peer fill variant, same unmirrored ink
			}
			if (mode == 20) // one legitimate fill word does not prove a coherent strip
				write(words, 8192 + 2 * cell(1, 5), floorWord(cell(1, 5)));
		}
		if (mode == activeCrossPlaneOverlap) { // True simultaneous occupied planes, no stair between the landings.
			c.stairCount = 1;
			c.stairs[0] = {};
			c.stairs[0].x = c.stairs[0].y = 2;
			c.stairs[0].changesPlane = true;
		}
		if (mode == 22) write(words, 8192 + 2 * cell(1, -1), 0x2181);
		if (mode == replacementUnderlay) {
			const int i = cell(1, 4);
			auto &t = (*tiles)[i];
			t.structuralReplacement = std::make_shared<const Context::Placement>(t);
			t.surface = Surface::Obstacle;
		}
		if (mode == incompatibleFillInk) {
			for (int y = 0; y < 2; ++y) for (int x = 0; x < 4; ++x)
				write(rom, 0x60 + 2 * (4 * y + x), 0x150 + x % 2 + y * 2);
			for (int lane = 0; lane < 2; ++lane) for (int depth : {4, 5}) {
				const int i = cell(lane, depth);
				write(words, 8192 + 2 * i, floorWord(i) + 0x10);
			}
			// Even an exact floor-table run does not establish compatible ink
			// with a different graphics identity/transform.
		}
		if (mode >= classifiedDefault && mode <= classifiedLandingCache) {
			const int bg1Landing = cell(0, 4);
			RemasterProfile profile;
			profile.upperFloorHeight = 50;
			uint8_t indices[64];
			std::fill_n(indices, 64, 1);
			const RemasterTileContentId wallId = {S9xRemasterHashTile(4, indices), 1, 4};
			std::fill_n(indices, 64, 15);
			const RemasterTileContentId floorId = {S9xRemasterHashTile(4, indices), 1, 4};
			std::fill_n(indices, 64, 0);
			const RemasterTileContentId blankId = {S9xRemasterHashTile(4, indices), 1, 4};
			for (int word = 0x100; word <= 0x106; ++word) if (word != 0x103) {
				std::fill_n(graphics.begin() + word * 32, 32, 0);
				for (int y = 0; y < 8; ++y) graphics[word * 32 + y * 2] = 255;
			}
			auto &wall = profile.assets[wallId];
			wall.tileId = wallId;
			wall.tileRole = RemasterTileRole::Wall;
			wall.hasTileSemantics = wall.hasHeight = true;
			wall.tileSemanticNormals = {axis ? "east" : "south"};
			wall.height = (*tiles)[mid].height;
			auto binding = [&](const RemasterTileContentId &id, uint8_t bg, int cell, int room) {
				profile.tileContexts[id]["one"] = {};
				profile.tileContexts[id]["two"] = {};
				profile.contextBindings[{uint16_t(room), uint16_t(cell % 64), uint16_t(cell / 64), bg}] = {id, "one"};
			};
			if (mode == classifiedForeignBinding) binding(wallId, 1, mid, c.roomIndex - 1);
			if (mode == classifiedWallContext) binding(wallId, 1, mid, c.roomIndex);
			if (mode == classifiedWallFlip) {wall.geometryByFlip = true; wall.flipGeometry[flip].hasHeight = true;}
			if (mode == classifiedWallFacing) {wall.geometryByFacing = true; wall.facingGeometry[0].hasHeight = true;}
			if (mode == classifiedPeerContext) binding(floorId, 0, bg1Landing, c.roomIndex);
			if (mode == classifiedBlankPeerWithRole || mode == classifiedLandingCache) {
				std::fill_n(graphics.begin() + 0x181 * 32, 32, 0);
				write(words, 8192 + 2 * bg1Landing, 0x2181);
				if (mode == classifiedBlankPeerWithRole) profile.assets[blankId].tileRole = RemasterTileRole::Wall;
			}
			S9xRemasterDungeonPlacements(c, profile, *tiles);
			const auto &w = (*tiles)[mid];
			const auto displayed = axis ? (mirror ? RemasterSupportDirection::West : RemasterSupportDirection::East) :
				(mirror ? RemasterSupportDirection::North : RemasterSupportDirection::South);
			require(w.tileHash == wallId.hash && w.surface == Surface::Wall && w.height == wall.height &&
				S9xRemasterTransformSupportDirection(w.wallDownhill, w.hflip, w.vflip) == displayed,
				"production classifier must decode canonical wall source and posed downhill");
			require(w.stairSourceAmbiguous == (mode == classifiedWallContext || mode == classifiedWallFlip || mode == classifiedWallFacing),
				"production classifier must veto active default replacement, not a foreign binding");
			if (mode == classifiedPeerContext) {
				auto swapped = std::make_unique<std::array<uint8_t, 16384>>();
				auto bg1 = S9xRemasterDungeonBg1Context(c, *swapped);
				auto peer = std::make_unique<std::array<Context::Placement, 4096>>();
				S9xRemasterDungeonPlacements(bg1, profile, *peer);
				require((*peer)[bg1Landing].stairSourceAmbiguous && !(*tiles)[bg1Landing].stairSourceAmbiguous,
					"binding is active only on the BG1 landing, not the independent BG2 floor");
			}
			if (mode == classifiedLandingCache) {
				// Same map words throughout; blank -> one pixel in BG1, and
				// opaque -> partially covered in BG2 (both unclassified hashes).
				// This must work with ordinary EndFrame/cache, not a forced solve.
				S9xRemasterSetLiveFramesEnabled(true);
				S9xRemasterSetProfile(profile);
				auto &s = S9xRemasterState();
				uint16_t screen[64] = {};
				auto endFrame = [&](int expected) {
					S9xRemasterBeginFrame(64, 8, 8, 8);
					S9xRemasterEndFrame(screen, 8, 8, 8, nullptr, &c);
					require(s.runtimeDungeonHeightValid && s.runtimeDungeonHeightMap.planeOffsets[0][high] == expected,
						"EndFrame must not cache a landing proof across graphics coverage changes");
				};
				endFrame(24);
				graphics[0x181 * 32] = 1;
				endFrame(0);
				graphics[0x181 * 32] = 0;
				endFrame(24);
				const int tile = floorWord(high) & 1023;
				for (int b : {0, 1, 16, 17}) graphics[tile * 32 + b] &= 0xfe;
				endFrame(0);
				for (int b : {0, 1, 16, 17}) graphics[tile * 32 + b] = 255;
				endFrame(24);
			}
		}
		require(S9xRemasterBuildDungeonHeightMap(c, 50, *map), "room solve");
		if (mode == activeCrossPlaneOverlap)
			for (int landing : {high, low}) for (int plane : {0, 1})
				require(map->occupiedFloorOwners[plane][landing] >= 0, "active overlap fixture must actually occupy both planes");
		const bool positive = mode == 0 || mode == 10 || mode == 17 || mode == 19 ||
			mode == classifiedDefault || mode == classifiedForeignBinding || mode == classifiedLandingCache;
		if (mode == 13) {
			require(map->planeOffsets[0][high] == 255 && map->planeOffsets[0][low] == 255 &&
				!map->geometryGroupIssues.empty(), "contradictory stair path must leave conflict, not publish a datum");
			++negatives;
		} else if (positive) {
			if (map->planeOffsets[0][high] != 24 || map->planeOffsets[0][low] != 0)
				std::cerr << "axis=" << axis << " flip=" << flip << " mode=" << mode
					<< " actual high/low=" << map->planeOffsets[0][high] << '/' << map->planeOffsets[0][low] << '\n';
			require(map->planeOffsets[0][high] == 24 && map->planeOffsets[0][low] == 0,
				"high/low support datums must differ by three measured 8-unit wall bands");
			for (int band = 0; band < 3; ++band)
				require(map->structuralPlaneOffsets[0][cell(0, band)] == 16 - 8 * band,
					"face must use same signed placement graph");
			require(map->occupiedFloorOwners[0][high] >= 0 && map->occupiedFloorOwners[0][low] >= 0 &&
				map->occupiedFloorOwners[0][high] != map->occupiedFloorOwners[0][low], "no movement-component merge");
			if (mode == 0) {
				// Verify the production application boundary, not just the map.
				RemasterFrame f;
				f.width = f.height = 8;
				f.mainPixels.resize(64);
				f.subPixels.resize(64);
				RemasterFrameTileInstance instance;
				instance.source = RemasterSourceType::Background;
				instance.sourceIndex = 1;
				instance.tileId = {(*tiles)[high].tileHash, 1, 4};
				f.tileInstances.push_back(instance);
				RemasterFrameAssetMetadata asset;
				asset.tileId = instance.tileId;
				asset.hasNormals = true;
				asset.normalXyz.fill(117);
				f.assetMetadata.push_back(asset);
				for (int k = 0; k < 64; ++k) {f.mainPixels[k].instanceId = 1; f.mainPixels[k].tilePixel = k;}
				const auto oldX = c.backgroundScrollX, oldY = c.backgroundScrollY;
				c.backgroundScrollX = high % 64 * 8;
				c.backgroundScrollY = high / 64 * 8;
				S9xRemasterApplyDungeonHeightMap(f, c, *map, nullptr, nullptr, 1);
				c.backgroundScrollX = oldX;
				c.backgroundScrollY = oldY;
				const int resolved = f.mainPixels[0].instanceId - 1;
				const auto g = S9xRemasterResolveFrameGeometry(f.assetMetadata[0], f, resolved);
				require(f.tileInstances[resolved].heightOffset == 24 && !g.hasHeight && g.hasNormals &&
					g.normalXyz == asset.normalXyz, "base reaches frame consumer without changing missing height or normals");
			}
			++positives;
		} else {
			if (map->planeOffsets[0][high] != 0 || map->planeOffsets[0][low] != 0)
				std::cerr << "axis=" << axis << " flip=" << flip << " mode=" << mode
					<< " actual high/low=" << map->planeOffsets[0][high] << '/' << map->planeOffsets[0][low] << '\n';
			require(map->planeOffsets[0][high] == 0 && map->planeOffsets[0][low] == 0,
				"unproved contact must not join provisional support datums");
			++negatives;
		}
		require(map->localHeightPreviews.empty() && !map->fallbackDirections[high] && !map->fallbackDirections[low],
			"constraint is base-only; no local channel was authored or synthesized");
	}
	std::cout << "PASS " << positives << " wall-support proofs and " << negatives << " rejected fixtures\n";
} catch (const std::exception &e) {
	std::cerr << e.what() << '\n';
	return 1;
}
