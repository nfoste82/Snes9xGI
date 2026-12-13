// Exact packet application against full room fixture. NOT a publication gate.
#include "../../runtime/remaster.h"
#include <iostream>
#include <stdexcept>
static void check(bool v,const char *s){if(!v)throw std::runtime_error(s);}
static std::vector<uint8_t> read(const char *p){std::ifstream f(p,std::ios::binary);check(bool(f),"missing input");return {std::istreambuf_iterator<char>(f),{}};}
int main(int argc,char **argv){try{
 check(argc==5,"usage: capture profile complete.raw complete.raw.attr");
 auto f=std::make_unique<RemasterFrame>();check(S9xReadRemasterFrame(argv[1],*f),"packet");
 RemasterProfile p;std::vector<RemasterProfileDiagnostic> errors;check(S9xRemasterLoadProfile(argv[2],p,errors),"profile");
 for(auto &m:f->assetMetadata){auto a=p.assets.find(m.tileId);check(a!=p.assets.end() && a->second.height==m.height && a->second.normalXyz==m.normalXyz,"packet/profile mismatch");}
 auto raw=read(argv[3]),attr=read(argv[4]);size_t vo=14+224*(30+256*6);
 check(raw.size()==vo+65536+512 && !std::memcmp(raw.data(),"ALTPPD1\0",8),"snapshot");
 check(attr.size()==8202 && !std::memcmp(attr.data(),"ALTPAT1\0",8) && attr[8]==0x60,"attributes");
 auto w=[&](int i){return raw[i]|raw[i+1]<<8;};check(w(8)==0x60,"room");
 RemasterDungeonFloorContext c;c.verifiedAlttpRom=c.indoors=true;c.roomIndex=0x60;c.linkX=376;c.linkY=472;
 c.graphics=raw.data()+vo;c.graphicsBase=w(30)*2;c.collisionAttributes=attr.data()+10;
 std::vector<uint8_t> maps(16384);
 for(int l=0;l<2;l++)for(int y=0;y<64;y++)for(int x=0;x<64;x++){
  int a=(w(18+l*10)+(y/32)*2048+(x/32)*1024+(y%32)*32+x%32)&32767,t=(l?0:8192)+(y*64+x)*2;
  maps[t]=c.graphics[a*2];maps[t+1]=c.graphics[a*2+1];
 }
 c.constructedMaps=maps.data();c.stairCount=1;c.stairs[0].x=46;c.stairs[0].y=42;c.stairs[0].changesPlane=true;
 auto tiles=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();S9xRemasterDungeonPlacements(c,p,*tiles);c.placements=tiles->data();
 // Match every visible BG2 word's decoded identity at candidate camera origins.
 std::array<RemasterTileContentId,4096> ids;for(int i=0;i<4096;i++){
  uint8_t decoded[64];int tile=(maps[i*2]|maps[i*2+1]<<8)&1023;
  for(int y=0;y<8;y++)for(int x=0;x<8;x++){int v=0;for(int b=0;b<4;b++)v|=((c.graphics[uint16_t(c.graphicsBase+tile*32+(b/2)*16+y*2+b%2)]>>(7-x))&1)<<b;decoded[y*8+x]=v;}
  ids[i]={S9xRemasterHashTile(4,decoded),1,4};
 }
 int best=-1,bx=0,by=0,total=0;
 for(int oy=0;oy<512;oy+=8)for(int ox=0;ox<512;ox+=8){int match=0,n=0;
  for(unsigned y=40;y<f->height;y+=8)for(unsigned x=0;x<f->width;x+=8){auto &px=f->mainPixels[y*f->width+x];if(!px.instanceId)continue;auto &i=f->tileInstances[px.instanceId-1];if(i.source!=RemasterSourceType::Background||i.sourceIndex!=1)continue;n++;match+=i.tileId==ids[((oy+y+1)&511)/8*64+((ox+x)&511)/8];}
  if(match>best){best=match;bx=ox;by=oy+1;total=n;}
 }
 std::cout<<"best origin="<<bx<<','<<by<<" sampled identity="<<best<<'/'<<total<<'\n';check(best==total,"snapshot differs from packet");
 c.backgroundScrollX=bx;c.backgroundScrollY=by;
 int all=0;
 for(auto *pixels:{&f->mainPixels,&f->subPixels})for(unsigned y=0;y<f->height;y++)for(unsigned x=0;x<f->width;x++){
  auto &px=(*pixels)[y*f->width+x];if(!px.instanceId)continue;auto &i=f->tileInstances[px.instanceId-1];
  if(i.source!=RemasterSourceType::Background||i.sourceIndex!=1)continue;
  int cell=((by+y)&511)/8*64+((bx+x)&511)/8,word=maps[cell*2]|maps[cell*2+1]<<8;
  check(i.tileId==ids[cell],"full visible identity mismatch");
  int xx=(bx+x)&7,yy=(by+y)&7;
  check(px.tilePixel==((word&0x8000?7-yy:yy)*8+(word&0x4000?7-xx:xx)),"PPU pixel origin/flip mismatch");all++;
 }
 std::cout<<"all visible BG2 pixels/flip origins="<<all<<" matched (not complete-state attestation)\n";
 auto map=std::make_unique<RemasterDungeonHeightMap>();check(S9xRemasterBuildDungeonHeightMap(c,p.upperFloorHeight,*map),"solve");
 check(map->planeOffsets[0][17*64+44]==50 && map->planeOffsets[0][17*64+57]==50,"raised floor regression");
 check(map->offsets[7*64+59]==50,"attached upper wall regression");
 int overlap=0;for(int i=0;i<4096;i++)if(map->planeOffsets[0][i]!=255 && map->planeOffsets[1][i]!=255){
  check(map->offsets[i]==std::max(map->planeOffsets[0][i],map->planeOffsets[1][i]) || tiles->at(i).surface==RemasterDungeonFloorContext::Surface::Wall,"overlap visibility");overlap++;
 }
 check(overlap>0,"independent bridge/underpass absent");std::cout<<"independent overlap cells="<<overlap<<'\n';
 auto before=*f;for(auto &i:f->tileInstances){i.heightOffset=0;i.hasPlacementHeight=false;}S9xRemasterApplyDungeonHeightMap(*f,c,*map);
 for(auto xy:{std::array<int,2>{100,90},{100,140},{200,140},{100,35},{220,60},{180,120},{40,60},{56,200},{100,200}}){
  auto &px=before.mainPixels[xy[1]*before.width+xy[0]];if(!px.instanceId)continue;auto &i=before.tileInstances[px.instanceId-1];if(i.source!=RemasterSourceType::Background||i.sourceIndex!=1)continue;
  auto &q=f->mainPixels[xy[1]*f->width+xy[0]];auto &j=f->tileInstances[q.instanceId-1];auto &m=p.assets.at(i.tileId);
  int cell=((by+xy[1])&511)/8*64+((bx+xy[0])&511)/8;
  std::cout<<"sample="<<xy[0]<<','<<xy[1]<<" room="<<cell%64<<','<<cell/64<<" offsets="<<int(i.heightOffset)<<" -> "<<int(j.heightOffset)<<" heights="<<int(i.heightOffset)+m.height[px.tilePixel]<<" -> "<<int(j.heightOffset)+(j.hasPlacementHeight?j.placementHeight[q.tilePixel]:m.height[q.tilePixel])<<" planes="<<int(map->planeOffsets[0][cell])<<','<<int(map->planeOffsets[1][cell])<<'\n';
 }
 std::cout<<"walls="<<map->solvedWallCells<<" unknown="<<map->unknownWallCells<<" structural_conflicts="<<map->structuralConflicts<<'\n';
 for(auto &g:map->geometryGroupIssues)std::cout<<"component nodes="<<g.nodes<<" mismatches="<<g.mismatches<<" negative="<<g.negative<<" overflow="<<g.overflow<<" isolated_flat="<<g.isolatedFlat<<'\n';
 // Capture has no stair/plane tables: explore hypotheses without claiming any
 // of them was the live state. Entry coordinates never force a low datum.
 c.stairCount=0;
 for(int plane=0;plane<2;plane++){
  c.linkPlane=plane;c.linkX=448;c.linkY=80;check(S9xRemasterBuildDungeonHeightMap(c,p.upperFloorHeight,*map),"upper entry solve");
  std::cout<<"hypothesis no stairs upper-entry plane="<<plane<<" upper_base="<<int(map->offsets[17*64+44])<<" required="<<map->requiredPlaneCells[0]<<','<<map->requiredPlaneCells[1]<<" walls="<<map->solvedWallCells<<" unknown="<<map->unknownWallCells<<'\n';
 }
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
