#include "../runtime/overworld_actor_support.h"
#include "../runtime/placement_offset_editor.h"
#include <iostream>
#include <cstdlib>
static void check(bool v,const char*m){if(!v){std::cerr<<m<<'\n';std::exit(1);}}

static void checkContextDependentFloorSeam()
{
 RemasterFrame f;f.width=16;f.height=8;f.area.id=320;
 f.observedBgPixels[1].resize(f.width*f.height);f.tileInstances.resize(3);
 RemasterProfile p;
 for(unsigned i=0;i<2;++i){
  auto &tile=f.tileInstances[i];tile.tileId={i+1,1,4};
  tile.source=RemasterSourceType::Background;tile.sourceIndex=1;
  tile.savedPlacementOffsetStatus=3;tile.savedPlacementOffset=tile.heightOffset=-16;
  f.contextLocations[i+1]={320,uint16_t(117+i),298,1};
  auto &asset=p.assets[tile.tileId];asset.tileId=tile.tileId;
  asset.hasHeight=asset.hasTileSemantics=true;asset.tileRole=RemasterTileRole::Floor;
  asset.tileSemanticContextDependent=i==1;
 }
 f.observedBgPixels[1][16+7].instanceId=1;f.observedBgPixels[1][16+7].tilePixel=15;
 f.observedBgPixels[1][16+8].instanceId=2;f.observedBgPixels[1][16+8].tilePixel=8;
 auto &body=f.tileInstances[2];body.source=RemasterSourceType::Object;body.sourceIndex=102;body.vramAddress=0x8000;
 RemasterDungeonFloorContext c;c.verifiedAlttpRom=true;c.backgroundScrollX=117*8;c.backgroundScrollY=298*8;
 c.linkY=c.backgroundScrollY+1-20;
 for(bool named:{false,true}){
  if(named){
   auto &context=p.tileContexts[f.tileInstances[1].tileId]["Ground variant"];
   context.hasHeight=true;context.height.fill(2);
  }
  S9xRemasterApplyProfileToFrame(p,f);
  check(f.contextGeometry.count(2)==unsigned(named),"variant activation follows profile");
  for(unsigned side=0;side<2;++side){
   c.linkX=c.backgroundScrollX+7+side-8;
   body.heightOffset=0;float base=0;
   const int expected=-16+(named && side ? 2 : 0);
   check(S9xRemasterApplyOverworldLinkSupport(f,c,&base) && base==expected && body.heightOffset==expected,
    "authored floor supports Link despite context-dependent annotation, with or without alternate relief");
  }
 }
}

static void checkCutGrassSupport()
{
 std::vector<uint8_t> wram(0x4000), rom(0x80000), vram(0x10000);
 wram[0x70a]=0xf0;wram[0x70b]=1;wram[0x70e]=0x3e;
 const unsigned member=0x78000+0xdc5*8+2; // top-right Map8 member
 rom[member]=1;rom[member+1]=0x40; // horizontally flipped Map8 artwork
 rom[0x71459+1]=0x48;
 for(unsigned y=0;y<8;++y)vram[32+y*2]=255;
 uint8_t indices[64];std::fill_n(indices,64,1);

 RemasterDungeonFloorContext c;c.verifiedAlttpRom=true;c.module=9;
 c.overworldWram=wram.data();c.overworldRom=rom.data();c.graphics=vram.data();
 c.linkX=2;c.linkY=0;c.backgroundScrollY=16;
 // The cut Map16 cell contains Link's foot at (10,20).
 const unsigned cell=0x2000+64*2;
 wram[cell]=0xc5;wram[cell+1]=0x0d;
 RemasterFrame f;f.width=16;f.height=8;f.area.id=320;
 f.observedBgPixels[1].resize(128);f.tileInstances.resize(3);
 f.observedBgPixels[1][4*16+10].instanceId=1;
 f.observedBgPixels[1][4*16+10].tilePixel=37;
 f.contextLocations[1]={320,1,2,1};
 auto &grass=f.tileInstances[0];grass.source=RemasterSourceType::Background;grass.sourceIndex=1;
 grass.tileId={S9xRemasterHashTile(4,indices),1,4};grass.hFlip=true;
 grass.savedPlacementOffsetStatus=3;grass.heightOffset=grass.savedPlacementOffset=-32;
 grass.terrainOffset.hasHeight=true;grass.terrainOffset.height[34]=0.5f;
 auto &body=f.tileInstances[1];body.source=RemasterSourceType::Object;body.sourceIndex=102;body.vramAddress=0x8000;
 auto &shield=f.tileInstances[2];shield.source=RemasterSourceType::Object;shield.sourceIndex=103;shield.heightOffset=2;
 float height=0;
 check(S9xRemasterApplyOverworldLinkSupport(f,c,&height) && height==-31.5f &&
  body.heightOffset==-32 && body.terrainOffset.height[0]==0.5f &&
  shield.heightOffset==-30 && shield.terrainOffset.height[0]==0.5f,
  "verified cut grass supplies the signed placement base and per-pixel terrain to Link and equipment");
 wram[cell]=0xc7;
 check(!S9xRemasterOverworldLinkSupport(f,c,height),"other unknown Map16 tiles do not inherit cut-grass support");
 wram[cell]=0xc5;grass.hFlip=false;
 check(!S9xRemasterOverworldLinkSupport(f,c,height),"cut-grass map and raster must agree on appearance");
 grass.hFlip=true;c.submodule=1;
 check(!S9xRemasterOverworldLinkSupport(f,c,height),"unsettled maps do not attest cut-grass support");
 c.submodule=0;grass.savedPlacementOffsetStatus=1;
 check(!S9xRemasterOverworldLinkSupport(f,c,height),"cut grass needs a resolved placement datum");
 grass.savedPlacementOffsetStatus=3;
 RemasterFrameAssetMetadata wall;wall.tileId=grass.tileId;wall.tileRole=RemasterTileRole::Wall;
 f.assetMetadata={wall};
 check(!S9xRemasterOverworldLinkSupport(f,c,height),"cut-grass fallback does not override an authored non-floor role");
}

static void checkLadderSupport()
{
 // The reported Light World ladder occupies Map8 columns 77–78, rows 341–345.
 // It crosses Map16 boundaries in both directions and has mirrored stair art.
 std::vector<uint8_t> wram(0x4000), rom(0x80000), vram(0x10000);
 auto put=[](auto &bytes, unsigned at, unsigned value) {
  bytes[at]=value&255;bytes[at+1]=value>>8;
 };
 put(wram,0x708,2560);put(wram,0x70a,0x1f0);
 put(wram,0x70c,64);put(wram,0x70e,0x3e);
 for (int x : {77,78}) for (int y=340;y<=346;++y) {
  const int dx=x-64,dy=y-320;
  const unsigned mapIndex=dy/2*64+dx/2;
  put(wram,0x2000+mapIndex*2,mapIndex);
  const unsigned word=y==340 ? 0x06d : y==346 ? 0x08b : 0x07f|(x==78?0x4000:0);
  put(rom,0x78000+mapIndex*8+2*((y%2)*2+x%2),word);
 }
 rom[0x71459+0x7f]=0x22;
 rom[0x71459+0x8b]=0x48;
 for (unsigned y=0;y<8;++y) {
  vram[0x4000+0x6d*32+y*2]=255;
  vram[0x4000+0x8b*32+y*2+1]=255;
 }
 RemasterProfile p;
 RemasterContextLocation north{320,77,340,1},south{320,77,346,1};
 for (uint8_t color : {1,2}) {
  uint8_t indices[64];std::fill_n(indices,64,color);
  auto &asset=p.assets[{S9xRemasterHashTile(4,indices),1,4}];
  asset.tileRole=RemasterTileRole::Floor;
  asset.hasHeight=true;
  asset.height.fill(0);
 }
 p.overworldOffsets[north]=24;
 p.overworldOffsets[south]=-8;
 north.x=south.x=78;
 p.overworldOffsets[north]=24;
 p.overworldOffsets[south]=-8;

 RemasterFrame f;f.area.id=320;f.width=128;f.height=24; // both landings may be offscreen
 f.tileInstances.resize(2);
 auto &body=f.tileInstances[0];body.source=RemasterSourceType::Object;body.sourceIndex=102;body.vramAddress=0x8000;
 auto &shield=f.tileInstances[1];shield.source=RemasterSourceType::Object;shield.sourceIndex=103;
 RemasterDungeonFloorContext c;c.verifiedAlttpRom=true;c.module=9;c.graphicsBase=0x4000;
 c.overworldWram=wram.data();c.overworldRom=rom.data();c.graphics=vram.data();
 c.backgroundScrollX=560;c.backgroundScrollY=2736;
 for (int x : {77*8+7,78*8}) for (int direction : {1,-1}) for (int step=0;step<40;++step) {
  const int row=direction>0 ? step : 39-step;
  c.linkX=x-8;c.linkY=341*8+row-20;
  wram[0x2a]=128;
  body.heightOffset=2;body.terrainOffset={};shield.heightOffset=0;shield.terrainOffset={};
  float height;
  check(S9xRemasterApplyOverworldLinkSupport(f,c,&height,&p),"ladder supports every pixel in both directions");
  const float expected=24.f-32.f*(row+1.5f)/41.f;
  check(std::abs(height-expected)<.00001f &&
   std::abs(body.heightOffset+body.terrainOffset.height[0]-2-height)<.00001f &&
   std::abs(shield.heightOffset+shield.terrainOffset.height[0]-height)<.00001f,
   "signed fractional ladder support shared by Link and his equipment");
 }

 c.linkX=78*8-8;c.linkY=343*8-20;
 float height;
 c.submodule=1;check(!S9xRemasterOverworldLinkSupport(f,c,height,&p),"no climb on a partially loaded map");c.submodule=0;
 c.linkZ=8;check(!S9xRemasterOverworldLinkSupport(f,c,height,&p),"no climb while airborne");c.linkZ=-1;
 rom[0x71459+0x7f]=2;
 check(!S9xRemasterOverworldLinkSupport(f,c,height,&p),"identical artwork with solid collision does not support a climb");
 rom[0x71459+0x7f]=0x22;
 const unsigned southMapIndex=(346-320)/2*64+(78-64)/2;
 put(wram,0x2000+southMapIndex*2,0xffff);
 check(!S9xRemasterOverworldLinkSupport(f,c,height,&p),"invalid live landing does not invent a climb height");
}

static void checkArmosSupport()
{
 RemasterFrame frame;
 frame.width=64;frame.height=64;frame.area.id=320;
 frame.observedBgPixels[1].resize(frame.width*frame.height);
 RemasterDungeonFloorContext live;
 live.verifiedAlttpRom=true;live.module=9;live.hasObstacleActors=true;
 live.actorScrollX=800;live.actorScrollY=1600;
 for (unsigned actor=0;actor<2;++actor) {
  const uint16_t x=8+actor*32, y=24;
  // Use a different scroll origin for rendered BG2 than for the sprite producer.
  const int sampleX=x+8, sampleY=y+12-1;
  RemasterFrameTileInstance floor;
  floor.source=RemasterSourceType::Background;floor.sourceIndex=1;
  floor.tileId={actor+1,1,4};floor.heightOffset=actor ? -9 : 160;
  floor.savedPlacementOffsetStatus=3;
  floor.terrainOffset.hasHeight=true;floor.terrainOffset.height[32]=0.5f;
  frame.tileInstances.push_back(floor);
  const uint32_t id=uint32_t(frame.tileInstances.size());
  frame.contextLocations[id]={320,uint16_t((live.actorScrollX+sampleX)/8),204,1};
  frame.observedBgPixels[1][sampleY*frame.width+sampleX].instanceId=id;
  frame.observedBgPixels[1][sampleY*frame.width+sampleX].tilePixel=32;
  RemasterFrameAssetMetadata metadata;
  metadata.tileId=floor.tileId;metadata.tileRole=RemasterTileRole::Floor;
  frame.assetMetadata.push_back(metadata);

  live.obstacleActors[actor]={uint16_t(x+live.actorScrollX),uint16_t(y+live.actorScrollY),0x51,9};
  const unsigned slot=13+actor*3;
  live.terrainOam[slot]={x,uint8_t(y-16),0xc0,0x2d,2};
  live.terrainOam[slot+1]={x,uint8_t(y),0xe0,0x2d,2};
  live.terrainOam[slot+2]={x,uint8_t(y+10),0x6c,0x28,2};
  for (unsigned part=0;part<3;++part) {
   RemasterFrameTileInstance tile;
   tile.source=RemasterSourceType::Object;tile.sourceIndex=slot+part;
   tile.tileNumber=part==0 ? 0x1d1 : part==1 ? 0x1e0 : 0x6d;
   tile.palette=part==2 ? 4 : 6;tile.ppuPriority=2;
   tile.heightOffset=2;tile.hasPlacementHeight=true;tile.placementHeight[0]=13;
   frame.tileInstances.push_back(tile);
  }
 }
 RemasterFrameTileInstance unrelated=frame.tileInstances.back();
 unrelated.sourceIndex=102;
 frame.tileInstances.push_back(unrelated);

 const auto apply=[&](RemasterFrame &candidate,const RemasterDungeonFloorContext &evidence) {
  S9xRemasterApplyOverworldArmosSupport(candidate,evidence,800,1601);
 };
 RemasterFrame candidate=frame;
 apply(candidate,live);
 for (unsigned actor=0;actor<2;++actor) for (unsigned part=1;part<=3;++part) {
  const auto &tile=candidate.tileInstances[actor*4+part];
  check(tile.heightOffset==(actor ? -7 : 162) && tile.terrainOffset.height[63]==0.5f &&
   tile.placementHeight[0]==13,"each Armos part and shadow inherits its own floor, preserving local relief");
 }
 check(candidate.tileInstances.back().heightOffset==2,"unrelated OBJ remains independent");

 candidate=frame;candidate.assetMetadata[0].tileRole=RemasterTileRole::Wall;
 live.terrainOam[18].x++;
 apply(candidate,live);
 check(candidate.tileInstances[1].heightOffset==2 && candidate.tileInstances[3].heightOffset==2 &&
  candidate.tileInstances[5].heightOffset==-7 && candidate.tileInstances[7].heightOffset==2,
  "reject a wall donor and a shadow with mismatched ownership without losing the other statue's body");
 candidate=frame;live.obstacleActors[2]=live.obstacleActors[0];live.obstacleActors[1].z=1;
 apply(candidate,live);
 check(candidate.tileInstances[1].heightOffset==2 && candidate.tileInstances[5].heightOffset==2,
  "reject ambiguous and airborne Armos claims");
 candidate=frame;live.obstacleActors[2]={};live.terrainOam[14].size=0;
 apply(candidate,live);
 check(candidate.tileInstances[1].heightOffset==2,"an incomplete body pair cannot attest an Armos assembly");
}

int main(int argc,char**argv){
  checkArmosSupport();
  checkContextDependentFloorSeam();
  checkCutGrassSupport();
  checkLadderSupport();
 RemasterFrame f;RemasterDungeonFloorContext c;c.verifiedAlttpRom=true;c.linkX=16;c.linkY=0;
 f.width=f.height=64;f.area.id=320;f.observedBgPixels[1].resize(4096);f.tileInstances.resize(3);
 auto &ground=f.tileInstances[0];ground.source=RemasterSourceType::Background;ground.sourceIndex=1;ground.savedPlacementOffsetStatus=2;ground.heightOffset=40;ground.tileId.hash=1;
 ground.terrainOffset.hasHeight=true;for(unsigned k=0;k<64;k++)ground.terrainOffset.height[k]=float(k%8)*.125f;
 RemasterFrameAssetMetadata m;m.tileId=ground.tileId;m.tileRole=RemasterTileRole::Floor;f.assetMetadata.push_back(m);
 RemasterContextLocation at;at.area=320;at.background=1;at.x=3;at.y=2;f.contextLocations[1]=at;
 for(int j=1;j<3;j++){auto &i=f.tileInstances[j];i.source=RemasterSourceType::Object;i.sourceIndex=55+j;i.vramAddress=j==1?0x8000:0x9000;i.heightOffset=2;}
 auto place=[&](unsigned dx){c.linkX=16+dx;auto &px=f.observedBgPixels[1][20*64+24+dx];px.instanceId=1;px.tilePixel=32+dx;};
 for(unsigned x=0;x<8;x++){place(x);float h;check(S9xRemasterOverworldLinkSupport(f,c,h)&&h==40+x*.125f,"per-pixel support tracks movement");}
 place(3);ground.hFlip=true;f.observedBgPixels[1][20*64+27].tilePixel=36;
 float mirrored;check(S9xRemasterOverworldLinkSupport(f,c,mirrored)&&mirrored==40.375f,"world pixel offsets do not mirror with artwork");ground.hFlip=false;place(3);
 ground.heightOffset=-32;float negative;check(S9xRemasterOverworldLinkSupport(f,c,negative)&&negative==-31.625f,"signed river support");ground.heightOffset=40;
 place(3);check(S9xRemasterApplyOverworldLinkSupport(f,c),"apply support");
 for(unsigned j=1;j<3;j++)check(f.tileInstances[j].heightOffset==42&&f.tileInstances[j].terrainOffset.height[0]==.375f,"shared fractional support preserves existing sprite base");
 c.indoors=true;float h;check(!S9xRemasterOverworldLinkSupport(f,c,h),"indoors isolated");c.indoors=false;
 c.verifiedAlttpRom=false;check(!S9xRemasterOverworldLinkSupport(f,c,h),"unverified ROM isolated");c.verifiedAlttpRom=true;
 f.assetMetadata[0].tileRole=RemasterTileRole::Wall;check(!S9xRemasterOverworldLinkSupport(f,c,h),"wall cannot ground Link");
	// Even completely OBJ-covered floor tiles must publish coordinate evidence.
	f.assetMetadata[0].tileRole=RemasterTileRole::Floor;f.contextLocations.clear();
	std::array<int,4> sx{},sy{};S9xRemasterLocateContextTiles(f,sx,sy);
	check(f.contextLocations.count(1)&&f.contextLocations.at(1).x==3&&f.contextLocations.at(1).y==2,"independent BG observations locate OBJ-hidden floor");
	f.subPixels.resize(4096);f.subPixels[0].instanceId=1;f.subPixels[0].tilePixel=0;
	S9xRemasterLocateContextTiles(f,sx,sy);check(!f.contextLocations.count(1),"conflicting composite/independent coordinates still reject");
	f.subPixels.clear();S9xRemasterLocateContextTiles(f,sx,sy);
 if(argc==3){RemasterFrame cap;RemasterProfile p;std::vector<RemasterProfileDiagnostic>d;check(S9xReadRemasterFrame(argv[1],cap)&&S9xRemasterLoadProfile(argv[2],p,d),"capture/profile load");S9xRemasterApplyProfileToFrame(p,cap);S9xRemasterPreviewPlacementOffsets(p,cap);
  RemasterDungeonFloorContext live;live.verifiedAlttpRom=true;live.linkX=294;live.linkY=1663;live.backgroundScrollX=168;live.backgroundScrollY=1569;
  float base;check(S9xRemasterApplyOverworldLinkSupport(cap,live,&base),"reported capture support reproduced");std::cout<<"Capture support="<<base<<'\n';}
	if(argc==8){RemasterFrame cap;RemasterProfile p;std::vector<RemasterProfileDiagnostic>d;
	 check(S9xReadRemasterFrame(argv[1],cap)&&S9xRemasterLoadProfile(argv[2],p,d),"occluded capture/profile load");
	 RemasterDungeonFloorContext live;live.verifiedAlttpRom=true;live.linkX=std::atoi(argv[3]);live.linkY=std::atoi(argv[4]);live.backgroundScrollX=std::atoi(argv[5]);live.backgroundScrollY=std::atoi(argv[6]);
	 float base=0;check(!S9xRemasterOverworldLinkSupport(cap,live,base),"original capture reproduces support reset");
	 std::array<int,4> xs{},ys{};xs[1]=live.backgroundScrollX;ys[1]=live.backgroundScrollY;
	 // Captured raster observations attest the effective PPU scroll (which can
	 // differ by a scanline from the WRAM copy register). Infer only from an
	 // existing, verified same-world coordinate; never a filename or guessed base.
	 for(size_t n=0;n<cap.observedBgPixels[1].size();++n){const auto &px=cap.observedBgPixels[1][n];auto at=cap.contextLocations.find(px.instanceId);if(at==cap.contextLocations.end() || !px.instanceId || px.tilePixel>=64)continue;const auto &i=cap.tileInstances[px.instanceId-1];if(at->second.background!=1 || !i.savedPlacementOffsetStatus)continue;const auto pixel=S9xRemasterTerrainPixel(px.tilePixel,i.hFlip,i.vFlip);xs[1]=at->second.x*8+pixel%8-int(n%cap.width);ys[1]=at->second.y*8+pixel/8-int(n/cap.width);break;}
	 S9xRemasterLocateContextTiles(cap,xs,ys);
	 // Replay only: re-attest newly located observations from the supplied
	 // sidecar camera. Live EndFrame assigns status directly after location.
	 for(const auto &e:cap.contextLocations)if(e.second.background==1)cap.tileInstances[e.first-1].savedPlacementCoordinateVerified=true;
	 S9xRemasterApplyProfileToFrame(p,cap);S9xRemasterPreviewPlacementOffsets(p,cap);
	 check(S9xRemasterApplyOverworldLinkSupport(cap,live,&base),"occluded floor now supports Link");
	 check(std::abs(base-std::atof(argv[7]))<.001,"capture expected exact floor height");std::cout<<"Occluded capture repaired support="<<base<<'\n';}
 std::cout<<"PASS overworld Link per-pixel support, shared body/equipment base, fractional relief and isolation\n";
}
