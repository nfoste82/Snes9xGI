// Own-input EndFrame replay with retained observed BG ownership/depth. Emits
// graph and selected CPU samples so a zero coverage result remains auditable.
#define REMASTER_WALL_BAND_DIAGNOSTICS 1
#define ALTTP_TEST_CAPTURE_RESULT(...) report(__VA_ARGS__)
#include "../runtime/remaster.h"
static void report(const RemasterFrame &,const RemasterFrame &,const RemasterDungeonFloorContext &,
 const RemasterState &,const std::string &);
#include "dungeon_geometry_cache_capture_probe.cpp"

static void report(const RemasterFrame &original,const RemasterFrame &frame,const RemasterDungeonFloorContext &c,
 const RemasterState &state,const std::string &prefix) {
 const auto *cache=state.visibleFaceTemplateCache?state.visibleFaceTemplateCache.get():state.staticRoomScene?&state.staticRoomScene->faces:nullptr;
 check(cache && cache->solved && cache->solved->valid,"visible graph unavailable");
 std::ofstream graph(prefix+".graph");
 for(int bg=0;bg<2;bg++)for(int cell=0;cell<4096;cell++) {
  const auto &r=cache->solved->cells[bg][cell];
  graph<<bg<<','<<cell<<','<<int(r.status)<<','<<r.base<<','<<r.component<<','<<r.mask<<'\n';
 }
 std::ofstream seams(prefix+".seams");
 for(const auto &claim:cache->diagnosticClaims) {
  const auto &e=claim.edge;
  const auto [a,i]=cache->diagnosticCells.at(e.a);const auto [b,j]=cache->diagnosticCells.at(e.b);
  seams<<a<<','<<i%64<<','<<i/64<<','<<b<<','<<j%64<<','<<j/64<<','<<e.step<<','<<int(claim.rawSamples)<<','
   <<int(e.samples)<<','<<int(claim.reason)<<','<<claim.admitted<<'\n';
 }
 std::ofstream map(prefix+".altphm",std::ios::binary);
 map.write("ALTPHM3\0",8);map.put(c.roomIndex&255);map.put(c.roomIndex>>8);
 auto write=[&](int32_t value){for(int k=0;k<4;k++)map.put((uint32_t(value)>>(8*k))&255);};
 for(int32_t value:state.runtimeDungeonHeightMap.offsets)write(value);
 for(const auto &p:state.runtimeDungeonHeightMap.planeOffsets)for(int32_t value:p)write(value);
 RemasterLightingFieldCache field;field.update(frame,true);
 const RemasterFrameHeightResolver resolver(frame);
 std::ofstream pixels(prefix+".pixels");
 for(size_t at=0;at<frame.mainPixels.size();at++) {
  const auto px=resolver.selectHeight(frame,at,true).donors[size_t(RemasterMetadataChannel::Height)];
  if(!px.instanceId)continue;
  const auto &inst=frame.tileInstances.at(px.instanceId-1);
  if(inst.source!=RemasterSourceType::Background || inst.sourceIndex>1)continue;
  const auto &source=resolver.effective.at(px.instanceId-1);
  pixels<<at<<','<<unsigned(inst.sourceIndex)<<','<<inst.tileId.hash<<','<<int(px.tilePixel)<<','<<inst.heightOffset<<','
   <<(source.hasHeight?(*source.height)[px.tilePixel]:INT_MIN)<<','<<field.height.at(at*2)*255<<','
   <<int(inst.visualClaim.status)<<','<<inst.visualClaim.published<<'\n';
 }
 if(std::getenv("ALTTP_REPLAY_OBSERVED_BG")) {
  check(original.observedBgDepth==frame.observedBgDepth,"retained observed depth parity");
  for(size_t bg=0;bg<4;bg++) {
   check(original.observedBgPixels[bg].size()==frame.observedBgPixels[bg].size(),"observed raster dimensions");
   for(size_t at=0;at<frame.observedBgPixels[bg].size();at++) {
    const auto a=original.observedBgPixels[bg][at],b=frame.observedBgPixels[bg][at];
    check(a.owner==b.owner && a.tilePixel==b.tilePixel && bool(a.instanceId)==bool(b.instanceId),"observed raster parity");
    if(a.instanceId)check(original.tileInstances.at(a.instanceId-1).tileId==frame.tileInstances.at(b.instanceId-1).tileId,"observed artwork parity");
   }
  }
 }
}
