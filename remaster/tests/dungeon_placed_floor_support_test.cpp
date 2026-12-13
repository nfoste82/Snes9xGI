#include "../runtime/remaster.h"
#include <iostream>
#include <stdexcept>

static void require(bool value,const char *why) { if(!value)throw std::runtime_error(why); }

// Fixture dimensions, geometry and datums do not depend on a room capture.
// Two complete USA-layout straight sections: an upper floor covers the first
// pair of trims, and a BG2 cutout reveals the second. Local floor relief is
// intentionally nonflat, while the numeric support is explicitly zero.
static void run(int axis,int flip,int mutation) {
 using Context=RemasterDungeonFloorContext;
 using Surface=Context::Surface;
 using Datum=RemasterDungeonDatumProvenance;
 const bool doorOnly=mutation>=11, attested=mutation==12;
 auto lower=std::make_unique<RemasterDungeonHeightMap>(),physical=std::make_unique<RemasterDungeonHeightMap>();
 auto a=std::make_shared<RemasterRoomDiagnostics>(),b=std::make_shared<RemasterRoomDiagnostics>();
 auto tiles=std::make_unique<std::array<Context::Placement,4096>>(),peer=std::make_unique<std::array<Context::Placement,4096>>();
 auto graphics=std::make_unique<std::array<uint8_t,65536>>();
 auto maps=std::make_unique<std::array<uint8_t,16384>>();
 auto attr=std::make_unique<std::array<uint8_t,8192>>();attr->fill(1);
 auto rom=std::make_unique<std::array<uint8_t,12876>>();
 Context c;c.verifiedAlttpRom=true;c.indoors=true;c.roomIndex=0x85;c.linkPlane=flip&1;
 c.placementBackgroundIndex=0;c.constructedMaps=maps->data();c.collisionAttributes=attr->data();
 c.dungeonTemplateData=rom->data();c.graphics=graphics->data();c.placements=tiles->data();
 c.peerShellPlacements=peer->data();c.peerShellMap=physical.get();
 lower->roomIndex=physical->roomIndex=c.roomIndex;lower->roomDiagnostics=a;physical->roomDiagnostics=b;
 lower->hasRoomGeometry=lower->hasPlaneOffsets=physical->hasRoomGeometry=physical->hasPlaneOffsets=true;
 for(auto *m:{lower.get(),physical.get()}) {
  for(auto &p:m->occupiedFloorOwners)p.fill(-1);
  for(auto &p:m->planeOffsets)p.fill(255);
  for(auto &p:m->structuralPlaneOffsets)p.fill(255);
  m->offsets.fill(255);
 }
 const int flags=(flip&1?0x4000:0)|(flip&2?0x8000:0);
 auto write=[](auto &bytes,int off,int value){bytes[off]=value&255;bytes[off+1]=value>>8;};
 auto place=[&](int bg,int i,int word,Surface surface,bool hasHeight) {
  write(*maps,bg*8192+i*2,word);
  auto &m=bg?*physical:*lower;auto &t=(bg?*peer:*tiles)[i];
  t.tileHash=(word&1023)+1;t.hflip=word&0x4000;t.vflip=word&0x8000;
  t.surface=surface;t.hasHeight=hasHeight;t.opaqueMask=UINT64_MAX;m.producerHashes[i]=t.tileHash;
  m.producerFlips[i]=t.hflip|(t.vflip<<1);
 };
 auto xy=[&](int depth,int tangent){return (24+(axis?tangent:depth))*64+20+(axis?depth:tangent);};
 const bool reverseDepth=flip&(axis?1:2),reverseTangent=flip&(axis?2:1);
 std::array<int,4> foot={};
 for(int section=0;section<2;section++)for(int t=0;t<2;t++)for(int d=0;d<4;d++) {
  const int src=(axis?0x2d8:0x2f8)+section*0x40+2*(t*4+d);
  const int word=10+section*16+t*4+d;
  write(*rom,src,word);(*graphics)[word*32]=0xff;
  const int n=2*section+(reverseTangent?1-t:t),cell=xy(reverseDepth?3-d:d,n);
  place(0,cell,word|flags,d==0?Surface::Unknown:Surface::Wall,true);
  auto &v=(*tiles)[cell];
  for(int y=0;y<8;y++)for(int x=0;x<8;x++)v.height[y*8+x]=d?int(axis?x:y):((x+y)&1);
  if(d)continue;
  foot[n]=cell;v.diagnosticAuthoredFloor=true;
  place(1,cell,section?1:2,section?Surface::Unknown:Surface::Floor,!section);
  (*peer)[cell].diagnosticAuthoredFloor=!section;
  (*attr)[4096+cell]=0;lower->occupiedFloorOwners[1][cell]=5000;
  physical->occupiedFloorOwners[1][cell]=13000;physical->planeOffsets[1][cell]=0;
  auto &receiver=a->cells[4096+cell];receiver.floorId=5000;
  receiver.heightConflict=!doorOnly || mutation==13; // pre-existing control, or a conflicted new receiver
  if(doorOnly) {
   lower->hasUnresolvedDoorDatums=true;
   receiver.floorDatum=Datum::DoorRelativeOnly;receiver.datumGroup=5000;receiver.relativeFloorBase=0;
   b->cells[4096+cell].floorDatum=mutation>=12?Datum::RoomDatum:Datum::LegacyRelative;
  }
  b->cells[4096+cell].floorId=13000;b->cells[4096+cell].floorBase=0;
  if(doorOnly) {
   // Separate donor proof from coincident upper overlap. The lower BG2
   // base alone is insufficient even though the upper is independently solved.
   b->cells[cell].floorDatum=Datum::LegacyRelative;
  }
  if(!section) {
   (*graphics)[2*32]=0xff;(*attr)[cell]=0;physical->offsets[cell]=24;physical->planeOffsets[0][cell]=24;
   physical->occupiedFloorOwners[0][cell]=9000;b->cells[cell].floorId=9000;b->cells[cell].floorBase=24;
  }
 }
 physical->occupiedFloorOwners[1][0]=13000; // deliberately unequal footprints
 const int f=foot[2];
 switch(mutation) {
  case 1: write(*maps,2*xy(reverseDepth?0:3,3),99);break; // overwrite remote member, keep exact trim
  case 2: physical->occupiedFloorOwners[1][f]=13001;b->cells[4096+f].floorId=13001;break;
  case 3: b->cells[4096+f].heightConflict=true;break;
  case 4: (*tiles)[f].hasHeight=false;break;
  case 5: (*graphics)[32]=1;break; // no transparent seed remains
  case 6: for(int i:{foot[0],foot[1]}) {physical->offsets[i]=physical->planeOffsets[0][i]=0;b->cells[i].floorBase=0;}break;
  case 7: (*tiles)[f].authoredFloorContextDependent=true;break;
  case 8: physical->producerFlips[f]^=1;break;
  case 9: (*attr)[4096+f]=4;break;
  case 10: (*peer)[foot[0]].diagnosticAuthoredFloor=(*peer)[foot[1]].diagnosticAuthoredFloor=false;break;
 }
 const auto before=lower->offsets;
 S9xRemasterWitnessLowerWallAprons(c,*lower);
 if(mutation && !doorOnly){require(!lower->placedFloorSupport && lower->offsets==before,"invalid support witness accepted");return;}
 if(doorOnly) {
  require(bool(lower->placedFloorSupport)==attested,"door-only apron must have independently proved peer datum");
  for(int i:foot) {
   require(lower->unresolvedDoorPlacement(i)==!attested && lower->offsets[i]==(attested?0:255) &&
    lower->planeOffsets[1][i]==255 && lower->structuralPlaneOffsets[1][i]==255 &&
    lower->occupiedFloorOwners[1][i]==5000 && physical->planeOffsets[1][i]==0 &&
    lower->roomDiagnostics->cells[4096+i].relativeFloorBase==0,"terminal witness must not change either physical map or its relative gauge");
  }
  auto render=c;
  auto nativeMaps=std::make_unique<std::array<uint8_t,16384>>();
  std::copy_n(maps->data()+8192,8192,nativeMaps->data());std::copy_n(maps->data(),8192,nativeMaps->data()+8192);
  render.constructedMaps=nativeMaps->data();render.backgroundScrollX=(f%64)*8;render.backgroundScrollY=(f/64)*8;
  const auto renderSample=[&](bool resident) {
   auto frame=RemasterFrame{};frame.width=frame.height=1;
   RemasterFrameTileInstance in;in.source=RemasterSourceType::Background;in.sourceIndex=0;
   const auto &t=(*tiles)[f];in.tileId={t.tileHash,1,4};in.hFlip=t.hflip;in.vFlip=t.vflip;
   in.tileNumber=(*maps)[f*2]|(((*maps)[f*2+1]&3)<<8);
   frame.tileInstances.push_back(in);
   RemasterFrameAssetMetadata art;art.tileId=in.tileId;art.tileRole=RemasterTileRole::Floor;art.hasHeight=true;art.height=t.height;
   frame.assetMetadata.push_back(art);
   RemasterFramePixel pixel{};pixel.instanceId=1;pixel.tilePixel=(t.vflip?56:0)+(t.hflip?7:0);
   frame.mainPixels.push_back(pixel);frame.scenePixels.push_back(pixel);
   auto context=render;context.currentRoomAppearance=resident;
   if(resident)require(S9xRemasterProjectResidentDungeonBg(frame,context,*lower,*physical,tiles->data(),peer->data()),"resident raster path unavailable");
   else S9xRemasterApplyDungeonHeightMap(frame,context,*lower,nullptr,nullptr,0);
   const auto &projected=frame.tileInstances.at(frame.mainPixels[0].instanceId-1);
   require(S9xRemasterInstanceGeometryUnresolved(projected)==!attested && projected.supportedFloorBase==(attested?0:255),"normal/resident raster cannot use a relative base");
   // The ordinary EndFrame path projects the scene in the main raster slot.
   // Reproduce that use, not a separate call with unsupported scene arguments.
   if(!resident)frame.scenePixels=frame.mainPixels;
   const auto &scene=frame.tileInstances.at(frame.scenePixels[0].instanceId-1);
   require(S9xRemasterInstanceGeometryUnresolved(scene)==!attested && scene.supportedFloorBase==(attested?0:255),"scene raster known height needs a proved placed witness");
   const RemasterFrameHeightResolver resolver(frame);
   require(resolver.effective[frame.scenePixels[0].instanceId-1].hasHeight==attested,"scene height channel must not turn local relief into an unproved zero");
  };
  renderSample(false);renderSample(true);
  auto structure=std::make_unique<RemasterDungeonRoomStructure>();
  const RemasterDungeonHeightMap *both[]={lower.get(),physical.get()};const Context::Placement *art[]={tiles->data(),peer->data()};
  structure->publish(render,1,both,art);
  require(structure->cells[0][f].attachment==(attested?0:255) && structure->cells[0][f].surface[1].base==(attested?0:255) &&
   structure->cells[0][f].floor[1].base==255 && structure->actor.floor[1][f].base==0,"placed witness is not a physical or actor-plane transfer");
  if(!attested) {
   RemasterProfile profile;
   profile.roomOffsets[{c.roomIndex,uint16_t(f%64),uint16_t(f/64),0}].offset=19;
   auto &edit=profile.roomOffsets.begin()->second;edit.tile={(*tiles)[f].tileHash,1,4};
   edit.hflip=(*tiles)[f].hflip;edit.vflip=(*tiles)[f].vflip;
   S9xRemasterApplyRoomOffsets(profile,0,tiles->data(),*lower,true);
   require(lower->hasAuthoredRoomOffset(f) && lower->offsets[f]==19 && !lower->unresolvedDoorPlacement(f) &&
    !lower->placedFloorSupport && lower->planeOffsets[1][f]==255 && lower->withoutRoomOffsets &&
    lower->withoutRoomOffsets->unresolvedDoorPlacement(f),"explicit occurrence pin must not manufacture collision support");
  }
  return;
 }
 require(bool(lower->placedFloorSupport),"complete transformed witness missing");
 for(int i:foot) {
  const auto &claim=(*lower->placedFloorSupport)[i];
  require(claim.plane==1 && claim.placedOwner==5000 && claim.physicalOwner==13000 && claim.base==0 &&
   claim.downhill==(axis?2:0)+reverseDepth && lower->offsets[i]==0 && lower->planeOffsets[1][i]==255 &&
   a->cells[4096+i].heightConflict,"placed and physical claims must remain independent");
 }
 // Empty transparent BG art never became a floor or acquired a height.
 require(!(*peer)[f].hasHeight && physical->offsets[f]==255 && physical->planeOffsets[1][f]==0,"transparent physical support is not BG artwork");
}

int main() {try {
 for(int axis=0;axis<2;axis++)for(int flip=0;flip<4;flip++)for(int mutation=0;mutation<=13;mutation++)run(axis,flip,mutation);
 std::cout<<"112 transformed placed-floor support cases passed\n";return 0;
} catch(const std::exception &e) {std::cerr<<e.what()<<'\n';return 1;}}
