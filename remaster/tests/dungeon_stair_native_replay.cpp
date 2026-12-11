// Optional native ALTPNR1 replay; only the WRAM, PPU words and decoded BG ink
// are native. The two independent BG rasters and BG2-first receiver are test
// views, not stock compositing. ALTPNR1 has no renderer line/start history.
#define ALTTP_TEST_CACHE_STAGES
#include "../runtime/remaster.h"
#include "../runtime/lighting_field_cache.h"
#include "../../sha256.cpp"
#include <iostream>
#include <stdexcept>

uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;

static void require(bool ok,const char *message) {if(!ok)throw std::runtime_error(message);}
static uint16_t le(const uint8_t *p) {return p[0]|p[1]<<8;}
static uint16_t be(const uint8_t *p) {return p[0]<<8|p[1];}

struct Pixel {
	uint64_t hash=0;
	uint16_t word=0;
	uint8_t bg=0,k=0;
	int32_t base=0,support=255;
	int status=0,role=0,channels=0,h=0,mask=0;
	std::array<uint8_t,3> normal{};
	RemasterVisualClaim claim;
	std::array<float,7> field{}; // height, validity, occlusion, transformed normal xyz, authored normal
	auto producer() const {return std::tie(hash,word,bg,k);}
	auto geometry() const {return std::tie(base,support,status,role,channels,h,mask,normal,field);}
};

int main(int argc,char **argv) try {
	require(argc==4,"usage: route.bin own.profile.toml verified.sfc");
	const bool forceAligned=std::getenv("ALTTP_STAIR_ISOLATE_ALIGNED");
	const bool scene=!std::getenv("ALTTP_STAIR_NO_SCENE");
	std::ifstream in(argv[1],std::ios::binary), romFile(argv[3],std::ios::binary);
	std::vector<uint8_t> rom{std::istreambuf_iterator<char>(romFile),{}};
	constexpr auto expectedRom="66871d66be19ad2c34c927d6b14cd8eb6fc3181965b6e517cb361f7316009cfb";
	require(rom.size()==1048576,"USA ROM size mismatch");
	uint8_t digest[32];sha256sum(rom.data(),rom.size(),digest);
	std::string hex;for(uint8_t b:digest){hex+="0123456789abcdef"[b>>4];hex+="0123456789abcdef"[b&15];}
	require(hex==expectedRom,"USA ROM hash mismatch");
	char magic[8];require(bool(in.read(magic,8)) && !std::memcmp(magic,"ALTPNR1\0",8),"route format");
	RemasterProfile profile;std::vector<RemasterProfileDiagnostic> errors;
	require(S9xRemasterLoadProfile(argv[2],profile,errors) && profile.romSha256==expectedRom,"profile pin");
	const bool replacements=std::any_of(profile.obstacleGroups.begin(),profile.obstacleGroups.end(),
		[](const auto &g){return g.movable && !g.spriteAssembly;});
	S9xRemasterSetLiveFramesEnabled(true);S9xRemasterSetProfile(std::move(profile));
	auto &s=S9xRemasterState();
	auto bytes=std::make_unique<std::array<uint8_t,0x30000>>();
	std::unique_ptr<RemasterDungeonRoomStructure> initial;
	const RemasterDungeonRoomStructure *initialAddress=nullptr;
	uint64_t epoch=0;
	constexpr int width=256,height=224,area=width*height;
	std::vector<uint16_t> screen(area);
	std::array<std::vector<Pixel>,3> prior;
	for(auto &r:prior)r.resize(area);
	std::array<int,2> lastX{},lastY{};
	std::array<uint8_t,16384> firstWords{};
	std::array<uint8_t,8192> firstAttributes{};
	RemasterDungeonIngress firstIngress;
	unsigned frame=0,entries=0,exits=0,phaseOne=0,oldSub=0,oldPlane=0,entryPlane=0;
	uint64_t parity=0,changed=0,changedAuthored=0,changedSpecialized=0,differences=0;
	bool firstBase=true,firstSceneHeight=true;
	unsigned wordMismatches=0,vramChanges=0;
	std::array<uint8_t,65536> previousVram{};
	uint8_t len[2];
	RemasterFrame output;
	RemasterLightingFieldCache lighting;
	while(in.read(reinterpret_cast<char*>(len),2)) {
		std::vector<uint8_t> ppu(le(len));
		require(ppu.size()==2652 && in.read(reinterpret_cast<char*>(ppu.data()),ppu.size()) &&
			in.read(reinterpret_cast<char*>(bytes->data()),bytes->size()),"incomplete native snapshot");
		const auto *r=bytes->data(),*v=r+0x20000;
		if(frame && std::memcmp(previousVram.data(),v,65536))++vramChanges;
		std::copy_n(v,65536,previousVram.begin());
		RemasterDungeonFloorContext c;
		c.verifiedAlttpRom=true;c.romIdentity=0x66871d66be19ad2cULL;
		c.indoors=r[0x1b];c.roomIndex=le(r+0xa0);c.previousRoomIndex=le(r+0xa2);
		c.module=r[0x10];c.submodule=r[0x11];c.savedModule=r[0x10c];c.collisionMode=r[0x46c];
		c.attributeConstructionState=r[0x200];c.constructionPhase=r[0xb0];c.roomTransitionFlags=r[0xef];
		c.linkX=le(r+0x22);c.linkY=le(r+0x20);c.linkPlane=r[0xee]&1;
		c.groundedEvidence=le(r+0x24)==0xffff && !r[0x4d] && !r[0x5d];
		c.constructedMaps=r+0x2000;c.collisionAttributes=r+0x12000;c.graphics=v;c.dungeonTemplateData=rom.data()+0x1b52;
		const bool stair=S9xRemasterDungeonInRoomStair(c.module,c.submodule,c.constructionPhase);
		require(c.indoors && c.module==7 && (!c.submodule || stair) && !c.roomTransitionFlags && !c.collisionMode,"not a same-room stair sample");
		if(stair && !oldSub){++entries;entryPlane=c.linkPlane;require(!c.constructionPhase && oldPlane==c.linkPlane,"stair entry phase/plane");}
		if(stair && c.constructionPhase==1)++phaseOne;
		if(!c.submodule && oldSub){++exits;require(c.linkPlane!=entryPlane,"route did not change plane");}
		const auto rawIngress=S9xRemasterExtractDungeonIngress(r,0x20000,c.roomIndex,true);
		if(!frame) {
			std::copy_n(c.constructedMaps,firstWords.size(),firstWords.data());
			std::copy_n(c.collisionAttributes,firstAttributes.size(),firstAttributes.data());
			firstIngress=rawIngress;
		} else require(!std::memcmp(firstWords.data(),c.constructedMaps,firstWords.size()) &&
			!std::memcmp(firstAttributes.data(),c.collisionAttributes,firstAttributes.size()) && rawIngress==firstIngress,
			"native construction/attributes/ingress changed");
		// Same adapter gates as gfx.cpp. Ingress is intentionally absent in
		// the handler. The first sample's position is the captured room seed.
		c.ingress=S9xRemasterExtractDungeonIngress(r,0x20000,c.roomIndex);
		c.replacementEvidence=S9xRemasterExtractDungeonReplacementEvidence(r,0x20000,rom.data(),rom.size(),replacements,c.roomIndex);
		S9xRemasterDungeonStairsFromAttributes(c);
		std::array<int,2> sx{},sy{},base{};
		for(int bg:{0,1}) {
			const auto *b=ppu.data()+14+11*bg;
			require(!b[6] && be(b+9)==3 && ppu[58]==1,"unsupported PPU BG format");
			c.ppuMapBase[bg]=be(b);c.ppuMapSize[bg]=3;
			sx[bg]=be(b+2)&511;sy[bg]=(be(b+4)+1)&511;base[bg]=2*be(b+7);
		}
		c.backgroundScrollX=be(ppu.data()+27);c.backgroundScrollY=be(ppu.data()+29)+1;
		c.bg1GraphicsBase=base[0];c.graphicsBase=base[1];
#ifdef ALTTP_STAIR_BASELINE_RASTER
		const bool supportedPhase=!c.submodule; // startup gfx admission
#else
		const bool supportedPhase=S9xRemasterDungeonRoomRasterPhase(c.module,c.submodule,c.constructionPhase,c.savedModule,c.roomTransitionFlags);
#endif
		c.roomRasterAligned=sx[0]==sx[1] && sy[0]==sy[1] && (forceAligned || supportedPhase);
		c.roomRasterAttested=true;
		const auto wordAt=[&](int bg,int x,int y) {
			const auto a=uint16_t(2*(c.ppuMapBase[bg]+(y/32*2+x/32)*1024+y%32*32+x%32));
			return le(v+a);
		};
		S9xRemasterDungeonCacheStages()={};S9xRemasterBeginFrame(area,width,width,height);
		for(int bg:{0,1}) {
			for(int cell=0;cell<4096;++cell)wordMismatches+=wordAt(bg,cell%64,cell/64)!=le(c.constructedMaps+(bg?0:8192)+2*cell);
			std::map<int,uint32_t> draws;
			for(int py=0;py<height;++py)for(int px=0;px<width;++px) {
				const int x=(sx[bg]+px)&511,y=(sy[bg]+py)&511,n=py*width+px;
				const auto w=wordAt(bg,x/8,y/8);
				const int cell=y/8*64+x/8;
				auto found=draws.find(cell);
				if(found==draws.end()) {
					uint8_t ink[64]={};
					for(int p=0;p<64;++p)for(int b=0;b<4;++b)
						ink[p]|=((v[uint16_t(base[bg]+(w&1023)*32+b/2*16+p/8*2+b%2)]>>(7-p%8))&1)<<b;
					RemasterFrameTileInstance i;i.source=RemasterSourceType::Background;i.sourceIndex=bg;
					i.tileNumber=w&1023;i.palette=(w>>10)&7;i.ppuPriority=(w>>13)&1;i.hFlip=w&0x4000;i.vFlip=w&0x8000;
					i.tileId={S9xRemasterHashTile(4,ink),1,4};
					s.tileInstances.push_back(i);found=draws.emplace(cell,s.tileInstances.size()).first;
					auto &t=s.observedTiles[i.tileId.hash];t.hash=i.tileId.hash;t.bitDepth=4;std::copy_n(ink,64,t.indices);
				}
				const auto &i=s.tileInstances[found->second-1];
				const unsigned k=8*(i.vFlip?7-y%8:y%8)+(i.hFlip?7-x%8:x%8);
				if(!s.observedTiles.at(i.tileId.hash).indices[k])continue;
				(bg?s.mainOwners:s.subOwners)[n]=0x02000000|(bg<<16);
				(bg?s.mainInstanceIds:s.subInstanceIds)[n]=found->second;
				(bg?s.mainTilePixels:s.subTilePixels)[n]=k;
			}
		}
		if(scene) {
			s.sceneRgb.assign(area,0);s.scenePixels.resize(area);
			for(int n=0;n<area;++n) {
				if(s.mainInstanceIds[n])s.scenePixels[n]={s.mainOwners[n],s.mainInstanceIds[n],s.mainTilePixels[n]};
				else if(s.subInstanceIds[n])s.scenePixels[n]={s.subOwners[n],s.subInstanceIds[n],s.subTilePixels[n]};
				else s.scenePixels[n]={uint32_t(RemasterSourceType::Backdrop)<<24,0,0};
			}
		}
		RemasterAreaContext a;a.id=c.roomIndex;
		const std::array<int,4> contextX={sx[0],sx[1],0,0},contextY={sy[0],sy[1],0,0};
		S9xRemasterEndFrame(screen.data(),width,width,height,&output,&c,nullptr,&a,frame,nullptr,
			c.roomRasterAligned?&contextX:nullptr,c.roomRasterAligned?&contextY:nullptr,nullptr,nullptr,nullptr,nullptr,0,nullptr,c.roomRasterAligned);
		const auto &work=S9xRemasterDungeonCacheStages();
		if(c.submodule!=oldSub || c.linkPlane!=oldPlane || !frame)
			std::cout<<"frame="<<frame<<" handler="<<int(c.submodule)<<" phase="<<int(c.constructionPhase)<<" plane="<<int(c.linkPlane)
				<<" ingress="<<c.ingress.available<<" replacements="<<c.replacementEvidence.available<<" classified="<<work.classifications
				<<" structural_solves="<<work.solves<<" snapshot="<<s.dungeonSnapshotValid<<" resident="<<bool(s.dungeonStructure)
				<<" raster_aligned="<<c.roomRasterAligned<<'\n';
		require(s.dungeonSnapshotValid && s.runtimeDungeonHeightValid && s.dungeonStructure,"lost native structural residence");
		if(!initial) {
			initial=std::make_unique<RemasterDungeonRoomStructure>(*s.dungeonStructure);initialAddress=s.dungeonStructure.get();epoch=s.runtimeDungeonHeightEpoch;
			require(work.solves && initial->seed.valid() && initial->seed.x==c.linkX && initial->seed.y==c.linkY && initial->seed.plane==c.linkPlane,"invalid initial room seed/solve");
			for(int bg:{0,1})for(int plane:{0,1}) {
				std::array<unsigned,4> floor{},surface{};
				for(const auto &cell:initial->cells[bg]){++floor[unsigned(cell.floor[plane].status)];++surface[unsigned(cell.surface[plane].status)];}
				std::cout<<"BG"<<bg+1<<" plane="<<plane<<" floor=";for(auto n:floor)std::cout<<n<<'/';
				std::cout<<" surface=";for(auto n:surface)std::cout<<n<<'/';std::cout<<'\n';
			}
		} else require(!work.solves && s.runtimeDungeonHeightEpoch==epoch && initialAddress==s.dungeonStructure.get() &&
			initial->cells==s.dungeonStructure->cells && initial->actor.floor==s.dungeonStructure->actor.floor &&
			initial->actor.threshold==s.dungeonStructure->actor.threshold,"post-entry structure was recomputed or modified");
		for(int bg:{0,1})for(int cell=0;cell<4096;++cell)
			require(wordAt(bg,cell%64,cell/64)==le(s.dungeonAppearanceWords.data()+(bg?0:8192)+2*cell),"resident appearance is not actual PPU upload");
		if(scene)lighting.update(output,true);
		RemasterFrameChannelResolver resolver(output);
		const std::array<const std::vector<RemasterFramePixel>*,3> rasters={&output.subPixels,&output.mainPixels,&output.scenePixels};
		for(int layer=0;layer<3;++layer) {
			const auto &raster=*rasters[layer];
			if(raster.empty())continue;
			std::vector<Pixel> now(area);
			for(int n=0;n<area;++n) {
				const auto &p=raster[n];if(!p.instanceId)continue;
				const auto &i=output.tileInstances.at(p.instanceId-1);
				const auto &g=resolver.effective.at(p.instanceId-1);
				const int bg=i.sourceIndex;
				require(i.source==RemasterSourceType::Background && bg<2,"unexpected non-BG output");
				const int x=(sx[bg]+n%width)&511,y=(sy[bg]+n/width)&511;
				const auto word=wordAt(bg,x/8,y/8);
				const uint8_t k=8*(word&0x8000?7-y%8:y%8)+(word&0x4000?7-x%8:x%8);
				require(k==p.tilePixel && word==(i.tileNumber|(i.palette<<10)|(i.ppuPriority<<13)|(i.hFlip<<14)|(i.vFlip<<15)),"raster word or canonical pixel mismatch");
				auto &q=now[n];q.hash=i.tileId.hash;q.word=word;q.bg=bg;q.k=k;
				q.base=i.heightOffset;q.support=i.supportedFloorBase;q.status=int(i.geometryStatus);q.role=int(g.tileRole);
				q.channels=g.hasHeight|(g.hasNormals<<1)|(g.hasOcclusion<<2)|(g.normalIgnoreTileTransform<<3);
				q.h=g.hasHeight?g.height[k]:0;q.mask=g.hasOcclusion?g.occlusion[k]:0;
				if(g.hasNormals)std::copy_n(g.normalXyz.data()+3*k,3,q.normal.data());
				q.claim=i.visualClaim;
				if(layer==2)q.field={lighting.height[2*n],lighting.height[2*n+1],float(lighting.occlusion[2*n]),
					lighting.surface[4*n+1],lighting.surface[4*n+2],lighting.surface[4*n+3],float(lighting.authoredNormals[n])};
				if(!frame)continue;
				const int oldX=(x-lastX[bg])&511,oldY=(y-lastY[bg])&511;
				if(oldX>=width || oldY>=height)continue;
				const auto &prev=prior[layer][oldY*width+oldX];
				if(q.producer()!=prev.producer()) {
					++changed;
					const unsigned addr=uint16_t(base[bg]+(word&1023)*32);
					uint64_t hash=14695981039346656037ULL;
					for(auto b:{1,1,4,8,8})hash=(hash^b)*1099511628211ULL;
					for(unsigned row=0;row<8;++row)for(unsigned col=0;col<8;++col) {
						unsigned ink=0;
						for(unsigned pair:{0u,16u})for(unsigned plane:{0u,1u})ink|=
							((v[uint16_t(addr+pair+2*row+plane)]>>(7-col))&1)<<(pair/8+plane);
						hash=(hash^ink)*1099511628211ULL;
					}
					require(hash==q.hash,"stale current decoded ink");
					const auto &p=s.activeProfile;
					const auto a=p.assets.find(i.tileId);
					if(a==p.assets.end() || S9xRemasterInstanceGeometryUnresolved(i))continue;
					const auto &e=a->second;
					if(e.geometryByFlip || e.geometryByFacing || p.tileContexts.count(i.tileId) ||
						i.hasPlacementHeight || i.hasPlacementNormals || i.hasPlacementOcclusion || i.supportedFloorBase!=255){++changedSpecialized;continue;}
					++changedAuthored;
					require(g.hasHeight==e.hasHeight && (!g.hasHeight || q.h==e.height[k]),"stale authored local height");
					require(g.hasNormals==e.hasNormals && (!g.hasNormals || (g.normalIgnoreTileTransform==e.normalIgnoreTileTransform &&
						std::equal(q.normal.begin(),q.normal.end(),e.normalXyz.data()+3*k))),"stale authored local normal");
					require(g.hasOcclusion==e.hasOcclusion && (!g.hasOcclusion || q.mask==e.occlusion[k]),"stale authored local mask");
					continue;
				}
				++parity;
				if(q.geometry()==prev.geometry() && q.claim==prev.claim)continue;
				const bool baseDelta=q.base!=prev.base,sceneHeightDelta=layer==2 && (q.field[0]!=prev.field[0] || q.field[1]!=prev.field[1]);
				if(differences++==0 || (firstBase && baseDelta) || (firstSceneHeight && sceneHeightDelta)) {
					const int cell=y/8*64+x/8;
					const auto &structure=initial->cells[bg][cell];
					std::cerr<<"pixel delta frame="<<frame<<" layer="<<layer<<" screen="<<n%width<<','<<n/width<<" room="<<x<<','<<y
						<<" BG"<<bg+1<<" cell="<<cell<<" word="<<word<<" hash="<<std::hex<<q.hash<<std::dec<<" k="<<int(k)
						<<" plane0/1="<<structure.floor[0].base<<':'<<int(structure.floor[0].status)<<'/'<<structure.floor[1].base<<':'<<int(structure.floor[1].status)
						<<" physical="<<(bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap).offsets[cell]
						<<" base="<<prev.base<<"->"<<q.base<<" status="<<prev.status<<"->"<<q.status
						<<" channels="<<prev.channels<<"->"<<q.channels<<" local="<<prev.h<<"->"<<q.h
						<<" claim="<<int(prev.claim.status)<<':'<<prev.claim.published<<"->"<<int(q.claim.status)<<':'<<q.claim.published
						<<" lighting height(valid)="<<prev.field[0]<<'('<<prev.field[1]<<")->"<<q.field[0]<<'('<<q.field[1]<<")\n";
				}
				if(baseDelta)firstBase=false;
				if(sceneHeightDelta)firstSceneHeight=false;
			}
			prior[layer]=std::move(now);
		}
		lastX=sx;lastY=sy;oldSub=c.submodule;oldPlane=c.linkPlane;++frame;
	}
	require(in.eof() && !in.gcount() && entries==2 && exits==2 && phaseOne && oldPlane==0,"incomplete bidirectional stair route");
	std::cout<<"frames="<<frame<<" entries="<<entries<<" exits="<<exits<<" phase1="<<phaseOne<<" PPU/WRAM mismatches="<<wordMismatches
		<<" VRAM changed frames="<<vramChanges<<" same producers="<<parity<<" changed="<<changed<<" current default authored="<<changedAuthored<<" specialized="<<changedSpecialized
		<<" pixel geometry differences="<<differences<<'\n';
	require(parity && vramChanges && !differences,"unchanged producers lost EndFrame geometry");
} catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
