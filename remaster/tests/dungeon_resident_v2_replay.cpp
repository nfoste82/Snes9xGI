// Diagnostic only: export actual EndFrame resident inventories, never solve a
// synthetic settled version of a handler snapshot. Relies on pinned inputs.
#define ALTTP_TEST_CACHE_STAGES
#include "../runtime/remaster.h"
#include "dungeon_current_observations.h"
#include <filesystem>
#include <iostream>

static unsigned serial=0;
template<class... Args>
static auto exportInventory(const uint16_t *screen,size_t pitch,size_t width,size_t height,
	RemasterFrame *f,const RemasterDungeonFloorContext *c,Args... args) {
	const auto result=S9xRemasterEndFrame(screen,pitch,width,height,f,c,args...);
	const auto &s=S9xRemasterState();
	const unsigned frame=serial++;
	if(const auto *selection=std::getenv("IMMUTABLE_V2_FRAMES")) {
		std::istringstream list(selection);bool chosen=false;
		for(unsigned n;list>>n;){chosen|=n==frame;if(list.peek()==',')list.get();}
		if(!chosen)return result;
	}
	const auto *output=std::getenv("IMMUTABLE_V2_OUT");
	if(!output || !*output)throw std::runtime_error("set IMMUTABLE_V2_OUT to the artifact directory");
	const auto path=std::filesystem::path(output);
	if(!s.dungeonStructure)throw std::runtime_error("no complete structure from EndFrame");
	const auto &structure=*s.dungeonStructure;
	std::ofstream out(path/("runtime-"+std::to_string(serial-1)+".json"));
	if(!out)throw std::runtime_error("unable to write runtime export");
	const auto &m=s.runtimeDungeonHeightMap;
	const auto write=[&](const auto &v){out<<'[';bool first=true;for(auto x:v){if(!first)out<<',';first=false;out<<+x;}out<<']';};
	const auto digest=[](const uint8_t *p,size_t n){uint64_t h=14695981039346656037ULL;for(size_t i=0;i<n;++i)h=(h^p[i])*1099511628211ULL;return h;};
	out<<"{\"format\":\"alttp-runtime-room-heights-v1\",\"room_id\":"<<c->roomIndex
		<<",\"link_xy\":["<<c->linkX<<','<<c->linkY<<"],\"plane\":"<<unsigned(c->linkPlane)
		<<",\"pipeline\":\"resident production EndFrame\",\"frame\":"<<serial-1
		<<",\"initial_seed\":["<<structure.seed.x<<','<<structure.seed.y<<','<<unsigned(structure.seed.plane)<<']'
		<<",\"bg2_words_fnv1a64\":\""<<std::hex<<digest(s.dungeonAppearanceWords.data(),8192)
		<<"\",\"wram_words_both_bg_fnv\":\""<<digest(c->constructedMaps,16384)
		<<"\",\"live_plane_bytes_fnv\":\""<<digest(c->collisionAttributes,8192)
		<<"\",\"vram_fnv\":\""<<digest(c->graphics,65536)<<"\""<<std::dec
		<<",\"solved_wall_cells\":"<<m.solvedWallCells<<",\"unknown_wall_cells\":"<<m.unknownWallCells
		<<",\"structural_conflicts\":"<<m.structuralConflicts<<",\"mixed_floor_unknown\":"<<m.mixedFloorUnknown
		<<",\"mixed_floor_conflicts\":"<<m.mixedFloorConflicts<<",\"persistent_support_required\":";
	write(m.persistentSupportRequired);out<<",\"persistent_support_missing\":";write(m.persistentSupportMissing);
	out<<",\"persistent_support\":[";bool first=true;
	for(const auto &p:m.persistentSupport){if(!first)out<<',';first=false;out<<"{\"plane\":"<<p.plane<<",\"xy\":["<<p.cell%64<<','<<p.cell/64<<"],\"component\":"<<p.component<<",\"base\":"<<p.base<<'}';}out<<']';
	const RemasterDungeonHeightMap *maps[]={&s.runtimeDungeonBg1HeightMap,&m};
	const auto *tiles1=s.dungeonRetainedBg1->data(),*tiles2=s.dungeonRetainedBg2->data();
	const RemasterDungeonFloorContext::Placement *tiles[]={tiles1,tiles2};
	for(int bg:{0,1}) {
		out<<",\""<<(bg?"":"bg1_")<<"cells_plane_x_y_base\":[";first=true;
		for(int plane:{0,1})for(int cell=0;cell<4096;++cell) {
			const auto &d=structure.cells[bg][cell].floor[plane];
			if(d.status!=RemasterDungeonRoomStructure::Status::Solved)continue;
			if(!first)out<<',';first=false;out<<'['<<plane<<','<<cell%64<<','<<cell/64<<','<<d.base<<']';
		}out<<']';
	}
	out<<",\"initial_door_landings\":[";first=true;
	for(int bg:{0,1})for(const auto &a:structure.doorLandings[bg]) {
		if(!first)out<<',';first=false;
		out<<"{\"layer\":"<<bg<<",\"origin\":"<<a.assembly-1<<",\"direction\":"<<unsigned(a.direction)
			<<",\"plane\":"<<unsigned(a.plane)<<",\"base\":"<<a.base<<",\"visible\":"<<(a.visible?"true":"false")<<'}';
	}
	out<<']';
	out<<",\"directional_geometry\":[";first=true;
	for(int bg:{0,1})for(int plane:{0,1})for(int cell=0;cell<4096;++cell) {
		if(!first)out<<',';first=false;
		const auto &a=*maps[bg];const auto &t=tiles[bg][cell];
		const auto &d=structure.cells[bg][cell];const auto &sf=d.surface[plane],&fl=d.floor[plane];
		const auto *word=s.dungeonAppearanceWords.data()+(bg?0:8192)+2*cell;
		const int status=a.currentOccurrenceStatus?int((*a.currentOccurrenceStatus)[cell]):0;
		int base=sf.base;
		if(base==255 && t.surface!=RemasterDungeonFloorContext::Surface::Wall && a.offsets[cell]==fl.base)base=fl.base;
		if(base==255 && a.fallbackDirections[cell] && a.offsets[cell]!=255) {
			const auto attr=structure.attributes[plane*4096+cell];
			if(attr==1 || attr==2)base=a.offsets[cell];
		}
		if(status==int(RemasterOccurrenceGeometryStatus::Unresolved) || status==int(RemasterOccurrenceGeometryStatus::Conflict))base=255;
		out<<"{\"layer\":"<<bg<<",\"plane\":"<<plane<<",\"x\":"<<cell%64<<",\"y\":"<<cell/64
			<<",\"role\":"<<int(t.surface)<<",\"base\":"<<base<<",\"fallback_directions\":"<<int(a.fallbackDirections[cell])
			<<",\"floor_datum\":"<<a.mixedFloorBases[plane][cell]<<",\"has_local\":"<<(t.hasHeight?"true":"false")
			<<",\"current_status\":"<<status<<",\"current_offset\":"<<a.offsets[cell]<<",\"current_word\":"<<(word[0]|word[1]<<8)
			<<",\"opaque_mask\":\""<<std::hex<<t.opaqueMask<<"\",\"current_hash\":\""<<t.tileHash<<"\""<<std::dec
			<<",\"initial_floor\":["<<unsigned(fl.status)<<','<<fl.base<<','<<fl.owner<<']'
			<<",\"initial_surface\":["<<unsigned(sf.status)<<','<<sf.base<<','<<sf.owner<<']';
		if(a.producerOwnedStair[cell])out<<",\"owned_stair\":true";
		if(t.diagonalHeightPreview && !t.diagonalAuthoredPreserved) {
			for(const auto &preview:a.localHeightPreviews)if(preview.cell==cell) {
				out<<",\"captured_local_source\":\"placement_rom_diagonal_preview\",\"preview_row\":"<<int(t.diagonalPreviewRow)
					<<",\"preview_foot\":"<<t.diagonalPreviewFoot<<",\"preview_intercept\":"<<t.diagonalIntercept
					<<",\"preview_minimum\":"<<t.diagonalMinimum<<",\"preview_maximum\":"<<t.diagonalMaximum
					<<",\"captured_local_height\":";write(preview.height);break;
			}
		}
		out<<'}';
	}
	out<<"],\"stair_attachments\":[";first=true;
	for(int bg:{0,1})for(const auto &a:maps[bg]->stairAttachments) {
		if(!first)out<<',';first=false;
		out<<"{\"layer\":"<<bg<<",\"origin\":"<<a.origin<<",\"low\":"<<a.low<<",\"high\":"<<a.high
			<<",\"low_plane\":"<<a.lowPlane<<",\"high_plane\":"<<a.highPlane<<",\"rise\":"<<a.rise<<",\"base\":"<<a.base
			<<",\"flip\":"<<int(a.flip)<<",\"conflict\":"<<(a.conflict?"true":"false")<<'}';
	}
	out<<"],\"doorframe_attachments\":[";first=true;
	for(int bg:{0,1})for(const auto &a:maps[bg]->doorframeAttachments) {
		if(!first)out<<',';first=false;
		const auto &t=tiles[bg][a.cell];
		out<<"{\"layer\":"<<bg<<",\"plane\":"<<a.plane<<",\"x\":"<<a.cell%64<<",\"y\":"<<a.cell/64
			<<",\"frame_base\":"<<a.base<<",\"opening_base\":"<<a.openingBase<<",\"template_offset\":"<<a.source
			<<",\"visible\":"<<(a.visible?"true":"false")<<",\"mask\":\""<<std::hex<<a.mask<<std::dec
			<<"\",\"split_dispatch\":"<<(t.splitDoorPart?"true":"false")
			<<",\"ownership_scope\":\""<<(t.doorwayColumnContact?"surviving_inner_column":"complete_frame")
			<<"\",\"local_source\":\"placement_rom_directional_doorway_support\",\"effective_height\":[";
		for(unsigned k=0;k<64;++k){if(k)out<<',';out<<((a.mask&(UINT64_C(1)<<k))?t.height[k]+a.base:a.openingBase==255?t.height[k]:a.openingBase);}
		out<<"]}";
	}
	out<<"],\"current_observations\":";
	const auto *actual=f?f:S9xRemasterCompletedFrame();
	if(!actual || !actual->fullGeometry)throw std::runtime_error("missing finalized full-geometry frame");
	exportDungeonCurrentObservations(out,*actual);
	out<<"}\n";
	return result;
}
#undef ALTTP_TEST_CACHE_STAGES
#define S9xRemasterEndFrame exportInventory
#ifdef ALTTP_TEST_STAIR_NATIVE_V2
#include "dungeon_stair_native_replay.cpp"
#else
#include "dungeon_shutter_native_replay.cpp"
#endif
