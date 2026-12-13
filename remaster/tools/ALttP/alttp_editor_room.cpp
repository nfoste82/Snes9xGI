// ROM-default Map and Room Tile Editor adapter. No live emulator, observed
// ingress, or independently reconstructed solve rules. The exports carry
// evidence, not approval of any room/state.
#include "../../runtime/remaster.h"
#include "../../../sha256.cpp"
#include <iostream>
#include <stdexcept>

namespace {
using Bytes=std::vector<uint8_t>;
constexpr int cells=4096;
constexpr size_t vramOffset=14+224*(30+256*6);

Bytes read(const char *path,size_t max)
{
	std::ifstream in(path,std::ios::binary|std::ios::ate);
	const auto size=in.tellg();
	if(size<0 || uint64_t(size)>max)throw std::runtime_error(std::string("invalid input size: ")+path);
	Bytes b(static_cast<size_t>(size));in.seekg(0);
	if(!in.read(reinterpret_cast<char *>(b.data()),size))throw std::runtime_error(std::string("cannot read input: ")+path);
	return b;
}

uint16_t word(const Bytes &b,size_t i) { return b[i]|(b[i+1]<<8); }
bool magic(const Bytes &b,const char *s) { return b.size()>=8 && !std::memcmp(b.data(),s,8); }

constexpr unsigned lorom(unsigned a) { return ((a>>1)&0xf8000)|(a&0x7fff); }

uint8_t romCollisionMode(const Bytes &rom,uint16_t room)
{
	// USA Dungeon_LoadHeader: bank 04 room header pointer table. The 04:FFEF
	// entry is the empty header, as used by the linked ROM renderer.
	const uint16_t ptr=word(rom,lorom(0x04f502+2*room));
	return ptr==0xffef?0:(rom[lorom(0x040000|ptr)]>>2)&7;
}

std::string sha(Bytes &b)
{
	unsigned char bytes[32];sha256sum(b.data(),static_cast<unsigned>(b.size()),bytes);
	std::ostringstream out;out<<std::hex<<std::setfill('0');
	for(auto v:bytes)out<<std::setw(2)<<unsigned(v);
	return out.str();
}

struct RoomInputs {
	std::array<uint8_t,16384> maps{}; // BG2 then BG1 in the engine
	std::array<uint16_t,8192> diagonalWriters{};
	std::array<uint16_t,8192> finalValueWriters{};
	uint16_t room;
	uint16_t graphicsBase[2]{};
	size_t unattributed=0, untraced=0;
	RoomInputs(const Bytes &raw,const Bytes &attr,const Bytes &prov,const Bytes &rom)
	{
		if(raw.size()!=vramOffset+65536+512 || !magic(raw,"ALTPPD1\0"))throw std::runtime_error("expected complete ALTPPD1 snapshot");
		room=word(raw,8);
		if(room>=320)throw std::runtime_error("room ID outside 0..319");
		if(attr.size()!=8202 || !magic(attr,"ALTPAT1\0") || word(attr,8)!=room)
			throw std::runtime_error("expected both ALTPAT1 attribute planes for the snapshot room");
		if(prov.size()<12 || !magic(prov,"ALTPRV1\0") || word(prov,8)!=room)
			throw std::runtime_error("expected ALTPRV1 provenance for the snapshot room");
		const unsigned count=word(prov,10);const size_t start=12+count*10;
		if(prov.size()!=start+32768)throw std::runtime_error("incomplete ALTPRV1 writer/word inventory");
		const auto stream=[&](unsigned ptr){const size_t at=lorom(ptr);return unsigned(word(rom,at))|(unsigned(rom[at+2])<<16);};
		const auto roomStream=stream(0x1f8000+room*3);
		const auto defaultStream=stream(0x84ef2f+3*(rom[lorom(roomStream+1)]>>2));
		std::vector<int> handlers(count+1,0);
		std::array<unsigned,4> ordinals{};
		unsigned previousPhase=0;
		for(unsigned n=0;n<count;++n) {
			const size_t pos=12+n*10;const unsigned phase=word(prov,pos),door=word(prov,pos+8);
			if(phase>=4 || phase<previousPhase || door>1 || word(prov,pos+2)!=ordinals[phase]++)throw std::runtime_error("malformed ALTPRV1 writer record");
			previousPhase=phase;
			const unsigned streamBase=phase?roomStream:defaultStream,source=streamBase+word(prov,pos+4);
			const unsigned rawObject=word(prov,pos+6);
			if(door || (rawObject&0xfc)==0xfc || (source>>16)!=(streamBase>>16) || (source&0xffff)>0xfffd ||
				word(rom,lorom(source))!=rawObject)continue;
			const int handler=rom[lorom(source)+2];
			if(handler>=9 && handler<=32)handlers[n+1]=handler;
		}
		for(int bg=0;bg<2;bg++) {
			const unsigned map=word(raw,18+10*bg),graphics=word(raw,20+10*bg);
			if((word(raw,22+10*bg)&3)!=3 || map>=32768 || graphics>=32768)
				throw std::runtime_error("expected two complete 64x64 PPU maps");
			graphicsBase[bg]=graphics*2;
			for(int i=0;i<cells;i++) {
				const int x=i%64,y=i/64;
				const unsigned index=(map+(y/32)*2048+(x/32)*1024+(y%32)*32+x%32)&32767;
				const size_t at=2*(bg*cells+i);
				const uint16_t w=word(raw,vramOffset+index*2),owner=word(prov,start+at);
				if(w!=word(prov,start+16384+at))throw std::runtime_error("ALTPRV1 final word differs from ALTPPD1");
				if(owner!=0xffff && owner>count)throw std::runtime_error("ALTPRV1 cell references an unknown writer");
				unattributed+=owner==0;untraced+=owner==0xffff;
				finalValueWriters[bg*cells+i]=owner;
				if(owner && owner!=0xffff && handlers[owner]) {
					const size_t pos=12+(owner-1)*10;
					const int obj=word(prov,pos+6),h=handlers[owner]-9;
					const int dx=x-((obj&255)>>2),step=(h%4==0 || h%4==3)?-1:1;
					const int row=y-(obj>>10)-dx*step,length=(obj&3)*4+((obj>>8)&3)+6;
					const int offset=0x420+h*10;
					if(dx>=0 && dx<length && row>=0 && row<5 && word(rom,0x1b52+offset+2*row)==w)
						diagonalWriters[bg*cells+i]=owner;
				}
				const unsigned target=2*((1-bg)*cells+i);maps[target]=uint8_t(w);maps[target+1]=uint8_t(w>>8);
			}
		}
	}
};

void number(int v,int missing=255) { if(v==missing)std::cout<<"null";else std::cout<<v; }

constexpr int missingBase=INT_MIN; // 255 is legal for a derived visual boundary, not a physical map base
using Boundary=S9xRemasterVisibleFace::RoomBoundaryDatum;
using Samples=std::array<int16_t,64>;

struct VisualProjection {
	const char *reason="model_not_solved", *localSource="missing";
	uint64_t mask=0;
	int base=missingBase;
	const Samples *local=nullptr;
	bool boundaryZero=false;
};

// This is the conditional, pre-raster part of resident scene publication.
// No instance, donor, stock buffer, priority order or exposure is invented.
// The exact final map/graphics occurrence is supplied by RoomInputs, and all
// checks we cannot attest about a live occurrence remain publication conditions.
VisualProjection visualProjection(const RemasterVisibleFaceSolvedCell &v,
	const RemasterDungeonFloorContext::Placement &t,const RemasterDungeonHeightMap &m,
	const RemasterDungeonFrameRegionIndex &regions,int cell,uint16_t word,bool split,
	bool context,const char *source,const Samples *local,const RemasterDungeonHeightMap::DiagonalBand *band)
{
	using Surface=RemasterDungeonFloorContext::Surface;
	VisualProjection out;
	if(m.hasAuthoredRoomOffset(cell)){out.reason="authored_offset_precedence";return out;}
	if(m.unresolvedDoorPlacement(cell)){out.reason="door_room_datum_unresolved";return out;}
	if(v.status!=RemasterVisualClaimStatus::Solved)return out;
	if(!t.tileHash || !t.opaqueMask || m.producerHashes[cell]!=t.tileHash ||
		m.producerFlips[cell]!=(t.hflip|(t.vflip<<1)) || t.hflip!=bool(word&0x4000) || t.vflip!=bool(word&0x8000)) {
		out.reason="placement_identity_mismatch";return out;
	}
	if(context || t.stairSourceAmbiguous){out.reason="context_or_source_ambiguous";return out;}
	if(m.currentOccurrenceStatus) {
		const auto status=(*m.currentOccurrenceStatus)[cell];
		if(status==RemasterOccurrenceGeometryStatus::Conflict || status==RemasterOccurrenceGeometryStatus::Unresolved) {
			out.reason="occurrence_conflict";return out;
		}
	}
	if(t.surface==Surface::OutOfBounds) {
		// Room-boundary publisher permits generated flat zero only on a
		// qualified boundary (not as a substitute for missing wall relief).
		if(split || t.opaqueMask!=UINT64_MAX || t.hasHeight!=bool(local) || (local && *local!=t.height)) {
			out.reason="boundary_source_mismatch";return out;
		}
		out.boundaryZero=!local;
	} else {
		if((v.component<0 && t.surface!=Surface::Wall) || split!=v.frame) {
			out.reason="mixed_or_unsupported_owner";return out;
		}
		if((m.placedFloorSupport && (*m.placedFloorSupport)[cell].plane<2) || m.producerObstacle[cell] || m.producerOwnedStair[cell]) {
			out.reason="non_visual_owner";return out;
		}
		if(band) {
			if(band->preview || band->word!=word || m.offsets[cell]==255 || band->base-m.offsets[cell]!=band->phase ||
				local!=&band->local || !t.hasHeight) {out.reason="placement_height_precedence";return out;}
			for(unsigned k=0;k<64;k++)if(int((*local)[k])+band->phase!=t.height[k]) {
				out.reason="diagonal_source_mismatch";return out;
			}
		} else if(local && (!t.hasHeight || *local!=t.height ||
			(std::strcmp(source,"authored_default") && std::strcmp(source,"authored_flip")))) {
			out.reason="placement_height_precedence";return out;
		}
	}
	out.mask=v.mask&t.opaqueMask;
	if(v.frame)for(unsigned k=0;k<64;k++)if(out.mask&(UINT64_C(1)<<k)) {
		int frame=255;bool conflict=false;
		for(int n=regions.first[cell];n>=0;n=regions.next[n]) {
			const auto &a=m.doorframeAttachments[n];
			if(!a.visible || !(a.mask&(UINT64_C(1)<<k)))continue;
			conflict |= frame!=255 && frame!=a.base;
			frame=a.base;
		}
		const auto pixel=S9xRemasterDungeonDoorBaseAt(m,regions,cell,k,[&]{return local?int((*local)[k]):0;});
		if(conflict || !pixel.known() || pixel.base!=frame)out.mask&=~(UINT64_C(1)<<k);
	}
	if(!out.mask){out.reason="no_qualified_opaque_pixels";return out;}
	out.base=v.base+(band?band->phase:0);
	if(band && (out.base < -32767 || out.base > 32767 || out.base==255)) {
		out.mask=0;out.base=missingBase;out.reason="invalid_diagonal_base";return out;
	}
	out.local=local;out.localSource=out.boundaryZero?"boundary_flat_runtime":source;
	out.reason=local || out.boundaryZero?"selected_occurrence_required":"missing_local_height";
	return out;
}

constexpr const char *authoringGroups[]={"missing_local", "unresolved_base", "partial_mixed_or_unsupported",
	"live_visibility_order_unknown", "stale_authored_identity"};
struct Coverage {
	struct Counter {
		unsigned placements=0,pixels=0;
		int example=-1;
		void add(int i,unsigned n,bool includeEmpty=false){if(!n && !includeEmpty)return;++placements;pixels+=n;if(example<0)example=i;}
	};
	Counter opaque,known,conditional,physicalConflicts;
	std::array<Counter,5> groups;
};

unsigned pixels(uint64_t mask) {
	unsigned n=0;while(mask){mask&=mask-1;++n;}return n;
}

void maskJson(uint64_t mask) {
	std::cout<<'"'<<std::hex<<std::setw(16)<<std::setfill('0')<<mask<<std::dec<<'"';
}

// A visual model's anchor is conditional, not a substitute for a withheld
// occurrence datum. The explicit pin takes the separate physical path below.
uint64_t effectiveKnownMask(const RemasterDungeonHeightMap &m,int cell,uint64_t opaque,
	uint64_t conditional,uint64_t physical,uint64_t local)
{
	return m.unresolvedDoorPlacement(cell)?0:opaque&(conditional|(physical&local));
}

void exportCounter(const Coverage::Counter &v) {
	std::cout<<"{\"placements\":"<<v.placements<<",\"opaque_pixels\":"<<v.pixels<<",\"example\":";
	if(v.example<0)std::cout<<"null";
	else std::cout<<"{\"x\":"<<v.example%64<<",\"y\":"<<v.example/64<<'}';
	std::cout<<'}';
}

int projectBase(const RemasterDungeonFloorContext::Placement &t,const RemasterDungeonHeightMap &map,
	int cell,const Boundary &datum,bool split,bool pinned)
{
	if(!t.opaqueMask || split)return missingBase;
	if(!pinned && map.unresolvedDoorPlacement(cell))return missingBase;
	if(t.surface==RemasterDungeonFloorContext::Surface::OutOfBounds && !pinned)
		return datum.status==RemasterVisualClaimStatus::Solved && !t.stairSourceAmbiguous && t.opaqueMask==UINT64_MAX &&
			t.tileHash && map.producerHashes[cell]==t.tileHash && map.producerFlips[cell]==(t.hflip|(t.vflip<<1))?datum.base:missingBase;
	return map.offsets[cell]==255?missingBase:map.offsets[cell];
}

// Pin authoring is separate from physical/visual projection. A numeric base
// is not a lossless pin when the local source depends on a mixed-floor datum,
// even when the clamp happens to leave all samples unchanged today (e.g. 0).
// An existing pin suppresses that source; retain the warning on replacement
// using the already exported unedited solve, without changing either result.
bool mixedFloorPinGuard(int mixed,bool pinned,const RemasterDungeonHeightMap &calculated,
	int cell,bool sheet,int calculatedBase,const Samples *uncontextualLocal)
{
	return uncontextualLocal && (mixed!=255 || (pinned && !sheet && calculatedBase!=missingBase &&
		S9xRemasterMixedFloorBase(calculated,cell)!=255));
}

bool ownsDoorwayProjection(const RemasterDungeonFloorContext::Placement &t,const RemasterDungeonHeightMap &map,
	const RemasterDungeonFrameRegionIndex &index,int cell)
{
	if(t.surface==RemasterDungeonFloorContext::Surface::OutOfBounds || map.hasAuthoredRoomOffset(cell) || map.unresolvedDoorPlacement(cell) ||
		map.producerAuthoredObstacle[cell] || map.producerOwnedWall[cell] || map.producerOwnedStair[cell] ||
		map.producerHashes[cell]!=t.tileHash || map.producerFlips[cell]!=(t.hflip|(t.vflip<<1)))return false;
	for(int n=index.first[cell];n>=0;n=index.next[n])if(map.doorframeAttachments[n].visible)return true;
	return false;
}

// Editor reference only. Masks and local samples are canonical, like DoorBaseAt.
// Agreement on a frame datum is not proof of complete per-pixel geometry.
int doorwayDisplayEditReference(const RemasterDungeonFloorContext::Placement &t,const RemasterDungeonHeightMap &map,
	const RemasterDungeonFrameRegionIndex &index,int cell,const std::array<int16_t,64> *local)
{
	if(!t.tileHash || !t.opaqueMask || !ownsDoorwayProjection(t,map,index,cell))return missingBase;
	int reference=missingBase;
	uint64_t frame=0,opening=0;
	for(int n=index.first[cell];n>=0;n=index.next[n]) {
		const auto &a=map.doorframeAttachments[n];if(!a.visible)continue;
		if(a.openingBase!=255)opening|=t.opaqueMask&~a.mask;
		const auto pixels=t.opaqueMask&a.mask;
		if(!pixels)continue;
		if(a.base==255 || (reference!=missingBase && reference!=a.base))return missingBase;
		reference=a.base;frame|=pixels;
	}
	if(reference==missingBase || (!local && (frame&opening)))return missingBase;
	for(unsigned k=0;k<64;k++)if(t.opaqueMask&(UINT64_C(1)<<k)) {
		int openingBase=255;
		for(int n=index.first[cell];n>=0;n=index.next[n]) {
			const auto &a=map.doorframeAttachments[n];
			if(!a.visible || a.openingBase==255 || (a.mask&(UINT64_C(1)<<k)))continue;
			if(openingBase!=255 && openingBase!=a.openingBase)return missingBase;
			openingBase=a.openingBase;
		}
		const auto pixel=S9xRemasterDungeonDoorBaseAt(map,index,cell,k,[&]{return local?int((*local)[k]):0;});
		if(pixel.conflict || ((frame&(UINT64_C(1)<<k)) && (!pixel.known() || pixel.base!=reference)))return missingBase;
	}
	return reference;
}

Coverage exportBg(const RemasterProfile &p,int bg,const RoomInputs &input,
	const RemasterDungeonFloorContext::Placement *tiles,const RemasterDungeonHeightMap &m,
	const Boundary &boundary,const Boundary &calculatedBoundary,const RemasterVisibleFaceTemplateCache &visual,
	const std::array<bool,cells*2> &orderSensitive)
{
	using Surface=RemasterDungeonFloorContext::Surface;
	Coverage coverage;
	const auto &calculated=m.withoutRoomOffsets?*m.withoutRoomOffsets:m;
	const RemasterDungeonFrameRegionIndex regions(&m),calculatedRegions(&calculated);
	std::array<const Samples *,cells> previews{};
	for(const auto &v:m.localHeightPreviews)if(v.cell>=0 && v.cell<cells && !previews[v.cell])previews[v.cell]=&v.height;
	using Band=RemasterDungeonHeightMap::DiagonalBand;
	auto bands=std::make_unique<std::array<const Band *,cells>>(),calculatedBands=std::make_unique<std::array<const Band *,cells>>();
	for(const auto &v:m.diagonalBands)(*bands)[v.cell]=&v;
	for(const auto &v:calculated.diagonalBands)(*calculatedBands)[v.cell]=&v;
	for(int i=0;i<cells;i++) {
		if(bg || i)std::cout<<',';
		const auto &t=tiles[i];const RemasterTileContentId tile{t.tileHash,1,4};
		const RemasterContextLocation at{input.room,uint16_t(i%64),uint16_t(i/64),uint8_t(bg)};
		const int w=(1-bg)*8192+2*i;
		const auto edit=p.roomOffsets.find(at);
		const bool applied=m.hasAuthoredRoomOffset(i);
		const bool guard=edit!=p.roomOffsets.end() && S9xRemasterRoomOffsetMatches(edit->second,t.tileHash,t.hflip,t.vflip);
		const bool sheet=t.surface==Surface::OutOfBounds;
		const bool split=ownsDoorwayProjection(t,m,regions,i),calculatedSplit=ownsDoorwayProjection(t,calculated,calculatedRegions,i);
		const int physicalBase=projectBase(t,m,i,boundary,split,applied),
			calculatedPhysical=projectBase(t,calculated,i,calculatedBoundary,calculatedSplit,false);
		const auto *band=!applied && physicalBase!=missingBase?(*bands)[i]:nullptr;
		const auto *calculatedBand=calculatedPhysical!=missingBase?(*calculatedBands)[i]:nullptr;
		const int base=band?band->base:physicalBase,calculatedBase=calculatedBand?calculatedBand->base:calculatedPhysical;
		unsigned planes=0;bool conflict=false;
		for(int j=0;j<2;j++)if(m.roomDiagnostics) {
			const auto &d=m.roomDiagnostics->cells[j*cells+i];
			conflict|=d.heightConflict;
			if(!sheet && base!=missingBase && (m.hasAuthoredRoomFloor(j,i) || m.structuralPlaneOffsets[j][i]==physicalBase ||
				(!applied && d.floorId>=0 && !d.wall && d.floorBase==base && m.planeOffsets[j][i]==base)))planes|=1u<<j;
		}
		if(m.placedFloorSupport) {
			const auto &v=(*m.placedFloorSupport)[i];
			if(!sheet && base!=missingBase && m.acceptsPlacedFloorDatum(i,v) && v.base==base)planes|=1u<<v.plane;
		}
		const auto a=p.assets.find(tile);
		const auto *asset=a==p.assets.end()?nullptr:&a->second;
		const auto contexts=p.tileContexts.find(tile);
		const auto *context=contexts==p.tileContexts.end()?nullptr:S9xRemasterTileContextAt(p,tile,contexts->second,&at);
		const Samples *intrinsic=nullptr;
		const char *source="missing";
		if(context) {
			if(context->hasHeight){intrinsic=&context->height;source="authored_context";}
		} else {
			const auto *flip=asset && asset->geometryByFlip?&asset->flipGeometry[S9xRemasterGeometryFlipIndex(t.hflip,t.vflip)]:nullptr;
			if(flip && flip->hasHeight){intrinsic=&flip->height;source="authored_flip";}
			else if(asset && asset->hasHeight){intrinsic=&asset->height;source="authored_default";}
		}
		const Samples *local=intrinsic;
		Samples generated{};
		const int mixed=!context && !sheet && base!=missingBase?S9xRemasterMixedFloorBase(m,i):255;
		const bool mixedLocal=mixed!=255 && local;
		if(!context) {
			if(mixedLocal) {generated=S9xRemasterMixedFloorHeight(*local,base,mixed);local=&generated;source="mixed_floor";}
			else if(!sheet && base!=missingBase && m.fallbackDirections[i] && !m.producerObstacle[i] && t.surface!=Surface::Stair) {
				generated.fill(7);
				for(int d=0;d<4;d++)if(m.fallbackDirections[i]&(1<<d))for(int n=0;n<64;n++) {
					const int x=t.hflip?7-n%8:n%8,y=t.vflip?7-n/8:n/8;
					generated[n]=std::min<int16_t>(generated[n],d==0?7-y:d==1?y:d==2?7-x:x);
				}
				local=&generated;source="fallback_ramp";
			} else if(band) {
				local=&band->local;source=band->preview?"diagonal_band_continuation":"diagonal_band_authored";
			} else if(!sheet && base!=missingBase && previews[i] && (!m.producerObstacle[i] || m.producerGeneratedObstacle[i])) {
				local=previews[i];source="runtime_preview";
			}
		}
		if(!local && base!=missingBase && !conflict && (planes==1 || planes==2) &&
			(t.surface==Surface::Floor || t.diagnosticAuthoredFloor) && !m.producerObstacle[i] && !m.producerOwnedStair[i]) {
			const int plane=planes==2;
			if(m.hasAuthoredRoomFloor(plane,i) || (m.roomDiagnostics && m.roomDiagnostics->cells[plane*cells+i].planeObserved &&
				m.roomDiagnostics->cells[plane*cells+i].floorBase==base && m.planeOffsets[plane][i]==base)) {
				generated.fill(0);local=&generated;source="supported_floor";
			}
		}
		std::array<int,64> pixelBases,pixelHeights;
		bool pixelKnown=false,pixelConflict=false;
		if(split) {
			pixelBases.fill(missingBase);pixelHeights.fill(missingBase);
			for(unsigned k=0;k<64;k++)if(t.opaqueMask&(UINT64_C(1)<<k)) {
				// Canonical indices; the browser applies the H/V transform once
				// to both geometry and artwork. Opening compensation matches live.
				const auto pixel=S9xRemasterDungeonDoorBaseAt(m,regions,i,k,[&]{return local?int((*local)[k]):0;});
				pixelConflict|=pixel.conflict;
				if(!pixel.known())continue;
				pixelBases[k]=pixel.base;
				bool frame=false;
				for(int n=regions.first[i];n>=0;n=regions.next[n]) {
					const auto &a=m.doorframeAttachments[n];
					frame|=a.visible && a.base!=255 && (a.mask&(UINT64_C(1)<<k));
				}
				if(local || !frame){pixelHeights[k]=pixel.base+(local?(*local)[k]:0);pixelKnown=true;}
			}
		}
		const char *status=applied?(m.hasRoomGeometry?"authored":"authored_surface_only"):edit!=p.roomOffsets.end()&&!guard?"stale":!t.opaqueMask?"transparent":
			split?(pixelConflict?"conflict":pixelKnown?"calculated_per_pixel":"unresolved"):
			sheet?(base!=missingBase?"calculated_boundary":t.stairSourceAmbiguous || boundary.status==RemasterVisualClaimStatus::Unsupported?"unsupported":"unresolved"):
			conflict?"conflict":base!=missingBase?"calculated":m.unresolvedDoorPlacement(i)?"unresolved":
			!m.hasRoomGeometry || t.surface==Surface::Unknown?"unsupported":"unresolved";
		std::cout<<"{\"background\":"<<bg<<",\"x\":"<<at.x<<",\"y\":"<<at.y<<",\"tile_hash\":\""<<RemasterProfileSerialization::TileId(tile)
			<<"\",\"word\":"<<(input.maps[w]|(input.maps[w+1]<<8))<<",\"hflip\":"<<(t.hflip?"true":"false")
			<<",\"vflip\":"<<(t.vflip?"true":"false")<<",\"base\":";
		number(base,missingBase);std::cout<<",\"calculated_base\":";number(calculatedBase,missingBase);
		const int reference=split?doorwayDisplayEditReference(t,m,regions,i,intrinsic):base;
		const int calculatedReference=!calculatedSplit?calculatedBase:(&calculated==&m && split)?reference:
			doorwayDisplayEditReference(t,calculated,calculatedRegions,i,intrinsic);
		const auto referenceSource=[](int value,bool perPixel){return value==missingBase?"unknown":perPixel?"visible_doorway_frame":"placement_base";};
		std::cout<<",\"active_per_pixel\":"<<(split && t.opaqueMask?"true":"false")<<",\"display_edit_reference\":";
		number(reference,missingBase);std::cout<<",\"display_edit_reference_source\":\""<<referenceSource(reference,split)
			<<"\",\"calculated_display_edit_reference\":";
		number(calculatedReference,missingBase);std::cout<<",\"calculated_display_edit_reference_source\":\""
			<<referenceSource(calculatedReference,calculatedSplit)<<'"';
		std::cout<<",\"authored_offset\":";number(edit==p.roomOffsets.end()?255:edit->second.offset);
		if(calculatedSplit)std::cout<<",\"calculated_per_pixel\":true";
		if(calculated.unresolvedDoorPlacement(i))std::cout<<",\"calculated_base_reason\":\"door_room_datum_unresolved\"";
		std::cout<<",\"authored_applied\":"<<(applied?"true":"false")<<",\"status\":\""<<status<<"\",\"plane\":";
		number(!conflict&&(planes==1 || planes==2)?int(planes==2):255);
		if(band)std::cout<<",\"diagonal_band_phase\":"<<band->phase;
		std::cout<<",\"writer\":";number(input.finalValueWriters[bg*cells+i],65535);
		std::cout<<",\"local_source\":\""<<source<<"\",\"has_local_height\":"<<(local?"true":"false")<<",\"local_min\":";
		number(local?*std::min_element(local->begin(),local->end()):INT_MIN,INT_MIN);
		std::cout<<",\"local_max\":";number(local?*std::max_element(local->begin(),local->end()):INT_MIN,INT_MIN);
		if(local) {
			std::cout<<",\"local_height\":[";
			for(int n=0;n<64;n++) {if(n)std::cout<<',';std::cout<<(*local)[n];}
			std::cout<<']';
		}
		if(split) {
			std::cout<<",\"doorway_regions\":[";
			bool first=true;
			for(int n=regions.first[i];n>=0;n=regions.next[n]) {
				const auto &a=m.doorframeAttachments[n];if(!a.visible)continue;
				if(!first)std::cout<<',';
				first=false;
				std::cout<<"{\"frame_mask\":\""<<std::hex<<std::setw(16)<<std::setfill('0')<<a.mask<<std::dec
					<<"\",\"plane\":"<<a.plane<<",\"frame_base\":";number(a.base);
				std::cout<<",\"opening_base\":";number(a.openingBase);std::cout<<'}';
			}
			const auto samples=[](const auto &values) {
				for(int k=0;k<64;k++){if(k)std::cout<<',';number(values[k],missingBase);}
			};
			std::cout<<"],\"pixel_base\":[";samples(pixelBases);
			std::cout<<"],\"pixel_effective_height\":[";samples(pixelHeights);std::cout<<']';
		}
		const bool model=visual.solved && visual.solved->valid;
		const auto *v=model?&visual.solved->cells[bg][i]:nullptr;
		const auto projection=v?visualProjection(*v,t,m,regions,i,uint16_t(input.maps[w]|input.maps[w+1]<<8),
			split,context!=nullptr,source,local,band):VisualProjection{};
		const bool order=orderSensitive[bg*cells+i];
		const bool claimed=projection.mask && (projection.local || projection.boundaryZero);
		const uint64_t visualMask=claimed?projection.mask:0;
		if(v && t.opaqueMask && (v->component>=0 || t.surface==Surface::Wall || sheet || order)) {
			std::cout<<",\"visual_claim\":{\"status\":\""<<S9xRemasterVisualClaimName(v->status)
				<<"\",\"publication\":\""<<(claimed?"conditional":"unavailable")
				<<"\",\"reason\":\""<<projection.reason<<"\",\"component\":";
			number(v->component,-1);
			std::cout<<",\"base\":";number(projection.base,missingBase);
			std::cout<<",\"frame\":"<<v->frame<<",\"order_sensitive\":"<<order
				<<",\"mask\":";maskJson(projection.mask);
			std::cout<<",\"local_source\":\""<<projection.localSource<<'"';
			if(claimed) {
				std::cout<<",\"effective_height\":[";
				for(unsigned k=0;k<64;k++) {
					if(k)std::cout<<',';
					number(visualMask&(UINT64_C(1)<<k)?projection.base+(projection.local?(*projection.local)[k]:0):missingBase,missingBase);
				}
				std::cout<<']';
			}
			std::cout<<'}';
		}
		std::cout<<",\"opaque_mask\":";maskJson(t.opaqueMask);
		uint64_t physicalKnown=0,localKnown=0,missingLocal=0,missingDatum=0;
		for(unsigned k=0;k<64;k++) {
			const uint64_t bit=UINT64_C(1)<<k;
			if(!(t.opaqueMask&bit) || (visualMask&bit))continue;
			const bool hasBase=projection.mask&bit || (split?pixelBases[k]!=missingBase:base!=missingBase && (applied || (!conflict && !sheet)));
			const bool hasLocal=local || (split && pixelHeights[k]!=missingBase);
			if(hasBase && (!sheet || applied || split))physicalKnown|=bit;
			if(hasLocal)localKnown|=bit;
			if(!hasBase)missingDatum|=bit;
			if(!hasLocal)missingLocal|=bit;
		}
		const bool unsupported=!model || !m.hasRoomGeometry || t.surface==Surface::Unknown ||
			(v && v->status==RemasterVisualClaimStatus::Unsupported && (sheet || t.surface==Surface::Wall));
		const uint64_t known=effectiveKnownMask(m,i,t.opaqueMask,visualMask,physicalKnown,localKnown);
		std::cout<<",\"effective_known_mask\":";maskJson(known);
		const bool mixedPin=mixedFloorPinGuard(mixed,applied,calculated,i,sheet,calculatedBase,context?nullptr:intrinsic);
		if(mixedPin)
			std::cout<<",\"offset_pin_guard\":\"mixed_floor\"";
		const std::array<uint64_t,5> issues={missingLocal,missingDatum,
			(split || mixedPin || unsupported || (projection.mask && projection.mask!=t.opaqueMask))?t.opaqueMask:0,
			t.opaqueMask,edit!=p.roomOffsets.end() && !guard?t.opaqueMask:0};
		std::cout<<",\"authoring_issues\":[";
		bool comma=false;
		for(size_t j=0;j<issues.size();j++)if(issues[j] || (j==4 && edit!=p.roomOffsets.end() && !guard)) {
			coverage.groups[j].add(i,pixels(issues[j]),j==4);
			if(comma)std::cout<<',';
			std::cout<<'"'<<authoringGroups[j]<<'"';comma=true;
		}
		std::cout<<']';
		coverage.opaque.add(i,pixels(t.opaqueMask));coverage.known.add(i,pixels(known));
		coverage.conditional.add(i,pixels(visualMask));
		if(conflict || pixelConflict)coverage.physicalConflicts.add(i,pixels(t.opaqueMask));
		std::cout<<'}';
	}
	return coverage;
}
} // namespace

#ifndef ALTTP_EDITOR_ROOM_LIBRARY
int main(int argc,char **argv)
{
	try {
		if(argc!=6 && argc!=9)throw std::runtime_error("usage: alttp-room-editor RAW ATTR PROV PROFILE ROM [DEFAULT_LINK_X DEFAULT_LINK_Y DEFAULT_PLANE]");
		const auto raw=read(argv[1],vramOffset+65536+512),attr=read(argv[2],8202),prov=read(argv[3],12+65535*10+32768);
		auto rom=read(argv[5],1048576);
		const std::string supported="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
		if(rom.size()!=1048576 || sha(rom)!=supported)throw std::runtime_error("unsupported ROM fingerprint (unheadered ALTTP USA required)");
		RemasterProfile p;std::vector<RemasterProfileDiagnostic> errors;
		const auto profileSha=[&]{auto bytes=read(argv[4],128*1024*1024);return sha(bytes);}(); // private service snapshot
		if(!S9xRemasterLoadProfile(argv[4],p,errors))
			throw std::runtime_error(errors.empty()?"could not load profile":("profile line "+std::to_string(errors.front().line)+": "+errors.front().message));
		if(p.romSha256!=supported)throw std::runtime_error("profile ROM fingerprint does not match the verified ROM");
		RoomInputs input(raw,attr,prov,rom);
		RemasterDungeonFloorContext c;
		c.verifiedAlttpRom=c.indoors=true;c.module=7;c.roomIndex=input.room;c.hasLinkMovementSeed=false;
		c.collisionAttributes=attr.data()+10;c.graphics=raw.data()+vramOffset;c.constructedMaps=input.maps.data();
		c.graphicsBase=input.graphicsBase[1];c.bg1GraphicsBase=input.graphicsBase[0];
		c.dungeonTemplateData=rom.data()+0x1b52;
		c.diagonalWriters=&input.diagonalWriters;
		c.diagonalFinalValueWriters=&input.finalValueWriters;
		c.collisionMode=romCollisionMode(rom,input.room);
		const std::string ingressPath=std::string(argv[1])+".dungeon-ingress.bin";
		if(std::ifstream(ingressPath,std::ios::binary).good() &&
			!S9xRemasterReadDungeonIngress(ingressPath,input.room,c.constructedMaps,c.collisionAttributes,c.ingress))
			throw std::runtime_error("room door inventory does not match the complete ROM-default snapshot");
		if(argc==9) {
			const auto coordinate=[](const char *arg,int maximum) {
				size_t end=0;const int n=std::stoi(arg,&end);
				if(arg[end] || n<0 || n>maximum)throw std::runtime_error("invalid ROM-default movement seed");
				return n;
			};
			c.linkX=coordinate(argv[6],496);c.linkY=coordinate(argv[7],487);c.linkPlane=coordinate(argv[8],1);
			c.hasLinkMovementSeed=c.collisionMode==0;
		}
		S9xRemasterDungeonStairsFromAttributes(c);
		auto movement=std::make_unique<RemasterDungeonMovementCache>();c.movementCache=movement.get();
		std::array<uint8_t,16384> swapped;
		auto lower=S9xRemasterDungeonBg1Context(c,swapped);
		using Placement=RemasterDungeonFloorContext::Placement;
		auto bg1=std::make_unique<std::array<Placement,cells>>(),bg2=std::make_unique<std::array<Placement,cells>>();
		S9xRemasterDungeonPlacements(c,p,*bg2);c.placements=bg2->data();
		S9xRemasterDungeonPlacements(lower,p,*bg1);lower.placements=bg1->data();
		c.peerProducerPlacements=lower.placements;lower.peerProducerPlacements=c.placements;
		auto m1=std::make_unique<RemasterDungeonHeightMap>(),m2=std::make_unique<RemasterDungeonHeightMap>();
		const bool canSolve=c.collisionMode==0 && p.upperFloorHeight!=0;
		// One immutable actual-collision proof for the BG pair and its ordered
		// rebuild. The no-Link fallback gets its own independent graph.
		if(canSolve)c.reachability=lower.reachability=S9xRemasterBuildDungeonReachability(c);
		bool seedRejected=false;
		if(canSolve) {
			const auto solve=[&](auto bg2Context,auto bg1Context,auto &first,auto &second) {
				if(!S9xRemasterSolveIndependentDungeonBg2(bg2Context,p.upperFloorHeight,second))throw std::runtime_error("independent BG2 solve unavailable");
				if(!S9xRemasterSolveDungeonBg1FromBg2(bg1Context,bg2Context,second,p.upperFloorHeight,first))throw std::runtime_error("BG1 peer solve unavailable");
				if(S9xRemasterDungeonImportBg1(bg2Context,bg1Context,first)) {
					auto candidate=std::make_unique<RemasterDungeonHeightMap>();
					if(!S9xRemasterBuildDungeonHeightMap(bg2Context,p.upperFloorHeight,*candidate))throw std::runtime_error("BG2 relation solve unavailable");
					second=std::move(*candidate); // stable pointer held by the BG1 view
				}
				S9xRemasterWitnessLowerWallAprons(bg1Context,first);
			};
			solve(c,lower,*m1,*m2);
			const auto conflicts=[](const RemasterDungeonHeightMap &map) {
				unsigned n=0;
				if(map.roomDiagnostics)for(const auto &cell:map.roomDiagnostics->cells)n+=cell.heightConflict;
				return n;
			};
			if(c.hasLinkMovementSeed && (conflicts(*m1) || conflicts(*m2))) {
				// A reference default start can expose incompatible structural
				// constraints. Do not publish a different room just to resolve a
				// contact: if seeding introduces a new conflict, keep the whole
				// unseeded solve and report why the seed was not adopted.
				auto u1=std::make_unique<RemasterDungeonHeightMap>(),u2=std::make_unique<RemasterDungeonHeightMap>();
				auto bg1Unseeded=lower,bg2Unseeded=c;
				bg1Unseeded.hasLinkMovementSeed=bg2Unseeded.hasLinkMovementSeed=false;
				bg1Unseeded.linkPlane=bg2Unseeded.linkPlane=0;
				bg1Unseeded.reachability=bg2Unseeded.reachability=S9xRemasterBuildDungeonReachability(bg2Unseeded);
				solve(bg2Unseeded,bg1Unseeded,*u1,*u2);
				const auto addsConflict=[](const auto &seeded,const auto &unseeded) {
					if(!seeded.roomDiagnostics)return false;
					for(size_t i=0;i<seeded.roomDiagnostics->cells.size();i++)
						if(seeded.roomDiagnostics->cells[i].heightConflict &&
							(!unseeded.roomDiagnostics || !unseeded.roomDiagnostics->cells[i].heightConflict))return true;
					return false;
				};
				seedRejected=addsConflict(*m1,*u1) || addsConflict(*m2,*u2);
				if(seedRejected){m1=std::move(u1);m2=std::move(u2);c.hasLinkMovementSeed=false;}
			}
		} else {
			// Run solver initialization (producer identity and missing sentinels)
			// but do not silently solve a mode its graph does not model.
			S9xRemasterBuildDungeonHeightMap(c,p.upperFloorHeight,*m2);
			S9xRemasterBuildDungeonHeightMap(lower,p.upperFloorHeight,*m1);
		}
		const Placement *tiles[]={bg1->data(),bg2->data()};
		const RemasterDungeonHeightMap *maps[]={m1.get(),m2.get()};
		const auto calculatedBoundary=S9xRemasterVisibleFace::roomBoundaryDatum(c.roomIndex,tiles,maps);
		S9xRemasterApplyRoomOffsets(p,0,tiles[0],*m1,true,c.collisionMode!=0);
		S9xRemasterApplyRoomOffsets(p,1,tiles[1],*m2,true,c.collisionMode!=0);
		const auto boundary=(m1->authoredRoomOffsets || m2->authoredRoomOffsets)?
			S9xRemasterVisibleFace::roomBoundaryDatum(c.roomIndex,tiles,maps):calculatedBoundary;
		// No screen raster is supplied. This is the same unknown-order model
		// used by the resident game path, not the frame-conditioned publication.
		auto visual=std::make_unique<RemasterVisibleFaceTemplateCache>();
		RemasterStaticWallOrderModel ordering;
		RemasterFrame noRaster;
		if(canSolve)S9xRemasterApplyVisibleDungeonFaces(noRaster,c,tiles[0],tiles[1],*m1,*m2,
			visual.get(),0,&ordering,false,-1,&boundary,true);
		std::array<bool,cells*2> orderSensitive{};
		for(const auto &g:ordering.groups)for(int i:g.placements)orderSensitive[i]=true;
		std::cout<<std::boolalpha<<"{\"format\":\"alttp-room-editor-solve-v1\",\"room_id\":"<<input.room
			<<",\"profile_sha256\":\""<<profileSha<<'"'
			<<",\"rom_collision_mode\":"<<unsigned(c.collisionMode)
			<<",\"rom_default_seed\":"<<c.hasLinkMovementSeed
			<<",\"rom_default_seed_rejected\":"<<seedRejected
			<<",\"rom_sha256\":\""<<supported<<"\",\"observed_ingress\":false,\"observed_state\":false,\"observed_traversal\":false,\"doorSeeds\":";
		// When the room's collision mode disables the solver, still report the
		// actual inventory, without labeling a legal-looking body as admitted.
		RemasterDungeonDoorSeeds excluded;
		if(!canSolve) {
			excluded=S9xRemasterBuildDungeonDoorSeeds(c.ingress,c.collisionAttributes);
			for(auto &door:excluded.records)if(door.status==RemasterDungeonDoorSeedStatus::Admitted ||
				door.status==RemasterDungeonDoorSeedStatus::Coalesced)door.status=RemasterDungeonDoorSeedStatus::SolverUnavailable;
		}
		S9xRemasterWriteDungeonDoorSeeds(std::cout,m2->reachability?&m2->reachability->doorSeeds:&excluded);
		std::cout<<",\"unresolved_door_room_datums_by_bg\":[";S9xRemasterWriteDoorRelativeDatums(std::cout,*m1);
		std::cout<<',';S9xRemasterWriteDoorRelativeDatums(std::cout,*m2);std::cout<<']';
		std::cout<<",\"limitations\":[\"ROM-default only; live room/collision state, ingress, and observed traversal are unavailable\","
			"\"ALTPRV1 does not observe same-word overwrites\",\"Unsupported or missing local geometry is not inferred\"";
		if(!c.ingress.available)std::cout<<",\"No matched room-loader door inventory (legacy snapshot); door starts unavailable, not zero doors\"";
		else if(!c.ingress.hasToggleInventory)std::cout<<",\"Legacy door inventory excludes tile-trigger records\"";
		if(c.hasLinkMovementSeed)std::cout<<",\"Movement seed is the reference renderer's settled ROM-default entrance, not live traversal evidence\"";
		if(seedRejected)std::cout<<",\"Reference default Link start exposed additional placement conflicts; the fallback retains all admitted door starts\"";
		if(c.collisionMode)std::cout<<",\"Nonzero ROM collision mode: manual BG surface only in settled, aligned live rooms; no calculated bases, actor support, or traversal inference\"";
		if(!p.upperFloorHeight)std::cout<<",\"Profile does not configure an upper-floor rise; no production dungeon height solve\"";
		std::cout<<"],"
			"\"unattributed_cells\":"<<input.unattributed<<",\"untraced_cells\":"<<input.untraced
			<<",\"boundary\":{\"status\":\""<<S9xRemasterVisualClaimName(boundary.status)<<"\",\"base\":";
		number(boundary.status==RemasterVisualClaimStatus::Solved?boundary.base:missingBase,missingBase);
		std::cout<<",\"eligible_walls\":"<<boundary.walls<<",\"sheets\":"<<boundary.sheets<<",\"wall\":";
		if(boundary.wall<0)std::cout<<"null";
		else std::cout<<"{\"background\":"<<boundary.wall/cells<<",\"x\":"<<boundary.wall%64<<",\"y\":"<<boundary.wall%cells/64
			<<",\"plane\":"<<boundary.plane<<",\"base\":"<<boundary.wallBase<<'}';
		std::cout<<"},\"cells\":[";
		std::array<Coverage,2> coverage;
		for(int bg=0;bg<2;bg++)coverage[bg]=exportBg(p,bg,input,tiles[bg],*maps[bg],boundary,calculatedBoundary,*visual,orderSensitive);
		std::cout<<"],\"visual_model\":{\"visibility\":\"unknown\",\"order\":\"unknown\",\"available\":"
			<<bool(visual->solved && visual->solved->valid)
			<<",\"evidence\":\"modeled if selected; live visibility/order unknown\",\"canonical_pixels\":true},\"authoring_summary\":[";
		for(int bg=0;bg<2;bg++) {
			if(bg)std::cout<<',';
			const auto &s=coverage[bg];
			std::cout<<"{\"background\":"<<bg<<",\"placements\":4096,\"opaque\":";exportCounter(s.opaque);
			std::cout<<",\"effective_known\":";exportCounter(s.known);
			std::cout<<",\"conditional\":";exportCounter(s.conditional);
			std::cout<<",\"physical_conflicts\":";exportCounter(s.physicalConflicts);
			std::cout<<",\"groups\":{";
			for(size_t i=0;i<s.groups.size();i++){if(i)std::cout<<',';std::cout<<'"'<<authoringGroups[i]<<"\":";exportCounter(s.groups[i]);}
			std::cout<<"}}";
		}
		std::cout<<"]}\n";
		return 0;
	} catch(const std::exception &e) {
		std::cerr<<"alttp-room-editor: "<<e.what()<<'\n';return 1;
	}
}
#endif
