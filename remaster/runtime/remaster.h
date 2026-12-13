/*****************************************************************************\
     Snes9x - Portable Super Nintendo Entertainment System (TM) emulator.
                This file is licensed under the Snes9x License.
   For further information, consult the LICENSE file in the root directory.
\*****************************************************************************/

#ifndef _REMASTER_H_
#define _REMASTER_H_

#include "frame.h"
#include "backdrop_ground.h"
#include "context_room.h"
#include "recording.h"
#include "layer_view.h"
#include "capture_path.h"
#include "overworld_capture.h"
#include "overworld_offsets.h"
#include "overworld_actor_support.h"
#include "profile.h"
#include "area_light_transition.h"
#include "held_lamp.h"
#include "offscreen_emitters.h"
#include "diagonal_assembly.h"
#include "sprite_obstacle.h"
#include "sprite_support_packet.h"
#include "dungeon_visible_face_runtime.h"
#include "static_room_prototype.h"
#include "dungeon_room_structure.h"
#include "dungeon_door_index.h"
#include "live_trace.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include "room_height_report.h"

static const uint32_t REMASTER_OWNER_UNSUPPORTED = 0xffffffffu;
static const uint32_t REMASTER_OWNER_FORCED_BLANK = 0xfffffffeu;

extern uint32_t *S9xRemasterCurrentOwners;
extern uint32_t S9xRemasterCurrentOwner;

struct RemasterState
{
	using RoomHeightReportCallback=std::function<void(std::string report,const char *error)>;
	using RoomHeightAnnotationRoles=std::map<RemasterTileContentId,RemasterTileRole>;
	struct RoomHeightReportRequest {
		RoomHeightReportCallback complete;
		RoomHeightAnnotationRoles roles;
	};
	std::atomic<bool> roomHeightReportPending{false};
	std::mutex roomHeightReportMutex;
	RoomHeightReportRequest requestedRoomHeightReport,activeRoomHeightReport;

	struct PerformanceMetrics
	{
		double emulationFramePeriodMs = 0.0;
		double emulationFrameMs = 0.0;
		double pacingWaitMs = 0.0;
		double lightingFieldMs = 0.0;
		double lightingFieldWaitMs = 0.0;
		double lightingMeshMs = 0.0;
		uint32_t directEmitterCount = 0;
		uint32_t directSampleCount = 0;
		uint32_t directSphereCount = 0;
		uint32_t directSphereSampleCount = 0;
		uint32_t directBatchSize = 0;
		uint32_t directDepthEmitterCount = 0;
		uint64_t directEmitterSignature = 0;
		double directSourceBuildMs = 0.0;
		double lightingPreparationMs = 0.0;
		double directEncodeMs = 0.0;
		double indirectEncodeMs = 0.0;
		double compositeEncodeMs = 0.0;
		double presentationQueueMs = 0.0;
		double drawableMs = 0.0;
		double gpuFrameMs = 0.0;
		double gpuDirectMs = 0.0;
		double gpuDirectionalMs = 0.0;
		double gpuIndirectMs = 0.0;
		bool gpuStageTimingsAvailable = false;
		double presentedFps = 0.0;
		uint64_t droppedPresentations = 0;
	};

	struct ProfileMatchKey
	{
		RemasterTileContentId tileId;
		RemasterSourceType source = RemasterSourceType::Backdrop;
		uint8_t sourceIndex = 0;
		uint8_t palette = 0;

		bool operator< (const ProfileMatchKey &other) const
		{
			return std::tie(tileId, source, sourceIndex, palette) <
				std::tie(other.tileId, other.source, other.sourceIndex, other.palette);
		}
	};

	struct ObservedTile
	{
		struct Context
		{
			RemasterSourceType source = RemasterSourceType::Backdrop;
			uint16_t tileNumber = 0;
			uint16_t vramAddress = 0;
			uint64_t observations = 0;
			uint8_t sourceIndex = 0;
			uint8_t palette = 0;
		};

		struct ProfileOutcome
		{
			std::string assetGroup;
			std::string material;
			uint64_t observations = 0;
		};

		struct VisibleCell
		{
			uint16_t x = 0;
			uint16_t y = 0;
			uint16_t pixels = 0;
		};

		uint64_t hash = 0;
		uint64_t observations = 0;
		uint64_t visiblePixels = 0;
		uint64_t unmatchedProfileObservations = 0;
		uint64_t ambiguousProfileObservations = 0;
		std::set<size_t> conflictingRuleLines;
		uint32_t sourceMask = 0;
		uint16_t tileNumber = 0;
		uint16_t vramAddress = 0;
		uint8_t bitDepth = 0;
		uint8_t sourceIndex = 0;
		uint8_t palette = 0;
		RemasterSourceType source = RemasterSourceType::Backdrop;
		std::map<uint64_t, Context> contexts;
		std::map<uint32_t, VisibleCell> visibleCells;
		std::map<std::string, ProfileOutcome> profileOutcomes;
		uint16_t visibleMinX = 0;
		uint16_t visibleMinY = 0;
		uint16_t visibleMaxX = 0;
		uint16_t visibleMaxY = 0;
		uint8_t indices[64] = {};
	};

	std::atomic<RemasterDebugMode> requestedDebugMode { RemasterDebugMode::Original };
	// Inspection-only visibility; independent of user BG_Forced toggles and gameplay.
	std::atomic<uint8_t> requestedLayerView { 0 }; // 0 all, 1 BG1, 2 BG2
	uint8_t activeLayerView = 0;
	std::atomic<bool> requestedLiveFrames { false };
	std::atomic<bool> requestedInspectableFrames { false };
	// Producer requests full geometry for paused refresh/capture, independently
	// of lightweight running inspection and the user's lighting toggle.
	std::atomic<bool> requestedFullGeometry { false };
	std::atomic<bool> requestedRoomDiagnostics { false };
	std::atomic<bool> performanceMetricsEnabled { false };
	std::chrono::steady_clock::time_point performanceFrameStarted;
	std::chrono::steady_clock::time_point performanceLastFrameStarted;
	double performanceLastPresentedTime = 0.0;
	PerformanceMetrics performanceMetrics;
	std::mutex performanceMetricsMutex;
	RemasterDebugMode activeDebugMode = RemasterDebugMode::Original;
	std::vector<uint32_t> mainOwners;
	bool scenePass = false;
	bool sceneGeometryOnly = false;
	std::vector<uint16_t> sceneRgb;
	std::vector<uint16_t> mainPreMathRgb;
	std::vector<uint8_t> sceneDepth;
	std::vector<RemasterFramePixel> scenePixels;
	std::array<std::vector<RemasterFramePixel>,4> observedBgPixels;
	std::array<std::vector<uint8_t>,4> observedBgDepth;
	std::vector<uint32_t> subOwners;
	std::vector<uint64_t> mainTileHashes;
	std::vector<uint64_t> subTileHashes;
	std::vector<uint32_t> mainInstanceIds;
	std::vector<uint32_t> subInstanceIds;
	std::vector<uint8_t> mainTilePixels;
	std::vector<uint8_t> subTilePixels;
	RemasterFrame completedFrame;
	// Recording dependencies are separately owned, invalidated only at the same
	// producer boundary that changes the active profile/settings.
	std::shared_ptr<const RemasterProfile> recordingProfile;
	std::mutex inventoryMutex;
	RemasterProfile requestedProfile;
	RemasterProfile activeProfile;
	std::vector<RemasterDungeonHeightMap> activeDungeonHeightMaps;
	std::vector<RemasterDungeonHeightMap> requestedDungeonHeightMaps;
	RemasterDungeonHeightMap runtimeDungeonHeightMap;
	RemasterDungeonHeightMap previousRuntimeDungeonHeightMap;
	RemasterDungeonHeightMap runtimeDungeonBg1HeightMap;
	RemasterDungeonHeightMap previousRuntimeDungeonBg1HeightMap;
	struct OutgoingGeometry {
		bool valid=false,retired=false;uint16_t room=0xffff,destination=0xffff;
		uint64_t rom=0,session=0,profile=0;unsigned frames=0;
	};
	OutgoingGeometry outgoingGeometry;
	std::array<uint8_t,16384> outgoingFinalMaps = {};
	uint16_t runtimeDungeonObservedRoom = 0xffff;
	uint64_t runtimeDungeonHeightKey = 0;
	uint64_t runtimeDungeonObservedInputKey = 0;
	uint64_t runtimeDungeonHeightEpoch = 0;
	bool runtimeDungeonHeightValid = false;
	std::unique_ptr<RemasterDungeonProjectionCache> dungeonProjection[2];
	// Exact evidence key above advances on artwork changes; this key identifies
	// the last actual solve. Retained classification is heap-backed on small stacks.
	uint64_t runtimeDungeonSolveGeometryKey = 0;
	uint64_t dungeonGeometryReuseCount = 0;
	uint64_t dungeonClassifiedChangedCells = 0;
	std::unique_ptr<std::array<RemasterDungeonFloorContext::Placement,4096>> dungeonRetainedBg2;
	std::unique_ptr<std::array<RemasterDungeonFloorContext::Placement,4096>> dungeonRetainedBg1;
	std::unique_ptr<RemasterVisibleFaceTemplateCache> visibleFaceTemplateCache;
	std::shared_ptr<RemasterStaticRoomScene> staticRoomScene;
	std::unique_ptr<const RemasterDungeonRoomStructure> dungeonStructure;
	// Source-dependent solve output is a starting point for appearance refresh,
	// not a second solved-state cache. Only this room's original source can
	// restore generated relief/attachment masks when its exact usage returns.
	std::unique_ptr<const RemasterDungeonHeightMap> dungeonInitialAppearance[2];
	std::unique_ptr<const std::array<RemasterDungeonFloorContext::Placement,4096>> dungeonInitialTiles[2];
	std::array<uint8_t,16384> dungeonAppearanceWords,dungeonIncomingAppearanceWords;
	std::array<uint8_t,65536> dungeonAppearanceGraphics;
	bool dungeonAppearanceValid=false;
	std::shared_ptr<const RemasterDungeonReachability> dungeonLiveReachability;
	std::array<uint8_t,8192> dungeonMovementAttributes;
	RemasterDungeonRoomSeed dungeonMovementSeed;
	RemasterDungeonIngress dungeonMovementIngress;
	bool dungeonMovementValid=false;
	S9xRemasterVisibleFace::RoomBoundaryDatum dungeonBoundary;
	// Bounded exact-evidence animation states. Unlike equivalent reuse, this can
	// retain genuinely different solved geometry without merging those states.
	// Classification has no actor-plane/entry-datum dependency. Keep an exact
	// separate snapshot: observed solve inputs can advance before a solve succeeds.
	struct DungeonClassificationInputs {
		RemasterDungeonReplacementEvidence replacements;
		uint8_t replacementModule=255,replacementSubmodule=255,replacementCollision=255;
		bool replacementIndoors=false;
		bool valid=false, verified=false;
		uint8_t background=1;
		uint16_t graphicsBase=0, bg1GraphicsBase=0;
		uint16_t room=0xffff;
		uint64_t profile=0;
		uint64_t rom=0, session=0;
		bool research=false;
		bool templates=false;
		std::array<uint8_t,16384> maps;
		std::array<uint8_t,8192> attributes;
		std::array<uint8_t,65536> graphics;
		std::array<uint8_t,12876> templateBytes;
	};
	// Replace, never edit, the input payload on publication. Tests may revoke
	// cache eligibility via valid; the source proof has a const view of bytes.
	std::shared_ptr<DungeonClassificationInputs> dungeonClassificationInputs;
	// A classifier hit alone (or a resident appearance refresh) cannot
	// certify what the last successful physical solve used.
	std::shared_ptr<const DungeonClassificationInputs> dungeonSolvedClassificationInputs;
	struct DungeonSolvedArtworkState {
		uint64_t inputKey=0;
		DungeonClassificationInputs inputs;
		RemasterDungeonRoomSeed seed;
		RemasterDungeonIngress ingress;
		std::array<RemasterDungeonFloorContext::Stair,32> stairs;
		uint8_t stairCount=0,rise=0;
		RemasterDungeonHeightMap bg1,bg2;
		std::array<RemasterDungeonFloorContext::Placement,4096> placements1,placements2;
		std::shared_ptr<RemasterStaticRoomScene> scene;
		S9xRemasterVisibleFace::RoomBoundaryDatum boundary;
	};
	static constexpr size_t dungeonSolvedCapacity=3;
	std::vector<std::unique_ptr<DungeonSolvedArtworkState>> dungeonArtworkStates;
	// Classification ONLY: no solved maps, plane datums or support state. Three
	// exact artwork states cover recurring animation without extending solve life.
	struct DungeonClassifiedArtworkState {
		DungeonClassificationInputs inputs;
		std::array<RemasterDungeonFloorContext::Placement,4096> bg1,bg2;
	};
	static constexpr size_t dungeonClassificationCapacity=3;
	std::vector<std::unique_ptr<DungeonClassifiedArtworkState>> dungeonClassifiedArtworkStates;
	uint64_t dungeonArtworkStateHits=0;
	RemasterDungeonFloorContext::EntrySupport dungeonObservedEntrySupport;
	RemasterDungeonFloorContext::EntrySupport dungeonObservedBg1EntrySupport;
	bool dungeonObservedHasLinkSeed=false,dungeonObservedStairsAttested=false;
	bool dungeonObservedSettledEntry=false;
	struct TransitionSupport {
		bool valid=false, pending=false, doorObserved=false;
		uint16_t room=0xffff,destination=0xffff,x=0,y=0;
		uint8_t plane=0,rise=0;
		int base=0,cell=-1;
		RemasterDungeonDatumProvenance datum={};
		uint64_t state=0,profile=0,rom=0,session=0,event=0;
		unsigned age=0,frames=0;
		std::shared_ptr<const DungeonClassificationInputs> source;
		RemasterDungeonIngress ingress;
		RemasterDungeonRoomSeed seed;
		RemasterDungeonFloorContext::EntrySupport adapterEntry;
		std::array<RemasterDungeonFloorContext::Stair,32> stairs;
		std::array<uint16_t,2> ppuMapBase{};
		uint8_t stairCount=0,attributeState=255;
		bool hasLinkSeed=false,stairsAttested=false,comparePresentedWords=false;
	};
	TransitionSupport transitionSupport;
	uint64_t dungeonSession=1, dungeonTransitionSequence=0;
	RemasterDungeonFloorContext::EntrySupport runtimeEntrySupport;
	RemasterDungeonFloorContext::EntrySupport runtimeBg1EntrySupport;
	uint16_t runtimeEntryRoom=0xffff;
	uint64_t dungeonGeometryProfileKey = 0;
	bool dungeonGeometryProfileDirty = true;
	std::array<uint8_t, 16384> dungeonObservedMaps = {};
	std::array<uint8_t, 8192> dungeonObservedAttributes = {};
	std::array<uint8_t, 65536> dungeonObservedGraphics = {};
	std::array<uint8_t,12876> dungeonObservedTemplates = {};
	std::array<RemasterDungeonFloorContext::Stair, 32> dungeonObservedStairs = {};
	uint8_t dungeonObservedStairCount = 255;
	uint16_t dungeonObservedGraphicsBase = 0xffff;
	uint64_t dungeonObservedRomIdentity = 0;
	RemasterDungeonReplacementEvidence dungeonObservedReplacements;
	uint8_t dungeonObservedReplacementModule=255,dungeonObservedReplacementSubmodule=255;
	bool dungeonObservedReplacementIndoors=false,dungeonObservedVerified=false,dungeonObservedResearch=false;
	uint8_t dungeonObservedBackground=255;
	uint64_t dungeonObservedProducerRevision = 0;
	uint16_t dungeonObservedBg1GraphicsBase = 0xffff;
	const uint8_t *dungeonObservedTemplateData = nullptr;
	uint8_t dungeonObservedRise = 255;
	uint8_t dungeonObservedCollisionMode = 255;
	RemasterDungeonRoomSeed dungeonRoomSeed;
	RemasterDungeonIngress dungeonObservedIngress;
	uint64_t dungeonTraceEventKey = 0;
	bool dungeonSnapshotValid = false;
	bool dungeonHeightMapsPending = false;
	bool profilePending = false;
	RemasterSceneSettings requestedSceneSettings;
	bool sceneSettingsPending = false;
	std::map<std::string, RemasterDirectionalLight> requestedAreaLights;
	bool areaLightsPending = false;
	bool areaSceneSettingsPending = false;
	std::map<std::string, RemasterAreaSceneSettings> requestedAreaSceneSettings;
	std::atomic<uint32_t> currentArea{0xffff};
	RemasterAreaLightTransition areaLightTransition;
	bool captureHasProfile = false;
	std::string requestedInventoryPath;
	std::string activeInventoryPath;
	std::string requestedFramePath;
	std::string activeFramePath;
	RemasterAnimationCapture animationCapture;
	struct DungeonCaptureEvidence
	{
		RemasterDungeonFloorContext context;
		std::array<uint8_t,16384> maps;
		std::array<uint8_t,8192> attributes;
		std::array<uint8_t,65536> graphics;
		std::array<uint8_t,12876> templates;
		std::unique_ptr<RemasterDungeonWriteTrace> producerWrites;
		RemasterProfile profile;
		std::unique_ptr<RemasterDungeonHeightMap> map;
		std::unique_ptr<RemasterDungeonHeightMap> bg1DatumMap;
		uint64_t key=0,epoch=0;
		bool publishable=false;
	};
	std::unique_ptr<DungeonCaptureEvidence> animationDungeonEvidence;
	// Same finalized packet boundary as completedFrame. Producer-thread only;
	// paused captures must not sample newer RAM to recreate missing evidence.
	std::unique_ptr<DungeonCaptureEvidence> completedDungeonEvidence;
	std::shared_ptr<const RemasterProfile> completedEvidenceProfile;
	std::atomic<bool> requestedContextRoom{false};
	bool contextRoomFormatSupported=false;
	uint64_t contextRoomGeneration=0;
	std::shared_ptr<const RemasterContextRoomCapture> completedContextRoom;
	std::unique_ptr<RemasterOverworldCapture> animationOverworldEvidence;
	uint32_t requestedFrameCount = 1;
	uint32_t activeFrameCount = 0;
	std::string lastWrittenCapturePath;
	std::map<uint64_t, ObservedTile> observedTiles;
	std::map<ProfileMatchKey, RemasterProfileMatch> profileMatchCache;
	std::vector<RemasterFrameTileInstance> tileInstances;
	uint32_t hashCollisions = 0;
	uint64_t drawContexts = 0;
	uint64_t tileCacheVisits = 0;
	uint64_t currentTileHash = 0;
	size_t capturePitch = 0;
	size_t captureWidth = 0;
	size_t captureHeight = 0;
	RemasterSourceType currentSource = RemasterSourceType::Backdrop;
	uint16_t currentTile = 0;
	uint8_t currentSourceIndex = 0;
	uint8_t currentPpuPriority = 0;
	bool inventoryActive = false;
	bool frameCaptureActive = false;
	bool liveFramesActive = false;
	bool completedFrameAvailable = false;
	bool currentTileHashValid = false;
	bool currentDrawSupported = false;
	bool currentSubscreen = false;
	uint8_t currentTilePixel = 0xff;
};

inline RemasterState &S9xRemasterState (void)
{
	static RemasterState state;
	return state;
}

inline void S9xRemasterDropDungeonStructure(RemasterState &s)
{
	s.dungeonStructure.reset();
	s.dungeonAppearanceValid=false;
	s.dungeonMovementValid=false;s.dungeonLiveReachability.reset();
	for(auto &m:s.dungeonInitialAppearance)m.reset();
	for(auto &t:s.dungeonInitialTiles)t.reset();
}

inline void S9xRemasterInvalidateDungeonContinuity()
{
	if(auto &trace=S9xRemasterDungeonWritesStorage())trace->clear();
	auto &s=S9xRemasterState();s.dungeonSession++;
	for(auto &p:s.dungeonProjection)if(p)p->invalidate();
	s.transitionSupport={};s.runtimeEntrySupport={};s.runtimeBg1EntrySupport={};s.runtimeEntryRoom=0xffff;
	s.dungeonSnapshotValid=false;s.runtimeDungeonHeightValid=false;
	S9xRemasterDropDungeonStructure(s);
	s.dungeonRetainedBg2.reset();s.dungeonRetainedBg1.reset();s.runtimeDungeonSolveGeometryKey=0;
	s.dungeonArtworkStates.clear();
	s.staticRoomScene.reset();
	s.dungeonBoundary={};
	s.dungeonClassifiedArtworkStates.clear();s.dungeonClassificationInputs.reset();s.dungeonSolvedClassificationInputs.reset();
	s.runtimeDungeonHeightKey=0;s.runtimeDungeonObservedRoom=0xffff;
	s.dungeonRoomSeed={};
	s.previousRuntimeDungeonHeightMap.roomIndex=0xffff;
	s.previousRuntimeDungeonBg1HeightMap.roomIndex=0xffff;
	s.outgoingGeometry={};
	s.runtimeDungeonBg1HeightMap.roomIndex=0xffff;
}

inline void S9xRemasterSetDungeonResearchEnabled(bool enabled)
{
	if(S9xRemasterDungeonResearchEnabled()==enabled)return;
	S9xRemasterDungeonResearchEnabled()=enabled;
	S9xRemasterInvalidateDungeonContinuity();
	if(auto &trace=S9xRemasterDungeonWritesStorage())trace->enable(false);
	auto &s=S9xRemasterState();
	s.completedDungeonEvidence.reset();s.animationDungeonEvidence.reset();
	s.completedFrameAvailable=false;
}

// Render geometry lifetime is independent from grounded entry-support anchors.
// Latch BEFORE destination construction/room-ID updates, never after a re-solve.
inline void S9xRemasterObserveOutgoingGeometry(const RemasterDungeonFloorContext &c)
{
	auto &s=S9xRemasterState();auto &o=s.outgoingGeometry;
	auto expire=[&]{o={};s.previousRuntimeDungeonHeightMap.roomIndex=0xffff;s.previousRuntimeDungeonBg1HeightMap.roomIndex=0xffff;};
	if(!c.verifiedAlttpRom || !c.indoors || c.module!=7 || (s.dungeonGeometryProfileDirty && o.valid) ||
		(o.valid && (o.rom!=c.romIdentity || o.session!=s.dungeonSession || o.profile!=s.dungeonGeometryProfileKey))) {expire();return;}
	if(o.retired){if(!S9xRemasterDungeonRoomScroll(c.submodule))expire();return;}
	if(o.valid) {
		if(++o.frames>240) {expire();o.retired=true;return;}
		if(!S9xRemasterDungeonRoomScroll(c.submodule)) {expire();return;}
		if(c.roomIndex!=o.room) {
			// LoadNextRoom overwrites A2 with the destination at phase2. Once
			// observed, the latched edge (not that mutable scratch) owns the source.
			if((o.destination==0xffff && c.previousRoomIndex!=o.room &&
				!(c.previousRoomIndex==c.roomIndex && c.hasDestinationOrigin && c.constructionPhase>=S9xRemasterDungeonRoomLoadedPhase(c.submodule))) ||
				(o.destination!=0xffff && o.destination!=c.roomIndex)){expire();o.retired=true;return;}
			o.destination=c.roomIndex;
		}
		return;
	}
	if(!S9xRemasterDungeonRoomScroll(c.submodule) || !s.runtimeDungeonHeightValid)return;
	const auto room=s.runtimeDungeonHeightMap.roomIndex;
	// Teleport-door detection rewrites both A0 and A2 (the latter becomes a
	// synthetic cardinal neighbor) before the first handler02 frame. The last
	// published room is still the source: phases0/1 have not called LoadNextRoom.
	// Require the complete unchanged source maps, not an arbitrary stale cache.
	const int predecessorDelta=c.scrollDirection==0?16:c.scrollDirection==1?-16:c.scrollDirection==2?-1:1;
	const bool intactDoorSource=c.submodule==2 && c.constructionPhase<2 && c.scrollDirection<4 &&
		c.previousRoomIndex==uint16_t(c.roomIndex+predecessorDelta) &&
		s.dungeonSnapshotValid && c.constructedMaps &&
		std::equal(s.dungeonObservedMaps.begin(),s.dungeonObservedMaps.end(),c.constructedMaps);
	if(room==0xffff || (room!=c.roomIndex && room!=c.previousRoomIndex && !intactDoorSource) || s.runtimeDungeonBg1HeightMap.roomIndex!=room)return;
	s.previousRuntimeDungeonHeightMap=s.runtimeDungeonHeightMap;
	s.previousRuntimeDungeonBg1HeightMap=s.runtimeDungeonBg1HeightMap;
	s.outgoingFinalMaps=s.dungeonObservedMaps;
	o.valid=true;o.room=room;o.destination=c.roomIndex==room?0xffff:c.roomIndex;
	o.rom=c.romIdentity;o.session=s.dungeonSession;o.profile=s.dungeonGeometryProfileKey;o.frames=0;
}

inline void S9xRemasterRetireOutgoingGeometry(const RemasterDungeonFloorContext &c,uint32_t width,uint32_t height)
{
	auto &s=S9xRemasterState();const auto &o=s.outgoingGeometry;if(!o.valid || c.roomIndex==o.room)return;
	// With a pinned destination origin, test the actual viewport boundary. Older
	// captures cannot attest teleports; their conservative lifetime ends at settle.
	if(!c.hasDestinationOrigin)return;
	for(const auto &xy:{std::array<uint32_t,2>{0,0},{width?width-1:0,0},{0,height?height-1:0},{width?width-1:0,height?height-1:0}})
		if(S9xRemasterDungeonRoomForScreenPosition(c,xy[0],xy[1])==o.room)return;
	s.outgoingGeometry={};s.outgoingGeometry.retired=true;s.previousRuntimeDungeonHeightMap.roomIndex=0xffff;s.previousRuntimeDungeonBg1HeightMap.roomIndex=0xffff;
}

// Native 07/02 phases 0/1 still carry the source inventory, even though A0
// can already name the destination. Keep it separate from geometry inputs.
struct RemasterDungeonDepartureInventory {
	RemasterDungeonIngress ingress;
	RemasterDungeonReplacementEvidence replacements;
};

inline bool S9xRemasterDungeonSupportInputsOwned(const RemasterDungeonFloorContext &c)
{
	return !(S9xRemasterDungeonResearchEnabled() && c.producerWrites) && !c.placements &&
		!c.supportRelations && !c.wallSupportRelations && !c.doorwaySupportRelations && !c.seedExportReceiver &&
		!c.peerProducerPlacements && !c.peerShellMap && !c.peerShellPlacements && !c.peerCrestMap && !c.peerCrestPlacements &&
		!c.diagonalWriters && !c.diagonalFinalValueWriters && !c.reachability && !c.roomActorDatums && !c.roomActorSupport;
}

inline bool S9xRemasterDungeonSupportBytesMatch(const RemasterDungeonFloorContext &c,
	const RemasterState::DungeonClassificationInputs &a,const RemasterDungeonReplacementEvidence &replacements)
{
	// Exact producer inputs close the classification dependency set, including
	// both BGs and replacement words. Pointers to live RAM/VRAM are not proofs.
	return S9xRemasterDungeonSupportInputsOwned(c) && c.constructedMaps && c.collisionAttributes && c.graphics &&
		a.research==S9xRemasterDungeonResearchEnabled() && a.background==c.placementBackgroundIndex &&
		a.graphicsBase==c.graphicsBase && a.bg1GraphicsBase==c.bg1GraphicsBase &&
		a.replacementCollision==c.collisionMode && a.replacements==replacements &&
		a.templates==bool(c.dungeonTemplateData) &&
		!std::memcmp(a.maps.data(),c.constructedMaps,a.maps.size()) &&
		!std::memcmp(a.attributes.data(),c.collisionAttributes,a.attributes.size()) &&
		(!a.templates || !std::memcmp(a.templateBytes.data(),c.dungeonTemplateData,a.templateBytes.size())) &&
		(!std::memcmp(a.graphics.data(),c.graphics,a.graphics.size()) || [&] {
			auto graphicsContext=c;
			graphicsContext.replacementEvidence=replacements;
			if(!S9xRemasterDungeonResearchEnabled())graphicsContext.producerWrites=nullptr;
			return S9xRemasterDungeonGraphicsMatch(graphicsContext,a.graphics.data());
		}());
}

inline uint16_t S9xRemasterDungeonPpuWord(const RemasterDungeonFloorContext &c,unsigned bg,unsigned x,unsigned y);

// Observe ordinary door scrolls only. Module07/02 constructs the next room;
// stairs/falls/warps have distinct handlers and cannot imply a zero height delta.
inline void S9xRemasterObserveDungeonTransition(const RemasterDungeonFloorContext &c,
	const RemasterDungeonDepartureInventory *sourceInventory=nullptr)
{
		auto &s=S9xRemasterState();auto &t=s.transitionSupport;
	// Text suspends the dungeon without replacing its room. Discard a pending
	// door observation, but retain an already consumed room-entry support anchor.
	if(c.verifiedAlttpRom && c.indoors && c.module==14 && c.submodule==2 && c.savedModule==7 &&
		!s.dungeonGeometryProfileDirty && c.romIdentity && s.dungeonObservedRomIdentity==c.romIdentity) {t={};return;}
	if(!c.verifiedAlttpRom || !c.indoors || c.module!=7 || !c.romIdentity ||
		s.dungeonGeometryProfileDirty || (t.valid && (t.rom!=c.romIdentity || t.session!=s.dungeonSession || t.profile!=s.dungeonGeometryProfileKey || t.rise!=s.activeProfile.upperFloorHeight))) {
		t={};s.runtimeEntrySupport={};s.runtimeBg1EntrySupport={};s.runtimeEntryRoom=0xffff;return;
	}
	if(t.valid && !t.pending) {
		if(++t.age>8)t={};
		else if(c.submodule==2) {
			const int delta=int(c.roomIndex)-int(t.room);
			const bool adjacent=((delta==1 || delta==-1) && (c.roomIndex>>4)==(t.room>>4)) || delta==16 || delta==-16;
			const auto &ingress=sourceInventory?sourceInventory->ingress:c.ingress;
			const auto &replacements=sourceInventory?sourceInventory->replacements:c.replacementEvidence;
			// The first observed frame must still precede LoadNextRoom. After
			// latching, destination bytes never participate in this comparison.
			bool exactSource=c.constructionPhase<S9xRemasterDungeonRoomLoadedPhase(c.submodule) &&
				!c.hasCompletedTransitionAttributes && !c.hasDestinationOrigin && !c.roomTransitionFlags &&
				t.state && t.source && t.cell>=0 && t.cell<8192 && t.cell/4096==t.plane &&
				s.runtimeDungeonHeightValid && s.runtimeDungeonHeightMap.roomIndex==t.room &&
				(c.roomIndex==t.room || (adjacent && c.previousRoomIndex==t.room)) &&
				c.attributeConstructionState==t.attributeState && c.hasLinkMovementSeed==t.hasLinkSeed &&
				c.entrySupport==t.adapterEntry &&
				(!c.roomSeed.valid() || std::tie(c.roomSeed.x,c.roomSeed.y,c.roomSeed.plane)==std::tie(t.seed.x,t.seed.y,t.seed.plane)) &&
				c.structuralStairsAttested==t.stairsAttested && c.stairCount==t.stairCount &&
				std::equal(t.stairs.begin(),t.stairs.begin()+t.stairCount,c.stairs.begin()) && ingress==t.ingress &&
				S9xRemasterDungeonSupportBytesMatch(c,*t.source,replacements);
			// EndFrame may use independently read PPU words for resident support.
			// Re-read those exact registers/words, not a handler's raster flag.
			if(exactSource && t.comparePresentedWords) {
				exactSource=c.ppuMapBase==t.ppuMapBase && c.ppuMapSize==std::array<uint8_t,2>{3,3};
				for(int i=0;exactSource && i<8192;++i) {
					const auto *w=t.source->maps.data()+2*i;
					exactSource=S9xRemasterDungeonPpuWord(c,i>=4096?0:1,i%64,(i%4096)/64)==(w[0]|w[1]<<8);
				}
			}
			if(exactSource) {
				t.pending=true;t.doorObserved=true;t.destination=c.roomIndex==t.room?0xffff:c.roomIndex;
				t.event=++s.dungeonTransitionSequence;t.frames=0;
				t.source.reset(); // the verified event, not mutable destination bytes, owns continuity now
			} else t={};
		} else if(c.submodule || c.roomIndex!=t.room)t={};
	}
	if(t.pending) {
		if(++t.frames>240 || (c.submodule && c.submodule!=2 && c.submodule!=5) ||
			(c.roomIndex!=t.room && c.previousRoomIndex!=t.room && c.previousRoomIndex!=t.destination &&
			 !(c.submodule==2 && c.hasDestinationOrigin && c.constructionPhase>=2 && c.previousRoomIndex==c.roomIndex))) {t={};return;}
		if(c.roomIndex!=t.room) {
			const int delta=int(c.roomIndex)-int(t.room);
			if(!(((delta==1 || delta==-1) && (c.roomIndex>>4)==(t.room>>4)) || delta==16 || delta==-16)){t={};return;}
			if(t.destination!=0xffff && t.destination!=c.roomIndex){t={};return;}
			t.destination=c.roomIndex;
		}
	}
}

inline void S9xRemasterRecordGroundedDungeonSupport(const RemasterDungeonFloorContext &c,
	const RemasterDungeonFloorContext &raw,const RemasterDungeonHeightMap *m,bool currentInputs,bool presentedWords,
	const RemasterState::DungeonClassificationInputs *matchedSupportInputs)
{
	auto &s=S9xRemasterState();auto &t=s.transitionSupport;
	using Datum=RemasterDungeonDatumProvenance;
	// Continuity is a graph input for the next room. An override is a local
	// placement/actor datum, not an automatically transported door constraint.
	if(t.pending)return;
	if(c.submodule)return; // Observation owns handler frames; record only settled contact.
	t={}; // an unsuccessful current contact must not keep yesterday's proof
	if(!currentInputs || !c.groundedEvidence || c.module!=7 || c.constructionPhase || !c.roomSeed.valid() ||
		c.hasCompletedTransitionAttributes || c.hasDestinationOrigin || !c.romIdentity || !s.dungeonSnapshotValid ||
		(c.attributeConstructionState!=0 && c.attributeConstructionState!=5 && c.attributeConstructionState!=255) ||
		!s.runtimeDungeonHeightValid || s.runtimeDungeonHeightMap.roomIndex!=c.roomIndex ||
		m!=&s.runtimeDungeonHeightMap || !s.runtimeDungeonHeightKey || !c.collisionAttributes)return;
	if(m->withoutRoomOffsets)m=m->withoutRoomOffsets.get();
	if(!m->hasRoomGeometry || !m->roomDiagnostics)return;
	const int x=c.linkX&511,y=c.linkY&511,p=c.linkPlane&1;
	if(x>496 || y>487){t={};return;}
	int base=INT_MIN,id=-1,cell=-1;Datum datum=Datum::Unknown;
	for(int yy=(y+8)/8;yy<=(y+23)/8;yy++)for(int xx=x/8;xx<=(x+15)/8;xx++) {
		const int i=yy*64+xx;const auto &d=m->roomDiagnostics->cells[p*4096+i];
		const int b=S9xRemasterDungeonActorDatum(c,*m,p,i,true);
		const auto proof=m->floorDatumProvenance(p,i);
		if(!m->producerZeroFloor[i] || c.collisionAttributes[p*4096+i]!=0 || b==255 || d.floorId<0 || d.heightConflict ||
			(proof!=Datum::LegacyRelative && proof!=Datum::RoomDatum) ||
			(proof==Datum::RoomDatum && (m->planeOffsets[p][i]!=b || d.floorBase!=b || m->occupiedFloorOwners[p][i]!=d.floorId)) ||
			(base!=INT_MIN && (base!=b || id!=d.floorId || datum!=proof)))return;
		base=b;id=d.floorId;cell=p*4096+i;datum=proof;
	}
	const auto &a=s.dungeonSolvedClassificationInputs;
	if(!a || !a->valid || a->room!=c.roomIndex || a->rom!=c.romIdentity || a->session!=s.dungeonSession ||
		a->profile!=s.dungeonGeometryProfileKey || s.dungeonGeometryProfileDirty ||
		!(s.dungeonObservedEntrySupport==c.entrySupport) || !(s.dungeonObservedBg1EntrySupport==s.runtimeBg1EntrySupport) ||
		raw.hasLinkMovementSeed!=s.dungeonObservedHasLinkSeed || raw.structuralStairsAttested!=s.dungeonObservedStairsAttested ||
		raw.stairCount!=s.dungeonObservedStairCount || raw.stairCount>raw.stairs.size() ||
		!std::equal(raw.stairs.begin(),raw.stairs.begin()+raw.stairCount,s.dungeonObservedStairs.begin()) ||
		!(raw.ingress==s.dungeonObservedIngress) ||
		(a.get()!=matchedSupportInputs && !S9xRemasterDungeonSupportBytesMatch(raw,*a,raw.replacementEvidence)) ||
		(presentedWords && std::memcmp(a->maps.data(),c.constructedMaps,a->maps.size())))return;
	t.valid=true;t.room=c.roomIndex;t.x=c.linkX;t.y=c.linkY;t.plane=p;t.cell=cell;t.base=base;t.datum=datum;
	t.state=s.runtimeDungeonHeightKey;t.profile=s.dungeonGeometryProfileKey;t.rom=c.romIdentity;t.session=s.dungeonSession;
	t.rise=s.activeProfile.upperFloorHeight;
	t.source=a;t.ingress=raw.ingress;t.seed=s.dungeonRoomSeed;t.stairs=raw.stairs;t.stairCount=raw.stairCount;
	t.adapterEntry=raw.entrySupport;
	t.attributeState=raw.attributeConstructionState;t.hasLinkSeed=raw.hasLinkMovementSeed;t.stairsAttested=raw.structuralStairsAttested;
	t.comparePresentedWords=presentedWords && raw.roomRasterAligned && raw.ppuMapSize==std::array<uint8_t,2>{3,3};
	t.ppuMapBase=raw.ppuMapBase;
}

inline bool S9xRemasterEnabled (void)
{
	return S9xRemasterState().activeDebugMode != RemasterDebugMode::Original;
}

inline uint64_t S9xRemasterDungeonHeightInputKey (const RemasterDungeonFloorContext &context,
	uint8_t floorRise)
{
	uint64_t key = UINT64_C(1469598103934665603);
	auto mix = [&key] (uint8_t value) { key = (key ^ value) * UINT64_C(1099511628211); };
	mix(context.roomIndex & 255); mix(context.roomIndex >> 8);
	for(int b=0;b<8;b++)mix(uint8_t(context.romIdentity>>(b*8)));
	mix(context.collisionMode); mix(floorRise);
	mix(context.linkPlane & 1);
	if(!context.hasLinkMovementSeed)mix(0xff);
	mix(context.placementBackgroundIndex);
	mix(S9xRemasterDungeonResearchEnabled());
	if(S9xRemasterDungeonResearchEnabled() && context.producerWrites)for(int b=0;b<8;b++)mix(uint8_t(context.producerWrites->revision>>(8*b)));
	for(uint64_t v:{uint64_t(uint32_t(context.entrySupport.cell)),uint64_t(uint32_t(context.entrySupport.base)),
		uint64_t(context.entrySupport.predecessorRoom),context.entrySupport.predecessorState,context.entrySupport.transitionEvidence,context.entrySupport.destinationState,
		uint64_t(context.entrySupport.predecessorDatum),uint64_t(uint32_t(context.entrySupport.predecessorCell))})
		for(int b=0;b<8;b++)mix(uint8_t(v>>(8*b)));
	mix(context.dungeonTemplateData != nullptr);
	context.ingress.mixInto(mix);
	for(uint8_t b:S9xRemasterSerializeDungeonReplacementEvidence(context.replacementEvidence))mix(b);
	if(context.dungeonTemplateData) {
		for(int i=0;i<12876;i++)mix(context.dungeonTemplateData[i]);
	}
	if (context.constructedMaps)
		for (size_t i = 0; i < 16384; i++) mix(context.constructedMaps[i]);
	if (context.graphics && context.constructedMaps)
	{
		S9xRemasterDungeonGraphicsDependencies(context,[&](uint16_t at){mix(context.graphics[at]);});
	}
	mix(context.graphicsBase & 255); mix(context.graphicsBase >> 8);
	mix(context.bg1GraphicsBase & 255); mix(context.bg1GraphicsBase >> 8);
	if (context.collisionAttributes)
		for (size_t i = 0; i < 8192; i++) mix(context.collisionAttributes[i]);
	for (uint8_t i = 0; i < context.stairCount; i++)
	{
		const auto &stair = context.stairs[i];
		mix(stair.x); mix(stair.y); mix(stair.table); mix(stair.tableEntry);
		mix(stair.highIsNorth); mix(stair.changesPlane);
	}
	return key;
}

// Artwork identities are application/provenance inputs, not interchangeable
// geometry labels. Require exact activated metadata as well as final classified
// records. Normals/occlusion may constrain future ownership rules even when the
// current classifier happens to produce the same mask. Emission/material/artwork
// fields remain live frame inputs and are deliberately NOT reused here.
inline uint64_t S9xRemasterHashTile(uint8_t bitDepth,const uint8_t *indices);
inline uint8_t S9xRemasterDungeonNormalUphill(const RemasterAssetMetadata &asset)
{
	if(!asset.hasNormals)return 0;
	int sx=0,sy=0,samples=0;bool consistent=true;
	for(int pixel=0;pixel<64;++pixel) {
		const auto *n=asset.normalXyz.data()+pixel*3;
		if(n[0]==128 && n[1]==128 && n[2]==255)continue;
		const int x=int(n[0])-128,y=int(n[1])-128;
		const int nx=std::abs(x)>=16?(x>0?-1:1):0,ny=std::abs(y)>=16?(y>0?-1:1):0;
		if(!nx && !ny){consistent=false;continue;}
		if(samples && (sx!=nx || sy!=ny))consistent=false;
		sx=nx;sy=ny;++samples;
	}
	static constexpr int dx[]={0,0,-1,1,-1,1,-1,1},dy[]={-1,1,0,0,-1,-1,1,1};
	if(consistent && samples>=8)for(int k=0;k<8;++k)if(dx[k]==sx && dy[k]==sy)return 1<<k;
	return 0;
}

inline bool S9xRemasterDungeonArtworkGeometryEquivalent(const RemasterProfile &profile,
	uint64_t a,uint64_t b,bool liveChannels=false)
{
	if(a==b)return true;
	// Transparency participates in placement-border geometry even when neither
	// identity has authored metadata. A blank/nonblank animation must re-solve.
	static const uint64_t transparent=[](){uint8_t pixels[64]={};return S9xRemasterHashTile(4,pixels);}();
	if((a==transparent)!=(b==transparent))return false;
	const RemasterTileContentId ai={a,1,4},bi={b,1,4};
	// Named sources are occurrence-dependent (room/BG/cell), so a hash-pair
	// cache cannot prove their equivalence. Reclassify rather than retaining
	// stale applicability when VRAM changes identity at unchanged final words.
	for(const auto &id:{ai,bi}) {
		const auto contexts=profile.tileContexts.find(id);
		if(contexts!=profile.tileContexts.end() && !contexts->second.empty())return false;
		const auto asset=profile.assets.find(id);
		if(asset!=profile.assets.end() && (asset->second.geometryByFacing || asset->second.geometryByFlip))return false;
	}
	// Full-footprint matching depends on exact identity, including repeated slots.
	for(const auto &g:profile.obstacleGroups)for(const auto &m:g.members)if(m.tileId==ai || m.tileId==bi)return false;
	const auto x=profile.assets.find(ai),y=profile.assets.find(bi);
	if((x==profile.assets.end())!=(y==profile.assets.end()))return false;
	if(x!=profile.assets.end()) {
		auto fields=[](const RemasterAssetMetadata &t){return std::tie(
			t.tileRole,t.hasTileSemantics,t.tileSemanticContextDependent,t.tileSemanticNormals,t.tileSemanticCorner,
			t.hasHeight,t.height,
			t.hasOcclusion,t.occlusion,t.hasDoorframeMask,t.doorframeMask,t.doorwaySupport,t.doorwaySupportDirection,
			t.geometryByFacing,t.geometryByFlip);};
		if(fields(x->second)!=fields(y->second))return false;
		const auto &left=x->second,&right=y->second;
		if(!liveChannels) {
			if(std::tie(left.hasNormals,left.normalXyz,left.normalIgnoreTileTransform)!=
				std::tie(right.hasNormals,right.normalXyz,right.normalIgnoreTileTransform))return false;
		} else {
			// The classifier consumes the authored +Z contact mask, not
			// every local lighting vector. The renderer samples the current
			// occurrence's normal vectors and transform policy independently.
			const auto ground=[](const RemasterAssetMetadata &m,unsigned n) {
				return m.hasNormals && m.hasHeight && m.height[n]==0 && m.normalXyz[3*n]==128 &&
					m.normalXyz[3*n+1]==128 && m.normalXyz[3*n+2]==255;
			};
		for(unsigned n=0;n<64;++n)if(ground(left,n)!=ground(right,n))return false;
		}
	}
	for(const auto &g:profile.assetGroups) {
		const auto &ids=g.second.tileIds;
		if((std::find(ids.begin(),ids.end(),ai)!=ids.end())!=(std::find(ids.begin(),ids.end(),bi)!=ids.end()))return false;
	}
	return true;
}

inline auto S9xRemasterRoomOffsetBegin(const RemasterProfile &p,uint16_t room,uint8_t bg=0)
{
	return p.roomOffsets.lower_bound({room,0,0,bg});
}

inline bool S9xRemasterHasRoomOffsets(const RemasterProfile &p,uint16_t room)
{
	const auto first=S9xRemasterRoomOffsetBegin(p,room);
	return first!=p.roomOffsets.end() && first->first.area==room;
}

// Occurrence-dependent: audit both directions even if old/new hashes share
// equivalent global metadata. An unchanged guard result permits ink reuse.
inline bool S9xRemasterRoomOffsetGuardChanges(const RemasterProfile &p,uint16_t room,int bg,int cell,
	uint64_t oldHash,uint64_t newHash,uint16_t word)
{
	if(oldHash==newHash || p.roomOffsets.empty())return false;
	const auto r=p.roomOffsets.find({room,uint16_t(cell%64),uint16_t(cell/64),uint8_t(bg)});
	if(r==p.roomOffsets.end())return false;
	return S9xRemasterRoomOffsetMatches(r->second,oldHash,word&0x4000,word&0x8000)!=
		S9xRemasterRoomOffsetMatches(r->second,newHash,word&0x4000,word&0x8000);
}

inline uint16_t S9xRemasterDungeonPpuWord(const RemasterDungeonFloorContext &c,unsigned bg,unsigned x,unsigned y)
{
	const unsigned at=2*(c.ppuMapBase[bg]+1024*(2*(y/32)+x/32)+32*(y%32)+x%32);
	return c.graphics[uint16_t(at)]|c.graphics[uint16_t(at+1)]<<8;
}

// Apply after the production topology and inter-BG constraint passes. A manual
// datum can place an occurrence independently of its inferred base. It is not
// a movement seed, stair landing witness, cross-plane edge, or wall/floor role.
inline void S9xRemasterApplyRoomOffsets(const RemasterProfile &p,uint8_t bg,
	const RemasterDungeonFloorContext::Placement *tiles,RemasterDungeonHeightMap &m,bool retainUnedited=false,bool surfaceOnly=false)
{
	if(!tiles || (!surfaceOnly && !m.hasRoomGeometry) || m.authoredRoomOffsets)return;
	using Surface=RemasterDungeonFloorContext::Surface;
	std::shared_ptr<std::array<uint8_t,4096>> accepted;
	std::shared_ptr<RemasterRoomDiagnostics> diagnostics;
	std::shared_ptr<RemasterDungeonHeightMap::PlacedFloorSupport> placed;
	std::shared_ptr<std::array<RemasterOccurrenceGeometryStatus,4096>> status;
	for(auto r=S9xRemasterRoomOffsetBegin(p,m.roomIndex,bg);r!=p.roomOffsets.end() &&
		r->first.area==m.roomIndex && r->first.background==bg;++r) {
		const auto &at=r->first;const auto &edit=r->second;
		if(!S9xRemasterValidRoomOffset(at,edit))continue;
		const int i=at.y*64+at.x;const auto &t=tiles[i];
		if(!t.opaqueMask || !S9xRemasterRoomOffsetMatches(edit,t.tileHash,t.hflip,t.vflip) ||
			m.producerHashes[i]!=t.tileHash || m.producerFlips[i]!=(t.hflip|(t.vflip<<1)))continue;
		if(!accepted) {
			if(retainUnedited)m.withoutRoomOffsets=std::make_shared<RemasterDungeonHeightMap>(m);
			accepted=std::make_shared<std::array<uint8_t,4096>>();
		}
		(*accepted)[i]=1;
		const int old=m.offsets[i];
		const bool floor=t.surface==Surface::Floor || t.diagnosticAuthoredFloor;
		int acceptedFloor=-1;
		if(!surfaceOnly && m.roomDiagnostics && old!=255) {
			unsigned floorMask=0,surfaceMask=0;bool conflict=false;
			for(int plane=0;plane<2;++plane) {
				const auto &d=m.roomDiagnostics->cells[plane*4096+i];
				conflict|=d.heightConflict;
				// Exact pre-existing placement base and occupied ownership; a
				// visible edit must not write to a separate bridge/underpass.
				if(floor && !t.structuralReplacement && !m.producerObstacle[i] && !m.producerOwnedStair[i] &&
					m.hasPlaneOffsets && !d.wall && d.planeObserved && d.floorId>=0 &&
					(t.structuralFloorPlaneMask&(1<<plane)) &&
					m.occupiedFloorOwners[plane][i]>=0 && d.floorBase==old && m.planeOffsets[plane][i]==old)
					floorMask|=1u<<plane;
				if(m.structuralPlaneOffsets[plane][i]==old)surfaceMask|=1u<<plane;
			}
			if(!conflict && (floorMask==1 || floorMask==2)) {
				const int plane=floorMask==2;
				acceptedFloor=plane;
				(*accepted)[i]|=2<<plane;
				m.planeOffsets[plane][i]=edit.offset;
				if(!diagnostics)diagnostics=std::make_shared<RemasterRoomDiagnostics>(*m.roomDiagnostics);
				auto &d=diagnostics->cells[plane*4096+i];d.floorBase=edit.offset;
				if(d.lowerFloorDistance==0 && d.lowerFloorId==d.floorId)d.lowerFloorBase=edit.offset;
			}
			if(!conflict && !floor && !m.producerOwnedStair[i] && (surfaceMask==1 || surfaceMask==2))
				m.structuralPlaneOffsets[surfaceMask==2][i]=edit.offset;
		}
		if(!surfaceOnly && m.roomDiagnostics && m.placedFloorSupport && floor && m.acceptsPlacedFloorDatum(i,(*m.placedFloorSupport)[i]) && (*m.placedFloorSupport)[i].base==old) {
			const auto &v=(*m.placedFloorSupport)[i];
			const int witness=v.adjacentWitness>=0?v.adjacentWitness:i;
			const auto &d=m.roomDiagnostics->cells[v.plane*4096+i];
			if((acceptedFloor<0 || acceptedFloor==v.plane) && witness<4096 && v.placedOwner>=0 && v.placedOwner==m.occupiedFloorOwners[v.plane][witness] &&
				!d.heightConflict && !m.roomDiagnostics->cells[(1-v.plane)*4096+i].heightConflict) {
				if(!placed)placed=std::make_shared<RemasterDungeonHeightMap::PlacedFloorSupport>(*m.placedFloorSupport);
				(*placed)[i].base=edit.offset; // retain the existing witness, not occupancy
			}
		}
		if(m.currentOccurrenceStatus && (*m.currentOccurrenceStatus)[i]!=RemasterOccurrenceGeometryStatus::Inherit) {
			if(!status)status=std::make_shared<std::array<RemasterOccurrenceGeometryStatus,4096>>(*m.currentOccurrenceStatus);
			(*status)[i]=RemasterOccurrenceGeometryStatus::Inherit;
		}
		m.offsets[i]=edit.offset;
	}
	if(!accepted)return;
	m.authoredRoomOffsets=std::move(accepted);
	if(diagnostics)m.roomDiagnostics=std::move(diagnostics);
	if(placed)m.placedFloorSupport=std::move(placed);
	if(status)m.currentOccurrenceStatus=std::move(status);
	// A whole occurrence pin supersedes the split frame datum, not local relief.
	m.doorframeAttachments.erase(std::remove_if(m.doorframeAttachments.begin(),m.doorframeAttachments.end(),
		[&](const auto &a){return m.hasAuthoredRoomOffset(a.cell);}),m.doorframeAttachments.end());
}

// Nonzero collision modes do not publish gameplay geometry. Only a stable,
// attested loaded PPU raster can publish a manual BG datum in these modes.
// This path never creates a height map, consumes actors, changes a local
// channel, or exports support into a transition, stair or offscreen emitter.
inline bool S9xRemasterProjectUnsupportedDungeonRoomBases(RemasterFrame &f,
	const RemasterDungeonFloorContext &c,const RemasterProfile &p)
{
	if(!f.width || !c.collisionMode || !c.verifiedAlttpRom || !c.indoors || !c.romIdentity ||
		c.module!=7 || c.submodule || c.constructionPhase || c.roomTransitionFlags || c.hasDestinationOrigin ||
		!c.roomRasterAttested || !c.roomRasterAligned || c.ppuMapSize!=std::array<uint8_t,2>{3,3} ||
		!c.graphics || p.romSha256!=f.profileRomSha256 || !S9xRemasterHasRoomOffsets(p,c.roomIndex))return false;
	struct Pin { const RemasterRoomOffset *value=nullptr;uint64_t opaque=0;uint16_t word=0; };
	auto pins=std::make_unique<std::array<std::array<Pin,4096>,2>>();
	std::map<uint16_t,std::pair<uint64_t,uint64_t>> artwork;
	bool any=false;
	for(auto row=S9xRemasterRoomOffsetBegin(p,c.roomIndex);row!=p.roomOffsets.end() && row->first.area==c.roomIndex;++row) {
		const auto &at=row->first;const auto &edit=row->second;
		if(!S9xRemasterValidRoomOffset(at,edit))continue;
		const uint16_t word=S9xRemasterDungeonPpuWord(c,at.background,at.x,at.y);
		if(edit.hflip!=bool(word&0x4000) || edit.vflip!=bool(word&0x8000))continue;
		const uint16_t graphicsBase=!at.background && c.bg1GraphicsBase!=0xffff?c.bg1GraphicsBase:c.graphicsBase;
		const uint16_t addr=uint16_t(graphicsBase+(word&1023)*32);
		auto found=artwork.find(addr);
		if(found==artwork.end()) {
			uint8_t ink[64];
			uint64_t opaque=0;
			for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x) {
				unsigned v=0;for(unsigned b=0;b<4;++b)v|=((c.graphics[uint16_t(addr+(b/2)*16+y*2+b%2)]>>(7-x))&1)<<b;
				ink[y*8+x]=v;if(v)opaque|=UINT64_C(1)<<(y*8+x);
			}
			found=artwork.emplace(addr,std::make_pair(S9xRemasterHashTile(4,ink),opaque)).first;
		}
		if(!found->second.second || found->second.first!=edit.tile.hash)continue;
		(*pins)[at.background][at.y*64+at.x]={&edit,found->second.second,word};
		any=true;
	}
	if(!any)return false;
	const size_t original=f.tileInstances.size();
	std::map<std::pair<uint32_t,unsigned>,uint32_t> clones;
	for(auto *r:{&f.mainPixels,&f.subPixels,&f.scenePixels,&f.observedBgPixels[0],&f.observedBgPixels[1]})
		for(size_t row=0,y=c.backgroundScrollY&511;row<r->size();row+=f.width,y=(y+1)&511)
			for(size_t n=row,x=c.backgroundScrollX&511,end=row+std::min<size_t>(f.width,r->size()-row);n<end;++n,x=(x+1)&511) {
				auto &px=(*r)[n];if(!px.instanceId || px.instanceId>original || px.tilePixel>=64)continue;
				const auto &i=f.tileInstances[px.instanceId-1];const unsigned bg=i.sourceIndex;
				if(i.source!=RemasterSourceType::Background || bg>1 || px.owner>>16!=((unsigned(RemasterSourceType::Background)<<8)|bg) ||
					S9xRemasterInstanceGeometryUnresolved(i))continue;
				const unsigned cell=(y/8)*64+x/8;const auto &pin=(*pins)[bg][cell];
				if(!pin.value || !(pin.opaque&(UINT64_C(1)<<px.tilePixel)) || !(pin.value->tile==i.tileId) ||
					pin.value->hflip!=i.hFlip || pin.value->vflip!=i.vFlip ||
					i.tileNumber!=(pin.word&1023) || i.palette!=((pin.word>>10)&7) || i.ppuPriority!=((pin.word>>13)&1) ||
					px.tilePixel!=(i.vFlip?7-y%8:y%8)*8+(i.hFlip?7-x%8:x%8))continue;
				const auto key=std::make_pair(px.instanceId,bg*4096+cell);
				auto hit=clones.find(key);
				if(hit==clones.end()) {
					auto copy=i;copy.heightOffset=pin.value->offset;copy.hasAuthoredRoomBase=true;
					copy.supportedFloorBase=255;copy.visualClaim={};copy.shiftPlacementId=0;
					const uint32_t id=uint32_t(f.tileInstances.size()+1);
					f.contextLocations.emplace(id,RemasterContextLocation{c.roomIndex,uint16_t(x/8),uint16_t(y/8),uint8_t(bg)});
					if(const auto g=f.contextGeometry.find(px.instanceId);g!=f.contextGeometry.end())f.contextGeometry.emplace(id,g->second);
					f.tileInstances.push_back(std::move(copy));hit=clones.emplace(key,id).first;
				}
				px.instanceId=hit->second;
			}
	if(clones.empty())return false;
	f.schemaVersion=std::max(f.schemaVersion,48u);
	return true;
}

// Exact classifier dependency proof for artwork-only changes. The classifier
// reads decoded identities only through profile metadata/group membership; ROM
// assembly ownership reads final words, not palette-index pixels. Those complete
// dependencies have already been byte-compared by the caller. Preserve EVERY
// retained classified record, refreshing only its producer identity after ALL
// changed usages prove equal activated metadata. Rejection mutates nothing.
inline uint64_t S9xRemasterHashTile(uint8_t bitDepth,const uint8_t *indices);
inline bool S9xRemasterRefreshDungeonArtworkGeometry(const RemasterDungeonFloorContext &c,
	const RemasterProfile &profile,RemasterState &s)
{
#ifdef ALTTP_TEST_CACHE_STAGES
	auto &stages=S9xRemasterDungeonCacheStages();RemasterDungeonStageTimer stage(stages.proofMs,stages.proofs);
#endif
	if(!c.constructedMaps || !c.graphics || !s.dungeonRetainedBg1 || !s.dungeonRetainedBg2)return false;
	std::map<uint16_t,std::pair<uint64_t,uint64_t>> ink;
	std::map<std::pair<uint64_t,uint64_t>,bool> equal;
	auto fresh=std::make_unique<std::array<std::array<uint64_t,4096>,2>>();
	uint64_t changed=0;
	for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
		const int offset=(bg?0:8192)+i*2;
		const int word=c.constructedMaps[offset]|c.constructedMaps[offset+1]<<8;
		const uint16_t address=uint16_t((!bg && c.bg1GraphicsBase!=0xffff?c.bg1GraphicsBase:c.graphicsBase)+(word&1023)*32);
		auto found=ink.find(address);
		if(found==ink.end()) {
			uint8_t pixels[64];
			uint64_t opaque=0;
			for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
				int v=0;for(int b=0;b<4;b++) {
					const uint16_t at=uint16_t(address+b/2*16+y*2+b%2);
					v|=((c.graphics[at]>>(7-x))&1)<<b;
				}
				pixels[y*8+x]=v;
				if(v)opaque|=UINT64_C(1)<<(y*8+x);
			}
			found=ink.emplace(address,std::make_pair(S9xRemasterHashTile(4,pixels),opaque)).first;
		}
		const auto &placement=bg?(*s.dungeonRetainedBg2)[i]:(*s.dungeonRetainedBg1)[i];
		// Activated roles alone cannot retain an opaque/partially covered
		// landing witness when only the tile graphics bytes changed.
		if(placement.opaqueMask!=found->second.second)return false;
		const auto old=placement.tileHash,hash=found->second.first;(*fresh)[bg][i]=hash;
		if(old==hash)continue;
		if(S9xRemasterRoomOffsetGuardChanges(profile,c.roomIndex,bg,i,old,hash,word))return false;
		changed++;
		const auto pair=std::make_pair(old,hash);auto test=equal.find(pair);
		if(test==equal.end())test=equal.emplace(pair,S9xRemasterDungeonArtworkGeometryEquivalent(profile,old,hash)).first;
		if(!test->second)return false;
	}
	for(int i=0;i<4096;i++) {
		(*s.dungeonRetainedBg1)[i].tileHash=s.runtimeDungeonBg1HeightMap.producerHashes[i]=(*fresh)[0][i];
		(*s.dungeonRetainedBg2)[i].tileHash=s.runtimeDungeonHeightMap.producerHashes[i]=(*fresh)[1][i];
	}
	s.dungeonClassifiedChangedCells=changed;
	return true;
}

inline std::unique_ptr<RemasterState::DungeonCaptureEvidence> S9xRemasterPinDungeonCaptureEvidence(
	const RemasterDungeonFloorContext *c,const RemasterProfile &profile,
	const RemasterDungeonHeightMap *map,uint64_t key,uint64_t epoch,bool publishable,bool copyProfile=true,
	const RemasterDungeonHeightMap *bg1=nullptr)
{
	if(!c || !c->verifiedAlttpRom || !c->indoors)return nullptr;
	auto evidence=std::make_unique<RemasterState::DungeonCaptureEvidence>();
	if(bg1 && bg1->hasUnresolvedDoorDatums && bg1->roomIndex==c->roomIndex)
		evidence->bg1DatumMap=std::make_unique<RemasterDungeonHeightMap>(*bg1);
	evidence->context=*c;evidence->context.placements=nullptr;
	evidence->context.diagonalWriters=nullptr;evidence->context.diagonalFinalValueWriters=nullptr; // borrowed reference-only evidence
	evidence->context.producerWrites=nullptr; // live observer is mutable; never retain as capture proof
	evidence->context.peerProducerPlacements=nullptr;
	evidence->context.peerShellPlacements=nullptr;evidence->context.peerShellMap=nullptr;
	evidence->context.peerCrestPlacements=nullptr;evidence->context.peerCrestMap=nullptr;
	if(c->producerWrites) {
		evidence->producerWrites=std::make_unique<RemasterDungeonWriteTrace>(*c->producerWrites);
		evidence->context.producerWrites=evidence->producerWrites.get();
	}
	evidence->context.supportRelations=nullptr; // solve-local pointer, never retain
	evidence->context.wallSupportRelations=nullptr;
	evidence->context.doorwaySupportRelations=nullptr;
	auto &p=evidence->context;
	p.movementCache=nullptr;
	p.retainedOutgoingMaps=nullptr;
	p.roomActorDatums=nullptr;
	p.roomActorSupport=nullptr; // room lifetime may end before capture publication
	if(c->constructedMaps){std::copy_n(c->constructedMaps,16384,evidence->maps.begin());p.constructedMaps=evidence->maps.data();}
	if(c->collisionAttributes){std::copy_n(c->collisionAttributes,8192,evidence->attributes.begin());p.collisionAttributes=evidence->attributes.data();}
	if(c->graphics){std::copy_n(c->graphics,65536,evidence->graphics.begin());p.graphics=evidence->graphics.data();}
	if(c->dungeonTemplateData){std::copy_n(c->dungeonTemplateData,12876,evidence->templates.begin());p.dungeonTemplateData=evidence->templates.data();}
	if(copyProfile)evidence->profile=profile;
	if(map)evidence->map=std::make_unique<RemasterDungeonHeightMap>(*map);
	evidence->key=key;evidence->epoch=epoch;evidence->publishable=publishable;
	return evidence;
}

inline void S9xRemasterWriteDungeonCaptureEvidence (const std::string &path,
	const RemasterDungeonFloorContext &c, const RemasterProfile &profile,
	const RemasterDungeonHeightMap *map, uint64_t key, uint64_t epoch, bool publishable,
	const RemasterDungeonHeightMap *bg1=nullptr)
{
	// Independent sidecars preserve complete live inputs; the viewport packet
	// alone cannot reproduce a solve. Never write to the loaded source profile.
	if (!c.verifiedAlttpRom || !c.indoors) return;
	std::string text; std::vector<RemasterProfileDiagnostic> errors;
	if (!S9xRemasterSerializeProfile(profile, text, errors)) return;
	uint64_t digest = UINT64_C(14695981039346656037);
	for (unsigned char b : text) digest = (digest ^ b) * UINT64_C(1099511628211);
	std::ofstream pinned(path + ".profile.toml", std::ios::binary); pinned << text;
	std::ofstream input(path + ".dungeon-input.bin", std::ios::binary);
	bool complete = c.constructedMaps && c.collisionAttributes && c.graphics;
	if (complete) {
		input.write("ALTPDI1\0", 8);
		input.write(reinterpret_cast<const char *>(c.constructedMaps), 16384);
		input.write(reinterpret_cast<const char *>(c.collisionAttributes), 8192);
		input.write(reinterpret_cast<const char *>(c.graphics), 65536);
		if(c.ingress.available) {
			std::vector<uint8_t> bytes={'A','L','T','P','I','N',uint8_t(c.ingress.hasToggleInventory?'3':'2'),0};
			RemasterFrameSerialization::U16(bytes,c.roomIndex);
			RemasterFrameSerialization::U64(bytes,S9xRemasterDungeonIngressInput(c.constructedMaps,c.collisionAttributes));
			bytes.insert(bytes.end(),c.ingress.slots.begin(),c.ingress.slots.end());
			if(c.ingress.hasToggleInventory)bytes.insert(bytes.end(),c.ingress.toggles.begin(),c.ingress.toggles.end());
			std::ofstream ingress(path+".dungeon-ingress.bin",std::ios::binary);
			ingress.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
		}
	}
	// Optional verified template evidence is separate: old ALTPDI1 consumers
	// remain byte-compatible, and no ROM graphics are copied into the sidecar.
	if(c.dungeonTemplateData) {
		std::ofstream templates(path+".dungeon-templates.bin",std::ios::binary);
		templates.write("ALTPDT1\0",8);
		templates.write(reinterpret_cast<const char *>(c.dungeonTemplateData),12876);
	}
	if(c.producerWrites) {
		std::vector<uint8_t> bytes={'A','L','T','P','D','W','1',0};
		RemasterFrameSerialization::U16(bytes,c.producerWrites->room);
		RemasterFrameSerialization::U64(bytes,c.producerWrites->revision);
		for(const auto &w:c.producerWrites->cells) {
			RemasterFrameSerialization::U64(bytes,w.owner);
			for(uint16_t v:{w.source,w.origin,w.word,w.dispatch})RemasterFrameSerialization::U16(bytes,v);
			bytes.push_back(w.part);bytes.push_back(w.operation);
		}
		std::ofstream trace(path+".dungeon-writes.bin",std::ios::binary);
		trace.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
	}
	if(c.hasTerrainActors) {
		// Additive sidecar: ALTPDI1 and schema30 remain byte-compatible. The
		// evidence context is value-owned with the FIRST completed capture frame.
		std::vector<uint8_t> bytes={'A','L','T','P','D','A','1',0};
		RemasterFrameSerialization::U16(bytes,c.actorScrollX);RemasterFrameSerialization::U16(bytes,c.actorScrollY);
		RemasterFrameSerialization::U16(bytes,uint16_t(c.linkZ));
		for(const auto &a:c.terrainActors){RemasterFrameSerialization::U16(bytes,a.x);RemasterFrameSerialization::U16(bytes,a.y);for(uint8_t b:{a.state,a.kind,a.z,a.plane})bytes.push_back(b);}
		for(const auto &o:c.terrainOam){RemasterFrameSerialization::U16(bytes,o.x);for(uint8_t b:{o.y,o.name,o.flags,o.size})bytes.push_back(b);}
		std::ofstream actors(path+".terrain-input.bin",std::ios::binary);actors.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
	}
	if(c.hasObstacleActors) {
		std::vector<uint8_t> bytes={'A','L','T','P','S','A','2',0};
		RemasterFrameSerialization::U16(bytes,c.actorScrollX);RemasterFrameSerialization::U16(bytes,c.actorScrollY);
		for(const auto &a:c.obstacleActors) {
			RemasterFrameSerialization::U16(bytes,a.x);RemasterFrameSerialization::U16(bytes,a.y);
			for(uint8_t b:{a.type,a.state,a.z,a.plane,a.xSubpixel,a.xVelocity,a.yVelocity,uint8_t(a.hasMotion)})bytes.push_back(b);
		}
		std::ofstream actors(path+".sprite-input.bin",std::ios::binary);actors.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
	}
	if(c.replacementEvidence.available) {
		const auto bytes=S9xRemasterSerializeDungeonReplacementEvidence(c.replacementEvidence);
		std::ofstream replacement(path+".replacement-input.bin",std::ios::binary);
		replacement.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
	}
	std::ofstream out(path + ".dungeon.json");
	out << "{\"format\":\"alttp-live-height-evidence-v1\",\"rom_sha256\":\"" << profile.romSha256
		<< "\",\"profile_serialized_fnv1a64\":\"" << std::hex << digest << std::dec
		<< "\",\"room\":" << c.roomIndex << ",\"previous_room\":" << c.previousRoomIndex
		<< ",\"submodule\":" << int(c.submodule) << ",\"collision_mode\":" << int(c.collisionMode)
		<< ",\"module\":" << int(c.module) << ",\"construction_phase\":" << int(c.constructionPhase)
		<< ",\"saved_module\":" << int(c.savedModule)
		<< ",\"room_transition_flags\":" << int(c.roomTransitionFlags)
		<< ",\"attribute_construction_state\":" << int(c.attributeConstructionState)
		<< ",\"completed_transition_attributes\":" << (c.hasCompletedTransitionAttributes?"true":"false")
		<< ",\"straight_stair_plane\":" << int(c.straightStairPlane)
		<< ",\"scroll_direction\":" << int(c.scrollDirection)
		<< ",\"destination_origin\":[" << c.destinationOriginX << ',' << c.destinationOriginY << ']'
		<< ",\"destination_origin_attested\":" << (c.hasDestinationOrigin?"true":"false")
		<< ",\"link_xy\":[" << c.linkX << ',' << c.linkY << "],\"plane\":" << int(c.linkPlane)
		<< ",\"scroll\":[" << c.backgroundScrollX << ',' << c.backgroundScrollY << ']'
		<< ",\"graphics_base\":" << c.graphicsBase << ",\"bg1_graphics_base\":" << c.bg1GraphicsBase << ",\"rise\":" << int(profile.upperFloorHeight)
		<< ",\"ppu_map_base\":[" << c.ppuMapBase[0] << ',' << c.ppuMapBase[1]
		<< "],\"ppu_map_size\":[" << int(c.ppuMapSize[0]) << ',' << int(c.ppuMapSize[1]) << ']'
		<< ",\"complete_inputs\":" << (complete ? "true" : "false")
		<< ",\"publishable_inputs\":" << (publishable ? "true" : "false")
		<< ",\"cache_key\":" << key << ",\"epoch\":" << epoch << ",\"stairs\":[";
	for (int i=0;i<c.stairCount;i++) {
		if(i) out << ','; const auto &s=c.stairs[i];
		out << '[' << int(s.x) << ',' << int(s.y) << ',' << s.highIsNorth << ',' << s.changesPlane << ']';
	}
	out << "],\"applied_map_room\":" << (map ? map->roomIndex : 65535);
	out << ",\"entry_support\":{\"cell\":" << c.entrySupport.cell << ",\"base\":" << c.entrySupport.base
		<< ",\"predecessor_room\":" << c.entrySupport.predecessorRoom << ",\"predecessor_state\":" << c.entrySupport.predecessorState
		<< ",\"transition_evidence\":" << c.entrySupport.transitionEvidence << ",\"destination_state\":" << c.entrySupport.destinationState
		<< ",\"predecessor_cell\":" << c.entrySupport.predecessorCell << ",\"predecessor_datum_provenance\":" << unsigned(c.entrySupport.predecessorDatum) << '}';
	const auto &session=S9xRemasterState();
	out << ",\"continuity_session\":" << session.dungeonSession << ",\"rom_identity\":" << c.romIdentity
		<< ",\"grounded_evidence\":" << (c.groundedEvidence?"true":"false");
	if(c.roomSeed.valid())out << ",\"room_seed\":[" << c.roomSeed.x << ',' << c.roomSeed.y << ',' << unsigned(c.roomSeed.plane) << ']';
	out << ",\"layout_evidence\":";
	S9xRemasterWriteDungeonLayoutEvidenceJson(out,c.layoutEvidence);
	if(map) {
		out<<",\"door_seeds\":";
		S9xRemasterWriteDungeonDoorSeeds(out,map->reachability?&map->reachability->doorSeeds:nullptr);
		out<<",\"unresolved_door_room_datums\":";S9xRemasterWriteDoorRelativeDatums(out,*map);
		if(bg1 && bg1->roomIndex==map->roomIndex) {
			out<<",\"bg1_unresolved_door_room_datums\":";S9xRemasterWriteDoorRelativeDatums(out,*bg1);
		}
		out << ",\"configured_stair_fallbacks\":" << map->configuredStairFallbacks
			<< ",\"persistent_support_required\":["<<map->persistentSupportRequired[0]<<','<<map->persistentSupportRequired[1]<<']'
			<< ",\"persistent_support_missing\":["<<map->persistentSupportMissing[0]<<','<<map->persistentSupportMissing[1]<<']'
			<< ",\"entry_support_consumed\":" << (map->entrySupportConsumed?"true":"false")
			<< ",\"entry_relative_connection\":" << (map->entryRelativeConnection?"true":"false");
		out << ",\"required_planes\":[" << map->requiredPlaneCells[0] << ',' << map->requiredPlaneCells[1]
			<< "],\"missing_planes\":[" << map->unknownPlaneCells[0] << ',' << map->unknownPlaneCells[1]
			<< "],\"solved_walls\":" << map->solvedWallCells << ",\"unknown_walls\":" << map->unknownWallCells
			<< ",\"structural_conflicts\":" << map->structuralConflicts << ",\"plane_bases\":[";
		for(int p=0;p<2;p++){if(p)out<<',';out<<'[';for(int i=0;i<4096;i++){if(i)out<<',';out<<int(map->planeOffsets[p][i]);}out<<']';}
		out << "],\"visible_bases\":[";
		for(int i=0;i<4096;i++){if(i)out<<',';out<<int(map->offsets[i]);}out<<']';
		out << ",\"candidate_floor_cells\":[" << map->candidateFloorCells[0] << ',' << map->candidateFloorCells[1]
			<< "],\"unobserved_floor_cells\":[" << map->unobservedFloorCells[0] << ',' << map->unobservedFloorCells[1]
			<< "],\"disconnected_plane_candidates\":" << (map->disconnectedPlaneCandidates?"true":"false")
			<< ",\"plane_relationship_unresolved\":" << (map->planeRelationshipUnresolved?"true":"false");
		out << ",\"geometry_component_issues\":[";
		for(size_t i=0;i<map->geometryGroupIssues.size();i++){
			if(i)out<<',';const auto &g=map->geometryGroupIssues[i];
			out << "{\"nodes\":" << g.nodes << ",\"mismatches\":" << g.mismatches
				<< ",\"negative\":" << g.negative << ",\"overflow\":" << g.overflow
				<< ",\"isolated_flat\":" << (g.isolatedFlat?"true":"false") << '}';
		} out << ']';
	}
	out << "}\n";
}

inline bool S9xRemasterDungeonHeightInputsPublishable (const RemasterDungeonFloorContext &context,
	uint16_t publishedRoom)
{
	// Module0e/02 RenderText overlays the saved dungeon ($010c), not a room
	// loader. Keep exact current map/attribute/VRAM invalidation active; never
	// admit other interface modes or assume legacy evidence saved module7.
	const bool dungeonDialog = context.module==14 && context.submodule==2 && context.savedModule==7;
	// Either shutter handler must establish its completed-room lifetime in
	// EndFrame. Neither a final-room pointer nor a matching room ID proves it.
	if(context.module==7 && (context.submodule==5 || context.submodule==23))return false;
	return context.collisionAttributes && context.collisionMode == 0 &&
		context.verifiedAlttpRom && context.indoors &&
		(context.module == 7 || (dungeonDialog && context.constructedMaps && context.graphics)) &&
		(context.stairCount != 0 || context.constructedMaps) &&
		(context.constructedMaps ? (dungeonDialog || !context.submodule ||
			// Subtile transitions stay inside the same constructed 64x64 room.
			// Shutters may change final words/attributes; use the ordinary exact
			// invalidation, not a frozen solve or the raw-authored fallback.
			(context.submodule==1 && context.constructionPhase<8) ||
			// Verified in-room handlers retain complete room topology while VRAM
			// flames continue animating. Refresh/solve exact current identities,
			// rather than applying settled-state producers to different artwork.
			S9xRemasterDungeonInRoomStair(context.module,context.submodule,context.constructionPhase)
			// Verified supertile phases: room construction has returned, scroll
			// and incremental PPU upload are active. Never solve partial collision.
			|| (context.submodule==2 && context.constructionPhase<=15 && context.graphics &&
				((context.constructionPhase>=2 && context.hasCompletedTransitionAttributes) ||
				 (context.constructionPhase>=8 && context.attributeConstructionState==5)))
			// Straight inter-room stairs load at phase2, scroll at10 and switch
			// actor plane at11. They are NOT level-door entry-support evidence.
			|| ((context.submodule==18 || context.submodule==19) && context.graphics &&
				context.constructionPhase>=3 && context.constructionPhase<=18 &&
				(context.hasCompletedTransitionAttributes || context.attributeConstructionState==5))
			) : (!context.submodule || context.roomIndex == publishedRoom));
}

inline bool S9xRemasterObserving (void)
{
	const RemasterState &state = S9xRemasterState();
	return S9xRemasterEnabled() || state.inventoryActive || state.frameCaptureActive || state.liveFramesActive;
}

inline bool S9xRemasterFramePacketActive (void)
{
	const RemasterState &state = S9xRemasterState();
	return state.frameCaptureActive || state.liveFramesActive;
}

inline void S9xRemasterSetPerformanceMetricsEnabled (bool enabled)
{
	RemasterState &state = S9xRemasterState();
	state.performanceMetricsEnabled.store(enabled, std::memory_order_relaxed);
	{
		std::lock_guard<std::mutex> lock(state.performanceMetricsMutex);
		state.performanceMetrics = {};
		state.performanceFrameStarted = {};
		state.performanceLastFrameStarted = {};
		state.performanceLastPresentedTime = 0.0;
	}
}

inline bool S9xRemasterPerformanceMetricsEnabled (void)
{
	return S9xRemasterState().performanceMetricsEnabled.load(std::memory_order_relaxed);
}

inline RemasterState::PerformanceMetrics S9xRemasterGetPerformanceMetrics (void)
{
	RemasterState &state = S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.performanceMetricsMutex);
	return state.performanceMetrics;
}

inline RemasterDebugMode S9xRemasterGetDebugMode (void)
{
	return S9xRemasterState().activeDebugMode;
}

inline void S9xRemasterSetDebugMode (RemasterDebugMode mode)
{
	if (mode >= RemasterDebugMode::Count) return;
	RemasterState &state = S9xRemasterState();
	state.requestedDebugMode.store(mode, std::memory_order_relaxed);
	state.requestedRoomDiagnostics.store(mode == RemasterDebugMode::FloorWalls, std::memory_order_relaxed);
}

inline RemasterDebugMode S9xRemasterCycleDebugMode (void)
{
	RemasterState &state = S9xRemasterState();
	int next = (static_cast<int>(state.requestedDebugMode.load(std::memory_order_relaxed)) + 1) % static_cast<int>(RemasterDebugMode::Count);
	RemasterDebugMode mode = static_cast<RemasterDebugMode>(next);
	S9xRemasterSetDebugMode(mode);
	return mode;
}

inline void S9xRemasterBeginFrame (size_t pixelCount, size_t pitch = 0, size_t width = 0, size_t height = 0,
	bool capturePreMath = false)
{
	RemasterState &state = S9xRemasterState();
	if(state.roomHeightReportPending.exchange(false)) {
		std::lock_guard<std::mutex> lock(state.roomHeightReportMutex);
		state.activeRoomHeightReport=std::exchange(state.requestedRoomHeightReport,{});
	}
	state.activeDebugMode = state.requestedDebugMode.load(std::memory_order_relaxed);
	state.liveFramesActive = state.activeRoomHeightReport.complete || state.requestedLiveFrames.load(std::memory_order_relaxed) ||
		RemasterRecording::Global().Accepting() ||
		state.requestedRoomDiagnostics.load(std::memory_order_relaxed) ||
		state.requestedInspectableFrames.load(std::memory_order_relaxed) ||
		state.activeDebugMode == RemasterDebugMode::TileTypes ||
		state.activeDebugMode == RemasterDebugMode::FloorWalls;
	state.completedFrameAvailable = false;
	state.completedDungeonEvidence.reset();
	state.completedContextRoom.reset();
	state.scenePass = false;
	state.activeLayerView = state.requestedLayerView.load();
	state.sceneGeometryOnly = false;
	state.sceneRgb.clear();
	state.sceneDepth.clear();
	state.scenePixels.clear();
	state.mainPreMathRgb.clear();
	{
		std::lock_guard<std::mutex> lock(state.inventoryMutex);
		if (state.profilePending)
		{
			// Only an already valid resident room may benefit. This does not
			// authorize reuse across reset/ROM/seed changes (EndFrame still
			// checks them), or reuse an invalid actor/transition certificate.
			const bool unchangedResidentProfile=state.dungeonStructure && state.runtimeDungeonHeightValid &&
				state.dungeonSnapshotValid && !state.dungeonGeometryProfileDirty &&
				S9xRemasterProfilePublicationEqual(state.activeProfile,state.requestedProfile);
			if(!unchangedResidentProfile) {
				state.dungeonClassifiedArtworkStates.clear();state.dungeonClassificationInputs.reset();state.dungeonSolvedClassificationInputs.reset();
				state.recordingProfile.reset();
				state.runtimeDungeonHeightValid=false;state.outgoingGeometry={};
				state.previousRuntimeDungeonHeightMap.roomIndex=0xffff;state.previousRuntimeDungeonBg1HeightMap.roomIndex=0xffff;
				state.activeProfile = std::move(state.requestedProfile);
				S9xRemasterOverworldLookup().compile(state.activeProfile);
				state.completedEvidenceProfile.reset();
				state.areaLightTransition = {};
				state.dungeonGeometryProfileDirty = true;
				state.profileMatchCache.clear();
			}
			state.requestedProfile={};
			state.profilePending = false;
		}
		if (state.areaLightsPending)
		{
			state.recordingProfile.reset();
			state.activeProfile.areaLights = std::move(state.requestedAreaLights);
			state.completedEvidenceProfile.reset();
			state.areaLightsPending = false;
		}
		if (state.areaSceneSettingsPending)
		{
			state.recordingProfile.reset();
			state.activeProfile.areaSceneSettings = std::move(state.requestedAreaSceneSettings);
			state.areaSceneSettingsPending = false;
		}
		if (state.dungeonHeightMapsPending)
		{
			state.outgoingGeometry={};state.previousRuntimeDungeonHeightMap.roomIndex=0xffff;state.previousRuntimeDungeonBg1HeightMap.roomIndex=0xffff;
			state.activeDungeonHeightMaps = std::move(state.requestedDungeonHeightMaps);
			state.dungeonHeightMapsPending = false;
		}
		if (state.sceneSettingsPending)
		{
			state.dungeonClassifiedArtworkStates.clear();state.dungeonClassificationInputs.reset();state.dungeonSolvedClassificationInputs.reset();
			state.recordingProfile.reset();
			state.runtimeDungeonHeightValid=false;
			state.outgoingGeometry={};state.previousRuntimeDungeonHeightMap.roomIndex=0xffff;state.previousRuntimeDungeonBg1HeightMap.roomIndex=0xffff;
			S9xRemasterApplySceneSettings(state.activeProfile, state.requestedSceneSettings);
			state.completedEvidenceProfile.reset();
			state.dungeonGeometryProfileDirty = true;
			state.sceneSettingsPending = false;
		}
		if (!state.requestedInventoryPath.empty())
		{
			state.activeInventoryPath = std::move(state.requestedInventoryPath);
			state.requestedInventoryPath.clear();
			state.observedTiles.clear();
			state.hashCollisions = 0;
			state.drawContexts = 0;
			state.tileCacheVisits = 0;
			state.capturePitch = pitch;
			state.captureWidth = width;
			state.captureHeight = height;
			state.captureHasProfile = !state.activeProfile.rules.empty();
			state.inventoryActive = true;
			state.mainTileHashes.assign(pixelCount, 0);
			state.subTileHashes.assign(pixelCount, 0);
		}
		if (!state.requestedFramePath.empty())
		{
			state.activeFramePath = std::move(state.requestedFramePath);
			state.requestedFramePath.clear();
			state.frameCaptureActive = true;
			state.activeFrameCount = state.requestedFrameCount;
			state.animationCapture = RemasterAnimationCapture();
			state.animationDungeonEvidence.reset();
			state.animationOverworldEvidence.reset();
			state.capturePitch = pitch;
			state.captureWidth = width;
			state.captureHeight = height;
			state.captureHasProfile = !state.activeProfile.rules.empty();
			state.observedTiles.clear();
			state.hashCollisions = 0;
			state.drawContexts = 0;
			state.tileCacheVisits = 0;
		}
	}
	if (state.frameCaptureActive)
	{
		state.observedTiles.clear();
		state.hashCollisions = 0;
		state.drawContexts = 0;
		state.tileCacheVisits = 0;
	}
	if (state.liveFramesActive)
	{
		state.capturePitch = pitch;
		state.captureWidth = width;
		state.captureHeight = height;
		state.captureHasProfile = !state.activeProfile.rules.empty();
		state.observedTiles.clear();
		state.hashCollisions = 0;
		state.drawContexts = 0;
		state.tileCacheVisits = 0;
	}
	if (S9xRemasterFramePacketActive())
	{
		state.tileInstances.clear();
		state.mainInstanceIds.assign(pixelCount, 0);
		state.subInstanceIds.assign(pixelCount, 0);
		state.mainTilePixels.assign(pixelCount, 0xff);
		state.subTilePixels.assign(pixelCount, 0xff);
		if (capturePreMath) state.mainPreMathRgb.assign(pixelCount, 0);
	}
	state.currentTileHashValid = false;
	state.currentSubscreen = false;
	if (!S9xRemasterEnabled() && !S9xRemasterFramePacketActive())
	{
		S9xRemasterCurrentOwners = nullptr;
		return;
	}

	state.mainOwners.assign(pixelCount, REMASTER_OWNER_UNSUPPORTED);
	for(unsigned n=0;n<4;n++) {
		state.observedBgPixels[n].assign(S9xRemasterFramePacketActive()?pixelCount:0,RemasterFramePixel{});
		state.observedBgDepth[n].assign(S9xRemasterFramePacketActive()?pixelCount:0,0);
	}
	state.subOwners.assign(pixelCount, REMASTER_OWNER_UNSUPPORTED);
	S9xRemasterCurrentOwner = REMASTER_OWNER_UNSUPPORTED;
	S9xRemasterCurrentOwners = nullptr;
}

inline void S9xRemasterClearSpan (size_t offset, size_t width, uint32_t owner = REMASTER_OWNER_UNSUPPORTED)
{
	RemasterState &state = S9xRemasterState();
	if (!S9xRemasterEnabled() && !state.inventoryActive && !S9xRemasterFramePacketActive())
		return;

	if ((S9xRemasterEnabled() || S9xRemasterFramePacketActive()) && offset < state.mainOwners.size())
	{
		const size_t ownerWidth = width < state.mainOwners.size() - offset ? width : state.mainOwners.size() - offset;
		std::fill_n(state.mainOwners.begin() + offset, ownerWidth, owner);
		std::fill_n(state.subOwners.begin() + offset, ownerWidth, owner);
		for(unsigned n=0;n<4;n++)if(offset<state.observedBgPixels[n].size()) {
			const auto count=std::min(ownerWidth,state.observedBgPixels[n].size()-offset);
			std::fill_n(state.observedBgPixels[n].begin()+offset,count,RemasterFramePixel{});
			std::fill_n(state.observedBgDepth[n].begin()+offset,count,0);
		}
	}
	if (S9xRemasterFramePacketActive() && offset < state.mainInstanceIds.size())
	{
		const size_t instanceWidth = width < state.mainInstanceIds.size() - offset ? width : state.mainInstanceIds.size() - offset;
		std::fill_n(state.mainInstanceIds.begin() + offset, instanceWidth, 0);
		std::fill_n(state.subInstanceIds.begin() + offset, instanceWidth, 0);
		std::fill_n(state.mainTilePixels.begin() + offset, instanceWidth, 0xff);
		std::fill_n(state.subTilePixels.begin() + offset, instanceWidth, 0xff);
	}
	if (state.inventoryActive && offset < state.mainTileHashes.size())
	{
		const size_t hashWidth = width < state.mainTileHashes.size() - offset ? width : state.mainTileHashes.size() - offset;
		std::fill_n(state.mainTileHashes.begin() + offset, hashWidth, UINT64_C(0));
		std::fill_n(state.subTileHashes.begin() + offset, hashWidth, UINT64_C(0));
	}
}

inline void S9xRemasterSetSubscreen (bool sub)
{
	RemasterState &state = S9xRemasterState();
	state.currentSubscreen = sub;
	S9xRemasterCurrentOwners = (S9xRemasterEnabled() || S9xRemasterFramePacketActive()) ?
		(sub ? state.subOwners.data() : state.mainOwners.data()) : nullptr;
}

inline uint32_t S9xRemasterOwner (RemasterSourceType source, uint8_t index, uint16_t tile)
{
	return (static_cast<uint32_t>(source) << 24) | (static_cast<uint32_t>(index) << 16) | tile;
}

inline void S9xRemasterSetDraw (RemasterSourceType source, uint8_t index, uint16_t tile,
	uint8_t ppuPriority = 0)
{
	if (S9xRemasterObserving())
	{
		RemasterState &state = S9xRemasterState();
		state.currentSource = source;
		state.currentSourceIndex = index;
		state.currentPpuPriority = ppuPriority;
		state.currentTile = tile;
		state.currentDrawSupported = true;
		state.currentTileHashValid = false;
		if (state.inventoryActive)
			state.drawContexts++;
		S9xRemasterCurrentOwner = S9xRemasterOwner(source, index, tile);
	}
}

inline void S9xRemasterSetInventorySource (RemasterSourceType source, uint8_t index)
{
	RemasterState &state = S9xRemasterState();
	if (state.inventoryActive || S9xRemasterFramePacketActive())
	{
		state.currentSource = source;
		state.currentSourceIndex = index;
		state.currentPpuPriority = 0;
		state.currentDrawSupported = true;
		state.currentTileHashValid = false;
	}
}

inline void S9xRemasterSetUnsupportedDraw (void)
{
	if (S9xRemasterObserving())
	{
		S9xRemasterState().currentDrawSupported = false;
		S9xRemasterState().currentTileHashValid = false;
		S9xRemasterCurrentOwner = REMASTER_OWNER_UNSUPPORTED;
	}
}

// Wrap only comparisons the consumer already executes. In particular, a reason
// mask is observed evidence, not an exhaustive rescan after a short circuit.
#if S9X_REMASTER_PROFILING
#define S9X_REMASTER_OBSERVED_REASON(test, field, reason) \
	([&]() { const bool changed=bool(test); if(changed)if(auto *trace=RemasterLightingTrace::current()) \
		trace->field|=RemasterLightingTrace::reason; return changed; }())
#else
#define S9X_REMASTER_OBSERVED_REASON(test, field, reason) (test)
#endif

inline bool S9xRemasterDungeonClassificationInputsMatch(const RemasterDungeonFloorContext &c,
	const RemasterState &s, const RemasterState::DungeonClassificationInputs *a)
{
	// Live ownership is occurrence/order-dependent. Until an exact retained
	// trace snapshot is available, reclassify on producer-driven solves.
	if(S9X_REMASTER_OBSERVED_REASON(S9xRemasterDungeonResearchEnabled() && c.producerWrites,classificationReasons,ResearchClassification))return false;
	if(S9X_REMASTER_OBSERVED_REASON(!a || !a->valid || !s.dungeonRetainedBg1 || !s.dungeonRetainedBg2 ||
		!c.constructedMaps || !c.graphics || !c.collisionAttributes,classificationReasons,MissingClassification) ||
		S9X_REMASTER_OBSERVED_REASON(a->room!=c.roomIndex,classificationReasons,RoomChange) ||
		S9X_REMASTER_OBSERVED_REASON(a->profile!=s.dungeonGeometryProfileKey,classificationReasons,ProfileChange) ||
		S9X_REMASTER_OBSERVED_REASON(a->rom!=c.romIdentity || a->session!=s.dungeonSession,classificationReasons,RomChange) ||
		S9X_REMASTER_OBSERVED_REASON(a->research!=S9xRemasterDungeonResearchEnabled(),classificationReasons,ResearchClassification) ||
		S9X_REMASTER_OBSERVED_REASON(a->verified!=c.verifiedAlttpRom,classificationReasons,VerifiedChange) ||
		S9X_REMASTER_OBSERVED_REASON(a->background!=c.placementBackgroundIndex,classificationReasons,BackgroundChange) ||
		S9X_REMASTER_OBSERVED_REASON(a->graphicsBase!=c.graphicsBase,classificationReasons,GraphicsBaseChange) ||
		S9X_REMASTER_OBSERVED_REASON(a->bg1GraphicsBase!=c.bg1GraphicsBase,classificationReasons,GraphicsBaseChange) ||
		S9X_REMASTER_OBSERVED_REASON(a->templates!=bool(c.dungeonTemplateData),classificationReasons,TemplateChange) ||
		S9X_REMASTER_OBSERVED_REASON(a->replacements!=c.replacementEvidence,classificationReasons,ReplacementEvidenceChange) ||
		S9X_REMASTER_OBSERVED_REASON(c.replacementEvidence.available &&
			(a->replacementModule!=c.module || a->replacementSubmodule!=c.submodule || a->replacementIndoors!=c.indoors || a->replacementCollision!=c.collisionMode),classificationReasons,ReplacementEvidenceChange) ||
		S9X_REMASTER_OBSERVED_REASON(std::memcmp(a->maps.data(),c.constructedMaps,16384),classificationReasons,MapChange) ||
		S9X_REMASTER_OBSERVED_REASON(std::memcmp(a->attributes.data(),c.collisionAttributes,8192),classificationReasons,AttributeChange) ||
		S9X_REMASTER_OBSERVED_REASON(c.dungeonTemplateData && std::memcmp(a->templateBytes.data(),c.dungeonTemplateData,12876),classificationReasons,TemplateChange))return false;
	return !S9X_REMASTER_OBSERVED_REASON(!S9xRemasterDungeonGraphicsMatch(c,a->graphics.data()),classificationReasons,GraphicsDependenciesChange);
}

inline bool S9xRemasterDungeonClassificationMatches(const RemasterDungeonFloorContext &c,
	const RemasterState &s)
{
	return S9xRemasterDungeonClassificationInputsMatch(c,s,s.dungeonClassificationInputs.get());
}

inline bool S9xRemasterRestoreDungeonClassification(const RemasterDungeonFloorContext &c, RemasterState &s)
{
	// Explicit revocation also serves forced-uncached test consumers. Publication
	// and continuity boundaries clear every entry, even with identical profile bytes.
	if(!s.dungeonClassificationInputs || !s.dungeonClassificationInputs->valid)
		s.dungeonClassifiedArtworkStates.clear();
	if(S9xRemasterDungeonClassificationMatches(c,s))return true;
	for(size_t i=0;i<s.dungeonClassifiedArtworkStates.size();i++) {
		auto &a=*s.dungeonClassifiedArtworkStates[i];
		if(!S9xRemasterDungeonClassificationInputsMatch(c,s,&a.inputs))continue;
		*s.dungeonRetainedBg1=a.bg1;*s.dungeonRetainedBg2=a.bg2;
		s.dungeonClassificationInputs=std::make_shared<RemasterState::DungeonClassificationInputs>(a.inputs);
		// LRU promotion moves ownership only; placement arrays stay heap-backed.
		auto hit=std::move(s.dungeonClassifiedArtworkStates[i]);
		s.dungeonClassifiedArtworkStates.erase(s.dungeonClassifiedArtworkStates.begin()+i);
		s.dungeonClassifiedArtworkStates.push_back(std::move(hit));
#if S9X_REMASTER_PROFILING
		if(auto *trace=RemasterLightingTrace::current())trace->classificationReasons=0;
#endif
		return true;
	}
	return false;
}

inline void S9xRemasterRememberDungeonClassification(const RemasterDungeonFloorContext &c, RemasterState &s)
{
	// Storage comparisons are not consumer miss reasons.
#if S9X_REMASTER_PROFILING
	struct PreserveReasons {
		RemasterLightingTrace::Frame *trace=RemasterLightingTrace::current();
		uint64_t reasons=trace?trace->classificationReasons:0;
		~PreserveReasons(){if(trace)trace->classificationReasons=reasons;}
	} preserveReasons;
#endif
	if(!c.constructedMaps || !c.graphics || !c.collisionAttributes)return;
	// Ordered producer provenance has not been snapshotted. Never store or reuse
	// its classification, even when final artwork happens to be byte-identical.
	if(S9xRemasterDungeonResearchEnabled() && c.producerWrites) {
		s.dungeonClassifiedArtworkStates.clear();
		s.dungeonClassificationInputs.reset();
		return;
	}
	auto snapshot=std::make_shared<RemasterState::DungeonClassificationInputs>();
	auto &a=*snapshot;
	a.valid=true;a.profile=s.dungeonGeometryProfileKey;a.verified=c.verifiedAlttpRom;
	a.rom=c.romIdentity;a.session=s.dungeonSession;a.research=S9xRemasterDungeonResearchEnabled();
	a.room=c.roomIndex;
	a.background=c.placementBackgroundIndex;a.graphicsBase=c.graphicsBase;a.bg1GraphicsBase=c.bg1GraphicsBase;
	a.templates=bool(c.dungeonTemplateData);
	a.replacements=c.replacementEvidence;
	a.replacementModule=c.module;a.replacementSubmodule=c.submodule;a.replacementIndoors=c.indoors;a.replacementCollision=c.collisionMode;
	std::copy_n(c.constructedMaps,16384,a.maps.begin());std::copy_n(c.collisionAttributes,8192,a.attributes.begin());
	std::copy_n(c.graphics,65536,a.graphics.begin());
	if(c.dungeonTemplateData)std::copy_n(c.dungeonTemplateData,12876,a.templateBytes.begin());
	s.dungeonClassificationInputs=std::move(snapshot);
	if(!s.dungeonRetainedBg1 || !s.dungeonRetainedBg2)return;
	// Most calls simply refresh the current entry. Comparisons are exact, never
	// hash-only and never metadata equivalence between different artwork states.
	for(const auto &entry:s.dungeonClassifiedArtworkStates)
		if(S9xRemasterDungeonClassificationInputsMatch(c,s,&entry->inputs))return;
	// Evict BEFORE allocating: even transient storage is at most three entries.
	if(s.dungeonClassifiedArtworkStates.size()>=RemasterState::dungeonClassificationCapacity)
		s.dungeonClassifiedArtworkStates.erase(s.dungeonClassifiedArtworkStates.begin());
	auto entry=std::make_unique<RemasterState::DungeonClassifiedArtworkState>();
	entry->inputs=a;entry->bg1=*s.dungeonRetainedBg1;entry->bg2=*s.dungeonRetainedBg2;
	s.dungeonClassifiedArtworkStates.push_back(std::move(entry));
}

#ifdef ALTTP_TEST_DOOR_WORK
// Test-only work accounting. No counters, timers or original-order branch exist
// in production builds. The original branch is an independent performance oracle.
struct RemasterDungeonDoorWork {
	uint64_t openOrigins=0, frameWords=0, exactCandidates=0, thresholdVisits=0, rejectedThresholdVisits=0;
	uint64_t closedOrigins=0, lowerOrigins=0, jambFeet=0;
	double openMs=0,closedMs=0,lowerMs=0,jambMs=0;
};
inline RemasterDungeonDoorWork &S9xRemasterDungeonDoorWork() { static RemasterDungeonDoorWork w;return w; }
#define S9X_DOOR_WORK(field) (++S9xRemasterDungeonDoorWork().field)
#else
#define S9X_DOOR_WORK(field) ((void)0)
#endif

inline void S9xRemasterDungeonPlacements (const RemasterDungeonFloorContext &context,
	const RemasterProfile &profile, std::array<RemasterDungeonFloorContext::Placement, 4096> &output)
{
	RemasterLightingTrace::Scope lightingTimer(RemasterLightingTrace::current(), RemasterLightingTrace::Classification);
#ifdef ALTTP_TEST_CACHE_STAGES
	auto &stages=S9xRemasterDungeonCacheStages();RemasterDungeonStageTimer stage(stages.classifyMs,stages.classifications);
#endif
	using Surface = RemasterDungeonFloorContext::Surface;
	S9X_BUILD_PHASE(1); // group preparation
	std::map<RemasterTileContentId, Surface> surfaces;
	for (const auto &group : profile.assetGroups)
	{
		Surface role = Surface::Unknown;
		if (group.first == "wall_faces") role = Surface::Wall;
		else if (group.first == "dungeon_floor" || group.first == "wall_tops") role = Surface::Floor;
		else if (group.first == "obstacles") role = Surface::Obstacle;
		else if (group.first == "stair_treads" || group.first == "stair_rails") role = Surface::Stair;
		if (role == Surface::Unknown) continue;
		auto priority = [] (Surface s) {
			return s == Surface::Obstacle ? 4 : s == Surface::Stair ? 3 : s == Surface::Wall ? 2 : s == Surface::Floor ? 1 : 0;
		};
		for (const auto &id : group.second.tileIds)
			if (!surfaces.count(id) || priority(role) > priority(surfaces[id])) surfaces[id] = role;
	}
	std::map<uint16_t, RemasterTileContentId> hashes;
	std::map<uint16_t,uint64_t> coverage;
	S9X_BUILD_NEXT(2); // decode, profile facts and contextual placement setup
	for (int i = 0; i < 4096; i++)
	{
		const uint16_t word = context.constructedMaps[i * 2] | (context.constructedMaps[i * 2 + 1] << 8);
		const uint16_t address = static_cast<uint16_t>(context.graphicsBase + (word & 1023) * 32);
		if (!hashes.count(address))
		{
			S9X_BUILD_WORK(decodedTiles,1);
			uint8_t pixels[64];
			uint64_t opaque=0;
			for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
			{
				uint8_t index = 0;
				for (int plane = 0; plane < 4; plane++)
					index |= ((context.graphics[static_cast<uint16_t>(address + (plane / 2) * 16 + y * 2 + plane % 2)] >> (7 - x)) & 1) << plane;
				pixels[y * 8 + x] = index;
				if(index)opaque|=UINT64_C(1)<<(y*8+x);
			}
			hashes[address] = {S9xRemasterHashTile(4, pixels), 1, 4};
			coverage[address]=opaque;
		}
		auto &placed = output[i];
		placed = RemasterDungeonFloorContext::Placement{};
		const auto id = hashes[address];
		placed.tileHash = id.hash;
		placed.opaqueMask=coverage.at(address);
		if (surfaces.count(id)) placed.surface = surfaces[id];
		auto asset = profile.assets.find(id);
		// Workbench roles are authored semantics too. Generated groups can lag
		// live edits; ignoring the explicit role left the lower wall's middle
		// and foot Unknown despite their authored ramps being in the packet.
		if (asset != profile.assets.end())
		{
			placed.semanticBoundaryKnown=asset->second.hasTileSemantics || asset->second.tileRole!=RemasterTileRole::Unknown ||
				placed.surface!=Surface::Unknown;
			placed.semanticSoutheastWall=asset->second.hasTileSemantics && !asset->second.tileSemanticContextDependent &&
				asset->second.tileRole==RemasterTileRole::Wall && asset->second.tileSemanticNormals==std::vector<std::string>{"south_east"};
			const auto role = asset->second.tileRole;
			if (role == RemasterTileRole::Wall || role == RemasterTileRole::WallCorner) {
				if(!placed.semanticSoutheastWall)placed.surface = Surface::Wall;
				else if(asset->second.hasNormals && asset->second.hasHeight &&
					*std::min_element(asset->second.height.begin(),asset->second.height.end())==0)placed.surface=Surface::Wall;
			}
			else if (role == RemasterTileRole::Obstacle) placed.surface = Surface::Obstacle;
			else if (role == RemasterTileRole::Floor) placed.surface = Surface::Floor;
			else if (role == RemasterTileRole::StairTop || role == RemasterTileRole::StairBottom) placed.surface = Surface::Stair;
			// A stale floor/wall group must
			// not promote the new role into a solved structural classification.
			else if (role == RemasterTileRole::Doorway) placed.surface = Surface::Door;
			else if (role == RemasterTileRole::Door) placed.surface = Surface::ClosedDoor;
			else if (role == RemasterTileRole::OutOfBounds) placed.surface = Surface::OutOfBounds;
			if (role == RemasterTileRole::Doorway) {
				placed.hasDoorframeMask=asset->second.hasDoorframeMask;
				placed.doorframeMask=asset->second.doorframeMask;
				placed.doorwaySupport=asset->second.doorwaySupport;
				placed.doorwaySupportDirection=asset->second.doorwaySupportDirection;
				// Alternate placement-local sources have not been compiled here.
				// Never prove a doorway base from a potentially inactive default.
				if(asset->second.geometryByFacing || asset->second.geometryByFlip || profile.tileContexts.count(asset->first))
					placed.doorwaySupport=false;
			}
			placed.diagnosticAuthoredFloor=role==RemasterTileRole::Floor;
			placed.authoredFloorContextDependent=placed.diagnosticAuthoredFloor && asset->second.tileSemanticContextDependent;
			const auto &semantic=asset->second;
			if(role==RemasterTileRole::Wall && semantic.hasTileSemantics && !semantic.tileSemanticContextDependent &&
				semantic.tileSemanticNormals.size()==1) {
				const auto &f=semantic.tileSemanticNormals.front();
				if(f=="north")placed.wallDownhill=RemasterSupportDirection::North;
				else if(f=="south")placed.wallDownhill=RemasterSupportDirection::South;
				else if(f=="east")placed.wallDownhill=RemasterSupportDirection::East;
				else if(f=="west")placed.wallDownhill=RemasterSupportDirection::West;
			}
		}
		if (asset != profile.assets.end() && asset->second.hasHeight)
		{ placed.hasHeight = true; placed.height = asset->second.height; }
		// Stair datum proof must sample the same local source as rendering. Until
		// alternate geometry selection is compiled here, do not certify its base
		// from a default asset that a context/facing/flip source can replace.
		// Named alternatives are not selected by hash presence. Multiple contexts
		// require an exact area/BG/cell binding; a single context is global, just
		// as in ApplyContextBindings. Until compiled here, only ACTIVE alternatives
		// veto a proof from the default source. Foreign-world bindings do not.
		auto activeContext=[&](const RemasterTileContentId &tile, uint8_t bg) {
			const auto contexts=profile.tileContexts.find(tile);
			if(contexts==profile.tileContexts.end() || contexts->second.empty())return false;
			if(contexts->second.size()==1)return true;
			const auto binding=profile.contextBindings.find({context.roomIndex,uint16_t(i%64),uint16_t(i/64),bg});
			return binding!=profile.contextBindings.end() && binding->second.tile==tile && contexts->second.count(binding->second.name);
		};
		placed.stairSourceAmbiguous=activeContext(id,context.placementBackgroundIndex) ||
			(asset!=profile.assets.end() && (asset->second.geometryByFacing || asset->second.geometryByFlip));
		// A semantic plateau is an explicitly marked opaque sheet. Transparent
		// artwork cannot bridge two regions through a missing geometric edge.
		if(placed.surface==Surface::OutOfBounds)for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
			uint8_t index=0;
			for(int plane=0;plane<4;plane++)index|=((context.graphics[static_cast<uint16_t>(address+(plane/2)*16+y*2+plane%2)]>>(7-x))&1)<<plane;
			if(!index)placed.stairSourceAmbiguous=true;
		}
		// Supporting axis evidence only; this cannot classify a wall. Reviewed
		// east/south references descend TOWARD +X/+Y face normals: uphill is
		// opposite. Require consistent significant XY on every non-cap sample;
		// defaults, rounded sign changes and relief roughness remain unknown.
		if(asset!=profile.assets.end() && asset->second.hasNormals) {
			S9X_BUILD_WORK(normalSamples,64);
			placed.diagnosticNormalUphill=S9xRemasterDungeonNormalUphill(asset->second);
		}
		if (placed.surface == Surface::Wall && placed.hasHeight && asset->second.hasNormals &&
			*std::max_element(placed.height.begin(),placed.height.end()) > 0)
			for (int pixel=0; pixel<64; pixel++)
				if (placed.height[pixel] == 0 && asset->second.normalXyz[pixel*3] == 128 &&
					asset->second.normalXyz[pixel*3+1] == 128 && asset->second.normalXyz[pixel*3+2] == 255)
					placed.groundedFloorMask |= UINT64_C(1) << pixel;
		// Surface::Floor is used as flat-plateau graph admission here, not as
		// the authored role. Keep the explicit floor semantic separately: its
		// occupied base can still anchor a wall without flattening local relief.
		if (placed.surface == Surface::Floor && placed.hasHeight &&
			!std::all_of(placed.height.begin(), placed.height.end(), [&] (int16_t h) { return h == placed.height[0]; }))
			placed.surface = Surface::Unknown;
		placed.hflip = (word & 0x4000) != 0; placed.vflip = (word & 0x8000) != 0;
		// The dungeon floor pattern is also painted outside playable space.
		// A solid usage on a completed plane is not a supporting plateau:
		// promoting its generated zero relief to an isolated-flat datum can
		// ground adjacent wall caps without support evidence.
		// Keep explicit wall-top assemblies separate; collision excludes this
		// pattern usage from support, it does not classify it as a wall.
		const auto pattern = profile.assetGroups.find("dungeon_floor");
		const auto tops = profile.assetGroups.find("wall_tops");
		if (placed.surface == Surface::Floor && context.collisionAttributes &&
			pattern != profile.assetGroups.end() &&
			std::find(pattern->second.tileIds.begin(), pattern->second.tileIds.end(), id) != pattern->second.tileIds.end() &&
			(tops == profile.assetGroups.end() || std::find(tops->second.tileIds.begin(), tops->second.tileIds.end(), id) == tops->second.tileIds.end()))
			for (int p = 0; p < 2; p++)
				if (context.collisionAttributes[p*4096+i] == 1 || context.collisionAttributes[p*4096+i] == 2)
					placed.structuralFloorPlaneMask &= ~(1 << p);
		if(placed.surface==Surface::Floor && placed.hasHeight &&
			std::all_of(placed.height.begin(),placed.height.end(),[](int16_t h){return h==0;})) placed.floorPlaneMask|=1;
		const uint16_t lowerWord=context.constructedMaps[8192+i*2]|context.constructedMaps[8193+i*2]<<8;
		const uint16_t lowerAddress=static_cast<uint16_t>((context.bg1GraphicsBase==0xffff?context.graphicsBase:context.bg1GraphicsBase)+(lowerWord&1023)*32);
		if(!hashes.count(lowerAddress)) {
			S9X_BUILD_WORK(decodedTiles,1);
			uint8_t pixels[64];
			uint64_t opaque=0;
			for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
				int index=0;for(int b=0;b<4;b++)index|=((context.graphics[static_cast<uint16_t>(lowerAddress+(b/2)*16+y*2+b%2)]>>(7-x))&1)<<b;
				pixels[y*8+x]=index;
				if(index)opaque|=UINT64_C(1)<<(8*y+x);
			}
			hashes[lowerAddress]={S9xRemasterHashTile(4,pixels),1,4};
			coverage[lowerAddress]=opaque;
		}
		const auto lowerId=hashes[lowerAddress];const auto lowerAsset=profile.assets.find(lowerId);
		// The exact dual-BG LOW rule only accepts the same visible ink/transform
		// or a fully transparent peer. Identical ink shares global asset/group
		// metadata, but not occurrence bindings. An invisible peer may still
		// have authored structural meaning, so veto such conflicting semantics
		// rather than treating all blank words as empty ownership.
		if(context.placementBackgroundIndex==1 && context.dungeonTemplateData && context.collisionAttributes &&
			(context.collisionAttributes[i]==0 || context.collisionAttributes[4096+i]==0 || placed.wallDownhill!=RemasterSupportDirection::Unknown)) {
			const auto role=asset==profile.assets.end()?RemasterTileRole::Unknown:asset->second.tileRole;
			placed.lowWallContactBlocked=role!=RemasterTileRole::Unknown && role!=RemasterTileRole::Floor && role!=RemasterTileRole::Wall;
			if(lowerId==id)placed.lowWallContactBlocked|=activeContext(lowerId,0);
			else if(!coverage.at(lowerAddress)) {
				placed.lowWallContactBlocked|=surfaces.count(lowerId) || activeContext(lowerId,0) ||
					(lowerAsset!=profile.assets.end() && (lowerAsset->second.hasHeight || lowerAsset->second.geometryByFlip ||
					lowerAsset->second.geometryByFacing || lowerAsset->second.hasTileSemantics || lowerAsset->second.tileRole!=RemasterTileRole::Unknown));
			}
		}
		if(lowerAsset!=profile.assets.end() &&
			(lowerAsset->second.tileRole==RemasterTileRole::Floor ||
			 (lowerAsset->second.tileRole==RemasterTileRole::Unknown && surfaces.count(lowerId) && surfaces[lowerId]==Surface::Floor)) &&
			lowerAsset->second.hasHeight && std::all_of(lowerAsset->second.height.begin(),lowerAsset->second.height.end(),[](int16_t h){return h==0;}))
			placed.floorPlaneMask|=2;
		placed.distinctLowerUsage=(lowerWord&0xc3ff)!=(word&0xc3ff);
	}
	S9X_BUILD_NEXT(3); // ordered structural recognizers
	// EntranceCave's actual Nx4 source owns a three-band U AFTER its landing
	// row. Require one complete live invocation, not a source-art search. The
	// existing masked frame consumer supplies occupied same-plane support and
	// preserves opening pixels. Other cave/split handlers need their own proof.
	if(S9xRemasterDungeonResearchEnabled() && context.producerWrites && context.producerWrites->enabled && context.producerWrites->room==context.roomIndex) {
		const auto &writes=context.producerWrites->cells;
		for(int origin=0;origin<4096;origin++) {
			const auto &w=writes[context.placementBackgroundIndex*4096+origin];
			if(!w.owner || w.origin!=origin || w.part!=0 || w.source!=0x26f6 || w.operation!=1 ||
				(w.dispatch&0xff0f)!=0x0e01 ||
				origin%64>60 || origin/64>60)continue;
			bool exact=true;
			for(int x=0;x<4;x++)for(int y=0;y<4;y++) {
				const int i=origin+y*64+x;const auto &p=writes[context.placementBackgroundIndex*4096+i];
				const int word=context.constructedMaps[2*i]|context.constructedMaps[2*i+1]<<8;
				if(p.owner!=w.owner || p.source!=w.source || p.part!=x*4+y || p.word!=word || p.dispatch!=w.dispatch)exact=false;
				if(output[i].stairSourceAmbiguous)exact=false;
			}
			if(!exact)continue;
			for(int x=0;x<4;x++)for(int y=1;y<4;y++) {
				const int i=origin+y*64+x;auto &t=output[i];
				const bool frame=x==0 || x==3 || y==3;
				if(frame && t.surface!=Surface::Door)continue;
				if(!frame && !(t.surface==Surface::Floor || t.diagnosticAuthoredFloor))continue;
				if(t.doorAssembly && t.doorAssembly!=origin+65){t.doorDirection=0xfe;continue;}
				t.doorTemplateOffset=0x26f6;t.doorAssembly=origin+65;t.doorDirection=1;
			}
		}
	}
	// Statue handlers subtype0 38 and subtype2 1d/21/26 emit 2x3;
	// freestanding column handlers subtype0 39/3d emit 2x4. Do not include
	// the distinct wall-column dispatches. Lit/unlit floor torches and subtype2
	// 19's closed/open small chests (149c/14a4) emit 2x2.
	// Final words prove usage across VRAM animation, not shape/height equality.
	if(context.verifiedAlttpRom && context.dungeonTemplateData) {
		auto owners=std::make_unique<std::array<int,4096>>();owners->fill(-1);
		auto templates=std::make_unique<std::array<uint16_t,4096>>();
		auto flips=std::make_unique<std::array<uint8_t,4096>>();
		for(int off:{0xe26,0xed2,0xf5e,0x84a,0x85a,0xec2,0xeca,0x149c,0x14a4})for(int flip=0;flip<4;flip++) {
		const int h=off==0x84a || off==0x85a?4:off==0xec2 || off==0xeca || off==0x149c || off==0x14a4?2:3;
		for(int y=0;y<=64-h;y++)for(int x=0;x<=62;x++) {
			bool exact=true,varied=false;int first=-1;
			for(int xx=0;exact && xx<2;xx++)for(int yy=0;exact && yy<h;yy++) {
				const int sx=flip&1?1-xx:xx,sy=flip&2?h-1-yy:yy;
				const auto *src=context.dungeonTemplateData+off+(sx*h+sy)*2;
				const int expected=(src[0]|src[1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
				const int i=(y+yy)*64+x+xx,word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
				const auto &t=output[i];
				if(first<0)first=expected;else varied|=first!=expected;
				if((word&0xdfff)!=(expected&0xdfff) || !t.hasHeight ||
					(t.surface!=Surface::Unknown && t.surface!=Surface::Obstacle && t.surface!=Surface::Wall) || t.diagnosticAuthoredFloor)exact=false;
				if(exact) {
					const auto a=profile.assets.find({t.tileHash,1,4});
					if(a!=profile.assets.end() && a->second.tileRole!=RemasterTileRole::Unknown &&
						a->second.tileRole!=RemasterTileRole::Obstacle && a->second.tileRole!=RemasterTileRole::Wall &&
						a->second.tileRole!=RemasterTileRole::WallCorner)exact=false;
				}
			}
			if(!exact || !varied)continue;
			const int owner=(y*64+x)*8+h;
			for(int xx=0;xx<2;xx++)for(int yy=0;yy<h;yy++) {
				const int cell=y*64+x+yy*64+xx;auto &o=(*owners)[cell];
				if(o==-1){o=owner;(*templates)[cell]=off;(*flips)[cell]=flip;}
				// Bilaterally mirrored column templates admit two EXACT H probes
				// of the same final footprint. H changes neither ownership nor the
				// canonical foot row; collapse only that proven symmetry. V or a
				// different origin/template still means ambiguous support ownership.
				else if(o!=owner || (*templates)[cell]!=off ||
					(((*flips)[cell]^flip)&2)
					)o=-2;
			}
		}
		}
		for(int i=0;i<4096;i++)if((*owners)[i]>=0) {
			const int owner=(*owners)[i],origin=owner/8,h=owner%8;bool unique=true;
			for(int xx=0;xx<2;xx++)for(int yy=0;yy<h;yy++)unique&=(*owners)[origin+yy*64+xx]==owner;
			if(unique){auto &t=output[i];t.surface=Surface::Obstacle;t.obstacleAssembly=origin+1;
				t.obstacleAssemblyHeight=h;t.obstacleTemplate=(*templates)[i];t.obstacleAssemblyFlip=(*flips)[i];
			}
		}
	}
	// Indexed pot art alone is not replacement-floor proof. RevealPotItem runs
	// before the write and can replace it with a switch/hole. The opt-in owned
	// replacement consumer runs after complete authored ownership below.
	// Door dispatch writes twelve/sixteen column-major template words.
	// Match complete structural identity/flips (priority-only writes are harmless).
	// These are ROM source-template offsets, not asset/room elevation lists.
	// Accept only the explicitly routed split-BG variant below; arbitrary
	// lower/copy operations do not establish structural frame ownership.
	if(context.verifiedAlttpRom && context.dungeonTemplateData) {
		static const uint16_t starts[]={0x2716,0x29f0,0x2c6a,0x2e6a};
#if S9X_REMASTER_PROFILING
		RemasterLightingTrace::Scope doorTimer(RemasterLightingTrace::current(),RemasterLightingTrace::DoorRecognition);
#endif
		static const uint16_t ends[]={0x2926,0x2be8,0x2e32,0x3032};
		std::set<uint16_t> ambiguousFrames;
		// Final maps do not change during classification. Every open frame has
		// the canonical first column's first structural word, even across split
		// BGs. Enumerate only those origins, then run the unchanged full predicate.
		auto doorWords=std::make_unique<RemasterDungeonDoorWordIndex>(context.constructedMaps);
		// Staircase-going-up/down handlers 1e..21 emit 4x4 columns. Their
		// fourth row is opening/trim, not frame. Ordinary and stair dispatches
		// share the same complete U-shaped three-band structural footprint.
		// Compare EVERY frame word, but never the opening contents. Equivalent
		// source templates with identical frames prove the same ownership.
#ifdef ALTTP_TEST_DOOR_WORK
		auto doorStageStart=std::chrono::steady_clock::now();
#endif
		for(int family=0;family<2;family++) for(int d=0;d<(family?2:4);d++)
		for(int off=family?(d?0x11e8:0x11a8):starts[d];off<=(family?(d?0x1208:0x11c8):ends[d]);off+=family?32:24)
		for(int split=0;split<(family?1:2);split++) for(int flip=0;flip<4;flip++) {
			if(split && context.bg1GraphicsBase!=0xffff && context.bg1GraphicsBase!=context.graphicsBase)continue;
			const int w=d<2?4:3,h=d<2?3:4;
			const int direction=d<2?(d^((flip&2)?1:0)):(d^((flip&1)?1:0));
			// (0,0) is structural for every direction except south, whose first
			// column is still structural. Stair south starts at source row one.
			const int anchorX=flip&1?w-1:0,anchorY=flip&2?h-1:0;
			const int anchorSource=off+2*(family && d==1?1:0);
			const uint16_t anchorWord=(context.dungeonTemplateData[anchorSource]|context.dungeonTemplateData[anchorSource+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
			const int anchorBg=split?((d==0 || d==2)?1:0):context.placementBackgroundIndex;
			const auto origins=doorWords->origins(anchorBg==context.placementBackgroundIndex?0:8192,anchorWord,w,h,anchorX,anchorY);
			for(int candidate=0;candidate<origins.count();candidate++) {
				const int origin=origins[candidate];if(origin<0)continue;
				const int y=origin/64,x=origin%64;
				bool exact=true,frame=false;
				S9X_DOOR_WORK(openOrigins);
				for(int xx=0;exact && xx<w;xx++)for(int yy=0;exact && yy<h;yy++) {
					const bool framePart=d<2?(xx==0 || xx==w-1 || (d==0?yy==0:yy==h-1)):
						(yy==0 || yy==h-1 || (d==2?xx==0:xx==w-1));
					if(!framePart)continue;
					S9X_DOOR_WORK(frameWords);
					const int px=flip&1?w-1-xx:xx,py=flip&2?h-1-yy:yy;
					const int i=(y+py)*64+x+px,n=off+2*(xx*(family?4:h)+yy+(family && d==1?1:0));
					const int expected=(context.dungeonTemplateData[n]|context.dungeonTemplateData[n+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
					// High-range dispatch retains the outer band on BG2 and
					// writes the two inner bands on BG1. Remapped types select
					// the actual source template; no input type/hash whitelist.
					const int bg=split ? ((d==0?yy==0:d==1?yy==h-1:d==2?xx==0:xx==w-1)?1:0) : context.placementBackgroundIndex;
					const int offset=bg==context.placementBackgroundIndex?0:8192;
					const int word=context.constructedMaps[offset+2*i]|context.constructedMaps[offset+2*i+1]<<8;
					exact=(word&0xdfff)==(expected&0xdfff);
					if(bg==context.placementBackgroundIndex &&
						(output[i].surface==Surface::Floor || output[i].surface==Surface::Obstacle ||
						 output[i].surface==Surface::Stair || output[i].surface==Surface::ClosedDoor))exact=false;
					frame|=output[i].surface==Surface::Door && ((output[i].hasDoorframeMask && output[i].doorframeMask) || output[i].doorwaySupport);
				}
				// Ordinary axis thresholds prove a real doorway rather than the
				// closed-wall template (which can match many sliding origins).
#if !defined(ALTTP_TEST_DOOR_WORK) || !defined(ALTTP_TEST_ORIGINAL_DOOR_ORDER)
				// Collision can qualify an exact frame without explicit doorway
				// metadata; it cannot rescue a mismatched structural word/role.
				if(!exact)continue;
#endif
				bool threshold=false;
				if(context.collisionAttributes)for(int xx=0;xx<w;xx++)for(int yy=0;yy<h;yy++) {
					S9X_DOOR_WORK(thresholdVisits);
#ifdef ALTTP_TEST_DOOR_WORK
					if(!exact)S9X_DOOR_WORK(rejectedThresholdVisits);
#endif
					const int a=context.collisionAttributes[(y+yy)*64+x+xx];
					threshold |= a>=0x80 && a<=0x8f && (a&1)==(d>=2);
				}
				if(!exact || (!frame && !threshold))continue;
				S9X_DOOR_WORK(exactCandidates);
				for(int xx=0;xx<w;xx++)for(int yy=0;yy<h;yy++) {
					const bool structuralPart=d<2?(xx==0 || xx==w-1 || (d==0?yy==0:yy==h-1)):
						(yy==0 || yy==h-1 || (d==2?xx==0:xx==w-1));
					// Opening floors are terminal consumers of this exact dispatch,
					// not independent plateau datums. Unlike frame recognition, their
					// final word must match too: an overwritten opening has no owner.
					if(!structuralPart) {
						const int px=flip&1?w-1-xx:xx,py=flip&2?h-1-yy:yy,i=(y+py)*64+x+px;
						const int n=off+2*(xx*(family?4:h)+yy+(family && d==1?1:0));
						const int expected=(context.dungeonTemplateData[n]|context.dungeonTemplateData[n+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
						auto &t=output[i];
						// High-range dispatch owns its opening on BG1 too. The BG2
						// counterpart at this coordinate is not an opening write.
						if((!split || context.placementBackgroundIndex==0) && (t.surface==Surface::Floor || (t.surface==Surface::Unknown && t.diagnosticAuthoredFloor)) && t.hasHeight && !t.stairSourceAmbiguous &&
							((context.constructedMaps[2*i]|context.constructedMaps[2*i+1]<<8)&0xdfff)==(expected&0xdfff) &&
							(family || std::all_of(t.height.begin(),t.height.end(),[](int16_t h){return h==0;}))) {
							if(t.doorAssembly && (t.doorAssembly!=y*64+x+1 || t.doorDirection!=direction)) {
								ambiguousFrames.insert(t.doorAssembly);ambiguousFrames.insert(y*64+x+1);
							} else {t.doorAssembly=y*64+x+1;t.doorDirection=direction;t.doorTemplateOffset=off;t.splitDoorPart=split!=0;}
						}
						continue;
					}
					const int bg=split ? ((d==0?yy==0:d==1?yy==h-1:d==2?xx==0:xx==w-1)?1:0) : context.placementBackgroundIndex;
					if(bg!=context.placementBackgroundIndex)continue;
					const int px=flip&1?w-1-xx:xx,py=flip&2?h-1-yy:yy;
					auto &t=output[(y+py)*64+x+px];
					// The full outer jamb/lintel band has no opening pixels. Its
					// assembly part coordinate and complete authored unit ramp prove
					// a region even when legacy asset role/mask activation is absent.
					// Interior mixed parts still require their user-authored masks.
					const bool framePart=d<2?(xx==0 || xx==w-1 || (d==0?yy==0:yy==h-1)):
						(yy==0 || yy==h-1 || (d==2?xx==0:xx==w-1));
					if(threshold && framePart && t.hasHeight && !t.hasDoorframeMask &&
						(t.surface==Surface::Unknown || t.surface==Surface::Door)) {
						bool ramp=true;uint64_t mask=UINT64_MAX;const auto asset=profile.assets.find({t.tileHash,1,4});
						if(t.diagnosticAuthoredFloor || (asset!=profile.assets.end() && asset->second.tileRole!=RemasterTileRole::Unknown && asset->second.tileRole!=RemasterTileRole::Doorway))ramp=false;
						// Exact transparent/excluded pixels are NOT frame geometry.
						// A mixed opaque part still needs its authored frame mask.
						if(asset!=profile.assets.end() && asset->second.hasOcclusion) {
							mask=0;for(int k=0;k<64;k++) {
								const int o=asset->second.occlusion[k];if(o==255)mask|=UINT64_C(1)<<k;
								else if(o!=0 || t.height[k]!=0)ramp=false;
							}
						}
						int minimum=INT16_MAX;for(int k=0;k<64;k++)if(mask&(UINT64_C(1)<<k))minimum=std::min(minimum,int(t.height[k]));
						for(int py=0;py<8;py++)for(int px=0;px<8;px++)
							if(mask&(UINT64_C(1)<<(py*8+px)))ramp &= t.height[py*8+px]==minimum+7-(d<2?py:px);
						if(ramp && mask){t.surface=Surface::Door;t.hasDoorframeMask=true;t.doorframeMask=mask;}
					}
					if(t.surface!=Surface::Door)continue;
					if(t.doorTemplateOffset && (t.doorAssembly!=y*64+x+1 || t.doorDirection!=direction)) {
						ambiguousFrames.insert(t.doorAssembly);ambiguousFrames.insert(y*64+x+1);t.doorDirection=0xfe;continue;
					}
					t.doorTemplateOffset=off;t.doorAssembly=y*64+x+1;
					t.splitDoorPart=split!=0;
					if(t.doorDirection!=0xfe)t.doorDirection=direction;
				}
			}
		}
#ifdef ALTTP_TEST_DOOR_WORK
		S9xRemasterDungeonDoorWork().openMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-doorStageStart).count();
		doorStageStart=std::chrono::steady_clock::now();
#endif
		// A competing frame origin/axis invalidates the complete assembly, not
		// just its shared member. Do not leave a partially proved U-shaped frame.
		for(const auto &t:output)if(t.doorDirection==0xfe)ambiguousFrames.insert(t.doorAssembly);
		for(auto &t:output)if(ambiguousFrames.count(t.doorAssembly))t.doorDirection=0xfe;
		// A closed leaf is not an open threshold. Prove all twelve surviving
		// words (including the leaf), not only the structural U. The ROM's
		// normal-range final draw uses these column-major sources; animation
		// sources at 306a..31d2 are deliberately not accepted as settled doors.
		// Equivalent templates may name the same origin/axis, never a second
		// overlapping owner. No artwork, collision-plane or nearest-floor vote.
		std::map<int,std::set<std::pair<int,int>>> closedClaims;
		std::map<std::pair<int,int>,uint16_t> closedSources;
		for(int d=0;d<4;d++)for(int off=starts[d];off<=ends[d];off+=24)
		for(int flip=0;flip<4;flip++) {
			const int w=d<2?4:3,h=d<2?3:4,direction=d^((flip&(d<2?2:1))?1:0);
			const uint16_t anchorWord=(context.dungeonTemplateData[off]|context.dungeonTemplateData[off+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
			const auto origins=doorWords->origins(0,anchorWord,w,h,flip&1?w-1:0,flip&2?h-1:0);
			for(int candidate=0;candidate<origins.count();candidate++) {
				const int origin=origins[candidate];if(origin<0)continue;
				const int y=origin/64,x=origin%64;
				bool exact=true,leaf=false,frame=false;
				S9X_DOOR_WORK(closedOrigins);
				for(int xx=0;exact && xx<w;xx++)for(int yy=0;exact && yy<h;yy++) {
					const int i=(y+(flip&2?h-1-yy:yy))*64+x+(flip&1?w-1-xx:xx),n=off+2*(xx*h+yy);
					const int expected=(context.dungeonTemplateData[n]|context.dungeonTemplateData[n+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
					const auto &t=output[i];
					exact=((context.constructedMaps[2*i]|context.constructedMaps[2*i+1]<<8)&0xdfff)==(expected&0xdfff) &&
						t.hasHeight && !t.stairSourceAmbiguous && (t.surface==Surface::Door || t.surface==Surface::ClosedDoor);
					leaf|=t.surface==Surface::ClosedDoor;frame|=t.surface==Surface::Door;
				}
				if(!exact || !leaf || !frame)continue;
				const auto owner=std::make_pair(y*64+x+1,direction);closedSources.emplace(owner,off);
				for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)closedClaims[(y+yy)*64+x+xx].insert(owner);
			}
		}
		for(const auto &entry:closedClaims)if(entry.second.size()==1) {
			const auto owner=*entry.second.begin();const int w=owner.second<2?4:3,h=owner.second<2?3:4,origin=owner.first-1;
			bool unique=true;for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++)unique &= closedClaims[origin+yy*64+xx].size()==1;
			if(!unique)continue;
			auto &t=output[entry.first];t.doorAssembly=owner.first;t.doorDirection=owner.second;
			t.doorTemplateOffset=closedSources.at(owner);t.closedDoorAssembly=true;t.splitDoorPart=false;
		}
#ifdef ALTTP_TEST_DOOR_WORK
		S9xRemasterDungeonDoorWork().closedMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-doorStageStart).count();
		doorStageStart=std::chrono::steady_clock::now();
#endif
		// Lower inter-room staircase handlers26..29 use FOUR-word columns,
		// unlike ordinary three-word doors. The terminal band is written to
		// BOTH maps; the other three rows belong to BG1. Attest every write,
		// including signed opening art and the nonstructural roomward trim.
		// This is not recovery of a partly overwritten ordinary-door template.
		std::map<int,std::set<std::tuple<int,int,int>>> lowerClaims;
		for(int d=0;d<2;d++)for(int off=d?0x1268:0x1228;off<=(d?0x1288:0x1248);off+=32)
		for(int flip=0;flip<4;flip++)for(int y=0;y<=60;y++)for(int x=0;x<=60;x++) {
			bool exact=true;
			S9X_DOOR_WORK(lowerOrigins);
			for(int xx=0;exact && xx<4;xx++)for(int yy=0;exact && yy<4;yy++) {
				const int px=flip&1?3-xx:xx,py=flip&2?3-yy:yy,i=(y+py)*64+x+px;
				const int expected=(context.dungeonTemplateData[off+2*(xx*4+yy)]|context.dungeonTemplateData[off+2*(xx*4+yy)+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
				for(int bg=0;bg<2;bg++)if(bg==0 || yy==(d?3:0)) {
					const int at=(bg==context.placementBackgroundIndex?0:8192)+2*i;
					const int word=context.constructedMaps[at]|context.constructedMaps[at+1]<<8;
					exact &= (word&0xdfff)==(expected&0xdfff);
				}
			}
			if(!exact)continue;
			const int direction=d^((flip&2)?1:0);
			// Assembly origin is the displayed three-band bounding box.
			const int origin=(y+((d==0) == bool(flip&2)?1:0))*64+x+1;
			for(int xx=0;xx<4;xx++)for(int yy=0;yy<4;yy++) {
				if((d?yy==0:yy==3) || !(xx==0 || xx==3 || yy==(d?3:0)))continue;
				if(context.placementBackgroundIndex==1 && yy!=(d?3:0))continue;
				const int i=(y+(flip&2?3-yy:yy))*64+x+(flip&1?3-xx:xx);const auto &t=output[i];
				if(t.surface!=Surface::Door || !t.hasHeight || t.stairSourceAmbiguous)continue;
				lowerClaims[i].insert({origin,direction,off});
			}
		}
		for(const auto &entry:lowerClaims)if(entry.second.size()==1) {
			const auto [origin,direction,off]=*entry.second.begin();auto &t=output[entry.first];
			if(t.doorAssembly && (t.doorAssembly!=origin || t.doorDirection!=direction))continue;
			t.doorAssembly=origin;t.doorDirection=direction;t.doorTemplateOffset=off;t.splitDoorPart=true;
		}
#ifdef ALTTP_TEST_DOOR_WORK
		S9xRemasterDungeonDoorWork().lowerMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-doorStageStart).count();
#endif
	}
	// Independent surviving inner jambs: exact two-word handler column/row,
	// transformed explicit support at the roomward end, no inferred full frame.
	// Collect every source claim first; incompatible claims withhold BOTH bands.
	if(context.verifiedAlttpRom && context.dungeonTemplateData) {
#ifdef ALTTP_TEST_DOOR_WORK
		const auto jambStart=std::chrono::steady_clock::now();
#endif
#if S9X_REMASTER_PROFILING
		RemasterLightingTrace::Scope doorTimer(RemasterLightingTrace::current(),RemasterLightingTrace::DoorRecognition);
#endif
		using Claim=std::tuple<int,int,int>; // contact, band, canonical source
		std::map<int,std::set<Claim>> claims;
		std::map<int,int> columnSources;
		// All earlier ownership mutations are complete. The collection loop below
		// only records claims; output changes afterwards. Necessary foot predicates
		// are therefore immutable here. Keep sorted feet and original template/
		// flip/side nesting so source minima and every competing claim stay intact.
		std::vector<uint16_t> jambFeet;
		for(int i=0;i<4096;i++) {
			const auto &f=output[i];
			if(!f.doorAssembly && f.doorwaySupport && f.surface==Surface::Door &&
				f.hasHeight && !f.stairSourceAmbiguous)jambFeet.push_back(i);
		}
		static const int starts[]={0x2716,0x29f0,0x2c6a,0x2e6a},ends[]={0x2926,0x2be8,0x2e32,0x3032};
		for(int d=0;d<4;d++)for(int off=starts[d];off<=ends[d];off+=24)for(int flip=0;flip<4;flip++) {
			const int w=d<2?4:3,h=d<2?3:4;
			for(int side:{0,3}) {
				int source[2];
				for(int band=0;band<2;band++) {
					const int xx=d<2?side:(d==2?2-band:band),yy=d<2?(d==0?2-band:band):side;
					source[band]=off+2*(xx*h+yy);
				}
				const int direction=d<2?(d^((flip&2)?1:0)):(d^((flip&1)?1:0));
				const int dx=direction==2?-1:direction==3?1:0,dy=direction==0?-1:direction==1?1:0;
				for(int foot:jambFeet) {
					S9X_DOOR_WORK(jambFeet);
					const int x=foot%64+dx,y=foot/64+dy;if(x<0||x>=64||y<0||y>=64)continue;
					const int other=y*64+x;const auto &f=output[foot];const auto &m=output[other];
					if(f.doorAssembly || m.doorAssembly || !f.doorwaySupport || f.surface!=Surface::Door || m.surface!=Surface::Door ||
						!f.hasHeight || !m.hasHeight || f.stairSourceAmbiguous || m.stairSourceAmbiguous)continue;
					const auto facing=S9xRemasterTransformSupportDirection(f.doorwaySupportDirection,f.hflip,f.vflip);
					const auto wanted=direction==0?RemasterSupportDirection::South:direction==1?RemasterSupportDirection::North:
						direction==2?RemasterSupportDirection::East:RemasterSupportDirection::West;
					if(facing!=wanted)continue;
					bool exact=true;for(int band=0;band<2;band++) {
						const int n=source[band],i=band?other:foot;
						const int expected=(context.dungeonTemplateData[n]|context.dungeonTemplateData[n+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
						const int word=context.constructedMaps[2*i]|context.constructedMaps[2*i+1]<<8;
						exact &= (word&0xdfff)==(expected&0xdfff);
					}if(!exact)continue;
					// Equivalent source templates are one claim only when their exact
					// two canonical words agree. Source identity is the foot word index.
					const int key=(context.constructedMaps[2*foot]|context.constructedMaps[2*foot+1]<<8)&0xdfff;
					claims[foot].insert({foot,0,key});claims[other].insert({foot,1,key});
					if(!columnSources.count(foot) || off<columnSources[foot])columnSources[foot]=off;
				}
			}
		}
#ifdef ALTTP_TEST_DOOR_WORK
		S9xRemasterDungeonDoorWork().jambMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-jambStart).count();
#endif
		for(const auto &entry:claims)if(entry.second.size()==1) {
			const auto [foot,band,source]=*entry.second.begin();
			const auto &f=output[foot];const auto direction=S9xRemasterTransformSupportDirection(f.doorwaySupportDirection,f.hflip,f.vflip);
			const int dx=direction==RemasterSupportDirection::East?-1:direction==RemasterSupportDirection::West?1:0;
			const int dy=direction==RemasterSupportDirection::South?-1:direction==RemasterSupportDirection::North?1:0;
			const int other=foot+dx+64*dy;
			if(!claims.count(foot)||!claims.count(other)||claims[foot].size()!=1||claims[other].size()!=1)continue;
			auto &t=output[entry.first];t.doorwayColumnContact=foot+1;t.doorwayColumnBand=band;t.doorwayColumnSource=columnSources.at(foot);
		}
	}
	S9X_BUILD_NEXT(4); // wall and diagnostic ownership recognizers
	// Handler01/02 (north/south) and61/62 (west/east) emit 2x4/4x2
	// perimeter templates from the ROM predefined table. An intact exact
	// final-word face footprint is placement evidence, not a hash-wide wall rule.
	// Require an existing wall seed and authored relief on every member;
	// explicit floor/obstacle/stair roles or overwritten words reject it.
	if (context.verifiedAlttpRom && context.dungeonTemplateData)
	{
		auto authoredWallSeeds=std::make_unique<std::array<bool,4096>>();
		for(int i=0;i<4096;i++)(*authoredWallSeeds)[i]=output[i].surface==Surface::Wall;
		// Subtype1 61/62 emits the entire 4x4 section at 7aa/7ca, then
		// advances two rows. This is structural ownership, not an array seam:
		// decorative relief at the foot need not meet a flat face pixel-for-pixel.
		// Require every final word/source; partial overwrites cannot lend ownership
		// to surviving lookalikes. Accumulate claims before publishing uniqueness.
		auto stackOwners=std::make_unique<std::array<int,4096>>();stackOwners->fill(-1);
		auto stackTemplates=std::make_unique<std::array<int,4096>>();
		for(int off:{0x7aa,0x7ca})for(int flip=0;flip<4;flip++)
		for(int y=0;y<=60;y++)for(int x=0;x<=60;x++) {
			bool exact=true,seed=false;
			for(int yy=0;exact && yy<4;yy++)for(int xx=0;exact && xx<4;xx++) {
				const int sx=flip&1?3-xx:xx,sy=flip&2?3-yy:yy;
				const auto *src=context.dungeonTemplateData+off+(sx*4+sy)*2;
				const int expected=(src[0]|src[1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
				const int i=(y+yy)*64+x+xx,word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
				const auto &t=output[i];
				if((word&0xdfff)!=(expected&0xdfff) || !t.hasHeight || t.diagnosticAuthoredFloor ||
					(t.surface!=Surface::Wall && t.surface!=Surface::Unknown))exact=false;
				seed|=(*authoredWallSeeds)[i];
			}
			if(exact && seed)for(int yy=0;yy<4;yy++)for(int xx=0;xx<4;xx++) {
				const int i=(y+yy)*64+x+xx,owner=y*64+x;auto &o=(*stackOwners)[i];
				if(o==-1){o=owner;(*stackTemplates)[i]=off;}else if(o!=owner || (*stackTemplates)[i]!=off)o=-2;
			}
		}
		for(int i=0;i<4096;i++)if((*stackOwners)[i]>=0) {
			const int owner=(*stackOwners)[i];bool unique=true;
			for(int yy=0;yy<4;yy++)for(int xx=0;xx<4;xx++)unique&=(*stackOwners)[owner+yy*64+xx]==owner;
			if(unique){output[i].wallStackAssembly=owner+1;output[i].surface=Surface::Wall;}
		}
		// Footprint probes only read inputs and accumulate acceptance evidence.
		// Once rejected, remaining members/seed votes cannot affect publication.
		// Stop the probe, but preserve candidate order and all accepted writes.
		for (int kind=0; kind<4; kind++)
		{
			const int offsets[]={0x2e8,0x2f8,0x2c8,0x2d8};
			const int w=kind<2?2:4, h=kind<2?4:2;
			// The fourth row/column is floor trim routinely overwritten by doors
			// and objects. Recognize only the three surviving face rows/columns;
			// never classify or propagate through the overwritten trim.
			const int faceW=kind<2?2:3, faceH=kind<2?3:2;
			const int startX=kind==3?1:0, startY=kind==1?1:0;
			for(int y=0;y<=64-h;y++) for(int x=0;x<=64-w;x++)
			{
				bool exact=true, seed=false;
				for(int yy=startY;exact && yy<startY+faceH;yy++) for(int xx=startX;exact && xx<startX+faceW;xx++)
				{
					const int i=(y+yy)*64+x+xx, n=kind<2?xx*4+yy:yy*4+xx;
					const auto *src=context.dungeonTemplateData+offsets[kind]+n*2;
					const int expected=src[0]|src[1]<<8;
					const int word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
					const auto &t=output[i];
					if((word&0xdfff)!=(expected&0xdfff) || !t.hasHeight || t.diagnosticAuthoredFloor ||
						(t.surface!=Surface::Wall && t.surface!=Surface::Unknown))exact=false;
					seed|=t.surface==Surface::Wall;
				}
				// A complete surviving face may have no internally classified
				// asset (east/west upper bands). An immediately adjoining classified
				// wall foot can witness ownership, but only with all eight authored
				// seam samples compatible and the full ordered ROM face intact.
				// Priority-only door writes preserve geometry; tile/flips do not.
				if(exact && !seed && kind>=2) {
					const int edgeX=x+(kind==2?faceW:0), faceX=x+startX+(kind==2?faceW-1:0);
					if(edgeX>=0 && edgeX<64)for(int yy=0;yy<faceH;yy++) {
						const auto &a=output[(y+yy)*64+edgeX],&b=output[(y+yy)*64+faceX];
						if(!(*authoredWallSeeds)[(y+yy)*64+edgeX] || !a.hasHeight)continue;
						int delta=INT_MIN;bool compatible=true;
						for(int k=0;k<8;k++) {
							auto h=[](const RemasterDungeonFloorContext::Placement &t,int xx,int yy){return int(t.height[(t.vflip?7-yy:yy)*8+(t.hflip?7-xx:xx)]);};
							const int ax=kind==2?0:7,bx=kind==2?7:0;
							const int slope=h(b,bx,k)-h(b,7-bx,k);
							if(slope>=0 || h(a,ax,k)-h(a,7-ax,k)<=0)compatible=false;
							const int v=h(a,ax,k)-h(b,bx,k);
							if(delta!=INT_MIN && delta!=v)compatible=false;delta=v;
						}
						seed|=compatible;
					}
				}
				if(exact && seed) for(int yy=startY;yy<startY+faceH;yy++) for(int xx=startX;xx<startX+faceW;xx++)
				{
					auto &t=output[(y+yy)*64+x+xx];t.surface=Surface::Wall;
					t.wallTemplateOffset=offsets[kind];
					t.highPerimeterFace=true;
				}
			}
		}
		// Decorated end columns can overwrite the companion column without
		// Lower east doors split their 3x4 template across BGs: two columns on
		// BG1, one on BG2, followed by priority-only writes on the original high
		// perimeter. Require the exact split footprint and intact high faces at
		// BOTH ends. Never promote the replaced door foot to an authored ramp.
		if(context.placementBackgroundIndex==1 &&
			(context.bg1GraphicsBase==0xffff || context.bg1GraphicsBase==context.graphicsBase))
		for(int offset:{0x2e82,0x2f72})for(int phase=0;phase<2;phase++)for(int y=1;y<59;y++)for(int x=2;x<61;x++) {
			bool exact=true;
			for(int col=0;exact && col<3;col++)for(int row=0;exact && row<4;row++) {
				const int i=(y+row)*64+x-2+col,bg=col==2?0:8192;
				const int word=context.constructedMaps[bg+i*2]|context.constructedMaps[bg+i*2+1]<<8;
				const auto *src=context.dungeonTemplateData+offset+(col*4+row)*2;
				if(word!=(src[0]|src[1]<<8))exact=false;
			}
			for(int row=-1;exact && row<=4;row++)for(int col=1;exact && col<=3;col++) {
				const int i=(y+row)*64+x+col,word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
				const auto *src=context.dungeonTemplateData+0x2d8+(((row+phase+2)%2)*4+col)*2;
				const auto &t=output[i];
				if((word&0xdfff)!=(int(src[0]|src[1]<<8)&0xdfff) || !t.hasHeight ||
					t.diagnosticAuthoredFloor || (t.surface!=Surface::Unknown && t.surface!=Surface::Wall))exact=false;
			}
			if(exact)for(int row=-1;row<=4;row++)for(int col=1;col<=3;col++) {
				auto &t=output[(y+row)*64+x+col];t.surface=Surface::Wall;t.wallTemplateOffset=0x2d8;t.highPerimeterFace=true;
			}
			if(exact)for(int row=0;row<4;row++) {
				auto &t=output[(y+row)*64+x];
				if(t.surface==Surface::Unknown && t.hasHeight && !t.diagnosticAuthoredFloor) {
					t.surface=Surface::Obstacle;t.lowerDoorWallPart=true;t.supportingTrim=true;
				}
			}
		}
		// Decorated end columns can overwrite the companion column without
		// changing this emitted face column. Admit only a bounded three-cell
		// sequence with BOTH classified wall endpoints and exact ROM words.
		for(int kind=0;kind<4;kind++) for(int column=0;column<2;column++)
		{
			const int offsets[]={0x2e8,0x2f8,0x2c8,0x2d8};
			const bool vertical=kind<2;const int start=(kind&1)?1:0;
			for(int y=0;y<64-(vertical?2:0);y++) for(int x=0;x<64-(vertical?0:2);x++)
			{
				bool exact=true;
				for(int k=0;exact && k<3;k++)
				{
					const int i=(y+(vertical?k:0))*64+x+(vertical?0:k);
					const int n=column*4+start+k;const auto *src=context.dungeonTemplateData+offsets[kind]+n*2;
					const int word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
					const auto &t=output[i];
					if(word!=(src[0]|src[1]<<8) || !t.hasHeight ||
						(k==1 ? t.surface!=Surface::Wall && t.surface!=Surface::Unknown : t.surface!=Surface::Wall))exact=false;
				}
				if(exact) for(int k=0;k<3;k++)
				{
					auto &t=output[(y+(vertical?k:0))*64+x+(vertical?0:k)];
					t.surface=Surface::Wall;t.wallTemplateOffset=offsets[kind];
				}
			}
		}
		// Subtype2 high/low outer corners emit ordered 4x4 templates. Match
		// their three-cell face strips even where later dispatches overwrite
		// the adjoining column. Both endpoints must already be walls; the
		// middle may be unclassified, never floor/obstacle/stair. This is the
		// same bounded provenance rule as straight perimeter end columns.
		// The first eight subtype2 corner templates are HIGH corner faces
		// (LoadType1ObjectSubtype2 00..07), not only straight perimeters.
		// Retain the same ordered three-word/end-seed ownership proof for their
		// surviving columns. Multiple distinct high-template claims are ambiguous.
		auto highCornerOwners=std::make_unique<std::array<uint16_t,4096>>();
		auto endpointCornerOwners=std::make_unique<std::array<uint16_t,4096>>();
		// Mandatory first strip word is immutable even as preceding candidates
		// publish roles. The existing masked index is only a necessary filter:
		// retain exact priority checks, all three words and original origin order.
		auto cornerWords=std::make_unique<RemasterDungeonDoorWordIndex>(context.constructedMaps);
		for(int axis=0;axis<2;axis++)for(int offset=0xb66;offset<=0xd46;offset+=0x20)
			for(int column=0;column<4;column++) for(int start=0;start<=1;start++) {
				const int anchor=offset+2*(axis?start*4+column:column*4+start);
				const uint16_t word=context.dungeonTemplateData[anchor]|context.dungeonTemplateData[anchor+1]<<8;
				const auto origins=cornerWords->origins(0,word,axis?3:1,axis?1:3,0,0);
				for(int candidate=0;candidate<origins.count();candidate++)
				{
					const int origin=origins[candidate];if(origin<0)continue;
					const int y=origin/64,x=origin%64;
					bool exact=true;int authoredSeeds=0;
					S9X_CORNER_ORIGIN();
					for(int k=0;exact && k<3;k++){
						const int part=axis?(start+k)*4+column:column*4+start+k;
						const auto *src=context.dungeonTemplateData+offset+part*2;
						const int i=(y+(axis?0:k))*64+x+(axis?k:0),word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
						const auto &t=output[i];
						if(word!=(src[0]|src[1]<<8) || !t.hasHeight || t.diagnosticAuthoredFloor){exact=false;break;}
						authoredSeeds+=(*authoredWallSeeds)[i];
						bool admitted=t.surface==Surface::Wall || (k==1 && t.surface==Surface::Unknown);
						// A surviving ordered strip may end at an unlabelled fold after
						// an overwrite. Its perpendicular complete authored seam must
						// witness the second face; strip identity alone is insufficient.
						if(!admitted && t.surface==Surface::Unknown && t.hasHeight) {
							const int lo=*std::min_element(t.height.begin(),t.height.end());bool fold=true;
							for(int py=0;py<8;py++)for(int px=0;px<8;px++)fold &= t.height[py*8+px]==lo+std::max(7-px,7-py);
							for(int sign:{-1,1}) {
								const int nx=i%64+(axis?0:sign),ny=i/64+(axis?sign:0);if(nx<0 || nx>=64 || ny<0 || ny>=64)continue;
								const int j=ny*64+nx;const auto &n=output[j];if(!fold || !(*authoredWallSeeds)[j] || !n.hasHeight)continue;
								auto h=[](const RemasterDungeonFloorContext::Placement &v,int xx,int yy){return int(v.height[(v.vflip?7-yy:yy)*8+(v.hflip?7-xx:xx)]);};
								int delta=INT_MIN;bool seam=true;
								for(int q=0;q<8;q++) {
									const int value=h(t,axis?q:(sign>0?7:0),axis?(sign>0?7:0):q)-h(n,axis?q:(sign>0?0:7),axis?(sign>0?0:7):q);
									if(delta!=INT_MIN && delta!=value)seam=false;delta=value;
								}
								admitted|=seam;
							}
						}
						if(word!=(src[0]|src[1]<<8) || !t.hasHeight || t.diagnosticAuthoredFloor || !admitted)exact=false;
					}
					if(authoredSeeds<2)exact=false;
					if(exact)for(int k=0;k<3;k++){
						const int cell=(y+(axis?0:k))*64+x+(axis?k:0);
						if(k!=1 && !(*authoredWallSeeds)[cell]) {
							auto &owner=(*endpointCornerOwners)[cell];
							if(!owner)owner=offset;else if(owner!=offset)owner=0xffff;
						}
						auto &t=output[cell];t.surface=Surface::Wall;t.wallTemplateOffset=offset;
						if(offset<=0xbc6 || (offset>=0xc66 && offset<=0xcc6)) {
							auto &owner=(*highCornerOwners)[cell];
							if(!owner)owner=offset;else if(owner!=offset)owner=0xffff;
						}
					}
				}
			}
		for(int i=0;i<4096;i++)if((*endpointCornerOwners)[i]==0xffff) {
			output[i].surface=Surface::Unknown;output[i].wallTemplateOffset=0;
		}
		for(int i=0;i<4096;i++)if((*highCornerOwners)[i] && (*highCornerOwners)[i]!=0xffff &&
			output[i].wallTemplateOffset==(*highCornerOwners)[i])output[i].highCornerFace=true;
		// Ordered freestanding wall columns (3x4) retain their end rows as
		// well as their middle. A complete footprint plus original wall seeds
		// proves the unlabelled relief; a single repeated end word does not.
		for(int offset:{0x89a,0x8b2,0xa54,0xa6c,0xa84,0xa9c})
		for(int y=0;y<=60;y++)for(int x=0;x<=61;x++) {
			bool exact=true,seed=false;
			for(int xx=0;exact && xx<3;xx++)for(int yy=0;exact && yy<4;yy++) {
				const int i=(y+yy)*64+x+xx;const auto *src=context.dungeonTemplateData+offset+(xx*4+yy)*2;
				const auto &t=output[i];
				if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8) ||
					!t.hasHeight || t.diagnosticAuthoredFloor || (t.surface!=Surface::Unknown && t.surface!=Surface::Wall))exact=false;
				// Generated flat placeholders are not authored wall geometry. A
				// complete word footprint cannot supply the missing local ramp.
				if(t.surface==Surface::Unknown && std::all_of(t.height.begin(),t.height.end(),[&](int16_t h){return h==t.height[0];}))exact=false;
				seed|=(*authoredWallSeeds)[i];
			}
			if(exact && seed)for(int xx=0;xx<3;xx++)for(int yy=0;yy<4;yy++) {
				auto &t=output[(y+yy)*64+x+xx];t.surface=Surface::Wall;t.wallTemplateOffset=offset;
			}
		}
		// Low corner terminals retain two ordered branches after interior
		// overlays. The complete original triangle must survive on this BG or
		// its same-graphics counterpart; BOTH displayed branches stay exact.
		for(int kind=0;kind<4;kind++)for(int y=0;y<=60;y++)for(int x=0;x<=60;x++) {
			const int offsets[]={0xbe6,0xc06,0xc26,0xc46};bool exact=true,original[2]={true,true};bool seed[2]={};
			for(int yy=0;exact && yy<3;yy++)for(int xx=0;exact && xx<4-yy;xx++) {
				const int tx=kind>=2?3-xx:xx,ty=kind%2?3-yy:yy,i=(y+ty)*64+x+tx;
				const auto *src=context.dungeonTemplateData+offsets[kind]+(tx*4+ty)*2;const int word=src[0]|src[1]<<8;
				for(int bg=0;bg<2;bg++)original[bg]&=(context.constructedMaps[bg*8192+i*2]|context.constructedMaps[bg*8192+i*2+1]<<8)==word;
				if(xx && yy)continue;
				const auto &t=output[i];
				if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=word || !t.hasHeight ||
					t.diagnosticAuthoredFloor || (t.surface!=Surface::Wall && t.surface!=Surface::Unknown))exact=false;
				if(t.surface==Surface::Unknown && std::all_of(t.height.begin(),t.height.end(),[&](int16_t h){return h==t.height[0];}))exact=false;
				if(xx)seed[0]|=(*authoredWallSeeds)[i];if(yy)seed[1]|=(*authoredWallSeeds)[i];
			}
			if(!exact)continue;
			const int ci=(y+(kind%2?3:0))*64+x+(kind>=2?3:0);const auto &corner=output[ci];bool fold=corner.hasHeight;
			for(int yy=0;yy<8;yy++)for(int xx=0;xx<8;xx++)fold&=corner.height[yy*8+xx]==std::max(7-xx,7-yy);
			if(!exact || !fold || !seed[0] || !seed[1] || !(original[0] ||
				(original[1] && context.placementBackgroundIndex==1 && (context.bg1GraphicsBase==0xffff || context.bg1GraphicsBase==context.graphicsBase))))continue;
			for(int yy=0;yy<3;yy++)for(int xx=0;xx<4-yy;xx++) {
				if(xx && yy)continue;
				const int tx=kind>=2?3-xx:xx,ty=kind%2?3-yy:yy;auto &t=output[(y+ty)*64+x+tx];
				t.surface=Surface::Wall;t.wallTemplateOffset=offsets[kind];t.terminalCorner=!xx && !yy;
			}
		}
		// A later BG cover can erase one inward branch entirely. The other
		// branch plus its perpendicular, outward high-perimeter face still
		// identifies both corner regions, provided the original triangle and
		// final terminal word survive in the same graphics context.
		if(context.placementBackgroundIndex==1 && (context.bg1GraphicsBase==0xffff || context.bg1GraphicsBase==context.graphicsBase))
		for(int kind=0;kind<4;kind++)for(int y=0;y<=60;y++)for(int x=0;x<=60;x++) {
			const int offsets[]={0xbe6,0xc06,0xc26,0xc46};bool original=true;
			for(int yy=0;original && yy<3;yy++)for(int xx=0;original && xx<4-yy;xx++) {
				const int tx=kind>=2?3-xx:xx,ty=kind%2?3-yy:yy,i=(y+ty)*64+x+tx;
				const auto *src=context.dungeonTemplateData+offsets[kind]+(tx*4+ty)*2;
				original&=(context.constructedMaps[8192+i*2]|context.constructedMaps[8193+i*2]<<8)==(src[0]|src[1]<<8);
			}
			if(!original)continue;
			const int cx=x+(kind>=2?3:0),cy=y+(kind%2?3:0),ci=cy*64+cx;auto &corner=output[ci];
			const auto *src=context.dungeonTemplateData+offsets[kind]+((cx-x)*4+cy-y)*2;
			bool fold=corner.hasHeight;
			for(int yy=0;yy<8;yy++)for(int xx=0;xx<8;xx++)fold&=corner.height[yy*8+xx]==std::max(7-xx,7-yy);
			if(!original || !fold || corner.diagnosticAuthoredFloor || (corner.surface!=Surface::Wall && corner.surface!=Surface::Unknown) ||
				(context.constructedMaps[ci*2]|context.constructedMaps[ci*2+1]<<8)!=(src[0]|src[1]<<8))continue;
			for(int axis=0;axis<2;axis++) {
				const int dx=axis?0:(kind>=2?-1:1),dy=axis?(kind%2?-1:1):0;
				bool branch=true,seed=false;
				for(int k=1;k<=2;k++) {
					const int px=cx+dx*k,py=cy+dy*k,i=py*64+px;const auto &t=output[i];
					const auto *s=context.dungeonTemplateData+offsets[kind]+((px-x)*4+py-y)*2;
					if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(s[0]|s[1]<<8) || !t.hasHeight ||
						t.diagnosticAuthoredFloor || (t.surface!=Surface::Wall && t.surface!=Surface::Unknown))branch=false;
					if(t.surface==Surface::Unknown && std::all_of(t.height.begin(),t.height.end(),[&](int16_t h){return h==t.height[0];}))branch=false;
					seed|=(*authoredWallSeeds)[i];
				}
				const int hx=cx-dx,hy=cy-dy;if(hx<0 || hx>=64 || hy<0 || hy>=64)continue;
				const auto &high=output[hy*64+hx];
				if(!branch || !seed || high.surface!=Surface::Wall || !high.hasHeight ||
					(!(*authoredWallSeeds)[hy*64+hx] && !high.wallTemplateOffset))continue;
				// High face complementary to the corner's missing perpendicular
				// region: exact full seam and compatible downhill slope required.
				auto sample=[](const RemasterDungeonFloorContext::Placement &t,int xx,int yy){return int(t.height[(t.vflip?7-yy:yy)*8+(t.hflip?7-xx:xx)]);};
				bool seam=true;int delta=INT_MIN;
				for(int k=0;k<8;k++) {
					const int ex=dx?(dx>0?0:7):k,ey=dy?(dy>0?0:7):k;
					const int nx=dx?(dx>0?7:0):k,ny=dy?(dy>0?7:0):k;
					const int v=sample(high,nx,ny)-sample(corner,ex,ey);
					if(delta!=INT_MIN && delta!=v)seam=false;delta=v;
					if(sample(high,nx,ny)>=sample(high,dx?7-nx:k,dy?7-ny:k))seam=false;
				}
				if(!seam)continue;
				corner.surface=Surface::Wall;corner.wallTemplateOffset=offsets[kind];corner.terminalCorner=true;
				for(int k=1;k<=2;k++){auto &t=output[(cy+dy*k)*64+cx+dx*k];t.surface=Surface::Wall;t.wallTemplateOffset=offsets[kind];}
			}
		}
		// Wall torch dispatch ownership is a complete footprint, including
		// animation identities and palette/priority-only writes. Existing authored
		// Wall seed activates the handler; explicit incompatible roles veto it.
		for(int off:{0xa14,0xa24,0xa34,0xa44})for(int flip=0;flip<4;flip++) {
			const bool north=off<0xa34;const int w=north?4:2,h=north?2:4;
			for(int y=0;y<=64-h;y++)for(int x=0;x<=64-w;x++) {
				bool exact=true,seed=false;int palette=-1;
				for(int yy=0;exact && yy<h;yy++)for(int xx=0;exact && xx<w;xx++) {
					const int sx=flip&1?w-1-xx:xx,sy=flip&2?h-1-yy:yy,n=off+2*(north?sy*w+sx:sx*h+sy);
					const int expected=(context.dungeonTemplateData[n]|context.dungeonTemplateData[n+1]<<8)^((flip&1?0x4000:0)|(flip&2?0x8000:0));
					const int i=(y+yy)*64+x+xx,word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
					const auto &t=output[i];const int delta=((word>>10)-(expected>>10))&7;
					if((word&0xc3ff)!=(expected&0xc3ff) || (palette>=0 && palette!=delta) || !t.hasHeight ||
						t.diagnosticAuthoredFloor || (t.surface!=Surface::Wall && t.surface!=Surface::Unknown))exact=false;
					palette=delta;seed|=(*authoredWallSeeds)[i];
				}
				if(exact && seed)for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++) {
					auto &t=output[(y+yy)*64+x+xx];t.surface=Surface::Wall;t.wallTemplateOffset=off;
				}
			}
		}
		// A surviving complete outer door band can be authored as ordinary wall
		// ramp. Require all four final words AND both adjoining authored wall ends;
		// mixed opening pixels remain Door and retain region ownership semantics.
		// A previously proved complete door owns this band more specifically:
		// wall-end adjacency must not discard its landing or split-BG transport.
		for(int off=0x2e6a;off<=0x3032;off+=24)for(int y=1;y<60;y++)for(int x=0;x<64;x++) {
			bool exact=true;
			for(int k=0;exact && k<4;k++) {
				int i=(y+k)*64+x,n=off+16+k*2,word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
				const auto &t=output[i];int expected=context.dungeonTemplateData[n]|context.dungeonTemplateData[n+1]<<8;
				if((word&0xdfff)!=(expected&0xdfff) || t.surface!=Surface::Door || !t.hasHeight || t.doorAssembly)exact=false;
				for(int py=0;exact && py<8;py++)for(int px=0;exact && px<8;px++)if(t.height[py*8+px]!=7-px)exact=false;
			}
			const auto &a=output[(y-1)*64+x],&b=output[(y+4)*64+x];
			if(a.surface!=Surface::Wall || b.surface!=Surface::Wall || !a.hasHeight || !b.hasHeight)exact=false;
			if(exact)for(int k=0;k<4;k++){auto &t=output[(y+k)*64+x];t.surface=Surface::Wall;t.wallTemplateOffset=off;}
		}
		// Lit/unlit floor torch: handler emits the entire 2x2 column-major
		// template. Its cap is relief on the same support as the authored
		// obstacle foot, not a walkable lower-plane pixel behind the overlay.
		for(int offset:{0xec2,0xeca})for(int y=0;y<63;y++)for(int x=0;x<63;x++) {
			bool exact=true,seed=false;
			for(int xx=0;exact && xx<2;xx++)for(int yy=0;exact && yy<2;yy++) {
				const int i=(y+yy)*64+x+xx;const auto *src=context.dungeonTemplateData+offset+(xx*2+yy)*2;
				const auto &t=output[i];
				if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8) ||
					!t.hasHeight || t.diagnosticAuthoredFloor || (t.surface!=Surface::Unknown && t.surface!=Surface::Obstacle))exact=false;
				seed|=t.surface==Surface::Obstacle;
			}
			if(exact && seed)for(int xx=0;xx<2;xx++)for(int yy=0;yy<2;yy++)output[(y+yy)*64+x+xx].surface=Surface::Obstacle;
		}
		// Handler2f is a rail wall, NOT the similarly shaped handler47
		// Rail start/end corner folds: full ordered face AND trim run owns
		// the horizontal region; two exact perpendicular low-wall words own
		// the vertical region. Existing authored trim Obstacles are allowed,
		// never converted to walls or used as shell-height anchors.
		for(int kind=0;kind<2;kind++) {
			const int off=kind?0x694:0x688;auto word=[&](int n){const auto *s=context.dungeonTemplateData+off+n*2;return int(s[0]|s[1]<<8);};
			for(int y=2;y<62;y++)for(int x=0;x<51;x++)for(int width=14;width<=29 && x+width<=64;width++) {
				bool exact=true;
				for(int k=0;exact && k<width;k++) {
					const int i=y*64+x+k,trim=i+(kind?-64:64),n=k<2?k+1:k>=width-2?k-width+6:3;
					const auto &t=output[i],&tr=output[trim];
					if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=word(n) || !t.hasHeight ||
						t.diagnosticAuthoredFloor || (t.surface!=Surface::Unknown && t.surface!=Surface::Wall) ||
						(context.constructedMaps[trim*2]|context.constructedMaps[trim*2+1]<<8)!=word(0) ||
						tr.surface!=Surface::Obstacle || !tr.hasHeight)exact=false;
				}
				if(!exact)continue;
				for(int end=0;end<2;end++) {
					const int cx=x+(end?width-1:0),ci=y*64+cx,dy=kind?1:-1;bool branch=true,seed=false;
					for(int k=1;k<=2;k++) {
						const int i=(y+dy*k)*64+cx;const auto &t=output[i];
						// The emitted low-corner branch words, not art similarity.
						const int co=0xbe6+(end?0x40:0)+(kind?0:0x20),tx=end?3:0,ty=kind?k:3-k;
						const auto *s=context.dungeonTemplateData+co+(tx*4+ty)*2;
						if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(s[0]|s[1]<<8) || !t.hasHeight ||
							t.diagnosticAuthoredFloor || (t.surface!=Surface::Wall && t.surface!=Surface::Unknown))branch=false;
						if(t.surface==Surface::Unknown && std::all_of(t.height.begin(),t.height.end(),[&](int16_t h){return h==t.height[0];}))branch=false;
						seed|=(*authoredWallSeeds)[i];
					}
					auto &ct=output[ci];bool fold=ct.hasHeight;
					for(int yy=0;yy<8;yy++)for(int xx=0;xx<8;xx++)fold&=ct.height[yy*8+xx]==std::max(7-xx,7-yy);
					if(!branch || !seed || !fold)continue;
					ct.surface=Surface::Wall;ct.wallTemplateOffset=off;ct.terminalCorner=true;
					output[ci+(end?-1:1)].wallTemplateOffset=off;
					for(int k=1;k<=2;k++){auto &t=output[(y+dy*k)*64+cx];t.surface=Surface::Wall;t.wallTemplateOffset=off;}
				}
			}
		}
		// Handler2f is a rail wall, NOT the similarly shaped handler47
		// waterfall. Require the entire ordered start/middle/end run AND its
		// support trim row. Only the trim may attach to ordinary support; the
		// rail face retains its authored ramp. Nonblocking copies remain occluders.
		for(int railKind=0;railKind<2;railKind++){
		const int railOffset=railKind?0x694:0x688;
		const auto *rail=context.dungeonTemplateData+railOffset;
		auto railWord=[&](int n){return rail[n*2]|rail[n*2+1]<<8;};
		for(int y=0;y<63;y++)for(int x=0;x<61;x++)for(int middle=10;middle<=25 && x+middle+4<=64;middle++)
		{
			bool exact=true;const int width=middle+4;
			for(int k=0;exact && k<width;k++)
			{
				const int i=y*64+x+k,n=k<2?k+1:k>=width-2?k-(width-2)+4:3;
				const int faceCell=i+(railKind?64:0),trimCell=i+(railKind?0:64);
				const auto &face=output[faceCell],&trim=output[trimCell];
				const int faceWord=context.constructedMaps[faceCell*2]|context.constructedMaps[faceCell*2+1]<<8;
				const int trimWord=context.constructedMaps[trimCell*2]|context.constructedMaps[trimCell*2+1]<<8;
				if(faceWord!=railWord(n) || trimWord!=railWord(0) || !face.hasHeight || face.surface!=Surface::Wall ||
					!trim.hasHeight || trim.surface!=Surface::Unknown)exact=false;
			}
			if(exact)for(int k=0;k<width;k++)
			{
				auto &t=output[(y+(railKind?0:1))*64+x+k];t.surface=Surface::Obstacle;t.supportingTrim=true;t.wallTemplateOffset=railOffset;
			}
		}
		}
		// Subtype0 22 and 5f use the same three-word source (600), with
		// widths 4..19 and 23..38. A preserved e2 start is indistinguishable
		// from a suffix after overwrite without live writer evidence: leave it
		// unresolved. Require both ends and the entire surviving run;
		// no substring after an overwrite is an independently owned producer.
		const auto *thin=context.dungeonTemplateData+0x600;
		auto thinWord=[&](int n){return int(thin[n*2]|thin[n*2+1]<<8);};
		if(thinWord(0)!=thinWord(1) && thinWord(2)!=thinWord(1))
		for(int y=0;y<64;y++)for(int x=0;x<61;x++) {
			auto word=[&](int xx){const int i=y*64+xx;return int(context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8);};
			if(word(x)!=thinWord(0))continue;
			// A preserved interior start is not a new writer boundary.
			if(x && (word(x-1)==thinWord(0) || word(x-1)==thinWord(1)))continue;
			int end=x+1;while(end<64 && word(end)==thinWord(1))end++;
			const int width=end-x+1;
			if(end>=64 || word(end)!=thinWord(2) || !((width>=4 && width<=19)||(width>=23 && width<=38)))continue;
			bool exact=true;
			for(int xx=x;xx<=end;xx++){const auto &t=output[y*64+xx];
				if(!t.hasHeight || t.surface!=Surface::Obstacle || t.obstacleAssembly || t.authoredObstacle)exact=false;}
			if(exact)for(int xx=x;xx<=end;xx++)output[y*64+xx].thinRailAssembly=y*64+x+1;
		}
		S9X_BUILD_NEXT(13); // diagnostic final-word ownership
		// Diagnostic-only final-word ownership. Unlike the height solver this
		// does not require a local array, a solved seam, or a promoted Wall role.
		// The layouts below are emitted by the pinned USA dungeon handlers;
		// never recognize a single matching art word/hash as an assembly.
		auto diagnosticMember=[](const RemasterDungeonFloorContext::Placement &t) {
			return !t.diagnosticAuthoredFloor && !t.diagnosticRomFloorTrim && t.surface!=Surface::Obstacle && t.surface!=Surface::Stair && t.surface!=Surface::ClosedDoor &&
				!(t.surface==Surface::Floor && t.hasHeight &&
				std::all_of(t.height.begin(),t.height.end(),[](int16_t h){return h==0;}));
		};
		// Subtype0 34/71 paints carpet FLOOR trim from src6c8 in bounded
		// horizontal/vertical runs (minimum four). Keep its own movement
		// component, never infer support from a zero array or neighboring BG.
		const int trimWord=context.dungeonTemplateData[0x6c8]|context.dungeonTemplateData[0x6c9]<<8;
		if(trimWord)for(int vertical=0;vertical<2;vertical++)for(int y=0;y<64;y++)for(int x=0;x<64;x++) {
			int length=0;
			while(x+(vertical?0:length)<64 && y+(vertical?length:0)<64) {
				const int i=(y+(vertical?length:0))*64+x+(vertical?0:length);
				if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=trimWord)break;
				length++;
			}
			if(length>=4)for(int n=0;n<length;n++) {
				auto &t=output[(y+(vertical?n:0))*64+x+(vertical?0:n)];
				if(t.surface==Surface::Unknown)t.diagnosticRomFloorTrim=true;
			}
		}
		auto diagnosticFootprint=[&](int offset,int w,int h,int axis) {
			bool varied=false;
			for(int n=1;n<w*h;n++)if(context.dungeonTemplateData[offset+n*2]!=context.dungeonTemplateData[offset] ||
				context.dungeonTemplateData[offset+n*2+1]!=context.dungeonTemplateData[offset+1])varied=true;
			if(!varied)return; // uniform/default data cannot prove an ordered assembly
			for(int y=0;y<=64-h;y++)for(int x=0;x<=64-w;x++) {
				bool exact=true;
				for(int yy=0;exact && yy<h;yy++)for(int xx=0;exact && xx<w;xx++) {
					const int i=(y+yy)*64+x+xx;const auto *src=context.dungeonTemplateData+offset+(xx*h+yy)*2;
					const int word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
					if(word!=(src[0]|src[1]<<8))exact=false;
				}
				if(exact)for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++) {
					auto &t=output[(y+yy)*64+x+xx];
					if(!diagnosticMember(t))continue;
					t.diagnosticWallTemplateOffset=offset;t.diagnosticUphillDirections=axis;
				}
			}
		};
		// Straight perimeter, columns and wall decorations (column-major).
		for(int offset:{0x2e8,0x2f8,0x328,0x338,0x400,0x410})
			diagnosticFootprint(offset,2,4,offset==0x2f8 || offset==0x338 || offset==0x410?2:1);
		// West/east perimeter is row-major in the ROM: transpose the recognizer
		// by using its emitted 4x2 layout explicitly.
		for(int offset:{0x2c8,0x2d8,0x308,0x318})for(int y=0;y<63;y++)for(int x=0;x<61;x++) {
			bool exact=true;
			for(int yy=0;exact && yy<2;yy++)for(int xx=0;exact && xx<4;xx++) {
				const int i=(y+yy)*64+x+xx;const auto *src=context.dungeonTemplateData+offset+(yy*4+xx)*2;
				if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8))exact=false;
			}
			if(exact)for(int yy=0;yy<2;yy++)for(int xx=0;xx<4;xx++) {
				auto &t=output[(y+yy)*64+x+xx];if(!diagnosticMember(t))continue;
				t.diagnosticWallTemplateOffset=offset;t.diagnosticUphillDirections=offset==0x2c8 || offset==0x308?4:8;
			}
		}
		for(int offset:{0x89a,0x8b2,0xa54,0xa6c,0xa84,0xa9c})diagnosticFootprint(offset,3,4,0);
		for(int offset:{0x86a,0x882})diagnosticFootprint(offset,4,3,0);
		for(int offset=0xb66;offset<=0xd46;offset+=0x20)diagnosticFootprint(offset,4,4,0);
		// Low outer corners can be overwritten by an inner corner on the
		// opposite side. Require the entire surviving ordered 4+3+2 triangle,
		// not a corner hash or a guessed topology. Only those nine words gain
		// ownership; authored derivatives still supply BOTH corner facings.
		for(int kind=0;kind<4;kind++)for(int y=0;y<61;y++)for(int x=0;x<61;x++) {
			const int offsets[]={0xbe6,0xc06,0xc26,0xc46};bool exact=true;
			for(int yy=0;exact && yy<3;yy++)for(int xx=0;exact && xx<4-yy;xx++) {
				const int tx=kind>=2?3-xx:xx,ty=kind%2?yy:3-yy;
				const int i=(y+ty)*64+x+tx,n=tx*4+ty;
				const auto *src=context.dungeonTemplateData+offsets[kind]+n*2;
				if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8))exact=false;
			}
			if(exact)for(int yy=0;yy<3;yy++)for(int xx=0;xx<4-yy;xx++) {
				const int tx=kind>=2?3-xx:xx,ty=kind%2?yy:3-yy;
				auto &t=output[(y+ty)*64+x+tx];
				if(diagnosticMember(t))t.diagnosticWallTemplateOffset=offsets[kind];
			}
		}
		// Perimeter face survives routine trim-row overwrites. Match its full
		// six-word face, exactly as the solver's provenance recognizer, but
		// without requiring a seed/height array or changing any solver role.
		for(int kind=0;kind<4;kind++) {
			const int offsets[]={0x2e8,0x2f8,0x2c8,0x2d8};
			const int w=kind<2?2:4,h=kind<2?4:2;
			const int fw=kind<2?2:3,fh=kind<2?3:2,sx=kind==3?1:0,sy=kind==1?1:0;
			for(int y=0;y<=64-h;y++)for(int x=0;x<=64-w;x++) {
				bool exact=true;
				for(int yy=sy;exact && yy<sy+fh;yy++)for(int xx=sx;exact && xx<sx+fw;xx++) {
					const int i=(y+yy)*64+x+xx,n=kind<2?xx*4+yy:yy*4+xx;
					const auto *src=context.dungeonTemplateData+offsets[kind]+n*2;
					if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8))exact=false;
				}
				if(exact)for(int yy=sy;yy<sy+fh;yy++)for(int xx=sx;xx<sx+fw;xx++) {
					auto &t=output[(y+yy)*64+x+xx];if(!diagnosticMember(t))continue;
					t.diagnosticWallTemplateOffset=offsets[kind];t.diagnosticUphillDirections=1<<kind;
				}
			}
		}
		// A decorated end overwrites one row of the two-row perimeter. Admit
		// one exact FOUR-word face+trim strip only beside an already owned
		// companion strip. Snapshot witnesses prohibit recursive growth.
		auto perimeterOwned=std::make_unique<std::array<uint16_t,4096>>();
		for(int i=0;i<4096;i++)(*perimeterOwned)[i]=output[i].diagnosticWallTemplateOffset;
		for(int kind=0;kind<4;kind++)for(int column=0;column<2;column++) {
			const int offsets[]={0x2e8,0x2f8,0x2c8,0x2d8};const bool vertical=kind<2;
			for(int y=0;y<64-(vertical?3:0);y++)for(int x=0;x<64-(vertical?0:3);x++) {
				bool exact=true,witness=false;
				for(int k=0;exact && k<4;k++) {
					const int i=(y+(vertical?k:0))*64+x+(vertical?0:k);
					const auto *src=context.dungeonTemplateData+offsets[kind]+(column*4+k)*2;
					if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8))exact=false;
				}
				if(!exact)continue;
				for(int sign:{-1,1}) {
					int owned=0;
					for(int k=0;k<4;k++) {
						const int xx=x+(vertical?sign:k),yy=y+(vertical?k:sign);
						if(xx>=0 && xx<64 && yy>=0 && yy<64 && (*perimeterOwned)[yy*64+xx]==offsets[kind])owned++;
					}
					witness|=owned>=3;
				}
				if(exact && witness)for(int k=(kind&1)?1:0;k<((kind&1)?4:3);k++) {
					auto &t=output[(y+(vertical?k:0))*64+x+(vertical?0:k)];
					if(diagnosticMember(t)){t.diagnosticWallTemplateOffset=offsets[kind];t.diagnosticUphillDirections=1<<kind;}
				}
			}
		}
		// Diagonal handlers09..20 emit five-cell columns stepped (+1,+/-1),
		// minimum six repetitions. Require three intact rows in two columns:
		// local ownership survives end overwrites without accepting isolated art.
		for(int kind=0;kind<24;kind++) {
			const int offset=0x420+kind*10,step=(kind%4==0 || kind%4==3)?-1:1;
			// All three surviving strip windows contain the center word of
			// the left column. The index is only a necessary-word filter; it
			// ignores priority, which the exact checks below still require.
			const auto *center=context.dungeonTemplateData+offset+4;
			const auto origins=cornerWords->origins(0,center[0]|center[1]<<8,2,5,0,2);
			for(int origin=0;origin<origins.count();++origin) {
				const int cell=origins[origin];
				if(cell<0 || cell/64<1 || cell/64>=59)continue;
				const int x=cell%64,y=cell/64;
				S9X_BUILD_WORK(diagonalStripOrigins,1);
				bool exact=false;
				for(int start=0;!exact && start<3;start++) {
					bool strip=true;
					for(int col=0;strip && col<2;col++)for(int row=start;strip && row<start+3;row++) {
						const int i=(y+col*step+row)*64+x+col;const auto *src=context.dungeonTemplateData+offset+row*2;
						if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8))strip=false;
					}
					exact|=strip;
				}
				if(exact)for(int col=0;col<2;col++)for(int row=0;row<5;row++) {
					const int i=(y+col*step+row)*64+x+col;const auto *src=context.dungeonTemplateData+offset+row*2;
					if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8))continue;
					auto &t=output[i];
					if(!diagnosticMember(t))continue;
					t.diagnosticWallTemplateOffset=offset; // derivatives own axis, not template art
				}
			}
		}
		// Terminal diagonal columns: preserve cap members at the room boundary
		// when their complete five ordered words survive beside a previously
		// proven stepped column. Snapshot ownership prevents recursive growth.
		auto diagonalOwned=std::make_unique<std::array<uint16_t,4096>>();
		for(int i=0;i<4096;i++)(*diagonalOwned)[i]=output[i].diagnosticWallTemplateOffset;
		for(int kind=0;kind<24;kind++) {
			const int offset=0x420+kind*10,step=(kind%4==0 || kind%4==3)?-1:1;
			for(int y=0;y<60;y++)for(int x=0;x<64;x++) {
				const auto wordMatches=[&](int row) {
					const int i=(y+row)*64+x;const auto *src=context.dungeonTemplateData+offset+row*2;
					return (context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)==(src[0]|src[1]<<8);
				};
				const bool prefix=wordMatches(0) && wordMatches(1),suffix=wordMatches(3) && wordMatches(4);
				if(!prefix && !suffix)continue;
				const bool exact=prefix && suffix && wordMatches(2);
				bool neighbor=false;
				for(int sign:{-1,1}) {
					const int nx=x+sign,ny=y+sign*step;if(nx<0 || nx>=64 || ny<0 || ny>59)continue;
					S9X_BUILD_WORK(diagonalTerminalNeighborProbes,1);
					int owned=0;for(int row=0;row<5;row++)if((*diagonalOwned)[(ny+row)*64+nx]==offset)owned++;
					neighbor|=owned>=3;
				}
				if(exact && neighbor)for(int row=0;row<5;row++) {
					auto &t=output[(y+row)*64+x];if(diagnosticMember(t))t.diagnosticWallTemplateOffset=offset;
				}
				// A cardinal wall commonly overwrites the leading end of a
				// reverse-order diagonal. Two surviving ordered cap words plus
				// the three-word proven companion identify that terminal suffix.
				if(neighbor)for(int start:{0,3}) {
					if(start==0?prefix:suffix)for(int row=start;row<start+2;row++) {
						auto &t=output[(y+row)*64+x];if(diagnosticMember(t))t.diagnosticWallTemplateOffset=offset;
					}
				}
			}
		}
		// The final cap pixel column may retain just one word. Require two
		// stepped companions with the SAME emitted row word, at least one
		// companion owned by the original six-word diagonal proof. This is a
		// bounded terminal witness, not hash propagation through nearby art.
		for(int kind=0;kind<24;kind++) {
			const int offset=0x420+kind*10,step=(kind%4==0 || kind%4==3)?-1:1;
			for(int row:{0,4}) {
				const auto *src=context.dungeonTemplateData+offset+row*2;
				const int expected=src[0]|src[1]<<8;
				const auto origins=cornerWords->origins(0,expected,1,1,0,0);
				for(int origin=0;origin<origins.count();++origin) {
					S9X_BUILD_WORK(diagonalCapOrigins,1);
					const int i=origins[origin],x=i%64,y=i/64;
					if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=expected)continue;
					for(int sign:{-1,1}) {
						bool witness=true,original=false;
						for(int n=1;n<=2;n++) {
							const int nx=x+sign*n,ny=y+sign*n*step;if(nx<0 || nx>=64 || ny<0 || ny>=64){witness=false;break;}
							const int j=ny*64+nx;
							if(output[j].diagnosticWallTemplateOffset!=offset ||
								(context.constructedMaps[j*2]|context.constructedMaps[j*2+1]<<8)!=expected)witness=false;
							original|=(*diagonalOwned)[j]==offset;
						}
						if(witness && original && diagnosticMember(output[i]))output[i].diagnosticWallTemplateOffset=offset;
					}
				}
			}
		}
		for(auto &t:output)if(t.diagnosticWallTemplateOffset>=0x420 && t.diagnosticWallTemplateOffset<=0x506) {
			const int kind=(t.diagnosticWallTemplateOffset-0x420)/10;
			// Handler templates mirror the same wall footprint N/W, S/W,
			// N/E, S/E. This axis is placement ownership, not generated height.
			const int axes[]={16,64,32,128};t.diagnosticUphillDirections=axes[kind%4];
		}
		// Effective-geometry preview for high diagonal perimeter handlers. Derive
		// the cross section from BOTH authored cardinal perimeter templates,
		// never from a tile hash, room number, configured rise or nearby floor.
		// Three unit-slope eight-pixel bands must agree in canonical space.
		// The stepped ROM column owns the diagonal coordinate x+y; the fourth
		// band is its clipped cap, not another stair or door opening.
		struct BandClaim { uint16_t writer=0,phase=0,localPhase=0; bool composite=false,conflict=false; };
		auto bands=std::make_unique<std::array<BandClaim,4096>>();
		auto bandWord=[&](int i,int source) {
			const auto *w=context.constructedMaps+2*i,*s=context.dungeonTemplateData+source;
			return w[0]==s[0] && w[1]==s[1];
		};
		auto bandOwner=[&](int cell,int &owner) {
			if(!context.diagonalWriters)return true; // ordered words only in live inputs
			const int observed=(*context.diagonalWriters)[context.placementBackgroundIndex*4096+cell];
			if(!observed || (owner && owner!=observed))return false;
			owner=observed;return true;
		};
		auto bandClaim=[&](int i,int writer,int phase,int localPhase,bool composite) {
			auto &b=(*bands)[i];
			// A complete composed cross section supersedes a short-section
			// hypothesis, never a different composed owner or phase.
			if(b.phase && b.composite && !composite)return;
			const bool conflict=b.phase && b.composite==composite &&
				(b.conflict || b.writer!=writer || b.phase!=phase || b.localPhase!=localPhase);
			b={uint16_t(writer),uint16_t(phase),uint16_t(localPhase),composite,conflict};
		};
		int foot=0;bool footSet=false,section=true,localSection=true;
		// A canonical band can carry its phase intrinsically, or each placed
		// band can carry only local relief. Require one coherent representation
		// across BOTH axes; never mix phases or infer a datum from nearby art.
		int localFoot=0;bool localFootSet=false;
		// Lower two bands on BOTH axes establish the section datum. A top band
		// may be authored as a placement-local0..7 wall ramp (its proved ROM
		// assembly supplies the separate band offset); that must not veto every
		// diagonal when the other four cardinal bands agree exactly.
		for(int axis=0;axis<2;axis++)for(int band=1;band<3;band++) {
			const int off=(axis?0x2c8:0x2e8)+band*2;
			const int word=context.dungeonTemplateData[off]|context.dungeonTemplateData[off+1]<<8;
			const auto id=hashes.find(uint16_t(context.graphicsBase+(word&1023)*32));
			if(id==hashes.end()){section=localSection=false;continue;}
			const auto asset=profile.assets.find(id->second);
			if(asset==profile.assets.end() || !asset->second.hasHeight){section=localSection=false;continue;}
			const auto &h=asset->second.height;
			const int lf=int(h[63]);
			if(!localFootSet){localFoot=lf;localFootSet=true;}else if(localFoot!=lf)localSection=false;
			if(asset->second.tileRole!=RemasterTileRole::Wall)localSection=false;
			for(int y=0;y<8;y++)for(int x=0;x<8;x++)
				if(int(h[y*8+x])!=lf+7-(axis?x:y))localSection=false;
			const int f=int(h[63])-8*(2-band);
			if(!footSet){foot=f;footSet=true;}else if(foot!=f)section=false;
			for(int y=0;y<8;y++)for(int x=0;x<8;x++)
				if(int(h[y*8+x])!=f+8*(2-band)+7-(axis?x:y))section=false;
		}
		if(localSection && localFootSet){section=true;foot=localFoot;footSet=true;}
		for(int axis=0;axis<2;axis++) {
			const int off=axis?0x2c8:0x2e8,word=context.dungeonTemplateData[off]|context.dungeonTemplateData[off+1]<<8;
			const auto id=hashes.find(uint16_t(context.graphicsBase+(word&1023)*32));
			if(id==hashes.end()){section=false;continue;}const auto a=profile.assets.find(id->second);
			if(a==profile.assets.end() || !a->second.hasHeight){section=false;continue;}
			bool absolute=true,local=a->second.tileRole==RemasterTileRole::Wall;
			const int cap=int(a->second.height[0])-foot;
			local &= cap>0 && cap<=7;
			for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
				absolute &= a->second.height[y*8+x]==foot+16+7-(axis?x:y);
				local &= a->second.height[y*8+x]==foot+std::min(cap,7-(axis?x:y));
			}
			if(!absolute && !local)section=false;
		}
		if(section && footSet && foot>=INT16_MIN && foot+24<=INT16_MAX)for(int i=0;i<4096;i++) {
			auto &t=output[i];const int off=t.diagnosticWallTemplateOffset;
			if(off<0x420 || off>0x48e || !t.hasHeight || t.diagnosticAuthoredFloor ||
				(t.surface!=Surface::Unknown && t.surface!=Surface::Wall))continue;
			const int word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
			int row=-1;bool ambiguous=false;
			for(int k=0;k<5;k++)if(word==(context.dungeonTemplateData[off+k*2]|context.dungeonTemplateData[off+k*2+1]<<8)) {
				const int canonical=t.vflip?4-k:k;
				if(row>=0 && row!=canonical)ambiguous=true;row=canonical;
			}
			if(ambiguous || row<0 || row>3)continue; // floor trim is not shell
			// Local-phased cardinal metadata is evidence for attachment, NOT
			// permission to replace authored diagonal relief. Require the exact
			// ordered signed cross-section before activating each surviving part.
			if(localSection) {
				bool authored=true;for(int y=0;y<8;y++)for(int x=0;x<8;x++)
					authored &= t.height[y*8+x]==foot+std::max(0,std::min(24,31-row*8-x-y));
				if(!authored)continue;
			}
			for(int y=0;y<8;y++)for(int x=0;x<8;x++)
				if(!localSection)t.height[y*8+x]=foot+std::max(0,std::min(24,31-row*8-x-y));
			t.surface=Surface::Wall;t.wallTemplateOffset=off;t.diagonalHeightPreview=true;
			t.diagonalAuthoredPreserved=localSection;
			t.diagonalPreviewRow=row;t.diagonalPreviewFoot=foot;
			t.diagonalIntercept=foot+31-row*8;t.diagonalMinimum=foot;t.diagonalMaximum=foot+24;
			t.groundedFloorMask=0; // no authored +Z mask was inferred from preview
		}
		// Require two intact ordered stepped columns for a short-band transfer.
		// Do not promote a partial cap/foot match merely because the legacy
		// preview can render it. Non-geometric trim is outside this proof (the
		// room loader can recolor its palette without replacing the wall face).
		if(section)for(int kind=0;kind<12;kind++) {
			const int off=0x420+kind*10, step=(kind%4==0 || kind%4==3)?-1:1;
			const bool reverse=context.dungeonTemplateData[off+1]&0x80;
			const auto *center=context.dungeonTemplateData+off+4;
			const auto origins=cornerWords->origins(0,center[0]|center[1]<<8,2,5,0,2);
			for(int n=0;n<origins.count();n++) {
				const int i=origins[n],y=i/64;
				if(i<0)continue;
				if(y+step<0 || y+step+4>=64)continue;
				bool exact=true;int owner=0;
				for(int c=0;c<2;c++)for(int r=reverse?1:0;r<(reverse?5:4);r++) {
					const int cell=i+c*(64*step+1)+64*r;
					if(!bandWord(cell,off+2*r) || !bandOwner(cell,owner))exact=false;
				}
				if(!exact)continue;
				for(int c=0;c<2;c++)for(int r=0;r<5;r++) {
					const int row=reverse?4-r:r,cell=i+c*(64*step+1)+64*r;
					if(row<3 && output[cell].diagonalHeightPreview && output[cell].wallTemplateOffset==off)
						bandClaim(cell,owner,8*(3-row),8*(3-row),false);
				}
			}
		}
		// Complementary HIGH/LOW dispatches overwrite each other's trim/foot.
		// Their FINAL seven-word cross section is one face, not two independent
		// four-band caps. Prove two stepped columns before accepting any member;
		// never extend by hash, proximity, or floor flooding. Both independently
		// authored cardinal sections must establish the signed section datum.
		bool lowSection=true,lowFootSet=false;int lowFoot=0;
		for(int axis=0;axis<2;axis++)for(int band=0;band<3;band++) {
			const int off=(axis?0x308:0x330)+band*2;
			const int word=context.dungeonTemplateData[off]|context.dungeonTemplateData[off+1]<<8;
			const auto id=hashes.find(uint16_t(context.graphicsBase+(word&1023)*32));
			if(id==hashes.end()){lowSection=false;continue;}
			const auto asset=profile.assets.find(id->second);
			if(asset==profile.assets.end() || !asset->second.hasHeight){lowSection=false;continue;}
			const auto &h=asset->second.height;const int f=int(h[63])-8*(2-band);
			if(!lowFootSet){lowFoot=f;lowFootSet=true;}else if(lowFoot!=f)lowSection=false;
			for(int y=0;y<8;y++)for(int x=0;x<8;x++)
				if(int(h[y*8+x])!=f+8*(2-band)+7-(axis?x:y))lowSection=false;
		}
		// Cross-section displacement comes from the signed authored datum,
		// not a four-band ceiling. The adapter can supply only actual emitted
		// source slots; the geometry solver itself has no band-count limit.
		const int displacement=foot-lowFoot;
		if(section && footSet && lowSection && lowFootSet && lowFoot>=INT16_MIN && displacement>0 && displacement%8==0 &&
			foot+24<=INT16_MAX) {
			const int shift=displacement/8,extent=4+shift;
			struct Claim { int intercept=0,minimum=0,maximum=0,offset=0;bool set=false,conflict=false; };
			auto claims=std::make_unique<std::array<Claim,4096>>();
			for(int kind=0;kind<12;kind++) {
				const int high=0x420+kind*10,low=high+120,step=(kind%4==0 || kind%4==3)?-1:1;
				const bool reverse=(context.dungeonTemplateData[high+1]&0x80)!=0;
				auto sourceFor=[&](int row){return reverse ? (row<4?low+(row+1)*2:high+(row-shift+1)*2) :
					(row<shift?high+row*2:low+(row-shift)*2);};
				bool unique=true;
				// Do not read an adjacent ROM template as a nonexistent face strip.
				// This is dispatch-footprint admissibility, not a geometry cap.
				for(int row=0;row<extent;row++) {
					const int source=sourceFor(row);
					if(!((source>=high && source<high+10) || (source>=low && source<low+10)))unique=false;
				}
				if(!unique)continue;
				for(int a=0;a<extent;a++)for(int b=0;b<a;b++) {
					const int sa=sourceFor(a),sb=sourceFor(b);
					if((context.dungeonTemplateData[sa]|context.dungeonTemplateData[sa+1]<<8)==
						(context.dungeonTemplateData[sb]|context.dungeonTemplateData[sb+1]<<8))unique=false;
				}
				if(!unique)continue; // repeated slots cannot prove band ownership
				for(int y=1;y<64-extent;y++)for(int x=0;x<63;x++) {
					bool exact=true;
					for(int col=0;exact && col<2;col++)for(int row=0;exact && row<extent;row++) {
						const int source=sourceFor(row);
						const int i=(y+col*step+row)*64+x+col;
						const int word=context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8;
						const auto &t=output[i];
						if((word&0xdfff)!=((context.dungeonTemplateData[source]|context.dungeonTemplateData[source+1]<<8)&0xdfff) ||
							!t.hasHeight || t.diagnosticAuthoredFloor ||
							(t.surface!=Surface::Unknown && t.surface!=Surface::Wall))exact=false;
					}
					if(!exact)continue;
					for(int col=0;col<2;col++)for(int row=0;row<extent;row++) {
						const int i=(y+col*step+row)*64+x+col,b=reverse?extent-1-row:row;
						auto &claim=(*claims)[i];const int intercept=lowFoot+31+displacement-b*8;
						if(claim.set && (claim.intercept!=intercept || claim.minimum!=lowFoot || claim.maximum!=foot+24))claim.conflict=true;
						claim.set=true;claim.intercept=intercept;claim.minimum=lowFoot;claim.maximum=foot+24;
						claim.offset=(reverse?row<4:row>=shift)?low:high;
					}
				}
			}
			// The geometry kernel accepts any evidence-backed extent. This live
			// adapter supplies bounded template witnesses, NOT synthetic extra
			// writers. Corpus final-writer attestation is independently audited.
			std::vector<RemasterDiagonalAssemblyMember> members;
			for(int i=0;i<4096;i++) {
				const auto &claim=(*claims)[i];if(!claim.set || claim.conflict)continue;
				members.push_back({i,claim.intercept,static_cast<uint16_t>(claim.offset),true,true,true,false});
			}
			std::vector<RemasterDiagonalAssemblyGeometry> geometry;
			if(S9xRemasterSolveDiagonalAssembly({lowFoot,foot+24,true,true,true,false},members,geometry))
			for(const auto &g:geometry) {
				auto &t=output[g.cell];t.surface=Surface::Wall;t.wallTemplateOffset=(*claims)[g.cell].offset;
				t.diagonalHeightPreview=true;t.diagonalIntercept=g.intercept;
				t.diagonalAuthoredPreserved=false; // composite source replaces intrinsic samples
				t.diagonalMinimum=g.minimum;t.diagonalMaximum=g.maximum;t.height=g.height;
			}
		}
		// Decorated companion columns can overwrite half a perimeter. The
		// remaining three-word face column is accepted only when both endpoints
		// already carry independent wall role or intact-template ownership.
		for(int kind=0;kind<4;kind++)for(int column=0;column<2;column++) {
			const int offsets[]={0x2e8,0x2f8,0x2c8,0x2d8};const bool vertical=kind<2;
			const int start=(kind&1)?1:0;
			for(int y=0;y<64-(vertical?2:0);y++)for(int x=0;x<64-(vertical?0:2);x++) {
				bool exact=true;
				for(int k=0;exact && k<3;k++) {
					const int i=(y+(vertical?k:0))*64+x+(vertical?0:k);const auto &t=output[i];
					const auto *src=context.dungeonTemplateData+offsets[kind]+(column*4+start+k)*2;
					if((context.constructedMaps[i*2]|context.constructedMaps[i*2+1]<<8)!=(src[0]|src[1]<<8) ||
						!diagnosticMember(t) || (k!=1 && t.surface!=Surface::Wall && !t.diagnosticWallTemplateOffset))exact=false;
				}
				if(exact)for(int k=0;k<3;k++) {
					auto &t=output[(y+(vertical?k:0))*64+x+(vertical?0:k)];
					t.diagnosticWallTemplateOffset=offsets[kind];t.diagnosticUphillDirections=1<<kind;
				}
			}
		}
		auto finishBands=[&] {
		if(std::none_of(output.begin(),output.end(),[](const auto &t){return t.diagonalHeightPreview;}))return;
		struct Section { int origin,step,extent; bool reverse,composite; std::array<int,2> owners; std::array<int,8> words,slots; };
		std::vector<Section> rooted;
		// Use the same rooted interruption proof for short HIGH and composed
		// HIGH/LOW sections. A short section consumes only HIGH dispatch slots;
		// it cannot borrow a LOW owner. The roots include the ordered feet, but
		// only independently selected and claimed face bands can seed transfer.
		for(int kind=0;kind<12;kind++)for(int shift=0;shift<=4;shift++) {
			const bool composite=shift!=0;
			if(!composite && (!section || !context.diagonalWriters || !context.diagonalFinalValueWriters))continue;
			const int high=0x420+kind*10,low=high+120,extent=4+shift,step=(kind%4==0 || kind%4==3)?-1:1;
			const bool reverse=context.dungeonTemplateData[high+1]&0x80;
			auto writerAt=[&](int r){return composite && (reverse?r<4:r>=shift)?low:high;};
			auto rowAt=[&](int r){return !composite?r+int(reverse):reverse?(r<4?r+1:r-shift+1):(r<shift?r:r-shift);};
			std::array<int,8> sources{},slots{};bool unique=true;
			for(int r=0;r<extent;r++) {
				const int k=rowAt(r);if(k<0 || k>=5){unique=false;break;}
				slots[r]=(writerAt(r)==high?1:0)*5+k;
				const auto *w=context.dungeonTemplateData+writerAt(r)+2*k;
				sources[r]=w[0]|w[1]<<8;
				for(int j=0;j<r;j++)if(sources[j]==sources[r])unique=false;
			}
			if(!unique)continue;
			const int anchor=reverse?2:extent-3;
			const auto origins=cornerWords->origins(0,sources[anchor],2,extent,0,anchor);
			for(int n=0;n<origins.count();n++) {
				const int i=origins[n],y=i/64;
				if(i<0 || y+step<0 || y+step+extent>64)continue;
				int owners[2]={};bool exact=true;
				for(int c=0;exact && c<2;c++)for(int r=0;exact && r<extent;r++) {
					const int cell=i+c*(64*step+1)+64*r,phase=8*(reverse?r:extent-1-r);
					const auto &t=output[cell];
					exact=bandWord(cell,writerAt(r)+2*rowAt(r)) && bandOwner(cell,owners[writerAt(r)==high]) && t.hasHeight;
					if(phase)exact &= t.diagonalHeightPreview && t.diagonalMaximum-t.diagonalMinimum==8*(extent-1) &&
						t.diagonalIntercept-t.diagonalMinimum==phase+7;
					else exact &= t.groundedFloorMask || t.diagonalHeightPreview;
				}
				if(!exact || (composite && context.diagonalWriters && owners[0]==owners[1]))continue;
				if(context.diagonalWriters && context.diagonalFinalValueWriters)
					rooted.push_back({i,step,extent,reverse,composite,{owners[0],owners[1]},sources,slots});
				if(!composite)continue; // short roots cannot create new independent claims
				for(int c=0;c<2;c++)for(int r=0;r<extent;r++) {
					const int row=reverse?4-rowAt(r):rowAt(r),owner=owners[writerAt(r)==high];
					if(row<3)bandClaim(i+c*(64*step+1)+64*r,owner,8*(reverse?r:extent-1-r),8*(3-row),true);
				}
			}
		}
		// Do not change the legacy recognition or seam graph. A band pair is
		// published only if the existing selected geometry is exactly the authored
		// source plus the contextual continuation, on all 64 canonical samples.
		// Mixed feet, trim, alternate channels and unmatched artwork stay legacy.
		auto selected=[&](int i,const BandClaim &b) {
			const auto &t=output[i];
			if(b.conflict || !b.phase || !t.diagonalHeightPreview ||
				!t.semanticSoutheastWall || t.groundedFloorMask || t.stairSourceAmbiguous)return false;
			const auto a=profile.assets.find({t.tileHash,1,4});
			if(a==profile.assets.end() || !a->second.hasHeight || a->second.heightSampling!=RemasterHeightSampling::Nearest)return false;
			for(int k=0;k<64;k++)if(int(t.height[k])-b.phase!=int(a->second.height[k])-b.localPhase)return false;
			return true;
		};
		for(int i=0;i<4096;i++)if(selected(i,(*bands)[i]))output[i].diagonalBandPhase=(*bands)[i].phase;
		if(rooted.empty())return;
		// The editor adapter attests per-cell ROM dispatch footprints. No-trace
		// inputs retain the legacy complete-column proofs; matching partial art
		// cannot establish that the same writer survived. This is a publication
		// witness only; never use it to generate previews or join support graphs.
		struct Extension { const Section *section=nullptr; uint16_t witness=0,phase=0; bool conflict=false; };
		auto extensions=std::make_unique<std::array<Extension,4096>>();
		auto wordAt=[&](int cell){return context.constructedMaps[cell*2]|context.constructedMaps[cell*2+1]<<8;};
		const auto *valueWriters=context.diagonalFinalValueWriters->data()+4096*context.placementBackgroundIndex;
		for(const auto &s:rooted)for(int dir:{-1,1}) {
			const int top=s.reverse?s.extent-1:0,up=s.reverse?1:-1;
			bool intactRoot=true;
			for(int c=0;c<2;c++)for(int r=0;r<s.extent;r++)
				intactRoot &= valueWriters[s.origin+c*(64*s.step+1)+64*r]==s.owners[s.slots[r]/5];
			if(!intactRoot)continue;
			int count=s.extent-1; // number of face rows, excluding the mixed foot
			for(int col=dir<0?-1:2;;col+=dir) {
				const int x=s.origin%64+col,y=s.origin/64+col*s.step;
				if(x<0 || x>=64 || y<0 || y+s.extent>64 || y+top+up<0 || y+top+up>=64)break;
				const auto &end=output[(y+top+up)*64+x];
				if(end.semanticSoutheastWall || !end.semanticBoundaryKnown)break;
				const int origin=y*64+x,delta=dir*(64*s.step+1);
				int survived=0;
				for(;survived<count;survived++) {
					const int r=top-survived*up,cell=origin+r*64,witness=cell-delta;
					const auto &t=output[cell],&n=output[witness];
					const int slot=s.slots[r],owner=s.owners[slot/5],phase=8*(s.extent-1-survived);
					const int localPhase=8*(3-(s.reverse?4-slot%5:slot%5));
					int observed=owner;
					if(wordAt(cell)!=s.words[r] || valueWriters[cell]!=owner || !bandOwner(cell,observed) || t.tileHash!=n.tileHash ||
						t.hflip!=n.hflip || t.vflip!=n.vflip || t.opaqueMask!=n.opaqueMask || t.height!=n.height ||
						t.diagonalAuthoredPreserved!=n.diagonalAuthoredPreserved ||
						t.diagonalMinimum!=n.diagonalMinimum || t.diagonalMaximum!=n.diagonalMaximum ||
						t.diagonalIntercept!=n.diagonalIntercept || localPhase<=0 ||
						!selected(cell,{uint16_t(owner),uint16_t(phase),uint16_t(localPhase),s.composite,false}))break;
					if((col==-1 || col==2) && (output[witness].diagonalBandPhase!=phase ||
						(*bands)[witness].composite!=s.composite || (*bands)[witness].writer!=owner))break;
				}
				if(!survived)break;
				// A truncated prefix must end at an explicit different surface,
				// not a stale, competing, missing-channel, or ambiguous face.
				if(survived<s.extent-1 || !s.composite) {
					const int r=top-survived*up,cell=origin+r*64;
					const int interruptedOwner=s.owners[s.slots[r+up]/5];
					int observed=interruptedOwner;
					const bool intactFoot=survived==s.extent-1 && wordAt(cell)==s.words[r] &&
						valueWriters[cell]==interruptedOwner && bandOwner(cell,observed);
					// The complementary dispatch need not reach this column. The
					// overwrite must be later than the adjacent surviving dispatch.
					if(!intactFoot && (output[cell].semanticSoutheastWall || !output[cell].semanticBoundaryKnown ||
						wordAt(cell)==s.words[r] || valueWriters[cell]<=interruptedOwner || valueWriters[cell]==0xffff))break;
				}
				for(int k=0;k<survived;k++) {
					const int cell=origin+(top-k*up)*64,phase=8*(s.extent-1-k);
					if(output[cell].diagonalBandPhase || (*bands)[cell].conflict)continue;
					auto &claim=(*extensions)[cell];
					if(!claim.section)claim={&s,uint16_t(cell-delta+1),uint16_t(phase),false};
					else if(claim.phase!=phase || claim.witness!=cell-delta+1 || claim.section->owners!=s.owners ||
						claim.section->words!=s.words || claim.section->slots!=s.slots || claim.section->step!=s.step ||
						claim.section->composite!=s.composite)claim.conflict=true;
				}
				count=survived; // do not cross a hole along any band
			}
		}
		for(int i=0;i<4096;i++) {
			const auto &claim=(*extensions)[i];
			if(claim.section && !claim.conflict) {
				output[i].diagonalBandPhase=claim.phase;
				output[i].diagonalBandWitness=claim.witness;
			}
		}
		};
	// Subtype0 DC's chest platform emits two wings around a four-cell aisle.
	// Recognize the complete ordered perimeter, not its reusable individual art.
	// Interior floor words may have been overwritten by furniture; they do not
	// contribute to ownership. The variable dimensions are the handler's range.
	if(context.placementBackgroundIndex==1) {
		auto word=[&](int col,int row){const auto *s=context.dungeonTemplateData+0xab4+2*(col*3+row);return int(s[0]|s[1]<<8);};
		for(int y=0;y<58;y++)for(int x=0;x<55;x++) {
			const int first=y*64+x;
			if((context.constructedMaps[first*2]|context.constructedMaps[first*2+1]<<8)!=word(0,0))continue;
		for(int n=1;n<=16 && x+2*n+8<=64;n++)for(int h=5;h<=35 && y+h+2<=64;h+=2) {
			const int width=2*n+8;bool exact=true;std::vector<int> border;
			for(int yy=0;exact && yy<h+2;yy++)for(int xx=0;exact && xx<width;xx++) {
				const int col=xx==0?0:xx<=n?1:xx==n+1?2:xx<=n+5?3:xx==n+6?4:xx<width-1?5:6;
				const int row=yy<h?0:yy==h?1:2;
				if(row==0 && col!=0 && col!=6)continue;
				const int cell=(y+yy)*64+x+xx,w=context.constructedMaps[cell*2]|context.constructedMaps[cell*2+1]<<8;
				if(w!=word(col,row)){exact=false;break;}
				if(col==3 || (row==1 && (col==1 || col==5)))continue;
				const auto &t=output[cell];if(!t.hasHeight || t.diagnosticAuthoredFloor ||
					(t.surface!=Surface::Unknown && t.surface!=Surface::Obstacle)){exact=false;break;}
				border.push_back(cell);
			}
			if(exact)for(int cell:border)output[cell].surface=Surface::Obstacle;
		}
		}
	}
		S9xRemasterSemanticDiagonalExtents(output);
		finishBands();
	} else S9xRemasterSemanticDiagonalExtents(output);
	if(!profile.obstacleGroups.empty()) {
		std::vector<RemasterProfileDiagnostic> errors;
		if(!S9xRemasterValidateObstacleGroups(profile.obstacleGroups,errors))return;
		std::set<RemasterTileContentId> ids;
		for(const auto &g:profile.obstacleGroups)if(!g.spriteAssembly)for(const auto &m:g.members)ids.insert(m.tileId);
		for(auto &t:output)if(ids.count({t.tileHash,1,4})) {
			// A complete ROM footprint remains owned when an authored group names
			// only one animation identity. Complete authored matches below still
			// override it; an unmatched static foot must not erase proven ownership.
			if(t.obstacleAssembly)continue;
			// Explicit footprint semantics win over stale classification, without
			// editing the asset or manufacturing missing local geometry.
			const auto asset=profile.assets.find({t.tileHash,1,4});
			const uint64_t hash=t.tileHash;const bool hf=t.hflip,vf=t.vflip;
			const uint64_t opaque=t.opaqueMask;
			const bool distinct=t.distinctLowerUsage;const uint8_t floorMask=t.floorPlaneMask;
			t=RemasterDungeonFloorContext::Placement{};t.tileHash=hash;t.hflip=hf;t.vflip=vf;
			t.opaqueMask=opaque;
			t.distinctLowerUsage=distinct;t.floorPlaneMask=floorMask;
			t.surface=Surface::Obstacle;t.authoredObstacle=true;
			if(asset!=profile.assets.end() && asset->second.hasHeight){t.hasHeight=true;t.height=asset->second.height;}
		}
		struct Candidate { uint16_t group;uint8_t flip;std::vector<int> cells; };
		std::vector<Candidate> candidates;
		using ClaimMembers=std::vector<std::tuple<int,int,bool>>; // room cell, member Z, contact
		std::set<std::tuple<bool,uint8_t,ClaimMembers>> equivalentClaims;
		auto claims=std::make_unique<std::array<int,4096>>();claims->fill(-1);
		// One-to-many placement index. Seed each complete footprint from its
		// rarest identity, not all room origins or combinations of shared tiles.
		std::map<uint64_t,std::vector<int>> identityCells;
		for(int i=0;i<4096;i++)if(ids.count({output[i].tileHash,1,4}))identityCells[output[i].tileHash].push_back(i);
		for(size_t gi=0;gi<profile.obstacleGroups.size();gi++) {
			const auto &g=profile.obstacleGroups[gi];
			if(g.spriteAssembly)continue;
			const RemasterObstacleMember *anchor=&g.members.front();
			for(const auto &m:g.members)if(identityCells[m.tileId.hash].size()<identityCells[anchor->tileId.hash].size())anchor=&m;
			for(int cell:identityCells[anchor->tileId.hash])for(int flip=0;flip<4;flip++) {
				const int x=cell%64-((flip&1)?-anchor->x:anchor->x),y=cell/64-((flip&2)?-anchor->y:anchor->y);
				if(x<0 || x>=64 || y<0 || y>=64)continue; // retain room-local origin contract
				Candidate candidate{static_cast<uint16_t>(gi+1),static_cast<uint8_t>(flip),{}};bool exact=true;
				for(const auto &m:g.members) {
					const int xx=x+((flip&1)?-m.x:m.x),yy=y+((flip&2)?-m.y:m.y);
					if(xx<0 || xx>=64 || yy<0 || yy>=64){exact=false;break;}
					const int cell=yy*64+xx;const auto &t=output[cell];
					if(t.tileHash!=m.tileId.hash || m.tileId.bitDepth!=4 ||
						t.hflip!=(m.hflip!=bool(flip&1)) || t.vflip!=(m.vflip!=bool(flip&2))) {exact=false;break;}
					candidate.cells.push_back(cell);
				}
				if(!exact)continue;
				// Every member already matches the final room identity and flip.
				// Equivalent transformed examples (including a group's own symmetry)
				// make one physical claim. Keep the first representative for diagnostic
				// group/flip reporting. Movable claims have distinct ownership rules.
				ClaimMembers members;
				members.reserve(candidate.cells.size());
				for(size_t m=0;m<candidate.cells.size();m++)
					members.emplace_back(candidate.cells[m],g.members[m].z,g.members[m].supportContact);
				std::sort(members.begin(),members.end());
				const auto direction=S9xRemasterObstacleSupportDirection(g,flip);
				if(!equivalentClaims.emplace(g.movable,direction,std::move(members)).second)continue;
				const int index=int(candidates.size());
				for(int cell:candidate.cells){auto &claim=(*claims)[cell];claim=claim==-1?index:-2;}
				candidates.push_back(std::move(candidate));
			}
		}
		for(size_t ci=0;ci<candidates.size();ci++) {
			const auto &c=candidates[ci];bool unique=true;
			for(int cell:c.cells)unique &= (*claims)[cell]==int(ci);
			if(!unique) {
				// An explicit ambiguous authored claim vetoes ROM fallback too.
				// Absence of an animation-specific match is different from two
				// competing complete claims with incompatible contact/Z semantics.
				for(int cell:c.cells){auto &t=output[cell];t.surface=Surface::Obstacle;t.authoredObstacle=true;t.authoredObstacleAssembly=0;}
				continue;
			}
			const auto &g=profile.obstacleGroups[c.group-1];
			const uint16_t assembly=*std::min_element(c.cells.begin(),c.cells.end())+1;
			for(size_t m=0;m<c.cells.size();m++) {
				auto &t=output[c.cells[m]];t.surface=Surface::Obstacle;t.authoredObstacle=true;
				t.authoredObstacleAssembly=assembly;t.authoredObstacleGroup=c.group;
				t.authoredObstacleZ=g.members[m].z;t.authoredObstacleContact=g.members[m].supportContact;t.authoredObstacleFlip=c.flip;
				t.authoredObstacleDirection=S9xRemasterObstacleSupportDirection(g,c.flip);
			}
		}
	}
	// Explicit terminal sheet semantics outrank stale generated groups and ROM
	// assembly classification. Never let a user-assigned plateau anchor a wall.
	if(std::any_of(profile.assets.begin(),profile.assets.end(),[](const auto &a){return a.second.tileRole==RemasterTileRole::OutOfBounds;}))for(auto &t:output) {
		auto a=profile.assets.find({t.tileHash,1,4});
		if(a==profile.assets.end() || a->second.tileRole!=RemasterTileRole::OutOfBounds)continue;
		t.surface=Surface::OutOfBounds;t.floorPlaneMask=0;t.structuralFloorPlaneMask=0;
		t.stairSourceAmbiguous |= a->second.tileSemanticContextDependent;
		// Earlier structural recognizers must not turn a stale group/ROM match
		// into generated local relief for an explicit terminal-role usage.
		t.hasHeight=a->second.hasHeight;t.height=a->second.height;
		t.diagonalHeightPreview=t.diagonalAuthoredPreserved=false;
		t.wallTemplateOffset=t.wallStackAssembly=t.doorAssembly=t.doorTemplateOffset=0;
		t.obstacleAssembly=t.authoredObstacleAssembly=0;t.authoredObstacle=false;
		t.groundedFloorMask=0;t.removableSupportPlanes=0;t.diagnosticAuthoredFloor=false;
	}
	// Unsupported MOVABLE claims must not fall back to fixed-obstacle contact
	// heuristics. Nonmovable groups retain their legacy behavior unchanged.
	auto rejectUnprovenMovables=[&] {
		for(auto &t:output)if(t.authoredObstacleGroup && t.authoredObstacleGroup<=profile.obstacleGroups.size() &&
			profile.obstacleGroups[t.authoredObstacleGroup-1].movable && !t.structuralReplacement) {
			t.authoredObstacleAssembly=0;t.obstacleAssembly=0;t.obstacleTemplate=0;t.removableSupportPlanes=0;
		}
	};
	const auto &e=context.replacementEvidence;
	if(!e.available || e.room!=context.roomIndex || !context.verifiedAlttpRom || !context.indoors ||
		context.module!=7 || context.submodule || context.collisionMode || !context.collisionAttributes ||
		!context.dungeonTemplateData){rejectUnprovenMovables();return;}
	struct Replacement {int origin,plane;};
	std::vector<Replacement> replacements;
	auto maps=std::make_unique<std::array<uint8_t,16384>>();
	std::copy_n(context.constructedMaps,16384,maps->begin());
	auto attributes=std::make_unique<std::array<uint8_t,8192>>();
	std::copy_n(context.collisionAttributes,8192,attributes->begin());
	for(size_t slot=0;slot<e.slots.size();slot++) {
		const auto &s=e.slots[slot];
		// BG2 map $2000, BG1 $4000. Encoded bit13 selects both map
		// bank and collision plane for RoomDraw_16x16Single's write.
		if(s.state!=0x1111 || !s.ordinaryPotDeclaration || (s.position&0xc001))continue;
		const int bg=(s.position&0x2000)?0:1,plane=(s.position>>13)&1,origin=(s.position&0x1fff)/2;
		if(bg!=context.placementBackgroundIndex || origin%64>62 || origin/64>62)continue;
		bool unique=true;
		for(size_t j=0;j<e.slots.size();j++)if(j!=slot && (e.slots[j].state || e.slots[j].position)) {
			const int other=e.slots[j].position,cell=(other&0x1fff)/2;
			if((other&0x2000)==(s.position&0x2000) && std::abs(cell%64-origin%64)<2 && std::abs(cell/64-origin/64)<2)unique=false;
		}
		uint8_t secret=0;
		for(const auto &v:e.secrets)if(v.position==s.position)secret=v.value;
		// Switch/segmented-hole effects and moved blocks are unsupported here.
		// Reject before ordinary-floor support, never use their original artwork.
		if(!unique || secret>=0x80 || e.attributes[s.words[3]&1023]!=0)continue;
		const std::array<int,4> cells={origin,origin+64,origin+1,origin+65};
		const auto &first=output[origin];
		if(!first.authoredObstacleAssembly || !first.authoredObstacleGroup ||
			first.authoredObstacleGroup>profile.obstacleGroups.size())continue;
		const auto &g=profile.obstacleGroups[first.authoredObstacleGroup-1];
		if(!g.movable || g.spriteAssembly || g.members.size()!=4)continue;
		for(int i:cells) {
			const auto &t=output[i];
			unique &= t.authoredObstacleAssembly==first.authoredObstacleAssembly && t.authoredObstacleGroup==first.authoredObstacleGroup &&
				context.collisionAttributes[plane*4096+i]==0x70+slot &&
				!(context.collisionAttributes[(1-plane)*4096+i]>=0x70 && context.collisionAttributes[(1-plane)*4096+i]<=0x7f);
		}
		bool pot=false;
		for(int off:{0xe82,0xe92})for(int flip=0;flip<4;flip++) {
			bool exact=true;
			for(int x=0;x<2;x++)for(int y=0;y<2;y++) {
				const int n=off+2*((flip&1?1-x:x)*2+(flip&2?1-y:y)),i=origin+y*64+x;
				const int expected=(context.dungeonTemplateData[n]|context.dungeonTemplateData[n+1]<<8)^(flip<<14);
				exact &= (context.constructedMaps[2*i]|context.constructedMaps[2*i+1]<<8)==expected;
			}
			pot |= exact;
		}
		if(!unique || !pot || s.words!=std::array<uint16_t,4>{0x0d0e,0x0d1e,0x4d0e,0x4d1e})continue;
		for(size_t k=0;k<4;k++){const int i=cells[k];(*maps)[2*i]=s.words[k];(*maps)[2*i+1]=s.words[k]>>8;(*attributes)[plane*4096+i]=e.attributes[s.words[3]&1023];}
		replacements.push_back({origin,plane});
	}
	if(replacements.empty()){rejectUnprovenMovables();return;}
	// A necessary post-recursion predicate uses the DEFAULT authored role, even
	// when a placement context activates alternate relief. Prove only negatives
	// of that exact gate; do not infer a source/height from a hash. Unknown or
	// context/facing/flip height selection still takes the full classifier path.
	bool allIneligible=true;
	for(const auto &r:replacements) {
		bool ineligible=false;
		for(int d:{0,64,1,65}) {
			const int i=r.origin+d,word=(*maps)[2*i]|(*maps)[2*i+1]<<8;
			uint8_t decoded[64];
			for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
				int v=0;for(int b=0;b<4;b++)v|=((context.graphics[uint16_t(context.graphicsBase+(word&1023)*32+b/2*16+y*2+b%2)]>>(7-x))&1)<<b;
				decoded[y*8+x]=v;
			}
			const RemasterTileContentId id={S9xRemasterHashTile(4,decoded),1,4};
			const auto a=profile.assets.find(id);
			ineligible |= a==profile.assets.end() || a->second.tileRole!=RemasterTileRole::Floor || a->second.tileSemanticContextDependent;
		}
		allIneligible &= ineligible;
	}
	if(allIneligible){rejectUnprovenMovables();return;}
	// Classify actual replacement identities/flips/graphics/context in place.
	// Recursive call has no replacement evidence and cannot claim another body.
	auto replacementContext=context;replacementContext.replacementEvidence={};
	replacementContext.constructedMaps=maps->data();replacementContext.collisionAttributes=attributes->data();
	auto structural=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();
	S9xRemasterDungeonPlacements(replacementContext,profile,*structural);
	for(const auto &r:replacements) {
		bool known=true;
		auto sample=[](const auto &t,int x,int y){return t.height[(t.vflip?7-y:y)*8+(t.hflip?7-x:x)];};
		bool datum=false;
		for(int d:{0,64,1,65}) {
			const auto &t=(*structural)[r.origin+d];
			const auto authored=profile.assets.find({t.tileHash,1,4});
			known &= (t.surface==Surface::Floor || t.surface==Surface::Unknown) && t.hasHeight && !t.stairSourceAmbiguous && !t.authoredObstacle &&
				authored!=profile.assets.end() && authored->second.tileRole==RemasterTileRole::Floor && !authored->second.tileSemanticContextDependent &&
				*std::min_element(t.height.begin(),t.height.end())==0 &&
				std::all_of(t.height.begin(),t.height.end(),[](int16_t h){return h>=0 && h<=1;});
			// Relief is not a floor datum. Require exact transformed internal
			// seams and an equal edge to independently authored same-plane floor.
			const int cell=r.origin+d;
			for(int dir=0;dir<4;dir++) {
				const int dx=dir==2?-1:dir==3?1:0,dy=dir==0?-1:dir==1?1:0;
				const int x=cell%64+dx,y=cell/64+dy;if(x<0 || x>=64 || y<0 || y>=64)continue;
				const auto &n=(*structural)[y*64+x];
				bool equal=n.hasHeight;
				for(int k=0;k<8;k++) {
					const int a=sample(t,dx?(dx>0?7:0):k,dy?(dy>0?7:0):k);
					const int b=sample(n,dx?(dx>0?0:7):k,dy?(dy>0?0:7):k);
					equal &= a==b;
				}
				const bool inside=x>=r.origin%64 && x<r.origin%64+2 && y>=r.origin/64 && y<r.origin/64+2;
				if(inside)known &= equal;
				else {
					const auto a=profile.assets.find({n.tileHash,1,4});
					datum |= equal && a!=profile.assets.end() && a->second.tileRole==RemasterTileRole::Floor &&
						!a->second.tileSemanticContextDependent && !n.stairSourceAmbiguous &&
						*std::min_element(n.height.begin(),n.height.end())==0 &&
						std::all_of(n.height.begin(),n.height.end(),[](int16_t h){return h>=0 && h<=1;}) &&
						(*attributes)[r.plane*4096+y*64+x]==0;
				}
			}
		}
		// All-zero legacy underlays already have an intrinsic authored datum;
		// a nonzero relief needs a witnessed exterior edge as well.
		bool zero=true;for(int d:{0,64,1,65})for(auto h:(*structural)[r.origin+d].height)zero &= h==0;
		if(!known || (!zero && !datum))continue;
		for(int d:{0,64,1,65}) {
			auto &t=output[r.origin+d];
			auto floor=(*structural)[r.origin+d];floor.surface=Surface::Floor;
			t.structuralReplacement=std::make_shared<const RemasterDungeonFloorContext::Placement>(floor);
			t.replacementPlaneMask=1<<r.plane;t.replacementAttribute=0;
			t.removableSupportPlanes=1<<r.plane;
		}
	}
	rejectUnprovenMovables();
}

inline RemasterDungeonFloorContext S9xRemasterDungeonBg1Context(const RemasterDungeonFloorContext &bg2,
	std::array<uint8_t,16384> &words, const RemasterDungeonFloorContext::EntrySupport &entry={})
{
	std::copy_n(bg2.constructedMaps+8192,8192,words.begin());
	std::copy_n(bg2.constructedMaps,8192,words.begin()+8192);
	auto bg1=bg2;bg1.constructedMaps=words.data();bg1.placementBackgroundIndex=0;bg1.entrySupport=entry;
	bg1.graphicsBase=bg2.bg1GraphicsBase==0xffff?bg2.graphicsBase:bg2.bg1GraphicsBase;
	bg1.bg1GraphicsBase=bg2.graphicsBase;
	return bg1;
}

inline bool S9xRemasterDungeonImportBg1(RemasterDungeonFloorContext &bg2,const RemasterDungeonFloorContext &bg1,
	const RemasterDungeonHeightMap &lower)
{
	if(lower.crestSupportPaths.empty() && lower.authoredSupportRelations.empty() &&
		lower.authoredWallSupportRelations.empty() && lower.doorwaySupportRelations.empty())return false;
	bg2.supportRelations=&lower.authoredSupportRelations;
	bg2.wallSupportRelations=&lower.authoredWallSupportRelations;
	bg2.peerShellPlacements=bg1.placements;
	bg2.peerShellMap=&lower;
	bg2.doorwaySupportRelations=&lower.doorwaySupportRelations;
	return true;
}

inline bool S9xRemasterSolveIndependentDungeonBg2(const RemasterDungeonFloorContext &bg2,uint8_t rise,
	RemasterDungeonHeightMap &map)
{
	return S9xRemasterBuildDungeonHeightMap(bg2,rise,map) && map.roomIndex==bg2.roomIndex;
}

inline bool S9xRemasterSolveDungeonBg1FromBg2(RemasterDungeonFloorContext &bg1,const RemasterDungeonFloorContext &bg2,
	const RemasterDungeonHeightMap &upper,uint8_t rise,RemasterDungeonHeightMap &lower)
{
	bg1.peerShellPlacements=bg2.placements;
	bg1.peerShellMap=&upper;
	return S9xRemasterBuildDungeonHeightMap(bg1,rise,lower);
}

inline void S9xRemasterReadDungeonPresentationWords(const RemasterDungeonFloorContext &c,uint8_t *words)
{
	if(!c.roomRasterAligned || c.ppuMapSize!=std::array<uint8_t,2>{3,3}) {
		std::copy_n(c.constructedMaps,16384,words);return;
	}
	for(int bg=0;bg<2;++bg)for(int y=0;y<64;++y)for(int x=0;x<64;++x) {
		const unsigned at=(bg?0:8192)+2*(64*y+x);
		const uint16_t word=S9xRemasterDungeonPpuWord(c,bg,x,y);
		words[at]=uint8_t(word);words[at+1]=uint8_t(word>>8);
	}
}

// The map and authored profile are fixed for this specialization. A VRAM
// change is indexed by the exact tile address used by either BG. Only refresh
// those producers if their actual ink and every activated geometry channel
// relevant to classification and face attachment still describe the same
// surface. No solved-state recurrence and no replacement-graphics aliasing.
inline bool S9xRemasterRefreshDungeonInk(RemasterState &s,const RemasterDungeonFloorContext &c, bool &reusableScene)
{
	struct Change { int bg,cell;uint64_t hash; };
	std::vector<Change> changes;
	struct Result {uint64_t oldHash,newHash;bool equivalent;};
	std::map<uint16_t,Result> changed;
	std::array<uint8_t,2048> checked{}; // graphics bases need not be 32-byte aligned; used per BG tile number
	const auto &before=s.dungeonAppearanceGraphics;
	const uint16_t bases[]={c.bg1GraphicsBase==0xffff?c.graphicsBase:c.bg1GraphicsBase,c.graphicsBase};
	const auto exact=[&](uint16_t a){for(unsigned n=0;n<32;++n)if(before[uint16_t(a+n)]!=c.graphics[uint16_t(a+n)])return false;return true;};
	if(c.replacementEvidence.available)for(const auto &slot:c.replacementEvidence.slots)if(slot.state || slot.position)
		for(uint16_t word:slot.words)for(uint16_t base:bases)if(!exact(uint16_t(base+(word&1023)*32)))return false;
	const auto decode=[](const uint8_t *v,uint16_t a,std::array<uint8_t,64> &ink) {
		uint64_t mask=0;
		for(unsigned y=0;y<8;++y)for(unsigned x=0;x<8;++x) {
			uint8_t value=0;for(unsigned p=0;p<4;++p)value|=((v[uint16_t(a+16*(p/2)+y*2+p%2)]>>(7-x))&1)<<p;
			ink[8*y+x]=value;if(value)mask|=UINT64_C(1)<<(8*y+x);
		}
		return mask;
	};
	for(int bg:{0,1}) {
		const auto &tiles=*(bg?s.dungeonRetainedBg2:s.dungeonRetainedBg1);
		for(int cell=0;cell<4096;++cell) {
			const auto *w=c.constructedMaps+(bg?0:8192)+2*cell;
			const unsigned tile=(w[0]|w[1]<<8)&1023,slot=bg*1024+tile;
			const uint16_t a=uint16_t(bases[bg]+tile*32);
			if(!checked[slot]) {
				checked[slot]=exact(a)?1:2;
				if(checked[slot]==2 && !changed.count(a)) {
					std::array<uint8_t,64> oldInk,newInk;
					if(decode(before.data(),a,oldInk)!=decode(c.graphics,a,newInk))return false;
					const auto oldHash=S9xRemasterHashTile(4,oldInk.data()),newHash=S9xRemasterHashTile(4,newInk.data());
					if(oldHash==newHash)return false;
					changed.emplace(a,Result{oldHash,newHash,S9xRemasterDungeonArtworkGeometryEquivalent(s.activeProfile,oldHash,newHash,true)});
				}
			}
			if(checked[slot]!=2)continue;
			const auto &t=tiles[cell];const auto &v=changed.at(a);
			const uint16_t word=w[0]|w[1]<<8;
			if(S9xRemasterRoomOffsetGuardChanges(s.activeProfile,c.roomIndex,bg,cell,v.oldHash,v.newHash,word))return false;
			if(t.tileHash!=v.oldHash || t.structuralReplacement || t.authoredObstacle || t.obstacleAssembly ||
				t.doorAssembly || t.diagonalHeightPreview || t.doorwayColumnContact)return false;
			if(!v.equivalent) {
				// Different local channels can stay occurrence-local for an
				// ordinary supported floor with no structural/assembly role.
				// The broader classifier remains the fallback for walls/doors.
				const auto &m=bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
				if(t.surface!=RemasterDungeonFloorContext::Surface::Floor || m.offsets[cell]==255 ||
					m.fallbackDirections[cell] || S9xRemasterMixedFloorBase(m,cell)!=255 || t.groundedFloorMask ||
					!t.diagnosticAuthoredFloor || t.authoredFloorContextDependent)return false;
				const auto a=s.activeProfile.assets.find({v.oldHash,1,4}),b=s.activeProfile.assets.find({v.newHash,1,4});
				if(a==s.activeProfile.assets.end() || b==s.activeProfile.assets.end())return false;
				const auto &x=a->second,&y=b->second;
				if(x.tileRole!=RemasterTileRole::Floor || y.tileRole!=x.tileRole ||
					x.hasTileSemantics!=y.hasTileSemantics || x.tileSemanticContextDependent!=y.tileSemanticContextDependent ||
					x.geometryByFacing || y.geometryByFacing || x.geometryByFlip || y.geometryByFlip ||
					s.activeProfile.tileContexts.count(a->first) || s.activeProfile.tileContexts.count(b->first))return false;
				for(const auto &g:s.activeProfile.obstacleGroups)for(const auto &k:g.members)if(k.tileId==a->first || k.tileId==b->first)return false;
				for(const auto &g:s.activeProfile.assetGroups) {
					const auto &ids=g.second.tileIds;
					if((std::find(ids.begin(),ids.end(),a->first)!=ids.end())!=(std::find(ids.begin(),ids.end(),b->first)!=ids.end()))return false;
				}
				// Current floor-art relief can be a contact input for an adjacent
				// wall. Fall back if the exact affected neighborhood has one.
				for(int layer:{0,1})for(int yy=std::max(0,cell/64-1);yy<=std::min(63,cell/64+1);++yy)
				for(int xx=std::max(0,cell%64-1);xx<=std::min(63,cell%64+1);++xx) {
					const auto &peer=(*(layer?s.dungeonRetainedBg2:s.dungeonRetainedBg1))[yy*64+xx];
					using Surface=RemasterDungeonFloorContext::Surface;
					if(peer.surface!=Surface::Floor && peer.surface!=Surface::Unknown)return false;
				}
				reusableScene=false;
			}
			changes.push_back({bg,cell,v.newHash});
		}
	}
	for(const auto &u:changes) {
		auto &tiles=*(u.bg?s.dungeonRetainedBg2:s.dungeonRetainedBg1);
		auto &m=u.bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
		tiles[u.cell].tileHash=m.producerHashes[u.cell]=u.hash;
		const auto artwork=s.activeProfile.assets.find({u.hash,1,4});
		tiles[u.cell].diagnosticNormalUphill=artwork==s.activeProfile.assets.end()?0:S9xRemasterDungeonNormalUphill(artwork->second);
		if(!reusableScene) {
			auto &t=tiles[u.cell];
			const auto a=s.activeProfile.assets.find({u.hash,1,4});
			if(t.surface==RemasterDungeonFloorContext::Surface::Floor && a!=s.activeProfile.assets.end()) {
				t.height=a->second.height;t.hasHeight=a->second.hasHeight;
				m.producerZeroFloor[u.cell]=t.hasHeight && std::all_of(t.height.begin(),t.height.end(),[](int16_t h){return h==0;});
			}
		}
		if(auto &scene=s.staticRoomScene;scene && scene->faces.solved)
			scene->faces.solved->placements[u.bg][u.cell].tileHash=u.hash;
	}
	s.dungeonClassifiedChangedCells=changes.size();
	++s.dungeonGeometryReuseCount;
	return true;
}

// Reattach presentation only. No live collision/Link contact can add a landing,
// select a plane, or solve a floor. Complete settled frames have already been
// classified from the uploaded words, including independent opening ownership.
// The shutter midpoint has its own ROM writer; attest ALL its words before
// activating the authored outer ramp, never reinterpret the animated leaf as
// an open frame just because a tile happens to have metadata elsewhere.
inline void S9xRemasterRefreshDungeonDoorRegions(const RemasterDungeonFloorContext &c,
	const std::vector<RemasterDungeonHeightMap::DoorLanding> &landings,
	const RemasterDungeonRoomStructure &structure,RemasterDungeonFloorContext::Placement *tiles,
	const std::array<bool,4096> &unchanged,const std::array<bool,4096> &aliasedInk,
	std::array<RemasterOccurrenceGeometryStatus,4096> &status,RemasterDungeonHeightMap &m)
{
	using Surface=RemasterDungeonFloorContext::Surface;
	using Occurrence=RemasterOccurrenceGeometryStatus;
	if(landings.empty() || !c.verifiedAlttpRom || !c.dungeonTemplateData || c.placementBackgroundIndex>1)return;
	for(auto it=landings.begin();it!=landings.end();) {
		const auto first=it++;
		while(it!=landings.end() && it->assembly==first->assembly)++it;
		const int origin=first->assembly-1,direction=first->direction;
		if(direction>=4 || origin<0)continue;
		const int w=direction<2?4:3,h=direction<2?3:4;
		if(origin%64+w>64 || origin/64+h>64)continue;
		const auto word=[&](int cell){return c.constructedMaps[2*cell]|c.constructedMaps[2*cell+1]<<8;};
		bool changed=false,competing=false,settled=false;
		for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
			const int cell=origin+y*64+x;const auto &t=tiles[cell];
			changed|=!unchanged[cell];
			// A separately proved jamb has only two-word scope; it cannot be
			// promoted to the footprint's complete owner here.
			if(t.doorAssembly) {
				if(t.doorAssembly!=first->assembly || t.doorDirection!=direction || t.splitDoorPart ||
					!S9xRemasterOrdinaryDoorTemplate(t.doorTemplateOffset))competing=true;
				else if(t.surface==Surface::Door || t.closedDoorAssembly)settled=true;
			}
			if(t.doorDirection==0xfe)competing=true;
		}
		if(!changed)continue;
		// Overlapping initial footprints do not provide a unique coordinate
		// owner. This includes two competing axes on different gameplay planes.
		for(const auto &other:landings)if(other.assembly!=first->assembly || other.direction!=first->direction) {
			const int at=other.assembly-1,ow=other.direction<2?4:3,oh=other.direction<2?3:4;
			if(at%64<origin%64+w && origin%64<at%64+ow && at/64<origin/64+h && origin/64<at/64+oh)
				competing=true;
		}
		// OperateShutterDoors sets counter=2 for its midpoint (plus the
		// shutter type's +2). Directional DrawDoor* writes these 12 words on
		// BG2. Match the current PPU, including palette, with only priority
		// excluded from structural identity. The raster still uses exact priority.
		static constexpr uint16_t midpointSources[]={0x3082,0x30e2,0x3142,0x31a2};
		bool midpoint=!settled && !competing && c.placementBackgroundIndex==1;
		const int source=midpointSources[direction];
		// Shutter dispatches do not mirror the writer. The west/east sources
		// already include their native H/V bits and south/east already offset
		// the destination to the three-band bounding box attested at entry.
		for(int x=0;midpoint && x<w;++x)for(int y=0;midpoint && y<h;++y) {
			const auto *p=c.dungeonTemplateData+source+2*(x*h+y);
			midpoint=((word(origin+64*y+x)^(p[0]|p[1]<<8))&0xdfff)==0;
		}
		// Only this coordinate footprint is reconstructed. Erase its old local
		// outputs even if a member's word survived but its owner did not.
		const auto inside=[&](int cell){return cell%64>=origin%64 && cell%64<origin%64+w &&
			cell/64>=origin/64 && cell/64<origin/64+h;};
		m.doorframeAttachments.erase(std::remove_if(m.doorframeAttachments.begin(),m.doorframeAttachments.end(),
			[&](const auto &a){return inside(a.cell);}),m.doorframeAttachments.end());
		for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
			const int cell=origin+64*y+x;auto &t=tiles[cell];
			const bool owned=settled && !competing && t.doorAssembly==first->assembly && t.doorDirection==direction;
			const int band=S9xRemasterDoorBand(cell,origin,direction);
			const bool opening=owned && (t.surface==Surface::Floor || (t.surface==Surface::Unknown && t.diagnosticAuthoredFloor));
			bool frame=owned && (t.surface==Surface::Door || (t.surface==Surface::ClosedDoor && t.closedDoorAssembly));
			const auto &initial=structure.cells[c.placementBackgroundIndex][cell];
			const bool sameCapIdentity=(word(cell)&0xdfff)==(initial.initialWord&0xdfff) && t.tileHash==initial.initialHash;
			const bool capRole=!t.diagnosticAuthoredFloor && (t.surface==Surface::Door || t.surface==Surface::Wall);
			// The midpoint cap also has to survive from the certified assembly;
			// never transfer a cap role to a replacement merely matching a word.
			if(midpoint && band==2 && sameCapIdentity && capRole && t.hasHeight && t.opaqueMask &&
				!t.stairSourceAmbiguous && !aliasedInk[cell] && !t.structuralReplacement && !t.authoredObstacle && !t.obstacleAssembly &&
				!t.diagonalHeightPreview && !m.producerOwnedStair[cell]) {
				// This writer's terminal band is solid cap, not a mixed opening.
				// Only use its own authored ramp; the intermediate interior is
				// not certified by the settled leaf/opening rules.
				t.surface=Surface::Door;t.doorTemplateOffset=source;t.closedDoorAssembly=true;
				t.doorAssembly=first->assembly;t.doorDirection=direction;frame=true;
			}
			if(!frame && !opening && !m.producerOwnedWall[cell] && !m.producerOwnedStair[cell] && t.surface!=Surface::OutOfBounds &&
				(status[cell]!=Occurrence::Inherit || t.surface==Surface::Door || t.surface==Surface::ClosedDoor)) {
				m.offsets[cell]=255;status[cell]=competing?Occurrence::Conflict:Occurrence::Unresolved;
			}
			if(!frame && !opening)continue;
			if(!t.opaqueMask || !t.hasHeight || t.stairSourceAmbiguous || aliasedInk[cell] ||
				t.structuralReplacement || t.authoredObstacle || t.obstacleAssembly || t.diagonalHeightPreview ||
				m.producerOwnedStair[cell]) {
				m.offsets[cell]=255;status[cell]=Occurrence::Unresolved;continue;
			}
			int visibleBase=255;bool conflict=false;
			for(auto landing=first;landing!=it;++landing) {
				if(landing->direction!=direction || landing->base==255 || m.needsDoorPlacementDatum(landing->plane,cell))continue;
				const auto a=opening ? RemasterDungeonHeightMap::DoorframeAttachment{cell,landing->plane,landing->base,
					UINT64_MAX,t.doorTemplateOffset,landing->visible,landing->base} :
					S9xRemasterDoorFrameRegion(cell,landing->plane,landing->base,landing->visible,band,t);
				m.doorframeAttachments.push_back(a);
				if(a.visible) {conflict|=visibleBase!=255 && visibleBase!=a.base;visibleBase=a.base;}
			}
			m.offsets[cell]=conflict?255:visibleBase;
			status[cell]=conflict?Occurrence::Conflict:visibleBase==255?Occurrence::Unresolved:Occurrence::Inherit;
			m.producerOwnedWall[cell]=false;
			m.producerZeroFloor[cell]=opening && !conflict && visibleBase!=255 &&
				std::all_of(t.height.begin(),t.height.end(),[](int16_t h){return h==0;});
		}
	}
}

inline void S9xRemasterRefreshDungeonAppearance(RemasterState &s,const RemasterDungeonFloorContext &c)
{
	using Surface=RemasterDungeonFloorContext::Surface;
	using Status=RemasterDungeonRoomStructure::Status;
	using Occurrence=RemasterOccurrenceGeometryStatus;
	const auto &structure=*s.dungeonStructure;
	auto swapped=std::make_unique<std::array<uint8_t,16384>>();
	std::copy_n(c.constructedMaps+8192,8192,swapped->begin());
	std::copy_n(c.constructedMaps,8192,swapped->begin()+8192);
	for(int bg:{1,0}) {
		auto context=c;context.placementBackgroundIndex=bg;
		if(!bg) {
			context.constructedMaps=swapped->data();
			context.graphicsBase=c.bg1GraphicsBase==0xffff?c.graphicsBase:c.bg1GraphicsBase;
			context.bg1GraphicsBase=c.graphicsBase;
		}
		auto &tiles=bg?s.dungeonRetainedBg2:s.dungeonRetainedBg1;
		S9xRemasterDungeonPlacements(context,s.activeProfile,*tiles);
		auto &m=bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
		m=*s.dungeonInitialAppearance[bg];
		auto status=std::make_shared<std::array<Occurrence,4096>>();
		std::array<bool,4096> unchanged{},aliasedInk{};
		for(int i=0;i<4096;++i) {
			const auto &d=structure.cells[bg][i];const auto &t=(*tiles)[i];
			const auto &old=(*s.dungeonInitialTiles[bg])[i];
			const auto *w=context.constructedMaps+2*i;const uint16_t word=w[0]|w[1]<<8;
			auto graphicsEqual=[&](uint16_t oldWord) {
				const unsigned a=context.graphicsBase+(word&1023)*32,b=structure.graphicsBase[bg]+(oldWord&1023)*32;
				for(unsigned n=0;n<32;++n)if(context.graphics[uint16_t(a+n)]!=structure.initialGraphics[uint16_t(b+n)])return false;
				return true;
			};
			const bool sameHash=d.initialHash==t.tileHash;
			const bool exactInk=sameHash && graphicsEqual(d.initialWord);
			aliasedInk[i]=sameHash && !exactInk;
			// Priority/palette and ink are current. Generated local output only
			// survives when its full classified producer/assembly is unchanged.
			const bool exactLocalFloor=old.surface==Surface::Floor && t.surface==Surface::Floor &&
				!old.authoredObstacle && !t.authoredObstacle && !old.obstacleAssembly && !t.obstacleAssembly &&
				!old.doorAssembly && !t.doorAssembly && !old.diagonalHeightPreview && !t.diagonalHeightPreview &&
				old.hasHeight==t.hasHeight && old.height==t.height && old.groundedFloorMask==t.groundedFloorMask;
			unchanged[i]=exactInk && old.opaqueMask==t.opaqueMask &&
				(d.initialWord&0xc3ff)==(word&0xc3ff) && (t.sameGeometry(old) || exactLocalFloor);
			if(unchanged[i])continue;
			m.producerHashes[i]=t.tileHash;m.producerFlips[i]=t.hflip|(t.vflip<<1);
			m.producerOwnedWall[i]=m.producerOwnedStair[i]=false;
			m.producerObstacle[i]=t.surface==Surface::Obstacle;
			m.producerAuthoredObstacle[i]=m.producerGeneratedObstacle[i]=false;
			m.producerZeroFloor[i]=false;m.fallbackDirections[i]=0;
			for(auto &p:m.mixedFloorBases)p[i]=255;
			const bool floor=t.surface==Surface::Floor || t.diagnosticAuthoredFloor;
			bool underlay=d.underlayPlanes && d.underlaySlot<context.replacementEvidence.slots.size() &&
				context.replacementEvidence.available && d.underlayWord==word && d.underlayHash==t.tileHash && graphicsEqual(d.underlayWord);
			if(underlay) {
				const auto &r=context.replacementEvidence.slots[d.underlaySlot];
				const int origin=(r.position&0x1fff)/2;
				const int x=i%64-origin%64,y=i/64-origin/64;
				underlay=r.ordinaryPotDeclaration && r.state==0x1111 && bool(r.position&0x2000)!=bool(bg) &&
					x>=0 && x<2 && y>=0 && y<2 && r.words[2*x+y]==word;
			}
			int base=255;bool conflict=false;
			if(t.opaqueMask && (!sameHash || exactInk) && (underlay || (floor && d.role==Surface::Floor && !t.authoredObstacle))) {
				const unsigned planes=underlay?d.underlayPlanes:t.structuralFloorPlaneMask;
				for(int p=0;p<2;++p)if(planes&(1<<p)) {
					const auto &a=d.floor[p];
					conflict|=a.status==Status::Conflict;
					if(a.status==Status::UnresolvedRoomDatum){base=255;break;}
					if(a.status==Status::Solved) {conflict|=base!=255 && base!=a.base;base=a.base;}
				}
				m.producerZeroFloor[i]=!conflict && base!=255 && t.hasHeight &&
					std::all_of(t.height.begin(),t.height.end(),[](int16_t h){return h==0;});
			} else if(t.opaqueMask && (!sameHash || exactInk) && t.surface==d.role && t.surface!=Surface::Unknown &&
				!t.stairSourceAmbiguous && !old.authoredObstacle && !t.authoredObstacle &&
				!old.doorAssembly && !t.doorAssembly && !old.diagonalHeightPreview && !t.diagonalHeightPreview &&
				t.wallTemplateOffset==old.wallTemplateOffset && t.wallStackAssembly==old.wallStackAssembly &&
				t.obstacleAssembly==old.obstacleAssembly && (word&0xc3ff)==(d.initialWord&0xc3ff)) {
				base=d.attachment;
			}
			m.offsets[i]=conflict?255:base;
			(*status)[i]=conflict?Occurrence::Conflict:base==255?Occurrence::Unresolved:Occurrence::Inherit;
		}
		const auto stale=[&](const auto &v){return !unchanged[v.cell];};
		m.localHeightPreviews.erase(std::remove_if(m.localHeightPreviews.begin(),m.localHeightPreviews.end(),stale),m.localHeightPreviews.end());
		// The band guard includes palette and priority; the inherited legacy
		// seam datum remains valid when only presentation bits change.
		m.diagonalBands.erase(std::remove_if(m.diagonalBands.begin(),m.diagonalBands.end(),[&](const auto &b){
			const auto *w=context.constructedMaps+2*b.cell;
			return stale(b) || b.word!=(w[0]|w[1]<<8);
		}),m.diagonalBands.end());
		m.doorframeAttachments.erase(std::remove_if(m.doorframeAttachments.begin(),m.doorframeAttachments.end(),stale),m.doorframeAttachments.end());
		S9xRemasterRefreshDungeonDoorRegions(context,structure.doorLandings[bg],structure,tiles->data(),unchanged,aliasedInk,*status,m);
		m.currentOccurrenceStatus=std::move(status);
		if(m.placedFloorSupport) {
			auto support=std::make_shared<RemasterDungeonHeightMap::PlacedFloorSupport>(*m.placedFloorSupport);
			for(int i=0;i<4096;++i)if(!unchanged[i])(*support)[i]={};
			m.placedFloorSupport=std::move(support);
		}
		S9xRemasterApplyRoomOffsets(s.activeProfile,bg,tiles->data(),m,true);
	}
	const RemasterDungeonFloorContext::Placement *tiles[]={s.dungeonRetainedBg1->data(),s.dungeonRetainedBg2->data()};
	const RemasterDungeonHeightMap *maps[]={&s.runtimeDungeonBg1HeightMap,&s.runtimeDungeonHeightMap};
	s.dungeonBoundary=S9xRemasterVisibleFace::roomBoundaryDatum(c.roomIndex,tiles,maps);
}

inline void S9xRemasterObserveTile (const uint8_t *indices, uint8_t bitDepth, uint16_t vramAddress, uint16_t tileWord,
	const uint16_t *cgramPalette = nullptr, bool directColour = false)
{
	RemasterState &state = S9xRemasterState();
	if (state.inventoryActive)
		state.tileCacheVisits++;
	if ((!state.inventoryActive && !S9xRemasterFramePacketActive()) || !state.currentDrawSupported ||
		(state.currentSource != RemasterSourceType::Background && state.currentSource != RemasterSourceType::Object))
		return;

	uint64_t hash = S9xRemasterHashTile(bitDepth, indices);
	state.currentTileHash = hash;
	state.currentTileHashValid = true;
	state.currentTilePixel = 0xff;
	const uint8_t palette = (tileWord >> 10) & 7;
	const uint64_t contextKey = (static_cast<uint64_t>(state.currentSource) << 56) |
		(static_cast<uint64_t>(state.currentSourceIndex) << 48) |
		(static_cast<uint64_t>(palette) << 40) |
		(static_cast<uint64_t>(tileWord & 0x3ff) << 16) | vramAddress;
	auto recordContext = [&] (RemasterState::ObservedTile &observed) {
		RemasterState::ObservedTile::Context &context = observed.contexts[contextKey];
		context.source = state.currentSource;
		context.sourceIndex = state.currentSourceIndex;
		context.tileNumber = tileWord & 0x3ff;
		context.palette = palette;
		context.vramAddress = vramAddress;
		context.observations++;
	};
	RemasterProfileMatch profileMatch;
	if (!state.activeProfile.rules.empty())
	{
		const RemasterState::ProfileMatchKey key = {
			{ hash, 1, bitDepth }, state.currentSource, state.currentSourceIndex, palette
		};
		auto cached = state.profileMatchCache.find(key);
		if (cached == state.profileMatchCache.end())
		{
			RemasterProfileMatchContext context;
			context.tileId = key.tileId;
			context.source = key.source;
			context.sourceIndex = key.sourceIndex;
			context.palette = key.palette;
			cached = state.profileMatchCache.emplace(key,
				S9xRemasterMatchProfile(state.activeProfile, context)).first;
		}
		profileMatch = cached->second;
	}
	if (S9xRemasterFramePacketActive())
	{
		RemasterFrameTileInstance instance;
		instance.tileId = { hash, 1, bitDepth };
		instance.source = state.currentSource;
		instance.sourceIndex = state.currentSourceIndex;
		instance.tileNumber = tileWord & 0x3ff;
		instance.palette = palette;
		instance.ppuPriority = state.currentSource==RemasterSourceType::Background ? (tileWord>>13)&1 : state.currentPpuPriority;
		instance.hFlip = (tileWord & 0x4000) != 0;
		instance.vFlip = (tileWord & 0x8000) != 0;
		instance.vramAddress = vramAddress;
		instance.hasPaletteArtwork = cgramPalette || directColour;
		if (instance.hasPaletteArtwork)
			for (size_t pixel = 0; pixel < 64; pixel++)
				instance.paletteRgb555[pixel] = directColour ? S9xRemasterDirectRgb555(indices[pixel], palette) :
					S9xRemasterPaletteRgb555(cgramPalette[indices[pixel]]);
		instance.matchStatus = profileMatch.status;
		if (profileMatch.rule)
			instance.ruleLine = static_cast<uint32_t>(profileMatch.rule->line);
		if (profileMatch.assetGroup)
			instance.assetGroup = profileMatch.assetGroup->name;
		if (profileMatch.material)
			instance.material = profileMatch.material->name;
		state.tileInstances.push_back(instance);
	}
	auto recordProfileMatch = [&profileMatch] (RemasterState::ObservedTile &observed) {
		if (profileMatch.status == RemasterProfileMatchStatus::Ambiguous)
		{
			observed.ambiguousProfileObservations++;
			observed.conflictingRuleLines.insert(profileMatch.conflictingRuleLines.begin(),
				profileMatch.conflictingRuleLines.end());
			return;
		}
		if (profileMatch.status != RemasterProfileMatchStatus::Matched || !profileMatch.material)
		{
			if (S9xRemasterState().captureHasProfile)
				observed.unmatchedProfileObservations++;
			return;
		}
		std::string group = profileMatch.assetGroup ? profileMatch.assetGroup->name : std::string();
		std::string key = profileMatch.material->name + "\n" + group;
		RemasterState::ObservedTile::ProfileOutcome &outcome = observed.profileOutcomes[key];
		outcome.material = profileMatch.material->name;
		outcome.assetGroup = group;
		outcome.observations++;
	};
	auto found = state.observedTiles.find(hash);
	if (found != state.observedTiles.end())
	{
		if (found->second.bitDepth != bitDepth || !std::equal(indices, indices + 64, found->second.indices))
		{
			state.hashCollisions++;
			return;
		}
		if (state.inventoryActive)
		{
			found->second.observations++;
			found->second.sourceMask |= 1u << static_cast<uint8_t>(state.currentSource);
			recordContext(found->second);
			recordProfileMatch(found->second);
		}
		return;
	}

	RemasterState::ObservedTile observed;
	observed.hash = hash;
	observed.observations = 1;
	observed.sourceMask = 1u << static_cast<uint8_t>(state.currentSource);
	observed.tileNumber = tileWord & 0x3ff;
	observed.vramAddress = vramAddress;
	observed.bitDepth = bitDepth;
	observed.sourceIndex = state.currentSourceIndex;
	observed.palette = palette;
	observed.source = state.currentSource;
	if (state.inventoryActive)
	{
		recordContext(observed);
		recordProfileMatch(observed);
	}
	std::copy(indices, indices + 64, observed.indices);
	state.observedTiles.emplace(hash, observed);
}

inline void S9xRemasterRequestTileInventory (const std::string &path)
{
	RemasterState &state = S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.inventoryMutex);
	state.requestedInventoryPath = path;
}

inline void S9xRemasterRequestFrameCapture (const std::string &path, uint32_t frameCount = 1)
{
	RemasterLiveTrace::request();
	// Explicit launch-time diagnostic mode: reuse the existing capture command
	// without arming animation/packet capture or disturbing an existing request.
	// A missing trace prefix retains the ordinary capture command.
	if (RemasterLiveTrace::configured())
		if (const char *only = std::getenv("S9X_REMASTER_LIVE_TRACE_ONLY"))
			if (std::strcmp(only, "1") == 0) return;
	RemasterState &state = S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.inventoryMutex);
	state.requestedFramePath = path;
	state.requestedFrameCount = std::max<uint32_t>(1, frameCount);
}

inline void S9xRemasterSetLiveFramesEnabled (bool enabled)
{
	S9xRemasterState().requestedLiveFrames.store(enabled, std::memory_order_relaxed);
}

// UI toggles this with the floor/wall overlay; no debug-mode enum coupling.
// Full-room diagnostics are cached with the solve; pixel projection is opt-in.
inline void S9xRemasterSetRoomDiagnosticsEnabled(bool enabled)
{
	S9xRemasterState().requestedRoomDiagnostics.store(enabled,std::memory_order_relaxed);
}

inline const RemasterFrame *S9xRemasterCompletedFrame (void)
{
	const RemasterState &state = S9xRemasterState();
	return state.completedFrameAvailable ? &state.completedFrame : nullptr;
}

inline void S9xRemasterSetProfile (RemasterProfile profile)
{
	RemasterState &state = S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.inventoryMutex);
	state.requestedProfile = std::move(profile);
	state.profilePending = true;
	state.sceneSettingsPending = false;
	state.areaLightsPending = false;
	state.areaSceneSettingsPending = false;
}

inline void S9xRemasterSetAreaSceneSettings(const std::map<std::string, RemasterAreaSceneSettings> &settings)
{
	auto &state = S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.inventoryMutex);
	state.requestedAreaSceneSettings = settings;
	state.areaSceneSettingsPending = true;
}

inline void S9xRemasterSetAreaLights(const std::map<std::string, RemasterDirectionalLight> &lights)
{
	auto &state = S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.inventoryMutex);
	state.requestedAreaLights = lights;
	state.areaLightsPending = true;
}

inline RemasterAreaContext S9xRemasterCurrentArea()
{
	const uint32_t value = S9xRemasterState().currentArea.load();
	return {uint16_t(value), bool(value & 0x10000)};
}

inline bool S9xRemasterRequestRoomHeightReport(RemasterState::RoomHeightReportCallback callback,
	RemasterState::RoomHeightAnnotationRoles roles={})
{
	auto &state=S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.roomHeightReportMutex);
	if(state.requestedRoomHeightReport.complete)return false;
	state.requestedRoomHeightReport={std::move(callback),std::move(roles)};
	state.roomHeightReportPending.store(true);
	return true;
}

// Call on the producer as it exits; a request cannot follow a closed ROM.
inline void S9xRemasterCancelRoomHeightReport()
{
	auto &state=S9xRemasterState();
	RemasterState::RoomHeightReportCallback requested;
	{
		std::lock_guard<std::mutex> lock(state.roomHeightReportMutex);
		requested=std::exchange(state.requestedRoomHeightReport,{}).complete;
		state.roomHeightReportPending.store(false);
	}
	if(requested)requested({},"Emulation stopped before the trace could run.");
	if(auto active=std::exchange(state.activeRoomHeightReport,{}).complete)active({},"Emulation stopped before the trace could finish.");
}

inline void S9xRemasterSetDungeonHeightMaps (std::vector<RemasterDungeonHeightMap> maps)
{
	RemasterState &state = S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.inventoryMutex);
	state.requestedDungeonHeightMaps = std::move(maps);
	state.dungeonHeightMapsPending = true;
}

inline void S9xRemasterSetSceneSettings (const RemasterSceneSettings &settings)
{
	RemasterState &state = S9xRemasterState();
	std::lock_guard<std::mutex> lock(state.inventoryMutex);
	state.requestedSceneSettings = settings;
	state.sceneSettingsPending = true;
}

inline void S9xRemasterClearProfile (void)
{
	S9xRemasterState().currentArea.store(0xffff);
	S9xRemasterSetProfile(RemasterProfile());
	S9xRemasterSetDungeonHeightMaps({});
}

enum RemasterCaptureResult
{
	RemasterCaptureNone = 0,
	RemasterCaptureInventory = 1,
	RemasterCaptureFrame = 2
};

#include "lighting_parallel.h"
inline bool S9xRemasterFinalizeFrame (RemasterFrame &frame, const uint16_t *screen, size_t screenPitch,
	size_t screenWidth, size_t screenHeight)
{
	const RemasterState &state = S9xRemasterState();
	if (!S9xRemasterFramePacketActive() || !screen || !screenWidth || !screenHeight || screenPitch < screenWidth ||
		screenWidth > state.capturePitch || screenWidth > UINT32_MAX || screenHeight > UINT32_MAX ||
		screenHeight > SIZE_MAX / screenPitch)
		return false;

	const size_t lastSourceOffset = (screenHeight - 1) * screenPitch + screenWidth - 1;
	if (lastSourceOffset >= state.mainOwners.size() || lastSourceOffset >= state.subOwners.size() ||
		lastSourceOffset >= state.mainInstanceIds.size() || lastSourceOffset >= state.subInstanceIds.size() ||
		lastSourceOffset >= state.mainTilePixels.size() || lastSourceOffset >= state.subTilePixels.size())
		return false;

	RemasterFrame result;
	// The caller owns these buffers exclusively. Reuse capacity without retaining
	// any previous frame's values or optional metadata.
	result.originalRgb555.swap(frame.originalRgb555);
	result.mainPixels.swap(frame.mainPixels); result.subPixels.swap(frame.subPixels);
	result.scenePixels.swap(frame.scenePixels); result.sceneRgb555.swap(frame.sceneRgb555);
	result.observedBgPixels.swap(frame.observedBgPixels); result.observedBgDepth.swap(frame.observedBgDepth);
	result.tileInstances.swap(frame.tileInstances);
	result.originalRgb555.clear();result.mainPixels.clear();result.subPixels.clear();
	result.scenePixels.clear();result.sceneRgb555.clear();result.tileInstances.clear();
	for(unsigned n=0;n<4;n++){result.observedBgPixels[n].clear();result.observedBgDepth[n].clear();}
	result.width = static_cast<uint32_t>(screenWidth);
	result.height = static_cast<uint32_t>(screenHeight);
	result.profileRomSha256 = state.activeProfile.romSha256;
	result.lightingCoordinateScale = state.activeProfile.lightingCoordinateScale;
	result.cameraDirection = state.activeProfile.cameraDirection;
	result.indirectBounceCount = state.activeProfile.indirectBounceCount;
	result.indirectRoughness = state.activeProfile.indirectRoughness;
	result.reflectanceBoost = state.activeProfile.reflectanceBoost;
	result.originalSceneContribution = state.activeProfile.originalSceneContribution;
	result.heightPreviewMultiplier = state.activeProfile.heightPreviewMultiplier;
	result.samplesPerFrame = state.activeProfile.samplesPerFrame;
	result.representativeEmitters = state.activeProfile.representativeEmitters;
	result.hybridDirect = state.activeProfile.hybridDirect;
	result.offscreenRepresentativeEmitters = state.activeProfile.offscreenRepresentativeEmitters < 0 ?
		1 : state.activeProfile.offscreenRepresentativeEmitters;
	result.legacySampleAccumulation = state.activeProfile.legacySampleAccumulation;
	const size_t pixelCount = screenWidth * screenHeight;
	RemasterLightingTrace::Scope pixelsTimer(RemasterLightingTrace::current(),RemasterLightingTrace::FinalizePixels);
	RemasterLightingTrace::traffic(RemasterLightingTrace::FinalizePixels,pixelCount*(sizeof(uint16_t)+2*(sizeof(uint32_t)*2+sizeof(uint8_t))),
		pixelCount*(sizeof(uint16_t)+2*sizeof(RemasterFramePixel)));
	result.originalRgb555.resize(pixelCount);
	result.mainPixels.resize(pixelCount);
	result.subPixels.resize(pixelCount);
	for(unsigned n=0;n<4;n++) {
		if(!state.observedBgPixels[n].empty())result.observedBgPixels[n].resize(std::min(pixelCount,
			(state.observedBgPixels[n].size()/screenPitch)*screenWidth+std::min(screenWidth,state.observedBgPixels[n].size()%screenPitch)));
		if(!state.observedBgDepth[n].empty())result.observedBgDepth[n].resize(result.observedBgPixels[n].size());
		RemasterLightingTrace::traffic(RemasterLightingTrace::FinalizePixels,
			result.observedBgPixels[n].size()*sizeof(RemasterFramePixel)+result.observedBgDepth[n].size()*sizeof(uint8_t),
			result.observedBgPixels[n].size()*sizeof(RemasterFramePixel)+result.observedBgDepth[n].size()*sizeof(uint8_t));
	}
	if(!state.sceneRgb.empty()){result.scenePixels.resize(pixelCount);result.sceneRgb555.resize(pixelCount);}
	const size_t workers=std::getenv("S9X_REMASTER_DISABLE_STATIC_CPU_CACHE")?1:8;
	auto publishRows=[&](size_t worker) {
	for (size_t y = worker; y < screenHeight; y+=workers)
	{
		for (size_t x = 0; x < screenWidth; x++)
		{
			const size_t sourceOffset = y * screenPitch + x;
			const size_t targetOffset = y * screenWidth + x;
			result.originalRgb555[targetOffset]=screen[sourceOffset];
			RemasterFramePixel mainPixel;
			mainPixel.owner = state.mainOwners[sourceOffset];
			mainPixel.instanceId = state.mainInstanceIds[sourceOffset];
			mainPixel.tilePixel = state.mainTilePixels[sourceOffset];
			result.mainPixels[targetOffset]=mainPixel;
			RemasterFramePixel subPixel;
			subPixel.owner = state.subOwners[sourceOffset];
			subPixel.instanceId = state.subInstanceIds[sourceOffset];
			subPixel.tilePixel = state.subTilePixels[sourceOffset];
			result.subPixels[targetOffset]=subPixel;
			for(unsigned n=0;n<4;n++)if(sourceOffset<state.observedBgPixels[n].size()) {
				result.observedBgPixels[n][targetOffset]=state.observedBgPixels[n][sourceOffset];
				result.observedBgDepth[n][targetOffset]=state.observedBgDepth[n][sourceOffset];
			}
			if (!state.sceneRgb.empty())
			{
				// Ordinary world geometry must not replace stock color math/artwork.
				result.sceneRgb555[targetOffset]=state.sceneGeometryOnly ? result.originalRgb555[targetOffset] : state.sceneRgb[sourceOffset];
				result.scenePixels[targetOffset]=state.scenePixels[sourceOffset];
			}
		}
	}
	};
	S9xRemasterLightingParallel(workers,publishRows);
	pixelsTimer.stop();
	RemasterLightingTrace::Scope metadataTimer(RemasterLightingTrace::current(),RemasterLightingTrace::FinalizeMetadata);
	for (const auto &entry : state.observedTiles)
	{
		RemasterFrameAsset asset;
		asset.tileId = { entry.second.hash, 1, entry.second.bitDepth };
		std::copy(entry.second.indices, entry.second.indices + 64, asset.indices);
		result.assets.push_back(asset);
	}
	result.tileInstances = state.tileInstances;
	// Keep one complete canonical artwork reference per identity for animation
	// browsing; the selected occurrence can still use its own exact palette.
	std::set<RemasterTileContentId> paletteTiles;
	for (const auto &instance : result.tileInstances)
		if (instance.hasPaletteArtwork && paletteTiles.insert(instance.tileId).second)
		{
			RemasterFrameArtworkColors colors;
			colors.tileId = instance.tileId;
			colors.rgb555 = instance.paletteRgb555;
			auto asset = state.observedTiles.find(instance.tileId.hash);
			if (asset != state.observedTiles.end())
				for (size_t pixel = 0; pixel < 64; pixel++)
					if (asset->second.indices[pixel]) colors.visiblePixels |= UINT64_C(1) << pixel;
			result.paletteArtworkColors.push_back(colors);
		}
	// Partial enable/unsupported spans must never publish a stale scene.
	if (std::any_of(result.scenePixels.begin(), result.scenePixels.end(),
		[] (const RemasterFramePixel &p) { return p.owner == REMASTER_OWNER_UNSUPPORTED; }))
	{
		result.scenePixels.clear(); result.sceneRgb555.clear();
	}
	S9xRemasterApplyProfileToFrame(state.activeProfile, result);
	if (!result.scenePixels.empty() && result.profileRomSha256.empty())
		result.profileRomSha256 = "66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	// Rule matching need not assign an instance group for authored asset-group
	// semantics to be active. Use canonical group membership, as classification
	// does; never infer physical stairs from their special collision attributes.
	std::set<RemasterTileContentId> authoredSceneStairs;
	for(const char *name:{"stair_treads","stair_rails"}) {
		const auto group=state.activeProfile.assetGroups.find(name);
		if(group!=state.activeProfile.assetGroups.end())authoredSceneStairs.insert(group->second.tileIds.begin(),group->second.tileIds.end());
	}
	S9xRemasterRestoreSceneSubscreenWalls(result,&authoredSceneStairs);
	struct ArtworkAccumulator
	{
		std::array<uint32_t, 64> red = {};
		std::array<uint32_t, 64> green = {};
		std::array<uint32_t, 64> blue = {};
		std::array<uint32_t, 64> count = {};
	};
	std::map<RemasterTileContentId, ArtworkAccumulator> artwork;
	if (state.frameCaptureActive)
	{
		for (size_t offset = 0; offset < result.mainPixels.size(); offset++)
		{
			const RemasterFramePixel &pixel = result.mainPixels[offset];
			if (!pixel.instanceId || pixel.instanceId > result.tileInstances.size() || pixel.tilePixel >= 64)
				continue;
			ArtworkAccumulator &samples = artwork[result.tileInstances[pixel.instanceId - 1].tileId];
			const uint16_t color = result.originalRgb555[offset];
			samples.red[pixel.tilePixel] += (color >> 10) & 31;
			samples.green[pixel.tilePixel] += (color >> 5) & 31;
			samples.blue[pixel.tilePixel] += color & 31;
			samples.count[pixel.tilePixel]++;
		}
		for (const auto &entry : artwork)
		{
			RemasterFrameArtworkColors colors;
			colors.tileId = entry.first;
			for (size_t pixel = 0; pixel < 64; pixel++)
			{
				const uint32_t count = entry.second.count[pixel];
				if (!count)
					continue;
				colors.rgb555[pixel] = static_cast<uint16_t>(((entry.second.red[pixel] / count) << 10) |
					((entry.second.green[pixel] / count) << 5) | (entry.second.blue[pixel] / count));
				colors.visiblePixels |= UINT64_C(1) << pixel;
			}
			result.artworkColors.push_back(colors);
		}
	}
	frame = std::move(result);
	return true;
}

// SinglePot writes an exact light/dark 2x2 template and an indexed collision
// footprint. This proves a physical occurrence, NOT a hash role or floor datum.
// Same-value write history is unavailable: final identity is the explicit limit.
inline size_t S9xRemasterRestoreSceneDungeonPots(RemasterFrame &frame,
	const RemasterDungeonFloorContext &c)
{
	if(!c.verifiedAlttpRom || !c.indoors || !c.constructedMaps || !c.collisionAttributes ||
		!c.dungeonTemplateData || !c.graphics || c.submodule ||
		frame.profileRomSha256!="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb" ||
		frame.scenePixels.size()!=frame.mainPixels.size() || frame.subPixels.size()!=frame.mainPixels.size() ||
		frame.sceneRgb555.size()!=frame.mainPixels.size() || !frame.width)return 0;
	using Claim=std::pair<int,int>; // origin, independent plane (exact H symmetry is the same footprint)
	std::map<int,std::set<Claim>> claims;
	for(int off:{0xe82,0xe92})for(int flip=0;flip<4;flip++)for(int y=0;y<63;y++)for(int x=0;x<63;x++) {
		bool exact=true;
		for(int xx=0;exact && xx<2;xx++)for(int yy=0;exact && yy<2;yy++) {
			int sx=flip&1?1-xx:xx,sy=flip&2?1-yy:yy,n=off+2*(sx*2+sy),i=(y+yy)*64+x+xx;
			int expected=(c.dungeonTemplateData[n]|c.dungeonTemplateData[n+1]<<8)^(flip<<14);
			exact=(c.constructedMaps[8192+2*i]|c.constructedMaps[8193+2*i]<<8)==expected;
		}if(!exact)continue;
		int plane=-1;bool ambiguous=false;
		for(int p=0;p<2;p++) {
			int attr=c.collisionAttributes[p*4096+y*64+x];bool indexed=attr>=0x70 && attr<=0x7f;
			for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++)indexed &= c.collisionAttributes[p*4096+(y+yy)*64+x+xx]==attr;
			if(indexed){if(plane>=0)ambiguous=true;plane=p;}
		}if(plane<0 || ambiguous)continue;
		for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++)claims[(y+yy)*64+x+xx].insert({y*64+x,plane});
	}
	auto backdrop=[](const RemasterFramePixel &p){return !p.instanceId && RemasterSourceType(p.owner>>24)==RemasterSourceType::Backdrop;};
	size_t restored=0;
	for(size_t k=0;k<frame.mainPixels.size();k++) {
		const auto &main=frame.mainPixels[k];
		const bool presentation=RemasterSourceType(main.owner>>24)==RemasterSourceType::Background && ((main.owner>>16)&255)==2;
		if((!backdrop(main) && !presentation) || !backdrop(frame.scenePixels[k]))continue;
		const auto &pixel=frame.subPixels[k];if(!pixel.instanceId || pixel.instanceId>frame.tileInstances.size() || pixel.tilePixel>=64 ||
			RemasterSourceType(pixel.owner>>24)!=RemasterSourceType::Background || ((pixel.owner>>16)&255)!=0)continue;
		const int x=(c.backgroundScrollX+k%frame.width)&511,y=(c.backgroundScrollY+k/frame.width)&511,i=y/8*64+x/8;
		auto found=claims.find(i);if(found==claims.end() || found->second.size()!=1)continue;
		const auto [origin,plane]=*found->second.begin();bool unique=true;
		for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++)unique &= claims[origin+yy*64+xx]==found->second;
		if(!unique)continue;
		const auto &inst=frame.tileInstances[pixel.instanceId-1];const int word=c.constructedMaps[8192+2*i]|c.constructedMaps[8193+2*i]<<8;
		if(inst.source!=RemasterSourceType::Background || inst.sourceIndex!=0 || !inst.hasPaletteArtwork ||
			S9xRemasterInstanceGeometryUnresolved(inst) || inst.hFlip!=bool(word&0x4000) || inst.vFlip!=bool(word&0x8000) ||
			pixel.tilePixel!=(word&0x8000?7-y%8:y%8)*8+(word&0x4000?7-x%8:x%8))continue;
		uint8_t decoded[64];const int base=c.bg1GraphicsBase==0xffff?c.graphicsBase:c.bg1GraphicsBase;
		for(int py=0;py<8;py++)for(int px=0;px<8;px++){int v=0;for(int b=0;b<4;b++)v|=((c.graphics[uint16_t(base+(word&1023)*32+b/2*16+py*2+b%2)]>>(7-px))&1)<<b;decoded[py*8+px]=v;}
		if(inst.tileId.hash!=S9xRemasterHashTile(4,decoded))continue;
		const auto *md=S9xRemasterFrameMetadataForTile(frame,inst.tileId);if(!md)continue;
		const auto g=S9xRemasterResolveFrameGeometry(*md,frame,pixel.instanceId-1);
		// Exact ROM occurrence ownership above is independent of channel authoring.
		// A missing normal must not discard authored height (including local zero),
		// and absent channels stay absent in the selected donor metadata.
		if(!(g.hasHeight || g.hasNormals || g.hasOcclusion || g.hasEmission || g.hasMaterialSelectors || g.hasDoorframeMask) ||
			(g.tileRole!=RemasterTileRole::Unknown && g.tileRole!=RemasterTileRole::Obstacle))continue;
		frame.scenePixels[k]=pixel;frame.sceneRgb555[k]=inst.paletteRgb555[pixel.tilePixel];restored++;
	}
	return restored;
}

// Capture eligibility only; deliberately independent of geometry/emitter lifecycle.
inline bool S9xRemasterDungeonScrollCaptureEligible(const RemasterDungeonFloorContext &c)
{
	return c.verifiedAlttpRom && c.indoors && c.module==7 && (c.submodule==1 || c.submodule==2);
}

inline uint8_t S9xRemasterEndFrame (const uint16_t *screen = nullptr, size_t screenPitch = 0,
	size_t screenWidth = 0, size_t screenHeight = 0, RemasterFrame *completedFrame = nullptr,
	const RemasterDungeonFloorContext *dungeonFloor = nullptr,
	const RemasterHeldLampState *heldLamp = nullptr, const RemasterAreaContext *area = nullptr,
	uint32_t emulatedFrame = 0, const RemasterOverworldCapture *overworldCapture = nullptr,
	const std::array<int,4> *contextScrollX = nullptr, const std::array<int,4> *contextScrollY = nullptr,
	const std::array<int,4> *recordingScrollX = nullptr, const std::array<int,4> *recordingScrollY = nullptr,
	const std::array<int,4> *worldLineX = nullptr, const std::array<int,4> *worldLineY = nullptr, size_t worldLineCount = 0,
	const std::array<int,4> *roomComposition = nullptr, bool dungeonWallOrderAligned = true,
	int8_t dungeonWallSplitMain = -1,
	const RemasterDungeonDepartureInventory *sourceInventory=nullptr)
{
	RemasterLightingTrace::Frame lightingTrace=RemasterLiveTrace::refreshFrame();
	if (RemasterLightingTrace::legacyEnabled() && !lightingTrace.id) {
		lightingTrace.id=RemasterLightingTrace::nextId(); lightingTrace.begin=RemasterLightingTrace::now();
	}
	// Cache lifecycle metadata must remain valid even when profiling is disabled.
	{
		if(dungeonFloor) { lightingTrace.room=dungeonFloor->roomIndex; lightingTrace.plane=dungeonFloor->linkPlane;
			lightingTrace.submodule=dungeonFloor->submodule; lightingTrace.collision=dungeonFloor->collisionMode;
			lightingTrace.scrollX=dungeonFloor->backgroundScrollX; lightingTrace.scrollY=dungeonFloor->backgroundScrollY; }
	}
	RemasterLightingTrace::Scope lightingTimer(&lightingTrace,RemasterLightingTrace::EndFrame);
	RemasterState &state = S9xRemasterState();
	lightingTrace.epochBefore=state.runtimeDungeonHeightEpoch;
	const auto traceRestores=state.dungeonArtworkStateHits, traceReuses=state.dungeonGeometryReuseCount;
	if(lightingTrace.id)lightingTrace.producerFlags=(state.dungeonGeometryProfileDirty?1u:0u)|(!state.runtimeDungeonHeightValid?2u:0u);
	state.currentArea.store(area ? uint32_t(area->id) | (uint32_t(area->romDark) << 16) : 0xffff);
	uint8_t result = RemasterCaptureNone;
	if (completedFrame)
		*completedFrame = RemasterFrame();
	if (state.inventoryActive)
	{
		for (size_t y = 0; y < state.captureHeight; y++)
		{
			for (size_t x = 0; x < state.captureWidth; x++)
			{
				const size_t offset = y * state.capturePitch + x;
				if (offset >= state.mainTileHashes.size() || !state.mainTileHashes[offset])
					continue;
				auto found = state.observedTiles.find(state.mainTileHashes[offset]);
				if (found == state.observedTiles.end())
					continue;
				RemasterState::ObservedTile &tile = found->second;
				const uint16_t cellX = static_cast<uint16_t>(x / 8);
				const uint16_t cellY = static_cast<uint16_t>(y / 8);
				RemasterState::ObservedTile::VisibleCell &cell = tile.visibleCells[
					(static_cast<uint32_t>(cellY) << 16) | cellX];
				cell.x = cellX;
				cell.y = cellY;
				cell.pixels++;
				if (!tile.visiblePixels)
				{
					tile.visibleMinX = tile.visibleMaxX = static_cast<uint16_t>(x);
					tile.visibleMinY = tile.visibleMaxY = static_cast<uint16_t>(y);
				}
				else
				{
					tile.visibleMinX = std::min(tile.visibleMinX, static_cast<uint16_t>(x));
					tile.visibleMinY = std::min(tile.visibleMinY, static_cast<uint16_t>(y));
					tile.visibleMaxX = std::max(tile.visibleMaxX, static_cast<uint16_t>(x));
					tile.visibleMaxY = std::max(tile.visibleMaxY, static_cast<uint16_t>(y));
				}
				tile.visiblePixels++;
			}
		}

		const std::string temporaryPath = state.activeInventoryPath + ".tmp";
		std::ofstream output(temporaryPath, std::ios::out | std::ios::trunc);
		if (output)
		{

	output << "{\n  \"schema_version\": 1,\n  \"hash_version\": 1,\n"
		<< "  \"hash_algorithm\": \"fnv1a64\",\n  \"hash_collisions\": " << state.hashCollisions
		<< ",\n  \"draw_contexts\": " << state.drawContexts
		<< ",\n  \"tile_cache_visits\": " << state.tileCacheVisits
		<< ",\n  \"profile_loaded\": " << (state.captureHasProfile ? "true" : "false")
		<< ",\n  \"assets\": [\n";
	bool firstAsset = true;
	for (const auto &entry : state.observedTiles)
	{
		const RemasterState::ObservedTile &tile = entry.second;
		if (!firstAsset)
			output << ",\n";
		firstAsset = false;
		output << "    {\n      \"id\": \"v1:" << static_cast<unsigned>(tile.bitDepth) << "bpp:"
			<< std::hex << std::setfill('0') << std::setw(16) << tile.hash << std::dec << "\",\n"
			<< "      \"observations\": " << tile.observations << ",\n"
			<< "      \"source_mask\": " << tile.sourceMask << ",\n"
			<< "      \"example\": { \"source\": \""
			<< (tile.source == RemasterSourceType::Background ? "background" : "object")
			<< "\", \"source_index\": " << static_cast<unsigned>(tile.sourceIndex)
			<< ", \"tile_number\": " << tile.tileNumber
			<< ", \"palette\": " << static_cast<unsigned>(tile.palette)
			<< ", \"vram_address\": " << tile.vramAddress << " },\n"
			<< "      \"contexts\": [";
		bool firstContext = true;
		for (const auto &contextEntry : tile.contexts)
		{
			const RemasterState::ObservedTile::Context &context = contextEntry.second;
			if (!firstContext)
				output << ", ";
			firstContext = false;
			output << "{ \"source\": \""
				<< (context.source == RemasterSourceType::Background ? "background" : "object")
				<< "\", \"source_index\": " << static_cast<unsigned>(context.sourceIndex)
				<< ", \"tile_number\": " << context.tileNumber
				<< ", \"palette\": " << static_cast<unsigned>(context.palette)
				<< ", \"vram_address\": " << context.vramAddress
				<< ", \"observations\": " << context.observations << " }";
		}
		output << "],\n"
			<< "      \"visible_pixels\": " << tile.visiblePixels << ",\n"
			<< "      \"visible_bounds\": ";
		if (tile.visiblePixels)
			output << "{ \"min_x\": " << tile.visibleMinX << ", \"min_y\": " << tile.visibleMinY
				<< ", \"max_x\": " << tile.visibleMaxX << ", \"max_y\": " << tile.visibleMaxY << " }";
		else
			output << "null";
		output << ",\n"
			<< "      \"visible_cells\": [";
		bool firstCell = true;
		for (const auto &cellEntry : tile.visibleCells)
		{
			const RemasterState::ObservedTile::VisibleCell &cell = cellEntry.second;
			if (!firstCell)
				output << ", ";
			firstCell = false;
			output << "{ \"x\": " << cell.x << ", \"y\": " << cell.y
				<< ", \"pixels\": " << cell.pixels << " }";
		}
		output << "],\n"
			<< "      \"profile_matches\": [";
		bool firstMatch = true;
		for (const auto &matchEntry : tile.profileOutcomes)
		{
			const RemasterState::ObservedTile::ProfileOutcome &match = matchEntry.second;
			if (!firstMatch)
				output << ", ";
			firstMatch = false;
			output << "{ \"material\": \"" << match.material << "\"";
			if (!match.assetGroup.empty())
				output << ", \"asset_group\": \"" << match.assetGroup << "\"";
			output << ", \"observations\": " << match.observations << " }";
		}
		output << "],\n"
			<< "      \"profile_unmatched_observations\": " << tile.unmatchedProfileObservations << ",\n"
			<< "      \"profile_ambiguous_observations\": " << tile.ambiguousProfileObservations << ",\n"
			<< "      \"profile_conflicting_rule_lines\": [";
		bool firstLine = true;
		for (size_t line : tile.conflictingRuleLines)
		{
			if (!firstLine)
				output << ", ";
			firstLine = false;
			output << line;
		}
		output << "],\n"
			<< "      \"indices\": [\n";
		for (size_t y = 0; y < 8; y++)
		{
			output << "        [";
			for (size_t x = 0; x < 8; x++)
			{
				if (x)
					output << ", ";
				output << static_cast<unsigned>(tile.indices[y * 8 + x]);
			}
			output << "]" << (y == 7 ? "\n" : ",\n");
		}
		output << "      ]\n    }";
	}
	output << "\n  ]\n}\n";
			output.close();
			const bool wroteOutput = output.good() && std::rename(temporaryPath.c_str(), state.activeInventoryPath.c_str()) == 0;
			if (wroteOutput)
				result |= RemasterCaptureInventory;
			else
				std::remove(temporaryPath.c_str());
		}
		state.inventoryActive = false;
	}

	auto roomHeightRequest=std::exchange(state.activeRoomHeightReport,{});
	const auto &roomHeightReport=roomHeightRequest.complete;
	const char *roomHeightError="No complete rendered frame was available.";
	std::string roomHeightJson;
	std::unique_ptr<RemasterRoomHeightTrace::Trace> roomTrace;
	RemasterRoomHeightTrace::Scope roomTraceScope(nullptr);
	bool roomTraceSolved=false,roomTraceReviewMap=false;
	const bool fullGeometry = roomHeightReport || completedFrame || state.frameCaptureActive ||
		state.requestedLiveFrames.load(std::memory_order_relaxed) ||
		state.requestedFullGeometry.load(std::memory_order_relaxed) ||
		state.requestedRoomDiagnostics.load(std::memory_order_relaxed) ||
		RemasterRecording::Global().Accepting();
	RemasterFrame frame;
	if(state.liveFramesActive)frame=std::move(state.completedFrame);
	RemasterLightingTrace::Scope finalizeTimer(&lightingTrace,RemasterLightingTrace::Finalize);
	const bool frameFinalized = S9xRemasterFinalizeFrame(frame, screen, screenPitch, screenWidth, screenHeight);
	frame.fullGeometry=fullGeometry;
	finalizeTimer.stop();
	if(frameFinalized && dungeonFloor && !state.activeLayerView)S9xRemasterRestoreSceneDungeonPots(frame,*dungeonFloor);
	if (frameFinalized && area)
	{
		frame.area = *area;
		if(dungeonFloor && dungeonFloor->replacementEvidence.available &&
			area->id==dungeonFloor->replacementEvidence.room && dungeonFloor->verifiedAlttpRom)
			frame.replacementEvidence=dungeonFloor->replacementEvidence;
		const auto settings = S9xRemasterAreaSceneSettings(state.activeProfile, *area);
		frame.reflectanceBoost = settings.reflectanceBoost;
		frame.originalSceneContribution = settings.originalSceneContribution;
		frame.representativeEmitters = static_cast<uint8_t>(settings.representativeEmitters);
		frame.offscreenRepresentativeEmitters = settings.offscreenRepresentativeEmitters;
		const bool preparingScroll = dungeonFloor && dungeonFloor->verifiedAlttpRom &&
			dungeonFloor->indoors && dungeonFloor->module == 7 && dungeonFloor->submodule == 2;
		frame.directionalLight = state.areaLightTransition.update(*area,
			S9xRemasterAreaLight(state.activeProfile, *area), emulatedFrame, preparingScroll,
			dungeonFloor ? dungeonFloor->backgroundScrollX : 0,
			dungeonFloor ? dungeonFloor->backgroundScrollY : 0,
			!preparingScroll || dungeonFloor->constructionPhase >= 8);
	}
	if (frameFinalized)
	{
		if(roomHeightReport)roomHeightError="Enter a settled dungeon room in the supported US A Link to the Past ROM.";
		if (!state.activeLayerView && frame.scenePixels.empty() && heldLamp && !state.mainPreMathRgb.empty())
			S9xRemasterRecoverLampScene(frame, state.mainPreMathRgb.data(),
				state.mainPreMathRgb.size(), screenPitch, *heldLamp);
		// Apply existing placement/actor metadata to the independently visible scene.
		// Restore the stock ownership plane before capture/publication.
		const bool hasScene = !frame.scenePixels.empty();
		if (hasScene) frame.mainPixels.swap(frame.scenePixels);
		if (contextScrollX && contextScrollY) {
#if S9X_REMASTER_PROFILING
			RemasterLightingTrace::Scope contextTimer(&lightingTrace,RemasterLightingTrace::ContextLocations);
#endif
			S9xRemasterLocateContextTiles(frame, *contextScrollX, *contextScrollY,
				worldLineX, worldLineY, worldLineCount);
		}
		// Keep location evidence even before a tile has multiple named contexts.
		// The editor needs it to select an occurrence and author its first binding;
		// profile context cardinality controls binding resolution, not pickability.
		{
#if S9X_REMASTER_PROFILING
		RemasterLightingTrace::Scope bindingsTimer(&lightingTrace,RemasterLightingTrace::ContextBindings);
#endif
		S9xRemasterApplyContextBindings(state.activeProfile, frame);
		}
		{
#if S9X_REMASTER_PROFILING
		RemasterLightingTrace::Scope terrainTimer(&lightingTrace,RemasterLightingTrace::Terrain);
#endif
		// Never inherit diagnostic data from a reused/replayed instance or a
		// previous mode/world. Only THIS completed boundary can publish it.
		for(auto &in:frame.tileInstances) { in.savedPlacementOffset=0; in.savedPlacementOffsetStatus=0; in.terrainOffset={}; }
		if (state.activeProfile.authoredOverworldOffsets && dungeonFloor && dungeonFloor->verifiedAlttpRom &&
			!dungeonFloor->indoors && frame.area.id>=320 && frame.area.id<=321) {
			for (size_t i=0;i<frame.tileInstances.size();++i) {
				auto &in=frame.tileInstances[i];
				// USA ALTTP's world map is BG2; BG1 can be weather/parallax with
				// unrelated scroll. It is not independently world-mapped here.
				if (in.source!=RemasterSourceType::Background || in.sourceIndex!=1) continue;
				// Assignment, not accumulation: authored, then calculated, then zero.
				const auto at=frame.contextLocations.find(uint32_t(i+1));
				in.heightOffset=0;
				if(at!=frame.contextLocations.end() && at->second.area==frame.area.id && at->second.background==1 &&
					at->second.x<=8191 && at->second.y<=8191) {
					const auto saved=S9xRemasterOverworldLookup().resolve(at->second);
					in.heightOffset=saved.value;
					in.savedPlacementOffset=in.heightOffset;
					in.savedPlacementOffsetStatus=saved.status;
					const auto terrain=state.activeProfile.overworldTerrain.find(at->second);
					if(terrain!=state.activeProfile.overworldTerrain.end())in.terrainOffset=terrain->second;
					S9xRemasterApplyNorthWallRamp(state.activeProfile,at->second,in);
				}
			}
		}
		}
		RemasterDungeonHeightApplyDiagnostics dungeonHeightDiagnostics;
		bool runtimeInputsPublishable = false;
		const RemasterDungeonHeightMap *appliedDungeonHeightMap = nullptr;
		bool useStaticRoom=false;
		RemasterDungeonFloorContext liveContext;
		RemasterDungeonFloorContext presentationContext;
		bool immutableAppearance=false;
		bool projectedResident=false;
		const RemasterDungeonHeightMap *residentActorSupport=nullptr;
		if(state.staticRoomScene && (!dungeonFloor || !dungeonFloor->indoors ||
			dungeonFloor->roomIndex!=state.staticRoomScene->room))state.staticRoomScene.reset();
		if(!dungeonFloor) {
			state.transitionSupport={};state.runtimeEntrySupport={};state.runtimeBg1EntrySupport={};state.runtimeEntryRoom=0xffff;
			state.outgoingGeometry={};state.previousRuntimeDungeonHeightMap.roomIndex=0xffff;state.previousRuntimeDungeonBg1HeightMap.roomIndex=0xffff;
			state.dungeonRoomSeed={};state.dungeonSnapshotValid=false;
			state.dungeonSolvedClassificationInputs.reset();
			S9xRemasterDropDungeonStructure(state);
		}
		if (dungeonFloor)
		{
			RemasterLightingTrace::Scope roomTimer(&lightingTrace,RemasterLightingTrace::Room);
			const auto &rawContext=*dungeonFloor;
			S9xRemasterObserveDungeonTransition(rawContext,sourceInventory);
			S9xRemasterObserveOutgoingGeometry(*dungeonFloor);
			liveContext=*dungeonFloor;
			if(!S9xRemasterDungeonResearchEnabled())liveContext.producerWrites=nullptr;
			if(state.outgoingGeometry.valid && state.outgoingGeometry.room!=liveContext.roomIndex)
				liveContext.previousRoomIndex=state.outgoingGeometry.room;
			if(state.runtimeEntryRoom==liveContext.roomIndex) {
				liveContext.entrySupport=state.runtimeEntrySupport;
				if(!liveContext.submodule)liveContext.previousRoomIndex=(state.runtimeEntrySupport.cell>=0?
					state.runtimeEntrySupport:state.runtimeBg1EntrySupport).predecessorRoom;
			}
			else {state.runtimeEntrySupport={};state.runtimeBg1EntrySupport={};state.runtimeEntryRoom=0xffff;}
			dungeonFloor=&liveContext;
			// Straight stairs retain the outgoing actor plane until phase11.
			// Destination support enumeration must instead use the plane that the
			// actual handler will select: kTeleportPitLevel2[$048a]={0,0,1}.
			// Keep the actor/render context unchanged (no premature Link switch).
			RemasterDungeonFloorContext geometryContext=liveContext;
			if(geometryContext.module==7 &&
				(geometryContext.submodule==18 || geometryContext.submodule==19) &&
				geometryContext.constructionPhase>=3 && geometryContext.constructionPhase<=11 &&
				geometryContext.straightStairPlane<=2)
				geometryContext.linkPlane=geometryContext.straightStairPlane==2?1:0;
			dungeonFloor=&geometryContext;
			const bool roomChanged = S9X_REMASTER_OBSERVED_REASON(state.runtimeDungeonObservedRoom != dungeonFloor->roomIndex,roomReasons,RoomChange);
			// Conservative identity lifetime: no cross-room/ROM cache resurrection.
			// Plane, support and animation changes deliberately do NOT revoke this
			// classification-only cache; all existing solve invalidations below do.
			if(roomChanged || state.dungeonObservedRomIdentity!=dungeonFloor->romIdentity) {
				state.dungeonClassifiedArtworkStates.clear();
				state.dungeonClassificationInputs.reset();
				state.dungeonSolvedClassificationInputs.reset();
				state.dungeonRoomSeed={};
			}
			if (roomChanged)
			{
				if (!state.outgoingGeometry.valid && state.runtimeDungeonHeightValid &&
					state.runtimeDungeonHeightMap.roomIndex == dungeonFloor->previousRoomIndex)
					state.previousRuntimeDungeonHeightMap = state.runtimeDungeonHeightMap;
				if (!state.outgoingGeometry.valid && state.runtimeDungeonHeightValid && state.runtimeDungeonBg1HeightMap.roomIndex == dungeonFloor->previousRoomIndex)
					state.previousRuntimeDungeonBg1HeightMap = state.runtimeDungeonBg1HeightMap;
				state.runtimeDungeonObservedRoom = dungeonFloor->roomIndex;
				// The room ID can change while construction is in progress. Do not
				// consume that invalidation before the settled publication boundary,
				// even when two rooms happen to have byte-identical table contents.
				state.dungeonSnapshotValid = false;
			}
			const RemasterDungeonHeightMap *reviewMap = nullptr;
			const bool hasRoomOffsets=S9xRemasterHasRoomOffsets(state.activeProfile,dungeonFloor->roomIndex);
			for (const RemasterDungeonHeightMap &map : state.activeDungeonHeightMaps)
				if ((!hasRoomOffsets || dungeonFloor->collisionMode) && map.roomIndex == dungeonFloor->roomIndex)
				{
					reviewMap = &map;
					break;
				}
			runtimeInputsPublishable = S9xRemasterDungeonHeightInputsPublishable(*dungeonFloor,
				state.runtimeDungeonHeightValid ? state.runtimeDungeonHeightMap.roomIndex : 0xffff);
			if(liveContext.stairCount>liveContext.stairs.size())runtimeInputsPublishable=false;
			const bool shutterHandler=S9xRemasterDungeonShutterHandler(liveContext);
			const bool shutterCandidate=liveContext.module==7 && (liveContext.submodule==5 || liveContext.submodule==23);
			const bool completeLocalRoom=liveContext.verifiedAlttpRom && liveContext.indoors && liveContext.romIdentity &&
				liveContext.roomIndex<320 && !liveContext.collisionMode && !liveContext.roomTransitionFlags &&
				!liveContext.hasCompletedTransitionAttributes && !liveContext.hasDestinationOrigin &&
				(liveContext.attributeConstructionState==0 || liveContext.attributeConstructionState==5) &&
				liveContext.stairCount<=liveContext.stairs.size() && liveContext.constructedMaps && liveContext.collisionAttributes && liveContext.graphics &&
				liveContext.dungeonTemplateData && liveContext.ingress.available &&
				(!liveContext.replacementEvidence.available || liveContext.replacementEvidence.room==liveContext.roomIndex);
			const auto &savedSeed=state.dungeonRoomSeed;
			const bool seedMatches=!liveContext.roomSeed.valid() || (savedSeed.x==liveContext.roomSeed.x &&
				savedSeed.y==liveContext.roomSeed.y && savedSeed.plane==liveContext.roomSeed.plane);
			const bool shutterResident=shutterHandler && completeLocalRoom && state.dungeonStructure && state.dungeonRoomSeed.valid() &&
				state.dungeonStructure->room==liveContext.roomIndex && state.dungeonStructure->predecessor==liveContext.previousRoomIndex &&
				state.dungeonStructure->rom==liveContext.romIdentity && seedMatches && !state.outgoingGeometry.valid && !state.transitionSupport.pending &&
				(!state.dungeonObservedReplacements.available || liveContext.replacementEvidence.available);
			if(shutterCandidate && !shutterResident)liveContext.shutterRasterAligned=false;
			const bool completeSettled=liveContext.module==7 && !liveContext.submodule && !liveContext.constructionPhase && completeLocalRoom;
			const bool residentPhase=completeSettled || shutterResident ||
				(liveContext.module==7 && liveContext.submodule==1 && liveContext.constructionPhase<8) ||
				S9xRemasterDungeonInRoomStair(liveContext.module,liveContext.submodule,liveContext.constructionPhase) ||
				(liveContext.module==14 && liveContext.submodule==2 && liveContext.savedModule==7);
			const bool newStructuralEvidence=state.dungeonStructure && (
				!(liveContext.entrySupport==state.dungeonStructure->entry) ||
				!(state.runtimeBg1EntrySupport==state.dungeonStructure->bg1Entry) ||
				(liveContext.structuralStairsAttested && (!state.dungeonStructure->stairsAttested ||
					liveContext.stairCount!=state.dungeonStructure->stairCount ||
					(liveContext.stairCount<=liveContext.stairs.size() &&
					!std::equal(liveContext.stairs.begin(),liveContext.stairs.begin()+liveContext.stairCount,state.dungeonStructure->stairs.begin())))) ||
				(state.dungeonStructure->stairsAttested && !liveContext.structuralStairsAttested));
			if(shutterResident) {
				runtimeInputsPublishable=true;
			} else if(shutterCandidate) {
				runtimeInputsPublishable=false;
				state.dungeonSnapshotValid=false;
				state.runtimeDungeonHeightValid=false;
				state.dungeonArtworkStates.clear();
				state.staticRoomScene.reset();
			}
			if(state.dungeonStructure && (!residentPhase || !runtimeInputsPublishable || roomChanged || !seedMatches || newStructuralEvidence ||
				!liveContext.constructedMaps || !liveContext.graphics || !liveContext.collisionAttributes || !liveContext.dungeonTemplateData ||
				liveContext.stairCount>liveContext.stairs.size() || liveContext.roomTransitionFlags ||
				liveContext.previousRoomIndex!=state.dungeonStructure->predecessor ||
				liveContext.romIdentity!=state.dungeonStructure->rom || state.dungeonSession!=state.dungeonStructure->session ||
				state.dungeonGeometryProfileDirty || !state.runtimeDungeonHeightValid || !state.dungeonSnapshotValid ||
				state.dungeonObservedRise!=state.activeProfile.upperFloorHeight ||
				std::memcmp(state.dungeonObservedTemplates.data(),liveContext.dungeonTemplateData,12876))) {
				S9xRemasterDropDungeonStructure(state);
				state.dungeonSnapshotValid=false;
				if(shutterCandidate || (residentPhase && !completeSettled && !liveContext.constructedMaps)) {
					runtimeInputsPublishable=state.runtimeDungeonHeightValid=false;
					liveContext.shutterRasterAligned=false;
					state.staticRoomScene.reset();
				}
			}
			// These handlers leave the room's construction and replacement slots
			// intact. Their phases affect actor/viewport publication only.
			if(S9xRemasterDungeonInRoomStair(geometryContext.module,geometryContext.submodule,geometryContext.constructionPhase))
				geometryContext.submodule=0;
			if(!dungeonFloor->indoors || !dungeonFloor->verifiedAlttpRom) {
				state.dungeonRoomSeed={};state.dungeonSnapshotValid=false;
			}
			if(completeSettled && liveContext.roomSeed.valid() && !seedMatches)state.dungeonRoomSeed={};
			if(runtimeInputsPublishable && !state.dungeonRoomSeed.valid()) {
				state.dungeonRoomSeed=liveContext.roomSeed.valid()?liveContext.roomSeed:
					RemasterDungeonRoomSeed{geometryContext.linkX,geometryContext.linkY,uint8_t(geometryContext.linkPlane&1)};
			}
			// Link contributes one entry seed to the room solve. The render and
			// transition paths below continue to use liveContext for actor support.
			const auto &seed=state.dungeonRoomSeed;
			if(seed.valid()) {
				geometryContext.linkX=seed.x;geometryContext.linkY=seed.y;geometryContext.linkPlane=seed.plane;
				liveContext.roomSeed=seed;
			}
			// Native ingress is captured at settled boundaries. Handler frames can
			// omit it without changing the loaded room's doorway inventory.
			if(!shutterCandidate && !geometryContext.ingress.available && state.dungeonSnapshotValid && !roomChanged &&
				state.dungeonObservedRomIdentity==geometryContext.romIdentity)
				geometryContext.ingress=state.dungeonObservedIngress;
			liveContext.ingress=geometryContext.ingress;
			if(roomHeightReport && runtimeInputsPublishable && liveContext.module==7 && !liveContext.submodule &&
				!dungeonFloor->constructionPhase && dungeonFloor->constructedMaps && dungeonFloor->graphics && dungeonFloor->dungeonTemplateData) {
				roomTrace=std::make_unique<RemasterRoomHeightTrace::Trace>();
				roomTrace->room=dungeonFloor->roomIndex;
				roomTraceReviewMap=reviewMap!=nullptr;
				RemasterRoomHeightTrace::current()=roomTrace.get();
				roomHeightError="The physical height solver did not produce both room maps.";
			}
#if S9X_REMASTER_PROFILING
			if(lightingTrace.id && !runtimeInputsPublishable)lightingTrace.roomReasons|=RemasterLightingTrace::Unpublishable;
#endif
			bool inputChanged = roomChanged || S9X_REMASTER_OBSERVED_REASON(!state.dungeonSnapshotValid,roomReasons,SnapshotInvalid) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedReplacements!=dungeonFloor->replacementEvidence ||
					(dungeonFloor->replacementEvidence.available && (state.dungeonObservedReplacementModule!=dungeonFloor->module ||
					state.dungeonObservedReplacementSubmodule!=dungeonFloor->submodule || state.dungeonObservedReplacementIndoors!=dungeonFloor->indoors)),roomReasons,ReplacementEvidenceChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedVerified!=dungeonFloor->verifiedAlttpRom,roomReasons,VerifiedChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedResearch!=S9xRemasterDungeonResearchEnabled() ||
					(S9xRemasterDungeonResearchEnabled() && dungeonFloor->producerWrites),roomReasons,ResearchClassification) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedBackground!=dungeonFloor->placementBackgroundIndex,roomReasons,BackgroundChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonGeometryProfileDirty,roomReasons,ProfileChange) ||
				S9X_REMASTER_OBSERVED_REASON(dungeonFloor->producerWrites && state.dungeonObservedProducerRevision!=dungeonFloor->producerWrites->revision,roomReasons,ProducerChange) ||
				// External solve-local inputs have no owned snapshot. Never turn an
				// equal digest into proof of their unchanged lifetime/content.
				S9X_REMASTER_OBSERVED_REASON(dungeonFloor->supportRelations || dungeonFloor->wallSupportRelations ||
					dungeonFloor->doorwaySupportRelations || dungeonFloor->peerShellMap || dungeonFloor->peerShellPlacements ||
					dungeonFloor->peerCrestMap || dungeonFloor->peerCrestPlacements ||
				dungeonFloor->peerProducerPlacements || dungeonFloor->placements || dungeonFloor->seedExportReceiver ||
				dungeonFloor->diagonalWriters || dungeonFloor->diagonalFinalValueWriters || dungeonFloor->reachability,roomReasons,ProducerChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedRomIdentity != dungeonFloor->romIdentity,roomReasons,RomChange) ||
				S9X_REMASTER_OBSERVED_REASON(!(state.dungeonObservedEntrySupport==dungeonFloor->entrySupport) ||
					!(state.dungeonObservedBg1EntrySupport==state.runtimeBg1EntrySupport),roomReasons,EntryChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedHasLinkSeed!=dungeonFloor->hasLinkMovementSeed ||
					state.dungeonObservedStairsAttested!=dungeonFloor->structuralStairsAttested,roomReasons,ProducerChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedCollisionMode != dungeonFloor->collisionMode,roomReasons,CollisionChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedRise != state.activeProfile.upperFloorHeight,roomReasons,ProfileChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedGraphicsBase != dungeonFloor->graphicsBase,roomReasons,GraphicsBaseChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedBg1GraphicsBase != dungeonFloor->bg1GraphicsBase,roomReasons,GraphicsBaseChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedTemplateData != dungeonFloor->dungeonTemplateData,roomReasons,TemplateChange) ||
				S9X_REMASTER_OBSERVED_REASON(state.dungeonObservedStairCount != dungeonFloor->stairCount,roomReasons,StairChange);
			const bool ingressChanged=!(state.dungeonObservedIngress==dungeonFloor->ingress);
			inputChanged |= S9X_REMASTER_OBSERVED_REASON(ingressChanged,roomReasons,AttributeChange);
			const bool settledEntryBoundary=runtimeInputsPublishable && liveContext.module==7 && !liveContext.submodule &&
				!liveContext.constructionPhase && !liveContext.roomTransitionFlags && !liveContext.hasCompletedTransitionAttributes &&
				!liveContext.hasDestinationOrigin && (liveContext.attributeConstructionState==0 ||
					liveContext.attributeConstructionState==5 || liveContext.attributeConstructionState==255);
			const bool pendingArrival=settledEntryBoundary && state.transitionSupport.pending &&
				state.transitionSupport.destination==liveContext.roomIndex;
			inputChanged |= pendingArrival; // a cold construction solve cannot consume this event
			// One current comparison can serve retained-entry invalidation and
			// departure recording. Reuse it only for the identical owned solve
			// snapshot; a rebuild in this frame publishes a different object.
			std::shared_ptr<const RemasterState::DungeonClassificationInputs> matchedSupportInputs;
			bool residentStructure=state.dungeonStructure && residentPhase;
			// A retained pin depends on completed structural producers, not just
			// the resident live-appearance epoch. Reclassify changed input before
			// publishing either BG's replacement structure.
			const bool hasRetainedEntry=state.runtimeEntryRoom==dungeonFloor->roomIndex &&
				(state.runtimeEntrySupport.cell>=0 || state.runtimeBg1EntrySupport.cell>=0);
			// A solve run on a handler frame did not get to expire a pin.
			inputChanged |= settledEntryBoundary && hasRetainedEntry && !state.dungeonObservedSettledEntry;
			if(residentStructure && settledEntryBoundary && hasRetainedEntry && state.dungeonSolvedClassificationInputs &&
				S9xRemasterDungeonSupportBytesMatch(rawContext,*state.dungeonSolvedClassificationInputs,rawContext.replacementEvidence))
				matchedSupportInputs=state.dungeonSolvedClassificationInputs;
			if(residentStructure && settledEntryBoundary && hasRetainedEntry &&
				(!matchedSupportInputs ||
					dungeonFloor->stairCount!=state.dungeonObservedStairCount ||
					!std::equal(dungeonFloor->stairs.begin(),dungeonFloor->stairs.begin()+dungeonFloor->stairCount,state.dungeonObservedStairs.begin()))) {
				S9xRemasterDropDungeonStructure(state);residentStructure=false;
				state.dungeonSnapshotValid=false;inputChanged=true;
				// Resident artwork may have overwritten the retained classified arrays.
				state.dungeonClassificationInputs.reset();
			}
			// Opening the leaf does not change a seed. Do not discard the room's
			// initial structure for an aperture-only edit, but do re-solve when its
			// independently proved inside landing changes on a completed boundary.
			bool doorLandingChanged=false;
			if(residentStructure && completeSettled && !ingressChanged && dungeonFloor->ingress.available &&
				std::memcmp(state.dungeonStructure->attributes.data(),dungeonFloor->collisionAttributes,8192)) {
				const auto &old=state.runtimeDungeonHeightMap.reachability;
				doorLandingChanged=old && !S9xRemasterDungeonDoorSeedEquivalent(old->doorSeeds,
					S9xRemasterBuildDungeonDoorSeeds(dungeonFloor->ingress,dungeonFloor->collisionAttributes));
			}
			if(residentStructure && roomTrace) {
				// A room-height request is not a mutation. Report the initial
				// structural proof and current appearances without cold-solving.
				roomTrace->stage("Completed room: retained initial structure, live presentation");
				roomTraceSolved=true;
			}
			// Loss of a required live witness disables publication, not a fresh
			// structural solve in the middle of a handler.
			if(residentStructure && (ingressChanged || doorLandingChanged || dungeonFloor->producerWrites || dungeonFloor->placements ||
				dungeonFloor->supportRelations || dungeonFloor->wallSupportRelations || dungeonFloor->doorwaySupportRelations ||
				dungeonFloor->peerShellMap || dungeonFloor->peerShellPlacements || dungeonFloor->peerCrestMap || dungeonFloor->peerCrestPlacements ||
					dungeonFloor->peerProducerPlacements || dungeonFloor->seedExportReceiver ||
					dungeonFloor->diagonalWriters || dungeonFloor->diagonalFinalValueWriters || dungeonFloor->reachability ||
				(dungeonFloor->replacementEvidence.available && dungeonFloor->replacementEvidence.room!=dungeonFloor->roomIndex))) {
				S9xRemasterDropDungeonStructure(state);residentStructure=false;roomTraceSolved=false;
				state.dungeonSnapshotValid=false;inputChanged=true;
				if(shutterCandidate) {
					runtimeInputsPublishable=state.runtimeDungeonHeightValid=false;
					liveContext.shutterRasterAligned=false;
					state.staticRoomScene.reset();
				}
			}
			// Only artwork-only changes can enter the equivalence fast path. Keep
			// EVERY final word and support dependency exact, including priority.
			bool artworkOnlyEligible = !residentStructure && !inputChanged && state.runtimeDungeonHeightValid &&
				state.runtimeDungeonObservedInputKey==state.runtimeDungeonHeightKey &&
				state.dungeonRetainedBg2 && state.dungeonRetainedBg1 &&
				state.runtimeDungeonHeightMap.roomIndex==dungeonFloor->roomIndex &&
				state.runtimeDungeonBg1HeightMap.roomIndex==dungeonFloor->roomIndex &&
				!state.transitionSupport.pending && dungeonFloor->entrySupport.cell<0 &&
				state.runtimeBg1EntrySupport.cell<0 && !state.runtimeDungeonHeightMap.entrySupportConsumed &&
				!state.runtimeDungeonBg1HeightMap.entrySupportConsumed &&
				!dungeonFloor->supportRelations && !dungeonFloor->wallSupportRelations &&
				!dungeonFloor->doorwaySupportRelations && !dungeonFloor->peerShellMap && !dungeonFloor->peerShellPlacements &&
				!dungeonFloor->peerCrestMap && !dungeonFloor->peerCrestPlacements &&
					!dungeonFloor->peerProducerPlacements && !dungeonFloor->placements && !dungeonFloor->producerWrites &&
				!dungeonFloor->diagonalWriters && !dungeonFloor->diagonalFinalValueWriters && !dungeonFloor->reachability &&
				dungeonFloor->placementBackgroundIndex==1;
			if(dungeonFloor->dungeonTemplateData)
				inputChanged |= S9X_REMASTER_OBSERVED_REASON(std::memcmp(state.dungeonObservedTemplates.data(),dungeonFloor->dungeonTemplateData,12876)!=0,roomReasons,TemplateChange);
			if (dungeonFloor->constructedMaps && dungeonFloor->graphics && dungeonFloor->collisionAttributes)
			{
				// memcmp is vectorized and avoids serial FNV and profile scans on
				// unchanged frames. Hash/decode/solve only after a state change.
				inputChanged |= S9X_REMASTER_OBSERVED_REASON(std::memcmp(state.dungeonObservedMaps.data(), dungeonFloor->constructedMaps, 16384) != 0,roomReasons,MapChange) ||
					S9X_REMASTER_OBSERVED_REASON(std::memcmp(state.dungeonObservedAttributes.data(), dungeonFloor->collisionAttributes, 8192) != 0,roomReasons,AttributeChange);
				artworkOnlyEligible &= !inputChanged;
				if(!inputChanged)inputChanged=S9X_REMASTER_OBSERVED_REASON(
					!S9xRemasterDungeonGraphicsMatch(*dungeonFloor,state.dungeonObservedGraphics.data()),roomReasons,GraphicsDependenciesChange);
			}
			for (size_t i = 0; i < dungeonFloor->stairCount && i < dungeonFloor->stairs.size(); i++)
			{
				const auto &a = state.dungeonObservedStairs[i], &b = dungeonFloor->stairs[i];
				inputChanged |= S9X_REMASTER_OBSERVED_REASON(a.x != b.x || a.y != b.y || a.table != b.table || a.tableEntry != b.tableEntry ||
					a.highIsNorth != b.highIsNorth || a.changesPlane != b.changesPlane,roomReasons,StairChange);
				artworkOnlyEligible &= a.x==b.x && a.y==b.y && a.table==b.table && a.tableEntry==b.tableEntry &&
					a.highIsNorth==b.highIsNorth && a.changesPlane==b.changesPlane;
			}
			if(!artworkOnlyEligible)state.dungeonArtworkStates.clear();
			// Room-lifetime prototype: movement/actor plane and animated VRAM do
			// not reconstruct static geometry. Real map/collision/profile edits do.
			// Owned replacement floors also read graphics identities, including
			// surrounding contact floors. Equal slots/maps are not equal geometry
			// when those exact dependencies changed. Keep the no-evidence shortcut.
			const bool replacementGraphicsChanged=dungeonFloor->replacementEvidence.available &&
				!S9xRemasterDungeonGraphicsMatch(*dungeonFloor,state.dungeonObservedGraphics.data());
			if(S9xRemasterStaticRoomEnabled() && dungeonFloor->verifiedAlttpRom && dungeonFloor->indoors &&
				dungeonFloor->module==7 && !dungeonFloor->submodule && runtimeInputsPublishable &&
				state.runtimeDungeonHeightValid && state.dungeonSnapshotValid && !roomChanged &&
				!state.dungeonGeometryProfileDirty && state.dungeonObservedRomIdentity==dungeonFloor->romIdentity &&
				state.dungeonObservedReplacements==dungeonFloor->replacementEvidence &&
				// Only suppress a VRAM-only invalidation; all independent
				// solve inputs must still match, even without ingress evidence.
				// Crest transfer additionally consumes exact edge coverage,
				// including new cover at a previously transparent placement.
				artworkOnlyEligible && state.runtimeDungeonBg1HeightMap.crestSupportPaths.empty() &&
				!replacementGraphicsChanged && !hasRoomOffsets &&
				dungeonFloor->constructedMaps && dungeonFloor->collisionAttributes &&
				!std::memcmp(state.dungeonObservedMaps.data(),dungeonFloor->constructedMaps,16384) &&
				!std::memcmp(state.dungeonObservedAttributes.data(),dungeonFloor->collisionAttributes,8192) &&
				// A LOW contact can gain or lose coverage with unchanged words.
				// Let the exact artwork-reuse proof examine those graphics changes.
				(!inputChanged || !dungeonFloor->dungeonTemplateData || std::none_of(dungeonFloor->collisionAttributes,
					dungeonFloor->collisionAttributes+8192,[](uint8_t a){return a>=0x28 && a<=0x2b;})))inputChanged=false;
			// A validated solve input change revokes projection even when the
			// keyed solver restores a previous artwork state or an equal profile.
			if((inputChanged && !residentStructure) || !state.runtimeDungeonHeightValid)
				for(auto &p:state.dungeonProjection)if(p)p->invalidate();
			// Authored semantics/relief are geometry inputs as well as room RAM.
			if (state.dungeonGeometryProfileDirty)
			{
			state.staticRoomScene.reset();
			// Do not rely on a digest for profile equality (including new fields).
			state.dungeonClassificationInputs.reset();
			state.dungeonClassifiedArtworkStates.clear();
			state.dungeonGeometryProfileKey = UINT64_C(1469598103934665603);
			for (const auto &asset : state.activeProfile.assets)
			{
				state.dungeonGeometryProfileKey ^= asset.first.hash;
				// Role/facing activation can change ownership without changing a
				// single authored sample. Dirty alone is insufficient: the solve
				// below is keyed, so equal relief must not reuse the old result.
				auto mixGeometry = [&] (uint64_t v) { state.dungeonGeometryProfileKey =
					(state.dungeonGeometryProfileKey ^ v) * UINT64_C(1099511628211); };
				mixGeometry(asset.first.bitDepth);mixGeometry(static_cast<uint8_t>(asset.second.tileRole));
				mixGeometry(asset.second.hasTileSemantics);mixGeometry(asset.second.tileSemanticContextDependent);
				for(const auto &facing:asset.second.tileSemanticNormals){mixGeometry(facing.size());for(unsigned char c:facing)mixGeometry(c);}
				mixGeometry(asset.second.tileSemanticNormals.size());
				for(unsigned char c:asset.second.tileSemanticCorner)mixGeometry(c);
				mixGeometry(asset.second.tileSemanticCorner.size());
				mixGeometry(asset.second.hasDoorframeMask);mixGeometry(asset.second.doorframeMask);
				mixGeometry(asset.second.doorwaySupport);mixGeometry(static_cast<uint8_t>(asset.second.doorwaySupportDirection));
				// Alternate source activation revokes stair proof even when default
				// samples are unchanged. Include the exact capability predicate so
				// retained artwork/continuity keys cannot reuse an owned stair base.
				mixGeometry(asset.second.geometryByFacing);mixGeometry(asset.second.geometryByFlip);
				mixGeometry(state.activeProfile.tileContexts.count(asset.first)!=0);
				// Exact excluded pixels constrain inferred ROM-owned frame regions.
				mixGeometry(asset.second.hasOcclusion);
				if(asset.second.hasOcclusion)for(uint8_t o:asset.second.occlusion)mixGeometry(o);
				state.dungeonGeometryProfileKey = (state.dungeonGeometryProfileKey ^ asset.second.hasHeight) * UINT64_C(1099511628211);
				for (int16_t h : asset.second.height) {
					// Hash both bytes in a fixed order; 0, 256 and -256 must differ.
					const uint16_t bits=static_cast<uint16_t>(h);
					mixGeometry(bits & 255);mixGeometry(bits >> 8);
				}
				// Exact authored floor-normal pixels now constrain mixed feet.
				state.dungeonGeometryProfileKey = (state.dungeonGeometryProfileKey ^ asset.second.hasNormals) * UINT64_C(1099511628211);
				if (asset.second.hasNormals) for (uint8_t n : asset.second.normalXyz)
					state.dungeonGeometryProfileKey = (state.dungeonGeometryProfileKey ^ n) * UINT64_C(1099511628211);
			}
			for (const auto &group : state.activeProfile.assetGroups)
			{
				for (char c : group.first) state.dungeonGeometryProfileKey = (state.dungeonGeometryProfileKey ^ c) * UINT64_C(1099511628211);
				for (const auto &id : group.second.tileIds) state.dungeonGeometryProfileKey = (state.dungeonGeometryProfileKey ^ id.hash) * UINT64_C(1099511628211);
			}
			// Applicability depends on context multiplicity, names and exact
			// bindings, including identities without a default asset. Publication
			// invalidates classification, but solved artwork-state caches are keyed.
			{
				auto mix=[&](uint64_t v){state.dungeonGeometryProfileKey=(state.dungeonGeometryProfileKey^v)*UINT64_C(1099511628211);};
				auto id=[&](const RemasterTileContentId &v){mix(v.hash);mix(v.hashVersion);mix(v.bitDepth);};
				mix(state.activeProfile.tileContexts.size());
				for(const auto &entry:state.activeProfile.tileContexts) {
					id(entry.first);mix(entry.second.size());
					for(const auto &named:entry.second){mix(named.first.size());for(unsigned char c:named.first)mix(c);}
				}
				mix(state.activeProfile.contextBindings.size());
				for(const auto &entry:state.activeProfile.contextBindings) {
					mix(entry.first.area);mix(entry.first.background);mix(entry.first.x);mix(entry.first.y);
					id(entry.second.tile);mix(entry.second.name.size());for(unsigned char c:entry.second.name)mix(c);
				}
			}
			for(const auto &g:state.activeProfile.obstacleGroups) {
				auto mix=[&](uint64_t v){state.dungeonGeometryProfileKey=(state.dungeonGeometryProfileKey^v)*UINT64_C(1099511628211);};
				mix(g.name.size());for(unsigned char c:g.name)mix(c);mix(g.members.size());mix(g.spriteAssembly);mix(g.movable);
				for(const auto &m:g.members){mix(m.tileId.hash);mix(m.tileId.hashVersion);mix(m.tileId.bitDepth);
					mix(m.x);mix(m.y);mix(m.z);mix(m.hflip);mix(m.vflip);mix(m.supportContact);}
			}
			for(const auto &e:state.activeProfile.roomOffsets) {
				auto mix=[&](uint64_t v){state.dungeonGeometryProfileKey=(state.dungeonGeometryProfileKey^v)*UINT64_C(1099511628211);};
				mix(e.first.area);mix(e.first.background);mix(e.first.x);mix(e.first.y);
				mix(e.second.tile.hash);mix(e.second.hflip);mix(e.second.vflip);mix(uint16_t(e.second.offset));
			}
			state.dungeonGeometryProfileDirty = false;
			}
			if (inputChanged && runtimeInputsPublishable && !residentStructure)
			{
				state.runtimeDungeonObservedInputKey = S9xRemasterDungeonHeightInputKey(*dungeonFloor,
					state.activeProfile.upperFloorHeight) ^ state.dungeonGeometryProfileKey;
#ifdef ALTTP_TEST_FORCE_DUNGEON_INPUT_COLLISION
				// Regression only: an index must never certify unchanged dependencies.
				state.runtimeDungeonObservedInputKey = 42;
#endif
				if (dungeonFloor->constructedMaps && dungeonFloor->graphics && dungeonFloor->collisionAttributes)
				{
					std::copy_n(dungeonFloor->constructedMaps, 16384, state.dungeonObservedMaps.begin());
					std::copy_n(dungeonFloor->collisionAttributes, 8192, state.dungeonObservedAttributes.begin());
					std::copy_n(dungeonFloor->graphics, 65536, state.dungeonObservedGraphics.begin());
					if(dungeonFloor->dungeonTemplateData)std::copy_n(dungeonFloor->dungeonTemplateData,12876,state.dungeonObservedTemplates.begin());
					state.dungeonSnapshotValid = true;
				}
				state.dungeonObservedStairs = dungeonFloor->stairs;
				state.dungeonObservedEntrySupport = dungeonFloor->entrySupport;
				state.dungeonObservedBg1EntrySupport = state.runtimeBg1EntrySupport;
				state.dungeonObservedHasLinkSeed = dungeonFloor->hasLinkMovementSeed;
				state.dungeonObservedStairsAttested = dungeonFloor->structuralStairsAttested;
				state.dungeonObservedSettledEntry = settledEntryBoundary;
				state.dungeonObservedRomIdentity = dungeonFloor->romIdentity;
				state.dungeonObservedReplacements=dungeonFloor->replacementEvidence;
				state.dungeonObservedReplacementModule=dungeonFloor->module;state.dungeonObservedReplacementSubmodule=dungeonFloor->submodule;
				state.dungeonObservedReplacementIndoors=dungeonFloor->indoors;state.dungeonObservedVerified=dungeonFloor->verifiedAlttpRom;
				state.dungeonObservedResearch=S9xRemasterDungeonResearchEnabled();state.dungeonObservedBackground=dungeonFloor->placementBackgroundIndex;
				state.dungeonObservedProducerRevision = dungeonFloor->producerWrites?dungeonFloor->producerWrites->revision:0;
				state.dungeonObservedStairCount = dungeonFloor->stairCount;
				state.dungeonObservedGraphicsBase = dungeonFloor->graphicsBase;
				state.dungeonObservedBg1GraphicsBase = dungeonFloor->bg1GraphicsBase;
				state.dungeonObservedTemplateData = dungeonFloor->dungeonTemplateData;
				state.dungeonObservedRise = state.activeProfile.upperFloorHeight;
				state.dungeonObservedCollisionMode = dungeonFloor->collisionMode;
				state.dungeonObservedIngress = dungeonFloor->ingress;
			}
			const bool needsSpriteSupport=std::any_of(state.activeProfile.obstacleGroups.begin(),
				state.activeProfile.obstacleGroups.end(),[](const RemasterObstacleGroup &g){return g.spriteAssembly;});
			// Compiled review geometry selects visualization, not current source
			// ownership. It may lack producer evidence or contain unknown bases.
			// Independently solve current maps for emitting profiles even when a
			// review map would otherwise skip runtime geometry (no sprite assembly).
			const bool needsEmitterSupport=std::any_of(state.activeProfile.assets.begin(),
				state.activeProfile.assets.end(),[](const auto &a){return a.second.hasEmission;});
			if(lightingTrace.id)lightingTrace.producerFlags|=(reviewMap?4u:0u)|(needsSpriteSupport?8u:0u)|
				(needsEmitterSupport?16u:0u)|(runtimeInputsPublishable?32u:0u)|(inputChanged?64u:0u);
			if ((roomTrace || !reviewMap || needsSpriteSupport || needsEmitterSupport || completeSettled) && runtimeInputsPublishable && !residentStructure)
			{
				uint64_t key = state.runtimeDungeonObservedInputKey;
				// Profile publication (including unchanged editor metadata on resume)
				// revokes the solve. Equal input keys do not restore validity.
				if (roomTrace || inputChanged || !state.runtimeDungeonHeightValid || key != state.runtimeDungeonHeightKey)
				{
					state.dungeonSolvedClassificationInputs.reset(); // publish again only on successful solve/reuse
					for(auto &p:state.dungeonProjection)if(p)p->invalidate();
					bool exactStateReuse=false;
#ifndef ALTTP_TEST_DISABLE_GEOMETRY_REUSE
#ifndef ALTTP_TEST_CLASSIFY_ARTWORK_REUSE
#ifndef ALTTP_TEST_PRE_ARTWORK_CACHE
					if(!roomTrace && artworkOnlyEligible)for(size_t ci=0;ci<state.dungeonArtworkStates.size();ci++) {
						const auto &cached=state.dungeonArtworkStates[ci];
						if(cached->inputKey!=key)continue;
						// Key is an index only: exact owned classification inputs include
						// BOTH maps, replacement words/evidence, templates and graphics.
						if(!S9xRemasterDungeonClassificationInputsMatch(*dungeonFloor,state,&cached->inputs))continue;
						if(cached->rise!=state.activeProfile.upperFloorHeight || cached->seed.x!=seed.x || cached->seed.y!=seed.y || cached->seed.plane!=seed.plane ||
							!(cached->ingress==dungeonFloor->ingress) || cached->stairCount!=dungeonFloor->stairCount)continue;
						bool stairsMatch=true;
						for(unsigned i=0;i<cached->stairCount;i++) {
							const auto &a=cached->stairs[i],&b=dungeonFloor->stairs[i];
							stairsMatch &= std::tie(a.x,a.y,a.table,a.tableEntry,a.highIsNorth,a.changesPlane)==
								std::tie(b.x,b.y,b.table,b.tableEntry,b.highIsNorth,b.changesPlane);
						}
						if(!stairsMatch)continue;
#ifdef ALTTP_TEST_CACHE_STAGES
						auto &stages=S9xRemasterDungeonCacheStages();RemasterDungeonStageTimer stage(stages.restoreMs,stages.restores);
#endif
						state.runtimeDungeonHeightMap=cached->bg2;state.runtimeDungeonBg1HeightMap=cached->bg1;
						*state.dungeonRetainedBg2=cached->placements2;*state.dungeonRetainedBg1=cached->placements1;
						state.dungeonBoundary=cached->boundary;
						state.runtimeDungeonHeightKey=key;state.runtimeDungeonSolveGeometryKey=key;
						state.runtimeDungeonHeightEpoch++;state.dungeonArtworkStateHits++;exactStateReuse=true;
						auto hit=std::move(state.dungeonArtworkStates[ci]);
						state.dungeonArtworkStates.erase(state.dungeonArtworkStates.begin()+ci);
						state.dungeonArtworkStates.push_back(std::move(hit));break;
					}
#endif
#endif
#endif
					bool dependencyReuse=false;
#ifndef ALTTP_TEST_DISABLE_GEOMETRY_REUSE
#ifndef ALTTP_TEST_CLASSIFY_ARTWORK_REUSE
#ifndef ALTTP_TEST_PRE_ARTWORK_CACHE
					if(!roomTrace && !exactStateReuse && artworkOnlyEligible && state.runtimeDungeonBg1HeightMap.crestSupportPaths.empty()) {
						if(!dungeonFloor->replacementEvidence.available)
							dependencyReuse=S9xRemasterRefreshDungeonArtworkGeometry(*dungeonFloor,state.activeProfile,state);
					}
#endif
#endif
#endif
					if(exactStateReuse) {
						// Distinct state, exact existing solve, no classifier/solver work.
						S9xRemasterRememberDungeonClassification(*dungeonFloor,state);
						if(S9xRemasterDungeonSupportInputsOwned(*dungeonFloor))state.dungeonSolvedClassificationInputs=state.dungeonClassificationInputs;
					} else if(dependencyReuse) {
						state.runtimeDungeonHeightKey=key;state.dungeonGeometryReuseCount++;
						S9xRemasterRememberDungeonClassification(*dungeonFloor,state);
						if(S9xRemasterDungeonSupportInputsOwned(*dungeonFloor))state.dungeonSolvedClassificationInputs=state.dungeonClassificationInputs;
					} else {
					// Both buffers remain alive through the solve, but must not share
					// the emulation thread's small stack with solver scratch.
					auto candidate = std::make_unique<RemasterDungeonHeightMap>();
					RemasterDungeonFloorContext constructed = *dungeonFloor;
					constructed.reachability=S9xRemasterBuildDungeonReachability(constructed);
					auto movementCache=std::make_unique<RemasterDungeonMovementCache>();
					constructed.movementCache=movementCache.get();
#ifdef ALTTP_TEST_DISABLE_CLASSIFICATION_REUSE
					bool reuseClassification=false;
#else
					bool reuseClassification=!roomTrace && !dungeonFloor->diagonalWriters && !dungeonFloor->diagonalFinalValueWriters &&
						S9xRemasterRestoreDungeonClassification(constructed,state);
#endif
#if S9X_REMASTER_PROFILING
					if(lightingTrace.id)lightingTrace.classificationOutcome=reuseClassification?1:2;
#endif
					auto placements = std::make_unique<std::array<RemasterDungeonFloorContext::Placement, 4096>>();
					if (constructed.constructedMaps && constructed.graphics)
					{
						if(roomTrace)roomTrace->stage("BG2: classify complete placed map");
						if(reuseClassification)*placements=*state.dungeonRetainedBg2;
						else S9xRemasterDungeonPlacements(constructed, state.activeProfile, *placements);
						constructed.placements = placements->data();
					}
					auto lowerMaps = std::make_unique<std::array<uint8_t,16384>>();
					auto lowerPlacements = std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();
					auto lower = constructed;
					if(constructed.constructedMaps && constructed.graphics) {
						lower=S9xRemasterDungeonBg1Context(constructed,*lowerMaps,
							state.runtimeEntryRoom==constructed.roomIndex?state.runtimeBg1EntrySupport:RemasterDungeonFloorContext::EntrySupport{});
						if(roomTrace)roomTrace->stage("BG1: classify complete placed map");
						if(reuseClassification)*lowerPlacements=*state.dungeonRetainedBg1;
						else S9xRemasterDungeonPlacements(lower,state.activeProfile,*lowerPlacements);
						lower.placements=lowerPlacements->data();
						constructed.peerProducerPlacements=lowerPlacements->data();
						lower.peerProducerPlacements=placements->data();
					}
					// Check each completed BG against its own classified entry proof
					// before either graph can import relations from the other. An
					// expired token is destroyed, not merely ignored by this solve.
					if(settledEntryBoundary && state.runtimeEntryRoom==constructed.roomIndex) {
						auto expire=[&](auto &retained,auto &context) {
							if(retained.cell<0 || !context.placements || !context.collisionAttributes ||
								(retained.destinationState && retained.destinationState==S9xRemasterDungeonEntryStateKey(context,state.activeProfile.upperFloorHeight)))return false;
							retained={};context.entrySupport={};return true;
						};
						const bool bg2Expired=expire(state.runtimeEntrySupport,constructed);
						const bool bg1Expired=expire(state.runtimeBg1EntrySupport,lower);
						if(bg1Expired || bg2Expired) {
							if(state.runtimeEntrySupport.cell<0 && state.runtimeBg1EntrySupport.cell<0)state.runtimeEntryRoom=0xffff;
							liveContext.entrySupport=geometryContext.entrySupport=constructed.entrySupport;
							state.dungeonObservedEntrySupport=constructed.entrySupport;
							state.dungeonObservedBg1EntrySupport=lower.entrySupport;
							if(state.runtimeEntryRoom==0xffff) {
								const auto previous=state.outgoingGeometry.valid && state.outgoingGeometry.room!=liveContext.roomIndex?
									state.outgoingGeometry.room:rawContext.previousRoomIndex;
								liveContext.previousRoomIndex=geometryContext.previousRoomIndex=previous;
								constructed.previousRoomIndex=lower.previousRoomIndex=previous;
							}
							if(bg2Expired) {
								key=S9xRemasterDungeonHeightInputKey(geometryContext,state.activeProfile.upperFloorHeight)^state.dungeonGeometryProfileKey;
#ifdef ALTTP_TEST_FORCE_DUNGEON_INPUT_COLLISION
								key=42;
#endif
								state.runtimeDungeonObservedInputKey=key;
							}
							state.dungeonArtworkStates.clear();
							state.staticRoomScene.reset();state.visibleFaceTemplateCache.reset();
							state.runtimeDungeonHeightValid=false;
							state.runtimeDungeonSolveGeometryKey=0;
						}
					}
					const bool stabilizeBg2Exports=constructed.placementBackgroundIndex==1 && !state.transitionSupport.pending &&
						constructed.entrySupport.cell<0 && lower.entrySupport.cell<0 &&
						!dungeonFloor->placements && !constructed.supportRelations && !constructed.wallSupportRelations &&
						!constructed.doorwaySupportRelations && !constructed.peerShellMap && !constructed.peerShellPlacements &&
						!constructed.peerCrestMap && !constructed.peerCrestPlacements;
					// Scope terminal-export normalization to the lower gameplay plane;
					// the upper plane retains its existing authored-source classes.
					if(stabilizeBg2Exports && lower.placements && !roomTrace && dungeonFloor->linkPlane==1 &&
						dungeonFloor->submodule==0 && dungeonFloor->module==7 && constructed.reachability &&
						constructed.reachability->qualified)constructed.seedExportReceiver=lower.placements;
					// Once the exact dependency proof rejects, a full classified scan
					// cannot authorize reuse: identical activated metadata was already
					// required by that path. Do not repeat the failed metadata comparisons.
					bool equivalent=false;
#ifdef ALTTP_TEST_CLASSIFY_ARTWORK_REUSE
					equivalent=!roomTrace && !hasRoomOffsets && artworkOnlyEligible && constructed.placements && lower.placements &&
						state.runtimeDungeonBg1HeightMap.crestSupportPaths.empty();
#endif
					state.dungeonClassifiedChangedCells=0;
					std::map<std::pair<uint64_t,uint64_t>,bool> metadataEquivalence;
					if(equivalent)for(int i=0;i<4096;i++) {
						for(int bg=0;bg<2;bg++) {
							const auto &a=bg?(*placements)[i]:(*lowerPlacements)[i];
							const auto &b=bg?(*state.dungeonRetainedBg2)[i]:(*state.dungeonRetainedBg1)[i];
							if(a.tileHash!=b.tileHash)state.dungeonClassifiedChangedCells++;
							equivalent &= a.sameGeometry(b);
							if(a.tileHash!=b.tileHash) {
								const auto pair=std::make_pair(a.tileHash,b.tileHash);
								auto found=metadataEquivalence.find(pair);
								if(found==metadataEquivalence.end())found=metadataEquivalence.emplace(pair,
									S9xRemasterDungeonArtworkGeometryEquivalent(state.activeProfile,a.tileHash,b.tileHash)).first;
								equivalent &= found->second;
							}
						}
					}
#ifdef ALTTP_TEST_DISABLE_GEOMETRY_REUSE
					equivalent=false;
#endif
					if(equivalent) {
						// Refresh producer identity even for unknown/conflicting cells:
						// application, offscreen emitters and capture provenance require it.
						for(int i=0;i<4096;i++) {
							state.runtimeDungeonHeightMap.producerHashes[i]=(*placements)[i].tileHash;
							state.runtimeDungeonBg1HeightMap.producerHashes[i]=(*lowerPlacements)[i].tileHash;
						}
						state.runtimeDungeonHeightKey=key;
						state.dungeonGeometryReuseCount++;
						state.dungeonRetainedBg2=std::move(placements);
						state.dungeonRetainedBg1=std::move(lowerPlacements);
						S9xRemasterRememberDungeonClassification(*dungeonFloor,state);
						if(S9xRemasterDungeonSupportInputsOwned(*dungeonFloor))state.dungeonSolvedClassificationInputs=state.dungeonClassificationInputs;
					}
					else if (S9xRemasterSolveIndependentDungeonBg2(constructed,state.activeProfile.upperFloorHeight,*candidate))
					{
						state.runtimeDungeonHeightMap = std::move(*candidate);
						state.runtimeDungeonHeightKey = key;
						state.runtimeDungeonSolveGeometryKey = key;
						state.runtimeDungeonHeightEpoch++;
						state.runtimeDungeonHeightValid = true;
						state.dungeonBoundary={};
						// BG1 has independent placed art and relief, including lower
						// walls behind BG2 bridges. Never borrow BG2's visible bases.
						if (constructed.constructedMaps && constructed.graphics)
						{
							if(stabilizeBg2Exports)S9xRemasterStabilizeDungeonBg2Exports(state.runtimeDungeonHeightMap,placements->data());
							// Classification depends on the completed maps, graphics,
							// attributes, templates and profile, not entry datums or
							// transported support relations. Keep each BG's immutable
							// placements alive for all solves at this boundary instead
							// of overwriting BG2 and rescanning its room assemblies.
							auto lowerMap = std::make_unique<RemasterDungeonHeightMap>();
							// Reverse-BG transport uses the independent first BG2 solve.
							// Exports precede shell imports, so this is not iterative feedback.
							if (S9xRemasterSolveDungeonBg1FromBg2(lower,constructed,state.runtimeDungeonHeightMap,
								state.activeProfile.upperFloorHeight,*lowerMap))
								state.runtimeDungeonBg1HeightMap = std::move(*lowerMap);
							else state.runtimeDungeonBg1HeightMap = std::move(*std::make_unique<RemasterDungeonHeightMap>());
							// Transport signed support relationships, not BG1 art bases.
							if(S9xRemasterDungeonImportBg1(constructed,lower,state.runtimeDungeonBg1HeightMap)) {
								if(S9xRemasterBuildDungeonHeightMap(constructed,state.activeProfile.upperFloorHeight,*candidate)) {
									if(stabilizeBg2Exports)S9xRemasterStabilizeDungeonBg2Exports(*candidate,placements->data());
									// BG1 already consumed the first BG2 solve. The final pass
									// uses the same movement traversal, but may no longer export
									// its first-cell-sensitive signed paths.
									const auto &first=state.runtimeDungeonHeightMap;
									if(!first.seedRepresentativeInvariant) {
										if(candidate->seedRepresentativeInvariant)candidate->equivalentSeedOrigins=first.equivalentSeedOrigins;
										else if(first.equivalentSeedOrigins && candidate->equivalentSeedOrigins) {
											auto both=std::make_shared<std::array<bool,4096>>(*first.equivalentSeedOrigins);
											for(int i=0;i<4096;i++)(*both)[i] &= (*candidate->equivalentSeedOrigins)[i];
											candidate->equivalentSeedOrigins=std::move(both);
										} else candidate->equivalentSeedOrigins.reset();
										candidate->seedRepresentativeInvariant=false;
									}
									state.runtimeDungeonHeightMap=std::move(*candidate);
								}
							}
							// Complete an observed level-door transition only after the
							// destination's full support solve and signed relations exist.
							const auto &t=state.transitionSupport;
							if(pendingArrival && t.doorObserved &&
								t.state && t.rise==state.activeProfile.upperFloorHeight && t.cell>=0 && t.cell<8192 &&
								constructed.groundedEvidence && t.profile==state.dungeonGeometryProfileKey &&
								std::abs(int(liveContext.linkX)-int(t.x))<=128 && std::abs(int(liveContext.linkY)-int(t.y))<=128 &&
								t.rom==constructed.romIdentity && t.session==state.dungeonSession) {
								const int p=liveContext.linkPlane&1,x=liveContext.linkX&511,y=liveContext.linkY&511;
								const auto contact=[&](const RemasterDungeonHeightMap &dest) {
									if(x>496 || y>487 || !dest.roomDiagnostics)return -1;
									int cell=-1,owner=-1;
									for(int yy=(y+8)/8;yy<=(y+23)/8;yy++)for(int xx=x/8;xx<=(x+15)/8;xx++) {
										const int i=yy*64+xx;const auto &d=dest.roomDiagnostics->cells[p*4096+i];
										const bool validDestination=dest.planeOffsets[p][i]!=255 ||
											(dest.unresolvedDoorFloor(p,i) && d.relativeFloorBase!=INT32_MIN);
										const int occupied=dest.occupiedFloorOwners[p][i];
										if(!dest.producerZeroFloor[i] || constructed.collisionAttributes[p*4096+i]!=0 || d.heightConflict ||
											occupied<0 || d.floorId!=occupied || !validDestination || (owner>=0 && owner!=occupied))return -1;
										owner=occupied;cell=p*4096+i;
									}
									return cell;
								};
								const int cell=contact(state.runtimeDungeonHeightMap);
								if(cell>=0) {
									constructed.previousRoomIndex=t.room;
									constructed.entrySupport={cell,t.base,t.room,t.state,t.event,S9xRemasterDungeonEntryStateKey(constructed,state.activeProfile.upperFloorHeight),t.datum,t.cell};
									if(S9xRemasterBuildDungeonHeightMap(constructed,state.activeProfile.upperFloorHeight,*candidate) && contact(*candidate)==cell &&
										(candidate->entrySupportConsumed || candidate->entryRelativeConnection)) {
										state.runtimeDungeonHeightMap=std::move(*candidate);
										state.runtimeEntrySupport=constructed.entrySupport;state.runtimeEntryRoom=constructed.roomIndex;
										liveContext.entrySupport=constructed.entrySupport;
										liveContext.previousRoomIndex=constructed.previousRoomIndex;
										state.dungeonSnapshotValid=false; // key/dirty pins update next frame
										lower.entrySupport=constructed.entrySupport;
										lower.previousRoomIndex=constructed.previousRoomIndex;
										lower.entrySupport.destinationState=S9xRemasterDungeonEntryStateKey(lower,state.activeProfile.upperFloorHeight);
										state.runtimeBg1EntrySupport={}; // only this BG's accepted solve may install its new token
										if(contact(state.runtimeDungeonBg1HeightMap)==cell &&
											S9xRemasterBuildDungeonHeightMap(lower,state.activeProfile.upperFloorHeight,*candidate) && contact(*candidate)==cell &&
											(candidate->entrySupportConsumed || candidate->entryRelativeConnection)) {
											state.runtimeBg1EntrySupport=lower.entrySupport;
											state.runtimeDungeonBg1HeightMap=std::move(*candidate);
										} else lower.entrySupport={};
									} else {
										constructed.entrySupport={}; // do not retain a rejected event or its candidate
									}
								}
								state.transitionSupport={};
							}
							// Terminal artwork usage, not an input to either physical solve.
							// Use the FINAL independently solved BG2 map (including any
							// imported structural relations or verified entry datum).
							S9xRemasterWitnessLowerWallAprons(lower,state.runtimeDungeonBg1HeightMap);
							S9xRemasterApplyRoomOffsets(state.activeProfile,0,lower.placements,state.runtimeDungeonBg1HeightMap,true);
							S9xRemasterApplyRoomOffsets(state.activeProfile,1,constructed.placements,state.runtimeDungeonHeightMap,true);
							state.dungeonRetainedBg2=std::move(placements);
							state.dungeonRetainedBg1=std::move(lowerPlacements);
							const RemasterDungeonFloorContext::Placement *bothPlacements[]={state.dungeonRetainedBg1->data(),state.dungeonRetainedBg2->data()};
							const RemasterDungeonHeightMap *bothMaps[]={&state.runtimeDungeonBg1HeightMap,&state.runtimeDungeonHeightMap};
							state.dungeonBoundary=S9xRemasterVisibleFace::roomBoundaryDatum(constructed.roomIndex,bothPlacements,bothMaps);
							roomTraceSolved=roomTrace && state.runtimeDungeonBg1HeightMap.roomIndex==constructed.roomIndex;
							if(dungeonFloor->diagonalWriters || dungeonFloor->diagonalFinalValueWriters) {
								state.dungeonClassificationInputs.reset();state.dungeonClassifiedArtworkStates.clear();
							} else S9xRemasterRememberDungeonClassification(*dungeonFloor,state);
							if(S9xRemasterDungeonSupportInputsOwned(*dungeonFloor))state.dungeonSolvedClassificationInputs=state.dungeonClassificationInputs;
#if !defined(ALTTP_TEST_PRE_ARTWORK_CACHE) && !defined(ALTTP_TEST_CLASSIFY_ARTWORK_REUSE) && !defined(ALTTP_TEST_DISABLE_GEOMETRY_REUSE)
							if(!state.transitionSupport.pending && constructed.entrySupport.cell<0 && lower.entrySupport.cell<0 &&
								!state.runtimeDungeonHeightMap.entrySupportConsumed && !state.runtimeDungeonBg1HeightMap.entrySupportConsumed &&
								!state.runtimeDungeonHeightMap.entryRelativeConnection && !state.runtimeDungeonBg1HeightMap.entryRelativeConnection &&
								state.dungeonClassificationInputs && state.dungeonClassificationInputs->valid &&
								!dungeonFloor->producerWrites && !dungeonFloor->placements && !dungeonFloor->peerProducerPlacements &&
								!dungeonFloor->peerShellMap && !dungeonFloor->peerShellPlacements && !dungeonFloor->supportRelations &&
								!dungeonFloor->peerCrestMap && !dungeonFloor->peerCrestPlacements &&
								!dungeonFloor->wallSupportRelations && !dungeonFloor->doorwaySupportRelations) {
#ifdef ALTTP_TEST_CACHE_STAGES
								auto &stages=S9xRemasterDungeonCacheStages();RemasterDungeonStageTimer stage(stages.storeMs,stages.stores);
#endif
								// Evict before allocation: the transient bound is three too.
								if(state.dungeonArtworkStates.size()>=RemasterState::dungeonSolvedCapacity)state.dungeonArtworkStates.erase(state.dungeonArtworkStates.begin());
								auto saved=std::make_unique<RemasterState::DungeonSolvedArtworkState>();saved->inputKey=key;
								saved->inputs=*state.dungeonClassificationInputs;
								saved->seed=seed;saved->ingress=dungeonFloor->ingress;
								saved->stairs=dungeonFloor->stairs;saved->stairCount=dungeonFloor->stairCount;saved->rise=state.activeProfile.upperFloorHeight;
								saved->bg1=state.runtimeDungeonBg1HeightMap;saved->bg2=state.runtimeDungeonHeightMap;
								saved->placements1=*state.dungeonRetainedBg1;saved->placements2=*state.dungeonRetainedBg2;
								saved->boundary=state.dungeonBoundary;
								state.dungeonArtworkStates.push_back(std::move(saved));
							}
#endif
						}
					}
					}
				}
			}
			if(!roomTrace && !residentStructure && completeSettled && runtimeInputsPublishable && state.runtimeDungeonHeightValid &&
				state.dungeonSnapshotValid && !state.transitionSupport.pending && !state.outgoingGeometry.valid &&
				!dungeonFloor->producerWrites && !dungeonFloor->placements && !dungeonFloor->supportRelations &&
				!dungeonFloor->wallSupportRelations && !dungeonFloor->doorwaySupportRelations && !dungeonFloor->peerShellMap &&
				!dungeonFloor->peerShellPlacements && !dungeonFloor->peerCrestMap && !dungeonFloor->peerCrestPlacements &&
				!dungeonFloor->peerProducerPlacements && !dungeonFloor->seedExportReceiver && state.dungeonRetainedBg1 && state.dungeonRetainedBg2 &&
				!dungeonFloor->diagonalWriters && !dungeonFloor->diagonalFinalValueWriters && !dungeonFloor->reachability &&
				state.runtimeDungeonBg1HeightMap.roomIndex==dungeonFloor->roomIndex && state.runtimeDungeonHeightMap.roomIndex==dungeonFloor->roomIndex &&
				state.runtimeDungeonBg1HeightMap.roomDiagnostics && state.runtimeDungeonHeightMap.roomDiagnostics) {
				auto structure=std::make_unique<RemasterDungeonRoomStructure>();
				const auto &bg1=state.runtimeDungeonBg1HeightMap,&bg2=state.runtimeDungeonHeightMap;
				const RemasterDungeonHeightMap *maps[]={bg1.withoutRoomOffsets?bg1.withoutRoomOffsets.get():&bg1,
					bg2.withoutRoomOffsets?bg2.withoutRoomOffsets.get():&bg2};
				const auto *tiles1=state.dungeonRetainedBg1->data(),*tiles2=state.dungeonRetainedBg2->data();
				const RemasterDungeonFloorContext::Placement *tiles[]={tiles1,tiles2};
				structure->publish(liveContext,state.dungeonSession,maps,tiles);
				structure->bg1Entry=state.runtimeBg1EntrySupport;
				for(int bg=0;bg<2;++bg) {
					state.dungeonInitialAppearance[bg]=std::make_unique<RemasterDungeonHeightMap>(*maps[bg]);
					state.dungeonInitialTiles[bg]=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>(
						bg?*state.dungeonRetainedBg2:*state.dungeonRetainedBg1);
				}
				state.dungeonStructure=std::move(structure);
				state.dungeonArtworkStates.clear();
				std::copy_n(dungeonFloor->constructedMaps,16384,state.dungeonAppearanceWords.begin());
				std::copy_n(dungeonFloor->graphics,65536,state.dungeonAppearanceGraphics.begin());
				state.dungeonAppearanceValid=true;
				residentStructure=true;
			}
			dungeonFloor=&liveContext;
			if(residentStructure && runtimeInputsPublishable) {
				liveContext.roomActorDatums=&state.dungeonStructure->actor;
				presentationContext=liveContext;
				residentActorSupport=hasRoomOffsets?&state.runtimeDungeonHeightMap:state.dungeonInitialAppearance[1].get();
				presentationContext.roomActorSupport=residentActorSupport;
				if(roomTrace || state.requestedRoomDiagnostics.load(std::memory_order_relaxed) || RemasterRecording::Global().Accepting()) {
					const RemasterDungeonRoomSeed current{liveContext.linkX,liveContext.linkY,uint8_t(liveContext.linkPlane&1)};
					const uint32_t node=(unsigned(current.plane)*488+(current.y&511))*497+(current.x&511);
					const bool sameOrigin=std::tie(current.x,current.y,current.plane)==
						std::tie(state.dungeonMovementSeed.x,state.dungeonMovementSeed.y,state.dungeonMovementSeed.plane);
					if(!state.dungeonMovementValid || !(state.dungeonMovementIngress==liveContext.ingress) ||
						std::memcmp(state.dungeonMovementAttributes.data(),liveContext.collisionAttributes,8192) ||
						(!sameOrigin && (!state.dungeonLiveReachability || (current.x&511)>496 || (current.y&511)>487 ||
						 !state.dungeonLiveReachability->equivalent(node)))) {
						state.dungeonLiveReachability=S9xRemasterBuildDungeonReachability(liveContext);
						state.dungeonMovementSeed=current;state.dungeonMovementValid=true;
						state.dungeonMovementIngress=liveContext.ingress;
						std::copy_n(liveContext.collisionAttributes,8192,state.dungeonMovementAttributes.begin());
					}
					presentationContext.reachability=state.dungeonLiveReachability;
				}
				auto &words=state.dungeonIncomingAppearanceWords;
				S9xRemasterReadDungeonPresentationWords(liveContext,words.data());
				presentationContext.currentRoomAppearance=true;
				presentationContext.constructedMaps=state.dungeonAppearanceWords.data();
				const bool wordsChanged=words!=state.dungeonAppearanceWords;
				const bool dependenciesChanged=state.dungeonObservedReplacements!=liveContext.replacementEvidence ||
					state.dungeonObservedGraphicsBase!=liveContext.graphicsBase || state.dungeonObservedBg1GraphicsBase!=liveContext.bg1GraphicsBase;
				if(!state.dungeonAppearanceValid || wordsChanged || dependenciesChanged ||
					!S9xRemasterDungeonGraphicsMatch(presentationContext,state.dungeonAppearanceGraphics.data())) {
					bool reusableScene=true;
					const bool inkOnly=state.dungeonAppearanceValid && !wordsChanged && !dependenciesChanged &&
						S9xRemasterRefreshDungeonInk(state,presentationContext,reusableScene);
					state.dungeonAppearanceWords=words;
					std::copy_n(liveContext.graphics,65536,state.dungeonAppearanceGraphics.begin());
					if(!inkOnly) {
					auto classify=presentationContext;classify.submodule=0;classify.module=7;
					classify.collisionAttributes=state.dungeonStructure->attributes.data();
					S9xRemasterRefreshDungeonAppearance(state,classify);
					}
					if(!inkOnly || !reusableScene) {
					state.staticRoomScene.reset();
					state.visibleFaceTemplateCache.reset();
					for(auto &p:state.dungeonProjection)if(p)p->invalidate();
					}
					state.dungeonAppearanceValid=true;
					// Retained tiles now describe appearance, not the classifier
					// cache's old input. Keep the solved proof separate and immutable.
					state.dungeonClassificationInputs.reset();
				}
				// Keep departure's final observed producers and live evidence current.
				state.dungeonObservedMaps=state.dungeonAppearanceWords;
				state.dungeonObservedReplacements=liveContext.replacementEvidence;
				state.dungeonObservedGraphicsBase=liveContext.graphicsBase;
				state.dungeonObservedBg1GraphicsBase=liveContext.bg1GraphicsBase;
				dungeonFloor=&presentationContext;
				immutableAppearance=true;
			}
			roomTimer.stop();
			RemasterLightingTrace::Scope applyTimer(&lightingTrace,RemasterLightingTrace::Apply);
			if (!reviewMap && runtimeInputsPublishable && state.runtimeDungeonHeightValid &&
				state.runtimeDungeonHeightMap.roomIndex == dungeonFloor->roomIndex)
				reviewMap = &state.runtimeDungeonHeightMap;
			if(state.outgoingGeometry.valid && state.outgoingGeometry.room==dungeonFloor->roomIndex)
				reviewMap=&state.previousRuntimeDungeonHeightMap;
			if(immutableAppearance && fullGeometry && reviewMap==&state.runtimeDungeonHeightMap &&
				state.dungeonRetainedBg1 && state.dungeonRetainedBg2 && !roomTrace) {
				projectedResident=S9xRemasterProjectResidentDungeonBg(frame,*dungeonFloor,state.runtimeDungeonBg1HeightMap,
					state.runtimeDungeonHeightMap,state.dungeonRetainedBg1->data(),state.dungeonRetainedBg2->data());
				if(projectedResident) {
					appliedDungeonHeightMap=reviewMap;
					S9xRemasterApplyDungeonActorHeights(frame,*dungeonFloor,*residentActorSupport);
				}
			}
			if(fullGeometry && !immutableAppearance && reviewMap==&state.runtimeDungeonHeightMap && runtimeInputsPublishable &&
				state.dungeonRetainedBg1 && state.dungeonRetainedBg2 && !state.outgoingGeometry.valid) {
				const auto &bg1=state.runtimeDungeonBg1HeightMap,&bg2=state.runtimeDungeonHeightMap;
				if(!state.staticRoomScene || !state.staticRoomScene->matches(*dungeonFloor,state.dungeonGeometryProfileKey,bg1,bg2)) {
					RemasterState::DungeonSolvedArtworkState *artwork=nullptr;
					if(!roomTrace)for(const auto &cached:state.dungeonArtworkStates) {
						// Diagnostics are immutable and freshly allocated by each solve.
						// A restore shares them; a matching digest alone proves nothing.
						if(cached->inputKey==state.runtimeDungeonHeightKey &&
							cached->bg1.roomDiagnostics==bg1.roomDiagnostics && cached->bg2.roomDiagnostics==bg2.roomDiagnostics &&
							cached->bg1.producerHashes==bg1.producerHashes && cached->bg2.producerHashes==bg2.producerHashes) {
							artwork=cached.get();break;
						}
					}
					if(artwork && artwork->scene && artwork->scene->matches(*dungeonFloor,state.dungeonGeometryProfileKey,bg1,bg2)) {
						state.staticRoomScene=artwork->scene;
						useStaticRoom=true;
					} else if(S9xRemasterStaticRoomEnabled() && dungeonFloor->module==7 &&
						(!dungeonFloor->submodule || (shutterResident && dungeonFloor->shutterRasterAligned))) {
						// Do not overwrite a scene retained by another artwork state.
						if(!state.staticRoomScene || state.staticRoomScene.use_count()!=1)
							state.staticRoomScene=std::make_shared<RemasterStaticRoomScene>();
						auto staticContext=*dungeonFloor;
					if(immutableAppearance)staticContext.collisionAttributes=state.dungeonStructure->attributes.data();
						useStaticRoom=state.staticRoomScene->prepare(staticContext,state.activeProfile,state.dungeonGeometryProfileKey,
							bg1,bg2,state.dungeonRetainedBg1->data(),state.dungeonRetainedBg2->data(),&state.dungeonBoundary);
						if(useStaticRoom && artwork)artwork->scene=state.staticRoomScene;
					}
				} else useStaticRoom=true;
				if(useStaticRoom) {
					appliedDungeonHeightMap=reviewMap;
					// This settled, same-room cache replaces BG projection only.
					// Apply the live actor pass before swapping the scene back out.
					S9xRemasterApplyDungeonActorHeights(frame,*dungeonFloor,residentActorSupport?*residentActorSupport:*reviewMap);
				}
			}
			// Solving/continuity above remains live even when inspection does not
			// consume projected geometry. Do not weaken cache input invalidation.
			if(fullGeometry && !useStaticRoom && !projectedResident) {
			const RemasterDungeonHeightMap *sourceRoomMap = nullptr;
			for (const RemasterDungeonHeightMap &map : state.activeDungeonHeightMaps)
				if (map.roomIndex == dungeonFloor->previousRoomIndex) sourceRoomMap = &map;
			if (!sourceRoomMap && state.previousRuntimeDungeonHeightMap.roomIndex == dungeonFloor->previousRoomIndex)
				sourceRoomMap = &state.previousRuntimeDungeonHeightMap;
			// Earliest departure still names the source as CURRENT room. Preserve
			// its frozen solve even if live attributes/plane are already changing.
			const bool departingCurrent=state.outgoingGeometry.valid && state.outgoingGeometry.room==dungeonFloor->roomIndex;
			if(departingCurrent){reviewMap=&state.previousRuntimeDungeonHeightMap;sourceRoomMap=nullptr;}
			RemasterDungeonFloorContext renderContext=*dungeonFloor;
			if(state.outgoingGeometry.valid){renderContext.retainedOutgoingMaps=state.outgoingFinalMaps.data();renderContext.retainedOutgoingRoom=state.outgoingGeometry.room;}
			// No destination writes own pixels during the pre-header departure.
			// Producer hash+flip still qualifies every frozen outgoing usage.
			if(departingCurrent){renderContext.submodule=0;renderContext.previousRoomIndex=0xffff;}
			const bool retainProjection=runtimeInputsPublishable && state.runtimeDungeonHeightValid &&
				!departingCurrent && (immutableAppearance || (!dungeonFloor->submodule && dungeonFloor->module==7)) &&
				reviewMap==&state.runtimeDungeonHeightMap && !state.outgoingGeometry.valid;
#if S9X_REMASTER_PROFILING
			if(lightingTrace.id)lightingTrace.projectionOutcome=retainProjection?1:2;
#endif
			if(!retainProjection) { for(auto &p:state.dungeonProjection)if(p)p->invalidate(); }
			else { for(auto &p:state.dungeonProjection)if(!p)p=std::make_unique<RemasterDungeonProjectionCache>(); }
			if (reviewMap && reviewMap->roomIndex == dungeonFloor->roomIndex)
			{
				appliedDungeonHeightMap = reviewMap;
				S9xRemasterApplyDungeonHeightMap(frame, renderContext, *reviewMap, sourceRoomMap,
					&dungeonHeightDiagnostics,1,retainProjection?state.dungeonProjection[1].get():nullptr);
			}
			else if (sourceRoomMap)
			{
				// Construction has no destination geometry yet, but the source
				// tiles are still on screen. Apply the retained source, with an
				// explicitly unknown destination, rather than dropping all bases.
				auto pending = std::make_unique<RemasterDungeonHeightMap>();
				pending->roomIndex = dungeonFloor->roomIndex;
				pending->offsets.fill(255); pending->hasRoomGeometry = true;
				S9xRemasterApplyDungeonHeightMap(frame,renderContext,*pending,sourceRoomMap,&dungeonHeightDiagnostics);
			}
			else
				S9xRemasterApplyDungeonFloorHeight(frame, *dungeonFloor,
					state.activeProfile.upperFloorHeight, nullptr);
			}
			// Continuity has the same ordering relative to BG1 application as on
			// full frames; inspection-only frames must maintain it too.
			if(pendingArrival)state.transitionSupport={};
			S9xRemasterRecordGroundedDungeonSupport(*dungeonFloor,rawContext,reviewMap,runtimeInputsPublishable,immutableAppearance,
				matchedSupportInputs.get());
			if(fullGeometry && !useStaticRoom && !projectedResident) {
			const bool departingCurrent=state.outgoingGeometry.valid && state.outgoingGeometry.room==dungeonFloor->roomIndex;
			RemasterDungeonFloorContext renderContext=*dungeonFloor;
			if(state.outgoingGeometry.valid){renderContext.retainedOutgoingMaps=state.outgoingFinalMaps.data();renderContext.retainedOutgoingRoom=state.outgoingGeometry.room;}
			if(departingCurrent){renderContext.submodule=0;renderContext.previousRoomIndex=0xffff;}
			const bool retainProjection=runtimeInputsPublishable && state.runtimeDungeonHeightValid &&
				!departingCurrent && (immutableAppearance || (!dungeonFloor->submodule && dungeonFloor->module==7)) &&
				reviewMap==&state.runtimeDungeonHeightMap && !state.outgoingGeometry.valid;
			if(departingCurrent)
				S9xRemasterApplyDungeonHeightMap(frame,renderContext,state.previousRuntimeDungeonBg1HeightMap,nullptr,nullptr,0);
			else if (runtimeInputsPublishable && (!reviewMap || reviewMap == &state.runtimeDungeonHeightMap) &&
				state.runtimeDungeonBg1HeightMap.roomIndex == dungeonFloor->roomIndex)
				S9xRemasterApplyDungeonHeightMap(frame,renderContext,state.runtimeDungeonBg1HeightMap,
					&state.previousRuntimeDungeonBg1HeightMap,nullptr,0,retainProjection?state.dungeonProjection[0].get():nullptr);
			else if (state.previousRuntimeDungeonBg1HeightMap.roomIndex == dungeonFloor->previousRoomIndex)
			{
				auto pending = std::make_unique<RemasterDungeonHeightMap>();
				pending->roomIndex=dungeonFloor->roomIndex;pending->offsets.fill(255);pending->hasRoomGeometry=true;
				S9xRemasterApplyDungeonHeightMap(frame,renderContext,*pending,&state.previousRuntimeDungeonBg1HeightMap,nullptr,0);
			}
			}
			S9xRemasterRetireOutgoingGeometry(*dungeonFloor,frame.width,frame.height);
		}
		if (dungeonFloor)
		{
			const char *tracePath = std::getenv("S9X_REMASTER_DUNGEON_HEIGHT_TRACE");
			// Lifecycle events only: camera and Link movement never log per frame.
			const uint64_t eventKey = state.runtimeDungeonHeightEpoch ^
				(uint64_t(dungeonFloor->roomIndex) << 32) ^ (uint64_t(dungeonFloor->submodule) << 24) ^
				(uint64_t(dungeonFloor->linkPlane) << 20) ^ (uint64_t(runtimeInputsPublishable) << 19) ^
				(uint64_t(dungeonFloor->collisionMode) << 8);
			if (tracePath && *tracePath && eventKey != state.dungeonTraceEventKey)
			{
				state.dungeonTraceEventKey = eventKey;
				std::ofstream trace(tracePath, std::ios::app);
				if (trace)
				{
					const RemasterDungeonHeightMap &map = appliedDungeonHeightMap ?
						*appliedDungeonHeightMap : state.runtimeDungeonHeightMap;
					trace << "{\"room\":" << dungeonFloor->roomIndex
						<< ",\"previous_room\":" << dungeonFloor->previousRoomIndex
						<< ",\"submodule\":" << unsigned(dungeonFloor->submodule)
						<< ",\"transition_flags\":" << unsigned(dungeonFloor->roomTransitionFlags)
						<< ",\"scroll\":[" << dungeonFloor->backgroundScrollX << ',' << dungeonFloor->backgroundScrollY << ']'
						<< ",\"link\":[" << dungeonFloor->linkX << ',' << dungeonFloor->linkY << ','
						<< unsigned(dungeonFloor->linkPlane) << ']'
						<< ",\"collision_mode\":" << unsigned(dungeonFloor->collisionMode)
						<< ",\"collision_pointer_present\":" << (dungeonFloor->collisionAttributes ? "true" : "false")
						<< ",\"room_inputs_publishable\":" << (runtimeInputsPublishable ? "true" : "false")
						<< ",\"rise\":" << unsigned(state.activeProfile.upperFloorHeight)
						<< ",\"profile_geometry_key\":" << state.dungeonGeometryProfileKey
						<< ",\"observed_input_key\":" << state.runtimeDungeonObservedInputKey
						<< ",\"published_map_key\":" << state.runtimeDungeonHeightKey
						<< ",\"solve_geometry_key\":" << state.runtimeDungeonSolveGeometryKey
						<< ",\"geometry_reuses\":" << state.dungeonGeometryReuseCount
						<< ",\"artwork_state_hits\":" << state.dungeonArtworkStateHits
						<< ",\"classified_changed_cells\":" << state.dungeonClassifiedChangedCells
						<< ",\"map_epoch\":" << state.runtimeDungeonHeightEpoch
						<< ",\"map_valid\":" << (state.runtimeDungeonHeightValid ? "true" : "false")
						<< ",\"map_room\":" << map.roomIndex
						<< ",\"published_runtime_map_room\":" << state.runtimeDungeonHeightMap.roomIndex
						<< ",\"geometry_source\":\"" << (appliedDungeonHeightMap &&
							appliedDungeonHeightMap != &state.runtimeDungeonHeightMap ? "compiled_profile_map" :
							appliedDungeonHeightMap ? "runtime_complete_tables" : "legacy_fallback") << "\""
						<< ",\"components\":" << map.componentCount
						<< ",\"constraints\":" << map.constraintCount
						<< ",\"conflicting_components\":" << map.conflictingComponentCount
						<< ",\"solved_plane_cells\":[" << map.solvedPlaneCells[0] << ',' << map.solvedPlaneCells[1] << ']'
						<< ",\"required_plane_cells\":[" << map.requiredPlaneCells[0] << ',' << map.requiredPlaneCells[1] << ']'
						<< ",\"unknown_plane_cells\":[" << map.unknownPlaneCells[0] << ',' << map.unknownPlaneCells[1] << ']'
						<< ",\"structural_conflicts\":" << map.structuralConflicts
						<< ",\"solved_wall_cells\":" << map.solvedWallCells
						<< ",\"unknown_wall_cells\":" << map.unknownWallCells
						<< ",\"applied\":{\"destination_pixels\":" << dungeonHeightDiagnostics.destinationPixels
						<< ",\"source_pixels\":" << dungeonHeightDiagnostics.sourcePixels
						<< ",\"destination_raised\":" << dungeonHeightDiagnostics.destinationRaisedPixels
						<< ",\"source_raised\":" << dungeonHeightDiagnostics.sourceRaisedPixels
						<< ",\"destination_unknown\":" << dungeonHeightDiagnostics.destinationUnknownPixels
						<< ",\"source_unknown\":" << dungeonHeightDiagnostics.sourceUnknownPixels << "}"
						<< ",\"stairs\":[";
					for (uint8_t i = 0; i < dungeonFloor->stairCount; i++)
					{
						if (i) trace << ',';
						const auto &stair = dungeonFloor->stairs[i];
						trace << "{\"xy\":[" << unsigned(stair.x) << ',' << unsigned(stair.y)
							<< "],\"table\":" << unsigned(stair.table)
							<< ",\"entry\":" << unsigned(stair.tableEntry)
							<< ",\"raw_high_side\":\"" << (stair.highIsNorth ? "north" : "south")
							<< "\",\"transformed_high_side\":\"" << (stair.highIsNorth ? "north" : "south")
							<< "\",\"orientation_transform\":\"none_runtime_table_is_displayed_handler\""
							<< ",\"changes_plane\":" << (stair.changesPlane ? "true" : "false") << '}';
					}
					trace << "]}\n";
				}
			}
		}
		if(fullGeometry && dungeonFloor && dungeonFloor->collisionMode)
			S9xRemasterProjectUnsupportedDungeonRoomBases(frame,*dungeonFloor,state.activeProfile);
		RemasterLightingTrace::Scope actorTimer(&lightingTrace,RemasterLightingTrace::Actors);
		if(immutableAppearance)dungeonFloor=&liveContext; // actor/capture context is the live game, not the projected producer map
		float overworldLinkBase=0;
		const bool hasOverworldLinkBase=fullGeometry && dungeonFloor && state.activeProfile.authoredOverworldOffsets &&
			S9xRemasterApplyOverworldLinkSupport(frame,*dungeonFloor,&overworldLinkBase,&state.activeProfile);
		if (fullGeometry && dungeonFloor && state.activeProfile.authoredOverworldOffsets && contextScrollX && contextScrollY)
			S9xRemasterApplyOverworldArmosSupport(frame, *dungeonFloor, (*contextScrollX)[1], (*contextScrollY)[1]);
		if(fullGeometry) {
		S9xRemasterAlignGeneratedSpriteParts(frame, dungeonFloor);
		// Compiled review geometry may render BGs but cannot attest actor floor
		// components. Dynamic assemblies consume only the current complete solve.
		S9xRemasterApplySpriteObstacles(frame,state.activeProfile,dungeonFloor,
			runtimeInputsPublishable && state.runtimeDungeonHeightValid && dungeonFloor &&
			state.runtimeDungeonHeightMap.roomIndex==dungeonFloor->roomIndex ?
			(residentActorSupport?residentActorSupport:&state.runtimeDungeonHeightMap) : nullptr);
		}
		if (hasScene) frame.mainPixels.swap(frame.scenePixels);
		S9xRemasterApplyBackdropFloors(state.activeProfile, frame);
		actorTimer.stop();
		const bool wallOrderEligible=dungeonWallOrderAligned && !state.activeLayerView;
		if(immutableAppearance)dungeonFloor=&presentationContext;
		// The admitted stair's script changes Link and the camera, not the
		// current room's visual rules. Normalize ONLY this BG visual pass and
		// only with native raster proof. Physical projection, actors, lighting
		// sources and captures keep their actual handler/plane/coordinates.
		const bool settledStairVisual=immutableAppearance && presentationContext.roomRasterAttested && presentationContext.roomRasterAligned &&
			S9xRemasterDungeonInRoomStair(presentationContext.module,presentationContext.submodule,presentationContext.constructionPhase);
		const bool useResidentModel=immutableAppearance && !roomTrace && fullGeometry && hasScene && dungeonFloor &&
			(!dungeonFloor->roomRasterAttested || dungeonFloor->roomRasterAligned) &&
			appliedDungeonHeightMap==&state.runtimeDungeonHeightMap && dungeonFloor->module==7 &&
			(!dungeonFloor->submodule || dungeonFloor->shutterRasterAligned || settledStairVisual);
		if(useResidentModel) {
			RemasterLightingTrace::Scope visibleTimer(&lightingTrace,RemasterLightingTrace::Visible);
			auto staticContext=*dungeonFloor;staticContext.collisionAttributes=state.dungeonStructure->attributes.data();
			if(settledStairVisual)staticContext.submodule=staticContext.constructionPhase=0;
			const auto &bg1=state.runtimeDungeonBg1HeightMap,&bg2=state.runtimeDungeonHeightMap;
			const auto *t0=state.dungeonRetainedBg1->data(),*t1=state.dungeonRetainedBg2->data();
			if(!state.staticRoomScene)state.staticRoomScene=std::make_shared<RemasterStaticRoomScene>();
			if(std::getenv("S9X_REMASTER_DISABLE_STATIC_CPU_CACHE"))state.staticRoomScene->valid=false;
			if(state.staticRoomScene->prepare(staticContext,state.activeProfile,state.dungeonGeometryProfileKey,
				bg1,bg2,t0,t1,&state.dungeonBoundary,true)) {
				state.staticRoomScene->publishResident(frame,staticContext,bg1,bg2,t0,t1,wallOrderEligible,dungeonWallSplitMain);
				useStaticRoom=true;
			}
		}
		if(useStaticRoom) {
			RemasterLightingTrace::Scope visibleTimer(&lightingTrace,RemasterLightingTrace::Visible);
			if(!useResidentModel)state.staticRoomScene->publish(frame,*dungeonFloor,wallOrderEligible,dungeonWallSplitMain,
				state.dungeonRetainedBg1->data(),state.dungeonRetainedBg2->data());
		}
		if(!useStaticRoom && fullGeometry && hasScene && dungeonFloor && runtimeInputsPublishable &&
			appliedDungeonHeightMap==&state.runtimeDungeonHeightMap &&
			state.runtimeDungeonHeightValid && state.dungeonRetainedBg1 && state.dungeonRetainedBg2) {
			if(!state.visibleFaceTemplateCache)state.visibleFaceTemplateCache=std::make_unique<RemasterVisibleFaceTemplateCache>();
			RemasterLightingTrace::Scope visibleTimer(&lightingTrace,RemasterLightingTrace::Visible);
			const size_t visibleBefore=frame.tileInstances.size();
			auto faceContext=*dungeonFloor;
			if(settledStairVisual)faceContext.submodule=faceContext.constructionPhase=0;
			if(immutableAppearance)faceContext.collisionAttributes=state.dungeonStructure->attributes.data();
			S9xRemasterApplyVisibleDungeonFaces(frame,faceContext,state.dungeonRetainedBg1->data(),
				state.dungeonRetainedBg2->data(),state.runtimeDungeonBg1HeightMap,state.runtimeDungeonHeightMap,
				state.visibleFaceTemplateCache.get(),state.dungeonGeometryProfileKey,nullptr,wallOrderEligible,dungeonWallSplitMain,&state.dungeonBoundary);
			lightingTrace.visibleFaces=frame.tileInstances.size()-visibleBefore;
		}
		if(roomTraceSolved) {
			std::unique_ptr<RemasterStaticRoomScene> reviewTraceScene;
			if(!useStaticRoom && roomTraceReviewMap && S9xRemasterStaticRoomEnabled()) {
				// A compiled review map can mask the production static-room path.
				// Trace the regenerated runtime maps independently of that override.
				reviewTraceScene=std::make_unique<RemasterStaticRoomScene>();
				roomTrace->stage("Review override: project regenerated runtime maps separately");
				if(!reviewTraceScene->prepare(*dungeonFloor,state.activeProfile,state.dungeonGeometryProfileKey,
					state.runtimeDungeonBg1HeightMap,state.runtimeDungeonHeightMap,state.dungeonRetainedBg1->data(),state.dungeonRetainedBg2->data(),&state.dungeonBoundary))
					reviewTraceScene.reset();
			}
			roomTrace->stage("Complete: compare placements, coverage and metadata");
			auto reportContext=*dungeonFloor;
			if(immutableAppearance)reportContext.reachability=state.dungeonLiveReachability;
			roomHeightJson=S9xRemasterRoomHeightReport(*roomTrace,reportContext,state.activeProfile,
				state.dungeonRetainedBg1->data(),state.dungeonRetainedBg2->data(),state.runtimeDungeonBg1HeightMap,
				state.runtimeDungeonHeightMap,useStaticRoom?state.staticRoomScene.get():reviewTraceScene.get(),emulatedFrame,roomTraceReviewMap,
				roomHeightRequest.roles,state.activeLayerView?nullptr:&frame,contextScrollX,contextScrollY,roomComposition,state.dungeonBoundary,
				immutableAppearance?state.dungeonStructure.get():nullptr);
		}
		RemasterRoomHeightTrace::current()=nullptr;
		if(dungeonFloor && (state.requestedRoomDiagnostics.load(std::memory_order_relaxed) || RemasterRecording::Global().Accepting()))
			S9xRemasterProjectRoomDiagnostics(frame,*dungeonFloor,appliedDungeonHeightMap,
				appliedDungeonHeightMap==&state.runtimeDungeonHeightMap ? &state.runtimeDungeonBg1HeightMap : nullptr,
				&state.previousRuntimeDungeonHeightMap,&state.previousRuntimeDungeonBg1HeightMap);
		if (fullGeometry && dungeonFloor) {
			RemasterLightingTrace::Scope offscreenTimer(&lightingTrace,RemasterLightingTrace::Offscreen);
			// A matching room/hash/flip does not attest a cached datum when the
			// current frame lacks publishable collision/geometry inputs. Apply
			// the same current-input contract to BOTH source planes, not only
			// the BG2 application path. No historical base rescue on interruption.
			const bool currentEmitterBases=runtimeInputsPublishable && state.runtimeDungeonHeightValid;
			S9xRemasterAppendOffscreenRoomLights(frame, *dungeonFloor, state.activeProfile,
				currentEmitterBases && state.runtimeDungeonHeightMap.roomIndex == dungeonFloor->roomIndex ? &state.runtimeDungeonHeightMap : nullptr,
				currentEmitterBases && state.runtimeDungeonBg1HeightMap.roomIndex == dungeonFloor->roomIndex ? &state.runtimeDungeonBg1HeightMap : nullptr,
				S9xRemasterHashTile);
		}
		if(immutableAppearance)dungeonFloor=&liveContext;
		if (fullGeometry && heldLamp)
		{
			RemasterHeldLampState lamp = *heldLamp;
			if(hasOverworldLinkBase)lamp.floorHeight=overworldLinkBase*frame.lightingCoordinateScale/255.0f;
			// Consume the existing actor-floor solve; do not infer floor from
			// Link's relief/priority or add generated sprite-part heights.
			if (dungeonFloor && appliedDungeonHeightMap && appliedDungeonHeightMap->hasPlaneOffsets)
			{
				const int32_t base = S9xRemasterLinkFloorHeight(*dungeonFloor, residentActorSupport?*residentActorSupport:*appliedDungeonHeightMap);
				if (base != 255) lamp.floorHeight = base * frame.lightingCoordinateScale / 255.0f;
			}
			RemasterFrameLight light;
			RemasterHeldLampSettings settings;
			// Retain the source identity at brightness zero so paused edits can restore it.
			if (S9xRemasterHeldLampLight(lamp, settings, light))
			{
				light.intensity = state.activeProfile.linkLampBrightness;
				frame.heldLampLightIndex = frame.lights.size();
				frame.lights.push_back(light);
			}
		}
		// Opt-in bounded chronology for lighting discontinuities. Ordinary runtime
		// has no file/field scan. Pair with presentation by sample order/room/camera.
		if (const char *path=std::getenv("S9X_REMASTER_STAIR_LIGHT_TRACE")) if(*path && dungeonFloor) {
			static std::string tracePath;static unsigned traceFrames=0;static bool traceArmed=false;
			if(tracePath!=path){tracePath=path;traceFrames=0;traceArmed=false;}
			// Do not spend the bounded window navigating to the staircase. Creating
			// the core file is also the frontend companion's opt-in start signal.
			if(!traceArmed && dungeonFloor->module==7 &&
				(dungeonFloor->submodule==8 || dungeonFloor->submodule==16))traceArmed=true;
			if(traceArmed && traceFrames<600) {
				std::ofstream trace(path,std::ios::app);
				if(trace) {
					std::map<RemasterTileContentId,const RemasterFrameAssetMetadata *> metadata;
					for(const auto &m:frame.assetMetadata)metadata[m.tileId]=&m;
					size_t visibleEmitters=0;const auto &pixels=frame.scenePixels.empty()?frame.mainPixels:frame.scenePixels;
					for(const auto &px:pixels)if(px.instanceId && px.instanceId<=frame.tileInstances.size() && px.tilePixel<64) {
						const auto found=metadata.find(frame.tileInstances[px.instanceId-1].tileId);
						if(found!=metadata.end()){const auto &m=*found->second;const auto &instance=frame.tileInstances[px.instanceId-1];const auto e=S9xRemasterEmissionSample(m,px.tilePixel,instance.hasPaletteArtwork ? instance.paletteRgb555[px.tilePixel] : frame.originalRgb555[&px-pixels.data()]);visibleEmitters+=m.hasEmission && e[3] && (e[0] || e[1] || e[2]);}
					}
					const unsigned sample = traceFrames++;
					trace<<"{\"event\":\""<<(sample==0?"stair_trace_start":"frame")<<"\",\"sample\":"<<sample
					 <<",\"room\":"<<dungeonFloor->roomIndex<<",\"module\":"<<int(dungeonFloor->module)
					 <<",\"submodule\":"<<int(dungeonFloor->submodule)<<",\"construction\":"<<int(dungeonFloor->constructionPhase)
					 <<",\"transition_flags\":"<<int(dungeonFloor->roomTransitionFlags)<<",\"collision\":"<<int(dungeonFloor->collisionMode)
					 <<",\"link\":["<<dungeonFloor->linkX<<','<<dungeonFloor->linkY<<','<<dungeonFloor->linkZ<<','<<int(dungeonFloor->linkPlane)
					 <<"],\"scroll\":["<<dungeonFloor->backgroundScrollX<<','<<dungeonFloor->backgroundScrollY
					 <<"],\"epoch\":"<<state.runtimeDungeonHeightEpoch<<",\"input_key\":"<<state.runtimeDungeonObservedInputKey
					 <<",\"map_key\":"<<state.runtimeDungeonHeightKey<<",\"scene_pixels\":"<<frame.scenePixels.size()
					 <<",\"profile_geometry_key\":"<<state.dungeonGeometryProfileKey<<",\"visible_emitting_pixels\":"<<visibleEmitters
					 <<",\"width\":"<<frame.width<<",\"height\":"<<frame.height<<",\"scale\":"<<frame.lightingCoordinateScale
					 <<",\"original\":"<<frame.originalSceneContribution<<",\"bounces\":"<<int(frame.indirectBounceCount)
					 <<",\"emitter_lifecycle\":"<<S9xRemasterRoomEmitterLifecycle(*dungeonFloor)<<",\"lights\":[";
					for(size_t n=0;n<frame.lights.size();n++){if(n)trace<<',';const auto &l=frame.lights[n];trace<<'['<<l.x<<','<<l.y<<','<<l.z<<','<<l.radius<<','<<l.intensity<<']';}
					trace<<"]}\n";
				}
			}
		}
		if (state.frameCaptureActive)
		{
			if (!state.animationCapture.frameCount)
			{
				state.activeFramePath = S9xRemasterCaptureLocationPath(state.activeFramePath,
					dungeonFloor && dungeonFloor->verifiedAlttpRom, dungeonFloor && dungeonFloor->indoors,
					dungeonFloor ? dungeonFloor->roomIndex : 0, dungeonFloor ? dungeonFloor->linkX : 0,
					dungeonFloor ? dungeonFloor->linkY : 0);
				// The retained animation packet is the FIRST frame, not the last.
				// Snapshot pointer-backed inputs/profile/map at that same boundary.
				state.animationDungeonEvidence=S9xRemasterPinDungeonCaptureEvidence(dungeonFloor,
					state.activeProfile,appliedDungeonHeightMap,state.runtimeDungeonHeightKey,
					state.runtimeDungeonHeightEpoch,runtimeInputsPublishable,true,
					appliedDungeonHeightMap==&state.runtimeDungeonHeightMap?&state.runtimeDungeonBg1HeightMap:
					appliedDungeonHeightMap==&state.previousRuntimeDungeonHeightMap?&state.previousRuntimeDungeonBg1HeightMap:nullptr);
				if(overworldCapture)state.animationOverworldEvidence=std::make_unique<RemasterOverworldCapture>(*overworldCapture);
			}
			S9xRemasterAddAnimationCaptureFrame(state.animationCapture, frame);
			if (state.animationCapture.frameCount >= state.activeFrameCount)
			{
				RemasterFrame captured = S9xRemasterFinishAnimationCapture(std::move(state.animationCapture));
				std::vector<uint8_t> bytes;
				if (S9xSerializeRemasterFrame(captured, bytes) &&
					S9xRemasterWriteUniqueCapture(bytes, state.activeFramePath, state.lastWrittenCapturePath))
				{
					result |= RemasterCaptureFrame;
					const auto &capturedProfile=state.animationDungeonEvidence?state.animationDungeonEvidence->profile:state.activeProfile;
					if(!RemasterSpriteSupportPacket::write(state.lastWrittenCapturePath,bytes,captured,capturedProfile))
						std::fprintf(stderr,"Resident actor evidence write failed: %s\n",state.lastWrittenCapturePath.c_str());
					if(state.animationOverworldEvidence && !state.animationOverworldEvidence->Write(state.lastWrittenCapturePath))
						std::fprintf(stderr,"Overworld input sidecar write failed: %s\n",state.lastWrittenCapturePath.c_str());
					if (state.animationDungeonEvidence){const auto &e=*state.animationDungeonEvidence;
						S9xRemasterWriteDungeonCaptureEvidence(state.lastWrittenCapturePath,e.context,e.profile,
							e.map.get(),e.key,e.epoch,e.publishable,e.bg1DatumMap.get());}
				}
				state.frameCaptureActive = false;
				state.animationDungeonEvidence.reset();
				state.animationOverworldEvidence.reset();
			}
		}
		// Bounded opt-in chronology at the SAME finalized packet boundary as
		// regular capture: stock/scene restored, actor geometry and sources done.
		if(dungeonFloor)if(const char *path=std::getenv("S9X_REMASTER_DUNGEON_SCROLL_CAPTURE"))if(*path) {
			static std::string prefix;static unsigned count=0,crossings=0;static bool armed=false,wasScroll=false;
			if(prefix!=path){prefix=path;count=0;crossings=0;armed=false;wasScroll=false;}
			const bool scroll=S9xRemasterDungeonScrollCaptureEligible(*dungeonFloor);
			// Two separately bounded crossings with one opt-in launch; return
			// through the opposite door need not fit the first two-second window.
			if(scroll && !wasScroll && !armed && crossings<2){armed=true;count=0;crossings++;}
			wasScroll=scroll;
			if(armed && count<120) {
				std::ostringstream name;name<<prefix<<"-crossing"<<crossings<<'-'<<std::setw(3)<<std::setfill('0')<<count++<<".s9xrmf";
				// Never overwrite another process's evidence at the same prefix.
				bool exists=false;for(const char *suffix:{"",".profile.toml",".dungeon.json",".dungeon-input.bin",".dungeon-templates.bin",".terrain-input.bin",".sprite-input.bin",".dungeon-ingress.bin",RemasterSpriteSupportPacket::suffix})
					exists|=std::ifstream(name.str()+suffix).good();
				std::vector<uint8_t> bytes;std::string written;
				if(!exists && S9xSerializeRemasterFrame(frame,bytes) && S9xRemasterWriteUniqueCapture(bytes,name.str(),written)) {
					if(!RemasterSpriteSupportPacket::write(written,bytes,frame,state.activeProfile))
						std::fprintf(stderr,"Resident actor evidence write failed: %s\n",written.c_str());
					S9xRemasterWriteDungeonCaptureEvidence(written,*dungeonFloor,state.activeProfile,
						appliedDungeonHeightMap,state.runtimeDungeonHeightKey,state.runtimeDungeonHeightEpoch,runtimeInputsPublishable,
						appliedDungeonHeightMap==&state.runtimeDungeonHeightMap?&state.runtimeDungeonBg1HeightMap:
						appliedDungeonHeightMap==&state.previousRuntimeDungeonHeightMap?&state.previousRuntimeDungeonBg1HeightMap:nullptr);
				}
				if(count==120)armed=false;
			}
		}
		// Independent of spriteObstacleSupport/settled submodule and legacy
		// sidecars. Freeze exact completed results and inputs before publishing.
		if (RemasterRecording::Global().Accepting()) {
			try {
				if(!state.recordingProfile)state.recordingProfile=std::make_shared<const RemasterProfile>(state.activeProfile);
				RemasterRecording::Packet packet;packet.frame=frame;packet.profile=state.recordingProfile;
				packet.session=state.dungeonSession;packet.epoch=state.runtimeDungeonHeightEpoch;packet.emulatedFrame=emulatedFrame;
				packet.evidence=RemasterRecording::Evidence(dungeonFloor,appliedDungeonHeightMap,
					state.runtimeDungeonBg1HeightMap.roomIndex!=0xffff?&state.runtimeDungeonBg1HeightMap:nullptr,
					state.previousRuntimeDungeonHeightMap.roomIndex!=0xffff?&state.previousRuntimeDungeonHeightMap:nullptr,
					state.previousRuntimeDungeonBg1HeightMap.roomIndex!=0xffff?&state.previousRuntimeDungeonBg1HeightMap:nullptr,
					runtimeInputsPublishable,state.runtimeDungeonHeightKey,state.outgoingGeometry.session,state.outgoingGeometry.room,
					recordingScrollX?recordingScrollX:contextScrollX,recordingScrollY?recordingScrollY:contextScrollY);
				// Overworld adapter is already value-owned at this same boundary.
				RemasterRecording::U8(packet.evidence,overworldCapture!=nullptr);
				if(overworldCapture) {
					RemasterRecording::Blob(packet.evidence,overworldCapture->bytes);
					RemasterRecording::String(packet.evidence,overworldCapture->metadata);
					RemasterRecording::U32(packet.evidence,uint32_t(overworldCapture->sections.size()));
					for(const auto &section:overworldCapture->sections){RemasterRecording::String(packet.evidence,section.name);RemasterRecording::U64(packet.evidence,section.offset);RemasterRecording::U64(packet.evidence,section.size);RemasterRecording::U64(packet.evidence,section.hash);}
				}
				RemasterRecording::Global().Submit(std::move(packet));
			} catch(const std::exception &e) { RemasterRecording::Global().Fail(e.what()); }
		}
		if (completedFrame)
			*completedFrame = frame;
		if (state.liveFramesActive)
		{
			if(state.requestedContextRoom.exchange(false)) {
				auto room=std::make_shared<RemasterContextRoomCapture>();
				room->packet=frame;room->session=state.dungeonSession;room->generation=++state.contextRoomGeneration;
				if(dungeonFloor) {
					const auto &c=*dungeonFloor;room->room=c.roomIndex;
					room->settled=c.verifiedAlttpRom && c.indoors && c.module==7 && c.submodule==0 && c.constructionPhase==0 && c.roomTransitionFlags==0;
					room->supported=state.contextRoomFormatSupported && c.constructedMaps && c.graphics && c.bg1GraphicsBase!=0xffff;
					room->bases={c.bg1GraphicsBase,c.graphicsBase};
					if(room->supported){std::copy_n(c.constructedMaps,16384,room->maps.begin());std::copy_n(c.graphics,65536,room->graphics.begin());}
				}
				state.completedContextRoom=std::move(room);
			}
			state.completedDungeonEvidence = (frame.spriteObstacleSupport || (dungeonFloor && dungeonFloor->replacementEvidence.available)) ?
				S9xRemasterPinDungeonCaptureEvidence(dungeonFloor,state.activeProfile,nullptr,
					state.runtimeDungeonHeightKey,state.runtimeDungeonHeightEpoch,runtimeInputsPublishable,false) : nullptr;
			if (state.completedDungeonEvidence && !state.completedEvidenceProfile)
				state.completedEvidenceProfile=std::make_shared<const RemasterProfile>(state.activeProfile);
			state.completedFrame = std::move(frame);
			state.completedFrameAvailable = true;
		}
		lightingTimer.stop();
		if(lightingTrace.id){lightingTrace.producerEnd=RemasterLightingTrace::now();if(RemasterLightingTrace::memoryEnabled())lightingTrace.footprintBytes=RemasterLightingTrace::footprint();}
		lightingTrace.epochAfter=state.runtimeDungeonHeightEpoch;
		lightingTrace.inputKey=state.runtimeDungeonObservedInputKey;
		lightingTrace.profileKey=state.dungeonGeometryProfileKey;
		lightingTrace.width=uint32_t(screenWidth);lightingTrace.height=uint32_t(screenHeight);
		lightingTrace.restores=state.dungeonArtworkStateHits-traceRestores;
		lightingTrace.dependencyReuses=state.dungeonGeometryReuseCount-traceReuses;
		lightingTrace.hiddenPixels=state.liveFramesActive?state.completedFrame.hiddenEmitters.size():frame.hiddenEmitters.size();
#if S9X_REMASTER_PROFILING
		if(lightingTrace.id) {
			const auto &instances=state.liveFramesActive?state.completedFrame.tileInstances:frame.tileInstances;
			lightingTrace.instanceCount=uint32_t(instances.size());
			lightingTrace.instanceBytes=uint32_t(instances.size()*sizeof(RemasterFrameTileInstance));
		}
#endif
		RemasterLiveTrace::producer(lightingTrace);
		if(completedFrame)completedFrame->lightingTrace=lightingTrace;
		if(state.liveFramesActive)state.completedFrame.lightingTrace=lightingTrace;
	}
	else if (state.frameCaptureActive)
	{
		state.frameCaptureActive = false;
		state.animationCapture = RemasterAnimationCapture();
		state.animationDungeonEvidence.reset();
		state.animationOverworldEvidence.reset();
	}
	if(roomHeightReport) {
		const bool success=!roomHeightJson.empty();
		roomHeightReport(std::move(roomHeightJson),success?nullptr:roomHeightError);
	}
	return result;
}

inline void S9xRemasterSetTilePixel (uint8_t tilePixel)
{
	S9xRemasterState().currentTilePixel = tilePixel;
}

inline void S9xRemasterObserveBackgroundPixel(size_t offset,uint8_t depth)
{
	auto &s=S9xRemasterState();
	if(s.scenePass || !s.currentTileHashValid || s.currentSource!=RemasterSourceType::Background ||
		s.currentSourceIndex>1 || s.currentTilePixel>=64)return;
	const unsigned n=(s.currentSubscreen?2:0)+s.currentSourceIndex;
	if(offset>=s.observedBgPixels[n].size() || depth<=s.observedBgDepth[n][offset])return;
	s.observedBgDepth[n][offset]=depth;
	s.observedBgPixels[n][offset]={S9xRemasterCurrentOwner,static_cast<uint32_t>(s.tileInstances.size()),s.currentTilePixel};
}

inline void S9xRemasterWriteOwner (size_t offset)
{
	RemasterState &state = S9xRemasterState();
	if (state.scenePass)
	{
		if (offset < state.scenePixels.size())
			state.scenePixels[offset] = {S9xRemasterCurrentOwner,
				state.currentTileHashValid ? static_cast<uint32_t>(state.tileInstances.size()) : 0,
				state.currentTileHashValid ? state.currentTilePixel : uint8_t(0xff)};
		return;
	}
	if (S9xRemasterCurrentOwners)
		S9xRemasterCurrentOwners[offset] = S9xRemasterCurrentOwner;

	if (state.inventoryActive && offset < state.mainTileHashes.size())
		(state.currentSubscreen ? state.subTileHashes : state.mainTileHashes)[offset] =
			state.currentTileHashValid ? state.currentTileHash : UINT64_C(0);
	if (S9xRemasterFramePacketActive() && offset < state.mainInstanceIds.size())
	{
		(state.currentSubscreen ? state.subInstanceIds : state.mainInstanceIds)[offset] =
			state.currentTileHashValid ? static_cast<uint32_t>(state.tileInstances.size()) : 0;
		(state.currentSubscreen ? state.subTilePixels : state.mainTilePixels)[offset] =
			state.currentTileHashValid ? state.currentTilePixel : 0xff;
	}
}

inline const uint32_t *S9xRemasterMainOwners (void)
{
	const RemasterState &state = S9xRemasterState();
	return state.mainOwners.empty() ? nullptr : state.mainOwners.data();
}

#undef S9X_REMASTER_OBSERVED_REASON

#endif
