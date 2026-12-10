// Own-input EndFrame regression. The narrow floor is connected to the upper
// physical floor, but the 16px Link body cannot occupy that part of the strip.
#define REMASTER_WALL_BAND_DIAGNOSTICS 1
#define ALTTP_TEST_CAPTURE_RESULT(...) verifyReachableWallSupport(__VA_ARGS__)
#include "../runtime/remaster.h"
static void verifyReachableWallSupport(const RemasterFrame &,const RemasterFrame &,
 const RemasterDungeonFloorContext &,const RemasterState &,const std::string &);
#include "dungeon_geometry_cache_capture_probe.cpp"

static void verifyReachableWallSupport(const RemasterFrame &,const RemasterFrame &,
 const RemasterDungeonFloorContext &c,const RemasterState &s,const std::string &) {
 check(c.roomIndex==0xb9 && (c.backgroundScrollY&511)==21 && c.linkPlane==1,"expected pinned _020");
 const auto *faces=s.visibleFaceTemplateCache?s.visibleFaceTemplateCache.get():s.staticRoomScene?&s.staticRoomScene->faces:nullptr;
 check(faces,"production face cache unavailable");const auto &cache=*faces;
 check(cache.solved && cache.solved->valid,"visible graph unavailable");
 constexpr int near=58*64+45,foot=near+1,wall=foot+64;
 const auto &map=s.runtimeDungeonHeightMap;
 const auto &tiles=cache.solved->placements[1];
 using Surface=RemasterDungeonFloorContext::Surface;
 for(int i:{near,foot,foot+1,foot-64})std::cout<<"tile "<<i%64<<','<<i/64<<" role="<<int(tiles[i].surface)
  <<" authoredFloor="<<tiles[i].diagnosticAuthoredFloor<<" p0="<<map.planeOffsets[0][i]
  <<" d="<<map.roomDiagnostics->cells[i].floorId<<" occupied="<<map.occupiedFloorOwners[0][i]<<'\n';
 // Relief-bearing authored floors can be internally classified Unknown for
 // the flat physical seam graph; they retain their explicit Floor role.
 check(tiles[near].diagnosticAuthoredFloor && tiles[foot].diagnosticAuthoredFloor &&
       tiles[foot+1].diagnosticAuthoredFloor && tiles[foot-64].surface==Surface::Obstacle,"floor strip premise");
 check(map.planeOffsets[0][near]==24 && map.planeOffsets[0][foot]==24 &&
       map.planeOffsets[0][foot+1]==24,"independent upper datum premise");
 // Original old packets carry no ingress sidecar and cannot prove a negative.
 // The positive test uses the separately pinned, equal-maps/equal-attributes
 // native producer evidence. The same historical packet exercises both paths.
 if(std::getenv("ALTTP_TEST_LEGACY_NO_INGRESS")) {
  check(!c.ingress.available && !map.reachability && !map.wallFloorOwners,"legacy packet fabricated evidence");
  return;
 }
 check(bool(map.reachability) && bool(map.wallFloorOwners),"wall graph did not consume ingress");
 const auto &reach=*map.reachability;
 std::cout<<"qualified="<<reach.qualified<<" doors="<<reach.doors<<" arcs="<<reach.stairArcs
  <<" used="<<reach.usedStairArcs<<" positions="<<reach.positions[0]<<','<<reach.positions[1]<<'\n';
 check(reach.qualified && reach.doors==4 && reach.stairArcs==10 && reach.usedStairArcs==10,
       "four real ingresses and ten reached directed stair arcs");
 check(reach.body[0][near] && !reach.body[0][foot] && !reach.body[0][foot+1] && !reach.body[1][foot],
       "body reach must not expand with placed support");
 check(map.occupiedFloorOwners[0][foot]<0 && map.wallFloorOwner(0,foot)==map.wallFloorOwner(0,near) &&
       map.wallFloorOwner(0,foot+1)==map.wallFloorOwner(0,near) && map.wallFloorOwner(0,foot-64)<0,
       "cardinal support keeps the same owner and does not cross obstacle");
 for(int y=7;y<=11;y++) {
  const int i=y*64+24;
  check(reach.body[0][i] && !reach.body[1][i] && map.wallFloorOwner(0,i)>=0 && map.wallFloorOwner(1,i)<0,
        "north apron must distinguish reached upper from locally seeded lower");
 }
 bool upper=false,lower=false;
 for(const auto &[node,plane,owner,contact]:cache.diagnosticOwners) {
  const auto [bg,cell]=cache.diagnosticCells.at(node);
  if(bg==1 && cell==wall && contact==foot) {
   std::cout<<"wall vote plane="<<plane<<" owner="<<owner<<'\n';
   (plane==0?upper:lower)=true;
  }
 }
 check(upper,"missing upper wall support at cardinally connected floor foot");
 check(!lower,"synthetic lower body cannot supply wall support");
}
