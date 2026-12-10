// Pinned Room0B9 _011, replayed through normal EndFrame in each static mode.
// Set ALTTP_REPLAY_OBSERVED_BG=1 and S9X_REMASTER_STATIC_ROOM=0 or 1.
#define REMASTER_WALL_BAND_DIAGNOSTICS 1
#define ALTTP_TEST_CAPTURE_RESULT(...) verifyLowerSupport(__VA_ARGS__)
#include "../runtime/remaster.h"
static void verifyLowerSupport(const RemasterFrame &,const RemasterFrame &,
 const RemasterDungeonFloorContext &,const RemasterState &,const std::string &);
#include "dungeon_geometry_cache_capture_probe.cpp"

static void verifyLowerSupport(const RemasterFrame &,const RemasterFrame &frame,
 const RemasterDungeonFloorContext &c,const RemasterState &s,const std::string &) {
 check(c.roomIndex==0xb9 && std::getenv("ALTTP_REPLAY_OBSERVED_BG"),"expected pinned Room0B9 replay");
 const auto &lower=s.runtimeDungeonBg1HeightMap, &physical=s.runtimeDungeonHeightMap;
 const auto *faces=s.visibleFaceTemplateCache?s.visibleFaceTemplateCache.get():s.staticRoomScene?&s.staticRoomScene->faces:nullptr;
 check(faces && faces->solved && faces->solved->valid,"production visible graph");
 bool ok=true;
 const auto expect=[&](const char *field,int x,int y,int got,int want) {
  std::cout<<field<<" ("<<x<<','<<y<<") = "<<got<<" expected "<<want<<'\n';ok &= got==want;
 };
 for(int y:{22,23,24,25,26,27,30}) {
  const int cell=y*64+13;
  expect("BG1 floor base",13,y,lower.offsets[cell],0);
  if(lower.placedFloorSupport) {
   const auto &w=(*lower.placedFloorSupport)[cell];
   ok &= w.plane==1 && w.base==0 && w.placedOwner==lower.occupiedFloorOwners[1][cell] &&
    w.physicalOwner==physical.occupiedFloorOwners[1][cell] && w.placedOwner!=w.physicalOwner;
  } else ok=false;
 }
 for(int y:{24,25}) {
  expect("BG2 bridge art",13,y,physical.offsets[y*64+13],24);
  expect("BG2 upper plane",13,y,physical.planeOffsets[0][y*64+13],24);
 }
 expect("Plane1 support under transparent BG2",13,30,physical.planeOffsets[1][30*64+13],0);
 const int bg2word=c.constructedMaps[(30*64+13)*2]|c.constructedMaps[(30*64+13)*2+1]<<8;
 for(int i=0;i<32;i++)check(c.graphics[uint16_t(c.graphicsBase+(bg2word&1023)*32+i)]==0,"transparent BG2 has no ink");
 const auto &t=(*s.dungeonRetainedBg1)[30*64+13];
 expect("BG1 trim minimum",13,30,*std::min_element(t.height.begin(),t.height.end()),0);
 expect("BG1 trim maximum",13,30,*std::max_element(t.height.begin(),t.height.end()),1);
 for(int x=14;x<=16;x++) {
  const auto &r=faces->solved->cells[0][30*64+x];
  expect("BG1 wall solved",x,30,int(r.status),int(RemasterVisualClaimStatus::Solved));
  expect("BG1 wall base",x,30,r.base,(x-14)*8);
  const auto &a=faces->solved->cells[0][26*64+x],&b=faces->solved->cells[0][27*64+x];
  check(a.component>=0 && a.component==b.component,"BG1 tangent must remain continuous");
  expect("BG1 wall plane",x,30,faces->result[0][30*64+x].plane,1);
 }
 RemasterLightingFieldCache field;field.update(frame,true);
 RemasterFrameHeightResolver resolver(frame);
 std::array<unsigned,4> count={};
 for(size_t at=0;at<frame.mainPixels.size();at++) {
  const int y=((c.backgroundScrollY+at/frame.width)&511)/8,x=((c.backgroundScrollX+at%frame.width)&511)/8;
  if(y==30 && x==13)for(int pass:{1,3})if(at<frame.observedBgPixels[pass].size())
   ok &= !frame.observedBgPixels[pass][at].instanceId;
  if(y!=30 || x<13 || x>16)continue;
  const auto px=resolver.selectHeight(frame,at,true).donors[size_t(RemasterMetadataChannel::Height)];
  if(!px.instanceId)continue;
  const auto &i=frame.tileInstances[px.instanceId-1];
  if(i.source!=RemasterSourceType::Background || i.sourceIndex!=0)continue;
  ++count[x-13];
  if(x==13)ok &= i.supportedFloorBase==0;
  const auto &art=(*s.dungeonRetainedBg1)[30*64+x];const auto &effective=resolver.effective[px.instanceId-1];
  if(!effective.hasHeight || (*effective.height)[px.tilePixel]!=art.height[px.tilePixel] ||
   std::abs(field.height.at(at*2)*255.0f- (std::max(0,x-14)*8+art.height[px.tilePixel]))>0.001f)ok=false;
 }
 for(auto n:count){std::cout<<"BG1 selected CPU samples "<<n<<'\n';ok &= n>0;}
 if(std::getenv("ALTTP_LOWER_SUPPORT_DIAGNOSTICS")) {
  for(int bg=0;bg<2;bg++)for(int x:{8,13})for(int y=17;y<=38;y++) {
   const auto &m=bg?physical:lower;const int cell=y*64+x;
   std::cout<<"floor "<<bg<<' '<<x<<' '<<y<<" placement="<<m.offsets[cell];
   for(int p=0;p<2;p++) {
    const auto &d=m.roomDiagnostics->cells[p*4096+cell];
    std::cout<<" p"<<p<<'='<<int(c.collisionAttributes[p*4096+cell])<<','<<m.occupiedFloorOwners[p][cell]<<','<<m.planeOffsets[p][cell]<<','<<d.floorId<<','<<d.floorBase<<','<<d.heightConflict;
   }
   std::cout<<'\n';
  }
  const auto target=faces->solved->cells[0][30*64+14].component;
  for(const auto &[node,plane,owner,foot]:faces->diagnosticOwners) {
   const auto [bg,cell]=faces->diagnosticCells.at(node);
   if(faces->solved->cells[bg][cell].component==target)
    std::cout<<"anchor "<<bg<<' '<<cell%64<<' '<<cell/64<<" -> "<<plane<<' '<<owner<<' '<<foot%64<<' '<<foot/64<<'\n';
  }
 }
 check(ok,"lower support/wall publication oracle");
}
