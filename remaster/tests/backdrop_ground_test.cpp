#include "../runtime/lighting_field_cache.h"
#include "../runtime/profile_merge.h"
#include "../runtime/surface_mesh_cache.h"
#include <cstdlib>
#include <iostream>

static void check(bool value, const char *message)
{
	if (!value) { std::cerr << message << '\n'; std::exit(1); }
}

static void testBackdropFloorRamp()
{
	using namespace RemasterSurfaceMesh;
	RemasterFrame f;
	f.width = 32; f.height = 8; f.area.id = 320;
	f.profileRomSha256 = "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	const auto bg = uint32_t(RemasterSourceType::Background) << 24;
	const auto backdrop = uint32_t(RemasterSourceType::Backdrop) << 24;
	f.mainPixels.resize(f.width * f.height, {backdrop, 0, 0});
	f.subPixels.resize(f.mainPixels.size());
	f.observedBgPixels[1].resize(f.mainPixels.size());
	f.originalRgb555.resize(f.mainPixels.size());
	for (unsigned cell = 0; cell < 4; ++cell) {
		const bool tree = cell == 1 || cell == 2;
		RemasterFrameTileInstance tile;
		tile.tileId = {tree ? 2u : 1u, 1, 4};
		tile.source = RemasterSourceType::Background; tile.sourceIndex = 1;
		tile.heightOffset = tile.savedPlacementOffset = tree ? 24 : cell == 3 ? -30 : 0;
		tile.savedPlacementOffsetStatus = 3;
		f.tileInstances.push_back(tile);
		f.contextLocations.emplace(cell + 1, RemasterContextLocation{320, uint16_t(110 + cell), 315, 1});
		for (unsigned y = 0; y < 8; ++y) for (unsigned x = 0; x < 8; ++x) {
			if (tree && (x != 3 || y != 3)) continue;
			const size_t i = y * f.width + cell * 8 + x;
			f.observedBgPixels[1][i] = f.mainPixels[i] = {bg, cell + 1, uint8_t(y * 8 + x)};
		}
	}
	RemasterFrameAssetMetadata ground, tree;
	ground.tileId = f.tileInstances[0].tileId; ground.hasHeight = true; ground.tileRole = RemasterTileRole::Floor;
	tree.tileId = f.tileInstances[1].tileId; tree.hasHeight = true; tree.height.fill(5);
	f.assetMetadata = {ground, tree};
	const size_t foliage = 3 * f.width + 11, subscreen = 4 * f.width + 13;
	f.subPixels[subscreen] = f.mainPixels[foliage];

	RemasterLightingFieldCache fields;
	Cache mesh;
	const float quantum = f.lightingCoordinateScale / 255.0f;
	fields.update(f, false);
	const auto before = mesh.update(f.width, f.height, fields.samples, quantum);
	RemasterProfile profile;
	profile.romSha256 = f.profileRomSha256;
	profile.overworldBackdropFloors.emplace(f.contextLocations.at(2), -4);
	profile.overworldBackdropFloors.emplace(f.contextLocations.at(3), -8);
	S9xRemasterApplyBackdropFloors(profile, f);
	fields.update(f, false);
	const auto &ramp = mesh.update(f.width, f.height, fields.samples, quantum);
	check(fields.reconstructedSlopes, "authored backdrop floors enter ordinary ground slope reconstruction");
	for (unsigned x = 5; x < 19; ++x) {
		const float expected = -(float(x) - 3.5f) * 0.5f * quantum;
		check(std::abs(fields.samples[x].meshHeight() - expected) < 0.001f, "ordinary and backdrop floors share a smooth height gradient");
		check(ramp[x].corners[1] == ramp[x+1].corners[0], "floor vertices weld across ordinary and backdrop tile boundaries");
	}
	check(ramp[23].corners[1] != ramp[24].corners[0], "large ledge stays separate from the backdrop floor");
	check(fields.height[8*2] == S9xRemasterSignedHeightField(-4, 0), "reconstruction preserves the raw backdrop offset");
	for (size_t i : {foliage, subscreen})
		check(!fields.samples[i].scalarFloor && fields.samples[i].scalarAdjustment == 0 &&
			std::memcmp(ramp[i].corners, before[i].corners, sizeof(ramp[i].corners)) == 0,
			"backdrop slope preserves foreground and real subscreen vertices");
	profile.overworldBackdropFloors.clear();
	S9xRemasterApplyBackdropFloors(profile, f);
	fields.update(f, false);
	const auto &restored = mesh.update(f.width, f.height, fields.samples, quantum);
	check(!fields.reconstructedSlopes && std::memcmp(before.data(), restored.data(), before.size()*sizeof(Cell)) == 0,
		"removing floor overrides restores the original mesh in both caches");
}

static void testSignedCellDatum()
{
	RemasterFrame f;
	f.width = 5; f.height = 2; f.area.id = 320;
	f.profileRomSha256 = "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	f.mainPixels.resize(10); f.subPixels.resize(10); f.observedBgPixels[1].resize(10);
	f.observedBgDepth[1].resize(10);
	f.originalRgb555.resize(10);
	for (auto &p : f.mainPixels) p.owner = uint32_t(RemasterSourceType::Backdrop) << 24;
	RemasterFrameTileInstance tile;
	tile.tileId = {123, 1, 4}; tile.source = RemasterSourceType::Background; tile.sourceIndex = 1;
	tile.hFlip = tile.vFlip = true;
	tile.heightOffset = tile.savedPlacementOffset = -16; tile.savedPlacementOffsetStatus = 3;
	f.tileInstances.push_back(tile);
	// Cell boundary at x=3. A flipped opaque sample at x=1 proves the
	// datum of x=0 and x=2, never x=3 in the wholly unobserved next cell.
	f.observedBgPixels[1][1] = f.mainPixels[1] = {uint32_t(RemasterSourceType::Background) << 24, 1, 1};
	RemasterLightingFieldCache cache;
	cache.update(f, false);
	const auto z = S9xRemasterSignedHeightField(-16, 0);
	check(cache.height[0] == z && cache.height[4] == z && cache.height[6] == 0, "same clipped/flipped cell provides signed datum only inside that cell");
	check(cache.samples[0].domain == cache.samples[1].domain && cache.samples[0].height == cache.samples[1].height,
		"backdrop and visible provisional ground share the same height and domain");
	check(!S9xRemasterFrameVisibleInstanceAt(f, 0, 0) && !cache.authoredNormals[0], "no ownership or authored coverage invented");
	cache.update(f, false);
	check(cache.updatedPixels == 0, "unchanged signed backdrop cache reuse");
	f.tileInstances[0].savedPlacementOffset = -11;
	cache.update(f, false);
	check(cache.height[0] == S9xRemasterSignedHeightField(-11, 0), "datum changes invalidate otherwise unchanged transparent pixels");
	f.tileInstances[0].savedPlacementOffsetStatus = 1;
	cache.update(f, false);
	check(cache.height[0] == 0, "missing datum restores legacy backdrop");
	f.tileInstances[0].savedPlacementOffsetStatus = 2;
	f.tileInstances.push_back(f.tileInstances[0]); f.tileInstances[1].savedPlacementOffset = -2;
	f.observedBgPixels[1][2] = {uint32_t(RemasterSourceType::Background) << 24, 2, 0};
	cache.update(f, false);
	check(cache.height[0] == 0, "conflicting same-cell evidence does not assign a datum");

	f.contextLocations.emplace(1, RemasterContextLocation{320, 115, 315, 1});
	RemasterBackdropGroundBases grid(f, true, true);
	RemasterContextLocation at;
	check(grid.location(0, 0, at) && at == RemasterContextLocation{320, 115, 315, 1}, "flipped artwork locates exposed backdrop");
	check(grid.visiblePixel(f, at) == 0, "partially clipped cell can be picked at a backdrop pixel");
	RemasterProfile profile, parsed;
	profile.gameTitle = "ALTTP"; profile.romSha256 = f.profileRomSha256;
	profile.overworldBackdropFloors.emplace(at, 0);
	const RemasterContextLocation dark{321, 115, 315, 1};
	profile.overworldBackdropFloors.emplace(dark, 5);
	std::vector<RemasterProfileDiagnostic> diagnostics;
	std::string text;
	check(S9xRemasterSerializeProfile(profile, text, diagnostics) && S9xRemasterParseProfile(text, parsed, diagnostics) &&
		parsed.overworldBackdropFloors == profile.overworldBackdropFloors, "profile round-trip preserves explicit zero floor independently of placement mode");
	RemasterProfile local = parsed, disk = parsed;
	local.overworldBackdropFloors[at] = -22;
	disk.overworldBackdropFloors[dark] = 12;
	disk.overworldOffsets[at] = 8;
	RemasterProfileMergeResult merge;
	check(S9xRemasterMergeProfiles(parsed, local, disk, {}, false, merge, diagnostics) && merge.conflicts.empty() &&
		merge.saved.overworldBackdropFloors.at(at) == -22 && merge.saved.overworldBackdropFloors.at(dark) == 12 &&
		merge.saved.overworldOffsets.at(at) == 8, "profile merge keeps foreground and distinct backdrop coordinates separate");
	S9xRemasterApplyBackdropFloors(parsed, f);
	cache.update(f, false);
	check(cache.samples[0].domain == RemasterSurfaceMesh::FloorDomain && !cache.samples[0].fallbackGround &&
		cache.height[0] == 0, "same-height explicit zero changes classification even with cached geometry");
	parsed.overworldBackdropFloors[at] = -22;
	S9xRemasterApplyBackdropFloors(parsed, f);
	cache.update(f, false);
	check(cache.height[0] == S9xRemasterSignedHeightField(-22, 0) && cache.height[2] == z && cache.height[6] == 0,
		"independent floor changes only exposed pixels within its world cell");
	std::vector<uint8_t> bytes;
	RemasterFrame replay;
	check(S9xSerializeRemasterFrame(f, bytes) && S9xDeserializeRemasterFrame(bytes, replay) &&
		replay.overworldBackdropFloors == f.overworldBackdropFloors, "capture retains authored floor");
	cache.update(replay, false);
	check(cache.height[0] == S9xRemasterSignedHeightField(-22, 0), "replay uses pinned floor");
	f.subPixels[0] = f.mainPixels[1]; cache.update(f, false);
	check(cache.samples[0].domain != RemasterSurfaceMesh::FloorDomain, "real subscreen contributor takes precedence over authored backdrop");
	f.subPixels[0] = {};
	parsed.overworldBackdropFloors.clear();
	S9xRemasterApplyBackdropFloors(parsed, f);
	cache.update(f, false);
	check(cache.samples[0].fallbackGround && cache.height[0] == 0, "removing a floor restores the legacy fallback");
	using namespace RemasterSurfaceMesh;
	std::vector<Sample> samples(3, {0, 1, true, true, FloorDomain});
	samples[0].height = 2;
	samples[2].domain = uint64_t(3) << 48;
	Cache mesh;
	check(mesh.update(3, 1, samples, 1)[1].corners[1] == -1, "separate surface retains its boundary slope");
	samples[2].fallbackGround = true;
	const auto welded = mesh.update(3, 1, samples, 1);
	check(welded[1].corners[1] == 0 && welded[2].corners[0] == 0, "same-height floor seam welds in cached mesh");
	samples[2].wallBase = -2;
	const auto separate = mesh.update(3, 1, samples, 1);
	check(separate[1].corners[1] == -1 && separate[2].corners[0] == 0, "different placement datums remain separate");
}

static void testTransparentFloorContinuation()
{
	using namespace RemasterSurfaceMesh;
	RemasterFrame f;
	f.width = 16; f.height = 1; f.area.id = 320;
	f.profileRomSha256 = "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	const auto bg = uint32_t(RemasterSourceType::Background) << 24;
	const auto backdrop = uint32_t(RemasterSourceType::Backdrop) << 24;
	f.mainPixels.resize(f.width, {backdrop, 0, 0});
	f.subPixels.resize(f.width);
	f.observedBgPixels[1].resize(f.width);
	for (unsigned i = 0; i < 2; ++i) {
		RemasterFrameTileInstance tile;
		tile.tileId = {i + 1, 1, 4}; tile.source = RemasterSourceType::Background; tile.sourceIndex = 1;
		tile.heightOffset = tile.savedPlacementOffset = -37 - int(i) * 6;
		tile.savedPlacementOffsetStatus = 2;
		f.tileInstances.push_back(tile);
		RemasterFrameAssetMetadata m;
		m.tileId = tile.tileId; m.hasHeight = true; m.tileRole = RemasterTileRole::Floor;
		f.assetMetadata.push_back(m);
	}
	f.observedBgPixels[1][3] = f.mainPixels[3] = {bg, 1, 3};
	for (unsigned x = 8; x < 16; ++x)
		f.observedBgPixels[1][x] = f.mainPixels[x] = {bg, 2, uint8_t(x - 8)};
	RemasterLightingFieldCache fields;
	Cache cache;
	const float quantum = f.lightingCoordinateScale / 255;
	fields.update(f, false);
	const auto &joined = cache.update(f.width, f.height, fields.samples, quantum);
	check(fields.samples[7].scalarFloor && fields.height[14] == S9xRemasterSignedHeightField(-37, 0) &&
		joined[7].corners[1] == joined[8].corners[0], "transparent floor continues its own BG2 cell and welds to the next floor");
	f.assetMetadata[0].tileRole = RemasterTileRole::Obstacle;
	fields.update(f, false);
	const auto &separate = cache.update(f.width, f.height, fields.samples, quantum);
	check(!fields.samples[7].scalarFloor && fields.samples[7].fallbackGround &&
		separate[7].corners[1] != separate[8].corners[0], "a same-cell obstacle does not prove a smooth floor continuation");
}

int main(int argc, char **argv)
{
	// Exercise the incremental non-scroll cache on these synthetic frames.
	setenv("S9X_REMASTER_SHIFT_FIELDS", "0", 1);
	testSignedCellDatum();
	testBackdropFloorRamp();
	testTransparentFloorContinuation();
	RemasterFrame frame;
	frame.width = 2; frame.height = 1;
	frame.area.id = 320;
	frame.profileRomSha256 = "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	frame.mainPixels.resize(2); frame.subPixels.resize(2);
	for (auto &pixel : frame.mainPixels) pixel.owner = uint32_t(RemasterSourceType::Backdrop) << 24;
	RemasterFrameTileInstance tree;
	tree.source = RemasterSourceType::Background;
	tree.tileId.hash = 123; tree.tileId.hashVersion = 1; tree.tileId.bitDepth = 4;
	frame.tileInstances.push_back(tree);
	RemasterFrameAssetMetadata metadata;
	metadata.tileId = tree.tileId; metadata.hasHeight = true; metadata.height.fill(37);
	frame.assetMetadata.push_back(metadata);
	frame.mainPixels[1].instanceId = 1; frame.mainPixels[1].tilePixel = 0;
	frame.mainPixels[1].owner = uint32_t(RemasterSourceType::Background) << 24;
	RemasterLightingFieldCache cache;
	auto update = [&] { cache.update(frame, false); };
	update();
	check(cache.samples[0].fallbackGround && cache.samples[0].sheet && cache.samples[0].known,
		"outdoor backdrop is a provisional ground sheet");
	check(cache.height[0] == 0 && cache.height[1] == 1 && cache.surface[3] == 1,
		"backdrop zero height and +Z normal");
	check(cache.occlusion[0] == 255 && cache.samples[0].coverage == 1 && !cache.authoredNormals[0],
		"ground participates without invented authored normals");
	check(!cache.samples[1].fallbackGround && cache.height[2] == 37 / 255.0f,
		"authored tree height unchanged");
	check(!S9xRemasterFrameVisibleInstanceAt(frame, 0, 0), "backdrop does not fabricate a selectable tile");
	update(); check(cache.updatedPixels == 0, "unchanged backdrop cache reuse");
	frame.area.id = 0; update();
	check(!cache.samples[0].known && !cache.height[1], "indoor backdrop remains unknown after area change");
	frame.area.id = 321; update();
	check(cache.samples[0].fallbackGround, "dark-world backdrop supported");
	frame.profileRomSha256.clear(); update();
	check(!cache.samples[0].known, "other ROM backdrop remains unknown");
	frame.profileRomSha256 = "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	frame.subPixels[0] = frame.mainPixels[1]; update();
	check(!cache.samples[0].fallbackGround && cache.height[0] == 37 / 255.0f,
		"real subscreen contributor wins over ground fallback");
	frame.subPixels[0] = {};
	frame.mainPixels[0].owner = 0xffffffffu; update();
	check(!cache.samples[0].known, "unsupported ownership is not ground");
	frame.mainPixels[0].owner = uint32_t(RemasterSourceType::Backdrop) << 24;
	frame.scenePixels = frame.mainPixels;
	cache.update(frame, true);
	check(cache.samples[0].fallbackGround, "independent scene backdrop supported");
	frame.scenePixels[0] = frame.mainPixels[1];
	cache.update(frame, true);
	check(!cache.samples[0].fallbackGround && cache.height[0] == 37 / 255.0f,
		"independent scene geometry not overwritten");
	for (int arg = 1; arg < argc; ++arg)
	{
		RemasterFrame captured;
		check(S9xReadRemasterFrame(argv[arg], captured), "read capture");
		cache.update(captured, false);
		const RemasterBackdropGroundBases bases(captured, true);
		size_t ground = 0, authored = 0;
		for (size_t i = 0; i < captured.mainPixels.size(); ++i)
		{
			if (S9xRemasterFrameBackdropGroundAt(captured, i))
			{
				++ground;
				check((cache.samples[i].fallbackGround || cache.samples[i].scalarFloor) && cache.height[i*2] ==
					S9xRemasterSignedHeightField(bases.at(i % captured.width, i / captured.width), 0) && cache.height[i*2+1] == 1,
					"capture backdrop ground has no height holes");
				check(!S9xRemasterFrameVisibleInstanceAt(captured, i % captured.width, i / captured.width),
					"capture backdrop has no selectable tile");
			}
			else
			{
				const auto &pixel = cache.channelSources[i].donors[size_t(RemasterMetadataChannel::Height)];
				if (!pixel.instanceId || pixel.tilePixel >= 64) continue;
				const auto index = pixel.instanceId - 1;
				const auto &tile = captured.tileInstances[index];
				const auto *source = S9xRemasterFrameMetadataForTile(captured, tile.tileId);
				const auto resolved = S9xRemasterResolveFrameGeometry(source ? *source : RemasterFrameAssetMetadata{}, captured, index);
				if (!resolved.hasHeight || S9xRemasterHeldLampHudPixel(captured, i) ||
					S9xRemasterInstanceGeometryUnresolved(captured.tileInstances[index])) continue;
				++authored;
				float expected = S9xRemasterSignedHeightField(tile.heightOffset, resolved.height[pixel.tilePixel]);
				if (tile.terrainOffset.hasHeight)
					expected += tile.terrainOffset.height[S9xRemasterTerrainPixel(pixel.tilePixel, tile.hFlip, tile.vFlip)] / 255.0f;
				check(cache.height[i*2] == expected && !cache.samples[i].fallbackGround,
					"capture authored geometry preserved exactly");
			}
		}
		check(ground > 0 && authored > 0, "fixture contains backdrop ground and authored geometry");
		std::cout << argv[arg] << ": " << ground << " backdrop floor pixels, "
			<< authored << " authored height pixels preserved\n";
		if (std::string(argv[arg]).find("frame_overworld_x036a_y09e0_001.s9xrmf") != std::string::npos) {
			RemasterProfile profile;
			profile.romSha256 = captured.profileRomSha256;
			const RemasterContextLocation at{320, 115, 315, 1};
			profile.overworldBackdropFloors.emplace(at, -22);
			S9xRemasterApplyBackdropFloors(profile, captured);
			cache.update(captured, false);
			unsigned floor = 0, foliage = 0;
			for (unsigned y = 185; y < 193; ++y) for (unsigned x = 172; x < 180; ++x) {
				const size_t i = y * captured.width + x;
				if (S9xRemasterFrameBackdropGroundAt(captured, i)) {
					check(cache.samples[i].domain == RemasterSurfaceMesh::FloorDomain &&
						cache.height[i*2] == S9xRemasterSignedHeightField(-22, 0), "incident backdrop uses independent floor offset");
					++floor;
				} else {
					check(captured.tileInstances[captured.mainPixels[i].instanceId-1].heightOffset == 8, "incident foliage offset is preserved");
					++foliage;
				}
			}
			check(floor == 44 && foliage == 20, "incident cell separates all floor and tree pixels");
		}
	}
	std::cout << "backdrop ground PASS\n";
}
