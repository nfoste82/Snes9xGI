/* Validate a generated ALTTP profile with the same parser used by Snes9x. */
#include "../../runtime/profile.h"
#include "../../runtime/frame.h" // S9xRemasterTileContextAt

#include <iostream>
#include <string>
#include <vector>

namespace
{
struct LayerCounts
{
	size_t materials = 0;
	size_t groups = 0;
	size_t rules = 0;
	size_t assets = 0;
	size_t selectors = 0;
	size_t occlusion = 0;
	size_t height = 0;
	size_t normals = 0;
	size_t emission = 0;

	bool operator== (const LayerCounts &other) const
	{
		return materials == other.materials && groups == other.groups && rules == other.rules &&
			assets == other.assets && selectors == other.selectors && occlusion == other.occlusion &&
			height == other.height && normals == other.normals && emission == other.emission;
	}
};

LayerCounts CountLayers (const RemasterProfile &profile)
{
	LayerCounts counts;
	counts.materials = profile.materials.size();
	counts.groups = profile.assetGroups.size();
	counts.rules = profile.rules.size();
	counts.assets = profile.assets.size();
	for (const auto &entry : profile.assets)
	{
		const RemasterAssetMetadata &asset = entry.second;
		counts.selectors += asset.hasMaterialSelectors;
		counts.occlusion += asset.hasOcclusion;
		counts.height += asset.hasHeight;
		counts.normals += asset.hasNormals;
		counts.emission += asset.hasEmission;
	}
	return counts;
}

void PrintDiagnostics (const char *stage, const std::vector<RemasterProfileDiagnostic> &diagnostics)
{
	std::cerr << stage << " failed\n";
	for (const RemasterProfileDiagnostic &diagnostic : diagnostics)
	{
		if (diagnostic.line)
			std::cerr << "  line " << diagnostic.line << ": ";
		else
			std::cerr << "  ";
		std::cerr << diagnostic.message << '\n';
	}
}

// Profile-only attestation. The web server independently guards each location
// against the complete ROM snapshot. No room solve or effective arrays enter
// this protocol. Context names use std::quoted (runtime disallows controls).
bool PixelSource(const RemasterProfile &profile, const std::string &id, const std::string &channel,
	int room, int bg, int x, int y, int flip)
{
	RemasterTileContentId tile;
	const bool geometry = channel == "height" || channel == "normal";
	const bool doorway = channel == "doorframe";
	if (!RemasterProfileParsing::ParseTileId(id, tile) || tile.bitDepth != 4 ||
		(!geometry && !doorway && channel != "occlusion" && channel != "material" && channel != "emission") ||
		room < 0 || room >= 320 || bg < 0 || bg > 1 || x < 0 || x >= 64 || y < 0 || y >= 64 || flip < 0 || flip > 3) return false;
	const auto assets = profile.assets.find(tile);
	const auto *asset = assets == profile.assets.end() ? nullptr : &assets->second;
	const auto contexts = profile.tileContexts.find(tile);
	if (!geometry)
	{
		std::cout << (doorway && (!asset || asset->tileRole != RemasterTileRole::Doorway) ? "not_doorway\n" : "default\n");
		return true;
	}
	const RemasterContextLocation at{uint16_t(room), uint16_t(x), uint16_t(y), uint8_t(bg)};
	if (contexts != profile.tileContexts.end())
	{
		if (const auto *context = S9xRemasterTileContextAt(profile, tile, contexts->second, &at))
		{
			for (const auto &[name, layer] : contexts->second)
				if (&layer == context) { std::cout << "context " << std::quoted(name) << '\n'; return true; }
			return false;
		}
	}
	if (asset && asset->geometryByFlip)
	{
		const auto &variant = asset->flipGeometry[flip];
		const bool present = channel == "height" ? variant.hasHeight : variant.hasNormals;
		// A missing variant retains its channel-specific shared fallback.
		std::cout << (present ? "flip " : "default_missing_flip ") << flip << '\n';
	}
	else if (asset && asset->geometryByFacing)
		std::cout << "unresolved_facing\n";
	else std::cout << "default\n";
	return true;
}

int PixelSources(const RemasterProfile &profile, std::string id, const std::string &channel, bool batch)
{
	// One profile parse for the whole room. Rows remain exact placement
	// identities; the server obtains them from its ROM snapshot, not the client.
	while (std::cin >> std::ws && std::cin.peek() != EOF)
	{
		int room, bg, x, y, flip;
		if ((batch && !(std::cin >> id)) || !(std::cin >> room >> bg >> x >> y >> flip) ||
			!PixelSource(profile, id, channel, room, bg, x, y, flip)) return 2;
	}
	return 0;
}
} // namespace

int main (int argc, char **argv)
{
	const bool sources = argc == 5 && std::string(argv[1]) == "--pixel-sources";
	const bool batch = argc == 4 && std::string(argv[1]) == "--room-pixel-sources";
	const bool parseOnly = argc == 3 && std::string(argv[1]) == "--parse-only";
	if (argc != 2 && !sources && !batch && !parseOnly)
	{
		std::cerr << "Usage: " << argv[0] << " [--parse-only | --pixel-sources | --room-pixel-sources] PROFILE.toml [[TILE_ID] LAYER]\n";
		return 2;
	}

	RemasterProfile loaded;
	std::vector<RemasterProfileDiagnostic> diagnostics;
	if (!S9xRemasterLoadProfile(argv[sources || batch || parseOnly ? 2 : 1], loaded, diagnostics))
	{
		PrintDiagnostics("profile parse", diagnostics);
		return 1;
	}
	if (sources || batch) return PixelSources(loaded, sources ? argv[3] : "", argv[sources ? 4 : 3], batch);
	if (parseOnly) return 0;
	const LayerCounts before = CountLayers(loaded);

	std::string serialized;
	if (!S9xRemasterSerializeProfile(loaded, serialized, diagnostics))
	{
		PrintDiagnostics("profile serialization", diagnostics);
		return 1;
	}

	RemasterProfile roundTrip;
	if (!S9xRemasterParseProfile(serialized, roundTrip, diagnostics))
	{
		PrintDiagnostics("serialized profile parse", diagnostics);
		return 1;
	}
	if (!(before == CountLayers(roundTrip)))
	{
		std::cerr << "round-trip changed asset or layer counts\n";
		return 1;
	}

	std::string serializedAgain;
	if (!S9xRemasterSerializeProfile(roundTrip, serializedAgain, diagnostics))
	{
		PrintDiagnostics("round-trip serialization", diagnostics);
		return 1;
	}
	if (serialized != serializedAgain)
	{
		std::cerr << "round-trip changed canonical profile content\n";
		return 1;
	}

	std::cout << "Valid profile: schema " << loaded.schemaVersion << ", " << before.materials <<
		" materials, " << before.groups << " groups, " << before.rules << " rules, " <<
		before.assets << " assets\n";
	std::cout << "Asset layers: " << before.selectors << " materials, " << before.occlusion <<
		" occlusion, " << before.height << " height, " << before.normals << " normals, " <<
		before.emission << " emission\n";
	return 0;
}
