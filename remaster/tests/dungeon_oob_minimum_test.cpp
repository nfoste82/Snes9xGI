// Historical runner ID; now exercises signed structural room maximum guards.
#define REMASTER_OOB_NO_MAIN 1
#include "dungeon_out_of_bounds_test.cpp"
#include "dungeon_geometry_cache_inventory.h"
int main() {
 for(int mode=0;mode<9;mode++) {
  auto f=std::make_unique<PlateauFixture>(1,0,0,0);
  f->setWallBase(mode==0?-8:mode==1?247:mode==2?32759:mode==3?32760:70);
  auto &m=f->heights[0];const auto wall=f->first;
  if(mode==4)m.structuralPlaneOffsets[0][wall]=71;
  if(mode==5)m.producerHashes[wall]++;
  if(mode==6)const_cast<RemasterRoomDiagnostics&>(*m.roomDiagnostics).cells[wall].heightConflict=true;
  if(mode==7)f->tiles[0][wall].surface=C::Surface::Door;
  if(mode==8)m.offsets[wall]=m.structuralPlaneOffsets[0][wall]=255;
  const auto maps=dungeonMapInventory(m);
  f->run();const auto &i=f->frame.tileInstances[f->frame.scenePixels[f->at(f->far)].instanceId-1];
  need(i.visualClaim.status==(mode<3?RemasterVisualClaimStatus::Solved:mode==3?RemasterVisualClaimStatus::Unsupported:RemasterVisualClaimStatus::Unanchored),"checked room max rejects overflow and unbacked representatives");
  if(mode<3)need(i.visualClaim.published && i.heightOffset==(mode==0?0:mode==1?255:32767),"zero, 255 and signed upper limit are explicitly valid offsets");
  need(maps==dungeonMapInventory(m),"physical inventory unchanged");
 }
 productionContacts();
}
