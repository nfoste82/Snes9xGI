// Inspect newer actual packets without inventing missing complete sidecars.
#include "../../runtime/frame.h"
#include <iostream>
int main(int argc,char **argv){for(int n=1;n<argc;n++){
 auto f=std::make_unique<RemasterFrame>();if(!S9xReadRemasterFrame(argv[n],*f))return 1;
 auto applied=std::make_unique<RemasterFrame>(*f);auto map=std::make_unique<RemasterDungeonHeightMap>();
 map->roomIndex=98;map->hasRoomGeometry=map->hasPlaneOffsets=true;map->offsets.fill(24);
 RemasterDungeonFloorContext context;context.verifiedAlttpRom=context.indoors=true;context.roomIndex=98;
 // Packet-local regression, NOT a reconstructed room solve: all authored
 // stair roles must ignore an attempted support24 application on both BGs.
 S9xRemasterApplyDungeonHeightMap(*applied,context,*map,nullptr,nullptr,0);
 S9xRemasterApplyDungeonHeightMap(*applied,context,*map,nullptr,nullptr,1);
 std::cout<<"{\"packet\":\""<<argv[n]<<"\",\"schema\":"<<f->schemaVersion<<",\"scene_pixels\":"<<f->scenePixels.size()<<",\"instances\":[";bool comma=false;
 for(size_t k=0;k<f->tileInstances.size();k++){const auto &i=f->tileInstances[k];
  if(i.tileId.hash!=UINT64_C(0xee78ea413516533b) && i.tileId.hash!=UINT64_C(0x93d1a8051feaeee9) && i.tileId.hash!=UINT64_C(0xded4f16afe03288a))continue;
  if(comma)std::cout<<',';comma=true;int lo=0,hi=0;
  if(i.hasPlacementHeight){lo=*std::min_element(i.placementHeight.begin(),i.placementHeight.end());hi=*std::max_element(i.placementHeight.begin(),i.placementHeight.end());}
  else for(const auto &a:f->assetMetadata)if(a.tileId==i.tileId && a.hasHeight){lo=*std::min_element(a.height.begin(),a.height.end());hi=*std::max_element(a.height.begin(),a.height.end());}
  bool stair=false;for(const auto &a:f->assetMetadata)if(a.tileId==i.tileId && (a.tileRole==RemasterTileRole::StairTop || a.tileRole==RemasterTileRole::StairBottom))stair=true;
  // Application reconstructs the base from stock metadata; verify the newly
  // produced pixel-selected instances, not old unused packet instances.
  size_t checked=0;if(stair)for(const auto *pixels:{&applied->mainPixels,&applied->subPixels})for(const auto &p:*pixels)if(p.instanceId){const auto &a=applied->tileInstances[p.instanceId-1];if(a.tileId==i.tileId){if(a.heightOffset!=0 || a.hasPlacementHeight)return 2;checked++;}}
  std::cout<<"{\"hash\":\""<<std::hex<<i.tileId.hash<<std::dec<<"\",\"bg\":"<<int(i.sourceIndex)<<",\"base\":"<<i.heightOffset<<",\"placement_local\":"<<i.hasPlacementHeight<<",\"local_span\":["<<lo<<','<<hi<<"],\"effective\":["<<lo+i.heightOffset<<','<<hi+i.heightOffset<<"],\"packet_local_stair_application_samples\":"<<checked<<"}";
 }std::cout<<"]}\n";
}}
