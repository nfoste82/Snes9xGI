// Optional ALTPNR1 ROM-executed route. Replay unmodified PPU words and decoded
// BG pixels; this is not a compositing or sprite/OAM capture.
#define ALTTP_TEST_CACHE_STAGES
#include "../runtime/remaster.h"
#include "../../sha256.cpp"
#include "dungeon_geometry_cache_inventory.h"
#include <iostream>
#include <stdexcept>

uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;

static void require(bool ok,const char *message) {if(!ok)throw std::runtime_error(message);}
static uint16_t little(const uint8_t *p) {return p[0]|p[1]<<8;}
static uint16_t big(const uint8_t *p) {return p[0]<<8|p[1];}

int main(int argc,char **argv) try {
	require(argc==4 || argc==5,"usage: route.bin own.profile.toml verified.sfc [cold]");
	const bool cold=argc==5 && std::string(argv[4])=="cold";
	std::ifstream in(argv[1],std::ios::binary), romFile(argv[3],std::ios::binary);
	std::vector<uint8_t> rom{std::istreambuf_iterator<char>(romFile),{}};
	constexpr auto expectedRom="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	require(rom.size()==1048576,"USA ROM size mismatch");
	uint8_t digest[32];sha256sum(rom.data(),rom.size(),digest);
	std::string hex;for(uint8_t b:digest){hex+="0123456789abcdef"[b>>4];hex+="0123456789abcdef"[b&15];}
	require(hex==expectedRom,"USA ROM hash mismatch");
	char magic[8];require(bool(in.read(magic,8)) && !std::memcmp(magic,"ALTPNR1\0",8),"route format");
	RemasterProfile p;std::vector<RemasterProfileDiagnostic> errors;
	require(S9xRemasterLoadProfile(argv[2],p,errors) && p.romSha256==expectedRom,"profile pin");
	S9xRemasterSetLiveFramesEnabled(true);S9xRemasterSetProfile(std::move(p));
	auto &s=S9xRemasterState();
	auto bytes=std::make_unique<std::array<uint8_t,0x30000>>();
	auto out=std::make_unique<RemasterFrame>();
	using Bases=std::array<std::array<std::array<int32_t,4096>,2>,2>;
	auto last=std::make_unique<Bases>();
	std::unique_ptr<RemasterDungeonRoomStructure> initial;
	auto previousWords=std::make_unique<std::array<uint8_t,16384>>();
	auto previousGraphics=std::make_unique<std::array<uint8_t,65536>>();
	unsigned currentPixels=0,currentAuthored=0,overrides=0;
	unsigned lastSolvedFrame=0;
	std::vector<uint16_t> screen(256*224);
	std::array<unsigned,256> phases{};
	RemasterDungeonRoomSeed seed;
	unsigned frame=0,agreements=0,disagreements=0;
	uint8_t len[2];
	while(in.read(reinterpret_cast<char*>(len),2)) {
		std::vector<uint8_t> ppu(little(len));
		require(ppu.size()==2652 && bool(in.read(reinterpret_cast<char*>(ppu.data()),ppu.size())) &&
			bool(in.read(reinterpret_cast<char*>(bytes->data()),bytes->size())),"incomplete native snapshot");
		const auto *r=bytes->data(),*v=r+0x20000;
		RemasterDungeonFloorContext c;
		c.verifiedAlttpRom=true;c.romIdentity=0x66871d66be19ad2cULL;
		c.indoors=r[0x1b];c.roomIndex=little(r+0xa0);c.previousRoomIndex=little(r+0xa2);
		c.module=r[0x10];c.submodule=r[0x11];c.savedModule=r[0x10c];c.collisionMode=r[0x46c];
		c.attributeConstructionState=r[0x200];c.constructionPhase=r[0xb0];c.roomTransitionFlags=r[0xef];
		c.linkX=little(r+0x22);c.linkY=little(r+0x20);c.linkPlane=r[0xee]&1;
		c.groundedEvidence=little(r+0x24)==0xffff && !r[0x4d] && !r[0x5d];
		c.constructedMaps=r+0x2000;c.collisionAttributes=r+0x12000;c.graphics=v;c.dungeonTemplateData=rom.data()+0x1b52;
		require(c.indoors && c.module==7 && (c.submodule==0 || c.submodule==5 || c.submodule==23),"not a same-room shutter route");
		S9xRemasterDungeonStairsFromAttributes(c);
		if(!seed.valid())seed={c.linkX,c.linkY,c.linkPlane};
		c.roomSeed=seed;
		// Raw slot inventory for comparison, independent of baseline's adapter
		// gating. Do not simulate absent slot or ingress data using a prior frame.
		const bool shutter=S9xRemasterDungeonShutterHandler(c);
		c.replacementEvidence=S9xRemasterExtractDungeonReplacementEvidence(r,0x20000,rom.data(),rom.size(),
			cold || !c.submodule || shutter,c.roomIndex);
		c.ingress=S9xRemasterExtractDungeonIngress(r,0x20000,c.roomIndex,cold || shutter);
		const auto actualPhase=c.submodule;
		phases[actualPhase]++;
		// Cold oracle: classify and solve these complete inputs afresh as a
		// settled construction, retaining the same immutable ordered room seed.
		if(cold) {s.dungeonSnapshotValid=false;s.runtimeDungeonHeightValid=false;
			if(s.dungeonClassificationInputs)s.dungeonClassificationInputs->valid=false;}
		c.bg1GraphicsBase=big(ppu.data()+21)*2;c.graphicsBase=big(ppu.data()+32)*2;
		c.backgroundScrollX=big(ppu.data()+27);c.backgroundScrollY=big(ppu.data()+29)+1;
		const auto buildScroll=[&](int bg,int field) {return int(big(ppu.data()+14+11*bg+field));};
		c.shutterRasterAligned=shutter && buildScroll(0,2)==buildScroll(1,2) && buildScroll(0,4)==buildScroll(1,4);
		c.roomRasterAligned=buildScroll(0,2)==buildScroll(1,2) && buildScroll(0,4)==buildScroll(1,4);
		c.roomRasterAttested=true;
		S9xRemasterDungeonCacheStages()={};
		S9xRemasterBeginFrame(screen.size(),256,256,224);
		unsigned frameMismatches=0;
		for(int bg:{0,1}) {
			require(!ppu[20+11*bg] && buildScroll(bg,9)==3,"not an 8x8, 64x64 PPU map");
			const int base=bg?c.graphicsBase:c.bg1GraphicsBase;
			const int sb=buildScroll(bg,0),sx=buildScroll(bg,2),sy=buildScroll(bg,4)+1;
			c.ppuMapBase[bg]=sb;c.ppuMapSize[bg]=3;
			const auto wordAt=[&](int x,int y){return little(v+uint16_t(2*(sb+(y/32*2+x/32)*1024+y%32*32+x%32)));};
			for(int cell=0;cell<4096;cell++) {
				const bool match=wordAt(cell%64,cell/64)==little(c.constructedMaps+(bg?0:8192)+2*cell);
				agreements+=match;disagreements+=!match;frameMismatches+=!match;
			}
			std::map<int,uint32_t> draws;
			for(int py=0;py<224;py++)for(int px=0;px<256;px++) {
				const int x=(sx+px)&511,y=(sy+py)&511,w=wordAt(x/8,y/8),at=py*256+px;
				auto found=draws.find(w);
				if(found==draws.end()) {
					uint8_t ink[64]={};
					for(int j=0;j<8;j++)for(int i=0;i<8;i++)for(int b=0;b<4;b++)
						ink[j*8+i]|=((v[uint16_t(base+(w&1023)*32+b/2*16+j*2+b%2)]>>(7-i))&1)<<b;
					RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.sourceIndex=bg;
					i.tileNumber=w&1023;i.palette=(w>>10)&7;i.ppuPriority=(w>>13)&1;i.hFlip=bool(w&0x4000);i.vFlip=bool(w&0x8000);
					i.tileId={S9xRemasterHashTile(4,ink),1,4};
					s.tileInstances.push_back(i);found=draws.emplace(w,s.tileInstances.size()).first;
					auto &t=s.observedTiles[i.tileId.hash];t.hash=i.tileId.hash;t.bitDepth=4;std::copy_n(ink,64,t.indices);
				}
				const auto &i=s.tileInstances[found->second-1];
				(bg?s.mainOwners:s.subOwners)[at]=0x02000000|(bg<<16);
				(bg?s.mainInstanceIds:s.subInstanceIds)[at]=found->second;
				(bg?s.mainTilePixels:s.subTilePixels)[at]=(i.vFlip?7-y%8:y%8)*8+(i.hFlip?7-x%8:x%8);
			}
		}
		// Controlled scene mode selects the same real BG2 producer wherever it
		// is opaque. This is an independent lighting target, not SNES stock
		// compositing (no real main/sub window, priority or OBJ evidence here).
		if(std::getenv("ALTTP_NATIVE_BG2_SCENE")) {
			s.sceneRgb.assign(screen.size(),0);s.scenePixels.resize(screen.size());
			for(size_t n=0;n<screen.size();++n) {
				const auto id=s.mainInstanceIds[n];const auto &i=s.tileInstances.at(id-1);
				const auto pixel=s.mainTilePixels[n];
				const auto &ink=s.observedTiles.at(i.tileId.hash).indices;
				s.scenePixels[n]=ink[pixel]?RemasterFramePixel{s.mainOwners[n],id,pixel}:
					RemasterFramePixel{uint32_t(RemasterSourceType::Backdrop)<<24,0,0};
			}
		}
		RemasterAreaContext area;area.id=c.roomIndex;
		const auto start=std::chrono::steady_clock::now();
		S9xRemasterEndFrame(screen.data(),256,256,224,out.get(),&c,nullptr,&area,frame);
		const double endFrameMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
		if(!cold) {
			require(bool(s.dungeonStructure),"missing completed-room structural publication");
			if(!initial) {
				initial=std::make_unique<RemasterDungeonRoomStructure>(*s.dungeonStructure);
				for(int bg:{0,1})for(int plane:{0,1}) {
					std::array<unsigned,4> floor{},surface{};
					for(const auto &cell:initial->cells[bg]){++floor[unsigned(cell.floor[plane].status)];++surface[unsigned(cell.surface[plane].status)];}
					std::cerr<<"Initial BG"<<bg+1<<" plane"<<plane<<" (unknown/solved/conflict/non-geometric) floor=";
					for(auto n:floor)std::cerr<<n<<'/';std::cerr<<" surface=";
					for(auto n:surface)std::cerr<<n<<'/';std::cerr<<'\n';
				}
			} else {
				require(S9xRemasterDungeonCacheStages().solves==0,"completed native room structurally solved again");
				require(initial->cells==s.dungeonStructure->cells,"complete native immutable BG/plane inventory changed");
			}
			for(int bg:{0,1}) {
				const unsigned sc=c.ppuMapBase[bg];
				for(int cell=0;cell<4096;++cell) {
					const unsigned x=cell%64,y=cell/64;
					const auto ppuWord=little(v+uint16_t(2*(sc+2048*(y/32)+1024*(x/32)+32*(y%32)+x%32)));
					const auto at=(bg?0:8192)+2*cell;
					require(ppuWord==little(s.dungeonAppearanceWords.data()+at),"published appearance was not actual PPU upload");
				}
			}
			if(frame && std::getenv("ALTTP_NATIVE_CURRENT_ORACLE")) {
				const auto &profile=s.activeProfile;
				RemasterFrameChannelResolver resolver(*out);
				for(int bg:{0,1})for(size_t n=0;n<screen.size();++n) {
					const unsigned x=(buildScroll(bg,2)+n%256)&511,y=(buildScroll(bg,4)+1+n/256)&511;
					const unsigned cell=(y/8)*64+x/8,at=(bg?0:8192)+2*cell;
					const unsigned sc=c.ppuMapBase[bg],address=2*(sc+2048*(y/256)+1024*(x/256)+32*(y/8%32)+x/8%32);
					const auto w=little(v+uint16_t(address)),old=little(previousWords->data()+at);
					const unsigned base=bg?c.graphicsBase:c.bg1GraphicsBase;
					const auto ga=uint16_t(base+(w&1023)*32),oldGa=uint16_t(base+(old&1023)*32);
					if(w==old && !std::memcmp(v+ga,previousGraphics->data()+oldGa,32))continue;
					++currentPixels;
					const auto &px=(bg?out->mainPixels:out->subPixels)[n];const auto &instance=out->tileInstances.at(px.instanceId-1);
					std::array<uint8_t,64> ink{};for(int p=0;p<64;++p)for(int b=0;b<4;++b)
						ink[p]|=((v[uint16_t(ga+(b/2)*16+2*(p/8)+b%2)]>>(7-p%8))&1)<<b;
					uint64_t h=14695981039346656037ULL;for(auto v:{1,1,4,8,8})h=(h^v)*1099511628211ULL;
					for(auto k:ink)h=(h^k)*1099511628211ULL;
					const unsigned k=(w&0x8000?7-y%8:y%8)*8+(w&0x4000?7-x%8:x%8);
					require(instance.tileId.hash==h && instance.tileNumber==(w&1023) && instance.palette==((w>>10)&7) &&
						instance.ppuPriority==((w>>13)&1) && px.tilePixel==k,"changed raster pixel did not use independently decoded PPU source");
					const auto &g=resolver.effective[px.instanceId-1];
					if(S9xRemasterInstanceGeometryUnresolved(instance)) {
						require(!g.hasHeight && !g.hasNormals && !g.hasOcclusion,"unresolved occurrence exposed stale local geometry");continue;
					}
					const auto a=profile.assets.find({h,1,4});if(a==profile.assets.end())continue;
					const auto &expected=a->second;
					if(expected.geometryByFlip || expected.geometryByFacing || profile.tileContexts.count(a->first) ||
						instance.hasPlacementHeight || instance.hasPlacementNormals || instance.hasPlacementOcclusion){++overrides;continue;}
					++currentAuthored;
					require(g.hasHeight==expected.hasHeight && (!g.hasHeight || g.height[k]==expected.height[k]),"stale native authored height");
					require(g.hasOcclusion==expected.hasOcclusion && (!g.hasOcclusion || g.occlusion[k]==expected.occlusion[k]),"stale native authored mask");
					require(g.hasNormals==expected.hasNormals && (!g.hasNormals || (g.normalIgnoreTileTransform==expected.normalIgnoreTileTransform &&
						std::equal(g.normalXyz.begin()+3*k,g.normalXyz.begin()+3*k+3,expected.normalXyz.begin()+3*k))),"stale native authored normal");
				}
			}
			*previousWords=s.dungeonAppearanceWords;std::copy_n(v,65536,previousGraphics->begin());
			// Actual slot-backed floor is already +24 on plane 0 before this
			// route's ordinary pickup. In contrast, the pressed plate does not
			// prove a missing absolute datum just by becoming walkable.
			if(frame==0 || frame==67 || frame==128 || frame==129) {
				const auto &pot=s.dungeonStructure->cells[1][40*64+54];
				require(pot.underlayPlanes==1 && pot.floor[0].base==24 && pot.floor[1].base==0,"pickup lost initial certified coordinate support");
				if(frame==67 || frame==68) {
					const int cell=40*64+54;
					const bool revealed=little(s.dungeonAppearanceWords.data()+2*cell)==pot.underlayWord;
					if(revealed)require(s.runtimeDungeonHeightMap.offsets[cell]==24 && !s.runtimeDungeonHeightMap.producerObstacle[cell],
						"revealed floor lost its independent support or inherited obstacle geometry");
					else require(s.runtimeDungeonHeightMap.producerObstacle[cell],"pre-upload pot lost displayed producer");
				}
				const auto &plate=s.dungeonStructure->cells[1][40*64+56];
				require(plate.floor[0].status==RemasterDungeonRoomStructure::Status::Unknown,
					"opening topology manufactured initial plate support");
			}
		}
		std::array<unsigned,2> raised{};
		std::array<int64_t,2> baseSum{};
		uint64_t pixels=14695981039346656037ULL;
		const auto mix=[&](uint64_t b){pixels=(pixels^b)*1099511628211ULL;};
		for(int bg:{0,1})for(const auto &px:bg?out->mainPixels:out->subPixels) {
			const auto &i=out->tileInstances.at(px.instanceId-1);
			raised[bg]+=i.heightOffset!=0;baseSum[bg]+=i.heightOffset;
			mix(px.owner);mix(px.tilePixel);mix(i.tileId.hash);mix(i.heightOffset);mix(i.hasPlacementHeight);
			if(i.hasPlacementHeight)mix(i.placementHeight.at(px.tilePixel));
			mix(i.hasPlacementNormals);if(i.hasPlacementNormals)for(unsigned k=0;k<3;k++)mix(i.placementNormalXyz[3*px.tilePixel+k]);
			mix(unsigned(i.geometryStatus));mix(unsigned(i.visualClaim.status));mix(i.visualClaim.published);
		}
		const auto hashMap=[](const auto &m){uint64_t h=14695981039346656037ULL;
			for(unsigned char c:dungeonMapInventory(m))h=(h^c)*1099511628211ULL;return h;};
		const auto &work=S9xRemasterDungeonCacheStages();
		std::array<unsigned,4> planeChanges{};
		if(work.solves) {
			for(int bg:{0,1})for(int plane:{0,1}) {
				const auto &current=(bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap).planeOffsets[plane];
				if(frame)for(int cell=0;cell<4096;cell++)planeChanges[2*bg+plane]+=(*last)[bg][plane][cell]!=current[cell];
				(*last)[bg][plane]=current;
			}
			lastSolvedFrame=frame;
		}
		std::cout<<frame++<<','<<int(actualPhase)<<','<<frameMismatches<<','<<work.classifications<<','<<work.solves<<','
			<<raised[0]<<','<<raised[1]<<','<<baseSum[0]<<','<<baseSum[1]<<','<<s.runtimeDungeonHeightEpoch<<','<<lastSolvedFrame;
		for(unsigned n:planeChanges)std::cout<<','<<n;
		std::cout<<','<<pixels<<','<<hashMap(s.runtimeDungeonBg1HeightMap)<<','<<hashMap(s.runtimeDungeonHeightMap)
			<<','<<s.dungeonArtworkStateHits<<','<<s.dungeonGeometryReuseCount;
		if(std::getenv("ALTTP_NATIVE_BG2_SCENE")) {
			RemasterFrameChannelResolver resolver(*out);
			for(const auto &px:out->scenePixels)if(px.instanceId) {
				const auto &i=out->tileInstances.at(px.instanceId-1);const auto &g=resolver.effective.at(px.instanceId-1);
				mix(i.tileId.hash);mix(i.heightOffset);mix(px.tilePixel);mix(i.visualClaim.published);
				mix(g.hasHeight);if(g.hasHeight)mix(g.height[px.tilePixel]);
				mix(g.hasNormals);if(g.hasNormals) {
					mix(g.normalIgnoreTileTransform);for(int k=0;k<3;++k)mix(g.normalXyz[3*px.tilePixel+k]);
				}
				mix(g.hasOcclusion);if(g.hasOcclusion)mix(g.occlusion[px.tilePixel]);
			}
			std::cout<<','<<pixels;
		}
		if(std::getenv("ALTTP_NATIVE_TIMING"))std::cout<<','<<endFrameMs;
		std::cout<<'\n';
	}
	require(in.eof() && !in.gcount() && phases[0] && phases[5] && phases[23],"route lacks complete settled/plate/shutter phases");
	std::cerr<<"PPU complete-room words matched="<<agreements<<" mismatched="<<disagreements<<" frames="<<frame<<'\n';
	if(std::getenv("ALTTP_NATIVE_CURRENT_ORACLE"))std::cerr<<"Current pixel oracle changed="<<currentPixels<<" independent default channels="
		<<currentAuthored<<" alternative/generated local not default-oracled="<<overrides<<'\n';
} catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
