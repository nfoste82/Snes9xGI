/*****************************************************************************\
     Snes9x - Portable Super Nintendo Entertainment System (TM) emulator.
                This file is licensed under the Snes9x License.
   For further information, consult the LICENSE file in the root directory.
\*****************************************************************************/

#ifndef _REMASTER_PROFILE_H_
#define _REMASTER_PROFILE_H_

#include "types.h"
#include "terrain_offset.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

enum class RemasterSurfaceClass : uint8_t
{
	Unclassified,
	Floor,
	WallFace,
	WallTop,
	Character,
	Prop,
	Effect,
	UserInterface
};

enum class RemasterHeightSampling : uint8_t
{
	Nearest,
	Linear
};

struct RemasterTileContentId
{
	uint64_t hash = 0;
	uint8_t hashVersion = 0;
	uint8_t bitDepth = 0;

	bool operator< (const RemasterTileContentId &other) const
	{
		if (hashVersion != other.hashVersion)
			return hashVersion < other.hashVersion;
		if (bitDepth != other.bitDepth)
			return bitDepth < other.bitDepth;
		return hash < other.hash;
	}

	bool operator== (const RemasterTileContentId &other) const
	{
		return hashVersion == other.hashVersion && bitDepth == other.bitDepth && hash == other.hash;
	}
};

struct RemasterMaterial
{
	std::string name;
	RemasterSurfaceClass surfaceClass = RemasterSurfaceClass::Unclassified;
	std::array<float, 3> diffuseReflectance = {{ 0.0f, 0.0f, 0.0f }};
	float roughness = 0.8f;
	float metalness = 0.0f;
	float specularLevel = 0.25f;
	float zMin = 0.0f;
	float zMax = 0.0f;
	bool receivesGi = true;
	bool castsShadow = false;
	bool hasDiffuseReflectance = false;
};

struct RemasterAssetGroup
{
	std::string name;
	std::vector<RemasterTileContentId> tileIds;
	std::string material;
};

inline std::array<uint8_t, 64> S9xRemasterDefaultOcclusion ()
{
	std::array<uint8_t, 64> coverage;
	coverage.fill(255);
	return coverage;
}

inline bool S9xRemasterOcclusionNeedsStorage (bool hasOcclusion, const std::array<uint8_t, 64> &coverage)
{
	return hasOcclusion && std::any_of(coverage.begin(), coverage.end(), [](uint8_t value) { return value < 255; });
}

// Geometry arrays use canonical artwork pixel positions. Flip-specific normal
// vectors are authored in gameplay space, not reflected again at render time.
struct RemasterGeometryLayers
{
	std::array<int16_t, 64> height = {};
	std::array<uint8_t, 192> normalXyz = {};
	bool hasHeight = false, hasNormals = false;
	RemasterHeightSampling heightSampling = RemasterHeightSampling::Nearest;
};

struct RemasterAssetMetadata : RemasterGeometryLayers
{
	RemasterTileContentId tileId;
	RemasterTileRole tileRole = RemasterTileRole::Unknown;
	uint64_t doorframeMask = 0;
	bool hasDoorframeMask = false;
	bool doorwaySupport = false;
	RemasterSupportDirection doorwaySupportDirection = RemasterSupportDirection::Unknown;
	bool hasTileSemantics = false;
	std::vector<std::string> tileSemanticNormals;
	std::string tileSemanticCorner;
	bool tileSemanticContextDependent = false;
	bool tileSemanticWater = false;
	std::string tileSemanticNote;
	std::array<std::string, 64> materialSelectors;
	std::array<uint8_t, 64> occlusion = S9xRemasterDefaultOcclusion();
	std::array<uint8_t, 256> emissionRgba = {};
	uint64_t emissionColorMask = UINT64_MAX; // Legacy RGBA is explicit; intensity-only layers use zero.
	float emissionDepth = 0.0f;
	bool emissionOmnidirectional = false;
	std::vector<RemasterTileContentId> combineEmitters;
	bool hasMaterialSelectors = false;
	bool hasOcclusion = false;
	bool hasEmission = false;
	bool directLightingOppositeFacing = false;
	bool normalIgnoreTileTransform = false;
	bool geometryByFacing = false;
	std::array<RemasterGeometryLayers, 4> facingGeometry;
	bool geometryByFlip = false;
	std::array<RemasterGeometryLayers, 4> flipGeometry;
};

// Sparse, profile-only authoring alternatives. No per-asset/frame context payload
// is allocated or serialized for ordinary tiles. Selection is an editor concern;
// runtime placement/context resolution is deliberately independent.
struct RemasterTileContext : RemasterGeometryLayers
{
	bool normalIgnoreTileTransform = false;
	bool directLightingOppositeFacing = false;
};

struct RemasterContextLocation
{
	uint16_t area = 0xffff, x = 0, y = 0;
	uint8_t background = 0;
	bool operator<(const RemasterContextLocation &b) const { return std::tie(area, background, x, y) < std::tie(b.area, b.background, b.x, b.y); }
	bool operator==(const RemasterContextLocation &b) const { return area == b.area && background == b.background && x == b.x && y == b.y; }
};
struct RemasterContextBinding
{
	RemasterTileContentId tile;
	std::string name;
};

struct RemasterRoomOffset
{
	RemasterTileContentId tile;
	bool hflip = false, vflip = false;
	int16_t offset = 0;
	bool operator==(const RemasterRoomOffset &b) const {
		return std::tie(tile,hflip,vflip,offset)==std::tie(b.tile,b.hflip,b.vflip,b.offset);
	}
};

inline bool S9xRemasterValidRoomOffset(const RemasterContextLocation &at, const RemasterRoomOffset &r)
{
	return at.area<320 && at.background<2 && at.x<64 && at.y<64 &&
		r.tile.hashVersion==1 && r.tile.bitDepth==4 && r.offset!=-32768 && r.offset!=255;
}

inline bool S9xRemasterRoomOffsetMatches(const RemasterRoomOffset &r, uint64_t hash, bool h, bool v)
{
	return r.tile==RemasterTileContentId{hash,1,4} && r.hflip==h && r.vflip==v;
}

inline bool S9xRemasterValidContextName(const std::string &name)
{
	if (name.empty() || name.size() > 128 || name.front() == ' ' || name.back() == ' ') return false;
	std::string lower;
	for (unsigned char c : name)
	{
		if (c < 32 || c == 127) return false;
		lower += c >= 'A' && c <= 'Z' ? char(c + 'a' - 'A') : char(c);
	}
	return lower != "none";
}

// Naming a previously context-free tile preserves its existing local geometry.
// Additional named alternatives start empty; the default asset is never erased.
inline RemasterTileContext S9xRemasterNewTileContext(const RemasterAssetMetadata &source, bool firstContext)
{
	RemasterTileContext context;
	if (firstContext) {
		static_cast<RemasterGeometryLayers &>(context) = source;
		context.normalIgnoreTileTransform = source.normalIgnoreTileTransform;
		context.directLightingOppositeFacing = source.directLightingOppositeFacing;
	}
	return context;
}

inline unsigned S9xRemasterGeometryFlipIndex(bool hFlip, bool vFlip)
{
	return unsigned(hFlip) | (unsigned(vFlip) << 1);
}

inline unsigned S9xRemasterGeometryCanonicalPixel(unsigned pixel, unsigned flip)
{
	return pixel ^ ((flip & 1) ? 7u : 0u) ^ ((flip & 2) ? 56u : 0u);
}

inline bool S9xRemasterHasGeometryVariants(const RemasterAssetMetadata &asset)
{
	return asset.geometryByFlip || asset.geometryByFacing;
}

// Editor selection: 0 = shared fallback, 1..4 = normal, H, V, H+V.
inline RemasterGeometryLayers &S9xRemasterFlipGeometryForEditing(RemasterAssetMetadata &asset, unsigned selection)
{
	return asset.geometryByFlip && selection >= 1 && selection <= 4 ? asset.flipGeometry[selection - 1] : static_cast<RemasterGeometryLayers &>(asset);
}

inline const RemasterGeometryLayers &S9xRemasterFlipGeometryForEditing(const RemasterAssetMetadata &asset, unsigned selection)
{
	return asset.geometryByFlip && selection >= 1 && selection <= 4 ? asset.flipGeometry[selection - 1] : static_cast<const RemasterGeometryLayers &>(asset);
}

// Doorframe edits are deliberately independent of authored height/normal arrays.
inline RemasterGeometryLayers &S9xRemasterGeometryForEditing(RemasterAssetMetadata &asset, unsigned facing)
{
	return asset.geometryByFacing && facing >= 1 && facing <= 4 ? asset.facingGeometry[facing - 1] : static_cast<RemasterGeometryLayers &>(asset);
}

inline const RemasterGeometryLayers &S9xRemasterGeometryForEditing(const RemasterAssetMetadata &asset, unsigned facing)
{
	return asset.geometryByFacing && facing >= 1 && facing <= 4 ? asset.facingGeometry[facing - 1] : static_cast<const RemasterGeometryLayers &>(asset);
}

// Absent is unknown; painting even a false pixel creates an explicit mask.
inline bool S9xRemasterPaintDoorframe (RemasterAssetMetadata &metadata, unsigned pixel, bool value)
{
	if (metadata.tileRole != RemasterTileRole::Doorway || pixel >= 64) return false;
	const bool wasPresent = metadata.hasDoorframeMask;
	const uint64_t before = metadata.doorframeMask;
	if (!wasPresent) metadata.doorframeMask = 0;
	metadata.hasDoorframeMask = true;
	const uint64_t bit = uint64_t(1) << pixel;
	if (value) metadata.doorframeMask |= bit;
	else metadata.doorframeMask &= ~bit;
	return !wasPresent || before != metadata.doorframeMask;
}

inline void S9xRemasterCopyDoorframe (const RemasterAssetMetadata &source, RemasterAssetMetadata &destination)
{
	if (destination.tileRole != RemasterTileRole::Doorway) return;
	destination.hasDoorframeMask = source.hasDoorframeMask;
	destination.doorframeMask = source.hasDoorframeMask ? source.doorframeMask : 0;
}

struct RemasterProfileRule
{
	std::string tileHash;
	std::string assetGroup;
	std::string material;
	RemasterTileContentId tileId;
	RemasterSourceType source = RemasterSourceType::Backdrop;
	uint8_t sourceIndex = 0;
	uint8_t palette = 0;
	uint8_t specificity = 0;
	bool hasTileHash = false;
	bool hasAssetGroup = false;
	bool hasSource = false;
	bool hasSourceIndex = false;
	bool hasPalette = false;
	size_t line = 0;
};

// One authored example footprint; identities may repeat within and across
// groups. Complete placed footprints, never hashes, establish ownership.
// Placement Z remains contextual, not asset metadata.
// Background Z is a missing-local fallback; sprite Z is an explicit additive
// assembly-member offset. Neither changes canonical authored height arrays.
struct RemasterObstacleMember
{
	RemasterTileContentId tileId;
	int x = 0, y = 0, z = 0;
	bool hflip = false, vflip = false, supportContact = false;
};
struct RemasterObstacleGroup
{
	std::string name;
	std::vector<RemasterObstacleMember> members;
	bool spriteAssembly = false; // dynamic OBJ footprint, never a BG room constraint
	bool movable = false; // explicit opt-in only; never inferred from indexed collision/art
};

// Authored contacts identify the supporting end of the example footprint.
// Preserve the legacy south convention when the layout has no unique axis.
// Direction order: north, south, west, east (matching room contact offsets).
inline uint8_t S9xRemasterObstacleSupportDirection(const RemasterObstacleGroup &group, uint8_t flip=0)
{
	int cx0=64,cx1=-64,cy0=64,cy1=-64,bx0=64,bx1=-64,by0=64,by1=-64;
	for(const auto &m:group.members) {
		if(m.supportContact){cx0=std::min(cx0,m.x);cx1=std::max(cx1,m.x);cy0=std::min(cy0,m.y);cy1=std::max(cy1,m.y);}
		else {bx0=std::min(bx0,m.x);bx1=std::max(bx1,m.x);by0=std::min(by0,m.y);by1=std::max(by1,m.y);}
	}
	uint8_t direction=1;
	if(bx0<=bx1 && cx0==cx1 && cy0<=by0 && cy1>=by1 && (cx0<bx0 || cx0>bx1))direction=cx0<bx0?2:3;
	else if(by0<=by1 && cy0==cy1 && cx0<=bx0 && cx1>=bx1 && (cy0<by0 || cy0>by1))direction=cy0<by0?0:1;
	if(direction>=2 && (flip&1))direction=5-direction;
	if(direction<2 && (flip&2))direction=1-direction;
	return direction;
}

// Direction is the direction rays travel, in source-pixel XYZ (+Z toward camera).
struct RemasterDirectionalLight
{
	bool enabled = true;
	std::array<float, 3> direction = {{0, 0, -1}};
	std::array<float, 3> color = {{1.0f, 0.97f, 0.92f}}; // linear RGB
	float brightness = 0.2f; // UI 4/100; persisted linear illumination (UI / 20).
	bool operator==(const RemasterDirectionalLight &b) const
	{ return enabled == b.enabled && direction == b.direction && color == b.color && brightness == b.brightness; }
};

inline float S9xRemasterDirectionalBrightnessToUi(float brightness) { return brightness * 20.0f; }
inline float S9xRemasterDirectionalBrightnessFromUi(float brightness) { return brightness / 20.0f; }

struct RemasterAreaContext
{
	// 0..319 indoor room; 320 Light World; 321 Dark World; 0xffff unknown.
	uint16_t id = 0xffff;
	bool romDark = false;
	bool valid() const { return id <= 321; }
};

inline std::string S9xRemasterAreaKey(uint16_t id)
{
	if (id == 320) return "light_world";
	if (id == 321) return "dark_world";
	if (id >= 320) return {};
	char key[16]; std::snprintf(key, sizeof(key), "room_%03x", id); return key;
}

inline bool S9xRemasterValidAreaKey(const std::string &key)
{
	for (uint16_t id = 0; id <= 321; ++id) if (key == S9xRemasterAreaKey(id)) return true;
	return false;
}

inline RemasterDirectionalLight S9xRemasterDefaultAreaLight(bool indoors)
{
	RemasterDirectionalLight light;
	// Normalized (0, -0.488, -0.87), stored as a unit vector.
	if (indoors) light.direction = {{0.0f, -0.4892137774788156f, -0.8721639065708393f}};
	return light;
}

inline bool S9xRemasterValidDirectionalLight(const RemasterDirectionalLight &light)
{
	double length = 0;
	for (float v : light.direction) { if (!std::isfinite(v) || std::abs(v) > 1e6f) return false; length += double(v)*v; }
	for (float v : light.color) if (!std::isfinite(v) || v < 0 || v > 1) return false;
	return length > 1e-12 && std::isfinite(light.brightness) && light.brightness >= 0 && light.brightness <= 16;
}

struct RemasterAreaSceneSettings
{
	float originalSceneContribution = 0.035f;
	int representativeEmitters = -1; // -1 inherits the profile default; 0 disables approximation.
	float reflectanceBoost = -1.0f; // -1 inherits the profile default.
	int offscreenRepresentativeEmitters = -1; // -1 inherits profile; 0 is exact.
	bool operator==(const RemasterAreaSceneSettings &b) const
	{ return originalSceneContribution == b.originalSceneContribution && representativeEmitters == b.representativeEmitters && reflectanceBoost == b.reflectanceBoost && offscreenRepresentativeEmitters == b.offscreenRepresentativeEmitters; }
};

inline std::string S9xRemasterAreaSceneKey(RemasterAreaContext area)
{
	return !area.valid() ? std::string{} : area.id >= 320 ? "overworld" : S9xRemasterAreaKey(area.id);
}

struct RemasterHybridDirectSettings
{
	bool enabled = false;
	float cutoff = 0.02f;
	uint8_t tailSamples = 8;
	bool operator==(const RemasterHybridDirectSettings &b) const
	{ return enabled == b.enabled && cutoff == b.cutoff && tailSamples == b.tailSamples; }
};

inline bool S9xRemasterValidHybridDirect(const RemasterHybridDirectSettings &settings)
{
	return std::isfinite(settings.cutoff) && settings.cutoff >= 0.005f && settings.cutoff <= 0.1f &&
		settings.tailSamples >= 1 && settings.tailSamples <= 32;
}

// Optional generated BG2 layer, kept out of authored TOML and shared by profile copies.
struct RemasterCalculatedOverworldHeights
{
	static constexpr size_t Width = 512, Cells = Width * Width;
	static constexpr int16_t Missing = -32768;
	std::array<int16_t, 2 * Cells> values;
};

struct RemasterNorthWallRamp
{
	RemasterTileContentId tile;
	int baseThirds = 0;
	int16_t originalPin = RemasterCalculatedOverworldHeights::Missing;
	uint8_t flips = 0;
	bool stretch = false; // false: crest ground only
};

struct RemasterProfile
{
	uint32_t schemaVersion = 0;
	std::string gameTitle;
	std::string romSha256;
	float lightingCoordinateScale = 16.0f;
	std::array<float, 3> cameraDirection = {{ 0.0f, 0.0f, -1.0f }};
	uint8_t indirectBounceCount = 0;
	float indirectRoughness = 1.0f;
	float reflectanceBoost = 0.0f;
	float linkLampBrightness = 200.0f;
	float originalSceneContribution = 0.65f;
	uint8_t heightPreviewMultiplier = 8;
	uint8_t upperFloorHeight = 0;
	uint8_t samplesPerFrame = 1;
	uint8_t representativeEmitters = 0;
	RemasterHybridDirectSettings hybridDirect;
	bool legacySampleAccumulation = true; // Read-only compatibility evidence; never a rendering control.
	std::map<std::string, RemasterMaterial> materials;
	std::map<std::string, RemasterAssetGroup> assetGroups;
	std::map<RemasterTileContentId, RemasterAssetMetadata> assets;
	std::vector<RemasterProfileRule> rules;
	std::vector<RemasterObstacleGroup> obstacleGroups;
	std::map<std::string, RemasterDirectionalLight> areaLights;
	std::map<std::string, RemasterAreaSceneSettings> areaSceneSettings;
	std::map<RemasterTileContentId, std::map<std::string, RemasterTileContext>> tileContexts;
	std::map<RemasterContextLocation, RemasterContextBinding> contextBindings;
	bool authoredOverworldOffsets = false;
	std::map<RemasterContextLocation, int16_t> overworldOffsets;
	std::map<RemasterContextLocation, RemasterRoomOffset> roomOffsets;
	std::map<RemasterContextLocation, int16_t> overworldBackdropFloors;
	std::shared_ptr<const RemasterCalculatedOverworldHeights> calculatedOverworldHeights;
	std::map<RemasterContextLocation, RemasterNorthWallRamp> northWallRamps;
	std::map<RemasterContextLocation, RemasterTerrainOffset> overworldTerrain;
	int offscreenRepresentativeEmitters = 1; // Independent default; legacy -1 also resolves to 1.
};

// The editor republishes its in-memory profile on resume, including unsaved
// edits. Compare runtime records, not exported TOML (which can omit data or
// normalize it), a hash, or object padding. Parser rule line numbers alone
// are not runtime metadata. Presence bits participate even for all-zero data.
inline bool S9xRemasterProfilePublicationEqual(const RemasterProfile &a,const RemasterProfile &b)
{
	const auto settings=[](const RemasterProfile &p){return std::tie(p.schemaVersion,p.gameTitle,p.romSha256,
		p.lightingCoordinateScale,p.cameraDirection,p.indirectBounceCount,p.indirectRoughness,p.reflectanceBoost,
		p.linkLampBrightness,p.originalSceneContribution,p.heightPreviewMultiplier,p.upperFloorHeight,p.samplesPerFrame,
		p.representativeEmitters,p.hybridDirect,p.legacySampleAccumulation,p.areaLights,p.areaSceneSettings,
		p.authoredOverworldOffsets,p.overworldOffsets,p.overworldBackdropFloors,p.overworldTerrain,p.offscreenRepresentativeEmitters,p.roomOffsets);};
	const auto mapEqual=[](const auto &x,const auto &y,const auto &equal){
		return x.size()==y.size() && std::equal(x.begin(),x.end(),y.begin(),[&](const auto &u,const auto &v){
			return u.first==v.first && equal(u.second,v.second);});
	};
	const auto byFields=[](const auto &fields){return [fields](const auto &x,const auto &y){return fields(x)==fields(y);};};
	const auto geometry=[](const RemasterGeometryLayers &g){return std::tie(g.height,g.normalXyz,g.hasHeight,g.hasNormals,g.heightSampling);};
	if(settings(a)!=settings(b) || a.rules.size()!=b.rules.size() || a.obstacleGroups.size()!=b.obstacleGroups.size())return false;
	if(a.calculatedOverworldHeights!=b.calculatedOverworldHeights &&
		(!a.calculatedOverworldHeights || !b.calculatedOverworldHeights || a.calculatedOverworldHeights->values!=b.calculatedOverworldHeights->values))return false;
	if(!mapEqual(a.materials,b.materials,byFields([](const RemasterMaterial &m){return std::tie(m.name,m.surfaceClass,
		m.diffuseReflectance,m.roughness,m.metalness,m.specularLevel,m.zMin,m.zMax,m.receivesGi,m.castsShadow,m.hasDiffuseReflectance);})) ||
		!mapEqual(a.assetGroups,b.assetGroups,byFields([](const RemasterAssetGroup &g){return std::tie(g.name,g.tileIds,g.material);})) ||
		!mapEqual(a.contextBindings,b.contextBindings,byFields([](const RemasterContextBinding &v){return std::tie(v.tile,v.name);})) ||
		!mapEqual(a.northWallRamps,b.northWallRamps,byFields([](const RemasterNorthWallRamp &v){return std::tie(v.tile,v.baseThirds,v.originalPin,v.flips,v.stretch);})) ||
		!mapEqual(a.tileContexts,b.tileContexts,[&](const auto &x,const auto &y){return mapEqual(x,y,[&](const auto &u,const auto &v){
			return geometry(u)==geometry(v) && u.normalIgnoreTileTransform==v.normalIgnoreTileTransform &&
				u.directLightingOppositeFacing==v.directLightingOppositeFacing;});}))return false;
	const auto assetFields=[](const RemasterAssetMetadata &m){return std::tie(m.tileId,m.tileRole,m.doorframeMask,m.hasDoorframeMask,
		m.doorwaySupport,m.doorwaySupportDirection,m.hasTileSemantics,m.tileSemanticNormals,m.tileSemanticCorner,
		m.tileSemanticContextDependent,m.tileSemanticWater,m.tileSemanticNote,m.materialSelectors,m.occlusion,m.emissionRgba,
		m.emissionColorMask,m.emissionDepth,m.emissionOmnidirectional,m.combineEmitters,m.hasMaterialSelectors,m.hasOcclusion,
		m.hasEmission,m.directLightingOppositeFacing,m.normalIgnoreTileTransform,m.geometryByFacing,m.geometryByFlip);};
	if(!mapEqual(a.assets,b.assets,[&](const auto &x,const auto &y){
		if(assetFields(x)!=assetFields(y) || geometry(x)!=geometry(y))return false;
		for(unsigned i=0;i<4;++i)if(geometry(x.facingGeometry[i])!=geometry(y.facingGeometry[i]) ||
			geometry(x.flipGeometry[i])!=geometry(y.flipGeometry[i]))return false;
		return true;
	}))return false;
	if(!std::equal(a.rules.begin(),a.rules.end(),b.rules.begin(),byFields([](const RemasterProfileRule &r){return std::tie(
		r.tileHash,r.assetGroup,r.material,r.tileId,r.source,r.sourceIndex,r.palette,r.specificity,r.hasTileHash,r.hasAssetGroup,
		r.hasSource,r.hasSourceIndex,r.hasPalette); })))return false;
	const auto memberEqual=byFields([](const RemasterObstacleMember &m){return std::tie(m.tileId,m.x,m.y,m.z,m.hflip,m.vflip,m.supportContact);});
	return std::equal(a.obstacleGroups.begin(),a.obstacleGroups.end(),b.obstacleGroups.begin(),[&](const auto &x,const auto &y){
		return x.name==y.name && x.spriteAssembly==y.spriteAssembly && x.movable==y.movable && x.members.size()==y.members.size() &&
			std::equal(x.members.begin(),x.members.end(),y.members.begin(),memberEqual);
	});
}

// Shared by native edits and Undo/Redo. Preserve intentional baseline sections,
// but do not leave a new default-only section after returning to inheritance.
inline void S9xRemasterSetAreaOffscreenRepresentatives(RemasterProfile &profile,
	const std::string &key, int count, bool baselineSectionPresent)
{
	auto &stored = profile.areaSceneSettings[key];
	stored.offscreenRepresentativeEmitters = count;
	if (!baselineSectionPresent && stored == RemasterAreaSceneSettings{}) profile.areaSceneSettings.erase(key);
}

inline RemasterAreaSceneSettings S9xRemasterAreaSceneSettings(const RemasterProfile &profile, RemasterAreaContext area)
{
	RemasterAreaSceneSettings settings;
	const auto found = profile.areaSceneSettings.find(S9xRemasterAreaSceneKey(area));
	if (found != profile.areaSceneSettings.end()) settings = found->second;
	if (!area.valid()) settings.originalSceneContribution = profile.originalSceneContribution;
	if (settings.representativeEmitters < 0) settings.representativeEmitters = profile.representativeEmitters;
	if (settings.offscreenRepresentativeEmitters < 0) settings.offscreenRepresentativeEmitters =
		profile.offscreenRepresentativeEmitters < 0 ? 1 : profile.offscreenRepresentativeEmitters;
	if (settings.reflectanceBoost < 0) settings.reflectanceBoost = profile.reflectanceBoost;
	return settings;
}

inline RemasterDirectionalLight S9xRemasterAreaLight(const RemasterProfile &profile, RemasterAreaContext area)
{
	const auto found = profile.areaLights.find(S9xRemasterAreaKey(area.id));
	if (area.valid() && found != profile.areaLights.end()) return found->second;
	RemasterDirectionalLight light = S9xRemasterDefaultAreaLight(area.id < 320);
	light.enabled = area.valid() && !area.romDark; return light;
}

// Scene Controls change these small values without replacing the tile atlas.
struct RemasterSceneSettings
{
	uint32_t schemaVersion = 0;
	float lightingCoordinateScale = 16.0f;
	std::array<float, 3> cameraDirection = {{ 0.0f, 0.0f, -1.0f }};
	uint8_t indirectBounceCount = 0;
	float indirectRoughness = 1.0f;
	float reflectanceBoost = 0.0f;
	float linkLampBrightness = 200.0f;
	float originalSceneContribution = 0.65f;
	uint8_t heightPreviewMultiplier = 8;
	uint8_t upperFloorHeight = 0;
	uint8_t samplesPerFrame = 1;
	uint8_t representativeEmitters = 0;
	int offscreenRepresentativeEmitters = 1;
	RemasterHybridDirectSettings hybridDirect;
};

inline RemasterSceneSettings S9xRemasterGetSceneSettings (const RemasterProfile &profile)
{
	return { profile.schemaVersion, profile.lightingCoordinateScale, profile.cameraDirection,
		profile.indirectBounceCount, profile.indirectRoughness, profile.reflectanceBoost, profile.linkLampBrightness,
		profile.originalSceneContribution, profile.heightPreviewMultiplier, profile.upperFloorHeight, profile.samplesPerFrame,
		profile.representativeEmitters, profile.offscreenRepresentativeEmitters, profile.hybridDirect };
}

inline void S9xRemasterApplySceneSettings (RemasterProfile &profile, const RemasterSceneSettings &settings)
{
	profile.schemaVersion = settings.schemaVersion;
	profile.lightingCoordinateScale = settings.lightingCoordinateScale;
	profile.cameraDirection = settings.cameraDirection;
	profile.indirectBounceCount = settings.indirectBounceCount;
	profile.indirectRoughness = settings.indirectRoughness;
	profile.reflectanceBoost = settings.reflectanceBoost;
	profile.linkLampBrightness = settings.linkLampBrightness;
	profile.originalSceneContribution = settings.originalSceneContribution;
	profile.heightPreviewMultiplier = settings.heightPreviewMultiplier;
	profile.upperFloorHeight = settings.upperFloorHeight;
	profile.samplesPerFrame = settings.samplesPerFrame;
	profile.representativeEmitters = settings.representativeEmitters;
	profile.offscreenRepresentativeEmitters = settings.offscreenRepresentativeEmitters;
	profile.hybridDirect = settings.hybridDirect;
}

inline bool S9xRemasterSceneSettingsEqual (const RemasterSceneSettings &a, const RemasterSceneSettings &b)
{
	return a.schemaVersion == b.schemaVersion &&
		a.lightingCoordinateScale == b.lightingCoordinateScale &&
		a.cameraDirection == b.cameraDirection &&
		a.indirectBounceCount == b.indirectBounceCount &&
		a.indirectRoughness == b.indirectRoughness &&
		a.reflectanceBoost == b.reflectanceBoost &&
		a.linkLampBrightness == b.linkLampBrightness &&
		a.originalSceneContribution == b.originalSceneContribution &&
		a.heightPreviewMultiplier == b.heightPreviewMultiplier &&
		a.upperFloorHeight == b.upperFloorHeight &&
		a.samplesPerFrame == b.samplesPerFrame &&
		a.representativeEmitters == b.representativeEmitters &&
		a.offscreenRepresentativeEmitters == b.offscreenRepresentativeEmitters && a.hybridDirect == b.hybridDirect;
}

struct RemasterProfileDiagnostic
{
	size_t line = 0;
	std::string message;
};

struct RemasterProfileMatchContext
{
	RemasterTileContentId tileId;
	RemasterSourceType source = RemasterSourceType::Backdrop;
	uint8_t sourceIndex = 0;
	uint8_t palette = 0;
};

enum class RemasterProfileMatchStatus : uint8_t
{
	NoMatch,
	Matched,
	Ambiguous
};

struct RemasterProfileMatch
{
	RemasterProfileMatchStatus status = RemasterProfileMatchStatus::NoMatch;
	const RemasterMaterial *material = nullptr;
	const RemasterAssetGroup *assetGroup = nullptr;
	const RemasterProfileRule *rule = nullptr;
	std::vector<size_t> conflictingRuleLines;
};

namespace RemasterProfileParsing
{
	inline std::string Trim (const std::string &value)
	{
		size_t begin = value.find_first_not_of(" \t\r\n");
		if (begin == std::string::npos)
			return std::string();
		size_t end = value.find_last_not_of(" \t\r\n");
		return value.substr(begin, end - begin + 1);
	}

	inline std::string StripComment (const std::string &line)
	{
		bool quoted = false;
		size_t backslashes = 0;
		for (size_t i = 0; i < line.size(); i++)
		{
			if (line[i] == '"' && backslashes % 2 == 0)
				quoted = !quoted;
			else if (line[i] == '#' && !quoted)
				return line.substr(0, i);
			backslashes = line[i] == '\\' ? backslashes + 1 : 0;
		}
		return line;
	}

	inline bool ParseString (const std::string &value, std::string &parsed)
	{
		if (value.size() < 2 || value.front() != '"' || value.back() != '"')
			return false;
		parsed.clear();
		for (size_t i = 1; i + 1 < value.size(); i++)
		{
			if (value[i] == '"')
				return false;
			if (value[i] == '\\')
			{
				if (++i + 1 >= value.size())
					return false;
				if (value[i] == 'n') { parsed.push_back('\n'); continue; }
				if (value[i] == 'r') { parsed.push_back('\r'); continue; }
				if (value[i] == 't') { parsed.push_back('\t'); continue; }
				if (value[i] != '\\' && value[i] != '"') return false;
			}
			parsed.push_back(value[i]);
		}
		return true;
	}

	inline bool ParseUnsigned (const std::string &value, uint32_t &parsed)
	{
		if (value.empty())
			return false;
		char *end = nullptr;
		errno = 0;
		unsigned long result = std::strtoul(value.c_str(), &end, 10);
		if (errno || !end || *end || result > std::numeric_limits<uint32_t>::max())
			return false;
		parsed = static_cast<uint32_t>(result);
		return true;
	}

	inline bool ParseFloat (const std::string &value, float &parsed)
	{
		if (value.empty())
			return false;
		char *end = nullptr;
		errno = 0;
		float result = std::strtof(value.c_str(), &end);
		if (errno || !end || *end || !std::isfinite(result))
			return false;
		parsed = result;
		return true;
	}

	inline bool ParseFloat3 (const std::string &value, std::array<float, 3> &parsed)
	{
		if (value.size() < 2 || value.front() != '[' || value.back() != ']')
			return false;
		std::string body = value.substr(1, value.size() - 2);
		size_t offset = 0;
		for (size_t component = 0; component < parsed.size(); component++)
		{
			size_t comma = body.find(',', offset);
			if ((component + 1 < parsed.size()) != (comma != std::string::npos))
				return false;
			std::string item = Trim(body.substr(offset, comma == std::string::npos ? comma : comma - offset));
			if (!ParseFloat(item, parsed[component]))
				return false;
			offset = comma == std::string::npos ? body.size() : comma + 1;
		}
		return offset == body.size();
	}

	inline bool ParseBool (const std::string &value, bool &parsed)
	{
		if (value == "true")
		{
			parsed = true;
			return true;
		}
		if (value == "false")
		{
			parsed = false;
			return true;
		}
		return false;
	}

	inline bool ParseDoorframeMask (const std::string &value, uint64_t &parsed)
	{
		std::string hex;
		if (!ParseString(value, hex) || hex.size() != 16) return false;
		uint64_t mask = 0;
		for (char c : hex)
		{
			if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
			mask = (mask << 4) | (c <= '9' ? c - '0' : c - 'a' + 10);
		}
		parsed = mask;
		return true;
	}

	inline bool ParseStringArray (const std::string &value, std::vector<std::string> &parsed)
	{
		if (value.size() < 2 || value.front() != '[' || value.back() != ']')
			return false;
		parsed.clear();
		std::string body = Trim(value.substr(1, value.size() - 2));
		if (body.empty())
			return true;
		size_t offset = 0;
		while (offset < body.size())
		{
			size_t begin = body.find_first_not_of(" \t", offset);
			if (begin == std::string::npos || body[begin] != '"')
				return false;
			size_t end = begin + 1;
			size_t backslashes = 0;
			while (end < body.size())
			{
				if (body[end] == '"' && backslashes % 2 == 0)
					break;
				backslashes = body[end] == '\\' ? backslashes + 1 : 0;
				end++;
			}
			if (end == body.size())
				return false;
			std::string item;
			if (!ParseString(body.substr(begin, end - begin + 1), item))
				return false;
			parsed.push_back(item);
			offset = end + 1;
			size_t next = body.find_first_not_of(" \t", offset);
			if (next == std::string::npos)
				break;
			if (body[next] != ',')
				return false;
			offset = next + 1;
			if (body.find_first_not_of(" \t", offset) == std::string::npos)
				return false;
		}
		return true;
	}

	inline bool ParseByteArray (const std::string &value, std::vector<uint8_t> &parsed)
	{
		if (value.size() < 2 || value.front() != '[' || value.back() != ']')
			return false;
		parsed.clear();
		const char *cursor = value.c_str() + 1;
		const char *end = value.c_str() + value.size() - 1;
		auto skipSpace = [&cursor, end] {
			while (cursor < end && (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' || *cursor == '\n'))
				cursor++;
		};
		skipSpace();
		while (cursor < end)
		{
			char *numberEnd = nullptr;
			errno = 0;
			const unsigned long number = std::strtoul(cursor, &numberEnd, 10);
			if (errno || numberEnd == cursor || number > 255 || numberEnd > end)
				return false;
			parsed.push_back(static_cast<uint8_t>(number));
			cursor = numberEnd;
			skipSpace();
			if (cursor == end)
				return true;
			if (*cursor++ != ',')
				return false;
			skipSpace();
			if (cursor == end)
				return false;
		}
		return true;
	}

	inline bool ParseHeightArray (const std::string &value, std::vector<int16_t> &parsed, uint32_t schema)
	{
		if (value.size() < 2 || value.front() != '[' || value.back() != ']') return false;
		parsed.clear();
		const char *cursor = value.c_str() + 1, *end = value.c_str() + value.size() - 1;
		auto space = [&] { while (cursor < end && std::isspace(static_cast<unsigned char>(*cursor))) ++cursor; };
		space();
		while (cursor < end)
		{
			char *next = nullptr; errno = 0;
			const long number = std::strtol(cursor, &next, 10);
			if (errno || next == cursor || next > end || number < (schema >= 27 ? -32768 : 0) ||
				number > (schema >= 27 ? 32767 : 255)) return false;
			parsed.push_back(static_cast<int16_t>(number)); cursor = next; space();
			if (cursor == end) return true;
			if (*cursor++ != ',') return false;
			space(); if (cursor == end) return false;
		}
		return true;
	}

	inline bool ParseTileId (const std::string &value, RemasterTileContentId &id)
	{
		if (value.size() != 24 || value.compare(0, 3, "v1:") || value.compare(4, 4, "bpp:"))
			return false;
		if (value[3] != '2' && value[3] != '4' && value[3] != '8')
			return false;
		uint64_t hash = 0;
		for (size_t i = 8; i < value.size(); i++)
		{
			char c = value[i];
			uint8_t digit;
			if (c >= '0' && c <= '9')
				digit = c - '0';
			else if (c >= 'a' && c <= 'f')
				digit = c - 'a' + 10;
			else
				return false;
			hash = (hash << 4) | digit;
		}
		id.hashVersion = 1;
		id.bitDepth = value[3] - '0';
		id.hash = hash;
		return true;
	}

	inline bool IsName (const std::string &value)
	{
		if (value.empty())
			return false;
		for (char c : value)
			if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
				!(c >= '0' && c <= '9') && c != '_' && c != '-')
				return false;
		return true;
	}

	inline bool ParseSurfaceClass (const std::string &value, RemasterSurfaceClass &surfaceClass)
	{
		static const std::map<std::string, RemasterSurfaceClass> classes = {
			{ "unclassified", RemasterSurfaceClass::Unclassified },
			{ "floor", RemasterSurfaceClass::Floor },
			{ "wall_face", RemasterSurfaceClass::WallFace },
			{ "wall_top", RemasterSurfaceClass::WallTop },
			{ "character", RemasterSurfaceClass::Character },
			{ "prop", RemasterSurfaceClass::Prop },
			{ "effect", RemasterSurfaceClass::Effect },
			{ "user_interface", RemasterSurfaceClass::UserInterface }
		};
		auto found = classes.find(value);
		if (found == classes.end())
			return false;
		surfaceClass = found->second;
		return true;
	}

	inline bool ParseSource (const std::string &value, RemasterSourceType &source)
	{
		if (value == "background")
			source = RemasterSourceType::Background;
		else if (value == "object")
			source = RemasterSourceType::Object;
		else if (value == "backdrop")
			source = RemasterSourceType::Backdrop;
		else
			return false;
		return true;
	}

	inline bool ParseHeightSampling (const std::string &value, RemasterHeightSampling &sampling)
	{
		if (value == "nearest")
			sampling = RemasterHeightSampling::Nearest;
		else if (value == "linear")
			sampling = RemasterHeightSampling::Linear;
		else
			return false;
		return true;
	}
}

inline bool S9xRemasterValidateObstacleGroups(const std::vector<RemasterObstacleGroup> &groups,
	std::vector<RemasterProfileDiagnostic> &diagnostics)
{
	const size_t before=diagnostics.size();
	if(groups.size()>4096)diagnostics.push_back({0,"at most 4096 obstacle groups are supported"});
	std::set<std::string> names;
	for(size_t g=0;g<groups.size();g++) {
		const auto &group=groups[g];bool contact=false;
		auto fail=[&](const std::string &s){diagnostics.push_back({0,"obstacle group '"+group.name+"': "+s});};
		if(!RemasterProfileParsing::IsName(group.name) || !names.insert(group.name).second)fail("invalid or duplicate name");
		if(group.members.empty() || group.members.size()>4096)fail("requires 1..4096 members");
		std::set<std::pair<int,int>> positions;
		int minX=63,minY=63,maxX=-63,maxY=-63;
		for(const auto &m:group.members) {
			if(m.tileId.hashVersion!=1 || (m.tileId.bitDepth!=2 && m.tileId.bitDepth!=4 && m.tileId.bitDepth!=8))fail("invalid tile identity");
			if(m.x < -63 || m.x>63 || m.y < -63 || m.y>63 || m.z < -4095 || m.z>4095)fail("coordinate or signed Z out of range");
			if(!positions.insert({m.x,m.y}).second)fail("duplicate member position");
			// Identities are reusable artwork, not ownership. Complete placed
			// footprints establish ownership; competing complete claims reject.
			minX=std::min(minX,m.x);maxX=std::max(maxX,m.x);minY=std::min(minY,m.y);maxY=std::max(maxY,m.y);
			contact|=m.supportContact;
		}
		if(maxX-minX>=64 || maxY-minY>=64)fail("footprint exceeds room dimensions");
		if(!contact)fail("requires an explicit support_contact");
	}
	return diagnostics.size()==before;
}

inline bool S9xRemasterParseProfile (const std::string &text, RemasterProfile &profile,
	std::vector<RemasterProfileDiagnostic> &diagnostics)
{
	using namespace RemasterProfileParsing;
	enum class Section { Root, Game, LightingSpace, Material, AssetGroup, Asset, Rule, ObstacleGroup, ObstacleMember, Area, AreaScene, Context, Binding, OverworldPlacement, OverworldOffset, OverworldTerrain, OverworldBackdropFloor, RoomOffset };
	Section section = Section::Root;
	RemasterProfile parsed;
	bool hasLightingSpace = false;
	bool hasIndirectRoughness = false;
	bool hasSceneSampling = false;
	bool hasReflectanceBoost = false;
	bool hasLinkLampBrightness = false;
	bool hasCameraDirection = false;
	bool hasHeightPreviewMultiplier = false;
	bool hasUpperFloorHeight = false;
	RemasterMaterial *material = nullptr;
	RemasterAssetGroup *group = nullptr;
	RemasterAssetMetadata *asset = nullptr;
	RemasterProfileRule *rule = nullptr;
	RemasterObstacleMember *obstacleMember = nullptr;
	size_t obstacleIndex = 0;
	std::string areaKey;
	struct ContextRecord { RemasterTileContentId tile; std::string name; RemasterTileContext geometry; };
	std::vector<ContextRecord> contexts;
	std::vector<std::pair<RemasterContextLocation, RemasterContextBinding>> bindings;
	struct OffsetRecord { RemasterContextLocation at; int16_t offset = 0; std::set<std::string> keys; };
	std::vector<OffsetRecord> offsets, backdropFloors;
	struct RoomOffsetRecord { RemasterContextLocation at; RemasterRoomOffset value; std::set<std::string> keys; };
	std::vector<RoomOffsetRecord> roomOffsets;
	struct TerrainRecord { RemasterContextLocation at; RemasterTerrainOffset value; std::set<std::string> keys; };
	std::vector<TerrainRecord> terrain;
	std::map<std::string, std::set<std::string>> seenKeys;
	diagnostics.clear();

	auto fail = [&diagnostics] (size_t line, const std::string &message) {
		diagnostics.push_back({ line, message });
	};
	auto parseNamedSection = [&fail] (const std::string &header, const std::string &prefix,
		size_t line, std::string &name) {
		if (header.compare(0, prefix.size(), prefix) || header.back() != ']')
			return false;
		name = header.substr(prefix.size(), header.size() - prefix.size() - 1);
		if (!IsName(name))
		{
			fail(line, "invalid section name");
			return false;
		}
		return true;
	};

	std::istringstream input(text);
	std::string rawLine;
	size_t lineNumber = 0;
	while (std::getline(input, rawLine))
	{
		lineNumber++;
		std::string line = Trim(StripComment(rawLine));
		if (line.empty())
			continue;
		if (line.front() == '[')
		{
			material = nullptr;
			group = nullptr;
			asset = nullptr;
			rule = nullptr;
			obstacleMember = nullptr;
			if (line == "[[room_offsets]]") {
				section = Section::RoomOffset;
				if(roomOffsets.size()>=320u*8192u){fail(lineNumber,"too many room offsets");return false;}
				roomOffsets.emplace_back();
			}
			else if (line == "[[overworld_terrain]]") {
				section=Section::OverworldTerrain;
				if(terrain.size()>=1048576){fail(lineNumber,"too many terrain offsets");return false;}
				terrain.emplace_back();
			}
			else if (line == "[overworld_placement]") section = Section::OverworldPlacement;
			else if (line == "[[overworld_offsets]]" || line == "[[overworld_backdrop_floors]]") {
				const bool backdrop = line == "[[overworld_backdrop_floors]]";
				section = backdrop ? Section::OverworldBackdropFloor : Section::OverworldOffset;
				auto &records = backdrop ? backdropFloors : offsets;
				if (records.size() >= 1048576) { fail(lineNumber, "too many overworld offsets"); return false; }
				records.emplace_back();
			}
			else if (line == "[[context_bindings]]") { section = Section::Binding; bindings.emplace_back(); }
			else if (line == "[[tile_contexts]]")
			{
				section = Section::Context; contexts.emplace_back();
			}
			else if (line == "[game]")
				section = Section::Game;
			else if (line == "[lighting_space]")
			{
				section = Section::LightingSpace;
				hasLightingSpace = true;
			}
			else if (line == "[[obstacle_groups]]")
			{
				section=Section::ObstacleGroup;parsed.obstacleGroups.emplace_back();
				obstacleIndex=parsed.obstacleGroups.size();
			}
			else if (line == "[[obstacle_groups.members]]")
			{
				if(!obstacleIndex) { fail(lineNumber,"obstacle member requires preceding obstacle group");continue; }
				section=Section::ObstacleMember;
				parsed.obstacleGroups[obstacleIndex-1].members.emplace_back();
				obstacleMember=&parsed.obstacleGroups[obstacleIndex-1].members.back();
			}
			else if (line == "[[rules]]")
			{
				section = Section::Rule;
				parsed.rules.emplace_back();
				rule = &parsed.rules.back();
				rule->line = lineNumber;
			}
			else if (line == "[[assets]]")
			{
				section = Section::Asset;
				RemasterTileContentId placeholder;
				placeholder.hash = UINT64_MAX - lineNumber;
				asset = &parsed.assets[placeholder];
				asset->tileId = placeholder;
			}
			else
			{
				std::string name;
				if (parseNamedSection(line, "[area_scene_settings.", lineNumber, name))
				{
					section = Section::AreaScene; areaKey = name;
					if (name != "overworld" && (!S9xRemasterValidAreaKey(name) || name.compare(0, 5, "room_"))) fail(lineNumber, "invalid area scene key");
					if (!parsed.areaSceneSettings.emplace(name, RemasterAreaSceneSettings{}).second) fail(lineNumber, "duplicate area scene settings");
				}
				else if (parseNamedSection(line, "[area_lights.", lineNumber, name))
				{
					section = Section::Area; areaKey = name;
					if (!S9xRemasterValidAreaKey(name)) fail(lineNumber, "invalid area light key");
					if (!parsed.areaLights.emplace(name, S9xRemasterDefaultAreaLight(name.compare(0, 5, "room_") == 0)).second) fail(lineNumber, "duplicate area light");
				}
				else if (parseNamedSection(line, "[materials.", lineNumber, name))
				{
					if (parsed.materials.count(name))
						fail(lineNumber, "duplicate material '" + name + "'");
					else
					{
						section = Section::Material;
						material = &parsed.materials[name];
						material->name = name;
					}
				}
				else if (parseNamedSection(line, "[asset_groups.", lineNumber, name))
				{
					if (parsed.assetGroups.count(name))
						fail(lineNumber, "duplicate asset group '" + name + "'");
					else
					{
						section = Section::AssetGroup;
						group = &parsed.assetGroups[name];
						group->name = name;
					}
				}
				else if (diagnostics.empty() || diagnostics.back().line != lineNumber)
					fail(lineNumber, "unknown section");
			}
			continue;
		}

		size_t equals = line.find('=');
		if (equals == std::string::npos)
		{
			fail(lineNumber, "expected key = value");
			continue;
		}
		std::string key = Trim(line.substr(0, equals));
		std::string value = Trim(line.substr(equals + 1));
		std::string keyScope = std::to_string(static_cast<int>(section));
		if (section == Section::Context) keyScope += ":" + std::to_string(contexts.size());
		if (section == Section::Binding) keyScope += ":" + std::to_string(bindings.size());
		if (section == Section::OverworldOffset) keyScope += ":" + std::to_string(offsets.size());
		if (section == Section::RoomOffset) keyScope += ":" + std::to_string(roomOffsets.size());
		if (section == Section::OverworldBackdropFloor) keyScope += ":" + std::to_string(backdropFloors.size());
		if (section == Section::OverworldTerrain) keyScope += ":" + std::to_string(terrain.size());
		if (section == Section::Area || section == Section::AreaScene) keyScope += ":" + areaKey;
		if (material)
			keyScope += ":" + material->name;
		if (group)
			keyScope += ":" + group->name;
		if (rule)
			keyScope += ":" + std::to_string(parsed.rules.size());
		if (asset)
			keyScope += ":" + std::to_string(parsed.assets.size());
		if(section==Section::ObstacleGroup || section==Section::ObstacleMember) {
			keyScope+=":"+std::to_string(obstacleIndex);
			if(obstacleMember)keyScope+=":"+std::to_string(parsed.obstacleGroups[obstacleIndex-1].members.size());
		}
		if (!seenKeys[keyScope].insert(key).second)
		{
			fail(lineNumber, "duplicate key '" + key + "'");
			continue;
		}

		std::string stringValue;
		uint32_t unsignedValue = 0;
		bool valid = true;
		switch (section)
		{
		case Section::OverworldTerrain:
		{
			auto &r=terrain.back();r.keys.insert(key);
			if(key=="world") {valid=ParseString(value,stringValue)&&(stringValue=="light"||stringValue=="dark");if(valid)r.at.area=stringValue=="light"?320:321;}
			else if(key=="normal_offset")valid=ParseFloat3(value,r.value.normal);
			else if(key=="normal_offsets") {
				valid=parsed.schemaVersion>=39 && value.size()>2 && value.front()=='[' && value.back()==']';
				std::istringstream items(valid?value.substr(1,value.size()-2):"");std::string item;unsigned count=0;
				while(std::getline(items,item,',')){float n;if(count>=192 || !ParseFloat(Trim(item),n)){valid=false;break;}r.value.pixelNormals[count++]=n;}
				valid=valid&&count==192;r.value.hasPixelNormals=valid;
			}
			else if(key=="height_offset") {
				valid=value.size()>2 && value.front()=='[' && value.back()==']';
				std::istringstream items(valid?value.substr(1,value.size()-2):"");std::string item;unsigned count=0;
				while(std::getline(items,item,',')){float h;if(count>=64 || !ParseFloat(Trim(item),h)){valid=false;break;}r.value.height[count++]=h;}
				valid=valid&&count==64;r.value.hasHeight=valid;
			} else if(key=="background"||key=="x"||key=="y") {
				valid=ParseUnsigned(value,unsignedValue)&&unsignedValue<=(key=="background"?1u:8191u);
				if(valid){if(key=="background")r.at.background=unsignedValue;else if(key=="x")r.at.x=unsignedValue;else r.at.y=unsignedValue;}
			} else valid=false;
			if(!valid)fail(lineNumber,"invalid terrain offset");break;
		}
		case Section::OverworldPlacement:
			if (key != "mode" || !ParseString(value, stringValue) ||
				(stringValue != "authored_overworld_offsets" && stringValue != "legacy")) fail(lineNumber, "invalid overworld placement mode");
			else parsed.authoredOverworldOffsets = stringValue == "authored_overworld_offsets";
			break;
		case Section::RoomOffset:
		{
			auto &r = roomOffsets.back(); r.keys.insert(key);
			const auto decimal=[&](const std::string &s){return !s.empty() && (s.size()==1 || s.front()!='0') &&
				s.find_first_not_of("0123456789")==std::string::npos && ParseUnsigned(s,unsignedValue);};
			if (key=="tile_hash") valid=ParseString(value,stringValue) && ParseTileId(stringValue,r.value.tile) && r.value.tile.bitDepth==4;
			else if (key=="hflip") valid=ParseBool(value,r.value.hflip);
			else if (key=="vflip") valid=ParseBool(value,r.value.vflip);
			else if (key=="offset") {
				const bool negative=!value.empty() && value.front()=='-';
				valid=decimal(negative?value.substr(1):value) && unsignedValue<=32767 && (negative || unsignedValue!=255);
				if(valid)r.value.offset=negative?-int(unsignedValue):int(unsignedValue);
			} else if(key=="room" || key=="background" || key=="x" || key=="y") {
				valid=decimal(value) && unsignedValue<=(key=="room"?319u:key=="background"?1u:63u);
				if(valid) { if(key=="room")r.at.area=unsignedValue;else if(key=="background")r.at.background=unsignedValue;
					else if(key=="x")r.at.x=unsignedValue;else r.at.y=unsignedValue; }
			} else valid=false;
			if(!valid)fail(lineNumber,"invalid room offset field '"+key+"' (base 255 is reserved)");
			break;
		}
		case Section::OverworldOffset:
		case Section::OverworldBackdropFloor:
		{
			const bool backdrop = section == Section::OverworldBackdropFloor;
			auto &r = backdrop ? backdropFloors.back() : offsets.back(); r.keys.insert(key);
			if (backdrop) r.at.background = 1;
			if (key == "world") {
				valid = ParseString(value, stringValue) && (stringValue == "light" || stringValue == "dark");
				if (valid) r.at.area = stringValue == "light" ? 320 : 321;
			} else if (key == "offset") {
				std::vector<int16_t> v;
				valid = ParseHeightArray("[" + value + "]", v, 27) && v.size() == 1 && v[0] != -32768;
				if (valid) r.offset = v[0];
			} else if ((!backdrop && key == "background") || key == "x" || key == "y") {
				valid = ParseUnsigned(value, unsignedValue) && unsignedValue <= (key == "background" ? 1u : 8191u);
				if (valid) { if (key == "x") r.at.x = unsignedValue; else if (key == "y") r.at.y = unsignedValue; else r.at.background = unsignedValue; }
			} else valid = false;
			if (!valid) fail(lineNumber, "invalid scalar overworld offset");
			break;
		}
		case Section::Binding:
		{
			auto &b = bindings.back();
			if (key == "tile_hash") valid = ParseString(value, stringValue) && ParseTileId(stringValue, b.second.tile);
			else if (key == "context") valid = ParseString(value, b.second.name) && S9xRemasterValidContextName(b.second.name);
			else if (key == "area" || key == "x" || key == "y" || key == "background") {
				valid = ParseUnsigned(value, unsignedValue) && unsignedValue <= (key == "area" ? 321u : key == "background" ? 3u : 8191u);
				if (valid) { if (key == "area") b.first.area = unsignedValue; else if (key == "x") b.first.x = unsignedValue;
					else if (key == "y") b.first.y = unsignedValue; else b.first.background = unsignedValue; }
			} else valid = false;
			if (!valid) fail(lineNumber, "invalid context binding value");
			break;
		}
		case Section::Context:
		{
			auto &c = contexts.back();
			if (key == "tile_hash") valid = ParseString(value, stringValue) && ParseTileId(stringValue, c.tile);
			else if (key == "name") valid = ParseString(value, c.name) && S9xRemasterValidContextName(c.name);
			else if (key == "height") {
				std::vector<int16_t> values; valid = ParseHeightArray(value, values, parsed.schemaVersion) && values.size() == 64;
				if (valid) { std::copy(values.begin(), values.end(), c.geometry.height.begin()); c.geometry.hasHeight = true; }
			}
			else if (key == "normal_xyz") {
				std::vector<uint8_t> values; valid = ParseByteArray(value, values) && values.size() == 192;
				if (valid) { std::copy(values.begin(), values.end(), c.geometry.normalXyz.begin()); c.geometry.hasNormals = true; }
			}
			else if (key == "height_sampling") {
				valid = ParseString(value, stringValue) && (stringValue == "nearest" || stringValue == "linear");
				if (valid) c.geometry.heightSampling = stringValue == "linear" ? RemasterHeightSampling::Linear : RemasterHeightSampling::Nearest;
			}
			else if (key == "normal_ignore_tile_transform") valid = ParseBool(value, c.geometry.normalIgnoreTileTransform);
			else if (key == "direct_lighting_opposite_facing") valid = ParseBool(value, c.geometry.directLightingOppositeFacing);
			else valid = false;
			if (!valid) fail(lineNumber, "invalid tile context key/value '" + key + "'");
			break;
		}
		case Section::AreaScene:
		{
			auto &settings = parsed.areaSceneSettings[areaKey];
			if (key == "offscreen_representative_emitters") {
				valid = value == "-1" || (ParseUnsigned(value, unsignedValue) && unsignedValue <= 8);
				if (valid) settings.offscreenRepresentativeEmitters = value == "-1" ? -1 : int(unsignedValue);
				if (parsed.schemaVersion < 36) fail(lineNumber, "offscreen_representative_emitters requires schema_version 36");
			}
			else if (key == "original_scene_contribution") valid = ParseFloat(value, settings.originalSceneContribution);
			else if (key == "reflectance_boost") {
				valid = ParseFloat(value, settings.reflectanceBoost) && std::isfinite(settings.reflectanceBoost) &&
					settings.reflectanceBoost >= 0 && settings.reflectanceBoost <= 8;
				if (parsed.schemaVersion < 35) fail(lineNumber, "area reflectance_boost requires schema_version 35");
			}
			else if (key == "representative_emitters") {
				valid = ParseUnsigned(value, unsignedValue) && unsignedValue <= 8;
				if (valid) settings.representativeEmitters = int(unsignedValue);
			} else valid = false;
			if (!valid) fail(lineNumber, "invalid area scene setting: " + key);
			break;
		}
		case Section::Area:
		{
			auto &light = parsed.areaLights[areaKey];
			if (key == "enabled") valid = ParseBool(value, light.enabled);
			else if (key == "direction") valid = ParseFloat3(value, light.direction);
			else if (key == "color") valid = ParseFloat3(value, light.color);
			else if (key == "brightness") valid = ParseFloat(value, light.brightness);
			else { fail(lineNumber, "unknown area light key '" + key + "'"); break; }
			if (!valid) fail(lineNumber, "invalid area light value for '" + key + "'");
			break;
		}
		case Section::ObstacleGroup:
			if(key=="name")valid=ParseString(value,parsed.obstacleGroups[obstacleIndex-1].name);
			else if(key=="sprite_assembly")valid=ParseBool(value,parsed.obstacleGroups[obstacleIndex-1].spriteAssembly);
			else if(key=="movable")valid=parsed.schemaVersion>=40 && ParseBool(value,parsed.obstacleGroups[obstacleIndex-1].movable);
			else valid=false;
			if(!valid)fail(lineNumber,"invalid obstacle group key/value");
			break;
		case Section::ObstacleMember:
			if(!obstacleMember) { fail(lineNumber,"missing obstacle member");break; }
			if(key=="tile_hash")valid=ParseString(value,stringValue) && ParseTileId(stringValue,obstacleMember->tileId);
			else if(key=="hflip")valid=ParseBool(value,obstacleMember->hflip);
			else if(key=="vflip")valid=ParseBool(value,obstacleMember->vflip);
			else if(key=="support_contact")valid=ParseBool(value,obstacleMember->supportContact);
			else if(key=="x" || key=="y" || key=="z") {
				const bool negative=!value.empty() && value[0]=='-';
				valid=ParseUnsigned(negative?value.substr(1):value,unsignedValue) && unsignedValue<=4095;
				if(valid) { const int n=negative?-int(unsignedValue):int(unsignedValue);
					if(key=="x")obstacleMember->x=n;else if(key=="y")obstacleMember->y=n;else obstacleMember->z=n; }
			} else valid=false;
			if(!valid)fail(lineNumber,"invalid obstacle member key/value '"+key+"'");
			break;
		case Section::Root:
			if (key != "schema_version")
				fail(lineNumber, "unknown root key '" + key + "'");
			else if (!ParseUnsigned(value, parsed.schemaVersion))
				fail(lineNumber, "schema_version must be an integer");
			break;
		case Section::Game:
			valid = ParseString(value, stringValue);
			if (key == "title" && valid)
				parsed.gameTitle = stringValue;
			else if (key == "rom_sha256" && valid)
				parsed.romSha256 = stringValue;
			else if (key != "title" && key != "rom_sha256")
				fail(lineNumber, "unknown game key '" + key + "'");
			else
				fail(lineNumber, key + " must be a quoted string");
			break;
		case Section::LightingSpace:
			if (key == "coordinate_scale")
			{
				if (!ParseFloat(value, parsed.lightingCoordinateScale))
					fail(lineNumber, "coordinate_scale must be a number");
			}
			else if (key == "camera_direction")
			{
				hasCameraDirection = true;
				if (!ParseFloat3(value, parsed.cameraDirection))
					fail(lineNumber, "camera_direction must contain exactly three numbers");
			}
			else if (key == "indirect_bounces")
			{
				if (!ParseUnsigned(value, unsignedValue) || unsignedValue > 16)
					fail(lineNumber, "indirect_bounces must be an integer in [0, 16]");
				else
					parsed.indirectBounceCount = static_cast<uint8_t>(unsignedValue);
			}
			else if (key == "indirect_roughness")
			{
				hasIndirectRoughness = true;
				if (!ParseFloat(value, parsed.indirectRoughness))
					fail(lineNumber, "indirect_roughness must be a number");
			}
			else if (key == "reflectance_boost")
			{
				hasReflectanceBoost = true;
				if (!ParseFloat(value, parsed.reflectanceBoost))
					fail(lineNumber, "reflectance_boost must be a number");
			}
			else if (key == "link_lamp_brightness")
			{
				hasLinkLampBrightness = true;
				if (!ParseFloat(value, parsed.linkLampBrightness))
					fail(lineNumber, "link_lamp_brightness must be a number");
			}
			else if (key == "original_scene_contribution")
			{
				hasSceneSampling = true;
				if (!ParseFloat(value, parsed.originalSceneContribution))
					fail(lineNumber, "original_scene_contribution must be a number");
			}
			else if (key == "height_preview_multiplier")
			{
				hasHeightPreviewMultiplier = true;
				if (!ParseUnsigned(value, unsignedValue) || unsignedValue < 1 || unsignedValue > 20)
					fail(lineNumber, "height_preview_multiplier must be an integer in [1, 20]");
				else
					parsed.heightPreviewMultiplier = static_cast<uint8_t>(unsignedValue);
			}
			else if (key == "upper_floor_height")
			{
				hasUpperFloorHeight = true;
				if (!ParseUnsigned(value, unsignedValue) || unsignedValue > 255)
					fail(lineNumber, "upper_floor_height must be an integer in [0, 255]");
				else
					parsed.upperFloorHeight = static_cast<uint8_t>(unsignedValue);
			}
			else if (key == "samples_per_frame")
			{
				hasSceneSampling = true;
				if (!ParseUnsigned(value, unsignedValue) || unsignedValue < 1 || unsignedValue > 128)
					fail(lineNumber, "samples_per_frame must be an integer in [1, 128]");
				else
					parsed.samplesPerFrame = static_cast<uint8_t>(unsignedValue);
			}
			else if (key == "offscreen_representative_emitters")
			{
				if (parsed.schemaVersion < 36) fail(lineNumber, "offscreen_representative_emitters requires schema_version 36");
				if (value == "-1") parsed.offscreenRepresentativeEmitters = -1;
				else if (!ParseUnsigned(value, unsignedValue) || unsignedValue > 8)
					fail(lineNumber, "offscreen_representative_emitters must be an integer in [-1, 8]");
				else parsed.offscreenRepresentativeEmitters = int(unsignedValue);
			}
			else if (key == "representative_emitters")
			{
				if (!ParseUnsigned(value, unsignedValue) || unsignedValue > 8)
					fail(lineNumber, "representative_emitters must be an integer in [0, 8]");
				else parsed.representativeEmitters = static_cast<uint8_t>(unsignedValue);
			}
			else if (key == "hybrid_direct" || key == "hybrid_direct_cutoff" || key == "hybrid_direct_tail_samples")
			{
				if (parsed.schemaVersion < 41) fail(lineNumber, "hybrid Direct requires schema_version 41");
				if (key == "hybrid_direct") {
					if (!ParseBool(value, parsed.hybridDirect.enabled)) fail(lineNumber, "hybrid_direct must be true or false");
				} else if (key == "hybrid_direct_cutoff") {
					if (!ParseFloat(value, parsed.hybridDirect.cutoff) || !S9xRemasterValidHybridDirect(parsed.hybridDirect))
						fail(lineNumber, "hybrid_direct_cutoff must be in [0.005, 0.1]");
				} else {
					if (!ParseUnsigned(value, unsignedValue) || unsignedValue < 1 || unsignedValue > 32)
						fail(lineNumber, "hybrid_direct_tail_samples must be an integer in [1, 32]");
					else parsed.hybridDirect.tailSamples = static_cast<uint8_t>(unsignedValue);
				}
			}
			else if (key == "emitter_patch_size")
			{
				// Retired setting: accept legacy profiles, but never retain or emit it.
				if (!ParseUnsigned(value, unsignedValue) || unsignedValue < 1 || unsignedValue > 5)
					fail(lineNumber, "emitter_patch_size must be an integer in [1, 5]");
			}
			else if (key == "sample_accumulation")
			{
				hasSceneSampling = true;
				// Retired in e9b351cb. Preserve source evidence for old captures and
				// benchmark identities, but omit the obsolete key when saving.
				if (!ParseBool(value, parsed.legacySampleAccumulation))
					fail(lineNumber, "sample_accumulation must be true or false");
			}
			else
				fail(lineNumber, "unknown lighting_space key '" + key + "'");
			break;
		case Section::Material:
			if (!material)
				break;
			if (key == "surface_class")
			{
				if (!ParseString(value, stringValue) || !ParseSurfaceClass(stringValue, material->surfaceClass))
					fail(lineNumber, "invalid surface_class");
			}
			else if (key == "roughness") valid = ParseFloat(value, material->roughness);
			else if (key == "diffuse_reflectance")
			{
				valid = ParseFloat3(value, material->diffuseReflectance);
				material->hasDiffuseReflectance = valid;
			}
			else if (key == "metalness") valid = ParseFloat(value, material->metalness);
			else if (key == "specular_level") valid = ParseFloat(value, material->specularLevel);
			else if (key == "z_min") valid = ParseFloat(value, material->zMin);
			else if (key == "z_max") valid = ParseFloat(value, material->zMax);
			else if (key == "receives_gi") valid = ParseBool(value, material->receivesGi);
			else if (key == "casts_shadow") valid = ParseBool(value, material->castsShadow);
			else
			{
				fail(lineNumber, "unknown material key '" + key + "'");
				break;
			}
			if (!valid)
				fail(lineNumber, "invalid value for '" + key + "'");
			break;
		case Section::AssetGroup:
			if (!group)
				break;
			if (key == "material")
			{
				if (ParseString(value, group->material))
					break;
			}
			else if (key == "tile_hashes")
			{
				std::vector<std::string> hashes;
				if (ParseStringArray(value, hashes))
				{
					for (const std::string &hash : hashes)
					{
						RemasterTileContentId id;
						if (!ParseTileId(hash, id))
						{
							valid = false;
							break;
						}
						group->tileIds.push_back(id);
					}
					if (valid)
						break;
				}
			}
			else
			{
				fail(lineNumber, "unknown asset group key '" + key + "'");
				break;
			}
			fail(lineNumber, "invalid value for '" + key + "'");
			break;
		case Section::Asset:
			if (!asset)
				break;
			if (key == "tile_hash")
			{
				RemasterTileContentId tileId;
				if (!ParseString(value, stringValue) || !ParseTileId(stringValue, tileId))
				{
					fail(lineNumber, "invalid value for 'tile_hash'");
					break;
				}
				RemasterAssetMetadata metadata = *asset;
				parsed.assets.erase(asset->tileId);
				metadata.tileId = tileId;
				auto inserted = parsed.assets.emplace(tileId, std::move(metadata));
				if (!inserted.second)
				{
					fail(lineNumber, "duplicate asset tile_hash");
					asset = nullptr;
				}
				else
					asset = &inserted.first->second;
			}
			else if (key == "tile_role")
			{
				bool valid = false;
				if (ParseString(value, stringValue))
					for (unsigned i = 0; i < static_cast<unsigned>(RemasterTileRole::Count); i++)
						if (stringValue == S9xRemasterTileRoleName(static_cast<RemasterTileRole>(i)))
						{ asset->tileRole = static_cast<RemasterTileRole>(i); valid = true; }
				if (!valid) fail(lineNumber, "tile_role must be a supported authored tile role");
				if (parsed.schemaVersion < 18) fail(lineNumber, "tile_role requires schema_version 18");
			}
			else if (key == "doorframe_mask")
			{
				asset->hasDoorframeMask = ParseDoorframeMask(value, asset->doorframeMask);
				if (!asset->hasDoorframeMask) fail(lineNumber, "doorframe_mask must be exactly 16 lowercase hexadecimal digits in a quoted string");
			}
			else if (key == "doorway_support")
			{
				if (parsed.schemaVersion < 34 || !ParseBool(value, asset->doorwaySupport))
					fail(lineNumber, "doorway_support requires schema_version 34 and a boolean");
			}
			else if (key == "doorway_support_direction")
			{
				bool valid = false;
				if (parsed.schemaVersion >= 34 && ParseString(value, stringValue))
					for (unsigned d = 1; d <= 4; d++)
						if (stringValue == S9xRemasterSupportDirectionName(static_cast<RemasterSupportDirection>(d)))
						{ asset->doorwaySupportDirection = static_cast<RemasterSupportDirection>(d); valid = true; }
				if (!valid) fail(lineNumber, "doorway_support_direction requires north, south, east, or west and schema_version 34");
			}
			else if (key == "tile_semantics_authored" || key == "tile_semantic_normals" ||
				key == "tile_semantic_corner" || key == "tile_semantic_context_dependent" || key == "tile_semantic_water" || key == "tile_semantic_note")
			{
				if (parsed.schemaVersion < 20) fail(lineNumber, "tile semantic annotation requires schema_version 20");
				if (key == "tile_semantics_authored")
				{
					if (!ParseBool(value, asset->hasTileSemantics)) fail(lineNumber, "invalid tile_semantics_authored");
				}
				else if (key == "tile_semantic_context_dependent")
				{
					if (!ParseBool(value, asset->tileSemanticContextDependent)) fail(lineNumber, "invalid tile_semantic_context_dependent");
				}
				else if (key == "tile_semantic_normals")
				{
					if (!ParseStringArray(value, asset->tileSemanticNormals)) fail(lineNumber, "invalid tile_semantic_normals");
				}
				else if (key == "tile_semantic_water")
				{
					if (!ParseBool(value, asset->tileSemanticWater)) fail(lineNumber, "invalid tile_semantic_water");
				}
				else if (key == "tile_semantic_corner")
				{
					if (!ParseString(value, asset->tileSemanticCorner)) fail(lineNumber, "invalid tile_semantic_corner");
				}
				else if (!ParseString(value, asset->tileSemanticNote)) fail(lineNumber, "invalid tile_semantic_note");
			}
			else if (key == "materials")
			{
				std::vector<std::string> selectors;
				if (!ParseStringArray(value, selectors) || selectors.size() != 64)
					fail(lineNumber, "materials must contain exactly 64 quoted names");
				else
				{
					std::copy(selectors.begin(), selectors.end(), asset->materialSelectors.begin());
					asset->hasMaterialSelectors = true;
				}
			}
			else if (key == "occlusion")
			{
				std::vector<uint8_t> coverage;
				if (!ParseByteArray(value, coverage) || coverage.size() != 64)
					fail(lineNumber, "occlusion must contain exactly 64 values in [0, 255]");
				else
				{
					std::copy(coverage.begin(), coverage.end(), asset->occlusion.begin());
					asset->hasOcclusion = true;
				}
			}
			else if (key == "height")
			{
				std::vector<int16_t> heights;
				if (!ParseHeightArray(value, heights, parsed.schemaVersion) || heights.size() != 64)
					fail(lineNumber, parsed.schemaVersion >= 27 ? "height must contain exactly 64 integers in [-32768, 32767]" : "height must contain exactly 64 values in [0, 255]");
				else
				{
					std::copy(heights.begin(), heights.end(), asset->height.begin());
					asset->hasHeight = true;
				}
			}
			else if (key == "height_sampling")
			{
				if (!ParseString(value, stringValue) || !ParseHeightSampling(stringValue, asset->heightSampling))
					fail(lineNumber, "height_sampling must be \"nearest\" or \"linear\"");
			}
			else if (key == "normal_xyz")
			{
				std::vector<uint8_t> normals;
				if (!ParseByteArray(value, normals) || normals.size() != 192)
					fail(lineNumber, "normal_xyz must contain exactly 192 values in [0, 255]");
				else
				{
					std::copy(normals.begin(), normals.end(), asset->normalXyz.begin());
					asset->hasNormals = true;
				}
			}
			else if (key == "direct_lighting_opposite_facing")
			{
				if (!ParseBool(value, asset->directLightingOppositeFacing))
					fail(lineNumber, "direct_lighting_opposite_facing must be true or false");
			}
			else if (key == "normal_ignore_tile_transform")
			{
				if (parsed.schemaVersion < 23) fail(lineNumber, "normal_ignore_tile_transform requires schema_version 23");
				if (!ParseBool(value, asset->normalIgnoreTileTransform))
					fail(lineNumber, "normal_ignore_tile_transform must be true or false");
			}
			else if (key == "geometry_by_facing")
			{
				if (parsed.schemaVersion < 24) fail(lineNumber, "geometry_by_facing requires schema_version 24");
				if (!ParseBool(value, asset->geometryByFacing)) fail(lineNumber, "geometry_by_facing must be true or false");
			}
			else if (key == "geometry_by_flip")
			{
				if (parsed.schemaVersion < 25) fail(lineNumber, "geometry_by_flip requires schema_version 25");
				if (!ParseBool(value, asset->geometryByFlip)) fail(lineNumber, "geometry_by_flip must be true or false");
			}
			else if (key.compare(0, 7, "facing_") == 0 || key.compare(0, 5, "flip_") == 0)
			{
				const bool flip = key.compare(0, 5, "flip_") == 0;
				if (parsed.schemaVersion < (flip ? 25u : 24u)) fail(lineNumber, "geometry keys require a newer schema_version");
				const char *facings[] = {"north", "south", "east", "west"};
				const char *flips[] = {"normal", "horz", "vert", "both"};
				bool recognized = false;
				for (unsigned i = 0; i < 4; i++)
				{
					const std::string prefix = std::string(flip ? "flip_" : "facing_") + (flip ? flips[i] : facings[i]) + "_";
					if (key.compare(0, prefix.size(), prefix) != 0) continue;
					auto &layers = flip ? asset->flipGeometry[i] : asset->facingGeometry[i];
					const auto suffix = key.substr(prefix.size());
					if (suffix == "height" || suffix == "normal_xyz")
					{
						recognized = true;
						std::vector<uint8_t> values;
						std::vector<int16_t> heights;
						if (suffix == "height" ? (!ParseHeightArray(value, heights, parsed.schemaVersion) || heights.size() != 64) : (!ParseByteArray(value, values) || values.size() != 192))
							fail(lineNumber, "facing geometry array has invalid size or values");
						else if (suffix == "height") { std::copy(heights.begin(), heights.end(), layers.height.begin()); layers.hasHeight = true; }
						else { std::copy(values.begin(), values.end(), layers.normalXyz.begin()); layers.hasNormals = true; }
					}
					else if (suffix == "height_sampling")
					{
						recognized = true; std::string sampling;
						if (!ParseString(value, sampling) || (sampling != "nearest" && sampling != "linear")) fail(lineNumber, "invalid facing height_sampling");
						else layers.heightSampling = sampling == "linear" ? RemasterHeightSampling::Linear : RemasterHeightSampling::Nearest;
					}
				}
				if (!recognized) fail(lineNumber, "unknown facing geometry key");
			}
			else if (key == "combine_emitters")
			{
				std::vector<std::string> hashes;
				if (!ParseStringArray(value, hashes) || hashes.empty()) fail(lineNumber, "combine_emitters requires a nonempty tile hash list");
				else for (const auto &hash : hashes) {
					RemasterTileContentId id;
					if (!ParseTileId(hash, id) || std::find(asset->combineEmitters.begin(), asset->combineEmitters.end(), id) != asset->combineEmitters.end())
						fail(lineNumber, "combine_emitters contains an invalid or duplicate tile hash");
					else asset->combineEmitters.push_back(id);
				}
			}
			else if (key == "emission_depth")
			{
				if (!ParseFloat(value, asset->emissionDepth) || asset->emissionDepth < 0 || asset->emissionDepth > 64)
					fail(lineNumber, "emission_depth must be a finite number in [0, 64] source pixels");
			}
			else if (key == "emission_omnidirectional")
			{
				if (!ParseBool(value, asset->emissionOmnidirectional))
					fail(lineNumber, "emission_omnidirectional must be a boolean");
				if (parsed.schemaVersion < 19) fail(lineNumber, "emission_omnidirectional requires schema_version 19");
			}
			else if (key == "emission_color_mask")
			{
				if (!seenKeys[keyScope].count("emission_rgba")) fail(lineNumber, "emission_color_mask must follow emission_rgba");
				std::vector<uint8_t> mask;
				if (parsed.schemaVersion < 31 || !ParseByteArray(value, mask) || mask.size() != 64 ||
					std::any_of(mask.begin(), mask.end(), [](uint8_t v) { return v > 1; }))
					fail(lineNumber, "emission_color_mask requires schema 31 and 64 booleans (0/1)");
				else { asset->emissionColorMask = 0; for (unsigned p=0;p<64;p++) asset->emissionColorMask |= uint64_t(mask[p]) << p; }
			}
			else if (key == "emission_intensity")
			{
				if (seenKeys[keyScope].count("emission_rgba") || seenKeys[keyScope].count("emission_color_mask"))
					fail(lineNumber, "emission_intensity cannot be combined with RGBA or color mask");
				std::vector<uint8_t> values;
				if (parsed.schemaVersion < 31 || !ParseByteArray(value, values) || values.size() != 64)
					fail(lineNumber, "emission_intensity requires schema 31 and 64 values in [0,255]");
				else { asset->emissionColorMask = 0; asset->hasEmission = true; for (unsigned p=0;p<64;p++) asset->emissionRgba[p*4+3] = values[p]; }
			}
			else if (key == "emission_rgba")
			{
				if (seenKeys[keyScope].count("emission_intensity")) fail(lineNumber, "emission_rgba cannot be combined with emission_intensity");
				std::vector<uint8_t> emission;
				if (!ParseByteArray(value, emission) || emission.size() != 256)
					fail(lineNumber, "emission_rgba must contain exactly 256 values in [0, 255]");
				else
				{
					std::copy(emission.begin(), emission.end(), asset->emissionRgba.begin());
					asset->hasEmission = true;
				}
			}
			else
				fail(lineNumber, "unknown asset key '" + key + "'");
			break;
		case Section::Rule:
			if (!rule)
				break;
			if (key == "tile_hash")
			{
				valid = ParseString(value, rule->tileHash) && ParseTileId(rule->tileHash, rule->tileId);
				rule->hasTileHash = valid;
			}
			else if (key == "asset_group")
			{
				valid = ParseString(value, rule->assetGroup);
				rule->hasAssetGroup = valid;
			}
			else if (key == "material") valid = ParseString(value, rule->material);
			else if (key == "source")
			{
				valid = ParseString(value, stringValue) && ParseSource(stringValue, rule->source);
				rule->hasSource = valid;
			}
			else if (key == "source_index")
			{
				valid = ParseUnsigned(value, unsignedValue) && unsignedValue <= 255;
				if (valid) rule->sourceIndex = static_cast<uint8_t>(unsignedValue);
				rule->hasSourceIndex = valid;
			}
			else if (key == "palette")
			{
				valid = ParseUnsigned(value, unsignedValue) && unsignedValue <= 7;
				if (valid) rule->palette = static_cast<uint8_t>(unsignedValue);
				rule->hasPalette = valid;
			}
			else
			{
				fail(lineNumber, "unknown rule key '" + key + "'");
				break;
			}
			if (!valid)
				fail(lineNumber, "invalid value for '" + key + "'");
			break;
		}
	}

	if (parsed.schemaVersion < 1 || parsed.schemaVersion > 43)
		fail(0, "schema_version must be an integer in [1, 43]");
	for(const auto &r:roomOffsets) {
		if(parsed.schemaVersion<43 || r.keys!=std::set<std::string>{"room","background","x","y","tile_hash","hflip","vflip","offset"} ||
			!S9xRemasterValidRoomOffset(r.at,r.value))fail(0,"room offset requires schema_version 43 and room/background/x/y/tile_hash/hflip/vflip/offset");
		else if(!parsed.roomOffsets.emplace(r.at,r.value).second)fail(0,"duplicate room offset coordinate");
	}
	for (const auto &r : backdropFloors) {
		if (parsed.schemaVersion < 42 || r.keys != std::set<std::string>{"world", "x", "y", "offset"})
			fail(0, "backdrop floor requires schema_version 42 and world/x/y/offset");
		else if (!parsed.overworldBackdropFloors.emplace(r.at, r.offset).second)
			fail(0, "duplicate overworld backdrop floor coordinate");
	}
	for(const auto &r:terrain) {
		if(parsed.schemaVersion<38 || !r.keys.count("world") || !r.keys.count("background") || !r.keys.count("x") || !r.keys.count("y") || (!r.keys.count("normal_offset")&&!r.keys.count("normal_offsets")&&!r.keys.count("height_offset")) || (r.keys.count("normal_offset")&&r.keys.count("normal_offsets")) || !S9xRemasterValidTerrainOffset(r.value))fail(0,"terrain requires schema38/39, coordinates and valid exclusive height/normal offsets");
		else if(!parsed.overworldTerrain.emplace(r.at,r.value).second)fail(0,"duplicate terrain coordinate");
	}
	if ((!offsets.empty() || seenKeys.count(std::to_string(int(Section::OverworldPlacement)))) && parsed.schemaVersion < 37)
		fail(0, "overworld placement requires schema_version 37");
	for (const auto &r : offsets) {
		if (r.keys != std::set<std::string>{"world", "background", "x", "y", "offset"}) fail(0, "overworld offset requires world/background/x/y/offset");
		else if (!parsed.overworldOffsets.emplace(r.at, r.offset).second) fail(0, "duplicate overworld coordinate");
	}
	for (auto &entry : parsed.assets) {
		auto &item = entry.second;
		if (parsed.schemaVersion < 34 && item.tileRole == RemasterTileRole::Door) item.tileRole = RemasterTileRole::Doorway;
		else if (parsed.schemaVersion < 34 && item.tileRole == RemasterTileRole::Doorway) fail(0, "doorway role requires schema_version 34");
		if (item.doorwaySupport && (item.tileRole != RemasterTileRole::Doorway || item.doorwaySupportDirection == RemasterSupportDirection::Unknown))
			fail(0, "doorway_support requires doorway role and a direction");
		if (!item.doorwaySupport && item.doorwaySupportDirection != RemasterSupportDirection::Unknown)
			fail(0, "doorway_support_direction requires doorway_support = true");
	}
	if (!parsed.areaSceneSettings.empty() && parsed.schemaVersion < 33) fail(0, "area_scene_settings requires schema_version 33");
	for (const auto &entry : parsed.areaSceneSettings)
		if (!std::isfinite(entry.second.originalSceneContribution) || entry.second.originalSceneContribution < 0 ||
			entry.second.originalSceneContribution > 1 || entry.second.representativeEmitters < -1 || entry.second.representativeEmitters > 8 ||
			!std::isfinite(entry.second.reflectanceBoost) || (entry.second.reflectanceBoost != -1 && entry.second.reflectanceBoost < 0) || entry.second.reflectanceBoost > 8)
			fail(0, "invalid area scene settings: " + entry.first);
	for (const auto &c : contexts)
	{
		if (parsed.schemaVersion < 28) fail(0, "tile contexts require schema_version 28");
		if (!c.tile.hashVersion || !S9xRemasterValidContextName(c.name)) fail(0, "tile context requires tile_hash and valid name (None is reserved)");
		if (!c.geometry.hasHeight && c.geometry.heightSampling != RemasterHeightSampling::Nearest) fail(0, "context height_sampling requires height");
		if (!parsed.tileContexts[c.tile].emplace(c.name, c.geometry).second) fail(0, "duplicate tile context name");
	}
	for (const auto &b : bindings) {
		const auto c = parsed.tileContexts.find(b.second.tile);
		if (parsed.schemaVersion < 29 || b.first.area > 321 || !b.second.tile.hashVersion ||
			c == parsed.tileContexts.end() || c->second.size() < 2 || !c->second.count(b.second.name))
			fail(0, "binding requires schema 29 and a tile with multiple named contexts");
		else if (!parsed.contextBindings.emplace(b).second) fail(0, "duplicate context location");
	}
	if (!parsed.areaLights.empty() && parsed.schemaVersion < 26) fail(0, "area_lights requires schema_version 26");
	for (const auto &entry : parsed.areaLights)
		if (!S9xRemasterValidDirectionalLight(entry.second)) fail(0, "invalid directional light: " + entry.first);
	if(!parsed.obstacleGroups.empty() && parsed.schemaVersion<22)fail(0,"obstacle_groups requires schema_version 22");
	for(size_t g=0;g<parsed.obstacleGroups.size();g++)
		if(parsed.schemaVersion<30 && seenKeys[std::to_string(int(Section::ObstacleGroup))+":"+std::to_string(g+1)].count("sprite_assembly"))
			fail(0,"sprite_assembly requires schema_version 30");
	S9xRemasterValidateObstacleGroups(parsed.obstacleGroups,diagnostics);
	for(size_t g=0;g<parsed.obstacleGroups.size();g++)for(size_t m=0;m<parsed.obstacleGroups[g].members.size();m++) {
		const auto &keys=seenKeys[std::to_string(int(Section::ObstacleMember))+":"+std::to_string(g+1)+":"+std::to_string(m+1)];
		for(const char *key:{"tile_hash","x","y","z","hflip","vflip","support_contact"})if(!keys.count(key))fail(0,std::string("obstacle member requires ")+key);
	}
	for (const auto &entry : parsed.assets) {
		if (!entry.second.combineEmitters.empty() && parsed.schemaVersion < 17) fail(0, "combine_emitters requires schema_version 17");
		for (const auto &id : entry.second.combineEmitters)
			if (id == entry.first) fail(0, "combine_emitters must list other tile types, not itself");
	}
	for (const auto &entry : parsed.assets)
		if (entry.second.emissionDepth > 0 && parsed.schemaVersion < 14)
			fail(0, "emission_depth requires schema_version 14");
	if (parsed.schemaVersion == 1 && !parsed.assets.empty())
		fail(0, "assets require schema_version 2");
	if (parsed.schemaVersion < 3)
		for (const auto &entry : parsed.assets)
			if (entry.second.hasEmission)
				fail(0, "emission_rgba requires schema_version 3");
	if (parsed.schemaVersion < 4 && hasLightingSpace)
		fail(0, "lighting_space requires schema_version 4");
	if (parsed.schemaVersion < 5)
		for (const auto &entry : parsed.assets)
			if (entry.second.hasNormals)
				fail(0, "normal_xyz requires schema_version 5");
	if (parsed.schemaVersion < 6)
		for (const auto &entry : parsed.assets)
			if (entry.second.directLightingOppositeFacing)
				fail(0, "direct_lighting_opposite_facing requires schema_version 6");
	if (parsed.schemaVersion < 7 && hasIndirectRoughness)
		fail(0, "indirect_roughness requires schema_version 7");
	if (parsed.schemaVersion < 8 && hasSceneSampling)
		fail(0, "scene contribution and sampling controls require schema_version 8");
	if (parsed.schemaVersion < 9 && hasCameraDirection)
		fail(0, "camera_direction requires schema_version 9");
	if (parsed.schemaVersion < 10 && hasHeightPreviewMultiplier)
		fail(0, "height_preview_multiplier requires schema_version 10");
	if (parsed.schemaVersion < 11)
		for (const auto &entry : parsed.materials)
			if (entry.second.hasDiffuseReflectance)
				fail(0, "diffuse_reflectance requires schema_version 11");
	if (parsed.schemaVersion < 12 && hasReflectanceBoost)
		fail(0, "reflectance_boost requires schema_version 12");
	if (parsed.schemaVersion < 32 && hasLinkLampBrightness)
		fail(0, "link_lamp_brightness requires schema_version 32");
	if (!std::isfinite(parsed.linkLampBrightness) || parsed.linkLampBrightness < 0 || parsed.linkLampBrightness > 1600)
		fail(0, "lighting_space.link_lamp_brightness must be finite and in [0, 1600]");
	if (parsed.schemaVersion < 13 && hasUpperFloorHeight)
		fail(0, "upper_floor_height requires schema_version 13");
	if (!std::isfinite(parsed.lightingCoordinateScale) || parsed.lightingCoordinateScale <= 0.0f)
		fail(0, "lighting_space.coordinate_scale must be finite and greater than zero");
	if (!std::isfinite(parsed.indirectRoughness) || parsed.indirectRoughness < 0.0f || parsed.indirectRoughness > 1.0f)
		fail(0, "lighting_space.indirect_roughness must be finite and in [0, 1]");
	if (!std::isfinite(parsed.reflectanceBoost) || parsed.reflectanceBoost < 0.0f || parsed.reflectanceBoost > 8.0f)
		fail(0, "lighting_space.reflectance_boost must be finite and in [0, 8]");
	const float cameraLengthSquared = parsed.cameraDirection[0] * parsed.cameraDirection[0] +
		parsed.cameraDirection[1] * parsed.cameraDirection[1] + parsed.cameraDirection[2] * parsed.cameraDirection[2];
	if (!std::isfinite(parsed.cameraDirection[0]) || !std::isfinite(parsed.cameraDirection[1]) ||
		!std::isfinite(parsed.cameraDirection[2]) || !std::isfinite(cameraLengthSquared) || cameraLengthSquared <= 0.0f)
		fail(0, "lighting_space.camera_direction must be finite and nonzero");
	if (!std::isfinite(parsed.originalSceneContribution) || parsed.originalSceneContribution < 0.0f ||
		parsed.originalSceneContribution > 1.0f)
		fail(0, "lighting_space.original_scene_contribution must be finite and in [0, 1]");
	if (parsed.gameTitle.empty())
		fail(0, "game.title is required");
	if (parsed.romSha256.size() != 64 || parsed.romSha256.find_first_not_of("0123456789abcdef") != std::string::npos)
		fail(0, "game.rom_sha256 must be 64 lowercase hexadecimal digits");
	for (const auto &entry : parsed.materials)
	{
		const RemasterMaterial &item = entry.second;
		if (item.roughness < 0.0f || item.roughness > 1.0f || item.metalness < 0.0f || item.metalness > 1.0f ||
			item.specularLevel < 0.0f || item.specularLevel > 1.0f)
			fail(0, "material '" + item.name + "' has a value outside [0, 1]");
		if (item.hasDiffuseReflectance)
			for (float component : item.diffuseReflectance)
				if (!std::isfinite(component) || component < 0.0f || component > 1.0f)
					fail(0, "material '" + item.name + "' has diffuse_reflectance outside [0, 1]");
		if (item.zMin > item.zMax)
			fail(0, "material '" + item.name + "' has z_min greater than z_max");
	}
	std::map<RemasterTileContentId, std::string> groupMembership;
	for (const auto &entry : parsed.assetGroups)
	{
		const RemasterAssetGroup &item = entry.second;
		if (item.tileIds.empty())
			fail(0, "asset group '" + item.name + "' requires tile_hashes");
		if (!item.material.empty() && !parsed.materials.count(item.material))
			fail(0, "asset group '" + item.name + "' references unknown material '" + item.material + "'");
		for (const RemasterTileContentId &id : item.tileIds)
		{
			auto inserted = groupMembership.emplace(id, item.name);
			if (!inserted.second && inserted.first->second != item.name)
				fail(0, "tile hash belongs to multiple asset groups");
		}
	}
	for (const auto &entry : parsed.assets)
	{
		const RemasterAssetMetadata &item = entry.second;
		if ((item.tileRole == RemasterTileRole::Doorway || item.hasDoorframeMask) && parsed.schemaVersion < 21)
			fail(0, "door role and doorframe_mask require schema_version 21");
		if (item.hasDoorframeMask && item.tileRole != RemasterTileRole::Doorway)
			fail(0, "doorframe_mask requires tile_role = doorway");
		if (!item.tileId.hashVersion)
			fail(0, "asset requires tile_hash");
		for (const auto &facing : item.facingGeometry)
			if (!facing.hasHeight && facing.heightSampling != RemasterHeightSampling::Nearest)
				fail(0, "facing height_sampling requires facing height");
		for (const auto &flip : item.flipGeometry)
			if (!flip.hasHeight && flip.heightSampling != RemasterHeightSampling::Nearest)
				fail(0, "flip height_sampling requires flip height");
		if (!item.hasMaterialSelectors && !item.hasOcclusion && !item.hasHeight && !item.hasNormals && !item.hasEmission && item.emissionDepth == 0 && !item.emissionOmnidirectional && item.combineEmitters.empty() &&
			!item.directLightingOppositeFacing && !item.normalIgnoreTileTransform && !item.geometryByFacing && !item.geometryByFlip &&
			std::none_of(item.flipGeometry.begin(), item.flipGeometry.end(), [](const auto &g) { return g.hasHeight || g.hasNormals; }) &&
			std::none_of(item.facingGeometry.begin(), item.facingGeometry.end(), [](const auto &g) { return g.hasHeight || g.hasNormals; }) && item.tileRole == RemasterTileRole::Unknown && !item.hasTileSemantics && !parsed.tileContexts.count(entry.first))
			fail(0, "asset requires materials, occlusion, height, normal_xyz, emission_rgba, direct_lighting_opposite_facing, or a known tile_role");
		if (!item.hasHeight && item.heightSampling != RemasterHeightSampling::Nearest)
			fail(0, "asset height_sampling requires height");
		if (!item.hasTileSemantics && (!item.tileSemanticNormals.empty() || !item.tileSemanticCorner.empty() ||
			item.tileSemanticContextDependent || item.tileSemanticWater || !item.tileSemanticNote.empty()))
			fail(0, "tile semantic fields require tile_semantics_authored = true");
		if (item.hasTileSemantics)
		{
			if (item.tileSemanticWater && item.tileRole != RemasterTileRole::Floor)
				fail(0, "tile_semantic_water requires floor role");
			// Door facing is optional for backward compatibility. When supplied it
			// is one canonical cardinal, not a wall ramp or doorway support hint.
			const bool door = item.tileRole == RemasterTileRole::Door || item.tileRole == RemasterTileRole::Doorway;
			const size_t expected = item.tileRole == RemasterTileRole::Wall ? 1 :
				(item.tileRole == RemasterTileRole::WallCorner ? 2 : (door && !item.tileSemanticNormals.empty() ? 1 : 0));
			std::set<std::string> unique;
			for (const auto &normal : item.tileSemanticNormals)
			{
				const bool cardinal = normal == "north" || normal == "east" || normal == "south" || normal == "west";
				const bool diagonal = normal == "north_east" || normal == "south_east" || normal == "south_west" || normal == "north_west";
				if ((!cardinal && !diagonal) || ((expected == 2 || door) && !cardinal) || !unique.insert(normal).second)
					fail(0, "invalid or duplicate tile semantic normal");
			}
			if (item.tileSemanticNormals.size() != expected) fail(0, "tile role requires its exact wall normal count");
			if (item.tileRole == RemasterTileRole::WallCorner ?
				(item.tileSemanticCorner != "inside" && item.tileSemanticCorner != "outside") : !item.tileSemanticCorner.empty())
				fail(0, "tile semantic corner must be inside/outside for wall_corner only");
			if (item.tileSemanticNote.size() > 4000) fail(0, "tile semantic note is too long");
		}
		for (const std::string &name : item.materialSelectors)
			if (!name.empty() && !parsed.materials.count(name))
				fail(0, "asset references unknown material '" + name + "'");
	}
	for (RemasterProfileRule &item : parsed.rules)
	{
		if (item.hasTileHash == item.hasAssetGroup)
			fail(item.line, "rule requires exactly one of tile_hash or asset_group");
		if (item.hasAssetGroup && !parsed.assetGroups.count(item.assetGroup))
			fail(item.line, "rule references unknown asset group '" + item.assetGroup + "'");
		if (item.hasSourceIndex && !item.hasSource)
			fail(item.line, "source_index requires source");
		if (item.hasSourceIndex && item.hasSource &&
			((item.source == RemasterSourceType::Background && item.sourceIndex > 3) ||
			 (item.source == RemasterSourceType::Backdrop && item.sourceIndex != 0)))
			fail(item.line, "source_index is outside the source range");
		if (item.material.empty())
		{
			if (item.hasAssetGroup)
			{
				auto group = parsed.assetGroups.find(item.assetGroup);
				if (group != parsed.assetGroups.end())
					item.material = group->second.material;
			}
			if (item.material.empty())
				fail(item.line, "rule has no material");
		}
		if (!item.material.empty() && !parsed.materials.count(item.material))
			fail(item.line, "rule references unknown material '" + item.material + "'");
		item.specificity = static_cast<uint8_t>(1 + item.hasSource + item.hasSourceIndex + item.hasPalette);
	}

	if (!diagnostics.empty())
		return false;
	profile = std::move(parsed);
	return true;
}

inline bool S9xRemasterLoadProfile (const std::string &path, RemasterProfile &profile,
	std::vector<RemasterProfileDiagnostic> &diagnostics)
{
	std::ifstream input(path);
	if (!input)
	{
		diagnostics.clear();
		diagnostics.push_back({ 0, "unable to open profile '" + path + "'" });
		return false;
	}
	std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
	RemasterProfile parsed;
	if (!S9xRemasterParseProfile(text, parsed, diagnostics)) return false;
	if (parsed.authoredOverworldOffsets)
	{
		const auto sidecar = path + ".calculated-heights.bin";
		errno = 0;
		std::ifstream generated(sidecar, std::ios::binary);
		if (generated)
		{
			using Layer = RemasterCalculatedOverworldHeights;
			const std::string header = "ALTPCH1\n" + parsed.romSha256;
			std::string actual(header.size(), '\0');
			generated.read(&actual[0], actual.size());
			auto layer = std::make_shared<Layer>();
			std::vector<unsigned char> bytes(3 * layer->values.size());
			if (actual == header && generated.read(reinterpret_cast<char *>(bytes.data()), bytes.size()) &&
				generated.peek() == std::char_traits<char>::eof() && !generated.bad())
			{
				bool valid = true;
				for (size_t i = 0; i < layer->values.size(); ++i)
				{
					const unsigned flags = bytes[3*i], bits = bytes[3*i+1] | (unsigned(bytes[3*i+2]) << 8);
					valid &= flags <= 3 && ((flags == 1 || flags == 2) ? bits != 32768 : bits == 0);
					layer->values[i] = flags == 1 || flags == 2 ? int16_t(int(bits ^ 32768) - 32768) : Layer::Missing;
				}
				if (valid) parsed.calculatedOverworldHeights = std::move(layer);
			}
			if (!parsed.calculatedOverworldHeights)
			{
				diagnostics.push_back({0, "Invalid or ROM-mismatched calculated height sidecar: " + sidecar});
				return false;
			}
		}
		else if (errno != ENOENT)
		{
			diagnostics.push_back({0, "Unable to read calculated height sidecar: " + sidecar});
			return false;
		}
	}
	if (parsed.authoredOverworldOffsets)
	{
		const auto sidecar = path + ".north-wall-ramps";
		errno = 0;
		std::ifstream ramps(sidecar);
		if (ramps)
		{
			std::string line;
			bool valid = bool(std::getline(ramps, line)) && line == "ALTPNW1 " + parsed.romSha256;
			std::set<RemasterContextLocation> seen;
			while (valid && std::getline(ramps, line))
			{
				int x, y, flips, base, rise, label;
				std::string tile, pin, extra;
				std::istringstream row(line);
				RemasterNorthWallRamp ramp;
				int authored = RemasterCalculatedOverworldHeights::Missing;
				valid = bool(row >> x >> y >> tile >> flips >> base >> rise >> label >> pin) && !(row >> extra) &&
					x >= 0 && x < 512 && y >= 0 && y < 512 && flips >= 0 && flips <= 3 &&
					base >= -32767*3 && base <= 32767*3 && label >= -32767 && label <= 32767 &&
					(rise == 64 || rise == 0 || rise == -16) &&
					RemasterProfileParsing::ParseTileId(tile, ramp.tile) && ramp.tile.bitDepth == 4;
				if (valid && pin != "none") {
					std::istringstream number(pin);
					valid = bool(number >> authored) && !(number >> extra) && authored >= -32767 && authored <= 32767;
				}
				if (!valid) break;
				const RemasterContextLocation at{320, uint16_t(x), uint16_t(y), 1};
				valid = seen.insert(at).second;
				if (valid && rise != -16) {
					ramp.baseThirds = base; ramp.flips = uint8_t(flips);
					ramp.originalPin = int16_t(authored); ramp.stretch = rise == 64;
					parsed.northWallRamps.emplace(at, ramp);
				}
			}
			if (!valid || !ramps.eof() || ramps.bad()) {
				diagnostics.push_back({0, "Invalid or ROM-mismatched north wall ramp sidecar: " + sidecar});
				return false;
			}
		}
		else if (errno != ENOENT) {
			diagnostics.push_back({0, "Unable to read north wall ramp sidecar: " + sidecar});
			return false;
		}
	}
	profile = std::move(parsed);
	return true;
}

namespace RemasterProfileSerialization
{
	inline std::string Quote (const std::string &value)
	{
		std::string result = "\"";
		for (char character : value)
		{
			if (character == '\n') { result += "\\n"; continue; }
			if (character == '\r') { result += "\\r"; continue; }
			if (character == '\t') { result += "\\t"; continue; }
			if (character == '\\' || character == '"')
				result.push_back('\\');
			result.push_back(character);
		}
		return result + '"';
	}

	inline std::string TileId (const RemasterTileContentId &tileId)
	{
		std::ostringstream text;
		text << "v" << unsigned(tileId.hashVersion) << ':' << unsigned(tileId.bitDepth) << "bpp:"
			<< std::hex << std::setfill('0') << std::setw(16) << tileId.hash;
		return text.str();
	}

	inline const char *SurfaceClass (RemasterSurfaceClass surfaceClass)
	{
		switch (surfaceClass)
		{
		case RemasterSurfaceClass::Floor: return "floor";
		case RemasterSurfaceClass::WallFace: return "wall_face";
		case RemasterSurfaceClass::WallTop: return "wall_top";
		case RemasterSurfaceClass::Character: return "character";
		case RemasterSurfaceClass::Prop: return "prop";
		case RemasterSurfaceClass::Effect: return "effect";
		case RemasterSurfaceClass::UserInterface: return "user_interface";
		case RemasterSurfaceClass::Unclassified:
		default: return "unclassified";
		}
	}

	inline const char *Source (RemasterSourceType source)
	{
		switch (source)
		{
		case RemasterSourceType::Background: return "background";
		case RemasterSourceType::Object: return "object";
		case RemasterSourceType::Backdrop:
		default: return "backdrop";
		}
	}
}

inline bool S9xRemasterSerializeProfile (const RemasterProfile &profile, std::string &text,
	std::vector<RemasterProfileDiagnostic> &diagnostics, bool validate = true)
{
	using namespace RemasterProfileSerialization;
	std::ostringstream output;
	output.imbue(std::locale::classic());
	output << std::setprecision(std::numeric_limits<float>::max_digits10);
	bool hasEmission = false;
	bool hasNormals = false;
	bool hasOppositeFacingDirectLighting = false;
	bool hasFixedNormalDirection = false;
	bool hasFacingGeometry = false;
	bool hasFlipGeometry = false;
	bool hasDiffuseReflectance = false;
	bool hasEmissionDepth = false;
	bool hasCombinedEmitters = false;
	bool hasOmnidirectionalEmission = false;
	for (const auto &entry : profile.assets)
	{
		if (!std::isfinite(entry.second.emissionDepth) || entry.second.emissionDepth < 0 || entry.second.emissionDepth > 64) return false;
		hasEmission |= entry.second.hasEmission;
		hasEmissionDepth |= entry.second.emissionDepth > 0;
		hasOmnidirectionalEmission |= entry.second.emissionOmnidirectional;
		hasCombinedEmitters |= !entry.second.combineEmitters.empty();
		hasNormals |= entry.second.hasNormals;
		hasOppositeFacingDirectLighting |= entry.second.directLightingOppositeFacing;
		hasFixedNormalDirection |= entry.second.normalIgnoreTileTransform;
		hasFacingGeometry |= entry.second.geometryByFacing || std::any_of(entry.second.facingGeometry.begin(), entry.second.facingGeometry.end(), [](const auto &g) { return g.hasHeight || g.hasNormals; });
		hasFlipGeometry |= entry.second.geometryByFlip || std::any_of(entry.second.flipGeometry.begin(), entry.second.flipGeometry.end(), [](const auto &g) { return g.hasHeight || g.hasNormals; });
	}
	for (const auto &entry : profile.materials)
		hasDiffuseReflectance |= entry.second.hasDiffuseReflectance;
	const bool hasSignedHeight = std::any_of(profile.assets.begin(), profile.assets.end(), [](const auto &entry) {
		auto wide = [](const auto &g) { return g.hasHeight && std::any_of(g.height.begin(), g.height.end(), [](int16_t h) { return h < 0 || h > 255; }); };
		return wide(entry.second) || std::any_of(entry.second.facingGeometry.begin(), entry.second.facingGeometry.end(), wide) ||
			std::any_of(entry.second.flipGeometry.begin(), entry.second.flipGeometry.end(), wide);
	});
	const bool hasSpriteAssembly = std::any_of(profile.obstacleGroups.begin(),profile.obstacleGroups.end(),[](const auto &g){return g.spriteAssembly;});
	const bool hasMovable = std::any_of(profile.obstacleGroups.begin(),profile.obstacleGroups.end(),[](const auto &g){return g.movable;});
	const bool artworkEmission = std::any_of(profile.assets.begin(), profile.assets.end(), [](const auto &a) { return a.second.hasEmission && a.second.emissionColorMask != UINT64_MAX; });
	const bool hasAreaReflectanceBoost = std::any_of(profile.areaSceneSettings.begin(), profile.areaSceneSettings.end(), [](const auto &a) { return a.second.reflectanceBoost != -1; });
	if (profile.offscreenRepresentativeEmitters < -1 || profile.offscreenRepresentativeEmitters > 8 ||
		std::any_of(profile.areaSceneSettings.begin(), profile.areaSceneSettings.end(), [](const auto &a) { return a.second.offscreenRepresentativeEmitters < -1 || a.second.offscreenRepresentativeEmitters > 8; })) {
		diagnostics.push_back({0,"offscreen_representative_emitters must be in [-1, 8]"}); return false;
	}
	const bool hasOffscreenRepresentatives = (profile.offscreenRepresentativeEmitters != 1 && profile.offscreenRepresentativeEmitters >= 0) ||
		std::any_of(profile.areaSceneSettings.begin(), profile.areaSceneSettings.end(), [](const auto &a) { return a.second.offscreenRepresentativeEmitters >= 0; });
	const uint32_t requiredSchema = std::max<uint32_t>(!(profile.hybridDirect == RemasterHybridDirectSettings{}) ? 41 : hasOffscreenRepresentatives ? 36 : hasAreaReflectanceBoost ? 35 : !profile.areaSceneSettings.empty() ? 33 : profile.linkLampBrightness != 200.0f ? 32 : artworkEmission ? 31 : hasSpriteAssembly ? 30 : !profile.contextBindings.empty() ? 29 : !profile.tileContexts.empty() ? 28 : hasSignedHeight ? 27 : !profile.areaLights.empty() ? 26 : hasFlipGeometry ? 25 : hasFacingGeometry ? 24 : hasFixedNormalDirection ? 23 : profile.upperFloorHeight > 0 ? 13 :
		(profile.reflectanceBoost > 0.0f ? 12 : (hasDiffuseReflectance ? 11 : 10)),
		hasOppositeFacingDirectLighting ? 6 : (hasNormals ? 5 :
		(hasEmission ? 3 : (profile.assets.empty() ? profile.schemaVersion : 2))));
	const bool hasTileRoles = std::any_of(profile.assets.begin(), profile.assets.end(), [] (const auto &entry) { return entry.second.tileRole != RemasterTileRole::Unknown; });
	const bool hasTileSemantics = std::any_of(profile.assets.begin(), profile.assets.end(), [] (const auto &entry) { return entry.second.hasTileSemantics; });
	for (const auto &entry : profile.assets) {
		const auto &a=entry.second;const unsigned d=static_cast<unsigned>(a.doorwaySupportDirection);
		if(d>4 || (a.doorwaySupport && (a.tileRole!=RemasterTileRole::Doorway || !d)) || (!a.doorwaySupport && d)) {
			diagnostics.push_back({0,"invalid doorway support role/direction"});return false;
		}
	}
	const bool hasDoors = std::any_of(profile.assets.begin(), profile.assets.end(), [] (const auto &entry) { return entry.second.tileRole == RemasterTileRole::Door || entry.second.tileRole == RemasterTileRole::Doorway || entry.second.hasDoorframeMask; });
	const bool pixelTerrainNormals=std::any_of(profile.overworldTerrain.begin(),profile.overworldTerrain.end(),[](const auto &r){return r.second.hasPixelNormals;});
	const uint32_t placementSchema = !profile.roomOffsets.empty()?43u:!profile.overworldBackdropFloors.empty()?42u:hasMovable?40u:pixelTerrainNormals?39u:!profile.overworldTerrain.empty()?38u:profile.authoredOverworldOffsets || !profile.overworldOffsets.empty() ? 37u : 0u;
	output << "schema_version = " << std::max(placementSchema, std::max(profile.obstacleGroups.empty()?0u:22u, std::max(hasDoors ? 34u : (hasTileSemantics ? 20u : (hasOmnidirectionalEmission ? 19u : (hasTileRoles ? 18u : (hasCombinedEmitters ? 17u : (profile.representativeEmitters ? 16u : 15u))))), std::max(profile.schemaVersion, std::max(hasEmissionDepth ? 14u : 0u, requiredSchema))))) << "\n\n";
	output << "[game]\n";
	output << "title = " << Quote(profile.gameTitle) << "\n";
	output << "rom_sha256 = " << Quote(profile.romSha256) << "\n";
	output << "\n[lighting_space]\n";
	output << "coordinate_scale = " << profile.lightingCoordinateScale << "\n";
	output << "camera_direction = [" << profile.cameraDirection[0] << ", " << profile.cameraDirection[1] << ", " <<
		profile.cameraDirection[2] << "]\n";
	output << "indirect_bounces = " << unsigned(profile.indirectBounceCount) << "\n";
	output << "indirect_roughness = " << profile.indirectRoughness << "\n";
	if (profile.schemaVersion >= 12 || profile.reflectanceBoost > 0.0f)
		output << "reflectance_boost = " << profile.reflectanceBoost << "\n";
	output << "original_scene_contribution = " << profile.originalSceneContribution << "\n";
	if (profile.schemaVersion >= 32 || profile.linkLampBrightness != 200.0f)
		output << "link_lamp_brightness = " << profile.linkLampBrightness << "\n";
	output << "height_preview_multiplier = " << unsigned(profile.heightPreviewMultiplier) << "\n";
	if (profile.schemaVersion >= 13 || profile.upperFloorHeight)
		output << "upper_floor_height = " << unsigned(profile.upperFloorHeight) << "\n";
	output << "samples_per_frame = " << unsigned(profile.samplesPerFrame) << "\n";
	if (profile.representativeEmitters) output << "representative_emitters = " << unsigned(profile.representativeEmitters) << "\n";
	if (profile.schemaVersion >= 41 || !(profile.hybridDirect == RemasterHybridDirectSettings{})) {
		if (!S9xRemasterValidHybridDirect(profile.hybridDirect)) return false;
		output << "hybrid_direct = " << (profile.hybridDirect.enabled ? "true" : "false") << "\n";
		output << "hybrid_direct_cutoff = " << profile.hybridDirect.cutoff << "\n";
		output << "hybrid_direct_tail_samples = " << unsigned(profile.hybridDirect.tailSamples) << "\n";
	}
	if (profile.offscreenRepresentativeEmitters >= 0 && profile.offscreenRepresentativeEmitters != 1) output << "offscreen_representative_emitters = " << profile.offscreenRepresentativeEmitters << "\n";
	for (const auto &entry : profile.areaSceneSettings)
	{
		if (entry.first != "overworld" && (!S9xRemasterValidAreaKey(entry.first) || entry.first.compare(0, 5, "room_"))) return false;
		output << "\n[area_scene_settings." << entry.first << "]\n";
		output << "original_scene_contribution = " << entry.second.originalSceneContribution << "\n";
		if (entry.second.representativeEmitters != -1) output << "representative_emitters = " << entry.second.representativeEmitters << "\n";
		if (entry.second.offscreenRepresentativeEmitters != -1) output << "offscreen_representative_emitters = " << entry.second.offscreenRepresentativeEmitters << "\n";
		if (entry.second.reflectanceBoost != -1) output << "reflectance_boost = " << entry.second.reflectanceBoost << "\n";
	}
	for (const auto &entry : profile.areaLights)
	{
		const auto &light = entry.second;
		if (!S9xRemasterValidAreaKey(entry.first) || !S9xRemasterValidDirectionalLight(light)) return false;
		output << "\n[area_lights." << entry.first << "]\n";
		output << "enabled = " << (light.enabled ? "true" : "false") << "\n";
		output << "direction = [" << light.direction[0] << ", " << light.direction[1] << ", " << light.direction[2] << "]\n";
		output << "color = [" << light.color[0] << ", " << light.color[1] << ", " << light.color[2] << "]\n";
		output << "brightness = " << light.brightness << "\n";
	}
	for (const auto &entry : profile.materials)
	{
		const RemasterMaterial &material = entry.second;
		output << "\n[materials." << entry.first << "]\n";
		output << "surface_class = " << Quote(SurfaceClass(material.surfaceClass)) << "\n";
		if (material.hasDiffuseReflectance)
			output << "diffuse_reflectance = [" << material.diffuseReflectance[0] << ", " <<
				material.diffuseReflectance[1] << ", " << material.diffuseReflectance[2] << "]\n";
		output << "roughness = " << material.roughness << "\n";
		output << "metalness = " << material.metalness << "\n";
		output << "specular_level = " << material.specularLevel << "\n";
		output << "z_min = " << material.zMin << "\n";
		output << "z_max = " << material.zMax << "\n";
		output << "receives_gi = " << (material.receivesGi ? "true" : "false") << "\n";
		output << "casts_shadow = " << (material.castsShadow ? "true" : "false") << "\n";
	}
	for (const auto &entry : profile.assetGroups)
	{
		const RemasterAssetGroup &group = entry.second;
		output << "\n[asset_groups." << entry.first << "]\n";
		output << "tile_hashes = [";
		for (size_t i = 0; i < group.tileIds.size(); i++)
			output << (i ? ", " : "") << Quote(TileId(group.tileIds[i]));
		output << "]\n";
		if (!group.material.empty())
			output << "material = " << Quote(group.material) << "\n";
	}
	for(const auto &group:profile.obstacleGroups) {
		output << "\n[[obstacle_groups]]\nname = " << Quote(group.name) << "\n";
		if(group.spriteAssembly)output << "sprite_assembly = true\n";
		if(group.movable)output << "movable = true\n";
		for(const auto &m:group.members)output << "\n[[obstacle_groups.members]]\ntile_hash = " << Quote(TileId(m.tileId))
			<< "\nx = " << m.x << "\ny = " << m.y << "\nz = " << m.z
			<< "\nhflip = " << (m.hflip?"true":"false") << "\nvflip = " << (m.vflip?"true":"false")
			<< "\nsupport_contact = " << (m.supportContact?"true":"false") << "\n";
	}
	for (const auto &entry : profile.assets)
	{
		const RemasterAssetMetadata &asset = entry.second;
		const bool storeOcclusion = S9xRemasterOcclusionNeedsStorage(asset.hasOcclusion, asset.occlusion);
		// A tile with only default coverage needs no asset table at all.
		if (asset.hasOcclusion && !storeOcclusion && !asset.hasMaterialSelectors && !asset.hasHeight &&
			!asset.hasNormals && !asset.hasEmission && asset.emissionDepth == 0 && !asset.emissionOmnidirectional && asset.combineEmitters.empty() && !asset.directLightingOppositeFacing && !asset.normalIgnoreTileTransform && !asset.geometryByFacing && !asset.geometryByFlip &&
			std::none_of(asset.flipGeometry.begin(), asset.flipGeometry.end(), [](const auto &g) { return g.hasHeight || g.hasNormals; }) &&
			std::none_of(asset.facingGeometry.begin(), asset.facingGeometry.end(), [](const auto &g) { return g.hasHeight || g.hasNormals; }) && !asset.hasTileSemantics && asset.tileRole == RemasterTileRole::Unknown)
			continue;
		output << "\n[[assets]]\n";
		output << "tile_hash = " << Quote(TileId(asset.tileId)) << "\n";
		if (asset.hasMaterialSelectors)
		{
			output << "materials = [";
			for (size_t i = 0; i < asset.materialSelectors.size(); i++)
				output << (i ? ", " : "") << Quote(asset.materialSelectors[i]);
			output << "]\n";
		}
		if (storeOcclusion)
		{
			output << "occlusion = [";
			for (size_t i = 0; i < asset.occlusion.size(); i++)
				output << (i ? ", " : "") << unsigned(asset.occlusion[i]);
			output << "]\n";
		}
		if (asset.hasHeight)
		{
			output << "height = [";
			for (size_t i = 0; i < asset.height.size(); i++)
				output << (i ? ", " : "") << int(asset.height[i]);
			output << "]\n";
			output << "height_sampling = " << Quote(asset.heightSampling == RemasterHeightSampling::Linear ?
				"linear" : "nearest") << "\n";
		}
		if (asset.hasNormals)
		{
			output << "normal_xyz = [";
			for (size_t i = 0; i < asset.normalXyz.size(); i++)
				output << (i ? ", " : "") << unsigned(asset.normalXyz[i]);
			output << "]\n";
		}
		if (asset.directLightingOppositeFacing)
			output << "direct_lighting_opposite_facing = true\n";
		if (asset.normalIgnoreTileTransform)
			output << "normal_ignore_tile_transform = true\n";
		if (asset.geometryByFacing) output << "geometry_by_facing = true\n";
		if (asset.geometryByFlip) output << "geometry_by_flip = true\n";
		const char *facings[] = {"north", "south", "east", "west"};
		const char *flips[] = {"normal", "horz", "vert", "both"};
		for (unsigned f = 0; f < 8; f++)
		{
			const auto &g = f < 4 ? asset.facingGeometry[f] : asset.flipGeometry[f - 4];
			const std::string prefix = f < 4 ? std::string("facing_") + facings[f] + "_" : std::string("flip_") + flips[f - 4] + "_";
			if (g.hasHeight)
			{
				output << prefix << "height = [";
				for (size_t i = 0; i < 64; i++) output << (i ? ", " : "") << int(g.height[i]);
				output << "]\n" << prefix << "height_sampling = " << Quote(g.heightSampling == RemasterHeightSampling::Linear ? "linear" : "nearest") << "\n";
			}
			if (g.hasNormals)
			{
				output << prefix << "normal_xyz = [";
				for (size_t i = 0; i < 192; i++) output << (i ? ", " : "") << unsigned(g.normalXyz[i]);
				output << "]\n";
			}
		}
		if (asset.hasEmission)
		{
			output << (asset.emissionColorMask ? "emission_rgba = [" : "emission_intensity = [");
			for (size_t i = 0; i < (asset.emissionColorMask ? 256u : 64u); i++)
				output << (i ? ", " : "") << unsigned(asset.emissionRgba[asset.emissionColorMask ? i : i*4+3]);
			output << "]\n";
			if (asset.emissionColorMask && asset.emissionColorMask != UINT64_MAX) {
				output << "emission_color_mask = [";
				for (unsigned p=0;p<64;p++) output << (p ? ", " : "") << ((asset.emissionColorMask >> p)&1);
				output << "]\n";
			}
		}
		if (asset.tileRole != RemasterTileRole::Unknown)
			output << "tile_role = " << Quote(S9xRemasterTileRoleName(asset.tileRole)) << "\n";
		if (asset.tileRole == RemasterTileRole::Doorway) {
			output << "doorway_support = " << (asset.doorwaySupport ? "true" : "false") << "\n";
			if (asset.doorwaySupport)
				output << "doorway_support_direction = " << Quote(S9xRemasterSupportDirectionName(asset.doorwaySupportDirection)) << "\n";
		}
		if (asset.hasDoorframeMask)
		{
			std::ostringstream mask;
			mask << std::hex << std::setfill('0') << std::setw(16) << asset.doorframeMask;
			output << "doorframe_mask = " << Quote(mask.str()) << "\n";
		}
		if (asset.hasTileSemantics)
		{
			output << "tile_semantics_authored = true\ntile_semantic_normals = [";
			for (size_t i = 0; i < asset.tileSemanticNormals.size(); i++)
				output << (i ? ", " : "") << Quote(asset.tileSemanticNormals[i]);
			output << "]\ntile_semantic_context_dependent = " << (asset.tileSemanticContextDependent ? "true" : "false") << "\n";
			if (!asset.tileSemanticCorner.empty()) output << "tile_semantic_corner = " << Quote(asset.tileSemanticCorner) << "\n";
			output << "tile_semantic_note = " << Quote(asset.tileSemanticNote) << "\n";
			if (asset.tileRole == RemasterTileRole::Floor || asset.tileSemanticWater)
				output << "tile_semantic_water = " << (asset.tileSemanticWater ? "true" : "false") << "\n";
		}
		if (asset.emissionDepth > 0) output << "emission_depth = " << asset.emissionDepth << "\n";
		if (asset.emissionOmnidirectional) output << "emission_omnidirectional = true\n";
		if (!asset.combineEmitters.empty()) {
			output << "combine_emitters = [";
			auto peers = asset.combineEmitters; std::sort(peers.begin(), peers.end());
			for (size_t i = 0; i < peers.size(); i++) output << (i ? ", " : "") << Quote(TileId(peers[i]));
			output << "]\n";
		}
	}
	for (const auto &tile : profile.tileContexts) for (const auto &entry : tile.second)
	{
		const auto &g = entry.second;
		output << "\n[[tile_contexts]]\ntile_hash = " << Quote(TileId(tile.first)) << "\nname = " << Quote(entry.first) << "\n";
		if (g.hasHeight) {
			output << "height = [";
			for (size_t i=0;i<64;i++) output << (i ? ", " : "") << int(g.height[i]);
			output << "]\nheight_sampling = " << Quote(g.heightSampling == RemasterHeightSampling::Linear ? "linear" : "nearest") << "\n";
		}
		if (g.hasNormals) {
			output << "normal_xyz = [";
			for (size_t i=0;i<192;i++) output << (i ? ", " : "") << unsigned(g.normalXyz[i]);
			output << "]\n";
		}
		if (g.normalIgnoreTileTransform) output << "normal_ignore_tile_transform = true\n";
		if (g.directLightingOppositeFacing) output << "direct_lighting_opposite_facing = true\n";
	}
	for(const auto &r:profile.roomOffsets) {
		if(!S9xRemasterValidRoomOffset(r.first,r.second)) {
			diagnostics.push_back({0,"invalid room offset coordinate, tile identity or base (255 reserved)"});return false;
		}
		output << "\n[[room_offsets]]\nroom = " << r.first.area << "\nbackground = " << unsigned(r.first.background)
			<< "\nx = " << r.first.x << "\ny = " << r.first.y << "\ntile_hash = " << Quote(TileId(r.second.tile))
			<< "\nhflip = " << (r.second.hflip?"true":"false") << "\nvflip = " << (r.second.vflip?"true":"false")
			<< "\noffset = " << r.second.offset << '\n';
	}
	for (const auto &r : profile.overworldBackdropFloors) {
		if (r.first.area < 320 || r.first.area > 321 || r.first.background != 1 ||
			r.first.x > 8191 || r.first.y > 8191 || r.second == -32768) return false;
		output << "\n[[overworld_backdrop_floors]]\nworld = " << Quote(r.first.area == 320 ? "light" : "dark")
			<< "\nx = " << r.first.x << "\ny = " << r.first.y << "\noffset = " << r.second << '\n';
	}
	if (profile.authoredOverworldOffsets || !profile.overworldOffsets.empty()) {
		output << "\n[overworld_placement]\nmode = " << Quote(profile.authoredOverworldOffsets ? "authored_overworld_offsets" : "legacy") << "\n";
		for (const auto &r : profile.overworldOffsets) {
			// Explicit zero must survive save/merge: absent may use a calculated base.
			if (r.first.area < 320 || r.first.area > 321 || r.first.background > 1 || r.first.x > 8191 || r.first.y > 8191 || r.second == -32768) return false;
			output << "\n[[overworld_offsets]]\nworld = " << Quote(r.first.area == 320 ? "light" : "dark")
				<< "\nbackground = " << unsigned(r.first.background) << "\nx = " << r.first.x << "\ny = " << r.first.y << "\noffset = " << r.second << "\n";
		}
	}
	for(const auto &r:profile.overworldTerrain) {
		if(r.first.area<320||r.first.area>321||r.first.background>1||r.first.x>8191||r.first.y>8191||!S9xRemasterValidTerrainOffset(r.second))return false;
		if(r.second.identity())continue;
		output << "\n[[overworld_terrain]]\nworld = " << Quote(r.first.area==320?"light":"dark") << "\nbackground = " << unsigned(r.first.background) << "\nx = " << r.first.x << "\ny = " << r.first.y << "\n";
		if(r.second.hasHeight){output << "height_offset = [";for(unsigned k=0;k<64;k++){if(k)output << ", ";output << r.second.height[k];}output << "]\n";}
		if(r.second.hasPixelNormals){output << "normal_offsets = [";for(unsigned k=0;k<192;k++){if(k)output << ", ";output << r.second.pixelNormals[k];}output << "]\n";}
		else if(r.second.normal!=std::array<float,3>{{0,0,1}})output << "normal_offset = [" << r.second.normal[0] << ", " << r.second.normal[1] << ", " << r.second.normal[2] << "]\n";
	}
	for (const auto &b : profile.contextBindings) {
		output << "\n[[context_bindings]]\narea = " << b.first.area << "\nbackground = " << unsigned(b.first.background)
			<< "\nx = " << b.first.x << "\ny = " << b.first.y << "\ntile_hash = " << Quote(TileId(b.second.tile))
			<< "\ncontext = " << Quote(b.second.name) << "\n";
	}
	for (const RemasterProfileRule &rule : profile.rules)
	{
		output << "\n[[rules]]\n";
		if (rule.hasTileHash)
			output << "tile_hash = " << Quote(TileId(rule.tileId)) << "\n";
		else if (rule.hasAssetGroup)
			output << "asset_group = " << Quote(rule.assetGroup) << "\n";
		if (rule.hasSource)
			output << "source = " << Quote(Source(rule.source)) << "\n";
		if (rule.hasSourceIndex)
			output << "source_index = " << unsigned(rule.sourceIndex) << "\n";
		if (rule.hasPalette)
			output << "palette = " << unsigned(rule.palette) << "\n";
		output << "material = " << Quote(rule.material) << "\n";
	}

	const std::string serialized = output.str();
	if (validate)
	{
		RemasterProfile validated;
		if (!S9xRemasterParseProfile(serialized, validated, diagnostics))
			return false;
	}
	text = serialized;
	return true;
}

// Write bytes already produced and validated by the profile save/merge path.
// Keep this separate so callers need not serialize and validate the same data twice.
inline bool S9xRemasterWriteValidatedProfileText (const std::string &text, const std::string &path,
	std::vector<RemasterProfileDiagnostic> &diagnostics)
{
	const std::string temporaryPath = path + ".tmp";
	std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
	if (!output)
	{
		diagnostics = { { 0, "unable to create temporary profile" } };
		return false;
	}
	output.write(text.data(), static_cast<std::streamsize>(text.size()));
	output.close();
	if (!output.good() || std::rename(temporaryPath.c_str(), path.c_str()) != 0)
	{
		std::remove(temporaryPath.c_str());
		diagnostics = { { 0, "unable to atomically replace profile" } };
		return false;
	}
	return true;
}

inline bool S9xRemasterWriteProfile (const RemasterProfile &profile, const std::string &path,
	std::vector<RemasterProfileDiagnostic> &diagnostics)
{
	std::string text;
	return S9xRemasterSerializeProfile(profile, text, diagnostics) &&
		S9xRemasterWriteValidatedProfileText(text, path, diagnostics);
}

inline RemasterProfileMatch S9xRemasterMatchProfile (const RemasterProfile &profile,
	const RemasterProfileMatchContext &context)
{
	RemasterProfileMatch result;
	uint8_t bestSpecificity = 0;
	for (const RemasterProfileRule &rule : profile.rules)
	{
		const RemasterAssetGroup *group = nullptr;
		bool identityMatches = rule.hasTileHash && rule.tileId == context.tileId;
		if (rule.hasAssetGroup)
		{
			auto found = profile.assetGroups.find(rule.assetGroup);
			if (found != profile.assetGroups.end())
			{
				group = &found->second;
				identityMatches = std::find(group->tileIds.begin(), group->tileIds.end(), context.tileId) != group->tileIds.end();
			}
		}
		if (!identityMatches || (rule.hasSource && rule.source != context.source) ||
			(rule.hasSourceIndex && rule.sourceIndex != context.sourceIndex) ||
			(rule.hasPalette && rule.palette != context.palette))
			continue;
		if (result.status == RemasterProfileMatchStatus::NoMatch || rule.specificity > bestSpecificity)
		{
			result.status = RemasterProfileMatchStatus::Matched;
			result.rule = &rule;
			result.assetGroup = group;
			result.material = &profile.materials.find(rule.material)->second;
			result.conflictingRuleLines.assign(1, rule.line);
			bestSpecificity = rule.specificity;
		}
		else if (rule.specificity == bestSpecificity)
		{
			result.status = RemasterProfileMatchStatus::Ambiguous;
			result.material = nullptr;
			result.rule = nullptr;
			result.assetGroup = nullptr;
			result.conflictingRuleLines.push_back(rule.line);
		}
	}
	return result;
}

#endif
