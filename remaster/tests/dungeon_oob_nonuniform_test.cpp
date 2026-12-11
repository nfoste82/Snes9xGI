// Nonflat local relief never shifts the common offset or flattens the field.
#define REMASTER_OOB_NO_MAIN 1
#include "dungeon_out_of_bounds_test.cpp"
#include "dungeon_geometry_cache_inventory.h"
int main() {
 for(int axis=0;axis<2;axis++)for(int flip=0;flip<4;flip++)for(int bg=0;bg<2;bg++)for(int plane=0;plane<2;plane++)
 for(int shift:{0,-100})for(int origin:{-3,0,5}) {
  auto f=std::make_unique<PlateauFixture>(axis,flip,bg,plane);
  f->local(origin,true);f->setWallBase(70+shift);
  // Nonuniform, transformed high wall samples are deliberately not votes.
  auto &t=f->tiles[bg][f->first];t.height[3]=105;
  for(auto &m:f->frame.assetMetadata)if(m.tileId.hash==t.tileHash)m.height=t.height;
  const auto a=dungeonMapInventory(f->heights[0]),b=dungeonMapInventory(f->heights[1]);
  const auto authored=f->frame.assetMetadata;
  f->run();RemasterLightingFieldCache cpu;cpu.update(f->frame,true);
  for(auto [cell,id]:f->added)for(int y=0;y<8;y++)for(int x=0;x<8;x++) {
   const auto at=f->at(cell)+y*f->frame.width+x;const auto px=f->frame.scenePixels[at];
   const auto &i=f->frame.tileInstances[px.instanceId-1];
   need(i.visualClaim.published && i.heightOffset==78+shift,"every selected sheet uses the same offset despite local relief");
   need(cpu.samples[at].known && std::abs(cpu.height[at*2]-(78+shift+origin+(px.tilePixel==27))/255.f)<1e-6,"actual CPU field preserves local relief after common signed offset");
  }
  need(a==dungeonMapInventory(f->heights[0]) && b==dungeonMapInventory(f->heights[1]),"physical maps unchanged");
  need(authored.size()==f->frame.assetMetadata.size(),"no authored asset fabricated");
  for(size_t k=0;k<authored.size();k++)need(authored[k].height==f->frame.assetMetadata[k].height && authored[k].normalXyz==f->frame.assetMetadata[k].normalXyz && authored[k].occlusion==f->frame.assetMetadata[k].occlusion,"authored arrays unchanged");
 }
}
