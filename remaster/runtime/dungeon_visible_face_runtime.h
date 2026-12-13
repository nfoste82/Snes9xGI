#ifndef S9X_REMASTER_DUNGEON_VISIBLE_FACE_RUNTIME_H
#define S9X_REMASTER_DUNGEON_VISIBLE_FACE_RUNTIME_H

#include "dungeon_visible_face.h"
#include "dungeon_visible_face_templates.h"
#include "frame.h"
#include "dungeon_wall_band.h"
#include "dungeon_out_of_bounds.h"
#include <unordered_map>

#define REMASTER_VISIBLE_ROOM_CANDIDATES 1
struct RemasterVisibleFaceCandidate {
	int section=-1,axis=-1,down=0,family=0;
	std::array<int,6> footprint={}; bool ambiguous=false;
};
struct RemasterVisibleFaceLocalInput {
	std::array<int16_t,64> height={};
	RemasterDungeonFloorContext::Surface surface={};
	bool hasHeight=false,hflip=false,vflip=false,ambiguous=false;
	bool operator==(const RemasterVisibleFaceLocalInput &b)const {
		return height==b.height && surface==b.surface && hasHeight==b.hasHeight &&
			hflip==b.hflip && vflip==b.vflip && ambiguous==b.ambiguous;
	}
};
// Only values consumed by the visual graph. In particular this is NOT a
// physical epoch (which also changes with actor support/plane). Compared in
// the existing complete placement recognition scan, without hashing memory or
// retaining profile/frame/diagnostic pointers.
struct RemasterVisibleFaceSupportInput {
	std::array<int,2> owner={},base={},floorId={},floorBase={},structuralBase={};
	std::array<uint8_t,2> collision={},flags={};
	bool ordinaryFloorProducer=false,qualifiedReachability=false;
	RemasterDungeonPlacedFloorSupport placedFloor;
	bool operator==(const RemasterVisibleFaceSupportInput &b)const {
		return owner==b.owner && base==b.base && floorId==b.floorId &&
			floorBase==b.floorBase && structuralBase==b.structuralBase && collision==b.collision && flags==b.flags &&
			ordinaryFloorProducer==b.ordinaryFloorProducer && qualifiedReachability==b.qualifiedReachability && placedFloor==b.placedFloor;
	}
};
struct RemasterVisibleFaceSolvedCell {
	uint64_t mask=UINT64_MAX;
	int base=0,component=-1;
	RemasterVisualClaimStatus status=RemasterVisualClaimStatus::Unsupported;
	bool frame=false;
};
// Only already-proved competing downhill seams are eligible for ordering.
// Masks use displayed tangent lanes, not canonical art coordinates.
struct RemasterVisibleWallCompetition {
	int cell,dir;
	uint8_t lanes;
};
struct RemasterVisibleWallAnchor {int node,plane,owner,cell;bool qualified=false;};

// Allow a continuous wall to use a separate, verified floor on each plane.
// A ROM ownership join alone supplies no signed height relation. Two planes
// claiming the same wall foot, or two owners on one plane, stay ambiguous.
template<class Root,class IsFrame>
inline std::vector<bool> S9xRemasterAgreeingWallAnchors(const S9xRemasterVisibleFace::Result &solution,
	const std::vector<RemasterVisibleWallAnchor> &anchors,Root root,IsFrame isFrame)
{
	struct Evidence {std::array<int,2> owners={-1,-1};bool valid=true;};
	const auto size=solution.status.size();
	std::vector<Evidence> evidence(size);
	std::vector<uint8_t> nodePlanes(size);
	for(const auto &a:anchors) {
		auto &e=evidence[root(a.node)];auto &owner=e.owners[a.plane];
		nodePlanes[a.node]|=1<<a.plane;
		e.valid &= a.qualified && nodePlanes[a.node]!=3 && (owner<0 || owner==a.owner);
		owner=a.owner;
	}
	std::vector<bool> agree(size);
	for(size_t n=0;n<size;n++) {
		const int r=root(n);auto &e=evidence[r];
		e.valid &= !isFrame(n) && solution.status[n]==S9xRemasterVisibleFace::Status::Solved && solution.component[n]==solution.component[r];
	}
	for(size_t n=0;n<size;n++)agree[n]=evidence[n].valid && evidence[n].owners[0]>=0 && evidence[n].owners[1]>=0;
	return agree;
}
struct RemasterStaticWallOrderModel;
inline bool S9xRemasterExperimentalTileWalls() {
	static const bool enabled=[] {
		const char *v=std::getenv("S9X_REMASTER_EXPERIMENTAL_TILE_WALLS");return v && v[0]=='1' && v[1]=='\0';
	}();
	return enabled;
}
// Bounded, value-owned scratch for one current room. No frame/profile pointers
// survive a call. Reused capacities avoid frame-sized allocation/zeroing churn.
struct RemasterVisibleFaceScratch {
	std::array<std::array<uint64_t,4096>,2> exposed={},sheets={};
	std::array<std::array<int,4096>,2> bases={};
	std::array<std::array<uint32_t,4096>,2> checked={};
	std::array<std::array<bool,4096>,2> matches={};
	std::vector<RemasterFramePixel> selected;
};
struct RemasterVisibleFaceSolutionCache {
	// One entry, no per-room growth. All arrays are value owned. Exposure is
	// compared after the already-required current raster/source validation.
	bool valid=false;
	uint16_t room=0xffff;
	uint64_t romIdentity=0;
	std::array<std::array<RemasterDungeonFloorContext::Placement,4096>,2> placements;
	std::array<std::array<RemasterVisibleFaceSupportInput,4096>,2> support;
	std::array<std::array<uint64_t,4096>,2> exposed={},sheets={};
	std::array<std::array<int,4096>,2> exposureBase={};
	std::array<std::array<RemasterVisibleFaceSolvedCell,4096>,2> cells;
	std::vector<RemasterVisibleWallCompetition> competitions;
	std::vector<int8_t> ordering;
};
// Uncached callers already allocate the larger candidate workspace. Its lifetime
// ends before solved-cell projection; reuse that storage, not another room array.
union RemasterVisibleFaceWorkspace {
	std::array<std::array<RemasterVisibleFaceCandidate,4096>,2> candidates;
	std::array<std::array<RemasterVisibleFaceSolvedCell,4096>,2> cells;
	RemasterVisibleFaceWorkspace():candidates{} {}
	~RemasterVisibleFaceWorkspace() {}
};
struct RemasterVisibleFaceTemplateCache {
	bool valid=false;
	std::array<std::array<uint16_t,4096>,2> words={};
	std::array<uint8_t,12876> rom={};
	std::array<S9xRemasterVisibleFace::RoomSections,2> sections;
	// Canonical 8192-placement local recognition only. Exposure, occupied
	// owners, collision, graph contacts and solved bases remain frame-local.
	bool modelValid=false;
	std::array<std::array<RemasterVisibleFaceLocalInput,4096>,2> local;
	std::array<std::array<RemasterVisibleFaceCandidate,4096>,2> candidates;
	size_t modelBuilds=0,modelHits=0;
	std::unique_ptr<RemasterVisibleFaceSolutionCache> solved;
	std::unique_ptr<RemasterVisibleFaceScratch> scratch;
	size_t preparationHits=0,preparationMisses=0,graphBuilds=0,oobBuilds=0,solutionAllocations=0;
	bool staticRoomValid=false;
	uint64_t staticProfile=0;
	std::array<std::shared_ptr<const std::array<uint8_t,4096>>,2> staticAuthoredOffsets;
	std::shared_ptr<const RemasterDungeonHeightMap::PlacedFloorSupport> staticPlacedFloor;
	std::array<std::shared_ptr<const RemasterDungeonHeightMap::WallFloorOwners>,2> staticWallFloorOwners;
	std::array<std::shared_ptr<const RemasterRoomDiagnostics>,2> staticDatums;
	std::array<bool,2> staticQualifiedReachability{};
	std::array<uint8_t,8192> staticCollision={};
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
	// Last complete solve, diagnostic only (never reused as input/ownership).
	struct CellResult { int base=INT_MIN,owner=-1,plane=-1; uint8_t status=0; int claimRoot=-1; };
	struct ContactClaim {
		S9xRemasterVisibleFace::Contact edge;
		uint8_t rawSamples=0;
		// 0 admitted, 1 no shared facing, 2 frame floorward (datum-only),
		// 3 different corner family, 4 no common face mask, 5 clipped ceiling,
		// 6 no cross-BG structural continuity, 7 incompatible face direction,
		// 8 observed competing wall in front, 9 competing order unknown,
		// 10 terminal fold (never an owner-graph edge).
		uint8_t reason=0;
		bool admitted=false;
	};
	std::vector<ContactClaim> diagnosticClaims;
	std::vector<std::array<int,3>> diagnosticSectionUnions;
	std::array<std::array<CellResult,4096>,2> result;
	std::vector<S9xRemasterVisibleFace::Contact> diagnosticContacts;
	std::vector<std::pair<int,int>> diagnosticCells;
	std::vector<S9xRemasterVisibleFace::FloorContact> diagnosticFloors;
	std::vector<S9xRemasterVisibleFace::DatumContact> diagnosticDatums;
	std::vector<std::array<int,4>> diagnosticOwners;
	S9xRemasterVisibleFace::RoomBoundaryDatum diagnosticBoundary;
	S9xRemasterVisibleFace::EquationTrace diagnosticEquations;
	// bg/cell pairs, direction, admitted; actual observed coverage of both
	// facing edges, transformed flips, ambiguous/source channel presence.
	std::vector<std::array<uint64_t,15>> diagnosticSheetJoins;
#endif
};

// A strict same-main-pass comparison of both placements' actual ink, or
// attested exclusive main/sub membership confirmed by both stock owners. A
// foreground object, a scene-only donor, a tie, or missing/clipped evidence is
// not proof of relative order. A known main/scene wall winner must agree with
// the retained depths; the scene can use different composition in lamp mode.
template<class Tile>
inline int8_t S9xRemasterVisibleWallOrder(const RemasterFrame &frame,
	const RemasterDungeonFloorContext &c, const RemasterDungeonFloorContext::Placement *const *tiles,
	const std::array<std::array<uint16_t,4096>,2> &words, const RemasterVisibleWallCompetition &test, Tile accept,
	int8_t splitMain=-1)
{
	if(!frame.width || frame.mainPixels.empty())return -1;
	const int cell=test.cell,dir=test.dir;
	int8_t winner=-1;
	for(int k=0;k<8;k++)if(test.lanes&(1<<k)) {
		const int x=dir<2?k:dir==2?7:0,y=dir>=2?k:dir==0?7:0;
		const int sx=(cell%64*8+x-c.backgroundScrollX)&511,sy=(cell/64*8+y-c.backgroundScrollY)&511;
		if(sx>=int(frame.width) || sy>=int(frame.height))return -1;
		const size_t at=sy*frame.width+sx;
		if(at>=frame.mainPixels.size() || at>=frame.scenePixels.size())return -1;
		auto matches=[&](const RemasterFramePixel &p,int bg) {
			if(!p.instanceId || p.instanceId>frame.tileInstances.size() || p.tilePixel>=64)return false;
			const auto &i=frame.tileInstances[p.instanceId-1];const auto &t=tiles[bg][cell];const auto word=words[bg][cell];
			return i.source==RemasterSourceType::Background && i.sourceIndex==bg &&
				p.owner>>24==uint32_t(RemasterSourceType::Background) && ((p.owner>>16)&255)==unsigned(bg) &&
				i.tileId.hash==t.tileHash && i.tileNumber==(word&1023) && i.palette==((word>>10)&7) &&
				(!S9xRemasterDungeonShutterHandler(c) || i.ppuPriority==((word>>13)&1)) &&
				i.hFlip==t.hflip && i.vFlip==t.vflip &&
				p.tilePixel==(t.vflip?7-y:y)*8+(t.hflip?7-x:x);
		};
		auto depth=[&](int pass){return at<frame.observedBgDepth[pass].size()?frame.observedBgDepth[pass][at]:0;};
		const bool split=splitMain==0 || splitMain==1;
		const int rear=split?1-splitMain:-1;
		if(split && (depth(rear) || depth(2+splitMain)))return -1;
		for(int bg=0;bg<2;bg++) {
			const int pass=bg==rear?bg+2:bg;
			if(at>=frame.observedBgPixels[pass].size() || !depth(pass))return -1;
			const auto &px=frame.observedBgPixels[pass][at];
			if(!matches(px,bg) || !accept(px,frame.tileInstances[px.instanceId-1]))return -1;
		}
		int8_t front=splitMain;
		if(split) {
			const auto &main=frame.mainPixels[at];
			if(!matches(main,front) || at>=frame.subPixels.size() || !matches(frame.subPixels[at],rear))return -1;
			const auto &sub=frame.subPixels[at];
			const auto &scene=frame.scenePixels[at];
			if(scene.owner>>16==(0x0200u|unsigned(rear)))return -1;
			const auto same=[&](const auto &a,const auto &b){return a.owner==b.owner &&
				frame.tileInstances[a.instanceId-1].tileId==frame.tileInstances[b.instanceId-1].tileId;};
			if(!same(main,frame.observedBgPixels[front][at]) || !same(sub,frame.observedBgPixels[2+rear][at]) ||
				!accept(sub,frame.tileInstances[sub.instanceId-1]))return -1;
		} else {
			const auto a=depth(0),b=depth(1);
			if(a==b)return -1;
			front=a>b?0:1;
		}
		if((winner>=0 && winner!=front) ||
			matches(frame.mainPixels[at],1-front) || matches(frame.scenePixels[at],1-front) ||
			(!matches(frame.mainPixels[at],front) && !matches(frame.scenePixels[at],front)))return -1;
		for(const auto *px:{&frame.mainPixels[at],&frame.scenePixels[at]})
			if(matches(*px,front) && !accept(*px,frame.tileInstances[px->instanceId-1]))return -1;
		winner=front;
	}
	return winner;
}
inline int8_t S9xRemasterVisibleWallOrder(const RemasterFrame &frame,
	const RemasterDungeonFloorContext &c, const RemasterDungeonFloorContext::Placement *const *tiles,
	const std::array<std::array<uint16_t,4096>,2> &words,const RemasterVisibleWallCompetition &test,int8_t splitMain=-1)
{
	return S9xRemasterVisibleWallOrder(frame,c,tiles,words,test,
		[](const RemasterFramePixel &,const RemasterFrameTileInstance &){return true;},splitMain);
}

#include "dungeon_static_wall_order.h"
// Value-owned invocation-local subset. Annotation grows tileInstances, so even
// placement-height sources must not retain pointers into that vector.
struct RemasterVisibleFaceSource {
	std::array<int16_t,64> height={};
	RemasterTileRole tileRole=RemasterTileRole::Unknown;
	bool hasHeight=false,hasNormals=false;
};
inline RemasterVisibleFaceSource S9xRemasterVisibleFaceSourceAt(const RemasterFrame &frame,uint32_t id,
	const RemasterFrameAssetMetadata *m) {
	const auto &i=frame.tileInstances[id-1];RemasterVisibleFaceSource s;
	if(m) {
		s={m->height,m->tileRole,m->hasHeight,m->hasNormals};
		const RemasterGeometryLayers *g=nullptr;
		if(m->geometryByFlip)g=&m->flipGeometry[S9xRemasterGeometryFlipIndex(i.hFlip,i.vFlip)];
		else if(m->geometryByFacing && i.geometryFacing>=1 && i.geometryFacing<=4)g=&m->facingGeometry[i.geometryFacing-1];
		if(g){if(g->hasHeight){s.height=g->height;s.hasHeight=true;}if(g->hasNormals)s.hasNormals=true;}
	}
	s.tileRole=S9xRemasterResolveInstanceTileRole(s.tileRole,i);
	if(!S9xRemasterInstanceGeometryUnresolved(i)) {
		if(i.hasPlacementHeight){s.height=i.placementHeight;s.hasHeight=true;}
		if(i.hasPlacementNormals)s.hasNormals=true;
	}
	auto context=frame.contextGeometry.find(id);
	if(context!=frame.contextGeometry.end()) {
		s.height=context->second.height;s.hasHeight=context->second.hasHeight;s.hasNormals=context->second.hasNormals;
	}
	if(S9xRemasterInstanceGeometryUnresolved(i)) {
		s.hasHeight=false;if(i.source!=RemasterSourceType::Object)s.hasNormals=false;
	}
	return s;
}
inline std::vector<RemasterVisibleFaceSource> S9xRemasterVisibleFaceSources(const RemasterFrame &frame)
{
	std::map<RemasterTileContentId,const RemasterFrameAssetMetadata *> assets;
	for(const auto &m:frame.assetMetadata)assets[m.tileId]=&m;
	std::vector<RemasterVisibleFaceSource> result;result.reserve(frame.tileInstances.size());
	for(size_t n=0;n<frame.tileInstances.size();n++) {
		const auto found=assets.find(frame.tileInstances[n].tileId);
		result.push_back(S9xRemasterVisibleFaceSourceAt(frame,uint32_t(n+1),found==assets.end()?nullptr:found->second));
	}
	return result;
}
inline bool S9xRemasterBoundarySourceMatches(const RemasterFrame &f,const RemasterFramePixel &px,
	const RemasterVisibleFaceSource &source,const RemasterDungeonFloorContext::Placement &tile,uint16_t word) {
	const auto &i=f.tileInstances[px.instanceId-1];
	return !tile.stairSourceAmbiguous && i.tileId==RemasterTileContentId{tile.tileHash,1,4} &&
		i.hFlip==tile.hflip && i.vFlip==tile.vflip && i.tileNumber==(word&1023) && i.palette==((word>>10)&7) &&
		source.tileRole==RemasterTileRole::OutOfBounds && source.hasHeight==tile.hasHeight &&
		(!source.hasHeight || source.height==tile.height) && !S9xRemasterInstanceGeometryUnresolved(i) &&
		!i.hasPlacementHeight && i.heightOffset==0 && i.supportedFloorBase==255 && !f.contextGeometry.count(px.instanceId);
}
inline int S9xRemasterBoundaryTilePixel(const RemasterFrameTileInstance &i,int x,int y) {
	return (i.vFlip?7-y%8:y%8)*8+(i.hFlip?7-x%8:x%8);
}

// Shared static/live publication. A numeric claim belongs only to the actual
// selected art and its validated duplicates, not every observed/hidden BG.
// Resolve the selection once per screen pixel before replacing any raster IDs.
template<class Source,class Cell>
inline void S9xRemasterPublishRoomBoundary(RemasterFrame &f,const RemasterDungeonFloorContext &c,
	size_t original,Source sourceAt,Cell cellAt,bool synthetic=false,bool tracePublication=true,
	const std::array<uint64_t,64> *boundaryRows=nullptr) {
	if(!f.width || !original)return;
	std::unordered_map<uint64_t,uint32_t> clones;
	// This row-major publisher visits runs of the same placement/occurrence.
	// Cache identity and local arrays, never the transformed per-pixel sample.
	struct Occurrence {uint32_t id=0;int placement=-1;bool matches=false;};
	std::array<Occurrence,8> checked{};
	std::array<std::pair<uint64_t,uint32_t>,7> lastClone{};
	auto matches=[&](size_t slot,const RemasterFramePixel &px,const RemasterDungeonFloorContext::Placement &tile,uint16_t word,int placement) {
		auto &m=checked[slot];
		if(m.id!=px.instanceId || m.placement!=placement)
			m={px.instanceId,placement,(!S9xRemasterDungeonShutterHandler(c) ||
				f.tileInstances[px.instanceId-1].ppuPriority==((word>>13)&1)) &&
				S9xRemasterBoundarySourceMatches(f,px,sourceAt(px.instanceId,slot),tile,word)};
		return m.matches;
	};
	auto sameOwner=[&](const RemasterFramePixel &a,const RemasterFramePixel &b) {
		if(!b.instanceId || b.instanceId>original || a.owner!=b.owner || a.tilePixel!=b.tilePixel)return false;
		const auto &i=f.tileInstances[a.instanceId-1],&j=f.tileInstances[b.instanceId-1];
		return i.source==j.source && i.sourceIndex==j.sourceIndex && i.tileId==j.tileId && i.tileNumber==j.tileNumber &&
			i.palette==j.palette && i.hFlip==j.hFlip && i.vFlip==j.vFlip;
	};
	auto *trace=tracePublication?RemasterRoomHeightTrace::current():nullptr;
	auto pixel=[&](size_t at,int x,int y) {
		RemasterFramePixel visible;bool selectedBoundary=false,selected=false;
		const int cell=y/8*64+x/8;
		auto apply=[&](std::vector<RemasterFramePixel> &r,size_t slot) {
			if(at>=r.size())return;
			auto &px=r[at];if(!px.instanceId || px.instanceId>original || px.tilePixel>=64) return;
			const auto &i=f.tileInstances[px.instanceId-1];
			if(i.source!=RemasterSourceType::Background || i.sourceIndex>1 ||
				px.owner>>24!=unsigned(RemasterSourceType::Background) || ((px.owner>>16)&255)!=i.sourceIndex)return;
			const auto value=cellAt(i.sourceIndex,cell,x,y);if(!value.tile || !(i.tileId==RemasterTileContentId{value.tile->tileHash,1,4}))return;
			const auto &source=sourceAt(px.instanceId,slot);
			if(source.tileRole!=RemasterTileRole::OutOfBounds)return;
			if(!selected) {
				visible=synthetic?f.scenePixels[at]:S9xRemasterSelectVisibleOccurrence(f,at,true,true);
				selectedBoundary=visible.instanceId && visible.instanceId<=original;
				selected=true;
			}
			const int placement=i.sourceIndex*4096+cell;
			const auto status=px.tilePixel==S9xRemasterBoundaryTilePixel(i,x,y) && matches(slot,px,*value.tile,value.word,placement)?
				value.claim.status:RemasterVisualClaimStatus::Unsupported;
			const bool publish=status==RemasterVisualClaimStatus::Solved && selectedBoundary && sameOwner(px,visible) &&
				matches(7,visible,*value.tile,value.word,placement);
			if(trace && publish)trace->publication(placement,true,value.base,int(status));
			const uint64_t key=(uint64_t(px.instanceId)<<17)|(uint64_t(placement)<<4)|(unsigned(status)*2+publish);
			auto &hot=lastClone[slot];
			if(hot.first==key){px.instanceId=hot.second;return;}
			auto hit=clones.find(key);
			if(hit==clones.end()) {
				auto copy=i;copy.visualClaim={status,UINT64_MAX,cell,value.claim.component,publish};
				if(publish) {
					copy.heightOffset=value.base;copy.geometryStatus=RemasterOccurrenceGeometryStatus::Resolved;
					copy.placementTileRole=RemasterTileRole::OutOfBounds;
					if(!source.hasHeight){copy.hasPlacementHeight=true;copy.placementHeight.fill(0);}
					if(!source.hasNormals){copy.hasPlacementNormals=true;for(int k=0;k<64;k++){
						copy.placementNormalXyz[k*3]=128;copy.placementNormalXyz[k*3+1]=128;copy.placementNormalXyz[k*3+2]=255;
					}}
				}
				const uint32_t id=uint32_t(f.tileInstances.size()+1);
				const auto context=f.contextGeometry.find(px.instanceId);
				if(context!=f.contextGeometry.end())f.contextGeometry.emplace(id,context->second);
				const auto location=f.contextLocations.find(px.instanceId);
				if(location!=f.contextLocations.end())f.contextLocations.emplace(id,location->second);
				f.tileInstances.push_back(std::move(copy));hit=clones.emplace(key,id).first;
			}
			hot={key,hit->second};px.instanceId=hit->second;
		};
		apply(f.scenePixels,0);apply(f.mainPixels,1);apply(f.subPixels,2);
		for(size_t bg=0;bg<f.observedBgPixels.size();bg++)apply(f.observedBgPixels[bg],3+bg);
	};
	for(size_t row=0,y=c.backgroundScrollY&511;row<f.mainPixels.size();row+=f.width,y=(y+1)&511) {
		const uint64_t mask=boundaryRows?(*boundaryRows)[y/8]:UINT64_MAX;
		if(!mask)continue;
		const size_t end=row+std::min<size_t>(f.width,f.mainPixels.size()-row);
		for(size_t at=row,x=c.backgroundScrollX&511;at<end;) {
			const auto stop=std::min(end,at+8-(x&7));
			if(mask&(UINT64_C(1)<<(x/8)))for(;at<stop;at++,x=(x+1)&511)pixel(at,x,y);
			else {x=(x+stop-at)&511;at=stop;}
		}
	}
}
struct RemasterRoomBoundaryCell {
	const RemasterDungeonFloorContext::Placement *tile=nullptr;
	uint16_t word=0;
	RemasterVisibleFaceSolvedCell claim;
	int base=0;
};
struct RemasterVisibleFaceCloneKey {
	uint32_t instance;int cell,base;bool publish;
	bool operator==(const RemasterVisibleFaceCloneKey &b)const {
		return instance==b.instance && cell==b.cell && base==b.base && publish==b.publish;
	}
};
struct RemasterVisibleFaceCloneHash {
	size_t operator()(const RemasterVisibleFaceCloneKey &k)const {
		uint64_t h=k.instance;
		for(uint32_t v:{uint32_t(k.cell),uint32_t(k.base),uint32_t(k.publish)})h=(h^v)*UINT64_C(1099511628211);
		return size_t(h^(h>>32));
	}
};
// A complete-room visual solve. Physical solves are immutable inputs. Only
// frame-local, proved relative ordering may choose between competing seams;
// synthetic static-room plates do not attest visibility or seed this choice.
inline void S9xRemasterApplyVisibleDungeonFaces(RemasterFrame &frame,
	const RemasterDungeonFloorContext &c,
	const RemasterDungeonFloorContext::Placement *bg1,
	const RemasterDungeonFloorContext::Placement *bg2,
	const RemasterDungeonHeightMap &map1,const RemasterDungeonHeightMap &map2,
	RemasterVisibleFaceTemplateCache *cache=nullptr, uint64_t profileGeneration=0,
	RemasterStaticWallOrderModel *staticOrdering=nullptr, bool rasterOrderEligible=true, int8_t splitMain=-1,
	const S9xRemasterVisibleFace::RoomBoundaryDatum *roomBoundary=nullptr,bool modelOnly=false)
{
	using namespace S9xRemasterVisibleFace;
	using Surface=RemasterDungeonFloorContext::Surface;
	using namespace RemasterRoomHeightTrace;
	auto *roomTrace=RemasterRoomHeightTrace::current();
	const bool tileWalls=S9xRemasterExperimentalTileWalls();
	if(!modelOnly && std::getenv("S9X_REMASTER_DISABLE_STATIC_CPU_CACHE"))cache=nullptr;
	const bool currentStairs=c.module==7 && (c.submodule==8 || c.submodule==16) && c.constructionPhase<=1;
	const bool shutter=c.shutterRasterAligned && S9xRemasterDungeonShutterHandler(c);
	if(!c.verifiedAlttpRom || !c.indoors || (c.submodule && !currentStairs && !shutter) || c.collisionMode ||
		(c.currentRoomAppearance && c.roomRasterAttested && !c.roomRasterAligned) ||
		!c.constructedMaps || !c.collisionAttributes || !c.dungeonTemplateData ||
		!bg1 || !bg2 || !map1.roomDiagnostics || !map2.roomDiagnostics ||
		map1.roomIndex!=c.roomIndex || map2.roomIndex!=c.roomIndex ||
		(!modelOnly && (frame.scenePixels.size()!=frame.mainPixels.size() || !frame.width)))return;
	const RemasterDungeonFloorContext::Placement *tiles[]={bg1,bg2};
	const bool staticRoom=cache && (modelOnly || S9xRemasterStaticRoomEnabled()) && !c.submodule && c.module==7;
	const auto buildStart=RemasterLightingTrace::now();
	const std::array<bool,2> qualifiedReachability={map1.reachability && map1.reachability->qualified,
		map2.reachability && map2.reachability->qualified};
	const bool staticHit=!staticOrdering && !roomTrace && staticRoom && cache->staticRoomValid && cache->solved && cache->solved->valid &&
		cache->solved->room==c.roomIndex && cache->solved->romIdentity==c.romIdentity && cache->staticProfile==profileGeneration &&
		cache->staticPlacedFloor==map1.placedFloorSupport &&
		cache->staticAuthoredOffsets[0]==map1.authoredRoomOffsets && cache->staticAuthoredOffsets[1]==map2.authoredRoomOffsets &&
		cache->staticQualifiedReachability==qualifiedReachability &&
		cache->staticWallFloorOwners[0]==map1.wallFloorOwners && cache->staticWallFloorOwners[1]==map2.wallFloorOwners &&
		cache->staticDatums[0]==(map1.hasUnresolvedDoorDatums?map1.roomDiagnostics:nullptr) &&
		cache->staticDatums[1]==(map2.hasUnresolvedDoorDatums?map2.roomDiagnostics:nullptr) &&
		!std::memcmp(cache->words[0].data(),c.constructedMaps+8192,8192) &&
		!std::memcmp(cache->words[1].data(),c.constructedMaps,8192) &&
		!std::memcmp(cache->staticCollision.data(),c.collisionAttributes,8192);
	if(!staticRoom)if(cache)cache->staticRoomValid=false;
	RemasterLightingTrace::Scope recognitionTimer(RemasterLightingTrace::current(),RemasterLightingTrace::Recognition);
	const RemasterDungeonHeightMap *maps[]={&map1,&map2};
	const auto uncachedBoundary=roomBoundary?RoomBoundaryDatum{}:roomBoundaryDatum(c.roomIndex,tiles,maps);
	const auto &boundary=roomBoundary?*roomBoundary:uncachedBoundary;
	const auto unprovedDoorProducer=[&](int bg,int cell) {
		const auto &t=tiles[bg][cell];const auto &status=maps[bg]->currentOccurrenceStatus;
		if(!c.currentRoomAppearance || !status || !t.doorAssembly)return false;
		const auto v=(*status)[cell];
		return v==RemasterOccurrenceGeometryStatus::Unresolved || v==RemasterOccurrenceGeometryStatus::Conflict;
	};
	const auto ordinaryFloorProducer=[&](int bg,int cell) {
		const auto &t=tiles[bg][cell];const auto &m=*maps[bg];
		return t.diagnosticAuthoredFloor && !(c.currentRoomAppearance && t.doorAssembly) &&
			!t.authoredFloorContextDependent && !t.stairSourceAmbiguous &&
			(t.surface==Surface::Floor || t.surface==Surface::Unknown) && !t.diagonalHeightPreview &&
			!m.producerOwnedStair[cell] && t.tileHash && m.producerHashes[cell]==t.tileHash &&
			m.producerFlips[cell]==(t.hflip | (t.vflip<<1));
	};
	RemasterLightingTrace::Scope mapTimer(RemasterLightingTrace::current(),RemasterLightingTrace::VisibleMap);
	auto wordsStorage=cache?nullptr:std::make_unique<std::array<std::array<uint16_t,4096>,2>>();
	auto &words=cache?cache->words:*wordsStorage;
	// Use one qualification for both new solves and revalidation. On an
	// unsupported raster, the effective order is unknown even if the same
	// hashes/canonical pixels and depths happen to be present.
	const auto currentOrder=[&](const RemasterVisibleWallCompetition &test) -> int8_t {
		return !staticRoom && rasterOrderEligible?S9xRemasterVisibleWallOrder(frame,c,tiles,words,test,splitMain):-1;
	};
	bool wordsChanged=false;
	if(!staticHit)for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
		int at=(bg?0:8192)+2*i;const uint16_t word=c.constructedMaps[at]|c.constructedMaps[at+1]<<8;
		if(words[bg][i]!=word){words[bg][i]=word;wordsChanged=true;}
	}
	mapTimer.stop();
	RemasterLightingTrace::traffic(RemasterLightingTrace::VisibleMap,16384+sizeof(words),wordsChanged?sizeof(words):0);
	RemasterLightingTrace::Scope templateTimer(RemasterLightingTrace::current(),RemasterLightingTrace::VisibleTemplates);
	// The first scan discovers candidates only. No owner is fabricated from an
	// artwork match. A second scan below uses the independently derived owner.
	const bool templatesChanged=cache && (!cache->valid || wordsChanged || std::memcmp(cache->rom.data(),c.dungeonTemplateData,12876));
	if(templatesChanged) {
		cache->modelValid=false;
		std::copy_n(c.dungeonTemplateData,12876,cache->rom.begin());
		cache->sections=collectRoomSections(words[0].data(),words[1].data(),c.dungeonTemplateData,12876,
			[](int,const TemplateSection &,const std::array<int,6>&){return TemplateSection::Equivalence{};});cache->valid=true;
	}
	decltype(cache->sections) uncachedSections;
	if(!cache)uncachedSections=collectRoomSections(words[0].data(),words[1].data(),c.dungeonTemplateData,12876,
		[](int,const TemplateSection &,const std::array<int,6>&){return TemplateSection::Equivalence{};});
	const auto &sections=cache?cache->sections:uncachedSections;
	templateTimer.stop();
	// Blank artwork must not become a floor datum merely because that map's
	// movement solve owns the underlying gameplay plane. Preserve the legacy
	// graph for other rooms/usages; here the explicit apron owns the contact.
	const auto &placedAprons=map1.placedFloorSupport;
	RemasterLightingTrace::Scope reuseTimer(RemasterLightingTrace::current(),RemasterLightingTrace::VisibleReuse);
	// Exact local dependency comparison; no profile digest and no camera key.
	// Producer hash/word changes already force template rescan above; hash-only
	// source edits with equal local relief do not change these candidate slopes.
	bool reuse=!roomTrace && cache && cache->modelValid && (!staticRoom || staticHit);
	if(cache && !cache->solved){cache->solved=std::make_unique<RemasterVisibleFaceSolutionCache>();++cache->solutionAllocations;}
	auto *saved=cache?cache->solved.get():nullptr;
	bool solutionReuse=!roomTrace && (staticRoom?staticHit:saved && saved->valid && !templatesChanged && saved->room==c.roomIndex && saved->romIdentity==c.romIdentity);
	// This extends, rather than adds, the required local-source scan. Actor
	// plane is deliberately absent: BOTH physical planes are compared by value.
	if(!staticHit)for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
		const auto &t=tiles[bg][i];
		const RemasterVisibleFaceLocalInput now{t.height,t.surface,t.hasHeight,t.hflip,t.vflip,t.stairSourceAmbiguous};
		if(reuse && !(cache->local[bg][i]==now))reuse=false;
		if(saved) {
			RemasterVisibleFaceSupportInput support;
			support.qualifiedReachability=qualifiedReachability[bg];
			support.ordinaryFloorProducer=ordinaryFloorProducer(bg,i);
			if(maps[bg]->placedFloorSupport)support.placedFloor=(*maps[bg]->placedFloorSupport)[i];
			for(int p=0;p<2;p++) {
				const auto &d=maps[bg]->roomDiagnostics->cells[p*4096+i];
				support.owner[p]=maps[bg]->wallFloorOwner(p,i);support.base[p]=maps[bg]->planeOffsets[p][i];
				support.floorId[p]=d.floorId;support.floorBase[p]=d.floorBase;
				support.structuralBase[p]=maps[bg]->structuralPlaneOffsets[p][i];
				support.flags[p]=d.wall | d.heightConflict<<1 | d.planeObserved<<2 |
					maps[bg]->unresolvedDoorFloor(p,i)<<3 | maps[bg]->unresolvedDoorSurface(p,i)<<4;
				support.collision[p]=c.collisionAttributes[p*4096+i];
			}
			const auto &old=saved->placements[bg][i];
			const bool placementChanged=!saved->valid || !old.sameGeometry(t) || old.tileHash!=t.tileHash || old.stairSourceAmbiguous!=t.stairSourceAmbiguous;
			const bool supportChanged=!saved->valid || !(saved->support[bg][i]==support);
			if(placementChanged || supportChanged)solutionReuse=false;
			if(placementChanged)saved->placements[bg][i]=t;
			if(supportChanged)saved->support[bg][i]=support;
		}
	}
	reuseTimer.stop();
	RemasterLightingTrace::traffic(RemasterLightingTrace::VisibleReuse,
		8192*sizeof(RemasterDungeonFloorContext::Placement)+8192*sizeof(RemasterVisibleFaceSupportInput)+
		8192*sizeof(RemasterVisibleFaceLocalInput)+32768);
	RemasterLightingTrace::Scope slopeTimer(RemasterLightingTrace::current(),RemasterLightingTrace::VisibleSlopes);
	auto candidateStorage=cache?nullptr:std::make_unique<RemasterVisibleFaceWorkspace>();
	auto &candidates=cache?cache->candidates:candidateStorage->candidates;
	if(!reuse) {
	for(auto &bg:candidates)for(auto &v:bg)v={};
	auto slopeStorage=std::make_unique<std::array<std::array<std::array<int8_t,2>,4096>,2>>();auto &slopes=*slopeStorage;
	for(auto &bg:slopes)for(auto &cell:bg)cell.fill(2); // not evaluated this invocation
	for(int bg=0;bg<2;bg++)for(size_t n=0;n<sections[bg].sections.size();n++) {
		const auto &s=sections[bg].sections[n];const int w=s.axis?4:2,h=s.axis?2:4;
		std::array<int,6> cells={};int z=0;
		for(int t=0;t<2;t++)for(int d=s.reverse;d<s.reverse+3;d++) {
			int x=s.axis?d:t,y=s.axis?t:d;
			cells[z++]=(s.y+(s.flip&2?h-1-y:y))*64+s.x+(s.flip&1?w-1-x:x);
		}
		std::sort(cells.begin(),cells.end());
		int down=tileWalls?sectionDown(s.axis,s.reverse,s.flip):0;bool valid=true;
		for(int cell:cells) {
			const auto &t=tiles[bg][cell];
			if(t.surface!=Surface::Wall || !t.hasHeight || t.stairSourceAmbiguous) {valid=false;break;}
			if(tileWalls)continue;
			auto &slope=slopes[bg][cell][s.axis];
			if(slope==2) {
				int direction=0;bool good=true;
				auto sample=[&](int x,int y){return t.height[(t.vflip?7-y:y)*8+(t.hflip?7-x:x)];};
				for(int y=0;y<8;y++)for(int x=0;x<8;x++)if((s.axis?x:y)<7) {
					int d=sample(x+(s.axis?1:0),y+(s.axis?0:1))-sample(x,y);
					if(std::abs(d)>1 || (d && direction && direction!=-d))good=false;else if(d)direction=-d;
				}
				slope=good?direction:3;
			}
			if(slope==3 || (slope && down && down!=slope))valid=false;else if(slope)down=slope;
		}
		if(!valid || !down)continue;
		int family=s.source<0x300?1:2;
		for(int cell:cells) {
			auto &v=candidates[bg][cell];
			if(v.section<0 && !v.ambiguous)v={int(n),s.axis,down,family,cells,false};
			else if(!v.ambiguous && (v.axis!=s.axis || v.down!=down || v.family!=family || v.footprint!=cells))
				{v.section=-1;v.ambiguous=true;}
		}
	}
	if(cache) {
		for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
			const auto &t=tiles[bg][i];cache->local[bg][i]={t.height,t.surface,t.hasHeight,t.hflip,t.vflip,t.stairSourceAmbiguous};
		}
		cache->modelValid=true;++cache->modelBuilds;
	}
	} else ++cache->modelHits;
	if(auto *trace=RemasterLightingTrace::current()) {
		if(reuse)trace->candidateHits++;else trace->candidateBuilds++;
	}
	// Exact selected source and transformed local source at every observed pixel.
	slopeTimer.stop();
	recognitionTimer.stop();
	RemasterLightingTrace::Scope exposureTimer(RemasterLightingTrace::current(),RemasterLightingTrace::VisibleExposure);
	auto resolverStorage=staticRoom?nullptr:std::make_unique<RemasterFrameHeightResolver>(frame);
	if(cache && !cache->scratch)cache->scratch=std::make_unique<RemasterVisibleFaceScratch>();
	auto scratchStorage=cache?nullptr:std::make_unique<RemasterVisibleFaceScratch>();
	auto &scratch=cache?*cache->scratch:*scratchStorage;
	auto &exposed=scratch.exposed;for(auto &a:exposed)a.fill(0);
	auto &exposureBase=scratch.bases;
	// Source equality is placement/occurrence-local, not pixel-local. Recheck
	// once for each actual occurrence of a cell this invocation. Nothing survives
	// the frame: profile, graphics, context layers, exposure and support changes
	// cannot reuse a prior visual datum.
	auto &checked=scratch.checked;for(auto &a:checked)a.fill(0);
	auto &matches=scratch.matches;
	for(auto &a:exposureBase)a.fill(INT_MIN);
	auto &selected=scratch.selected;if(!staticRoom)selected.assign(frame.mainPixels.size(),{});
	RemasterLightingTrace::traffic(RemasterLightingTrace::VisibleExposure,
		(frame.mainPixels.size()+frame.subPixels.size()+frame.scenePixels.size())*sizeof(RemasterFramePixel),
		selected.size()*sizeof(RemasterFramePixel)+sizeof(scratch.exposed)+sizeof(scratch.bases)+sizeof(scratch.checked));
	if(RemasterLightingTrace::memoryEnabled())if(auto *trace=RemasterLightingTrace::current())trace->cpuCacheBytes+=
		cache?sizeof(*cache)+sizeof(RemasterVisibleFaceSolutionCache)+sizeof(scratch)+
		scratch.selected.capacity()*sizeof(RemasterFramePixel):0;
	if(!staticRoom)for(size_t at=0;at<selected.size();at++) {
		const auto choice=resolverStorage->selectHeight(frame,at,true);
		const auto px=choice.donors[size_t(RemasterMetadataChannel::Height)];
		if(!px.instanceId || px.instanceId>frame.tileInstances.size() || px.tilePixel>=64)continue;
		const auto &inst=frame.tileInstances[px.instanceId-1];
		if(inst.source!=RemasterSourceType::Background || inst.sourceIndex>1)continue;
		const int x=(c.backgroundScrollX+at%frame.width)&511,y=(c.backgroundScrollY+at/frame.width)&511,cell=y/8*64+x/8,bg=inst.sourceIndex;
		const auto &t=tiles[bg][cell]; const auto word=words[bg][cell];
		if(checked[bg][cell]!=px.instanceId) {
			checked[bg][cell]=px.instanceId;const auto &effective=resolverStorage->effective[px.instanceId-1];
			const int phase=std::abs(inst.diagonalBandPhase);
			bool same=effective.hasHeight;
			if(same && phase)for(int k=0;k<64;k++)same &= int((*effective.height)[k])+phase==t.height[k];
			else if(same)same=*effective.height==t.height;
			matches[bg][cell]=inst.tileId.hash==t.tileHash && inst.hFlip==t.hflip && inst.vFlip==t.vflip &&
				inst.tileNumber==(word&1023) && inst.palette==((word>>10)&7) &&
				(!(shutter || c.currentRoomAppearance) || inst.ppuPriority==((word>>13)&1)) && same;
		}
		if(!matches[bg][cell] || px.tilePixel!=((inst.vFlip?7-y%8:y%8)*8+(inst.hFlip?7-x%8:x%8)))continue;
		selected[at]=px;exposed[bg][cell]|=UINT64_C(1)<<((y%8)*8+x%8);
		int &base=exposureBase[bg][cell];
		const int graphBase=inst.heightOffset-std::abs(inst.diagonalBandPhase);
		if(base==INT_MIN)base=graphBase;else if(base!=graphBase)base=INT_MAX;
	}
	const bool hasPlateaus=boundary.sheets!=0;
	const auto plateauSources=hasPlateaus?S9xRemasterVisibleFaceSources(frame):std::vector<RemasterVisibleFaceSource>{};
	auto *sheetExposure=&scratch.sheets;for(auto &a:*sheetExposure)a.fill(0);
	for(size_t at=0;hasPlateaus && !staticRoom && at<selected.size();at++) {
		const auto px=S9xRemasterSelectVisibleOccurrence(frame,at,true,resolverStorage->alttp);
		if(!px.instanceId || px.instanceId>frame.tileInstances.size() || px.tilePixel>=64)continue;
		const auto &inst=frame.tileInstances[px.instanceId-1];if(inst.source!=RemasterSourceType::Background || inst.sourceIndex>1)continue;
		int x=(c.backgroundScrollX+at%frame.width)&511,y=(c.backgroundScrollY+at/frame.width)&511,cell=y/8*64+x/8,bg=inst.sourceIndex;
		const auto &t=tiles[bg][cell];const auto word=words[bg][cell];
		const auto &m=plateauSources[px.instanceId-1];
		if(t.surface!=Surface::OutOfBounds || ((shutter || c.currentRoomAppearance) && inst.ppuPriority!=((word>>13)&1)) ||
			(px.owner>>24)!=unsigned(RemasterSourceType::Background) ||
			((px.owner>>16)&255)!=inst.sourceIndex || px.tilePixel!=S9xRemasterBoundaryTilePixel(inst,x,y) ||
			!S9xRemasterBoundarySourceMatches(frame,px,m,t,word))continue;
		(*sheetExposure)[bg][cell]|=UINT64_C(1)<<((y%8)*8+x%8);
	}
	if(staticRoom) {
		// Complete-room authored surfaces are evidence, not a pretend viewport.
		// Occupied owner/base and conflict checks below are still mandatory.
		for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
			exposed[bg][i]=tiles[bg][i].hasHeight?UINT64_MAX:0;
			exposureBase[bg][i]=maps[bg]->offsets[i];
			(*sheetExposure)[bg][i]=tiles[bg][i].surface==Surface::OutOfBounds && !tiles[bg][i].stairSourceAmbiguous?UINT64_MAX:0;
		}
	} else solutionReuse=solutionReuse && saved->exposed==exposed && saved->exposureBase==exposureBase && saved->sheets==*sheetExposure;
	if(!staticRoom && solutionReuse)for(size_t n=0;n<saved->competitions.size();n++)
		if(currentOrder(saved->competitions[n])!=saved->ordering[n]){solutionReuse=false;break;}
	exposureTimer.stop();
	RemasterLightingTrace::Scope graphTimer(RemasterLightingTrace::current(),RemasterLightingTrace::VisibleGraph);
	auto &solvedCells=saved?saved->cells:candidateStorage->cells;
	if(solutionReuse) {++cache->preparationHits;} else {
	if(roomTrace) {
		roomTrace->beginWalls();
		roomTrace->wallsRan=true;
		roomTrace->completeRoomProjection=staticRoom;
		if(tileWalls)roomTrace->stage("Experimental wall solver: cardinal tile offsets");
	}
	if(cache){++cache->preparationMisses;++cache->graphBuilds;++cache->oobBuilds;}
	if(saved){saved->competitions.clear();saved->ordering.clear();}
	auto neighbor=[](int cell,int dx,int dy){int x=cell%64+dx,y=cell/64+dy;return x<0||x>=64||y<0||y>=64?-1:y*64+x;};
	std::vector<Region> regions;std::vector<Contact> contacts;std::vector<FloorContact> floorContacts;
	std::vector<WallBand> bands;std::vector<DatumContact> datums;
	std::vector<uint8_t> tileFolds;
	std::vector<bool> tileOrdinary;
	std::vector<RemasterStaticWallOrderModel::Choice> staticChoices;
	std::vector<std::pair<int,int>> staticOwnerUnions;
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
	if(cache){cache->diagnosticClaims.clear();cache->diagnosticSectionUnions.clear();}
#endif
	auto claim=[&](Contact edge,uint8_t raw,uint8_t reason) {
		bool admitted=edge.samples && (reason==0 || reason==5 || reason==9);
		const bool tile=edge.tileDelta!=INT_MIN;
		if(roomTrace) {
			static const char *reasons[]={"Admitted", "No shared facing", "Frame contact is datum only",
				"Different corner family", "No shared face samples", "Clipped ceiling",
				"Cross-BG continuity unproved", "Incompatible face directions", "Observed competing wall in front",
				"Competing wall order unknown", "Fold attachment is terminal only"};
			roomTrace->add(WallSeam,roomTrace->wall(edge.a),roomTrace->wall(edge.b),tile?edge.tileDelta:edge.step,
				int(edge.samples)|(int(raw)<<8)|(int(admitted)<<16)|(int(tile)<<17),reason<11?reasons[reason]:"Other seam decision");
		}
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
		if(cache)cache->diagnosticClaims.push_back({edge,raw,reason,admitted});
#endif
		if(admitted)contacts.push_back(edge);
	};
	auto nodeStorage=std::make_unique<std::array<std::array<int,4096>,2>>();auto &nodes=*nodeStorage;for(auto &a:nodes)a.fill(-1);
	for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
		const auto &t=tiles[bg][i];const auto &a=candidates[bg][i];
		if(unprovedDoorProducer(bg,i))continue;
		if(a.ambiguous) {
			if(roomTrace)roomTrace->add(WallExclusion,bg*4096+i,-1,INT_MIN,0,"Competing ROM face sections");
			continue;
		}
		const bool ordinary=tileWalls && !(t.wallTemplateOffset>=0xb66 && t.wallTemplateOffset<=0xd46 && phasedWall(t));
		auto band=wallBand(t,i,a.axis,a.down,a.section>=0,ordinary);
		const bool multi=(band.downhill&(band.downhill-1))!=0;
		const uint8_t fold=ordinary && multi && band.corner && a.section<0?
			tileFoldIncoming(tiles[bg],words[bg].data(),c.dungeonTemplateData,i,band.downhill):0;
		// A coarse trend is not enough to connect two perpendicular runs.
		// Without the ordered-arm proof retain legacy facing and contacts.
		if(ordinary && multi && !fold)band=wallBand(t,i,a.axis,a.down,a.section>=0);
		if(!band.downhill) {
			if(roomTrace && t.surface==Surface::Wall)roomTrace->add(WallExclusion,bg*4096+i,-1,INT_MIN,0,
				!t.hasHeight?"No active local height":t.stairSourceAmbiguous?"Alternate local geometry is unproved":"No recognized downhill face band");
			continue;
		}
		nodes[bg][i]=int(regions.size());regions.push_back({t.height,t.hflip,t.vflip,true});bands.push_back(band);
		if(tileWalls) {
			tileFolds.push_back(fold);
			tileOrdinary.push_back(ordinary && !band.frame && (!multi || fold));
		}
		if(roomTrace) {
			roomTrace->wallPositions.push_back(bg*4096+i);
			roomTrace->add(WallCandidate,bg*4096+i,-1,t.wallTemplateOffset,band.downhill);
		}
	}
	if(roomTrace)roomTrace->stage("Visible walls: test seams and find occupied floor contacts");
	std::vector<RemasterVisibleWallAnchor> anchors;
	// Physical owner IDs are BG-local namespaces. Only identical complete
	// occupied footprints on the SAME plane, with identical physical bases,
	// attest that two namespaces describe the same support. Contact admission
	// is checked independently of these owner aliases.
	std::map<std::array<int,3>,bool> ownerAliases;
	auto sameOccupiedFloor=[&](int p,int a,int b) {
		const std::array<int,3> key={p,a,b};auto found=ownerAliases.find(key);
		if(found!=ownerAliases.end())return found->second;
		bool same=a>=0 && b>=0;
		for(int k=0;same && k<4096;k++) {
			bool x=map1.occupiedFloorOwners[p][k]==a,y=map2.occupiedFloorOwners[p][k]==b;
			if(x!=y){same=false;break;}if(!x)continue;
			if(map1.planeOffsets[p][k]!=map2.planeOffsets[p][k]){same=false;break;}
		}
		ownerAliases[key]=same;return same;
	};
	for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++)if(nodes[bg][i]>=0) {
		const int node=nodes[bg][i];const auto &a=bands[node];
		const auto ordinaryPair=[&](int b){return tileWalls && tileOrdinary[node] && tileOrdinary[b];};
		const auto edgeTo=[&](int b,int dx,int dy,int step,uint8_t mask) {
			return Contact{node,b,dx,dy,step,false,mask,ordinaryPair(b)?8*step:INT_MIN};
		};
		auto compatibleFace=[&](int other,int j,int dx,int dy,int step,uint8_t mask) {
			const auto &ar=regions[node],&br=regions[nodes[other][j]];
			for(int k=0;k<8;k++)if(mask&(1<<k)) {
				const int ax=dx?(dx>0?7:0):k,ay=dy?(dy>0?7:0):k;
				const int bx=dx?7-ax:ax,by=dy?7-ay:ay;
				if(sample(ar,ax,ay)-sample(ar,ax-dx,ay-dy)!=step ||
					sample(br,bx+dx,by+dy)-sample(br,bx,by)!=step)return false;
			}
			return true;
		};
		static const int ddx[]={0,0,-1,1},ddy[]={-1,1,0,0};
		for(int dir=0;dir<4;dir++)if(a.downhill&(1<<dir)) {
		const int dx=ddx[dir],dy=ddy[dir],j=neighbor(i,dx,dy);
		if(j<0)continue;
		std::array<uint8_t,2> competitors={};
		const auto addFloor=[&](int p,int owner,int base,int floorBg,const char *reason) {
			anchors.push_back({node,p,owner,j,qualifiedReachability[floorBg]});
			if(roomTrace)roomTrace->add(WallAnchor,bg*4096+i,floorBg*4096+j,base,p,reason,owner);
			if(tileWalls && tileOrdinary[node]) {
				floorContacts.push_back({node,0,0,base,true});return;
			}
			for(int k=0;k<8;k++) {
				int x=dx?(dx>0?7:0):k,y=dy?(dy>0?7:0):k;
				const auto &r=regions[node];int local=(r.vflip?7-y:y)*8+(r.hflip?7-x:x);
				if(a.mask&(UINT64_C(1)<<local))floorContacts.push_back({node,x,y,base});
			}
		};
		bool witnessedFoot=false;
		if(bg==0 && !a.frame && placedAprons && ordinaryFloorProducer(0,j)) {
			const auto &v=(*placedAprons)[j];
			const int witness=v.adjacentWitness>=0?v.adjacentWitness:j;
			if((v.downhill==dir || v.adjacentWitness>=0) && v.plane==1 && map1.acceptsPlacedFloorDatum(j,v) &&
				!map2.unresolvedDoorFloor(1,witness) && v.placedOwner==map1.occupiedFloorOwners[1][witness] &&
				v.physicalOwner==map2.occupiedFloorOwners[1][witness] && v.base==map2.planeOffsets[1][witness] && v.base!=255 &&
				map1.wallFloorOwner(1,witness)==v.placedOwner && map2.wallFloorOwner(1,witness)==v.physicalOwner &&
				(staticRoom || !exposed[0][j] || exposureBase[0][j]==v.base) && nodes[1][j]<0) {
				// When the reached BG1 usage borrowed its datum directly from
				// BG2, retain that physical source in the wall graph as well.
				const int owner=v.downhill<4 || sameOccupiedFloor(v.plane,v.placedOwner,v.physicalOwner)?
					v.placedOwner:16384+v.physicalOwner;
				addFloor(v.plane,owner,v.base,0,v.adjacentWitness>=0?
					"Connected floor support from reached floor":"Placed wall apron: independent occupied support");
				witnessedFoot=true;
			}
		}
		for(int other=0;other<2;other++) {
			if(nodes[other][j]>=0) {
				const int next=nodes[other][j];const auto &b=bands[next];
				auto mask=wallEdgeSamples(a,regions[node],b,regions[next],dx,dy);
				if(tileWalls && (tileFolds[node] || tileFolds[next])) {
					claim({node,next,dx,dy,-1,false,mask},mask,10);continue;
				}
				if((a.downhill&b.downhill&(1<<dir)) && (!a.frame && !b.frame)) {
					if(other!=bg) {
						// A layer hand-off must follow a common solid usage, not
						// jump from a wall into a nonblocking lower-floor usage.
						// Competing structural datums cannot attest a hand-off.
						const auto solid=[](int attr){return attr==1 || attr==2 || attr==0x28 || attr==0x2a;};
						const auto ambiguousDatum=[&](int layer,int cell) {
							const auto &p=maps[layer]->structuralPlaneOffsets;
							return p[0][cell]!=255 && p[1][cell]!=255 && p[0][cell]!=p[1][cell];
						};
						bool shared=false;
						for(int p=0;p<2;p++)shared|=solid(c.collisionAttributes[p*4096+i]) && solid(c.collisionAttributes[p*4096+j]);
						if(!shared || ambiguousDatum(bg,i) || ambiguousDatum(other,j)) {
							claim(edgeTo(next,dx,dy,-1,mask),mask,6);continue;
						}
					}
					const auto &ac=candidates[bg][i],&bc=candidates[other][j];
					const bool section=other==bg && ac.section>=0 && bc.section>=0 && ac.footprint==bc.footprint;
					if(!ordinaryPair(next) && !section && !compatibleFace(other,j,dx,dy,-1,mask)) {
						claim({node,nodes[other][j],dx,dy,-1,false,mask},mask,7);continue;
					}
					if(mask)competitors[other]=mask;
					else claim(edgeTo(next,dx,dy,-1,mask),mask,4);
				} else claim({node,nodes[other][j],dx,dy,-1,false,mask},mask,(a.frame || b.frame)?2:1);
				continue;
			}
			// A floor usage under a continuing wall in the peer map is not an
			// exposed wall foot. Keep that occupied underpass independent.
			if(witnessedFoot || nodes[1-other][j]>=0)continue;
			const auto &t=tiles[other][j];if(!t.hasHeight || t.surface==Surface::OutOfBounds || t.surface==Surface::Wall || t.surface==Surface::Stair ||
				t.surface==Surface::Door || t.surface==Surface::ClosedDoor || t.surface==Surface::Obstacle ||
				t.obstacleAssembly || t.authoredObstacle || t.removableSupportPlanes || t.doorAssembly)continue;
			// A proved ordinary Floor supplies its placement base, not a sample
			// of its local relief. Special frame and legacy/untyped contacts keep
			// their existing zero-edge proof; they do not inherit this rule.
			const bool floorDatum=!a.frame && ordinaryFloorProducer(other,j);
			if(!floorDatum) {
				bool zeroEdge=true;
				for(int k=0;k<8;k++) {
					const int x=dx?(dx>0?0:7):k,y=dy?(dy>0?0:7):k;
					zeroEdge &= t.height[(t.vflip?7-y:y)*8+(t.hflip?7-x:x)]==0;
				}
				if(!zeroEdge)continue;
			}
			// Independently occupied complete-room support is sufficient even
			// offscreen. If observed, a different contextual base is contradictory
			// evidence, not permission to replace that occurrence's geometry.
			for(int p=0;p<2;p++) {
				const auto &d=maps[other]->roomDiagnostics->cells[p*4096+j];
				const int owner=maps[other]->wallFloorOwner(p,j),base=maps[other]->planeOffsets[p][j];
				if(owner<0 || base==255 || maps[other]->unresolvedDoorFloor(p,j) || (!staticRoom && exposed[other][j] && exposureBase[other][j]!=base) || c.collisionAttributes[p*4096+j]!=0 || d.wall || d.heightConflict || (!staticRoom && !d.planeObserved) ||
					d.floorId!=owner || d.floorBase!=base)continue;
				int canonicalOwner=other?16384+owner:owner;
				if(other==1 && sameOccupiedFloor(p,map1.occupiedFloorOwners[p][j],owner))canonicalOwner=map1.occupiedFloorOwners[p][j];
				addFloor(p,canonicalOwner,base,other,maps[other]->reachability && maps[other]->reachability->qualified &&
					!maps[other]->reachability->body[p][j]?"Reachable cardinal floor support":
					floorDatum?"Occupied authored floor base":"Occupied floor contact");
			}
		}
		const bool competing=competitors[0] && competitors[1];
		int8_t winner=-1;
		// Do not use raster order to erase an invalid signed equation. Keep
		// those edges for the solver's existing component conflict handling.
		const auto signedSeam=[&](int other) {
			if(ordinaryPair(nodes[other][j]))return true;
			int delta=INT_MIN;
			for(int k=0;k<8;k++)if(competitors[other]&(1<<k)) {
				const int ax=dx?(dx>0?7:0):k,ay=dy?(dy>0?7:0):k;
				const int bx=dx?7-ax:ax,by=dy?7-ay:ay;
				const int value=sample(regions[node],ax,ay)-1-sample(regions[nodes[other][j]],bx,by);
				if(delta!=INT_MIN && delta!=value)return false;
				delta=value;
			}
			return true;
		};
		const bool orderable=competing && signedSeam(0) && signedSeam(1);
		if(orderable) {
			const RemasterVisibleWallCompetition test{j,dir,uint8_t(competitors[0]|competitors[1])};
			winner=currentOrder(test);
			if(saved){saved->competitions.push_back(test);saved->ordering.push_back(winner);}
			if(staticRoom && staticOrdering)staticChoices.push_back({test,int(contacts.size()),node});
		}
		for(int other=0;other<2;other++)if(const uint8_t mask=competitors[other])
			claim(edgeTo(nodes[other][j],dx,dy,-1,mask),mask,!orderable || winner==other?0:winner<0?9:8);
		// Same-band tangent contacts use signed edge differences, not equal
		// offsets. This carries a floor datum sideways with no support below
		// each intermediate member, including different local relief origins.
		for(int sign:{-1,1}) {
			int tx=dy?sign:0,ty=dx?sign:0,k=neighbor(i,tx,ty);
			if(k<0 || nodes[bg][k]<0)continue;
			const auto &b=bands[nodes[bg][k]];
			auto raw=wallEdgeSamples(a,regions[node],b,regions[nodes[bg][k]],tx,ty);
			if(tileWalls && (tileFolds[node] || tileFolds[nodes[bg][k]])) {
				claim({node,nodes[bg][k],tx,ty,0,false,raw},raw,10);continue;
			}
			if(ordinaryPair(nodes[bg][k])) {
				// Prefer the shared axis in the direction of motion. The
				// downhill pass already emitted its single signed seam.
				const int moveAxis=tx?12:3;
				if(!(a.downhill&b.downhill&moveAxis) && (a.downhill&b.downhill&(1<<dir)))
					claim(edgeTo(nodes[bg][k],tx,ty,0,raw),raw,raw?0:4);
				continue;
			}
			if((a.downhill&b.downhill&(1<<dir)) && !(a.corner && b.corner && a.downhill!=b.downhill &&
				tiles[bg][i].wallTemplateOffset!=tiles[bg][k].wallTemplateOffset)) {
				auto mask=wallEdgeSamples(a,regions[node],b,regions[nodes[bg][k]],tx,ty);
				// A clipped corner's ceiling plateau is not a tangent face.
				// Exact same corner assembly family plus two authored facings
				// identifies the face samples; never change its intrinsic cap.
				if(a.corner && b.corner && a.downhill!=b.downhill) {
					mask=cornerFaceSamples(regions[node],regions[nodes[bg][k]],tx,ty,mask);
				}
				if(a.corner || b.corner) {
					auto af=a,bf=b;
					if(a.corner)af.mask&=highCornerFaceMask(tiles[bg],i,dir);
					if(b.corner)bf.mask&=highCornerFaceMask(tiles[bg],k,dir);
					mask&=wallEdgeSamples(af,regions[node],bf,regions[nodes[bg][k]],tx,ty);
				}
				// A fold can advertise two facings. The edge is not the
				// tangent of this face if its samples turn out of that face.
				if(!a.frame && !b.frame && ((a.downhill&(a.downhill-1)) || (b.downhill&(b.downhill-1))) &&
					!compatibleFace(bg,k,tx,ty,0,mask)) {
					claim({node,nodes[bg][k],tx,ty,0,false,mask},raw,7);continue;
				}
				claim({node,nodes[bg][k],tx,ty,0,false,mask},raw,!mask?4:mask!=raw?5:0);
			} else claim({node,nodes[bg][k],tx,ty,0,false,raw},raw,(a.downhill&b.downhill&(1<<dir))?3:1);
		}
		}
	}
	// A complete exact door assembly carries one signed band datum across
	// disconnected jamb/cap masks, including closed leaves. No interior floor.
	std::map<std::pair<int,int>,int> frameRoots;
	for(size_t n=0;n<bands.size();n++)if(bands[n].frame) {
		const auto key=std::make_pair(bands[n].assembly,bands[n].direction);
		auto it=frameRoots.emplace(key,int(n));
		if(!it.second)datums.push_back({it.first->second,int(n),bands[n].phase-bands[it.first->second].phase});
	}
	// Distinct occupied owners (including planes) remain ambiguous even if they
	// happen to have equal bases. Component membership uses only admitted seams.
	std::vector<int> parent(regions.size());for(size_t i=0;i<parent.size();i++)parent[i]=int(i);
	auto root=[&](int n){while(parent[n]!=n)n=parent[n];return n;};
	for(const auto &e:contacts){int a=root(e.a),b=root(e.b);if(a!=b)parent[b]=a;}
	for(const auto &e:datums){int a=root(e.a),b=root(e.b);if(a!=b)parent[b]=a;}
	// The two tangent rows of a complete surviving ROM section are one
	// ownership claim, not two independently publishable one-row surfaces.
	for(int bg=0;bg<2;bg++)for(const auto &s:sections[bg].sections) {
		int first=-1,w=s.axis?4:2,h=s.axis?2:4;
		for(int t=0;t<2;t++)for(int d=s.reverse;d<s.reverse+3;d++) {
			int x=s.axis?d:t,y=s.axis?t:d,cell=(s.y+(s.flip&2?h-1-y:y))*64+s.x+(s.flip&1?w-1-x:x);
			int n=nodes[bg][cell];if(n<0)continue;
			if(first<0)first=n;else {
				if(roomTrace)roomTrace->add(WallOwnershipJoin,roomTrace->wall(first),roomTrace->wall(n),0,0,"Shared ROM wall section");
				if(staticOrdering && !staticChoices.empty())staticOwnerUnions.emplace_back(first,n);
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
				if(cache)cache->diagnosticSectionUnions.push_back({first,n,int(s.source)});
#endif
				int a=root(first),b=root(n);if(a!=b)parent[b]=a;
			}
		}
	}
	std::vector<int> owner(regions.size(),-1),plane(regions.size(),-1);std::vector<bool> conflict(regions.size());
	for(const auto &a:anchors){int r=root(a.node);
		if(owner[r]>=0 && (owner[r]!=a.owner || plane[r]!=a.plane))conflict[r]=true;else {owner[r]=a.owner;plane[r]=a.plane;}}
	if(staticOrdering && !staticChoices.empty())
		staticOrdering->prepare(tiles,words,c.dungeonTemplateData,nodes,bands,regions,contacts,floorContacts,datums,
			anchors,staticOwnerUnions,staticChoices,root,tileFolds);
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
	if(cache)equationTrace=&cache->diagnosticEquations;
#endif
	const auto solution=solve(regions,contacts,floorContacts,datums);
	const auto agreeing=S9xRemasterAgreeingWallAnchors(solution,anchors,root,[&](size_t n){return bands[n].frame;});
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
	equationTrace=nullptr;
#endif
	auto edge=[](int direction){uint64_t mask=0;for(int k=0;k<8;k++) {
		int x=direction==2?0:direction==3?7:k,y=direction==0?0:direction==1?7:k;mask|=UINT64_C(1)<<(y*8+x);
	}return mask;};
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
	if(cache)cache->diagnosticSheetJoins.clear();
#endif
	const auto domains=hasPlateaus?roomBoundaryDomains(tiles,[&](int a,int i,int b,int j,int d) {
		// An exact pair of visible opaque edges proves continuation, even across
		// BGs. No hash/coordinate-only flood and no hidden overlapping bridge.
		const bool admitted=((*sheetExposure)[a][i]&edge(d))==edge(d) && ((*sheetExposure)[b][j]&edge(d^1))==edge(d^1);
		if(roomTrace)roomTrace->add(SheetSeam,a*4096+i,b*4096+j,d,admitted,
			admitted?"Boundary sheet seam admitted":"Boundary sheet seam lacks exposure");
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
		if(cache)cache->diagnosticSheetJoins.push_back({uint64_t(a),uint64_t(i),uint64_t(b),uint64_t(j),uint64_t(d),uint64_t(admitted),(*sheetExposure)[a][i]&edge(d),(*sheetExposure)[b][j]&edge(d^1),edge(d),edge(d^1),uint64_t(tiles[a][i].hflip|tiles[a][i].vflip<<1),uint64_t(tiles[b][j].hflip|tiles[b][j].vflip<<1),uint64_t(tiles[a][i].stairSourceAmbiguous|tiles[b][j].stairSourceAmbiguous<<1),uint64_t(tiles[a][i].hasHeight),uint64_t(tiles[b][j].hasHeight)});
#endif
		return admitted;
	}):std::vector<int>{};
	// Role-only sheets have no height donor until solved; use actual visible
	// composition, never the lower layer's fallback height, to select publication.
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
	if(cache) {
		cache->diagnosticOwners.clear();for(const auto &a:anchors)cache->diagnosticOwners.push_back({a.node,a.plane,a.owner,a.cell});
		cache->diagnosticContacts=contacts;cache->diagnosticFloors=floorContacts;cache->diagnosticDatums=datums;cache->diagnosticCells.assign(regions.size(),{-1,-1});
		for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++)if(nodes[bg][i]>=0)cache->diagnosticCells[nodes[bg][i]]={bg,i};
	}
	if(cache)for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
		auto &r=cache->result[bg][i];r={};int n=nodes[bg][i];if(n<0)continue;
		int rt=root(n);r.claimRoot=rt;r.owner=owner[rt];r.plane=plane[rt];
		r.status=(conflict[rt] && !agreeing[rt]) || solution.status[n]==Status::Conflict?3:
			solution.status[n]==Status::Solved && owner[rt]>=0?1:2;
		if(r.status==1)r.base=solution.base[n];
	}
#endif
	if(candidateStorage)new (&candidateStorage->cells) std::array<std::array<RemasterVisibleFaceSolvedCell,4096>,2>{};
	for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
		auto &out=solvedCells[bg][i];out={};int n=nodes[bg][i];
		if(tiles[bg][i].surface==Surface::OutOfBounds) {
			out.status=tiles[bg][i].stairSourceAmbiguous?RemasterVisualClaimStatus::Unsupported:boundary.status;
			out.component=domains[bg*4096+i];out.base=boundary.base;
		} else if(n>=0) {
			out.mask=bands[n].mask;out.frame=bands[n].frame;out.component=root(n);out.base=solution.base[n];
			out.status=(conflict[root(n)] && !agreeing[root(n)]) || solution.status[n]==Status::Conflict?RemasterVisualClaimStatus::Conflict:
				solution.status[n]==Status::Solved && owner[root(n)]>=0?RemasterVisualClaimStatus::Solved:RemasterVisualClaimStatus::Unanchored;
		}
	}

	// Terminal fold attachment is one-way. Inserting the clipped edges into
	// the shared graph would join the perpendicular runs (and potentially
	// conflicting floor owners), republishing unrelated walls. Both independent
	// runs must already prove the same owner, plane and signed fold base; the
	// fold cannot subsequently lend its attached base to either run.
	const auto hasSeam=[&](int n) {
		const auto connected=[&](const auto &e){return e.a==n || e.b==n;};
		return std::any_of(contacts.begin(),contacts.end(),connected) || std::any_of(datums.begin(),datums.end(),connected);
	};
	for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
		const int n=nodes[bg][i];
		if(n<0 || !bands[n].corner || solution.status[n]!=Status::Unanchored || conflict[root(n)])continue;
		if(tileWalls && tileFolds[n]) {
			static constexpr int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
			int datum=INT_MIN,p=-1,o=-1,witnesses=0;
			bool consistent=true,ambiguous=false,mixedOwners=false;
			for(int d=0;d<4;d++) {
				// Enumerate incoming movement from the neighboring run to the
				// fold. A proved uphill arm is required; tangent arms, when
				// present, must agree. Never read a previous terminal result.
				const bool required=tileFolds[n]&(1<<d);
				const int j=neighbor(i,-dx[d],-dy[d]),m=j<0?-1:nodes[bg][j];
				if(m<0 || tileFolds[m] || !tileOrdinary[m]) {consistent &= !required;continue;}
				const int shared=bands[m].downhill&bands[n].downhill,moveAxis=dx[d]?12:3;
				const int delta=(shared&(1<<d))?-8:(shared&(1<<(d^1)))?8:0;
				const bool tangent=shared && !(shared&moveAxis);
				if((required?!delta:!tangent) || !wallEdgeSamples(bands[m],regions[m],bands[n],regions[n],dx[d],dy[d])) {
					consistent &= !required;continue;
				}
				const int r=root(m);
				if(conflict[r] || solution.status[m]==Status::Conflict) {ambiguous=true;continue;}
				if(solution.status[m]!=Status::Solved || owner[r]<0) {consistent=false;continue;}
				const int vote=solution.base[m]+delta;
				if(roomTrace)roomTrace->add(TerminalFold,bg*4096+i,bg*4096+j,vote,plane[r],
					delta?"Incoming tile fold vote":"Tangent tile fold vote",owner[r]);
				ambiguous |= witnesses && (p!=plane[r] || datum!=vote);
				if(!witnesses){datum=vote;p=plane[r];o=owner[r];}else mixedOwners |= o!=owner[r];
				++witnesses;
			}
			const bool valid=consistent && !ambiguous && witnesses>=2 && datum>=-32767 && datum<=32767 && datum!=255;
			if(roomTrace)roomTrace->add(TerminalFold,bg*4096+i,-1,datum,valid,
				valid?"Independent tile fold arms agree":"Tile fold lacks agreeing signed arms on one plane");
			if(valid || ambiguous) {
				auto &out=solvedCells[bg][i];out.base=valid?datum:INT_MIN;
				out.status=valid?RemasterVisualClaimStatus::Solved:RemasterVisualClaimStatus::Conflict;
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
				if(cache){auto &r=cache->result[bg][i];r.base=out.base;r.plane=valid?p:-1;r.owner=valid && !mixedOwners?o:-1;r.status=valid?1:3;}
#endif
			}
			continue;
		}
		const auto masks=lowOuterFoldIncoming(tiles[bg],words[bg].data(),c.dungeonTemplateData,i);
		if(std::none_of(masks.begin(),masks.end(),[](uint8_t mask){return mask;}) || hasSeam(n))continue;
		static constexpr int dx[]={0,0,-1,1},dy[]={-1,1,0,0};
		int datum=INT_MIN,p=-1,o=-1,witnesses=0;
		bool consistent=true;
		for(int d=0;d<4 && consistent;d++)if(masks[d]) {
			const int j=neighbor(i,-dx[d],-dy[d]),m=j<0?-1:nodes[bg][j];
			if(m<0 || !(bands[m].downhill&(1<<d)) || solution.status[m]!=Status::Solved) {
				if(roomTrace)roomTrace->add(TerminalFold,bg*4096+i,roomTrace->wall(m),INT_MIN,0,"Fold neighbor has no solved incoming face");
				consistent=false;break;
			}
			const int r=root(m);
			if(conflict[r] || owner[r]<0 || (witnesses && (p!=plane[r] || o!=owner[r]))) {consistent=false;break;}
			p=plane[r];o=owner[r];++witnesses;
			const auto &a=regions[m],&b=regions[n];
			const auto raw=wallEdgeSamples(bands[m],a,bands[n],b,dx[d],dy[d]);
			if((raw&masks[d])!=masks[d]) {consistent=false;break;}
			for(int k=0;k<8;k++)if(masks[d]&(1<<k)) {
				const int ax=dx[d]?(dx[d]>0?7:0):k,ay=dy[d]?(dy[d]>0?7:0):k;
				const int bx=dx[d]?7-ax:ax,by=dy[d]?7-ay:ay;
				const int vote=solution.base[m]+sample(a,ax,ay)-1-sample(b,bx,by);
				if(datum!=INT_MIN && datum!=vote)consistent=false;
				datum=vote;
			}
		}
		const bool valid=consistent && witnesses==2 && datum>=-32767 && datum<=32767 && datum!=255;
		if(roomTrace)roomTrace->add(TerminalFold,bg*4096+i,-1,datum,valid,
			valid?"Two independent seams agree on a fold base":"Fold lacks two agreeing seams on one owner and plane");
		if(!valid)continue;
		auto &out=solvedCells[bg][i];out.base=datum;out.status=RemasterVisualClaimStatus::Solved;
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
		if(cache) {
			auto &r=cache->result[bg][i];r.base=datum;r.plane=p;r.owner=o;r.status=1;
		}
#endif
	}
	if(saved){saved->exposed=exposed;saved->exposureBase=exposureBase;saved->sheets=*sheetExposure;saved->room=c.roomIndex;saved->romIdentity=c.romIdentity;saved->valid=true;}
	if(roomTrace) {
		roomTrace->stage("Visible walls and boundary sheets: settle placement claims");
		for(int bg=0;bg<2;bg++)for(int cell=0;cell<4096;cell++) {
			const auto &solved=solvedCells[bg][cell];
			if(nodes[bg][cell]<0 && tiles[bg][cell].surface!=Surface::OutOfBounds)continue;
			const int base=solved.status==RemasterVisualClaimStatus::Solved?
				(tiles[bg][cell].surface==Surface::OutOfBounds?boundary.base:solved.base):INT_MIN;
			roomTrace->visual[bg*4096+cell]={int(solved.status),base,solved.component};
			roomTrace->add(VisualResult,bg*4096+cell,-1,base,int(solved.status),S9xRemasterVisualClaimName(solved.status));
		}
		roomTrace->stage("Visible walls and boundary sheets: publish selected pixels");
	}
	} // graph preparation/solve/traversal miss; hits project current occurrences below
#ifdef REMASTER_WALL_BAND_DIAGNOSTICS
	if(cache)cache->diagnosticBoundary=boundary;
#endif
	graphTimer.stop();
	if(staticRoom && !staticHit) {
		cache->staticRoomValid=true;cache->staticProfile=profileGeneration;
		cache->staticPlacedFloor=map1.placedFloorSupport;
		cache->staticAuthoredOffsets={map1.authoredRoomOffsets,map2.authoredRoomOffsets};
		cache->staticQualifiedReachability=qualifiedReachability;
		cache->staticWallFloorOwners={map1.wallFloorOwners,map2.wallFloorOwners};
		cache->staticDatums={map1.hasUnresolvedDoorDatums?map1.roomDiagnostics:nullptr,map2.hasUnresolvedDoorDatums?map2.roomDiagnostics:nullptr};
		std::copy_n(c.collisionAttributes,8192,cache->staticCollision.begin());
		std::fprintf(stderr,"STATIC_ROOM rebuild room=%u solve_ms=%.3f\n",unsigned(c.roomIndex),
			(RemasterLightingTrace::now()-buildStart)*1000.0);
	}
	if(modelOnly)return; // caller publishes against actual raster; no synthetic 512x1024 projection
	RemasterLightingTrace::Scope publishTimer(RemasterLightingTrace::current(),RemasterLightingTrace::VisiblePublish);
	// Change only the actual scene occurrence selected by the shared policy.
	// Clone per placement/base; never mutate physical map arrays or stock pixels.
	// Hashing changes lookup only: insertion/clone IDs still follow the exact
	// scene/main/sub/observed raster first-encounter order below. Never iterate it.
	std::unordered_map<RemasterVisibleFaceCloneKey,uint32_t,RemasterVisibleFaceCloneHash> copies;
	// Exposure's scratch is dead here. Reuse it for an invocation-local,
	// direct-mapped identity memo keyed by BOTH BG/cell and actual occurrence.
	// Different occurrences evict safely; no source pointers survive clone growth.
	for(auto &a:checked)a.fill(0);
	auto annotate=[&](std::vector<RemasterFramePixel> &raster,bool scene) {
	RemasterLightingTrace::traffic(RemasterLightingTrace::VisiblePublish,raster.size()*sizeof(RemasterFramePixel),raster.size()*sizeof(uint32_t));
	for(size_t at=0;at<raster.size();at++) {
		const auto px=raster[at];if(!px.instanceId || px.instanceId>frame.tileInstances.size() || px.tilePixel>=64)continue;
		const auto &inst=frame.tileInstances[px.instanceId-1];int bg=inst.sourceIndex;
		if(inst.source!=RemasterSourceType::Background || bg>1)continue;
		if(c.currentRoomAppearance && S9xRemasterInstanceGeometryUnresolved(inst))continue;
		int x=(c.backgroundScrollX+at%frame.width)&511,y=(c.backgroundScrollY+at/frame.width)&511,cell=y/8*64+x/8;
		if(maps[bg]->hasAuthoredRoomOffset(cell) || maps[bg]->unresolvedDoorPlacement(cell))continue;
		const auto &solved=solvedCells[bg][cell];
		const auto &tile=tiles[bg][cell];const auto word=words[bg][cell];
		if(tile.surface==Surface::OutOfBounds || (solved.component<0 && tile.surface!=Surface::Wall))continue;
		if(checked[bg][cell]!=px.instanceId) {
			checked[bg][cell]=px.instanceId;
#ifdef REMASTER_VISIBLE_FACE_IDENTITY_CHECK
			REMASTER_VISIBLE_FACE_IDENTITY_CHECK();
#endif
			matches[bg][cell]=inst.tileId.hash==tile.tileHash && inst.hFlip==tile.hflip && inst.vFlip==tile.vflip &&
				inst.tileNumber==(word&1023) && inst.palette==((word>>10)&7) && (!(shutter || c.currentRoomAppearance) || inst.ppuPriority==((word>>13)&1));
		}
		if(!matches[bg][cell] || px.tilePixel!=((inst.vFlip?7-y%8:y%8)*8+(inst.hFlip?7-x%8:x%8)))continue;
		const uint64_t mask=solved.mask;
		if(!(mask&(UINT64_C(1)<<px.tilePixel)))continue;
		const auto status=solved.status;
		// A contextual/actor/transition contribution is not this map's placement
		// base. Do not erase it when selecting the separate visual representative.
		int physical=maps[bg]->offsets[cell]==255?0:maps[bg]->offsets[cell];bool physicalConflict=false;
		if(solved.frame) {
			physical=INT_MIN;
			for(const auto &a:maps[bg]->doorframeAttachments)if(a.cell==cell && a.visible && (a.mask&(UINT64_C(1)<<px.tilePixel))) {
				if(physical!=INT_MIN && physical!=a.base)physicalConflict=true;physical=a.base;
			}
		}
		const auto choice=staticRoom?px:selected[at];
		const bool selectedScene=scene && choice.instanceId==px.instanceId && choice.tilePixel==px.tilePixel;
		const int phase=std::abs(inst.diagonalBandPhase);
		const int visualBase=solved.base+phase;
		const bool publish=selectedScene && status==RemasterVisualClaimStatus::Solved && !physicalConflict && inst.heightOffset-phase==physical &&
			(!inst.hasPlacementHeight || inst.diagonalBandPhase<0) && !frame.contextGeometry.count(px.instanceId) &&
			(!phase || (visualBase>=-32767 && visualBase<=32767 && visualBase!=255));
		const int base=publish?visualBase:inst.heightOffset;
	if(roomTrace && scene)roomTrace->publication(bg*4096+cell,publish,base,int(status));
		const RemasterVisibleFaceCloneKey key{px.instanceId,cell,base,publish};auto it=copies.find(key);
		if(it==copies.end()){
			RemasterLightingTrace::Scope cloneTimer(RemasterLightingTrace::current(),RemasterLightingTrace::VisibleClone);
			auto copy=inst;copy.heightOffset=base;copy.visualClaim={status,mask,cell,solved.component,publish};
			// A clone retains any contextual layers; numeric publication above never replaces them.
			auto context=frame.contextGeometry.find(px.instanceId);
			if(context!=frame.contextGeometry.end())frame.contextGeometry.emplace(uint32_t(frame.tileInstances.size()+1),context->second);
			auto location=frame.contextLocations.find(px.instanceId);
			if(location!=frame.contextLocations.end())frame.contextLocations.emplace(uint32_t(frame.tileInstances.size()+1),location->second);
			frame.tileInstances.push_back(copy);it=copies.emplace(key,uint32_t(frame.tileInstances.size())).first;
			RemasterLightingTrace::traffic(RemasterLightingTrace::VisibleClone,sizeof(copy),sizeof(copy));
		}
		raster[at].instanceId=it->second;
	}
	};
	// Scene publication first, then evidence-only stock/observed occurrences.
	// Channel presence and stock art/owner are never changed by annotation.
	annotate(frame.scenePixels,true);annotate(frame.mainPixels,false);annotate(frame.subPixels,false);
	for(auto &raster:frame.observedBgPixels)annotate(raster,false);
	if(hasPlateaus)S9xRemasterPublishRoomBoundary(frame,c,plateauSources.size(),[&](uint32_t id,size_t) -> const RemasterVisibleFaceSource & {
		return plateauSources[id-1];
	},[&](int bg,int cell,int,int) {
		if(maps[bg]->hasAuthoredRoomOffset(cell) || maps[bg]->unresolvedDoorPlacement(cell))return RemasterRoomBoundaryCell{};
		const auto &tile=tiles[bg][cell];if(tile.surface!=Surface::OutOfBounds)return RemasterRoomBoundaryCell{};
		auto claim=solvedCells[bg][cell];claim.status=boundary.status;
		return RemasterRoomBoundaryCell{&tile,words[bg][cell],claim,boundary.base};
	},staticRoom);
}
#endif
