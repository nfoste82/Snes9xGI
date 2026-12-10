// Room 0x0b9 _005: owned EndFrame replay, selected scene/inspector/CPU oracle.
#define REMASTER_WALL_BAND_DIAGNOSTICS 1
#define ALTTP_TEST_CAPTURE_RESULT(...) checkLowerWallCapture(__VA_ARGS__)
#include "../runtime/remaster.h"
#include "../runtime/inspector_height.h"
static void checkLowerWallCapture(const RemasterFrame &, const RemasterFrame &,
 const RemasterDungeonFloorContext &, const RemasterState &, const std::string &);
#include "dungeon_geometry_cache_capture_probe.cpp"

static void checkLowerWallCapture(const RemasterFrame &stock,const RemasterFrame &frame,
 const RemasterDungeonFloorContext &c,const RemasterState &s,const std::string &prefix) {
 check(c.roomIndex==0xb9 && c.backgroundScrollX==4737 && c.backgroundScrollY==5905 &&
  c.linkPlane==0 && c.replacementEvidence.available,"expected owned _005 room/scroll/plane/replacement input");
 auto replay=std::make_unique<RemasterFrame>();
 check(S9xReadRemasterFrame(prefix+".s9xrmf",*replay) && replay->replacementEvidence==stock.replacementEvidence,
  "owned replacement evidence survives the packet roundtrip");
 check(replay->schemaVersion==REMASTER_FRAME_SCHEMA_VERSION && replay->originalRgb555==stock.originalRgb555,
  "current schema and stock artwork unchanged");
 RemasterLightingFieldCache field;field.update(frame,true);
 RemasterFrameHeightResolver resolver(frame),before(stock);
 for(const auto &sample:std::array<std::array<int,3>,7>{{
   {80,50,50},{119,159,50},{104,64,55},{96,40,53},{110,130,1},{88,215,66},{120,215,66}}}) {
  const size_t at=sample[1]*frame.width+sample[0];
  check(std::abs(field.height.at(at*2)*255-sample[2])<.001f,"bridge/rail/prop/lower-trim/doorway guard");
 }
 std::ofstream samples(prefix+"-lower-wall.csv");
 samples<<"x,y,tile_x,tile_y,bg,canonical,base,local,height,field,expected_base,claim\n";
 const std::array<std::array<int,3>,5> walls={{{20,47,16},{21,47,8},{22,47,0},{23,44,16},{23,45,8}}};
 std::array<int,5> counts={};int errors=0;
 for(size_t at=0;at<frame.scenePixels.size();++at) {
  const int x=(c.backgroundScrollX+at%frame.width)&511,y=(c.backgroundScrollY+at/frame.width)&511;
  for(size_t n=0;n<walls.size();++n) {
   const auto &w=walls[n];if(x/8!=w[0] || y/8!=w[1])continue;
   const auto src=before.selectHeight(stock,at,true).donors[size_t(RemasterMetadataChannel::Height)];
   if(!src.instanceId)continue;
   const auto &original=stock.tileInstances.at(src.instanceId-1);
   if(original.source!=RemasterSourceType::Background || original.sourceIndex!=0)continue;
   const auto px=resolver.selectHeight(frame,at,true).donors[size_t(RemasterMetadataChannel::Height)];
   check(px.instanceId && px.tilePixel==src.tilePixel,"selected canonical sample");
   const auto &instance=frame.tileInstances.at(px.instanceId-1);
   check(instance.source==original.source && instance.sourceIndex==original.sourceIndex && instance.tileId==original.tileId &&
     instance.hFlip==original.hFlip && instance.vFlip==original.vFlip && instance.paletteRgb555==original.paletteRgb555,"selected BG art/transform unchanged");
   const auto &local=resolver.effective.at(px.instanceId-1);
   const auto &prior=before.effective.at(src.instanceId-1);
   check(local.hasHeight && prior.hasHeight && *local.height==*prior.height,"authored local wall relief unchanged");
   const auto inspector=S9xRemasterInspectorEffectiveHeight(&instance,local.height);
   const int h=inspector.at(px.tilePixel),expected=w[2]+(*prior.height)[src.tilePixel];
   const float cpu=field.height.at(at*2)*255;
   samples<<at%frame.width<<','<<at/frame.width<<','<<x/8<<','<<y/8<<",0,"<<int(px.tilePixel)<<','<<inspector.base<<','
    <<(*local.height)[px.tilePixel]<<','<<h<<','<<cpu<<','<<w[2]<<','<<int(instance.visualClaim.status)<<'\n';
   ++counts[n];errors+=inspector.base!=w[2] || h!=expected || std::abs(cpu-expected)>.001f ||
    !instance.visualClaim.published || instance.visualClaim.status!=RemasterVisualClaimStatus::Solved;
  }
 }
 for(int n:counts)check(n==64,"every lower wall placement must have 64 selected samples");
 const auto &cache=s.staticRoomScene?s.staticRoomScene->faces:*s.visibleFaceTemplateCache;
 std::ofstream graph(prefix+"-lower-graph.jsonl");
 for(size_t n=0;n<cache.diagnosticCells.size();++n) {
  const auto [bg,cell]=cache.diagnosticCells[n];const auto &t=(*(bg?s.dungeonRetainedBg2:s.dungeonRetainedBg1))[cell];
  const auto &m=bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
  const auto &r=cache.result[bg][cell];
  graph<<"[\"node\","<<n<<','<<bg<<','<<cell<<','<<t.wallTemplateOffset<<','<<t.highCornerFace<<','<<t.highPerimeterFace<<','<<t.terminalCorner
   <<','<<m.structuralPlaneOffsets[0][cell]<<','<<m.structuralPlaneOffsets[1][cell]<<','<<t.distinctLowerUsage<<','<<r.claimRoot<<','<<int(r.status)<<','<<r.base<<",[";
  for(int y=0;y<8;y++)for(int x=0;x<8;x++)graph<<(x||y?",":"")<<t.height[(t.vflip?7-y:y)*8+(t.hflip?7-x:x)];
  graph<<"]]\n";
 }
 for(const auto &e:cache.diagnosticContacts)graph<<"[\"edge\","<<e.a<<','<<e.b<<','<<int(e.dx)<<','<<int(e.dy)<<','<<e.step<<','<<int(e.samples)<<"]\n";
 for(const auto &f:cache.diagnosticFloors)graph<<"[\"floor\","<<f.region<<','<<f.x<<','<<f.y<<','<<f.height<<"]\n";
 for(const auto &o:cache.diagnosticOwners)graph<<"[\"owner\","<<o[0]<<','<<o[1]<<','<<o[2]<<','<<o[3]<<"]\n";
 for(const auto &u:cache.diagnosticSectionUnions)graph<<"[\"section\","<<u[0]<<','<<u[1]<<','<<u[2]<<"]\n";
 std::cout<<"lower-wall selected samples=";for(int n:counts)std::cout<<n<<' ';std::cout<<" failures="<<errors<<'\n';
 check(!errors,"lower wall base / inspector / CPU field");
}
