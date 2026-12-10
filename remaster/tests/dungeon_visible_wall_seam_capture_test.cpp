// Owned capture -> actual EndFrame -> CPU field regression. The replay source
// retains packet/sidecar equality and the capture's own profile/state checks.
// Compile with REMASTER_WALL_REPLAY_SOURCE naming the capture replay adapter.
#define REMASTER_WALL_BAND_DIAGNOSTICS 1
#define main wallReplayMain
#ifndef REMASTER_WALL_REPLAY_SOURCE
#define REMASTER_WALL_REPLAY_SOURCE "dungeon_geometry_cache_capture_probe.cpp"
#endif
#include REMASTER_WALL_REPLAY_SOURCE
#undef main

int main(int argc,char **argv) {try {
 const int rc=wallReplayMain(argc,argv);if(rc)return rc;
 auto &s=S9xRemasterState();
 check(bool(s.visibleFaceTemplateCache) || bool(s.staticRoomScene),"visible face production cache");
 const auto &cache=s.visibleFaceTemplateCache?*s.visibleFaceTemplateCache:s.staticRoomScene->faces;
 const std::string prefix=argv[2];
 std::ofstream relations(prefix+"-support-relations.csv");
 for(int bg=0;bg<2;bg++)for(const auto &r:(bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap).authoredSupportRelations)
  relations<<bg<<','<<r.a<<','<<r.b<<','<<r.rise<<'\n';
 for(int bg=0;bg<2;bg++)for(const auto &r:(bg?s.runtimeDungeonHeightMap:s.runtimeDungeonBg1HeightMap).authoredWallSupportRelations)
  if(r.wall%4096>=47*64+46 && r.wall%4096<=50*64+51)
   relations<<"wall,"<<bg<<','<<r.wall<<','<<r.support<<','<<r.rise<<','<<r.terminalLowPath<<','<<r.source<<'\n';
 std::ofstream graph(prefix+"-visual-graph.jsonl");
 for(size_t n=0;n<cache.diagnosticCells.size();n++) {
  auto [bg,cell]=cache.diagnosticCells[n];const auto &e=cache.diagnosticEquations;
  graph<<"[\"node\","<<n<<','<<bg<<','<<cell<<','<<e.relative[n]<<','<<e.datum[n]<<','<<e.invalid[n]<<','<<e.cycle[n]<<','<<e.anchorConflict[n]<<"]\n";
 }
 for(const auto &c:cache.diagnosticClaims) {const auto &e=c.edge;
  graph<<"[\"contact\","<<e.a<<','<<e.b<<','<<e.dx<<','<<e.dy<<','<<e.step<<','<<int(e.samples)<<','<<c.admitted<<','<<int(c.reason)<<"]\n";
 }
 for(const auto &f:cache.diagnosticFloors)
  graph<<"[\"floor\","<<f.region<<','<<f.x<<','<<f.y<<','<<f.height<<"]\n";
 for(const auto &d:cache.diagnosticDatums)
  graph<<"[\"datum\","<<d.a<<','<<d.b<<','<<d.delta<<"]\n";
 for(const auto &o:cache.diagnosticOwners)
  graph<<"[\"owner\","<<o[0]<<','<<o[1]<<','<<o[2]<<','<<o[3]<<"]\n";
 graph.close();
 size_t invalid=0,cycles=0,anchorConflicts=0;
 for(bool v:cache.diagnosticEquations.invalid)invalid+=v;
 for(bool v:cache.diagnosticEquations.cycle)cycles+=v;
 for(bool v:cache.diagnosticEquations.anchorConflict)anchorConflicts+=v;
 std::cout<<"visual equation nodes="<<cache.diagnosticCells.size()<<" invalid="<<invalid<<" cycle="<<cycles<<" anchor_conflict="<<anchorConflicts<<'\n';
 if(std::getenv("ALTTP_WALL_FIRST_FIX_REGRESSION")) {
  check(s.runtimeDungeonBg1HeightMap.structuralConflicts==0,"cannon fixture must not poison physical wall graph");
  check(!invalid,"clipped high/low tangent must not admit plateau samples");
 }
 if(std::getenv("ALTTP_WALL_NUMERIC_REGRESSION")) {
  check(!invalid && !cycles && !anchorConflicts,"complete visual graph equations remain consistent");
  check(cache.solved && cache.solved->valid,"value owned numeric graph result");
  for(int y=47;y<=50;y++) {
   const auto &a=cache.solved->cells[0][y*64+49],&b=cache.solved->cells[1][y*64+50];
   check(a.base==16 && b.base==24,"independently traced signed shell relative bases");
   check(a.status==RemasterVisualClaimStatus::Conflict && b.status==RemasterVisualClaimStatus::Conflict,"multiple physical owners remain explicit conflict");
  }
 }
 // Optional immutable primary artifact: retains the earlier production result
 // when concurrent shared runtime work changes today's EndFrame baseline.
 const char *primary=std::getenv("ALTTP_WALL_SEAM_PACKET");
 auto packet=std::make_unique<RemasterFrame>();check(S9xReadRemasterFrame(primary?primary:prefix+".s9xrmf",*packet),"output packet");
 RemasterLightingFieldCache field;field.update(*packet,true);
 RemasterFrameHeightResolver resolver(*packet);
 std::ofstream samples(prefix+"-wall-seam.csv");
 samples<<"y,left_bg,right_bg,left_base,right_base,left_local,right_local,left_field,right_field,step,left_claim,right_claim\n";
 size_t observed=0,failed=0;
 // Independent captured seam oracle: transformed authored unit-slope edge.
 // Absolute datum is deliberately NOT asserted by this relative regression.
 for(int y=103;y<135;y++) {
  const size_t a=y*packet->width+239,b=a+1;
  auto ca=resolver.selectHeight(*packet,a,true),cb=resolver.selectHeight(*packet,b,true);
  auto pa=ca.donors[size_t(RemasterMetadataChannel::Height)],pb=cb.donors[size_t(RemasterMetadataChannel::Height)];
  check(pa.instanceId && pb.instanceId,"seam height sources");
  const auto &ia=packet->tileInstances.at(pa.instanceId-1),&ib=packet->tileInstances.at(pb.instanceId-1);
  check(ia.sourceIndex==0 && ib.sourceIndex==1,"captured seam own BG sources");
  const auto &ma=resolver.effective.at(pa.instanceId-1),&mb=resolver.effective.at(pb.instanceId-1);
  check(ma.hasHeight && mb.hasHeight,"authored seam channels");
  const int la=(*ma.height)[pa.tilePixel],lb=(*mb.height)[pb.tilePixel];
  check(la-(*ma.height)[pa.tilePixel+(ia.hFlip?1:-1)]==1 &&
   (*mb.height)[pb.tilePixel+(ib.hFlip?-1:1)]-lb==1,"independent transformed authored unit slope on both sides");
  const float fa=field.height.at(a*2)*255,fb=field.height.at(b*2)*255;
  samples<<y<<",0,1,"<<ia.heightOffset<<','<<ib.heightOffset<<','<<la<<','<<lb<<','<<fa<<','<<fb<<','<<fb-fa<<','<<int(ia.visualClaim.status)<<','<<int(ib.visualClaim.status)<<'\n';
  ++observed;failed+=std::abs(fb-fa-1)>.001f;
 }
 samples.close();
 std::cout<<"wall seam observed="<<observed<<" failed="<<failed<<" unobserved_candidate_edges=31\n";
 check(observed==32,"observed seam denominator");
 // A relative seam may pass on a wrongly collapsed room datum. Independent
 // established upper-surface samples are mandatory, not an optional record
 // mode: prevent the cannon-cycle fix from accepting a 50->24 regression.
 if(!primary && !std::getenv("ALTTP_WALL_SEAM_RECORD")) {
  for(auto v:{std::array<int,3>{80,40,55},{96,40,55},{80,64,55},{104,64,55},{88,200,50},{88,215,66}}) {
   const size_t at=v[1]*packet->width+v[0];
   check(std::abs(field.height.at(at*2)*255-v[2])<.001f,"wall repair must preserve independent upper rail/door datum");
  }
 }
 if(!std::getenv("ALTTP_WALL_SEAM_RECORD"))check(!failed,"authored +1 seam must reach actual CPU field");
 return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
