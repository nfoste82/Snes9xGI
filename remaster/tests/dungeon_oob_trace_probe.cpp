// Compile with -DREMASTER_OOB_REPLAY_SOURCE='"/absolute/pinned/probe.cpp"'.
// The replay adapter must run the actual classifier/EndFrame and leave its
// diagnostic cache in S9xRemasterState. No capture or profile is modified.
#define REMASTER_WALL_BAND_DIAGNOSTICS 1
#define main pinnedReplayMain
#include REMASTER_OOB_REPLAY_SOURCE
#undef main
int main(int argc,char **argv) {
 const int rc=pinnedReplayMain(argc,argv);if(rc)return rc;
 const auto &s=S9xRemasterState();const auto &cache=s.staticRoomScene?s.staticRoomScene->faces:*s.visibleFaceTemplateCache;
 const auto &datum=cache.diagnosticBoundary;
 std::ofstream boundary(std::string(argv[2])+".oob-datum.jsonl");
 boundary<<"["<<int(datum.status)<<','<<datum.base<<','<<datum.wall<<','<<datum.plane<<','<<datum.wallBase<<','<<datum.walls<<','<<datum.sheets<<"]\n";
 std::ofstream joins(std::string(argv[2])+".oob-joins.jsonl");
 for(const auto &e:cache.diagnosticSheetJoins) {
  joins<<'[';for(size_t k=0;k<e.size();k++){if(k)joins<<',';joins<<e[k];}joins<<"]\n";
 }
 std::ofstream equations(std::string(argv[2])+".wall-equations.jsonl");
 const auto &eq=cache.diagnosticEquations;
 for(size_t n=0;n<cache.diagnosticCells.size();n++) {
  auto c=cache.diagnosticCells[n];equations<<'['<<n<<','<<c.first<<','<<c.second<<','<<eq.relative[n]<<','<<eq.datum[n]<<','<<eq.invalid[n]<<','<<eq.cycle[n]<<','<<eq.anchorConflict[n]<<"]\n";
 }
 std::ofstream cells(std::string(argv[2])+".oob-cells.jsonl");
 for(int bg=0;bg<2;bg++)for(int i=0;i<4096;i++) {
  const auto &t=(bg?*s.dungeonRetainedBg2:*s.dungeonRetainedBg1)[i];
  const auto &m=bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap;
  cells<<"{\"bg\":"<<bg<<",\"cell\":"<<i<<",\"surface\":"<<int(t.surface)
   <<",\"hash\":"<<t.tileHash<<",\"flips\":["<<t.hflip<<','<<t.vflip<<"],\"has_height\":"<<t.hasHeight
   <<",\"ambiguous\":"<<t.stairSourceAmbiguous<<",\"physical\":"<<m.offsets[i]
   <<",\"structural\":["<<m.structuralPlaneOffsets[0][i]<<','<<m.structuralPlaneOffsets[1][i]
   <<"],\"owners\":["<<m.occupiedFloorOwners[0][i]<<','<<m.occupiedFloorOwners[1][i]
   <<"],\"producer\":"<<m.producerHashes[i]<<",\"wall_source\":"<<t.wallTemplateOffset
   <<",\"height\":[";
  for(int k=0;k<64;k++){if(k)cells<<',';cells<<t.height[k];}cells<<"]}\n";
  }
  if(const char *expected=std::getenv("REMASTER_OOB_EXPECT_BASE")) {
   const int base=std::stoi(expected);
   check(datum.status==RemasterVisualClaimStatus::Solved && datum.base==base && datum.wallBase+8==base,"complete room structural max +8");
   RemasterFrame packet;check(S9xReadRemasterFrame(std::string(argv[2])+".s9xrmf",packet),"replayed packet");
   RemasterFrameChannelResolver channels(packet);RemasterLightingFieldCache cpu;cpu.update(packet,true);
   size_t selected=0;
   for(size_t at=0;at<packet.mainPixels.size();at++) {
    const auto px=S9xRemasterSelectVisibleOccurrence(packet,at,true,true);if(!px.instanceId)continue;
    const auto &m=channels.effective[px.instanceId-1];if(m.tileRole!=RemasterTileRole::OutOfBounds)continue;
    const auto &i=packet.tileInstances[px.instanceId-1];
    check(i.visualClaim.published && i.heightOffset==base,"selected serialized OOB base");
    check(cpu.samples[at].known && std::abs(cpu.height[at*2]-S9xRemasterSignedHeightField(base,m.height[px.tilePixel]))<1e-6,"actual CPU height including local relief");
    ++selected;
   }
   check(selected>0,"selected OOB denominator");
   std::cout<<"PASS actual room datum: placements="<<datum.sheets<<" selected="<<selected<<" base="<<base<<'\n';
  }
  return 0;
}
