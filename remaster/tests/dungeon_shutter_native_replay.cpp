// Optional ALTPNR1 ROM-executed route. Replay unmodified PPU words and decoded
// BG pixels; this is not a compositing or sprite/OAM capture.
#define ALTTP_TEST_CACHE_STAGES
#include "../runtime/remaster.h"
#include "../runtime/lighting_field_cache.h"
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
	require(argc==4 || argc==5,"usage: route.bin own.profile.toml verified.sfc [cold|open-first|resume|open-first-resume]");
	const bool cold=argc==5 && std::string(argv[4])=="cold";
	const bool openFirst=argc==5 && (std::string(argv[4])=="open-first" || std::string(argv[4])=="open-first-resume");
	const bool resume=argc==5 && (std::string(argv[4])=="resume" || std::string(argv[4])=="open-first-resume");
	const bool doorOracle=std::getenv("ALTTP_NATIVE_DOOR_ORACLE");
	const auto *emitterOption=std::getenv("ALTTP_NATIVE_DOOR_EMITTER_ORACLE");
	const bool emitterOracle=emitterOption && std::strcmp(emitterOption,"1")==0;
	require(!doorOracle || std::getenv("ALTTP_NATIVE_BG2_SCENE"),"door oracle requires the controlled BG2 scene");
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
	if(emitterOracle) {
		// Conditional diagnostic only. The pinned asset does not establish
		// such a light; use a unique, in-memory color/power to trace EndFrame.
		auto &a=p.assets.at({0x42f17089396b9f54ULL,1,4});a.hasEmission=true;
		for(int k:{7,63}) {a.emissionRgba[4*k]=237;a.emissionRgba[4*k+1]=69;
			a.emissionRgba[4*k+2]=195;a.emissionRgba[4*k+3]=29;a.emissionColorMask|=UINT64_C(1)<<k;}
	}
	S9xRemasterSetLiveFramesEnabled(true);S9xRemasterSetProfile(p);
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
	const auto routeStart=in.tellg();
	// Reverse initial publication uses a real settled open snapshot (176),
	// then the native closing frames. Seek back once to replay opening.
	const auto seekFrame=[&](unsigned n){in.clear();in.seekg(routeStart+std::streamoff(n)*(2+2652+0x30000));frame=n;};
	bool reopening=false;
	unsigned replayed=0,doorRasterSamples=0,fieldSamples=0;
	RemasterLightingFieldCache warmField;
	if(openFirst)seekFrame(176);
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
		if(resume && (frame==1 || frame==170 || frame==177 || frame==264)) {
			// macOS -resume republishes the editing profile, then enables live
			// presentation before unpausing. No emulated frame ran while paused.
			S9xRemasterSetProfile(p);
			S9xRemasterSetLiveFramesEnabled(true);
		}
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
				if(doorOracle)for(int raster:{bg,bg+2}) {
					s.observedBgPixels[raster][at]={uint32_t(0x02000000|(bg<<16)),found->second,
						(bg?s.mainTilePixels:s.subTilePixels)[at]};
					s.observedBgDepth[raster][at]=1;
				}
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
		if(emitterOracle && (frame==164 || frame==165 || frame==168 || frame==169 || frame==258 ||
			frame==259 || frame==262 || frame==263)) {
			for(int k:{7,63}) {
				// West shutter's `(3,31)` occurrence is offscreen in the
				// emitter's signed room coordinates. It has no H/V flip.
				const float x=31-(c.backgroundScrollX&511)+0.5f,y=248+k/8-(c.backgroundScrollY&511)+0.5f;
				require(x<0 || x>=256 || y<0 || y>=224,"conditional emitter is not offscreen");
				const auto got=std::find_if(out->hiddenEmitters.begin(),out->hiddenEmitters.end(),[&](const auto &e){
					return e.x==x && e.y==y && e.emission==std::array<uint8_t,4>{237,69,195,29};});
				if(frame==169 || frame==258) {
					require(got!=out->hiddenEmitters.end() && got->z==(k==7?32:24)*out->lightingCoordinateScale/255.f,
						"native conditional emitter did not follow uploaded frame/opening geometry");
				} else require(got==out->hiddenEmitters.end(),"native conditional emitter used an inactive or not-yet-uploaded door");
			}
		}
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
				require(initial->doorLandings==s.dungeonStructure->doorLandings,"resident opening datums changed");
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
			if(doorOracle) {
				const int outer=32*64+61, middle=31*64+60;
				const int w=little(s.dungeonAppearanceWords.data()+2*middle);
				const int state=(w&1023)==0x26?0:(w&1023)==0x2a?1:(w&1023)==9?2:-1;
				require(state>=0,"unexpected native door phase");
				const auto &attachments=s.runtimeDungeonHeightMap.doorframeAttachments;
				const auto find=[&](int cell,int plane)->const RemasterDungeonHeightMap::DoorframeAttachment * {
					for(const auto &a:attachments)if(a.cell==cell && a.plane==plane)return &a;
					return nullptr;
				};
				// Independent landing witness from the initial route contacts: +24
				// visible and 0 hidden for closed-start. Open-start must attest its
				// own landing before it can transport anything to closing art.
			const auto *a=find(outer,0),*b=find(outer,1);
				require(a && a->visible && a->base==40 && a->openingBase==24 && a->mask==UINT64_MAX,
					("frame "+std::to_string(frame)+": surviving outer cap lost +40 / +24 opening on visible plane").c_str());
				require(b && !b->visible && b->base==16 && b->openingBase==0,
					"outer cap lost separately attested hidden plane");
				const auto *member=find(middle,0);
				if(state==1)require(!member,"intermediate member without authored relief acquired geometry");
				else require(member && member->visible && member->base==32 && member->openingBase==24 &&
					member->mask==(state==0?UINT64_MAX:UINT64_C(0x0000e0feffffffff)),"current center band/mask not reconstructed");
				if(state==2 && (!openFirst || reopening)) {
					const auto *floor=find(32*64+59,0),*hidden=find(32*64+59,1);
					require(floor && floor->visible && floor->base==24 && hidden && !hidden->visible && hidden->base==0,
						"recognized opening floor did not inherit its own plane datums");
					// The other tile in this opening is authored as Obstacle, not a
					// confirmed landing floor. Do not solve that classification here.
					require(!find(32*64+60,0),"unqualified opening tile acquired a floor claim");
				}
				if(frame==164 || frame==262)require(frameMismatches==24 && state==(frame==164?0:1),"lost closed/midpoint PPU lag boundary");
				if(frame==168 || frame==258)require(frameMismatches==16 && state==(frame==168?1:2),"lost midpoint/open PPU lag boundary");
				if(frame==165 || frame==259 || frame==169 || frame==263)
					require(!frameMismatches && state==(frame==169?2:frame==263?0:1),"wrong uploaded shutter phase");
				RemasterFrameChannelResolver resolver(*out);
				const bool fieldBoundary=frame==164 || frame==165 || frame==168 || frame==169 || frame==170 ||
					frame==258 || frame==259 || frame==262 || frame==263 || frame==264;
				if(fieldBoundary) {
					RemasterLightingFieldCache coldField;warmField.update(*out,true);coldField.update(*out,true,true);
					require(warmField.height==coldField.height && warmField.surface==coldField.surface &&
						warmField.occlusion==coldField.occlusion && warmField.authoredNormals==coldField.authoredNormals &&
						warmField.visualClaims==coldField.visualClaims,"warm lighting fields differ from current cold scene");
				}
				const auto checkPixel=[&](int cell,int k,int base,uint64_t hash,bool height,std::array<int,3> normal) {
					const int word=little(s.dungeonAppearanceWords.data()+2*cell);
					const unsigned x=(cell%64*8+((word&0x4000)?7-k%8:k%8)-c.backgroundScrollX)&511;
					const unsigned y=(cell/64*8+((word&0x8000)?7-k/8:k/8)-c.backgroundScrollY)&511;
					if(x>=256 || y>=224)return;
					const auto at=y*256+x;
					for(const auto *raster:{&out->mainPixels,&out->scenePixels,&out->observedBgPixels[1],&out->observedBgPixels[3]}) {
						const auto &px=raster->at(at);
						if(raster==&out->scenePixels && !px.instanceId)continue; // transparent scene sample
						++doorRasterSamples;
						const auto &i=out->tileInstances.at(px.instanceId-1);
						const auto &g=resolver.effective.at(px.instanceId-1);
						require(i.sourceIndex==1 && i.tileId.hash==hash && i.tileNumber==(word&1023) &&
							i.palette==((word>>10)&7) && i.ppuPriority==((word>>13)&1) &&
							i.hFlip==bool(word&0x4000) && i.vFlip==bool(word&0x8000) && px.tilePixel==k,"door raster lost exact current PPU source");
						require(i.heightOffset==base && g.hasHeight==height && (!height || g.height[k]==7-k%8),"door raster lost effective local height");
						require(g.hasNormals==(normal[0]>=0) && (!g.hasNormals ||
							std::equal(normal.begin(),normal.end(),g.normalXyz.begin()+3*k)),"door raster lost current normal source");
						require(!i.visualClaim.published,"native conflicting frame claim falsely published");
						if(!height)require(S9xRemasterInstanceGeometryUnresolved(i) && !g.hasOcclusion,"unknown leaf claimed an available channel");
						if(fieldBoundary && raster==&out->scenePixels && height) {
							const auto &channels=warmField.channelSources.at(at);
							const auto donor=[&](RemasterMetadataChannel channel){return channels.donors[size_t(channel)].instanceId;};
							require(channels.visible.instanceId==px.instanceId && donor(RemasterMetadataChannel::Height)==px.instanceId &&
								(!g.hasNormals || donor(RemasterMetadataChannel::Normals)==px.instanceId) &&
								(!g.hasOcclusion || donor(RemasterMetadataChannel::Occlusion)==px.instanceId),"visible door lost selected scene donor");
							require(!warmField.samples[at].fallbackGround && warmField.height[2*at+1] &&
								warmField.height[2*at]==S9xRemasterSignedHeightField(base,g.height[k]),"visible door height not used by CPU lighting");
							++fieldSamples;
						}
					}
				};
				checkPixel(outer,7,40,0x3a0bf26dcc43ac3eULL,true,{-1,0,0});
				if(state==2) {
					checkPixel(middle,7,32,0x42f17089396b9f54ULL,true,{223,129,43});
					checkPixel(middle,63,24,0x42f17089396b9f54ULL,true,{128,128,255});
				}
				if(state==1)checkPixel(middle,7,0,0xbcc81e31800b96edULL,false,{-1,0,0});
				if(frame==165 || frame==169 || frame==263) {
					std::vector<uint8_t> saved,roundTrip;
					auto reopened=std::make_unique<RemasterFrame>();
					require(S9xSerializeRemasterFrame(*out,saved) && S9xDeserializeRemasterFrame(saved,*reopened) &&
						S9xSerializeRemasterFrame(*reopened,roundTrip) && saved==roundTrip,
						"current shutter packet did not survive capture/reopen");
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
		++replayed;
		if(openFirst && frame==271 && !reopening){reopening=true;seekFrame(164);}
		if(openFirst && reopening && frame==177)break;
	}
	require((openFirst || (in.eof() && !in.gcount())) && phases[0] && phases[5] && phases[23],"route lacks complete settled/plate/shutter phases");
	std::cerr<<"PPU complete-room words matched="<<agreements<<" mismatched="<<disagreements<<" frames="<<replayed<<'\n';
	if(doorOracle) {
		require(doorRasterSamples && fieldSamples,"no visible door raster/lighting samples exercised");
		std::cerr<<"Door raster samples="<<doorRasterSamples<<" selected scene field samples="<<fieldSamples<<'\n';
	}
	if(std::getenv("ALTTP_NATIVE_CURRENT_ORACLE"))std::cerr<<"Current pixel oracle changed="<<currentPixels<<" independent default channels="
		<<currentAuthored<<" alternative/generated local not default-oracled="<<overrides<<'\n';
} catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}
