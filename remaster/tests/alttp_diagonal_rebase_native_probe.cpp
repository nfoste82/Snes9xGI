#define ALTTP_EDITOR_ROOM_LIBRARY
#include "../tools/ALttP/alttp_editor_room.cpp"

uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;

// ROM-derived complete room, with both actual frame projectors and an
// independently verified entry datum. No emulator launch or unit suite.
void require(bool test,const char *message) { if(!test)throw std::runtime_error(message); }
int main(int argc,char **argv) try {
	require(argc==6 || argc==7,"RAW ATTR PROV PROFILE ROM [PACKET_PREFIX]");
	const auto raw=read(argv[1],vramOffset+65536+512),attr=read(argv[2],8202),prov=read(argv[3],12+65535*10+32768);
	auto rom=read(argv[5],1048576);RemasterProfile p;std::vector<RemasterProfileDiagnostic> errors;
	require(sha(rom)=="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb" &&
		S9xRemasterLoadProfile(argv[4],p,errors),"ROM/profile load");
	RoomInputs input(raw,attr,prov,rom);
	RemasterDungeonFloorContext c;c.roomIndex=input.room;c.module=7;c.verifiedAlttpRom=c.indoors=true;
	c.hasLinkMovementSeed=true;c.linkX=248;c.linkY=448;c.linkPlane=0;
	c.collisionAttributes=attr.data()+10;c.graphics=raw.data()+vramOffset;c.constructedMaps=input.maps.data();
	c.graphicsBase=input.graphicsBase[1];c.bg1GraphicsBase=input.graphicsBase[0];c.dungeonTemplateData=rom.data()+0x1b52;
	S9xRemasterDungeonStairsFromAttributes(c);
	auto movement=std::make_unique<RemasterDungeonMovementCache>();c.movementCache=movement.get();
	using Tiles=std::array<RemasterDungeonFloorContext::Placement,4096>;
	auto t1=std::make_unique<Tiles>(),t0=std::make_unique<Tiles>();
	S9xRemasterDungeonPlacements(c,p,*t1);c.placements=t1->data();
	std::array<uint8_t,16384> swapped;auto lower=S9xRemasterDungeonBg1Context(c,swapped);
	S9xRemasterDungeonPlacements(lower,p,*t0);lower.placements=t0->data();
	c.peerProducerPlacements=lower.placements;lower.peerProducerPlacements=c.placements;
	auto m1=std::make_unique<RemasterDungeonHeightMap>(),m0=std::make_unique<RemasterDungeonHeightMap>();
	require(S9xRemasterSolveIndependentDungeonBg2(c,p.upperFloorHeight,*m1) &&
		S9xRemasterSolveDungeonBg1FromBg2(lower,c,*m1,p.upperFloorHeight,*m0),"both solves");
	auto solvedContext=c;
	if(S9xRemasterDungeonImportBg1(solvedContext,lower,*m0))require(S9xRemasterBuildDungeonHeightMap(solvedContext,p.upperFloorHeight,*m1),"relation solve");
	const int cell=4*64+11, south=47*64+11;
	const auto bandAt=[](const auto &map,int i) {
		return std::find_if(map.diagonalBands.begin(),map.diagonalBands.end(),[&](const auto &b){return b.cell==i;});
	};
	std::vector<std::pair<int,int>> interrupted;
	for(int x=2;x<=7;x++)for(int y=38;y<=36+x;y++)interrupted.push_back({y*64+x,8*(y-x-30)});
	std::vector<std::pair<int,int>> north;
	for(int x=2;x<=4;x++)for(int r=0;r<x-1;r++)for(int xx:{x,63-x})north.push_back({(15-x+r)*64+xx,24-8*r});
	const bool traced=std::getenv("ALTTP_DIAGONAL_REFERENCE_PROBE");
	if(traced) {
		// This is the real pinned ROM-default editor evidence, not a live ledger.
		const auto original=std::make_unique<RemasterDungeonHeightMap>(*m1);
		c.diagonalWriters=&input.diagonalWriters;c.diagonalFinalValueWriters=&input.finalValueWriters;
		lower.diagonalWriters=c.diagonalWriters;lower.diagonalFinalValueWriters=c.diagonalFinalValueWriters;
		S9xRemasterDungeonPlacements(c,p,*t1);S9xRemasterDungeonPlacements(lower,p,*t0);
		solvedContext=c;
		require(S9xRemasterSolveIndependentDungeonBg2(c,p.upperFloorHeight,*m1) &&
			S9xRemasterSolveDungeonBg1FromBg2(lower,c,*m1,p.upperFloorHeight,*m0),"reference BG solves");
		if(S9xRemasterDungeonImportBg1(solvedContext,lower,*m0))require(S9xRemasterBuildDungeonHeightMap(solvedContext,p.upperFloorHeight,*m1),"reference relation solve");
		require(m1->offsets==original->offsets && m1->planeOffsets==original->planeOffsets &&
			m1->structuralPlaneOffsets==original->structuralPlaneOffsets && m1->mixedFloorBases==original->mixedFloorBases &&
			m1->fallbackDirections==original->fallbackDirections && m1->occupiedFloorOwners==original->occupiedFloorOwners,
			"reference claims must not alter the placement/support solve");
		for(const auto &[i,phase]:interrupted) {
			const auto b=bandAt(*m1,i);
			require(b!=m1->diagonalBands.end() && b->phase==phase && b->base==phase && (*t1)[i].diagonalBandWitness,"traced interruption pair");
		}
	} else for(const auto &[i,phase]:interrupted)
		require(bandAt(*m1,i)==m1->diagonalBands.end(),"no-trace cannot attest interrupted writer");
	for(const auto &[i,phase]:north) {
		const auto b=bandAt(*m1,i);
		const auto &t=(*t1)[i];
		require(traced ? b!=m1->diagonalBands.end() && b->phase==phase && b->base==24+phase && !b->preview &&
			t.diagonalBandWitness && m1->structuralPlaneOffsets[0][i]==24 && m1->structuralPlaneOffsets[1][i]==255 :
			b==m1->diagonalBands.end(),"northern proof needs a sealed same-plane witness and signed physical datum");
	}
	require(m1->diagonalBands.size()==(traced?144:90),"all prior and current pairs");
	for(int i:{cell,south})std::cerr<<"cell "<<i<<" phase "<<(*t1)[i].diagonalBandPhase<<" graph-base "<<m1->offsets[i]<<'\n';
	require(bandAt(*m1,cell)!=m1->diagonalBands.end() && bandAt(*m1,cell)->base==48 &&
		bandAt(*m1,south)!=m1->diagonalBands.end() && bandAt(*m1,south)->base==48,"live ordered-word short/composite bands");
	require(bandAt(*m0,42*64+11)==m0->diagonalBands.end(),"BG1 cannot borrow BG2's solve");
	unsigned orientations=0;
	auto frameFor=[&](int i,int bg=1) {
		RemasterFrame f;f.width=f.height=8;f.originalRgb555.resize(64);f.mainPixels.resize(64);f.subPixels.resize(64);
		const auto &t=(bg?*t1:*t0)[i];const int at=(bg?0:8192)+2*i;
		const int w=input.maps[at]|input.maps[at+1]<<8;
		RemasterFrameTileInstance in;in.tileId={t.tileHash,1,4};in.source=RemasterSourceType::Background;in.sourceIndex=bg;
		in.tileNumber=w&1023;in.palette=(w>>10)&7;in.ppuPriority=(w>>13)&1;in.hFlip=t.hflip;in.vFlip=t.vflip;
		f.tileInstances={in};
		for(int y=0;y<8;y++)for(int x=0;x<8;x++)f.mainPixels[y*8+x]={uint32_t(0x02000000|(bg<<16)),1,
			uint8_t((t.vflip?7-y:y)*8+(t.hflip?7-x:x))};
		S9xRemasterApplyProfileToFrame(p,f);return f;
	};
	for(const auto &band:m1->diagonalBands)for(bool resident:{false,true}) {
		auto f=frameFor(band.cell);auto ctx=c;ctx.backgroundScrollX=8*(band.cell%64);ctx.backgroundScrollY=8*(band.cell/64);
		ctx.currentRoomAppearance=true;
		if(resident)require(S9xRemasterProjectResidentDungeonBg(f,ctx,*m0,*m1,t0->data(),t1->data()),"resident projection");
		else S9xRemasterApplyDungeonHeightMap(f,ctx,*m1,nullptr,nullptr,1);
		for(const auto &px:f.mainPixels) {
			const auto &instance=f.tileInstances[px.instanceId-1];const auto &asset=f.assetMetadata.front();
			orientations|=1u<<(instance.hFlip+2*instance.vFlip);
			const auto m=S9xRemasterResolveFrameGeometry(asset,f,px.instanceId-1);
			const auto &t=(*t1)[band.cell];auto old=instance;old.diagonalBandPhase=0;old.hasPlacementHeight=band.preview;old.placementHeight=t.height;
			require(instance.heightOffset==band.base && m.hasHeight && m.height[px.tilePixel]+instance.heightOffset==
				m1->offsets[band.cell]+t.height[px.tilePixel],"selected source and base must conserve every pixel");
			require(m.normalXyz==asset.normalXyz && m.occlusion==asset.occlusion &&
				S9xRemasterContinuedDiagonalNormalMask(instance,&asset)==S9xRemasterContinuedDiagonalNormalMask(old,&asset),"normal and mask conservation");
		}
		if(band.cell==cell || band.cell==south || (*t1)[band.cell].diagonalBandWitness) {
			std::vector<uint8_t> bytes;RemasterFrame replay;
			require(S9xSerializeRemasterFrame(f,bytes) && S9xDeserializeRemasterFrame(bytes,replay) && replay.schemaVersion==49 &&
				replay.mainPixels.size()==64,"v49 frame source round trip");
			for(const auto &px:replay.mainPixels) {
				const auto &in=replay.tileInstances.at(px.instanceId-1);
				const auto &asset=replay.assetMetadata.front();
				const auto g=S9xRemasterResolveFrameGeometry(asset,replay,px.instanceId-1);
				require(in.diagonalBandPhase==(band.preview?band.phase:-band.phase) && g.hasHeight && g.height==band.local &&
					in.heightOffset+g.height[px.tilePixel]==m1->offsets[band.cell]+(*t1)[band.cell].height[px.tilePixel] &&
					g.normalXyz==asset.normalXyz && g.occlusion==asset.occlusion,"v49 replay effective sample and channels");
			}
		}
		if(traced && resident && argc==7 && (band.cell==38*64+2 || band.cell==38*64+7))
			require(S9xWriteRemasterFrame(f,std::string(argv[6])+(band.cell%64==2?"-interrupted-high.s9xrmf":"-interrupted-low.s9xrmf")),"write traced projector fixture");
	}
	require(orientations==15,"both frame projectors exercise all four orientations");
	// Drive native EndFrame's solve, resident scene and both attachment sources.
	S9xRemasterSetLiveFramesEnabled(true);S9xRemasterSetProfile(p);c.attributeConstructionState=5;c.romIdentity=123;
	c.ppuMapBase={word(raw,18),word(raw,28)};c.ppuMapSize={3,3};
	std::vector<int> frameTargets{cell,south,38*64+2,38*64+7};
	for(const auto &[i,phase]:north)frameTargets.push_back(i);
	for(int i:frameTargets) {
		c.backgroundScrollX=8*(i%64);c.backgroundScrollY=8*(i/64);
		const auto stock=frameFor(i);auto &state=S9xRemasterState();
		S9xRemasterBeginFrame(64,8,8,8);state.tileInstances=stock.tileInstances;
		state.sceneRgb.assign(64,0);state.scenePixels=stock.mainPixels;
		for(int k=0;k<64;k++) {
			state.mainOwners[k]=stock.mainPixels[k].owner;state.mainInstanceIds[k]=1;state.mainTilePixels[k]=stock.mainPixels[k].tilePixel;
		}
		uint16_t screen[64]={};RemasterFrame f;S9xRemasterEndFrame(screen,8,8,8,&f,&c);
		const auto pair=bandAt(*m1,i);
		for(const auto *pixels:{&f.mainPixels,&f.scenePixels})for(const auto &px:*pixels) {
			const auto &in=f.tileInstances.at(px.instanceId-1);
			const auto &t=(*t1)[i];
			const auto g=S9xRemasterResolveFrameGeometry(f.assetMetadata.front(),f,px.instanceId-1);
			if(pair!=m1->diagonalBands.end())require(in.heightOffset==pair->base &&
				in.diagonalBandPhase==(pair->preview?pair->phase:-pair->phase) && g.height==pair->local,"EndFrame stock/scene source pair");
			else require(!in.diagonalBandPhase && in.heightOffset==m1->offsets[i] && g.height==t.height,
				"EndFrame interrupted no-trace retains legacy selected source");
			require(g.hasHeight && in.heightOffset+g.height[px.tilePixel]==m1->offsets[i]+t.height[px.tilePixel],"EndFrame effective sample retained");
		}
		if(argc==7 && (i==cell || i==south))require(S9xWriteRemasterFrame(f,std::string(argv[6])+(i==cell?"-short.s9xrmf":"-composite.s9xrmf")),"write renderer fixture");
		if(argc==7 && (i==13*64+2 || i==13*64+61))
			require(S9xWriteRemasterFrame(f,std::string(argv[6])+(i%64==2?"-north-west.s9xrmf":"-north-east.s9xrmf")),"write northern fixture");
	}
	// The verified entry supplies a new supported floor datum, not an arbitrary
	// transform applied to the old wall answer. Require it actually be consumed.
	int entry=-1;
	for(int i=0;i<4096;i++)if(m1->occupiedFloorOwners[0][i]>=0 && m1->planeOffsets[0][i]==0){entry=i;break;}
	require(entry>=0,"independent occupied entry");
	auto shifted=std::make_unique<RemasterDungeonHeightMap>();
	c.previousRoomIndex=c.roomIndex^1;
	c.entrySupport={entry,13,c.previousRoomIndex,1,1,S9xRemasterDungeonEntryStateKey(c,p.upperFloorHeight)};
	require(S9xRemasterBuildDungeonHeightMap(c,p.upperFloorHeight,*shifted) && shifted->entrySupportConsumed &&
		shifted->planeOffsets[0][entry]==13,"entry datum shift");
	for(int i:{cell,south}) {
		const auto b=bandAt(*shifted,i);require(b!=shifted->diagonalBands.end() && b->base==61 &&
			b->local==bandAt(*m1,i)->local,"band translated by independently supported +13");
	}
	if(traced) {
		const int target=38*64+2, neighbor=39*64+3;
		const auto b=bandAt(*shifted,target);
		require(b!=shifted->diagonalBands.end() && b->base==61 && b->local==bandAt(*m1,target)->local,"interrupted signed nonzero support");
		for(int mode=0;mode<7;mode++) {
			auto owners=input.diagonalWriters, value=input.finalValueWriters;
			auto maps=input.maps;
			auto profile=p;
			auto ctx=c;ctx.diagonalWriters=&owners;ctx.diagonalFinalValueWriters=&value;ctx.constructedMaps=maps.data();
			if(mode==0) owners[4096+target]=value[4096+target]=0; // missing trace
			if(mode==1) value[4096+target]=0xfffe; // recorded same-word competing ownership
			if(mode==2) maps[2*target+1]^=0x40; // stale word/flip
			if(mode==3) owners[4096+neighbor]=0; // interruption on the same band would break the path
			if(mode==4) value[4096+target-64]=1; // not a later value-changing boundary
			if(mode==5) { // no explicit end: place face art where the top boundary was
				maps[2*(target+64)]=maps[2*target];maps[2*(target+64)+1]=maps[2*target+1];
			}
			if(mode==6) profile.assets.at({(*t1)[target].tileHash,1,4}).hasHeight=false;
			auto rejected=std::make_unique<Tiles>();S9xRemasterDungeonPlacements(ctx,profile,*rejected);
			require(!(*rejected)[target].diagonalBandWitness,"interrupted phase rejects stale/missing/competing evidence");
		}
		for(const auto &[i,phase]:north) {
			const auto b=bandAt(*shifted,i);
			require(b!=shifted->diagonalBands.end() && b->base==37+phase && b->local==bandAt(*m1,i)->local,"north uses independently shifted +13 support without local drift");
		}
		for(int x:{4,59})for(int mode=0;mode<11;mode++) {
			const int i=13*64+x, at=4096+i, witness=x==4?i-63:i-65;
			auto owners=input.diagonalWriters,value=input.finalValueWriters;
			auto maps=input.maps;auto profile=p;auto ctx=c;
			ctx.diagonalWriters=&owners;ctx.diagonalFinalValueWriters=&value;ctx.constructedMaps=maps.data();
			const auto id=RemasterTileContentId{(*t1)[i].tileHash,1,4};
			if(mode==0)owners[at]=value[at]=0;
			if(mode==1)value[at]=value[at+64]; // same-word changed owner, when actually evidenced
			if(mode==2)maps[2*i+1]^=0x40;
			if(mode==3)owners[4096+witness]=0;
			if(mode==4)value[at+64]=value[at]; // foot gap is not an attested overwrite
			if(mode==5)value[at+64]=0xffff; // unknown boundary
			if(mode==6)profile.assets.at(id).hasHeight=false;
			if(mode==7)profile.assets.at(id).heightSampling=RemasterHeightSampling::Linear;
			if(mode==8)profile.assets.at(id).height[7]++;
			if(mode==9)maps[2*(i-64)+1]^=0x80; // partial word/transform change in an intermediate face
			if(mode==10)value[4096+witness]=value[at+64]; // stale conflicting root ledger
			auto rejected=std::make_unique<Tiles>();
			S9xRemasterDungeonPlacements(ctx,profile,*rejected);
			require(!(*rejected)[i].diagonalBandPhase,"short interruption rejects missing/stale/partial/competing evidence on both orientations");
		}
	}
	std::array<int16_t,64> old{},local{};old.fill(263);int base=0;
	require(S9xRemasterRebaseDiagonalBand(0,8,old,base,local) && base==8 && local[63]==255,"local 255 is valid");
	require(!S9xRemasterRebaseDiagonalBand(255,8,old,base,local) && !S9xRemasterRebaseDiagonalBand(247,8,old,base,local) &&
		!S9xRemasterRebaseDiagonalBand(32760,8,old,base,local),"base sentinel/overflow");
	old[0]=INT16_MIN;require(!S9xRemasterRebaseDiagonalBand(0,8,old,base,local),"local underflow");
	const auto &band=*bandAt(*m1,cell);
	for(int mode=0;mode<5;mode++) {
		auto in=frameFor(cell).tileInstances[0];in.heightOffset=m1->offsets[cell];
		if(mode==0)in.hFlip=!in.hFlip;if(mode==1)in.ppuPriority^=1;
		if(mode==2)in.geometryStatus=RemasterOccurrenceGeometryStatus::Conflict;
		if(mode==3)in.tileId.hash^=1;
		if(mode==4)in.hasPlacementHeight=true;
		require(!S9xRemasterApplyDiagonalBand(in,*m1,band,false) && !in.diagonalBandPhase,"stale/conflicting/alternate source rejected atomically");
	}
	// Same final word, different recorded dispatch: reference admission must
	// not carry phase through the overwritten evidence. Live has no equivalent
	// same-word writer ledger and conservatively keeps the underlying arrays.
	{
		auto altered=input.diagonalWriters;altered[4096+cell]=0;
		auto ctx=c;ctx.diagonalWriters=&altered;
		auto rejected=std::make_unique<Tiles>();S9xRemasterDungeonPlacements(ctx,p,*rejected);
		require(!(*rejected)[cell].diagonalBandPhase,"reference writer loss rejects phase");
		altered=input.diagonalWriters;altered[4096+cell]=0xfffe;
		S9xRemasterDungeonPlacements(ctx,p,*rejected);
		require(!(*rejected)[cell].diagonalBandPhase,"competing writer rejects phase");
	}
	{
		auto pin=p;const auto &t=(*t1)[cell];
		const RemasterContextLocation at{input.room,uint16_t(cell%64),uint16_t(cell/64),1};
		pin.roomOffsets[at]={RemasterTileContentId{t.tileHash,1,4},t.hflip,t.vflip,12};
		auto map=std::make_unique<RemasterDungeonHeightMap>(*m1);
		S9xRemasterApplyRoomOffsets(pin,1,t1->data(),*map,true);
		require(map->hasAuthoredRoomOffset(cell) && map->offsets[cell]==12,"guarded authored pin");
		auto in=frameFor(cell).tileInstances[0];in.heightOffset=12;
		require(!S9xRemasterApplyDiagonalBand(in,*map,band,false) && in.heightOffset==12,"pin outranks paired band");
	}
	std::cout<<"ROM061 "<<(traced?"reference-traced input":"live/no-trace input")<<" pairs="<<m1->diagonalBands.size()
		<<", legacy/resident/EndFrame/replay, +13 verified entry datum, signed/stale negatives passed\n";
	return 0;
} catch(const std::exception &e) { std::cerr<<e.what()<<'\n';return 1; }
