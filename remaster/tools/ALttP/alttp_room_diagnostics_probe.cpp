// Read-only complete live sidecar diagnostics replay. Optional PPM output.
#include "../../runtime/remaster.h"
#include "../../runtime/room_debug_view.h"
#include <iostream>
#include <stdexcept>
static void check(bool v,const char *s){if(!v)throw std::runtime_error(s);}
static std::vector<uint8_t> read(const std::string &p){std::ifstream f(p,std::ios::binary);check(bool(f),"missing input");return {std::istreambuf_iterator<char>(f),{}};}
int main(int argc,char **argv){try {
	check(argc==3 || argc==4,"usage: probe capture-with-complete-sidecars profile [diagram.ppm]");
	const std::string path=argv[1];
	auto f=std::make_unique<RemasterFrame>();check(S9xReadRemasterFrame(path,*f),"packet parse");
	RemasterProfile profile;std::vector<RemasterProfileDiagnostic> errors;
	if(!S9xRemasterLoadProfile(argv[2],profile,errors)) {
		for(const auto &e:errors)std::cerr<<"profile line="<<e.line<<" "<<e.message<<'\n';
		check(false,"profile parse");
	}
	auto input=read(path+".dungeon-input.bin"),templates=read(path+".dungeon-templates.bin");
	check(input.size()==90120 && !std::memcmp(input.data(),"ALTPDI1\0",8),"complete input");
	check(templates.size()==12884 && !std::memcmp(templates.data(),"ALTPDT1\0",8),"template input");
	if(const auto *prior=std::getenv("ALTTP_DIAGNOSTIC_COMPARE_INPUT")) {
		const auto old=read(std::string(prior)+".dungeon-input.bin");
		check(old.size()==input.size(),"prior complete input");
		std::cout<<"prior_input_bg_word_byte_mismatches=";
		for(int bg=0;bg<2;bg++){int mismatch=0;for(int n=0;n<8192;n++)if(input[8+bg*8192+n]!=old[8+bg*8192+n])mismatch++;std::cout<<mismatch<<',';}
		std::cout<<" attributes_match="<<std::equal(input.begin()+16392,input.begin()+24584,old.begin()+16392)
			<<" templates_match="<<(templates==read(std::string(prior)+".dungeon-templates.bin"))<<'\n';
	}
	auto metadataBytes=read(path+".dungeon.json");std::string metadata(metadataBytes.begin(),metadataBytes.end());
	check(metadata.find("66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb")!=std::string::npos,"ROM pin");
	std::string serialized;check(S9xRemasterSerializeProfile(profile,serialized,errors),"profile serialization");
	uint64_t profileDigest=UINT64_C(14695981039346656037);
	for(unsigned char b:serialized)profileDigest=(profileDigest^b)*UINT64_C(1099511628211);
	std::ostringstream digestText;digestText<<std::hex<<profileDigest;
	std::cout<<"profile_serialized_fnv1a64="<<digestText.str()<<" profile_pin="<<(metadata.find("\"profile_serialized_fnv1a64\":\""+digestText.str()+"\"")!=std::string::npos?"MATCH":"REPLAY_DIFFERENT_PROFILE")<<'\n';
	auto number=[&](const char *key,int index=0) {
		auto pos=metadata.find(std::string("\"")+key+"\":");check(pos!=std::string::npos,"missing pinned metadata");
		pos=metadata.find(':',pos)+1;if(metadata[pos]=='[')pos++;
		for(int i=0;i<index;i++)pos=metadata.find(',',pos)+1;
		return std::stoi(metadata.substr(pos));
	};
	RemasterDungeonFloorContext c;c.verifiedAlttpRom=c.indoors=true;c.roomIndex=number("room");c.previousRoomIndex=number("previous_room");
	c.submodule=number("submodule");c.collisionMode=number("collision_mode");
	c.linkX=number("link_xy");c.linkY=number("link_xy",1);c.linkPlane=number("plane");
	c.backgroundScrollX=number("scroll");c.backgroundScrollY=number("scroll",1);
	c.graphicsBase=number("graphics_base");c.bg1GraphicsBase=number("bg1_graphics_base");c.constructedMaps=input.data()+8;
	c.collisionAttributes=input.data()+16392;c.graphics=input.data()+24584;c.dungeonTemplateData=templates.data()+8;
	size_t producerPixels=0,producerMismatch=0;
	for(auto *pixels:{&f->mainPixels,&f->subPixels})for(size_t at=0;at<pixels->size();at++) {
		const auto &pixel=(*pixels)[at];if(!pixel.instanceId)continue;
		const auto &instance=f->tileInstances.at(pixel.instanceId-1);
		if(instance.source!=RemasterSourceType::Background || instance.sourceIndex>1)continue;
		const int x=(c.backgroundScrollX+at%f->width)&511,y=(c.backgroundScrollY+at/f->width)&511;
		const int address=(y/8*64+x/8)*2+(instance.sourceIndex?0:8192);
		const int word=c.constructedMaps[address]|c.constructedMaps[address+1]<<8;
		uint8_t decoded[64];
		const int base=instance.sourceIndex?c.graphicsBase:c.bg1GraphicsBase;
		for(int yy=0;yy<8;yy++)for(int xx=0;xx<8;xx++) {
			int v=0;for(int b=0;b<4;b++)v|=((c.graphics[uint16_t(base+(word&1023)*32+(b/2)*16+yy*2+b%2)]>>(7-xx))&1)<<b;
			decoded[yy*8+xx]=v;
		}
		producerPixels++;
		if(instance.tileId.hash!=S9xRemasterHashTile(4,decoded) || instance.hFlip!=bool(word&0x4000) ||
			instance.vFlip!=bool(word&0x8000) || pixel.tilePixel!=((word&0x8000?7-y%8:y%8)*8+(word&0x4000?7-x%8:x%8)))producerMismatch++;
	}
	std::cout<<"capture_map_pixels="<<producerPixels<<" mismatch="<<producerMismatch<<'\n';
	check(!producerMismatch,"stale capture/map/camera");
	S9xRemasterDungeonStairsFromAttributes(c);
	if(std::getenv("ALTTP_DIAGNOSTIC_CELLS"))for(int offset=0x420;offset<=0x506;offset+=10) {
		std::cout<<"template "<<std::hex<<offset<<" words=";
		for(int n=0;n<5;n++)std::cout<<(c.dungeonTemplateData[offset+n*2]|c.dungeonTemplateData[offset+n*2+1]<<8)<<',';
		std::cout<<std::dec<<'\n';
	}
	std::array<std::unique_ptr<RemasterDungeonHeightMap>,2> maps;
	for(int bg=1;bg>=0;bg--) {
		auto words=std::make_unique<std::array<uint8_t,16384>>();auto lc=c;lc.placementBackgroundIndex=bg;
		if(!bg){std::copy_n(c.constructedMaps+8192,8192,words->begin());std::copy_n(c.constructedMaps,8192,words->begin()+8192);lc.constructedMaps=words->data();}
		auto tiles=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();
		S9xRemasterDungeonPlacements(lc,profile,*tiles);lc.placements=tiles->data();
		maps[bg]=std::make_unique<RemasterDungeonHeightMap>();auto &m=*maps[bg];
		check(S9xRemasterBuildDungeonHeightMap(lc,profile.upperFloorHeight,m),"solve");
		if(const auto *compare=std::getenv("ALTTP_DIAGNOSTIC_COMPARE_PROFILE")) {
			RemasterProfile prior;check(S9xRemasterLoadProfile(compare,prior,errors),"comparison profile parse");
			const RemasterTileContentId added={UINT64_C(0x4952263cea5a838f),1,4};
			check(profile.assets.count(added) && !prior.assets.count(added),"classification-only added asset");
			const auto &asset=profile.assets.at(added);
			check(asset.tileRole==RemasterTileRole::Wall && !asset.hasHeight && !asset.hasNormals,"role only, no imported arrays");
			auto without=profile;without.assets.erase(added);
			std::string a,b;check(S9xRemasterSerializeProfile(without,a,errors) && S9xRemasterSerializeProfile(prior,b,errors),"comparison serialization");
			check(a==b,"target differs beyond added wall classification");
			auto oldTiles=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();
			S9xRemasterDungeonPlacements(lc,prior,*oldTiles);
			auto oldContext=lc;oldContext.placements=oldTiles->data();
			auto oldMap=std::make_unique<RemasterDungeonHeightMap>();
			check(S9xRemasterBuildDungeonHeightMap(oldContext,prior.upperFloorHeight,*oldMap),"comparison solve");
			check(m.offsets==oldMap->offsets && m.planeOffsets==oldMap->planeOffsets &&
				m.structuralPlaneOffsets==oldMap->structuralPlaneOffsets && m.mixedFloorBases==oldMap->mixedFloorBases &&
				m.fallbackDirections==oldMap->fallbackDirections,"classification changed runtime arrays");
			check(m.componentCount==oldMap->componentCount && m.constraintCount==oldMap->constraintCount &&
				m.structuralConflicts==oldMap->structuralConflicts && m.geometryIssuePlacements==oldMap->geometryIssuePlacements &&
				m.geometryConflicts.size()==oldMap->geometryConflicts.size() && m.relativeAnchors.size()==oldMap->relativeAnchors.size() &&
				m.geometryGroupIssues.size()==oldMap->geometryGroupIssues.size(),"classification changed constraint diagnostics");
			for(size_t i=0;i<m.geometryConflicts.size();i++) {
				const auto &a=m.geometryConflicts[i],&b=oldMap->geometryConflicts[i];
				check(a.node==b.node && a.other==b.other && a.expected==b.expected && a.actual==b.actual,"classification changed equalities");
			}
			for(size_t i=0;i<m.relativeAnchors.size();i++) {
				const auto &a=m.relativeAnchors[i],&b=oldMap->relativeAnchors[i];
				check(a.node==b.node && a.minimum==b.minimum && a.supportNodes==b.supportNodes && a.isolatedFlat==b.isolatedFlat,"classification changed anchors");
			}
			for(size_t i=0;i<m.geometryGroupIssues.size();i++) {
				const auto &a=m.geometryGroupIssues[i],&b=oldMap->geometryGroupIssues[i];
				check(a.start==b.start && a.nodes==b.nodes && a.mismatches==b.mismatches && a.negative==b.negative &&
					a.overflow==b.overflow && a.isolatedFlat==b.isolatedFlat,"classification changed group issues");
			}
			int occurrences=0,changedRoles=0;
			for(int i=0;i<4096;i++)if((*tiles)[i].tileHash==added.hash) {
				occurrences++;changedRoles+=(*tiles)[i].surface!=(*oldTiles)[i].surface;
				check(!(*tiles)[i].hasHeight,"added placement has unexpected relief");
			}
			std::cout<<"BG"<<bg+1<<" classification_only_profile_parity=PASS assets="<<prior.assets.size()<<"->"<<profile.assets.size()
				<<" occurrences="<<occurrences<<" solver_role_changes="<<changedRoles<<" components="<<m.componentCount
				<<" stair_constraints="<<m.constraintCount<<" geometry_conflict_records="<<m.geometryConflicts.size()<<'\n';
		}
		auto stripped=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>(*tiles);
		for(auto &t:*stripped){t.diagnosticWallTemplateOffset=0;t.diagnosticUphillDirections=0;t.diagnosticNormalUphill=0;t.diagnosticAuthoredFloor=false;t.diagnosticRomFloorTrim=false;}
		auto bareContext=lc;bareContext.placements=stripped->data();
		auto bareMap=std::make_unique<RemasterDungeonHeightMap>();
		check(S9xRemasterBuildDungeonHeightMap(bareContext,profile.upperFloorHeight,*bareMap),"observer-free solve");
		check(m.offsets==bareMap->offsets && m.planeOffsets==bareMap->planeOffsets &&
			m.structuralPlaneOffsets==bareMap->structuralPlaneOffsets && m.mixedFloorBases==bareMap->mixedFloorBases &&
			m.fallbackDirections==bareMap->fallbackDirections && m.structuralConflicts==bareMap->structuralConflicts,
			"diagnostics changed runtime heights");
		std::cout<<"BG"<<bg+1<<" diagnostic_only_runtime_array_parity=PASS\n";
		uint64_t geometryDigest=UINT64_C(14695981039346656037);
		auto digestArray=[&](const auto &array) {for(auto value:array)for(size_t b=0;b<sizeof(value);b++)
			geometryDigest=(geometryDigest^uint8_t(uint64_t(value)>>(b*8)))*UINT64_C(1099511628211);};
		digestArray(m.offsets);for(const auto &a:m.planeOffsets)digestArray(a);
		for(const auto &a:m.structuralPlaneOffsets)digestArray(a);
		for(const auto &a:m.mixedFloorBases)digestArray(a);digestArray(m.fallbackDirections);
		std::cout<<"BG"<<bg+1<<" geometry_array_fnv="<<std::hex<<geometryDigest<<std::dec<<'\n';
		if(std::getenv("ALTTP060023_REGRESSION")) {
			check(c.roomIndex==0x60 && c.backgroundScrollX==256 && c.backgroundScrollY==3213 && c.linkPlane==1,"023 state pin");
			if(!bg) {
				for(const auto &v:{std::array<int,3>{43,13,6},{52,13,10},{43,24,5},{52,24,9}}) {
					const int i=v[1]*64+v[0];const auto &d=m.roomDiagnostics->cells[4096+i];
					check((*tiles)[i].tileHash==UINT64_C(0x361720bd8d468d37) && (*tiles)[i].surface==RemasterDungeonFloorContext::Surface::Unknown,"023 corner no solver promotion");
					check(d.wall && d.wallTemplateOffset && d.uphillDirections==v[2] && d.lowerFloorDistance==-1,"023 corner ownership/axes, not invented path");
				}
				int trims=0;
				for(int i=0;i<4096;i++)if((*tiles)[i].tileHash==UINT64_C(0xa9b62e708fa53e6d)) {
					const auto &d=m.roomDiagnostics->cells[4096+i];trims++;
					check((*tiles)[i].diagnosticRomFloorTrim && !d.wall && d.floorId==4780 && d.lowerFloorDistance==0,"023 own reproduced trim component");
				}
				check(trims==58,"023 complete trim denominator");
			} else for(int x=34;x<=36;x++) {
				const auto &d=m.roomDiagnostics->cells[19*64+x];
				check(d.wall && d.wallTemplateOffset==0x2c8 && d.uphillDirections==4 && d.lowerFloorDistance==37-x,"023 truncated left row 3/2/1");
			}
			std::cout<<"BG"<<bg+1<<" screenshot023_complete_regression=PASS\n";
		}
		if(std::getenv("ALTTP061010_REGRESSION")) {
			check(c.roomIndex==0x61 && c.backgroundScrollX==512 && c.backgroundScrollY==3213,"010 state pin");
			auto at=[&](int x,int y)->const RemasterRoomDiagnostic &{return m.roomDiagnostics->cells[y*64+x];};
			if(bg==1) {
				for(int n=0;n<10;n++) {
					const auto &cap=at(2+n,38+n);check(cap.wall && cap.uphillDirections==64,"010 entire diagonal cap");
					check((*tiles)[(38+n)*64+2+n].tileHash==UINT64_C(0xa4aa6ebd24fefeb7),"010 cap hash");
				}
				check(at(3,38).wall && at(3,38).uphillDirections==64,"010 terminal upper cap");
				for(int n=0;n<3;n++)check(at(2+n,36).lowerFloorDistance==6-n,"010 high-low cardinal strip");
				for(int n=0;n<3;n++)check(at(15,42+n).lowerFloorDistance==n+1,"010 bottom-floor numbers");
				check(at(15,41).floorId>=0 && !at(15,41).wall,"010 explicit floor trim");
				check(at(5,41).lowerFloorDistance==4 && at(6,41).lowerFloorDistance==3,"010 diagonal distance chain");
			} else check(at(15,41).floorId>=0 && !at(15,41).wall,"010 BG1 own authored floor trim");
			std::cout<<"BG"<<bg+1<<" screenshot010_regression=PASS\n";
		}
		std::cout<<"BG"<<bg+1<<" solved_walls="<<m.solvedWallCells<<" unknown_walls="<<m.unknownWallCells<<" structural_conflicts="<<m.structuralConflicts<<'\n';
		if(std::getenv("ALTTP_DIAGNOSTIC_CELLS")) {
			for(const auto &v:m.geometryConflicts)std::cout<<"height_equality BG"<<bg+1<<" nodes="<<v.node<<':'<<v.other<<" expected="<<v.expected<<" actual="<<v.actual<<'\n';
			for(const auto &v:m.geometryIssuePlacements)std::cout<<"height_issue BG"<<bg+1<<" encoded="<<v[0]<<':'<<v[1]<<':'<<v[2]<<':'<<v[3]<<'\n';
		}
		for(int p=0;p<2;p++) {
			std::set<int> floors;std::map<int,int> masks,distances;
			int floorCells=0,wall=0,axis=0,known=0,unknown=0,conflict=0,solvedKnown=0,solvedUnknown=0,nonblocking=0,blockingUnknown=0,heightConflicts=0,roleWalls=0;
			for(int i=0;i<4096;i++) {
				const auto &d=m.roomDiagnostics->cells[p*4096+i];
				if(d.floorId>=0){floors.insert(d.floorId);floorCells++;}
				if(!d.wall)continue;
				wall++;masks[d.uphillDirections]++;if(d.uphillDirections)axis++;
				if(d.heightConflict)heightConflicts++;
				if((*tiles)[i].surface==RemasterDungeonFloorContext::Surface::Wall)roleWalls++;
				if(c.collisionAttributes[p*4096+i]==0)nonblocking++;
				if(d.lowerFloorDistance>=1){known++;distances[d.lowerFloorDistance]++;if(m.structuralPlaneOffsets[p][i]!=255)solvedKnown++;}
				else if(d.lowerFloorDistance==-2)conflict++;
				else {unknown++;if(m.structuralPlaneOffsets[p][i]!=255)solvedUnknown++;if(c.collisionAttributes[p*4096+i]!=0)blockingUnknown++;}
			}
			std::cout<<" BG"<<bg+1<<" plane="<<p<<" floor_components="<<floors.size()<<" floor_cells="<<floorCells<<" walls="<<wall<<" axis_known="<<axis<<" distance_known="<<known<<" unknown="<<unknown<<" conflict="<<conflict<<" solved_wall_known="<<solvedKnown<<" solved_wall_unknown="<<solvedUnknown<<" masks=";
			for(auto v:masks)std::cout<<v.first<<':'<<v.second<<',';
			std::cout<<" distances=";for(auto v:distances)std::cout<<v.first<<':'<<v.second<<',';
			std::cout<<" nonblocking_wall_art="<<nonblocking<<" blocking_distance_unknown="<<blockingUnknown<<" height_conflicts="<<heightConflicts<<" original_role_walls="<<roleWalls<<'\n';
		}
		// Exact placement/hash inventory for newly visible diagnostic walls.
		std::map<uint64_t,std::vector<int>> newlyClassified;
		for(int i=0;i<4096;i++)if(m.roomDiagnostics->cells[i].wall && (*tiles)[i].surface!=RemasterDungeonFloorContext::Surface::Wall)
			newlyClassified[(*tiles)[i].tileHash].push_back(i);
		for(const auto &entry:newlyClassified) {
			std::cout<<"diagnostic_only BG"<<bg+1<<" hash="<<std::hex<<entry.first<<std::dec<<" placements=";
			for(int i:entry.second)std::cout<<i%64<<':'<<i/64<<',';
			std::cout<<'\n';
		}
		std::map<uint64_t,std::vector<int>> deferredRelief;
		for(int i=0;i<4096;i++)if(!m.roomDiagnostics->cells[i].wall && (*tiles)[i].surface==RemasterDungeonFloorContext::Surface::Unknown &&
			(*tiles)[i].hasHeight && *std::max_element((*tiles)[i].height.begin(),(*tiles)[i].height.end())>0)
			deferredRelief[(*tiles)[i].tileHash].push_back(i);
		for(const auto &entry:deferredRelief) {
			std::cout<<"unclassified_relief BG"<<bg+1<<" hash="<<std::hex<<entry.first<<std::dec<<" placements=";
			for(int i:entry.second)std::cout<<i%64<<':'<<i/64<<',';
			std::cout<<'\n';
		}
		// Lossless placement evidence for screenshot-specific structural audits.
		if(std::getenv("ALTTP_DIAGNOSTIC_CELLS"))for(int i=0;i<4096;i++) {
			const auto &t=(*tiles)[i];const auto &d=m.roomDiagnostics->cells[i];
			const int word=lc.constructedMaps[i*2]|lc.constructedMaps[i*2+1]<<8;
			std::cout<<"cell BG"<<bg+1<<" xy="<<i%64<<':'<<i/64<<" hash="<<std::hex<<t.tileHash<<" word="<<word
				<<" template="<<d.wallTemplateOffset<<std::dec<<" role="<<int(t.surface)<<" hasHeight="<<t.hasHeight
				<<" span="<<int(*std::min_element(t.height.begin(),t.height.end()))<<':'<<int(*std::max_element(t.height.begin(),t.height.end()))
				<<" wall="<<d.wall<<" axis="<<int(d.uphillDirections)<<" normalAxis="<<int(t.diagnosticNormalUphill)
				<<" attr="<<int(lc.collisionAttributes[i])<<" floor="<<d.floorId<<" base="<<d.floorBase
				<<" distance="<<d.lowerFloorDistance<<" lower="<<d.lowerFloorId
				<<" attr1="<<int(lc.collisionAttributes[4096+i])
				<<" visibleBase="<<m.offsets[i]<<" structuralBases="<<m.structuralPlaneOffsets[0][i]<<':'<<m.structuralPlaneOffsets[1][i]
				<<" plane1Floor="<<m.roomDiagnostics->cells[4096+i].floorId
				<<" plane1Distance="<<m.roomDiagnostics->cells[4096+i].lowerFloorDistance<<'\n';
		}
	}
	auto projectionContext=c;
	std::array<std::unique_ptr<RemasterDungeonHeightMap>,2> beforeProjection;
	for(int bg=0;bg<2;bg++)beforeProjection[bg]=std::make_unique<RemasterDungeonHeightMap>(*maps[bg]);
	// Baseline presentation comparison ONLY: solver inputs/outputs stay pinned.
	if(std::getenv("ALTTP_DIAGNOSTIC_LEGACY_PROJECTION"))projectionContext.verifiedAlttpRom=false;
	S9xRemasterProjectRoomDiagnostics(*f,projectionContext,maps[1].get(),maps[0].get());
	for(int bg=0;bg<2;bg++) {
		const auto &a=*maps[bg],&b=*beforeProjection[bg];
		check(a.offsets==b.offsets && a.planeOffsets==b.planeOffsets && a.structuralPlaneOffsets==b.structuralPlaneOffsets &&
			a.mixedFloorBases==b.mixedFloorBases && a.fallbackDirections==b.fallbackDirections &&
			a.structuralConflicts==b.structuralConflicts,"projection changed runtime arrays");
		std::cout<<"BG"<<bg+1<<" projection_runtime_array_parity=PASS\n";
	}
	if(std::getenv("ALTTP060021_REGRESSION")) {
		check(c.roomIndex==0x60 && c.backgroundScrollX==256 && c.backgroundScrollY==3213 && c.linkPlane==1,"021 state pin");
		std::set<int> seen;
		for(const auto *ds:{&f->mainRoomDiagnostics,&f->subRoomDiagnostics})for(const auto &d:*ds) {
			const int cell=d.planes[0].cell;
			if(d.planes[0].background!=0)continue;
			if(cell>=35*64+41 && cell<=35*64+43) {
				check(d.visiblePlane==1 && d.planes[1].lowerFloorDistance==44-cell%64,"021 central lower-wall 3/2/1");seen.insert(cell);
			}
			if(cell==35*64+45) {
				check(d.visiblePlane==1 && d.planes[1].floorBase==0 && !d.planes[1].heightConflict,"021 lower floor without false height hatching");seen.insert(cell);
			}
		}
		check(seen.size()==4,"021 representative placements visible");
		check(maps[1]->roomDiagnostics->cells[18*64+47].floorBase==50 &&
			maps[1]->roomDiagnostics->cells[4096+18*64+47].floorBase==0,"021 bridge planes independent");
		std::cout<<"screenshot021_regression=PASS\n";
	}
	if(std::getenv("ALTTP060023_REGRESSION")) {
		std::set<int> trims,left;
		for(const auto *ds:{&f->mainRoomDiagnostics,&f->subRoomDiagnostics})for(const auto &d:*ds) {
			const int i=d.planes[0].cell;
			if(d.planes[0].background==0 && ((i%64==46 && i/64>=27 && i/64<=34) ||
				(i/64==34 && i%64>=46 && i%64<=54) || (i/64==31 && i%64>=49 && i%64<=54))) {
				check(d.visiblePlane==1 && d.planes[1].floorId==4780 && d.planes[1].floorBase==0 && !d.planes[1].heightConflict,"023 visible lower trim");trims.insert(i);
			}
			if(d.planes[0].background==1 && i/64==19 && i%64>=34 && i%64<=36) {
				check(d.visiblePlane==0 && d.planes[0].lowerFloorDistance==37-i%64,"023 visible left strip counts");left.insert(i);
			}
		}
		check(trims.size()>=11 && left.size()==3,"023 visible representative denominator");
		check(maps[1]->roomDiagnostics->cells[18*64+47].floorBase==50 &&
			maps[1]->roomDiagnostics->cells[4096+18*64+47].floorBase==0,"023 bridge/underpass retained");
		std::cout<<"screenshot023_projection_regression=PASS visible_trim_representatives="<<trims.size()<<'\n';
	}
	if(std::getenv("ALTTP_DIAGNOSTIC_CELLS")) {
		std::map<std::pair<int,int>,RemasterRoomPixelDiagnostic> visible;
		for(const auto *ds:{&f->mainRoomDiagnostics,&f->subRoomDiagnostics})for(const auto &d:*ds)
			if(d.planes[0].room!=0xffff)visible.emplace(std::make_pair(d.planes[0].background,d.planes[0].cell),d);
		for(const auto &e:visible) {
			const auto &d=e.second;const auto &v=d.planes[d.visiblePlane<2?d.visiblePlane:0];
			std::cout<<"projected BG"<<e.first.first+1<<" xy="<<e.first.second%64<<':'<<e.first.second/64
				<<" plane="<<int(d.visiblePlane)<<" wall="<<v.wall<<" axis="<<int(v.uphillDirections)
				<<" distance="<<v.lowerFloorDistance<<" floor="<<v.floorId<<" base="<<v.floorBase
				<<" heightConflict="<<v.heightConflict<<'\n';
		}
	}
	std::map<std::tuple<int,int>,int> floorStatuses;
	for(const auto *ds:{&f->mainRoomDiagnostics,&f->subRoomDiagnostics})for(const auto &d:*ds) {
		if(d.planes[0].room==0xffff || d.planes[0].wall)continue;
		int status=2;
		if(d.visiblePlane<2) {const auto &v=d.planes[d.visiblePlane];
			status=v.floorId<0?2:(v.floorBase==255 || v.heightConflict)?1:0;}
		floorStatuses.emplace(std::make_tuple(d.planes[0].background,d.planes[0].cell),status);
	}
	int floorCounts[3]={};for(const auto &s:floorStatuses)floorCounts[s.second]++;
	std::cout<<"viewport_floor_placements solved="<<floorCounts[0]<<" height_unknown="<<floorCounts[1]<<" ownership_unknown="<<floorCounts[2]<<'\n';
	std::map<std::tuple<int,int>,RemasterRoomPixelDiagnostic> walls;
	int projected=0;
	for(auto *ds:{&f->mainRoomDiagnostics,&f->subRoomDiagnostics})for(const auto &d:*ds) {
		if(d.planes[0].room!=0xffff)projected++;
		if(d.planes[0].wall)walls.emplace(std::make_tuple(d.planes[0].background,d.planes[0].cell),d);
	}
	int known=0,unknown=0,conflict=0,tie=0,tieDifferent=0;
	std::array<std::array<int,5>,2> viewportCounts={};
	for(const auto &entry:walls) {
		const auto &d=entry.second;const auto &a=d.planes[0],&b=d.planes[1];
		bool ambiguous=d.visiblePlane>=2 && a.wall && b.wall && (a.lowerFloorDistance!=b.lowerFloorDistance || a.lowerFloorId!=b.lowerFloorId);
		if(d.visiblePlane>=2)tie++;if(ambiguous)tieDifferent++;
		int distance=ambiguous?-1:d.planes[d.visiblePlane<2?d.visiblePlane:0].lowerFloorDistance;
		if(distance>0)known++;else if(distance==-2)conflict++;else unknown++;
		auto &counts=viewportCounts[a.background];counts[0]++;counts[distance>0?1:distance==-2?3:2]++;
		if(d.visiblePlane>=2)counts[4]++;
	}
	std::cout<<"viewport_projected_BG_pixel_samples="<<projected<<" unique_wall_placements="<<walls.size()<<" renderer_distance_known="<<known<<" unknown="<<unknown<<" conflict="<<conflict<<" visible_plane_tie_or_unknown="<<tie<<" tie_different_support="<<tieDifferent<<'\n';
	for(int bg=0;bg<2;bg++){const auto &v=viewportCounts[bg];std::cout<<"viewport BG"<<bg+1<<" walls="<<v[0]<<" known="<<v[1]<<" unknown="<<v[2]<<" conflict="<<v[3]<<" plane_unknown_or_tie="<<v[4]<<'\n';}
	const int cell=18*64+47;
	for(int bg=0;bg<2;bg++)for(int p=0;p<2;p++){const auto &d=maps[bg]->roomDiagnostics->cells[p*4096+cell];std::cout<<"bridge BG"<<bg+1<<" plane="<<p<<" floorId="<<d.floorId<<" floorBase="<<d.floorBase<<'\n';}
	if(argc==4) {
		std::vector<uint8_t> rgba(f->originalRgb555.size()*4);
		for(size_t i=0;i<f->originalRgb555.size();i++){uint16_t rgb=f->originalRgb555[i];for(int k=0;k<3;k++)rgba[i*4+k]=((rgb>>(10-5*k))&31)*255/31;rgba[i*4+3]=255;}
		auto image=S9xRemasterDrawRoomDebugView(*f,rgba.data(),4);
		std::ofstream out(argv[3],std::ios::binary);out<<"P6\n"<<f->width*4<<' '<<f->height*4<<"\n255\n";
		for(size_t i=0;i<image.size();i+=4)out.write(reinterpret_cast<const char *>(image.data()+i),3);
		check(bool(out),"diagram write");
	}
	return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
