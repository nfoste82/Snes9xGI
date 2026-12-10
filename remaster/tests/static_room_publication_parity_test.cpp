// Complete occurrence-order parity against the pre-optimization publisher.
// Compile this same test against each frozen source using ALTTP_TEST_RUNTIME_HEADER.
#ifndef ALTTP_TEST_RUNTIME_HEADER
#define ALTTP_TEST_RUNTIME_HEADER "../runtime/remaster.h"
#endif
#include ALTTP_TEST_RUNTIME_HEADER
#include <iostream>
#include <stdexcept>

static void need(bool b,const char *message) {if(!b)throw std::runtime_error(message);}
int main() {try {
 auto scene=std::make_unique<RemasterStaticRoomScene>();
 scene->geometry.scenePixels.resize(512*1024);
 scene->geometry.tileInstances.resize(4);scene->local.resize(4);
 RemasterDungeonFloorContext c;
 uint64_t digest=14695981039346656037ull;
 auto mix=[&](uint32_t v) { for(int k=0;k<4;k++)digest=(digest^uint8_t(v>>(k*8)))*1099511628211ull; };
 constexpr int width=519;
 for(int round:{0,1,2,3,0}) {
  RemasterFrame f;f.width=width;f.height=3;f.tileInstances.resize(6);
  c.backgroundScrollX=round==0?509:round==1?5:round==2?1023:0;
  c.backgroundScrollY=round==0?511:round==1?9:round==2?1022:0;
  for(int n=0;n<6;n++) {
   auto &t=f.tileInstances[n];t.source=RemasterSourceType::Background;t.sourceIndex=n&1;
   t.tileNumber=17+n%2;t.hFlip=(round&1)!=0;t.vFlip=(round&2)!=0;
   t.hasPlacementHeight=n==3;t.hasPlacementNormals=n==2;t.placementNormalXyz.fill(77);
  }
  f.contextGeometry[5]={}; // a legitimate existing context remains untouched
  for(int n=0;n<4;n++) {
   auto &t=scene->geometry.tileInstances[n];t=f.tileInstances[n%2];t.heightOffset=n*8;
   auto &l=scene->local[n];l.hasHeight=true;l.height.fill(n+1);l.hasNormals=true;l.normals.fill(128+n);
  }
  auto fill=[&](auto &r,int count,int phase) {
   r.resize(count);
   for(int n=0;n<count;n++) {
    const uint32_t id=1+((n/9+phase)%6);const int bg=(id-1)%2;
    const int x=(c.backgroundScrollX+n%width)&511,y=(c.backgroundScrollY+n/width)&511;
    const uint8_t k=uint8_t((round&2?7-y%8:y%8)*8+(round&1?7-x%8:x%8));
    const uint32_t producer=1+bg+2*((x/8+y/8)&1);
    scene->geometry.scenePixels[(bg*512+y)*512+x]={0,producer,k};
    r[n]={0x02000000u|(uint32_t(bg)<<16), n%83==0?0:id,uint8_t(n%79==0?255:k)};
   }
  };
  fill(f.scenePixels,width*2+3,0);fill(f.mainPixels,width*3,1);fill(f.subPixels,11,2);
  for(int n=0;n<4;n++)fill(f.observedBgPixels[n],width+n+2,n);
  auto reference=f;
  // Verify the immutable stock channels, original/context instances, canonical
  // coordinates and first-encounter clone IDs including re-use across layers.
  scene->publish(f,c);
  std::map<std::pair<uint32_t,uint32_t>,uint32_t> assigned;
  uint32_t next=uint32_t(reference.tileInstances.size()+1);
  auto check=[&](const auto &before,const auto &after) {
   need(before.size()==after.size(),"raster dimensions");
   for(size_t n=0;n<before.size();n++) {
    const auto &in=before[n],&out=after[n];
    need(out.owner==in.owner && out.tilePixel==in.tilePixel,"stock channel changed");
    uint32_t expected=in.instanceId;
    if(in.instanceId && in.instanceId!=4 && in.instanceId!=5 && in.tilePixel<64) {
     const int x=(c.backgroundScrollX+n%width)&511,y=(c.backgroundScrollY+n/width)&511;
     const int bg=(in.instanceId-1)%2;
     const auto &p=scene->geometry.scenePixels[(bg*512+y)*512+x];
     if(p.instanceId && p.tilePixel==in.tilePixel) {
      auto it=assigned.emplace(std::make_pair(in.instanceId,p.instanceId),next);
      if(it.second)++next;
      expected=it.first->second;
      const auto &t=f.tileInstances.at(out.instanceId-1);const auto &l=scene->local[p.instanceId-1];
      need(t.heightOffset==int(p.instanceId-1)*8 && t.shiftPlacementId==p.instanceId &&
       t.hasPlacementHeight && t.placementHeight==l.height,"wrong transformed room occurrence");
      need(t.hasPlacementNormals && t.placementNormalXyz.front()==(in.instanceId==3?77:l.normals.front()),"normal-only parity");
     }
    }
    need(out.instanceId==expected,"mismatched/reordered occurrence clone");
    mix(out.instanceId);mix(out.owner);mix(out.tilePixel);
   }
  };
  check(reference.scenePixels,f.scenePixels);check(reference.mainPixels,f.mainPixels);check(reference.subPixels,f.subPixels);
  for(int n=0;n<4;n++)check(reference.observedBgPixels[n],f.observedBgPixels[n]);
  need(f.tileInstances.size()+1==next,"clone cardinality");mix(next);
 }
 std::cout<<"PASS wide/partial/unaligned rasters, H/V, wrap, camera return and occurrence parity: "<<std::hex<<digest<<'\n';return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
