#ifndef ALTTP_TEST_RUNTIME_HEADER
#define ALTTP_TEST_RUNTIME_HEADER "../runtime/remaster.h"
#endif
#include ALTTP_TEST_RUNTIME_HEADER
#include <iostream>
#include <stdexcept>
static void need(bool ok,const char *s){if(!ok)throw std::runtime_error(s);}
int main(){try {
 for(int bg=0;bg<2;bg++)for(int flip=0;flip<4;flip++)for(int channel=0;channel<4;channel++) {
  auto scene=std::make_unique<RemasterStaticRoomScene>();scene->geometry.width=512;scene->geometry.height=1024;
  scene->geometry.scenePixels.resize(512*1024);
  RemasterFrameTileInstance source;source.source=RemasterSourceType::Background;source.sourceIndex=bg;
  source.tileId={1234,1,4};source.tileNumber=17;source.hFlip=flip&1;source.vFlip=flip&2;source.heightOffset=16;
  scene->geometry.tileInstances.push_back(source);
  const int local=(source.vFlip?7:0)*8+(source.hFlip?7:0);
  scene->geometry.scenePixels[bg*512*512]={0,1,uint8_t(local)};
  scene->local.resize(1);auto &g=scene->local[0];g.hasHeight=true;g.height.fill(7);g.hasNormals=true;g.normals.fill(128);
  RemasterFrame frame;frame.width=frame.height=1;frame.mainPixels={{0,1,uint8_t(local)}};frame.scenePixels=frame.mainPixels;
  auto in=source;in.heightOffset=0;in.hasPlacementNormals=channel&1;in.hasPlacementHeight=channel&2;
  in.placementNormalXyz.fill(77);in.placementNormalIgnoreTileTransform=true;in.placementHeight.fill(3);
  frame.tileInstances.push_back(in);RemasterDungeonFloorContext c;
  scene->publish(frame,c);const auto &out=frame.tileInstances.at(frame.scenePixels[0].instanceId-1);
  if(in.hasPlacementHeight)need(out.heightOffset==0 && out.placementHeight==in.placementHeight,"height-owned occurrence is untouched");
  else {
   need(out.heightOffset==16 && out.hasPlacementHeight && out.placementHeight==g.height,"normal presence cannot veto solved physical base/local height");
   if(in.hasPlacementNormals)need(out.placementNormalXyz==in.placementNormalXyz && out.placementNormalIgnoreTileTransform,"normal-only occurrence channel remains exact");
   else need(out.placementNormalXyz==g.normals,"missing normal uses existing scene source");
  }
 }
 std::cout<<"PASS normal-only static placement projection: both BGs, all flips, independent missing/height/normal channels\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
