// Synthetic structural maps exercise the same boundary consumer as the
// editor. Run directly; not part of the unit suite.
#define main alttpRoomEditorMain
#include "../tools/ALttP/alttp_editor_room.cpp"
#undef main

int main()
{
	using Placement=RemasterDungeonFloorContext::Placement;
	using Surface=RemasterDungeonFloorContext::Surface;
	using Status=RemasterVisualClaimStatus;
	auto tiles=std::make_unique<std::array<std::array<Placement,4096>,2>>();
	auto maps=std::make_unique<std::array<RemasterDungeonHeightMap,2>>();
	const Placement *p[]={(*tiles)[0].data(),(*tiles)[1].data()};
	const RemasterDungeonHeightMap *m[]={&(*maps)[0],&(*maps)[1]};
	const auto boundary=[&]{return S9xRemasterVisibleFace::roomBoundaryDatum(17,p,m);};
	const auto need=[](bool ok,const char *why){if(!ok)throw std::runtime_error(why);};
	for(int bg=0;bg<2;bg++) {
		auto &map=(*maps)[bg];map.roomIndex=17;map.hasRoomGeometry=map.hasPlaneOffsets=true;
		map.roomDiagnostics=std::make_shared<RemasterRoomDiagnostics>();
		map.offsets.fill(255);for(auto &a:map.structuralPlaneOffsets)a.fill(255);
		auto &sheet=(*tiles)[bg][500];sheet.surface=Surface::OutOfBounds;sheet.tileHash=500;
		sheet.opaqueMask=UINT64_MAX;map.producerHashes[500]=500;map.offsets[500]=2000;
	}
	const auto sheet=[&](int bg,bool pinned=false){return projectBase(p[bg][500],*m[bg],500,boundary(),false,pinned);};
	need(boundary().status==Status::Unanchored && sheet(0)==missingBase && sheet(1)==missingBase,"old physical sheet values cannot anchor boundary");
	const auto wall=[&](int bg,int cell,int plane,int base,int relief) {
		auto &t=(*tiles)[bg][cell];auto &map=(*maps)[bg];
		t.surface=Surface::Wall;t.tileHash=cell+1;t.opaqueMask=UINT64_MAX;
		t.hasHeight=true;t.height.fill(relief);map.producerHashes[cell]=t.tileHash;
		map.offsets[cell]=map.structuralPlaneOffsets[plane][cell]=base;
	};
	wall(0,100,1,40,100);wall(1,200,0,48,0);wall(1,201,0,100,0);
	(*maps)[1].producerFlips[201]=1;
	need(boundary().base==56 && boundary().wall==4096+200 && sheet(0)==56 && sheet(1)==56,"BG2 wins by physical base, not local relief or stale flips");
	need(sheet(0,true)==2000,"authored sheet overrides only that sheet");
	(*tiles)[0][500].hflip=true;
	need(sheet(0)==missingBase && sheet(1)==56,"stale sheet identity cannot publish or affect another sheet");
	(*tiles)[0][500].hflip=false;
	(*maps)[1].producerHashes[200]=0;
	need(boundary().base==48 && boundary().wall==100,"BG1 supplies room-wide datum when BG2 identity is stale");
	(*maps)[1].roomIndex=18;
	need(boundary().status==Status::Unanchored,"one complete BG is insufficient");
	(*maps)[1].roomIndex=17;
	wall(0,100,1,247,0);need(sheet(0)==255 && boundary().status==Status::Solved,"visual 255 is not missing");
	wall(0,100,1,32760,0);need(sheet(0)==missingBase && boundary().status==Status::Unsupported,"signed datum overflow cannot publish");
	std::cout<<"PASS absent backing, both BG winners, stale identity/flip, incomplete layer, sentinel and overflow\n";
}
