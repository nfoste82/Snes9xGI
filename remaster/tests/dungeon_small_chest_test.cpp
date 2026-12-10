// Exact ROM producer family, not a hash/collision-byte height lookup.
#include "../runtime/remaster.h"
#include <stdexcept>
#include <iostream>
uint32_t *S9xRemasterCurrentOwners=nullptr;
uint32_t S9xRemasterCurrentOwner=REMASTER_OWNER_UNSUPPORTED;
static void need(bool ok,const char *why){if(!ok)throw std::runtime_error(why);}
int main(){try {
 using C=RemasterDungeonFloorContext;
 auto words=std::make_unique<std::array<uint8_t,16384>>();
 auto gfx=std::make_unique<std::array<uint8_t,65536>>();
 auto attrs=std::make_unique<std::array<uint8_t,8192>>();
 auto rom=std::make_unique<std::array<uint8_t,12876>>();rom->fill(255);
 auto tiles=std::make_unique<std::array<C::Placement,4096>>();
 auto map=std::make_unique<RemasterDungeonHeightMap>();
 RemasterProfile p;p.upperFloorHeight=50;
 uint8_t blank[64]={};RemasterTileContentId floor={S9xRemasterHashTile(4,blank),1,4};
 p.assets[floor].hasHeight=true;p.assets[floor].tileRole=RemasterTileRole::Floor;
 p.assetGroups["dungeon_floor"].tileIds={floor};
 for(int n=1;n<=8;n++) {
  uint8_t pixels[64];std::fill_n(pixels,64,n);
  for(int y=0;y<8;y++)for(int b=0;b<4;b++)(*gfx)[n*32+b/2*16+y*2+b%2]=(n&(1<<b))?255:0;
  auto &a=p.assets[{S9xRemasterHashTile(4,pixels),1,4}];a.hasHeight=true;a.tileRole=RemasterTileRole::Obstacle;
  a.height.fill(9+n);const int off=(n<=4?0x149c:0x14a4)+((n-1)%4)*2;(*rom)[off]=n;(*rom)[off+1]=0;
 }
 C c;c.verifiedAlttpRom=c.indoors=true;c.roomIndex=7;c.constructedMaps=words->data();c.graphics=gfx->data();
 c.dungeonTemplateData=rom->data();c.collisionAttributes=attrs->data();c.linkX=80;c.linkY=80;
 c.stairCount=2;c.stairs[0]={20,20,0,0,true,false};c.stairs[1]={50,50,0,0,true,true};
 auto classify=[&]{S9xRemasterDungeonPlacements(c,p,*tiles);c.placements=tiles->data();};
 auto solve=[&]{classify();need(S9xRemasterBuildDungeonHeightMap(c,50,*map),"solve");};
 for(int open=0;open<2;open++)for(int flip=0;flip<4;flip++) {
  words->fill(0);attrs->fill(1);
  for(int plane=0;plane<2;plane++)for(int y=8;y<20;y++)for(int x=8;x<30;x++)(*attrs)[plane*4096+y*64+x]=0;
  for(int y=24;y<36;y++)for(int x=8;x<30;x++)(*attrs)[y*64+x]=0;
  for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++) {
   const int cell=(14+yy)*64+10+xx,w=1+4*open+(flip&1?1-xx:xx)*2+(flip&2?1-yy:yy)+(flip<<14);
   (*words)[2*cell]=w;(*words)[2*cell+1]=w>>8;(*attrs)[cell]=0x58;
   // Distinct lower artwork, no invented authored floor requirement.
   (*words)[8192+2*cell]=15;
  }
  solve();for(int d:{0,1,64,65}) {
   const int i=14*64+10+d;const auto &t=(*tiles)[i];
   need(t.obstacleTemplate==(open?0x14a4:0x149c),"closed/open exact template");
   need(map->offsets[i]==50,"exclusive chest body + witnessed plane0 support");
   need(t.height==p.assets.at({t.tileHash,1,4}).height,"immutable local relief");
  }
  // Same exact template legitimately used on the lower plane only.
  for(int y=8;y<20;y++)for(int x=8;x<30;x++)(*attrs)[y*64+x]=1;
  solve();need(map->offsets[14*64+10]==0,"legitimate lower support");
  // Two occupied planes without the exclusive 58 body proof stay ambiguous.
  for(int y=8;y<20;y++)for(int x=8;x<30;x++)(*attrs)[y*64+x]=0;
  for(int d:{0,1,64,65})(*attrs)[14*64+10+d]=1;
  solve();need(map->offsets[14*64+10]==255,"two owners must not pick highest");
  const int cell=14*64+10;(*words)[2*cell]^=1;classify();
  for(int d:{0,1,64,65})need(!(*tiles)[cell+d].obstacleAssembly,"partial overwrite");
 }
 std::cout<<"PASS closed/open exact chest, all flips, exclusive body, both planes, lower use, ambiguous support, overwrite, immutable relief\n";
 return 0;
 }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
