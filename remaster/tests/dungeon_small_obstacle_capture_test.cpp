// Own-input production replay: includes the real packet/sidecar pin checks and
// EndFrame consumer, without modifying the shared capture probe.
#define main dungeonOwnedCaptureMain
#include "dungeon_geometry_cache_capture_probe.cpp"
#undef main
int main(int argc,char **argv) {try {
 check(argc==3 || argc==4,"usage: capture output-prefix [record]");
 char *args[]={argv[0],argv[1],argv[2]};
 check(dungeonOwnedCaptureMain(3,args)==0,"owned capture replay");
 auto &s=S9xRemasterState();
 auto f=std::make_unique<RemasterFrame>();check(S9xReadRemasterFrame(std::string(argv[2])+".s9xrmf",*f),"replayed packet");
 RemasterLightingFieldCache field;field.update(*f,true);
 size_t pots=0,chest=0;bool pass=true;
 std::set<uint64_t> potIds,chestIds;
 for(int x:{46,48,50,52,54})for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++) {
  const int cell=(36+yy)*64+x+xx;
  const auto &t=s.dungeonRetainedBg2->at(cell);
  const auto &m=s.runtimeDungeonHeightMap;
  (x==50?chestIds:potIds).insert(t.tileHash);
  std::cout<<"object cell="<<x+xx<<','<<36+yy<<" base="<<m.offsets[cell]<<" replacement="<<bool(t.structuralReplacement)<<" fixed="<<t.obstacleTemplate<<'\n';
  pass &= m.offsets[cell]==50;
  if(x!=50)pass &= bool(t.structuralReplacement);
 }
 for(size_t at=0;at<f->scenePixels.size();at++) {
  const int x=at%f->width,y=at/f->width;
  // Packet width can include overscan; derive cells from the pinned scroll,
  // rather than confusing a screenshot crop with packet coordinates.
  const int cx=((4768+x)&511)/8,cy=((5905+y)&511)/8;
  if(cx<46 || cx>55 || cy<36 || cy>37)continue;
  const auto &px=field.channelSources[at].visible;if(!px.instanceId)continue;
  const auto &i=f->tileInstances.at(px.instanceId-1);
  if(i.source!=RemasterSourceType::Background || i.sourceIndex!=1)continue;
  if(!potIds.count(i.tileId.hash) && !chestIds.count(i.tileId.hash))continue;
  const auto *m=S9xRemasterFrameMetadataForTile(*f,i.tileId);check(m && m->hasHeight,"own object local height");
  if(chestIds.count(i.tileId.hash))chest++;else pots++;
  pass &= std::abs(field.height.at(at*2)*255-(50+m->height[px.tilePixel]))<.001f;
  if(std::abs(field.height.at(at*2)*255-(50+m->height[px.tilePixel]))>=.001f)
   std::cout<<"pixel "<<x<<','<<y<<" base="<<i.heightOffset<<" local="<<m->height[px.tilePixel]<<" field="<<field.height.at(at*2)*255<<" status="<<int(i.geometryStatus)<<" ph="<<i.hasPlacementHeight<<'\n';
 }
 std::cout<<"visible_pot_pixels="<<pots<<" visible_chest_pixels="<<chest<<" production_pass="<<pass<<'\n';
 size_t observedPots=0,observedChest=0;
 for(const auto &px:f->scenePixels)if(px.instanceId) {
  const auto &i=f->tileInstances.at(px.instanceId-1);
  if(i.source==RemasterSourceType::Background && i.sourceIndex==1) {
   observedPots+=potIds.count(i.tileId.hash);observedChest+=chestIds.count(i.tileId.hash);
  }
 }
 check(observedPots==512 && observedChest==256,"exact observed object hash denominator");
 // The stock foreground actor occludes 24 of the 512 observed pot pixels.
 check(pots==488 && chest==256,"field-visible denominator (512 observed pot, 24 actor-occluded)");
 if(argc==3)check(pass,"small obstacle actual placement/field regression");
 // Controlled evidence ablations of the actual four independent indexed slots.
 auto input=read(std::string(argv[1])+".dungeon-input.bin");
 auto tpl=read(std::string(argv[1])+".dungeon-templates.bin");
 RemasterProfile profile;std::vector<RemasterProfileDiagnostic> errors;
 check(S9xRemasterLoadProfile(std::string(argv[1])+".profile.toml",profile,errors),"own profile");
 RemasterDungeonFloorContext c;c.verifiedAlttpRom=c.indoors=true;c.module=7;c.roomIndex=0xb9;
 c.constructedMaps=input.data()+8;c.collisionAttributes=input.data()+16392;c.graphics=input.data()+24584;
 auto originalPacket=std::make_unique<RemasterFrame>();check(S9xReadRemasterFrame(argv[1],*originalPacket),"original packet");
 c.graphicsBase=c.bg1GraphicsBase=16384;c.dungeonTemplateData=tpl.data()+8;c.replacementEvidence=originalPacket->replacementEvidence;
 const auto original=c.replacementEvidence;
 auto t=std::make_unique<std::array<RemasterDungeonFloorContext::Placement,4096>>();
 auto classify=[&](int rejected) {
  S9xRemasterDungeonPlacements(c,profile,*t);
  for(int slot=0;slot<4;slot++)for(int d:{0,1,64,65}) {
   const int origin=(original.slots[slot].position&0x1fff)/2;
   const auto &p=t->at(origin+d);
   if(bool(p.structuralReplacement)!=(slot!=rejected))std::cerr<<"gating rejected="<<rejected<<" slot="<<slot<<" actual="<<bool(p.structuralReplacement)<<'\n';
   check(bool(p.structuralReplacement)==(slot!=rejected),"independent pot evidence gating");
   if(p.structuralReplacement) {
    const auto &a=profile.assets.at({p.structuralReplacement->tileHash,1,4});
    check(p.structuralReplacement->height==a.height,"private authored floor relief changed");
   }
  }
 };
 if(argc==3) {
  classify(-1);
  for(int slot=0;slot<4;slot++) {
   c.replacementEvidence=original;c.replacementEvidence.slots[slot].state=0;classify(slot);
   c.replacementEvidence=original;c.replacementEvidence.slots[slot].words[0]^=1;classify(slot);
   c.replacementEvidence=original;
   for(auto &secret:c.replacementEvidence.secrets)if(secret.position==original.slots[slot].position)secret.value=0x80;
   classify(slot);
  }
  c.replacementEvidence=original;classify(-1);
  // Source eligibility and actual transformed seam failures cannot be rescued
  // by a nearby solved floor or by treating movable art as a fixed chest.
  const int origin=(original.slots[0].position&0x1fff)/2;
  const auto floorId=RemasterTileContentId{t->at(origin).structuralReplacement->tileHash,1,4};
  const auto saved=profile.assets.at(floorId);
  profile.assets[floorId].hasHeight=false;S9xRemasterDungeonPlacements(c,profile,*t);
  check(!t->at(origin).structuralReplacement && !t->at(origin).authoredObstacleAssembly,"missing replacement local height");
  profile.assets[floorId]=saved;profile.assets[floorId].height.fill(1);
  S9xRemasterDungeonPlacements(c,profile,*t);
  check(!t->at(origin).structuralReplacement,"nonzero datum rejected");
  profile.assets[floorId]=saved;profile.assets[floorId].height[56]=1;
  S9xRemasterDungeonPlacements(c,profile,*t);
  check(!t->at(origin).structuralReplacement,"transformed seam mismatch rejected");
  profile.assets[floorId]=saved;
  std::cout<<"PASS four independent indexed pots: lifted, changed replacement, secret switch; private 0..1 arrays preserved\n";
 }
 return 0;
 }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}}
