// Own-input Room0B9 _020. Run through EndFrame with observed BGs in both
// S9X_REMASTER_STATIC_ROOM modes, using the profile and sidecars of the packet.
#define REMASTER_WALL_BAND_DIAGNOSTICS 1
#define ALTTP_TEST_CAPTURE_RESULT(...) verifyNorthHall(__VA_ARGS__)
#include "../runtime/remaster.h"
static void verifyNorthHall(const RemasterFrame &,const RemasterFrame &,
 const RemasterDungeonFloorContext &,const RemasterState &,const std::string &);
#include "dungeon_geometry_cache_capture_probe.cpp"

static void verifyNorthHall(const RemasterFrame &,const RemasterFrame &frame,
 const RemasterDungeonFloorContext &c,const RemasterState &s,const std::string &) {
 check(c.roomIndex==0xb9 && (c.backgroundScrollX&511)==0 && (c.backgroundScrollY&511)==21 &&
       std::getenv("ALTTP_REPLAY_OBSERVED_BG"),"expected pinned Room0B9 _020 replay");
 const auto *cache=s.visibleFaceTemplateCache?s.visibleFaceTemplateCache.get():s.staticRoomScene?&s.staticRoomScene->faces:nullptr;
 check(cache && cache->solved && cache->solved->valid,"production visible graph unavailable");
 bool ok=true;
 auto expect=[&](const char *what,int cell,int value,int wanted) {
  std::cout<<what<<" ("<<cell%64<<','<<cell/64<<") "<<value<<" expected "<<wanted<<'\n';ok &= value==wanted;
 };
 const bool wallOnly=std::getenv("ALTTP_NORTH_HALL_WALL_ONLY");
 for(int y=12;y<=14;y++) {
  const int cell=y*64+14;
  const auto &r=cache->solved->cells[0][cell];
  expect("BG1 wall status",cell,int(r.status),int(RemasterVisualClaimStatus::Solved));
  expect("BG1 wall offset",cell,r.base,(14-y)*8);
 }
 const int floor=15*64+14,rail=14*64+8;
 if(wallOnly)std::cout<<"BG1 apron placement base (14,15): "<<s.runtimeDungeonBg1HeightMap.offsets[floor]<<" (separate from wall publication)\n";
 else expect("BG1 floor offset",floor,s.runtimeDungeonBg1HeightMap.offsets[floor],0);
 expect("BG2 rail offset",rail,s.runtimeDungeonHeightMap.offsets[rail],24);
 RemasterLightingFieldCache field;field.update(frame,true);
 RemasterFrameHeightResolver resolver(frame);
 for(int y=12;y<=15;y++) {
  int min=INT_MAX,max=INT_MIN,count=0;
  for(int j=0;j<8;j++) {
   const size_t at=(y*8+j-21)*frame.width+116;
   const auto source=resolver.selectHeight(frame,at,true).donors[size_t(RemasterMetadataChannel::Height)];
   if(!source.instanceId)continue;
   const auto &inst=frame.tileInstances.at(source.instanceId-1);
   const auto &eff=resolver.effective.at(source.instanceId-1);
   if(!eff.hasHeight || inst.source!=RemasterSourceType::Background || inst.sourceIndex>1)continue;
   if(y>=13 && inst.sourceIndex!=0)continue;
   const auto &tile=cache->solved->placements[inst.sourceIndex][y*64+14];
   const int local=(*eff.height)[source.tilePixel],wanted=y==15?0:(14-y)*8;
   ok &= tile.hasHeight && local==tile.height[source.tilePixel] &&
     std::abs(field.height.at(at*2)*255.0f-(wanted+local))<0.001f;
    if(y==15 && !wallOnly)ok &= inst.supportedFloorBase==0;
   const int h=std::lround(field.height.at(at*2)*255.0f);
   min=std::min(min,h);max=std::max(max,h);++count;
  }
  expect("Selected CPU sample count",y*64+14,count,8);
  if(y<15) {
   expect("Selected CPU minimum",y*64+14,min,(14-y)*8);
   expect("Selected CPU maximum",y*64+14,max,(14-y)*8+7);
  }
 }
 int railMin=INT_MAX,railMax=INT_MIN,railCount=0;
 for(int y=14*8-21;y<15*8-21;y++)for(int x=8*8;x<9*8;x++) {
  const size_t at=y*frame.width+x;
  const auto px=resolver.selectHeight(frame,at,true).donors[size_t(RemasterMetadataChannel::Height)];
  if(!px.instanceId)continue;
  const auto &inst=frame.tileInstances[px.instanceId-1];
  const auto &eff=resolver.effective[px.instanceId-1];
  if(!eff.hasHeight || inst.source!=RemasterSourceType::Background || inst.sourceIndex!=1)continue;
  const auto &tile=cache->solved->placements[1][rail];
  const int local=(*eff.height)[px.tilePixel],h=std::lround(field.height.at(at*2)*255.0f);
  ok &= tile.hasHeight && local==tile.height[px.tilePixel] && h==24+local;
  railMin=std::min(railMin,h);railMax=std::max(railMax,h);++railCount;
 }
 expect("BG2 rail selected count",rail,railCount,64);
 expect("BG2 rail selected minimum",rail,railMin,24);
 expect("BG2 rail selected maximum",rail,railMax,27);
 if(std::getenv("ALTTP_NORTH_HALL_DIAGNOSTICS"))for(const auto &[node,plane,owner,foot]:cache->diagnosticOwners) {
  const auto [bg,cell]=cache->diagnosticCells.at(node);
  if(cache->solved->cells[bg][cell].component==cache->solved->cells[0][14+14*64].component)
   std::cout<<"anchor "<<bg<<' '<<cell%64<<','<<cell/64<<" -> "<<foot%64<<','<<foot/64
    <<" plane="<<plane<<" owner="<<owner<<'\n';
 }
 if(std::getenv("ALTTP_NORTH_HALL_DIAGNOSTICS"))for(int bg=0;bg<2;bg++) {
  const auto &m=bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
  for(int i:{14+14*64,floor,23+7*64,24+7*64,23+8*64,24+8*64,23+11*64,24+11*64}) {
   const auto &t=cache->solved->placements[bg][i];
   std::cout<<"cell "<<bg<<' '<<i%64<<','<<i/64<<" base="<<m.offsets[i]<<" H="<<t.hasHeight<<" trim="<<t.diagnosticRomFloorTrim;
   for(int p=0;p<2;p++) {
    const auto &d=m.roomDiagnostics->cells[p*4096+i];
    std::cout<<" p"<<p<<'='<<int(c.collisionAttributes[p*4096+i])<<','<<m.occupiedFloorOwners[p][i]<<','<<m.planeOffsets[p][i]
     <<','<<m.structuralPlaneOffsets[p][i]<<','<<d.floorId<<','<<d.floorBase<<','<<d.wall<<','<<d.heightConflict<<','<<d.planeObserved;
   }
   std::cout<<'\n';
  }
 }
 check(ok,"north hall selected height and placement oracle");
}
