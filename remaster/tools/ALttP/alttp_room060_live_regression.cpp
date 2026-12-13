// Exact fresh live002 inputs and packet, not a whole-room approval gate.
#include "../../runtime/remaster.h"
#include <iostream>
#include <stdexcept>
static void check(bool v,const char *s){if(!v)throw std::runtime_error(s);}
static std::vector<uint8_t> read(const std::string &p){std::ifstream f(p,std::ios::binary);check(bool(f),"missing input");return {std::istreambuf_iterator<char>(f),{}};}
int main(int argc,char **argv){try{
 check(argc==2 || argc==3,"usage: frame_room060_002.s9xrmf [review-output.s9xrmf]"); std::string path=argv[1];
 auto f=std::make_unique<RemasterFrame>();check(S9xReadRemasterFrame(path,*f),"packet");
 RemasterProfile p;std::vector<RemasterProfileDiagnostic> errors;check(S9xRemasterLoadProfile(path+".profile.toml",p,errors),"profile");
 auto input=read(path+".dungeon-input.bin"); check(input.size()==8+16384+8192+65536 && !std::memcmp(input.data(),"ALTPDI1\0",8),"complete input");
 RemasterDungeonFloorContext c;c.verifiedAlttpRom=c.indoors=true;c.roomIndex=0x60;c.previousRoomIndex=0x61;
 c.linkX=472;c.linkY=3192;c.backgroundScrollX=256;c.backgroundScrollY=3085;c.graphicsBase=16384;
 c.constructedMaps=input.data()+8;c.collisionAttributes=input.data()+8+16384;c.graphics=input.data()+8+16384+8192;
 auto tiles=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();S9xRemasterDungeonPlacements(c,p,*tiles);c.placements=tiles->data();
 int matched=0;
 for(auto *pixels:{&f->mainPixels,&f->subPixels})for(unsigned y=0;y<f->height;y++)for(unsigned x=0;x<f->width;x++){
  auto &px=(*pixels)[y*f->width+x];if(!px.instanceId)continue;auto &i=f->tileInstances.at(px.instanceId-1);
  if(i.source!=RemasterSourceType::Background || i.sourceIndex!=1)continue;
  int xx=(c.backgroundScrollX+x)&511,yy=(c.backgroundScrollY+y)&511,cell=yy/8*64+xx/8;
  int word=c.constructedMaps[cell*2]|c.constructedMaps[cell*2+1]<<8;uint8_t decoded[64];
  for(int ty=0;ty<8;ty++)for(int tx=0;tx<8;tx++){int value=0;for(int b=0;b<4;b++)value|=((c.graphics[uint16_t(c.graphicsBase+(word&1023)*32+(b/2)*16+ty*2+b%2)]>>(7-tx))&1)<<b;decoded[ty*8+tx]=value;}
  check(i.tileId.hash==S9xRemasterHashTile(4,decoded),"exact live placed identity");
  check(px.tilePixel==((word&0x8000?7-yy%8:yy%8)*8+(word&0x4000?7-xx%8:xx%8)),"exact live origin/flip");matched++;
 }
 std::cout<<"matched visible BG2 identities/origins="<<matched<<'\n';
 auto before=std::make_unique<RemasterDungeonHeightMap>();check(S9xRemasterBuildDungeonHeightMap(c,p.upperFloorHeight,*before),"old solve");
 check(before->requiredPlaneCells[0]==1581 && before->requiredPlaneCells[1]==0 && before->offsets[17*64+44]==0,"captured old scope");
 S9xRemasterDungeonStairsFromAttributes(c);check(c.stairCount==1,"missing stair");
 auto &s=c.stairs[0];check(s.x==46 && s.y==42 && !s.highIsNorth && s.changesPlane,"handler signature");
 auto map=std::make_unique<RemasterDungeonHeightMap>();check(S9xRemasterBuildDungeonHeightMap(c,p.upperFloorHeight,*map),"solve");
 check(map->offsets[17*64+44]==50 && map->offsets[7*64+59]==50,"upper floor/wall");
 check(map->requiredPlaneCells[0]==1581 && map->requiredPlaneCells[1]==3628 && map->unknownPlaneCells[1]==0,"exact solver scope (not movement approval)");
 check(map->solvedWallCells==367 && map->unknownWallCells==122,"structural accounting");
 check(map->geometryGroupIssues.size()==1 && map->geometryGroupIssues[0].isolatedFlat && map->geometryGroupIssues[0].negative==104,"unanchored cap does not justify negative walls");
 check(map->structuralPlaneOffsets[1][8*64+41]==-8,"supported downward wall preserves negative base");
 int overlaps=0;for(int i=0;i<4096;i++)if(map->planeOffsets[0][i]!=255 && map->planeOffsets[1][i]!=255)overlaps++;
 check(overlaps>0,"plane overlap lost");
 for(auto &m:f->assetMetadata)check(p.assets.at(m.tileId).height==m.height && p.assets.at(m.tileId).normalXyz==m.normalXyz,"authored metadata changed");
 auto original=*f;for(auto &i:f->tileInstances){i.heightOffset=0;i.hasPlacementHeight=false;}
 S9xRemasterApplyDungeonHeightMap(*f,c,*map);
 auto height=[&](const RemasterFrame &frame,int x,int y){auto &px=frame.mainPixels[y*frame.width+x];auto &i=frame.tileInstances.at(px.instanceId-1);return int(i.heightOffset)+(i.hasPlacementHeight?i.placementHeight[px.tilePixel]:p.assets.at(i.tileId).height[px.tilePixel]);};
 for(auto xy:{std::array<int,2>{100,140},{200,140},{40,60},{220,60},{100,35},{180,120}}){
  std::cout<<"sample="<<xy[0]<<','<<xy[1]<<" effective="<<height(original,xy[0],xy[1])<<" -> "<<height(*f,xy[0],xy[1])<<'\n';
 }
 std::cout<<"support="<<map->requiredPlaneCells[0]<<','<<map->requiredPlaneCells[1]<<" missing="<<map->unknownPlaneCells[0]<<','<<map->unknownPlaneCells[1]<<" walls="<<before->solvedWallCells<<" -> "<<map->solvedWallCells<<" unknown="<<before->unknownWallCells<<" -> "<<map->unknownWallCells<<" overlap="<<overlaps<<'\n';
 check(height(original,100,140)==0 && height(*f,100,140)==50,"exact visible upper floor");
 check(height(original,220,60)==4 && height(*f,220,60)==54,"exact visible upper wall");
 if(argc==3){f->schemaVersion=REMASTER_FRAME_SCHEMA_VERSION;check(S9xWriteRemasterFrame(*f,argv[2]),"signed review packet");}
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
