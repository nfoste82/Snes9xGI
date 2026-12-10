#include "../runtime/remaster.h"
#include <cassert>
#include <iostream>

int main() {
 using S=RemasterDungeonFloorContext::Surface;
 auto maps=std::make_unique<std::array<uint8_t,16384>>();
 auto gfx=std::make_unique<std::array<uint8_t,65536>>();
 auto tpl=std::make_unique<std::array<uint8_t,12876>>();
 auto tiles=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();
 auto result=std::make_unique<RemasterDungeonHeightMap>();
 std::vector<uint8_t> attr(8192,1);
 RemasterDungeonFloorContext c;c.verifiedAlttpRom=c.indoors=true;c.module=7;c.roomIndex=7;
 c.constructedMaps=maps->data();c.graphics=gfx->data();c.dungeonTemplateData=tpl->data();
 c.collisionAttributes=attr.data();c.placementBackgroundIndex=1;
 RemasterProfile profile;
 for(int tile=0;tile<3;tile++)for(int y=0;y<8;y++)(*gfx)[tile*32+y*2]=tile+1;
 for(int tile=0;tile<3;tile++) {
  uint8_t pixels[64]={};for(int y=0;y<8;y++)for(int x=0;x<8;x++)pixels[y*8+x]=((tile+1)>>(7-x))&1;
  RemasterTileContentId id{S9xRemasterHashTile(4,pixels),1,4};auto &a=profile.assets[id];
  a.tileId=id;a.tileRole=RemasterTileRole::Obstacle;a.hasHeight=true;
  for(int k=0;k<64;k++)a.height[k]=k/8;
 }
 auto word=[&](int i,int w){(*maps)[2*i]=w;(*maps)[2*i+1]=w>>8;};
 for(int width:{4,19,23,38})for(int hv=0;hv<4;hv++) {
  maps->fill(0xff);tpl->fill(0xff);
  for(int n=0;n<3;n++){int w=(n==1?0xe2:n)+((hv&1)?0x4000:0)+((hv&2)?0x8000:0);
   (*tpl)[0x600+n*2]=w;(*tpl)[0x601+n*2]=w>>8;}
  auto source=[&](int n){return (*tpl)[0x600+n*2]|(*tpl)[0x601+n*2]<<8;};
  // e2 uses the independently encoded middle art; its number is producer
  // identity, not a special hash list.
  std::copy_n(gfx->data()+32,32,gfx->data()+0xe2*32);
  for(int k=0;k<width;k++)word(10*64+3+k,source(k==0?0:k==width-1?2:1));
  S9xRemasterDungeonPlacements(c,profile,*tiles);
  for(int k=0;k<width;k++)assert(tiles->at(10*64+3+k).thinRailAssembly==644);
  word(10*64+3,source(1));S9xRemasterDungeonPlacements(c,profile,*tiles);
  for(int k=0;k<width;k++)assert(!tiles->at(10*64+3+k).thinRailAssembly);
  word(10*64+3,source(0));
  word(10*64+3+width/2,999);S9xRemasterDungeonPlacements(c,profile,*tiles);
  for(int k=0;k<width;k++)assert(!tiles->at(10*64+3+k).thinRailAssembly);
 }
  // Terminal solver: a legitimate rail on either plane, an unobserved opposite
  // side, a detached run, and a partial contact.
 c.constructedMaps=nullptr;c.graphics=nullptr;c.dungeonTemplateData=nullptr;c.placements=tiles->data();
 for(int plane=0;plane<2;plane++)for(int negative=0;negative<4;negative++) {
  *tiles={};attr.assign(8192,1);c.linkPlane=plane;c.linkX=10*8;c.linkY=7*8;
  for(int k=0;k<4;k++) {
   int i=10*64+10+k;auto &r=tiles->at(i);r.surface=S::Obstacle;r.hasHeight=true;r.height.fill(5);
   r.thinRailAssembly=651;
   attr[plane*4096+i]=2;
   auto &f=tiles->at(i-64);f.surface=S::Floor;f.hasHeight=true;
   attr[plane*4096+i-64]=negative==1?1:0;
   if(negative==2)for(int row=1;row<=2;row++){auto &g=tiles->at(i+row*64);g.surface=S::Floor;g.hasHeight=true;attr[plane*4096+i+row*64]=0;}
   if(negative==3)attr[plane*4096+i-64]=(k==2?1:0);
  }
  for(int y=8;y<10;y++)for(int x=10;x<14;x++){auto &f=tiles->at(y*64+x);f.surface=S::Floor;f.hasHeight=true;attr[plane*4096+y*64+x]=0;}
  if(negative==1)for(int x=10;x<14;x++)attr[plane*4096+9*64+x]=1;
  if(negative==3)attr[plane*4096+9*64+12]=1;
  assert(S9xRemasterBuildDungeonHeightMap(c,50,*result));
  // An unobserved opposite component has no solved datum and cannot veto the
  // witnessed owner. With no contact the legacy independent solve is retained;
  // a witnessed but incomplete assembly contact must not spread that datum.
  for(int k=0;k<4;k++)assert(result->offsets[10*64+10+k]==(negative==3?255:0));
  for(int k=0;k<4;k++)assert(tiles->at(10*64+10+k).height[0]==5);
 }
  enum class Contact { SplitEqual, SplitUnequal, SplitPartial, BothSides, BothPlanes };
  constexpr int start=11*64+10, width=4;
  for(int plane:{0,1})for(Contact test:{Contact::SplitEqual, Contact::SplitUnequal,
     Contact::SplitPartial, Contact::BothSides, Contact::BothPlanes}) {
   *tiles={};attr.assign(8192,1);c.linkPlane=plane;c.linkX=10*8;c.linkY=7*8;
   c.entrySupport={};c.stairCount=0;
   auto floor=[&](int p,int x,int y) {
    auto &f=tiles->at(y*64+x);f.surface=S::Floor;f.hasHeight=true; // authored zero relief
    attr[p*4096+y*64+x]=0;
   };
   // The narrow northern approach and the right-hand approach each admit a
   // Link body. Their projections touch along the rail, but the ordered
   // movement traversal gives the contacts two independent owners.
   for(int y=7;y<=8;y++)for(int x=10;x<=11;x++)floor(plane,x,y);
   for(int y=9;y<=10;y++)for(int x=10;x<=15;x++)floor(plane,x,y);
   for(int x=14;x<=15;x++)floor(plane,x,11);
   for(int k=0;k<width;k++) {
    auto &r=tiles->at(start+k);r.surface=S::Obstacle;r.hasHeight=true;
    r.thinRailAssembly=start+1;r.height.fill(5);attr[plane*4096+start+k]=2;
   }
   if(test==Contact::SplitUnequal) {
    // The physical seam aligns the raised local surface with the anchored
    // left floor, so the two occupied components have different BASES.
    for(int y=9;y<=11;y++)for(int x=12;x<=15;x++)
     if(tiles->at(y*64+x).surface==S::Floor)tiles->at(y*64+x).height.fill(24);
    c.previousRoomIndex=6;c.entrySupport={plane*4096+start-64,24,6,1,2,0};
    c.entrySupport.destinationState=S9xRemasterDungeonEntryStateKey(c,50);
   }
   if(test==Contact::SplitPartial)tiles->at(start-64+2).surface=S::Unknown;
   if(test==Contact::BothSides) {
    // Join both sides around the right end. Even the *same* owner and base
    // on both sides are distinct hypotheses; proximity cannot choose a side.
    for(int y=7;y<=8;y++)for(int x=12;x<=15;x++)floor(plane,x,y);
    for(int y=12;y<=14;y++)for(int x=10;x<=15;x++)floor(plane,x,y);
   }
   if(test==Contact::BothPlanes) {
    // Activate the other plane without creating a height relation (the stair
    // coordinates have no floor). Same side and datum must not pick a plane.
    c.stairCount=1;c.stairs[0].x=c.stairs[0].y=40;c.stairs[0].changesPlane=true;
    for(int y=7;y<=10;y++)for(int x=10;x<=13;x++)floor(1-plane,x,y);
   }
   assert(S9xRemasterBuildDungeonHeightMap(c,50,*result));
   const auto &owners=result->occupiedFloorOwners[plane];
   assert(owners[start-64]>=0 && owners[start-64+3]>=0);
   if(test==Contact::SplitEqual || test==Contact::SplitUnequal)
    assert(owners[start-64]!=owners[start-64+3]);
   assert(result->planeOffsets[plane][start-64]==(test==Contact::SplitUnequal?24:0));
   assert(result->planeOffsets[plane][start-64+3]==0);
   if(test==Contact::SplitUnequal)assert(result->entrySupportConsumed);
   if(test==Contact::BothSides)for(int k=0;k<width;k++) {
    assert(owners[start-64+k]>=0 && owners[start-64+k]==owners[start+64+k]);
    assert(result->planeOffsets[plane][start+64+k]==0);
   }
   if(test==Contact::BothPlanes)for(int k=0;k<width;k++) {
    assert(result->occupiedFloorOwners[1-plane][start-64+k]>=0);
    assert(result->planeOffsets[1-plane][start-64+k]==0);
   }
   const int expected=test==Contact::SplitEqual?0:255;
  for(int k=0;k<width;k++) {
   assert(result->offsets[start+k]==expected);
   assert(result->structuralPlaneOffsets[plane][start+k]==expected);
   assert(result->structuralPlaneOffsets[1-plane][start+k]==255);
   assert(owners[start+k]==-1);
   assert(tiles->at(start+k).height[0]==5);
  }
  // The graph may have independent structural solutions in its plane data.
  // Turning off the terminal recognizer must not change those or floor owners.
  for(int k=0;k<width;k++)tiles->at(start+k).thinRailAssembly=0;
  if(test==Contact::SplitUnequal)c.entrySupport.destinationState=S9xRemasterDungeonEntryStateKey(c,50);
  auto withoutRail=std::make_unique<RemasterDungeonHeightMap>();
  assert(S9xRemasterBuildDungeonHeightMap(c,50,*withoutRail));
  assert(result->planeOffsets==withoutRail->planeOffsets);
  assert(result->occupiedFloorOwners==withoutRail->occupiedFloorOwners);
  assert(result->actorThresholdOwners==withoutRail->actorThresholdOwners);
  assert(result->actorThresholdBases==withoutRail->actorThresholdBases);
  }
  std::cout<<"PASS thin rails: exact ROM ordering/HV/overwrites; split-owner equal datum; unequal, partial, opposing-side and competing-plane contacts; local relief\n";
}
